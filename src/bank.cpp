#include "bank.hpp"

#include <algorithm>
#include <cctype>
#include <cstdio>
#include <fstream>
#include <sstream>

#include "crypto.hpp"
#ifdef _WIN32
#include <windows.h>
#endif

namespace {

const std::string HEADER = "BANK 1";

std::string clean(const std::string& text, const std::string& label, bool required) {
    std::string result;
    for (const char c : text) result.push_back(std::iscntrl(static_cast<unsigned char>(c)) ? ' ' : c);
    result.erase(0, result.find_first_not_of(' '));
    result.erase(result.find_last_not_of(' ') + 1);
    if (required && result.empty()) throw BankError(label + " is missing.");
    if (result.size() > 200) throw BankError(label + " is too long.");
    return result;
}

std::string lower(std::string text) {
    for (auto& c : text) c = char(std::tolower(static_cast<unsigned char>(c)));
    return text;
}

std::vector<std::string> split(const std::string& line) {
    std::vector<std::string> parts(1);
    for (const char c : line) {
        if (c == '\t') parts.emplace_back();
        else parts.back().push_back(c);
    }
    return parts;
}

void replaceFile(const std::string& from, const std::string& to) {
#ifdef _WIN32
    const bool ok = MoveFileExA(from.c_str(), to.c_str(), MOVEFILE_REPLACE_EXISTING | MOVEFILE_WRITE_THROUGH);
#else
    const bool ok = std::rename(from.c_str(), to.c_str()) == 0;
#endif
    if (!ok) throw BankError("The data could not be saved.");
}

}  // namespace

Money parseMoney(const std::string& text) {
    const auto dot = text.find('.');
    const std::string whole = text.substr(0, dot);
    std::string part = dot == std::string::npos ? "" : text.substr(dot + 1);
    const auto digits = [](const std::string& s) {
        return std::all_of(s.begin(), s.end(), [](unsigned char c) { return std::isdigit(c); });
    };
    if (whole.empty() || whole.size() > 10 || !digits(whole) || !digits(part) || part.size() > 2 ||
        (dot != std::string::npos && part.empty())) {
        throw BankError("Write an amount like 250 or 99.50.");
    }
    part.resize(2, '0');
    return std::stoll(whole) * 100 + std::stoi(part);
}

std::string formatMoney(Money amount) {
    const std::string part = std::to_string(amount % 100);
    return std::to_string(amount / 100) + "." + (part.size() < 2 ? "0" : "") + part;
}

Bank::Bank(std::string file, std::uint32_t passwordRounds) : file_(std::move(file)), rounds_(passwordRounds) { load(); }

std::string Bank::hash(const std::string& password, const std::string& salt) const {
    return crypto::hex(crypto::pbkdf2(password, salt, rounds_));
}

void Bank::checkPassword(const std::string& password) {
    if (password.size() < MIN_PASSWORD) {
        throw BankError("Use a password with at least " + std::to_string(MIN_PASSWORD) + " characters.");
    }
}

template <class Change> void Bank::commit(Change change) {
    Bank copy = *this;
    change(copy);
    copy.save();
    *this = std::move(copy);
}

void Bank::createAdmin(const std::string& password) {
    if (hasAdmin()) throw BankError("There is already an admin.");
    checkPassword(password);
    commit([&](Bank& bank) {
        bank.adminSalt_ = crypto::hex(crypto::randomBytes(16));
        bank.adminHash_ = hash(password, bank.adminSalt_);
    });
}

void Bank::loginAdmin(const std::string& password) {
    if (failures_[0] >= MAX_TRIES) throw BankError("Too many wrong passwords. Restart the program.");
    if (!hasAdmin() || !crypto::equal(hash(password, adminSalt_), adminHash_)) {
        ++failures_[0];
        throw BankError("Wrong password.");
    }
    failures_[0] = 0;
}

int Bank::open(const std::string& name, const std::string& address, const std::string& phone,
               const std::string& password, Money firstDeposit) {
    checkPassword(password);
    if (firstDeposit < 0 || firstDeposit > MAX_BALANCE) throw BankError("This amount is not possible.");
    Account account;
    account.number = nextNumber_;
    account.name = clean(name, "Name", true);
    account.address = clean(address, "Address", false);
    account.phone = clean(phone, "Phone", false);
    account.balance = firstDeposit;
    account.salt = crypto::hex(crypto::randomBytes(16));
    account.hash = hash(password, account.salt);
    commit([&](Bank& bank) {
        bank.accounts_[account.number] = account;
        ++bank.nextNumber_;  // numbers of closed accounts are never used again
    });
    return account.number;
}

void Bank::edit(int number, const std::string& name, const std::string& address, const std::string& phone) {
    get(number);
    commit([&](Bank& bank) {
        auto& account = bank.get(number);
        account.name = clean(name, "Name", true);
        account.address = clean(address, "Address", false);
        account.phone = clean(phone, "Phone", false);
    });
}

