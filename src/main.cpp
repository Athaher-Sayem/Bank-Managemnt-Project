#include <functional>
#include <iostream>
#include <string>
#include <vector>

#include "bank.hpp"
#ifdef _WIN32
#include <windows.h>
#else
#include <termios.h>
#include <unistd.h>
#endif

namespace {

struct EndOfInput {};

std::string ask(const std::string& label) {
    std::cout << label << ": " << std::flush;
    std::string line;
    if (!std::getline(std::cin, line)) throw EndOfInput();
    if (!line.empty() && line.back() == '\r') line.pop_back();
    return line;
}

// Hides what is typed. If the input is not a terminal, nothing changes.
std::string askPassword(const std::string& label) {
#ifdef _WIN32
    const HANDLE input = GetStdHandle(STD_INPUT_HANDLE);
    DWORD mode = 0;
    const bool terminal = GetConsoleMode(input, &mode) != 0;
    if (terminal) SetConsoleMode(input, mode & ~DWORD(ENABLE_ECHO_INPUT));
    const std::string result = ask(label);
    if (terminal) SetConsoleMode(input, mode);
#else
    termios mode{};
    const bool terminal = tcgetattr(STDIN_FILENO, &mode) == 0;
    termios hidden = mode;
    hidden.c_lflag &= ~tcflag_t(ECHO);
    if (terminal) tcsetattr(STDIN_FILENO, TCSANOW, &hidden);
    const std::string result = ask(label);
    if (terminal) tcsetattr(STDIN_FILENO, TCSANOW, &mode);
#endif
    if (terminal) std::cout << '\n';
    return result;
}

int askNumber(const std::string& label) {
    while (true) {
        const std::string text = ask(label);
        if (!text.empty() && text.size() < 9 && text.find_first_not_of("0123456789") == std::string::npos) {
            return std::stoi(text);
        }
        std::cout << "Enter a number.\n";
    }
}

int choose(const std::vector<std::string>& options) {
    std::cout << '\n';
    for (std::size_t i = 0; i < options.size(); ++i) std::cout << i + 1 << ". " << options[i] << '\n';
    while (true) {
        const int choice = askNumber("Choose");
        if (choice >= 1 && choice <= int(options.size())) return choice;
        std::cout << "Choose a number from 1 to " << options.size() << ".\n";
    }
}

void attempt(const std::function<void()>& action) {
    try {
        action();
    } catch (const BankError& error) {
        std::cout << error.what() << '\n';
    }
}

void adminMenu(Bank& bank) {
    while (true) {
        const int choice = choose({"Find accounts", "Open an account", "Edit an account", "Reset a password", "Close an account", "Log out"});
        if (choice == 6) return;
        attempt([&] {
            if (choice == 1) {
                const auto found = bank.find(ask("Name or number (empty for all)"));
                for (const auto& a : found) {
                    std::cout << a.number << "  " << a.name << "  " << a.phone << "  " << formatMoney(a.balance) << " TK\n";
                }
                if (found.empty()) std::cout << "No accounts found.\n";
            } else if (choice == 2) {
                const auto name = ask("Name"), address = ask("Address"), phone = ask("Phone");
                const auto password = askPassword("Password");
                std::cout << "Opened. The account number is " << bank.open(name, address, phone, password, parseMoney(ask("First deposit"))) << ".\n";
            } else if (choice == 3) {
                const int number = askNumber("Account number");
                std::cout << "Now: " << bank.account(number).name << '\n';
                const auto name = ask("New name"), address = ask("New address"), phone = ask("New phone");
                bank.edit(number, name, address, phone);
                std::cout << "Saved.\n";
            } else if (choice == 4) {
                const int number = askNumber("Account number");
                bank.resetPassword(number, askPassword("New password"));
                std::cout << "Saved.\n";
            } else {
                bank.close(askNumber("Account number"));
                std::cout << "Closed.\n";
            }
        });
    }
}

void customerMenu(Bank& bank, int number) {
    while (true) {
        std::cout << "\nBalance: " << formatMoney(bank.account(number).balance) << " TK\n";
        const int choice = choose({"Deposit", "Withdraw", "Send money", "Log out"});
        if (choice == 4) return;
        attempt([&] {
            if (choice == 1) bank.deposit(number, parseMoney(ask("Amount")));
            if (choice == 2) bank.withdraw(number, parseMoney(ask("Amount")));
            if (choice == 3) {
                const int to = askNumber("To account");
                bank.transfer(number, to, parseMoney(ask("Amount")));
            }
            std::cout << "Done.\n";
        });
    }
}

}  // namespace

int main(int argc, char** argv) {
    try {
        Bank bank(argc > 1 ? argv[1] : "bank.dat");
        std::cout << "DIU BANK\n";
        while (!bank.hasAdmin()) {
            std::cout << "\nChoose a password for the admin.\n";
            attempt([&] { bank.createAdmin(askPassword("Password")); });
        }
        while (true) {
            const int choice = choose({"Customer", "Admin", "Exit"});
            if (choice == 3) return 0;
            attempt([&] {
                if (choice == 1) {
                    const int number = askNumber("Account number");
                    std::cout << "Welcome, " << bank.login(number, askPassword("Password")).name << ".\n";
                    customerMenu(bank, number);
                } else {
                    bank.loginAdmin(askPassword("Password"));
                    adminMenu(bank);
                }
            });
        }
    } catch (const EndOfInput&) {
        std::cout << '\n';
        return 0;
    } catch (const std::exception& error) {
        std::cerr << error.what() << '\n';
        return 1;
    }
}
