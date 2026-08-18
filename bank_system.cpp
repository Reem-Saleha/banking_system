/* -------------------------------------------------------------------------
 * BANKING SYSTEM AND ATM SIMULATION - console program
 * Reem Saleha (513059) and Menhail Zaheer (502881)
 *
 * This file is the CONSOLE FRONT-END only. It asks the questions, prints the
 * answers and draws the menus. It contains no banking rules at all.
 *
 * Every rule, the Account structure, the validation helpers and all the file
 * handling live in bank_core.h. The web front-end (bank_gui.cpp, a bonus
 * feature) includes that same header, so both programs share exactly one
 * copy of the logic and work on the same accounts.txt and transactions.txt.
 *
 *      bank_core.h  ->  bank_system.cpp   (this file - console menus)
 *                   ->  bank_gui.cpp      (web front-end, bonus)
 *
 * HOW TO BUILD
 *   g++ -std=c++17 bank_system.cpp -o bank
 *
 * HOW TO RUN
 *   bank.exe        (Windows)        ./bank      (Linux)
 *
 * Admin password: admin123
 *--------------------------------------------------------------------------*/

#include "bank_core.h"     // struct Account, class Bank, the rules, the files

/* -------------------------------------------------------------------------
 *  SHOWING A RESULT
 *  Every operation in class Bank gives back a Result. This one small
 *  function turns it into a line on the screen, so the wording of a message
 *  is written once in the core and simply printed here.
 *--------------------------------------------------------------------------*/
void showResult(const Result& r) {
    if (r.ok) {
        cout << "\n  [OK] " << r.msg << "\n";
    } else {
        cout << "\n  [!] " << r.msg << "\n";
    }
}

/* -------------------------------------------------------------------------
 *  ADMIN SCREENS
 *  Each one asks the questions, then hands the answers to class Bank.
 *--------------------------------------------------------------------------*/

// Asks for the details of a new account and sends them to the bank.
void askCreateAccount(Bank& bank) {
    cout << "\n  === CREATE A NEW ACCOUNT ===\n";
    cout << "  (type the details below)\n\n";

    string name = readLine("  Customer name            : ");
    string cnic = readCnic("  CNIC (13 digits, no dash): ");

    cout << "\n  Account type:\n";
    cout << "    1. Current\n";
    cout << "    2. Savings  (earns profit)\n";
    int typeChoice = readInt("  Choose 1 or 2            : ", 1, 2);
    string accType = (typeChoice == 1) ? CURRENT : SAVINGS;

    int pin = readPin("  4 digit PIN              : ");

    // Keep asking until the deposit is big enough, so the customer does not
    // have to type every detail again. class Bank checks this rule properly
    // as well - this loop is only here to be kind to the person typing.
    double deposit = 0.0;
    while (true) {
        deposit = readMoney("  Opening deposit          : ");
        if (deposit < MIN_DEPOSIT) {
            cout << "  [!] The opening deposit must be at least "
                 << moneyToText(MIN_DEPOSIT) << ".\n";
            continue;
        }
        break;
    }

    // The bank checks every rule and tells us what happened.
    Result r = bank.createAccount(name, cnic, accType, pin, deposit);
    showResult(r);

    if (r.ok) {
        cout << "  Please note the account number down - it is needed to log in.\n";
    }
}