void Bank::resetPassword(int number, const std::string& password) {
    get(number);
    checkPassword(password);
    commit([&](Bank& bank) {
        auto& account = bank.get(number);
        account.salt = crypto::hex(crypto::randomBytes(16));
        account.hash = hash(password, account.salt);
        bank.failures_.erase(number);
    });
}

void Bank::close(int number) {
    if (get(number).balance != 0) throw BankError("Pay out the balance first.");
    commit([&](Bank& bank) { bank.accounts_.erase(number); });
}

std::vector<Account> Bank::find(const std::string& text) const {
    std::vector<Account> found;
    for (const auto& item : accounts_) {
        if (std::to_string(item.first) == text || lower(item.second.name).find(lower(text)) != std::string::npos) {
            found.push_back(item.second);
        }
    }
    return found;
}

const Account& Bank::login(int number, const std::string& password) {
    if (failures_[number] >= MAX_TRIES) throw BankError("This account is locked. Ask the bank to reset the password.");
    const auto item = accounts_.find(number);
    // The same message for both, so nobody can find out which numbers exist.
    if (item == accounts_.end() || !crypto::equal(hash(password, item->second.salt), item->second.hash)) {
        ++failures_[number];
        throw BankError("Wrong account number or password.");
    }
    failures_.erase(number);
    return item->second;
}

void Bank::deposit(int number, Money amount) {
    if (amount <= 0) throw BankError("The amount must be more than zero.");
    if (amount > MAX_BALANCE - get(number).balance) throw BankError("The balance would be too large.");
    commit([&](Bank& bank) { bank.get(number).balance += amount; });
}

void Bank::withdraw(int number, Money amount) {
    if (amount <= 0) throw BankError("The amount must be more than zero.");
    if (amount > get(number).balance) throw BankError("There is not enough money in the account.");
    commit([&](Bank& bank) { bank.get(number).balance -= amount; });
}

void Bank::transfer(int from, int to, Money amount) {
    if (from == to) throw BankError("Choose another account.");
    if (amount <= 0) throw BankError("The amount must be more than zero.");
    if (amount > get(from).balance) throw BankError("There is not enough money in the account.");
    if (amount > MAX_BALANCE - get(to).balance) throw BankError("The other balance would be too large.");
    // Both sides are saved together, so money can never disappear in between.
    commit([&](Bank& bank) {
        bank.get(from).balance -= amount;
        bank.get(to).balance += amount;
    });
}

const Account& Bank::account(int number) const {
    const auto item = accounts_.find(number);
    if (item == accounts_.end()) throw BankError("This account does not exist.");
    return item->second;
}

Account& Bank::get(int number) { return const_cast<Account&>(account(number)); }

void Bank::load() {
    std::ifstream input(file_, std::ios::binary);
    if (!input) return;  // the first start
    try {
        std::string line;
        if (!std::getline(input, line) || line != HEADER) throw std::runtime_error("header");
        if (!std::getline(input, line)) throw std::runtime_error("settings");
        const auto settings = split(line);
        nextNumber_ = std::stoi(settings.at(0));
        rounds_ = std::uint32_t(std::stoul(settings.at(1)));
        adminSalt_ = settings.at(2);
        adminHash_ = settings.at(3);
        bool complete = false;
        while (std::getline(input, line)) {
            if (line == "END") {
                complete = true;
                break;
            }
            const auto parts = split(line);
            Account account;
            account.number = std::stoi(parts.at(0));
            account.name = parts.at(1);
            account.address = parts.at(2);
            account.phone = parts.at(3);
            account.balance = std::stoll(parts.at(4));
            account.salt = parts.at(5);
            account.hash = parts.at(6);
            accounts_[account.number] = account;
        }
        if (!complete) throw std::runtime_error("end");
    } catch (const std::exception&) {
        // Stop here. Going on with half the accounts would overwrite the rest.
        throw BankError("The file " + file_ + " is damaged. It was not changed.");
    }
}

void Bank::save() const {
    const std::string temporary = file_ + ".tmp";
    {
        std::ofstream output(temporary, std::ios::binary | std::ios::trunc);
        output << HEADER << '\n' << nextNumber_ << '\t' << rounds_ << '\t' << adminSalt_ << '\t' << adminHash_ << '\n';
        for (const auto& item : accounts_) {
            const auto& a = item.second;
            output << a.number << '\t' << a.name << '\t' << a.address << '\t' << a.phone << '\t' << a.balance << '\t'
                   << a.salt << '\t' << a.hash << '\n';
        }
        output << "END\n";
        output.close();
        if (!output) throw BankError("The data could not be saved.");
    }
    replaceFile(temporary, file_);
}
