#include <cstdio>
#include <fstream>
#include <functional>
#include <iostream>
#include <iterator>

#include "../src/bank.hpp"
#include "../src/crypto.hpp"

static int failures = 0;

static void check(bool ok, const std::string& what) {
    if (!ok) {
        ++failures;
        std::cout << "FAIL " << what << '\n';
    }
}

static void refused(const std::string& part, const std::function<void()>& action) {
    try {
        action();
        check(false, "should be refused: " + part);
    } catch (const BankError& error) {
        check(std::string(error.what()).find(part) != std::string::npos, part + " / " + error.what());
    }
}

static const std::string FILE_NAME = "test-bank.dat";
static const std::string PASSWORD = "good-password";

static Bank fresh() {
    std::remove(FILE_NAME.c_str());
    return Bank(FILE_NAME, 2);  // few rounds keep the tests fast
}

static std::string readFile() {
    std::ifstream in(FILE_NAME, std::ios::binary);
    return {std::istreambuf_iterator<char>(in), {}};
}

static void cryptoMatchesPublishedValues() {
    using namespace crypto;
    check(hex(sha256("")) == "e3b0c44298fc1c149afbf4c8996fb92427ae41e4649b934ca495991b7852b855", "sha256 of nothing");
    check(hex(sha256("abc")) == "ba7816bf8f01cfea414140de5dae2223b00361a396177a9cb410ff61f20015ad", "sha256 abc");
    check(hex(sha256(std::string(1000000, 'a'))) == "cdc76e5c9914fb9281a1c7e284d73e67f1809a48a497200e046d39ccc7112cd0", "sha256 long");
    check(hex(hmac("Jefe", "what do ya want for nothing?")) == "5bdcc146bf60754e6a042426089575c75a003f089d2739839dec58b964ec3843", "hmac");
    check(hex(pbkdf2("password", "salt", 1)) == "120fb6cffcf8b32c43e7225256c4f837a86548c92ccc35480805987cb70be17b", "pbkdf2 1");
    check(hex(pbkdf2("password", "salt", 4096)) == "c5e478d59288c841aa530db6845c4c8d962893a001ce4e11a4963873aa98134a", "pbkdf2 4096");
    check(randomBytes(16) != randomBytes(16), "random salts differ");
}

static void moneyIsExact() {
    check(parseMoney("250") == 25000 && parseMoney("99.5") == 9950 && parseMoney("0.07") == 7, "parse");
    check(formatMoney(7) == "0.07" && formatMoney(9950) == "99.50", "format");
    for (const auto* bad : {"", "-5", "1.234", "1e5", "abc", ".5", "5.", "99999999999", "1,000"}) {
        refused("Write an amount", [&] { parseMoney(bad); });
    }
    Bank bank = fresh();
    const int number = bank.open("Demo", "", "", PASSWORD, 0);
    for (int i = 0; i < 10; ++i) bank.deposit(number, parseMoney("0.10"));
    check(bank.account(number).balance == 100, "ten times 0.10 is 1.00");
}

static void everythingSurvivesARestart() {
    {
        Bank bank = fresh();
        bank.createAdmin(PASSWORD);
        bank.open("Demo Person", "House 1, Road 2", "01000-000000", PASSWORD, 50000);
    }
    Bank bank(FILE_NAME);
    bank.loginAdmin(PASSWORD);
    const auto& account = bank.login(1001, PASSWORD);
    check(account.name == "Demo Person" && account.address == "House 1, Road 2" && account.balance == 50000, "saved fields");
    check(readFile().find(PASSWORD) == std::string::npos, "no password in the file");
}

static void amountsAreChecked() {
    Bank bank = fresh();
    const int a = bank.open("A", "", "", PASSWORD, 10000), b = bank.open("B", "", "", PASSWORD, 0);
    refused("more than zero", [&] { bank.deposit(a, -100); });
    refused("more than zero", [&] { bank.withdraw(a, 0); });
    refused("not enough", [&] { bank.withdraw(a, 10001); });
    refused("not enough", [&] { bank.transfer(a, b, 10001); });
    refused("another account", [&] { bank.transfer(a, a, 1); });
    refused("does not exist", [&] { bank.transfer(a, 9999, 1); });
    refused("too large", [&] { bank.deposit(a, Bank::MAX_BALANCE); });
    bank.transfer(a, b, 2500);
    check(bank.account(a).balance == 7500 && bank.account(b).balance == 2500, "transfer moves money");
    refused("Pay out", [&] { bank.close(a); });
}

static void wrongPasswordsLockTheAccount() {
    Bank bank = fresh();
    const int number = bank.open("A", "", "", PASSWORD, 0);
    refused("at least 8", [&] { bank.open("B", "", "", "short", 0); });
    refused("Wrong account", [&] { bank.login(9999, PASSWORD); });
    for (int i = 0; i < Bank::MAX_TRIES; ++i) refused("Wrong account", [&] { bank.login(number, "guess"); });
    refused("locked", [&] { bank.login(number, PASSWORD); });
    bank.resetPassword(number, "another-password");
    check(bank.login(number, "another-password").number == number, "reset unlocks");
}

static void accountsAreManaged() {
    Bank bank = fresh();
    const int first = bank.open("Tab\tName", "", "", PASSWORD, 0);
    check(bank.account(first).name == "Tab Name", "tabs cannot break the file");
    refused("Name is missing", [&] { bank.open("  ", "", "", PASSWORD, 0); });
    bank.edit(first, "New Name", "Dhaka", "123");
    check(bank.find("new").size() == 1 && bank.find("1001").size() == 1 && bank.find("zzz").empty(), "search");
    bank.close(first);
    check(bank.open("Next", "", "", PASSWORD, 0) == first + 1, "numbers are not reused");
}

static void aDamagedFileIsNotOverwritten() {
    {
        Bank bank = fresh();
        bank.open("A", "", "", PASSWORD, 100);
        bank.open("B", "", "", PASSWORD, 100);
    }
    const std::string half = readFile().substr(0, readFile().size() - 60);
    std::ofstream(FILE_NAME, std::ios::binary | std::ios::trunc) << half;
    refused("damaged", [] { Bank bank(FILE_NAME); });
    check(readFile() == half, "the damaged file is unchanged");
}

int main() {
    cryptoMatchesPublishedValues();
    moneyIsExact();
    everythingSurvivesARestart();
    amountsAreChecked();
    wrongPasswordsLockTheAccount();
    accountsAreManaged();
    aDamagedFileIsNotOverwritten();
    std::remove(FILE_NAME.c_str());
    std::cout << (failures == 0 ? "All tests passed.\n" : std::to_string(failures) + " failed.\n");
    return failures == 0 ? 0 : 1;
}