// Prints every account in a neat table, sorted by account number.
void askViewAllAccounts(Bank& bank) {
    cout << "\n  === ALL ACCOUNTS ===\n\n";

    int howMany = bank.getAccountCount();
    if (howMany == 0) {
        cout << "  There are no accounts yet. Use option 1 to create one.\n";
        return;
    }

    // Take a copy of the list so sorting it does not disturb the real one.
    vector<Account> listing;
    for (int i = 0; i < howMany; i++) {
        listing.push_back(bank.getAccount(i));
    }
    for (size_t i = 0; i < listing.size(); i++) {
        for (size_t j = i + 1; j < listing.size(); j++) {
            if (listing[j].accNo < listing[i].accNo) {
                Account temp = listing[i];
                listing[i] = listing[j];
                listing[j] = temp;
            }
        }
    }

    cout << "  " << left  << setw(10) << "ACC NO"
                  << left  << setw(22) << "NAME"
                  << left  << setw(10) << "TYPE"
                  << right << setw(14) << "BALANCE"
                  << "   " << left << setw(8) << "STATUS" << "\n";
    printDivider(66);

    double total = 0.0;
    int lockedCount = 0;

    for (size_t i = 0; i < listing.size(); i++) {
        string shortName = listing[i].name;
        if (shortName.length() > 20) {
            shortName = shortName.substr(0, 19) + ".";
        }
        cout << "  " << left  << setw(10) << listing[i].accNo
                      << left  << setw(22) << shortName
                      << left  << setw(10) << listing[i].accType
                      << right << setw(14) << fixed << setprecision(2)
                                           << listing[i].balance
                      << "   " << left << setw(8) << listing[i].status << "\n";
        total += listing[i].balance;
        if (listing[i].status == LOCKED) {
            lockedCount++;
        }
    }

    printDivider(66);
    cout << "  Accounts: " << listing.size()
         << "   |   Locked: " << lockedCount
         << "   |   Total money held: " << moneyToText(total) << "\n";
}

// Prints the full details of one account.
void printDetails(const Account& a) {
    printDivider(46);
    cout << "  Account number    : " << a.accNo << "\n";
    cout << "  Name              : " << a.name << "\n";
    cout << "  CNIC              : " << a.cnic << "\n";
    cout << "  Account type      : " << a.accType << "\n";
    cout << "  PIN               : ****  (hidden on purpose)\n";
    cout << "  Balance           : " << moneyToText(a.balance) << "\n";
    cout << "  Status            : " << a.status << "\n";
    cout << "  Wrong PIN tries   : " << a.tries << " of " << MAX_TRIES << "\n";
    cout << "  Withdrawn today   : " << moneyToText(a.takenToday)
         << " of " << moneyToText(DAILY_LIMIT) << "\n";
    printDivider(46);
}

// Searches for one account by its number and shows its full details.
void askSearchAccount(Bank& bank) {
    cout << "\n  === SEARCH FOR AN ACCOUNT ===\n\n";

    if (bank.getAccountCount() == 0) {
        cout << "  There are no accounts to search.\n";
        return;
    }

    long wanted = readAccNo("  Account number to find: ");
    int index = bank.findByAccNo(wanted);       // the SHARED search

    if (index == -1) {
        cout << "\n  [!] No account with number " << wanted << " was found.\n";
        return;
    }
    cout << "\n  [OK] Account found.\n";
    printDetails(bank.getAccount(index));
}

// Changes a customer's name, CNIC or account type.
void askUpdateAccount(Bank& bank) {
    cout << "\n  === UPDATE CUSTOMER DETAILS ===\n\n";

    if (bank.getAccountCount() == 0) {
        cout << "  There are no accounts to update.\n";
        return;
    }

    long wanted = readAccNo("  Account number to update: ");
    int index = bank.findByAccNo(wanted);
    if (index == -1) {
        cout << "\n  [!] No account with number " << wanted << " was found.\n";
        return;
    }

    printDetails(bank.getAccount(index));
    cout << "\n  What do you want to change?\n";
    cout << "    1. Name\n";
    cout << "    2. CNIC\n";
    cout << "    3. Account type\n";
    cout << "    4. Back (change nothing)\n";
    int choice = readInt("  Choose 1 - 4: ", 1, 4);

    if (choice == 4) {
        cout << "  Nothing was changed.\n";
        return;
    }

    if (choice == 1) {
        showResult(bank.updateName(wanted, readLine("  New name: ")));
    } else if (choice == 2) {
        showResult(bank.updateCnic(wanted, readCnic("  New CNIC (13 digits): ")));
    } else {
        cout << "    1. Current\n";
        cout << "    2. Savings\n";
        int typeChoice = readInt("  Choose 1 or 2: ", 1, 2);
        showResult(bank.updateType(wanted, (typeChoice == 1) ? CURRENT : SAVINGS));
    }
}

