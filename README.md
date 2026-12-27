# Bank Management System

A bank for the terminal, in C++17. It has customers, an admin, deposits, withdrawals and transfers, and it saves everything in one file.

[![CI](https://github.com/Athaher-Sayem/Bank-Management-Project/actions/workflows/ci.yml/badge.svg)](https://github.com/Athaher-Sayem/Bank-Management-Project/actions/workflows/ci.yml)

## How it fits together

```mermaid
flowchart TD
    U[Keyboard] --> M[main.cpp: menus]
    M --> L{Login correct?}
    L -->|three wrong tries| K[Account locked]
    L -->|yes| B[bank.cpp: rules and amounts]
    C[crypto.cpp: password hashes] --> L
    B --> N[New file, complete]
    N -->|replaces| D[(bank.dat)]
    T[Tests] --> B
    T --> C
```

## Run it

Needs CMake and a C++17 compiler. There is nothing else to install.

```bash
cmake -S . -B build
cmake --build build --config Release
./build/bank                        # Visual Studio: build\Release\bank.exe
ctest --test-dir build -C Release   # tests
```

The first start asks for an admin password. Data is kept in `bank.dat` in the current folder.

## What I learned

I wrote the first version for a course in my 2nd semester. It is still in [`legacy/`](legacy). This is what I changed, and why:

| First version | Now |
|---|---|
| Money as `double`, which cannot store 0.10 exactly | Whole poisha, so ten times 0.10 is exactly 1.00 |
| Passwords saved as plain text | Salted hashes (PBKDF2 with SHA-256) |
| Anyone could see a balance or deposit without a password | Every customer action needs a login, and three wrong tries lock the account until a reset or restart |
| A negative deposit was accepted | Amounts are checked |
| A name with a space broke the saved file | Fields are separated by tabs |
| Closing the program while saving could lose all accounts | The new file replaces the old one only when it is complete |

`bank.cpp` holds the rules and never reads the keyboard, so the tests can use it directly.

I wrote SHA-256 and PBKDF2 myself to understand them, and the tests compare them with published values. A real product should use a known library. This is a learning project: do not keep real money or real people's data in it.

## Licence

[MIT](LICENSE).
