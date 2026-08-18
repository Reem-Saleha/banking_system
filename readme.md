# Banking System

A console-based banking application in C++ with an optional web front-end. All banking rules live in a single shared header, so both front-ends behave identically.

## Features

**Admin**
- Create, search, update, and delete accounts
- View all accounts in a sorted table
- Unlock accounts locked by failed PIN attempts
- Apply profit to savings accounts
- View ATM cash inventory

**ATM (customer)**
- PIN login with automatic lock after 3 failed attempts
- Check balance and remaining daily withdrawal allowance
- Deposit, withdraw, and transfer between accounts
- OTP confirmation for transfers above the OTP limit
- Change PIN
- Mini statement with filtering

**Extras**
- Receipt file written for every withdrawal
- Audit log of non-monetary events (create, delete, unlock, failed admin login)
- ATM cash inventory that limits withdrawals
- PINs obfuscated in the data file (offset, not encryption)

## Project structure

```
bank_core.h        all banking rules, file I/O, and class Bank
bank_system.cpp    console front-end (menus)      -> bank.exe
bank_gui.cpp       web front-end (bonus)          -> bankgui.exe
```

Both front-ends include `bank_core.h` and call the same operations. Neither contains any banking logic — they only collect input and display results.

## Build

Requires a C++17 compiler (g++ / MinGW on Windows).

```bash
g++ -std=c++17 bank_system.cpp -o bank
g++ -std=c++17 bank_gui.cpp -o bankgui -lws2_32
```

The web front-end uses Winsock (`-lws2_32`) and is **Windows only**. The console program is portable.

## Run

**Console:**
```bash
./bank
```

**Web:**
```bash
./bankgui
```
Then open <http://localhost:8080> in a browser.

Admin password: `admin123`

## Data files

Created automatically on first run, in the working directory:

| File | Contents | Write mode |
|---|---|---|
| `accounts.txt` | one line per account, `\|`-separated | rewritten on every change |
| `transactions.txt` | transaction history | append only |
| `audit_log.txt` | non-monetary events | append only |
| `atm_cash.txt` | cash remaining in the machine | rewritten |
| `receipt_<acc>_<txn>.txt` | one receipt per withdrawal | created per withdrawal |

Accounts are rewritten because balances change; transactions and audit entries are history and are only appended.

## Configuration

All business rules are named constants at the top of `bank_core.h`. Changing one changes both front-ends:

| Constant | Default | Meaning |
|---|---|---|
| `MIN_DEPOSIT` | 10000 | minimum opening deposit |
| `DAILY_LIMIT` | 100000 | maximum withdrawn per day |
| `MAX_TRIES` | 3 | wrong PINs before auto-lock |
| `PROFIT_RATE` | 0.10 | profit rate on savings |
| `OTP_LIMIT` | 30000 | transfers above this need an OTP |
| `START_CASH` | 200000 | initial ATM cash |
| `CNIC_LEN` | 13 | CNIC digit count |

## Design notes

- **Single source of rules.** Every rule is checked in `bank_core.h` only. The daily-limit check appears in exactly one place.
- **`Result` return type.** Operations return `{ bool ok; string msg; }` instead of printing, so the same operation works for a console (`cout`) and a browser (JSON). Both front-ends show identical wording.
- **Encapsulation.** `class Bank` keeps `accounts` private; balances can only change through an operation, and every operation saves immediately. `getAccount()` returns a copy so screens can read but not modify.
- **Input validation.** No raw `cin >>`. Every prompt goes through a `read...()` helper that reads a whole line and loops until the input is valid, so bad input can never put the stream into an error state.
- **Corrupt-line tolerance.** `loadAccounts()` skips any line that does not have exactly 9 fields rather than failing.
- **Daily limit across restarts.** On login, today's withdrawals are re-summed from `transactions.txt`, so the limit survives a restart and resets on a new day.
- **Transfers write two transaction lines** (one per account) so the entry appears on both statements.

## Known limitations

- The web front-end is Windows-only and handles one connection at a time; it is a demonstration server, not a production one.
- PIN obfuscation uses a fixed offset stored in the source. It prevents casual reading of the data file but is not encryption — a real system would store a one-way hash.
- Hidden (masked) PIN entry is not implemented, as it requires OS-specific console code.