// Removes an account after the admin confirms.
void askDeleteAccount(Bank& bank) {
    cout << "\n  === DELETE AN ACCOUNT ===\n\n";

    if (bank.getAccountCount() == 0) {
        cout << "  There are no accounts to delete.\n";
        return;
    }

    long wanted = readAccNo("  Account number to delete: ");
    int index = bank.findByAccNo(wanted);
    if (index == -1) {
        cout << "\n  [!] No account with number " << wanted << " was found.\n";
        return;
    }

    Account a = bank.getAccount(index);
    printDetails(a);

    if (a.balance > 0.0) {
        cout << "\n  [!] Warning: this account still holds "
             << moneyToText(a.balance) << ".\n";
    }
    if (!readYesNo("\n  Really delete this account? (y/n): ")) {
        cout << "  Delete cancelled. Nothing was changed.\n";
        return;
    }

    showResult(bank.deleteAccount(wanted));
}

// Unlocks an account that locked itself after too many wrong PINs.
void askUnlockAccount(Bank& bank) {
    cout << "\n  === UNLOCK AN ACCOUNT ===\n\n";

    // Show which accounts are actually locked, so the admin knows what to type.
    int lockedFound = 0;
    for (int i = 0; i < bank.getAccountCount(); i++) {
        Account a = bank.getAccount(i);
        if (a.status == LOCKED) {
            if (lockedFound == 0) {
                cout << "  Locked accounts at the moment:\n";
            }
            cout << "    - " << a.accNo << "  (" << a.name << ")\n";
            lockedFound++;
        }
    }
    if (lockedFound == 0) {
        cout << "  Good news - no account is locked right now.\n";
        return;
    }
    cout << "\n";

    showResult(bank.unlockAccount(readAccNo("  Account number to unlock: ")));
}

// BONUS (savings profit): pays profit into every active savings account.
void askApplyProfit(Bank& bank) {
    cout << "\n  === APPLY PROFIT TO SAVINGS ACCOUNTS ===\n\n";
    cout << "  Profit rate: " << (PROFIT_RATE * 100) << "%\n\n";

    if (!readYesNo("  Apply the profit now? (y/n): ")) {
        cout << "  Cancelled. No profit was applied.\n";
        return;
    }

    int paidCount = 0;
    double totalPaid = 0.0;
    Result r = bank.applyProfit(paidCount, totalPaid);
    showResult(r);

    if (r.ok) {
        cout << "\n  " << left  << setw(10) << "ACC NO"
                        << left  << setw(22) << "NAME"
                        << right << setw(16) << "NEW BALANCE" << "\n";
        printDivider(50);
        for (int i = 0; i < bank.getAccountCount(); i++) {
            Account a = bank.getAccount(i);
            if (a.accType == SAVINGS && a.status == ACTIVE) {
                string shortName = a.name;
                if (shortName.length() > 20) {
                    shortName = shortName.substr(0, 19) + ".";
                }
                cout << "  " << left  << setw(10) << a.accNo
                              << left  << setw(22) << shortName
                              << right << setw(16) << fixed << setprecision(2)
                                                   << a.balance << "\n";
            }
        }
        printDivider(50);
    }
}

// BONUS (ATM cash inventory): how much cash is left inside the machine.
void askShowAtmCash(Bank& bank) {
    cout << "\n  === ATM CASH INVENTORY ===\n\n";
    cout << "  Cash inside the machine : " << moneyToText(bank.getAtmCash()) << "\n";
    cout << "  Machine was loaded with : " << moneyToText(START_CASH) << "\n";

    if (bank.getAtmCash() <= 0.0) {
        cout << "\n  [!] The machine is empty - no withdrawals are possible.\n";
    } else if (bank.getAtmCash() < DAILY_LIMIT) {
        cout << "\n  [i] Less than one full daily limit is left.\n";
    }
}

/* -------------------------------------------------------------------------
 *  ATM SCREENS
 *--------------------------------------------------------------------------*/

// Asks for the account number and PIN and returns the position, or -1.
// The bank counts the wrong tries and locks the account itself, so this
// screen simply keeps asking until the bank says stop.
int askLogin(Bank& bank) {
    cout << "\n  Please enter your card details.\n\n";

    long accNo = readAccNo("  Account number : ");

    while (true) {
        int pin = readPin("  4 digit PIN    : ");
        string msg;
        int index = bank.login(accNo, pin, msg);

        if (index != -1) {
            cout << "\n  [OK] " << msg << "\n";
            return index;
        }
        cout << "\n  [!] " << msg << "\n";

        // Stop asking once the account is locked or does not exist.
        int where = bank.findByAccNo(accNo);
        if (where == -1 || bank.getAccount(where).status == LOCKED) {
            return -1;
        }
        cout << "\n";
    }
}

