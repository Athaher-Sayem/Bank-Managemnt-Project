#pragma once
#include <cstdint>
#include <map>
#include <stdexcept>
#include <string>
#include <vector>

// Money is counted in whole poisha. Decimal types like double cannot store 0.10 exactly.
using Money = std::int64_t;

Money parseMoney(const std::string& text);
std::string formatMoney(Money amount);

// A rule was broken. The message is written for the person at the keyboard.
struct BankError : std::runtime_error {
    using std::runtime_error::runtime_error;
};

struct Account {
    int number = 0;
    std::string name, address, phone;
    Money balance = 0;
    std::string salt, hash;
};

// All rules of the bank. It never reads the keyboard or prints.
class Bank {
public:
    static constexpr int MAX_TRIES = 3;
    static constexpr std::size_t MIN_PASSWORD = 8;
    static constexpr Money MAX_BALANCE = 1'000'000'000'00;

    explicit Bank(std::string file, std::uint32_t passwordRounds = 200'000);

    bool hasAdmin() const { return !adminHash_.empty(); }
    void createAdmin(const std::string& password);
    void loginAdmin(const std::string& password);

    int open(const std::string& name, const std::string& address, const std::string& phone,
             const std::string& password, Money firstDeposit);
    void edit(int number, const std::string& name, const std::string& address, const std::string& phone);
    void resetPassword(int number, const std::string& password);  // also unlocks the account
    void close(int number);
    std::vector<Account> find(const std::string& text) const;  // empty text finds all

    const Account& login(int number, const std::string& password);
    void deposit(int number, Money amount);
    void withdraw(int number, Money amount);
    void transfer(int from, int to, Money amount);
    const Account& account(int number) const;

private:
    void load();
    void save() const;
    Account& get(int number);
    // Changes a copy first, so a failed save never leaves memory and file different.
    template <class Change> void commit(Change change);
    std::string hash(const std::string& password, const std::string& salt) const;
    static void checkPassword(const std::string& password);

    std::string file_;
    std::uint32_t rounds_;
    std::map<int, Account> accounts_;
    int nextNumber_ = 1001;
    std::string adminSalt_, adminHash_;
    std::map<int, int> failures_;  // number 0 is the admin
};