// Shows the customer their own balance and daily limit left.
void askCheckBalance(Bank& bank, int index) {
    Account a = bank.getAccount(index);

    cout << "\n  === BALANCE ENQUIRY ===\n";
    printDivider(46);
    cout << "  Account number   : " << a.accNo << "\n";
    cout << "  Account holder   : " << a.name << "\n";
    cout << "  Account type     : " << a.accType << "\n";
    cout << "  CURRENT BALANCE  : " << moneyToText(a.balance) << "\n";
    printDivider(46);
    cout << "  Withdrawn today  : " << moneyToText(a.takenToday)
         << " of " << moneyToText(DAILY_LIMIT) << "\n";
    cout << "  Still allowed    : " << moneyToText(bank.stillAllowedToday(index)) << "\n";
    cout << "  Date and time    : " << nowText() << "\n";
}

// Puts money into the customer's own account.
void askDeposit(Bank& bank, int index) {
    cout << "\n  === DEPOSIT MONEY ===\n\n";
    cout << "  Balance before : " << moneyToText(bank.getAccount(index).balance) << "\n\n";

    double amount = readMoney("  Amount to deposit: ");
    if (!readYesNo("  Deposit " + moneyToText(amount) + "? (y/n): ")) {
        cout << "  Deposit cancelled. Nothing was changed.\n";
        return;
    }
    showResult(bank.deposit(index, amount));
}

// Takes money out. The three rules are checked inside class Bank.
void askWithdraw(Bank& bank, int index) {
    cout << "\n  === WITHDRAW MONEY ===\n\n";
    cout << "  Balance          : " << moneyToText(bank.getAccount(index).balance) << "\n";
    cout << "  Daily limit left : " << moneyToText(bank.stillAllowedToday(index)) << "\n";
    cout << "  Cash in machine  : " << moneyToText(bank.getAtmCash()) << "\n\n";

    double amount = readMoney("  Amount to withdraw: ");
    if (!readYesNo("  Withdraw " + moneyToText(amount) + "? (y/n): ")) {
        cout << "  Withdrawal cancelled. Nothing was changed.\n";
        return;
    }

    string receiptFile;
    Result r = bank.withdraw(index, amount, receiptFile);
    showResult(r);

    if (r.ok && !receiptFile.empty()) {
        cout << "  A receipt has been printed to " << receiptFile << "\n";
    }
}

// Moves money to another account.
// BONUS (OTP): large transfers need a one time password. The code is shown
// on the screen here, because how a code reaches the customer is a screen
// job, not a banking rule.
void askTransfer(Bank& bank, int index) {
    cout << "\n  === TRANSFER MONEY ===\n\n";
    cout << "  Your balance : " << moneyToText(bank.getAccount(index).balance) << "\n\n";

    long toAccNo = readAccNo("  Receiver's account number: ");
    int receiver = bank.findByAccNo(toAccNo);
    if (receiver != -1) {
        cout << "  Receiver     : " << bank.getAccount(receiver).name << "\n\n";
    }

    double amount = readMoney("  Amount to transfer: ");

    if (amount > OTP_LIMIT) {
        int otp = 100000 + (rand() % 900000);      // a random 6 digit number

        cout << "\n  [i] This transfer is above " << moneyToText(OTP_LIMIT)
             << " so it needs a one time password.\n";
        printDivider(46);
        cout << "   SMS to the customer: your OTP is " << otp << "\n";
        printDivider(46);

        int typedOtp = readInt("  Enter the 6 digit OTP: ", 100000, 999999);
        if (typedOtp != otp) {
            cout << "\n  [!] Wrong OTP. The transfer has been cancelled and no "
                 << "money was moved.\n";
            bank.audit("TRANSFER CANCELLED - wrong OTP on account " +
                       numToText(bank.getAccount(index).accNo));
            return;
        }
        cout << "  [OK] OTP accepted.\n";
    }

    if (!readYesNo("  Send " + moneyToText(amount) + "? (y/n): ")) {
        cout << "  Transfer cancelled. Nothing was changed.\n";
        return;
    }

    showResult(bank.transfer(index, toAccNo, amount));
}

// Lets the customer set a new PIN after checking the old one.
void askChangePin(Bank& bank, int index) {
    cout << "\n  === CHANGE PIN ===\n\n";

    int oldPin = readPin("  Enter your CURRENT PIN : ");
    int newPin = readPin("  Enter your NEW PIN     : ");
    int confirmPin = readPin("  Type the NEW PIN again : ");

    // Asking twice catches typos before the PIN is changed.
    if (confirmPin != newPin) {
        cout << "\n  [!] The two new PINs do not match. The PIN was not changed.\n";
        return;
    }
    showResult(bank.changePin(index, oldPin, newPin));
}

// BONUS (transaction filter): the customer's own mini statement.
void askMyTxns(Bank& bank, int index) {
    cout << "\n  === MINI STATEMENT ===\n\n";

    cout << "  Which transactions would you like to see?\n";
    cout << "    1. All of them\n";
    cout << "    2. Deposits only\n";
    cout << "    3. Withdrawals only\n";
    cout << "    4. Transfers only\n";
    int choice = readInt("  Choose 1 - 4: ", 1, 4);

    string filter = "all";
    if (choice == 2) filter = "deposit";
    if (choice == 3) filter = "withdraw";
    if (choice == 4) filter = "transfer";

    Account a = bank.getAccount(index);
    vector< vector<string> > rows = bank.getTxns(a.accNo, filter);

    cout << "\n  Account " << a.accNo << " - " << a.name << "\n";
    cout << "  " << left  << setw(11) << "TXN ID"
                  << left  << setw(15) << "TYPE"
                  << right << setw(12) << "AMOUNT"
                  << "   " << left << setw(21) << "DATE AND TIME"
                  << right << setw(13) << "BALANCE" << "\n";
    printDivider(76);

    for (size_t i = 0; i < rows.size(); i++) {
        double amount  = 0.0;
        double balance = 0.0;
        stringstream amtStream(rows[i][3]);   amtStream >> amount;
        stringstream balStream(rows[i][5]);   balStream >> balance;

        cout << "  " << left  << setw(11) << rows[i][0]
                      << left  << setw(15) << rows[i][2]
                      << right << setw(12) << fixed << setprecision(2) << amount
                      << "   " << left << setw(21) << rows[i][4]
                      << right << setw(13) << balance << "\n";
    }

    printDivider(76);
    if (rows.empty()) {
        cout << "  No transactions of that kind were found for this account.\n";
    } else {
        cout << "  " << rows.size() << " transaction(s) shown.  "
             << "Current balance: " << moneyToText(a.balance) << "\n";
    }
}

/* -------------------------------------------------------------------------
 *  SECTION 6 - THE MENU LAYERS
 *  These only draw the screen and check permissions. All the real work is
 *  done by class Bank in bank_core.h.
 *--------------------------------------------------------------------------*/

/* Draws the Bank Administration menu and keeps showing it until the admin
   chooses to go back. */
void adminMenu(Bank& bank) {
    // Simple permission check so a customer cannot walk into the admin module.
    cout << "\n  === BANK ADMINISTRATION - STAFF ONLY ===\n\n";
    string password = readLine("  Admin password: ");
    if (password != ADMIN_PW) {
        cout << "\n  [!] Wrong password. Going back to the main menu.\n";
        bank.audit("FAILED ADMIN LOGIN ATTEMPT");
        pressEnter();
        return;
    }
    cout << "\n  [OK] Welcome, administrator.\n";
    bank.audit("ADMIN LOGGED IN");

    bool keepGoing = true;
    while (keepGoing) {
        cout << "\n";
        printDivider(46);
        cout << "        BANK ADMINISTRATION MENU\n";
        printDivider(46);
        cout << "    1. Create a new account\n";
        cout << "    2. View all accounts\n";
        cout << "    3. Search for an account\n";
        cout << "    4. Update customer details\n";
        cout << "    5. Delete an account\n";
        cout << "    6. Unlock a locked account\n";
        cout << "    7. Apply profit to savings accounts   (bonus)\n";
        cout << "    8. Check ATM cash inventory           (bonus)\n";
        cout << "    0. Back to the main menu\n";
        printDivider(46);
        cout << "    Accounts on file: " << bank.getAccountCount() << "\n";

        int choice = readInt("\n  Choose an option (0 - 8): ", 0, 8);

        switch (choice) {
            case 1: askCreateAccount(bank);   pressEnter(); break;
            case 2: askViewAllAccounts(bank); pressEnter(); break;
            case 3: askSearchAccount(bank);   pressEnter(); break;
            case 4: askUpdateAccount(bank);   pressEnter(); break;
            case 5: askDeleteAccount(bank);   pressEnter(); break;
            case 6: askUnlockAccount(bank);   pressEnter(); break;
            case 7: askApplyProfit(bank);     pressEnter(); break;
            case 8: askShowAtmCash(bank);     pressEnter(); break;
            case 0:
                cout << "\n  Leaving the administration module.\n";
                bank.audit("ADMIN LOGGED OUT");
                keepGoing = false;
                break;
        }
    }
}

/* Draws the ATM Customer menu. The customer must log in first, then every
   option calls a Bank operation. */
void atmMenu(Bank& bank) {
    cout << "\n  === ATM - CUSTOMER LOGIN ===\n";

    if (bank.getAccountCount() == 0) {
        cout << "\n  [!] There are no accounts yet. Ask the admin to open one first.\n";
        pressEnter();
        return;
    }

    int index = askLogin(bank);      // -1 means the login did not work
    if (index == -1) {
        pressEnter();
        return;
    }

    bool keepGoing = true;
    while (keepGoing) {
        cout << "\n";
        printDivider(46);
        cout << "        ATM MENU - account " << bank.getAccount(index).accNo << "\n";
        printDivider(46);
        cout << "    1. Check balance\n";
        cout << "    2. Deposit money\n";
        cout << "    3. Withdraw money\n";
        cout << "    4. Transfer money\n";
        cout << "    5. Change PIN\n";
        cout << "    6. View my transactions (mini statement)\n";
        cout << "    0. Log out\n";
        printDivider(46);

        int choice = readInt("\n  Choose an option (0 - 6): ", 0, 6);

        switch (choice) {
            case 1: askCheckBalance(bank, index); pressEnter(); break;
            case 2: askDeposit(bank, index);      pressEnter(); break;
            case 3: askWithdraw(bank, index);     pressEnter(); break;
            case 4: askTransfer(bank, index);     pressEnter(); break;
            case 5: askChangePin(bank, index);    pressEnter(); break;
            case 6: askMyTxns(bank, index);       pressEnter(); break;
            case 0:
                cout << "\n  Thank you for banking with us. Please take your card.\n";
                keepGoing = false;
                break;
        }
    }
}

/* -------------------------------------------------------------------------
 *  SECTION 7 - MAIN
 *  Shows the front menu and sends the user to the Admin module or the ATM.
 *--------------------------------------------------------------------------*/
int main() {
    // Used by the OTP bonus feature so the code is different each run.
    srand((unsigned int)time(0));

    // Creating the Bank object loads accounts.txt, atm_cash.txt and the last
    // transaction number, so the data from the previous run comes straight back.
    Bank bank;

    cout << "\n";
    printDivider(52);
    cout << "        BANKING SYSTEM AND ATM SIMULATION\n";
    cout << "        Fundamentals of Programming in C++\n";
    printDivider(52);
    cout << "  Loaded " << bank.getAccountCount()
         << " account(s) from " << ACC_FILE << ".\n";

    bool running = true;
    while (running) {
        cout << "\n";
        printDivider(46);
        cout << "                MAIN MENU\n";
        printDivider(46);
        cout << "    1. Bank Administration  (staff)\n";
        cout << "    2. ATM Customer         (account holder)\n";
        cout << "    0. Exit the program\n";
        printDivider(46);

        int choice = readInt("\n  Choose an option (0 - 2): ", 0, 2);

        switch (choice) {
            case 1: adminMenu(bank); break;
            case 2: atmMenu(bank);   break;
            case 0:
                cout << "\n  All data has been saved. Goodbye!\n\n";
                running = false;
                break;
        }
    }

    return 0;
}
