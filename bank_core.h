#ifndef BANK_CORE_H
#define BANK_CORE_H

/* -------------------------------------------------------------------------
 * BANK_CORE.H - the shared heart of the project
 *
 * Everything that IS the bank lives in this one file:
 *   the business rules (the constants), struct Account, the validation
 *   helpers, and class Bank with all the file handling and all the money
 *   operations.
 *
 * Two different front-ends include this header:
 *   bank_system.cpp   the console program (adminMenu / atmMenu)
 *   bank_gui.cpp      the web front-end   (bonus feature)
 *
 * Because the rules are written HERE and only here, the two front-ends can
 * never disagree. Changing the daily limit, or fixing a bug in withdraw(),
 * changes it for both programs at the same time.
 *
 * #ifndef BANK_CORE_H at the top and #endif at the bottom are an "include
 * guard". They stop the compiler reading this file twice by accident.
 *--------------------------------------------------------------------------*/

#include <iostream>
#include <fstream>      // ifstream, ofstream (file handling)
#include <sstream>      // stringstream (breaking a line into fields)
#include <string>
#include <vector>       // vector<Account>
#include <iomanip>      // setw, setprecision (neat tables)
#include <ctime>        // time, localtime, strftime (date and time)
#include <limits>       // numeric_limits (clearing bad input)
#include <algorithm>    // sort (used when listing accounts)
#include <cstdlib>      // rand, srand (used by the OTP bonus feature)

using namespace std;

/* -------------------------------------------------------------------------
 * All the business rules live here so they are easy to find and to explain.
 * And they are written as constant so that cant be changed by accident .
 * Easy to rename them there instead of all the places in the code manually one by one
 *--------------------------------------------------------------------------*/

const string ACC_FILE      = "accounts.txt";
const string TXN_FILE  = "transactions.txt";
const string LOG_FILE         = "audit_log.txt";
const string CASH_FILE      = "atm_cash.txt";

const long   FIRST_ACC_NO     = 1001;       // first account number given out
const int    MIN_PIN          = 1000;      // PIN must be exactly 4 digits
const int    MAX_PIN          = 9999;
const int    MAX_TRIES        = 3;         // 3 wrong PINs then auto-lock
const double MIN_DEPOSIT      = 10000.0;     // smallest amount to open an account
const double DAILY_LIMIT      = 100000.0;   // maximum a customer may take per day
const double PROFIT_RATE      = 0.10;      // 10% profit on savings accounts
const double OTP_LIMIT        = 30000.0;   // transfers above this need an OTP
const double START_CASH       = 200000.0;  // cash loaded into the machine
const int    CNIC_LEN         = 13;        // CNIC is 13 digits, no dashes

const string ACTIVE = "active";
const string LOCKED = "locked";
const string CURRENT  = "current";
const string SAVINGS  = "savings";
const string ADMIN_PW = "admin123";

//the PIN is not written to the file as it is.
// A secret number is added to it first, so accounts.txt never shows a real PIN.
const int PIN_KEY = 3571;

/* -------------------------------------------------------------------------
 *  created a struct Account so One Account holds everything the bank knows about one customer.
    Struct members are public by default
 *--------------------------------------------------------------------------*/

struct Account {
    long   accNo;           // unique number given by the bank
    string name;            // customer name
    string cnic;            // 13 digit identity number, must be unique
    string accType;         // "current" or "savings"
    int    pin;             // 4 digit PIN used at the ATM
    double balance;         // money currently in the account
    string status;          // "active" or "locked"
    int    tries;     // how many wrong PINs have been entered
    double takenToday;  // how much has been taken out today
};

/* -----------------------------------------------------------------------
Small text n time helpers...little tools so big functions can just call them if they need instead of writing whole code by self.
 *-----------------------------------------------------------------------*/

// Removes spaces and tabs and stray carriage returns from both ends of the text. Used becuase text read from files or keyboard often has an invisible junk at the end 
//like \r sticks to end of data and account no 1001 becomes 1001\r
string trim(const string& text) {
    size_t start = 0;                    // datatype for size or an index
    while (start < text.length() &&
        (text[start] == ' ' || text[start] == '\t' || text[start] == '\r')) {
        start++;
    }
    size_t end = text.length();
    while (end > start &&
        (text[end - 1] == ' ' || text[end - 1] == '\t' || text[end - 1] == '\r')) {
        end--;
    }
    return text.substr(start, end - start);
}

// Returns true only if every character in the text is a digit 0-9....good for input validation 
bool isAllDigits(const string& text) {
    if (text.empty()) {
        return false;
    }
    for (size_t i = 0; i < text.length(); i++) {
        if (text[i] < '0' || text[i] > '9') {
            return false;
        }
    }
    return true;
}

// Returns true if the text looks like a plain positive number or a number with a decimal.
bool isNumber(const string& text) {
    if (text.empty() || text == ".") {
        return false;
    }
    int dotCount = 0;
    for (size_t i = 0; i < text.length(); i++) {
        char c = text[i];
        if (c == '.') {
            dotCount++;
            if (dotCount > 1) {
                return false;   // more than one decimal point is not a number
            }
        } else if (c < '0' || c > '9') {
            return false;       // a letter or a symbol was typed
        }
    }
    return true;
}
//both are used separately because isAllDigitis validates for CNIC and PIN which should be all digits
//money can have a decimal(not all digits) so separate func is used to accomodate decimal

// Rounds an amount of money to two decimal places....Bacause computer cant store more decimal places value correctly
double roundMoney(double amount) {
    long long rounded = (long long)(amount * 100.0 + 0.5);
    return rounded / 100.0;
}

// Returns the current date and time as text... for example 2026-12-30 14:08:12
string nowText() {
    time_t rightNow = time(0);
    tm* localTime = localtime(&rightNow);
    char buffer[32];
    strftime(buffer, sizeof(buffer), "%Y-%m-%d %H:%M:%S", localTime);
    return string(buffer);
}

// Breaks one line read from a file into its separate fields. bcz loadAccounts() reads a whole line
//used vector coz idk how many pieces i will get and it is also used on transaction.txt which has 6 fields
vector<string> splitLine(const string& line, char separator) {
    vector<string> fields;
    stringstream lineStream(line);
    string field;
    while (getline(lineStream, field, separator)) {
        fields.push_back(field);
    }
    return fields;
}

// Turns a number into text with exactly two decimal places, e.g. 1250.50
string moneyToText(double amount) {
    stringstream out;                       //stringstream converts a number into text
    out << fixed << setprecision(2) << amount;
    return out.str();
}

// Waits for the user to press Enter so they can read the screen before it moves on.
void pressEnter() {
    cout << "\n  Press Enter to continue...";
    string ignored;
    getline(cin, ignored);
}

// Draws a line of dashes to separate parts of the screen.
void printDivider(int width) {
    cout << "  ";
    for (int i = 0; i < width; i++) {
        cout << "-";
    }
    cout << "\n";
}

/* -------------------------------------------------------------------------
INPUT VALIDATION HELPERS
 *  Every single thing the user types goes through one of these three
 *  functions. They keep asking until the input is valid, so the program can
 *  never crash on a letter typed where a number was expected.
 *--------------------------------------------------------------------------*/

// Reads one whole line of text and keeps asking until something is actually typed.
string readLine(const string& prompt) {
    string text;
    while (true) {
        cout << prompt;
        if (!getline(cin, text)) {
            // The input stream went bad (for example Ctrl+Z was pressed).
            // Clear the error flags and throw away the rest of the buffer.
            cin.clear();
            cin.ignore(numeric_limits<streamsize>::max(), '\n');
            continue;
        }
        text = trim(text);
        if (!text.empty()) {
            return text;
        }
        cout << " Input cannot be empty. Please try again.\n";
    }
}

// Reads a whole number and keeps asking until it is inside the allowed range.
int readInt(const string& prompt, int smallest, int largest) {
    while (true) {
        string typed = readLine(prompt);
        bool negative = (typed[0] == '-');
        string digitsOnly = negative ? typed.substr(1) : typed;

        if (!isAllDigits(digitsOnly)) {
            cout << " That is not a whole number. Please try again.\n";
            continue;
        }
        stringstream numberStream(typed);
        long long value = 0;
        numberStream >> value;
        if (value < smallest || value > largest) {
            cout << " Please enter a number between " << smallest
                 << " and " << largest << ".\n";
            continue;
        }
        return (int)value;
    }
}

// Reads an account number (a long) and keeps asking until it is a valid number.
long readAccNo(const string& prompt) {
    while (true) {
        string typed = readLine(prompt);
        if (!isAllDigits(typed)) {
            cout << "  [!] An account number is digits only. Please try again.\n";
            continue;
        }
        stringstream numberStream(typed);
        long value = 0;
        numberStream >> value;
        if (value <= 0) {
            cout << "  [!] Account number must be greater than zero.\n";
            continue;
        }
        return value;
    }
}

// Reads an amount of money. Letters, symbols and amounts of zero or less are rejected.
double readMoney(const string& prompt) {
    while (true) {
        string typed = readLine(prompt);
        if (!isNumber(typed)) {
            cout << "  [!] Amount must be a positive number (digits only 1500.50).\n";
            continue;
        }
        stringstream numberStream(typed);
        double value = 0.0;
        numberStream >> value;
        value = roundMoney(value);
        if (value <= 0.0) {
            cout << "  [!] Amount must be greater than 0.\n";
            continue;
        }
        return value;
    }
}

// Asks a yes / no question and returns true only for yes.
bool readYesNo(const string& prompt) {
    while (true) {
        string answer = readLine(prompt);
        if (answer == "y" || answer == "Y" || answer == "yes" || answer == "YES") {
            return true;
        }
        if (answer == "n" || answer == "N" || answer == "no" || answer == "NO") {
            return false;
        }
        cout << "  [!] Please answer y or n.\n";
    }
}

// Reads a 4 digit PIN. Anything that is not 1000-9999 is refused.
int readPin(const string& prompt) {
    while (true) {
        string typed = readLine(prompt);
        if (typed.length() != 4 || !isAllDigits(typed)) {
            cout << "  [!] The PIN must be exactly 4 digits (1000 - 9999).\n";
            continue;
        }
        stringstream numberStream(typed);
        int value = 0;
        numberStream >> value;
        if (value < MIN_PIN || value > MAX_PIN) {
            cout << "  [!] The PIN must be between " << MIN_PIN << " and " << MAX_PIN << ".\n";
            continue;
        }
        return value;
    }
}

// Reads a 13 digit CNIC with no dashes.
string readCnic(const string& prompt) {
    while (true) {
        string typed = readLine(prompt);
        if ((int)typed.length() != CNIC_LEN || !isAllDigits(typed)) {
            cout << "  [!] CNIC must be exactly " << CNIC_LEN
                 << " digits with no dashes.\n";
            continue;
        }
        return typed;
    }
}


/* -------------------------------------------------------------------------
 *  THE RESULT OF AN OPERATION
 *
 *  Every money operation gives back one of these: did it work, and what
 *  should the user be told? The console prints msg with cout, and the web
 *  front-end puts the same msg inside its JSON reply - so both front-ends
 *  show the customer exactly the same wording.
 *--------------------------------------------------------------------------*/

struct Result {
    bool   ok;      // true when the operation was allowed and finished
    string msg;     // the message to show the user
};

// Small helper so the operations below can return in one short line.
Result makeResult(bool ok, const string& msg) {
    Result r;
    r.ok  = ok;
    r.msg = msg;
    return r;
}

// Turns a whole number into text, e.g. 1001 becomes "1001".
string numToText(long value) {
    stringstream out;
    out << value;
    return out.str();
}

/* -------------------------------------------------------------------------
THE BANK CLASS
 *
 *  This class owns the list of accounts and contains EVERY banking rule and
 *  all the file handling. Nothing here prints a question or reads the
 *  keyboard - each function is given what it needs as parameters and gives
 *  back a Result. That is exactly why the same class can serve the console
 *  program and the web front-end without a single rule being written twice.
 *--------------------------------------------------------------------------*/

class Bank {
private:
    vector<Account> accounts;   // every account the bank has
    double atmCash;             // BONUS: how much cash the machine is holding
    long   nextTxnId;           // number for the next transaction line

public:
    Bank();

    // ---- shared searching helpers (used by BOTH front-ends) ----
    int  findByAccNo(long accNo);
    int  findByCnic(const string& cnic);
    long makeAccNo();
    bool isActive(int index);

    // ---- file handling (persistence) ----
    void loadAccounts();
    void saveAccounts();
    void loadAtmCash();
    void saveAtmCash();
    void loadTxnId();
    void recordTxn(long accNo, const string& type, double amount, double newBalance);
    void audit(const string& event);

    // ---- Bank Administration operations ----
    Result createAccount(const string& name, const string& cnic,
                         const string& accType, int pin, double deposit);
    Result updateName(long accNo, const string& newName);
    Result updateCnic(long accNo, const string& newCnic);
    Result updateType(long accNo, const string& newType);
    Result deleteAccount(long accNo);
    Result unlockAccount(long accNo);
    Result applyProfit(int& paidCount, double& totalPaid);

    // ---- ATM Customer operations ----
    int    login(long accNo, int pin, string& msg);
    void   refreshDaily(int index);
    Result deposit(int index, double amount);
    Result withdraw(int index, double amount, string& receiptFile);
    Result transfer(int index, long toAccNo, double amount);
    Result changePin(int index, int oldPin, int newPin);

    // ---- read-only helpers the front-ends use to draw their screens ----
    int     getAccountCount();
    Account getAccount(int index);
    double  getAtmCash();
    double  stillAllowedToday(int index);
    vector< vector<string> > getTxns(long accNo, const string& filter);
};

/* Loads everything from the files the moment the Bank object is made. */
Bank::Bank() {
    atmCash = START_CASH;
    nextTxnId = 1;
    loadAccounts();
    loadAtmCash();
    loadTxnId();
}

/* SHARED: finds where an account sits in the vector using its account
   number. Returns the position, or -1 when there is no such account.
   Both the admin side and the ATM side use this one function. */
int Bank::findByAccNo(long accNo) {
    for (size_t i = 0; i < accounts.size(); i++) {
        if (accounts[i].accNo == accNo) {
            return (int)i;
        }
    }
    return -1;
}

/* SHARED: finds an account by CNIC. Used to stop the same person from
   opening two accounts (the unique record rule). */
int Bank::findByCnic(const string& cnic) {
    for (size_t i = 0; i < accounts.size(); i++) {
        if (accounts[i].cnic == cnic) {
            return (int)i;
        }
    }
    return -1;
}

/* Works out the next account number: one more than the biggest one already
   in use. This keeps every account number unique even after a deletion. */
long Bank::makeAccNo() {
    long biggest = FIRST_ACC_NO - 1;
    for (size_t i = 0; i < accounts.size(); i++) {
        if (accounts[i].accNo > biggest) {
            biggest = accounts[i].accNo;
        }
    }
    return biggest + 1;
}

/* SHARED: says whether the account at this position may transact. */
bool Bank::isActive(int index) {
    if (index < 0 || index >= (int)accounts.size()) {
        return false;
    }
    return accounts[index].status == ACTIVE;
}

/* FILE HANDLING: reads accounts.txt line by line and rebuilds the vector.
   Each line looks like
     accNo|name|cnic|type|codedPin|balance|status|tries|takenToday
   A missing file simply means the bank has no accounts yet. */
void Bank::loadAccounts() {
    accounts.clear();

    ifstream inFile(ACC_FILE.c_str());
    if (!inFile) {
        return;     // first ever run, nothing to load
    }

    string line;
    while (getline(inFile, line)) {
        line = trim(line);
        if (line.empty()) {
            continue;                 // skip blank lines
        }
        vector<string> fields = splitLine(line, '|');
        if (fields.size() != 9) {
            continue;                 // damaged line, ignore it instead of crashing
        }

        Account one;
        stringstream s0(fields[0]);  s0 >> one.accNo;
        one.name    = fields[1];
        one.cnic    = fields[2];
        one.accType = fields[3];

        int codedPin = 0;
        stringstream s4(fields[4]);  s4 >> codedPin;
        one.pin = codedPin - PIN_KEY;      // BONUS: undo the coding

        stringstream s5(fields[5]);  s5 >> one.balance;
        one.status = fields[6];
        stringstream s7(fields[7]);  s7 >> one.tries;
        stringstream s8(fields[8]);  s8 >> one.takenToday;

        accounts.push_back(one);
    }
    inFile.close();
}

/* FILE HANDLING: writes the whole list of accounts back to accounts.txt.
   The file is rewritten from scratch after every change, so what is on the
   disk always matches what is in memory. */
void Bank::saveAccounts() {
    ofstream outFile(ACC_FILE.c_str());     // opening without app wipes the file
    if (!outFile) {
        return;
    }
    for (size_t i = 0; i < accounts.size(); i++) {
        outFile << accounts[i].accNo    << "|"
                << accounts[i].name     << "|"
                << accounts[i].cnic     << "|"
                << accounts[i].accType  << "|"
                << (accounts[i].pin + PIN_KEY) << "|"   // BONUS: coded PIN
                << moneyToText(accounts[i].balance) << "|"
                << accounts[i].status   << "|"
                << accounts[i].tries    << "|"
                << moneyToText(accounts[i].takenToday) << "\n";
    }
    outFile.close();
}

/* FILE HANDLING (BONUS - ATM cash inventory): reads how much cash is left
   in the machine. If the file is missing the machine starts off full. */
void Bank::loadAtmCash() {
    ifstream inFile(CASH_FILE.c_str());
    if (!inFile) {
        // First ever run: load the machine and create the file straight away.
        atmCash = START_CASH;
        saveAtmCash();
        return;
    }
    double amount = -1.0;
    inFile >> amount;
    inFile.close();

    if (amount < 0.0) {
        atmCash = START_CASH;    // file was empty or damaged
    } else {
        atmCash = amount;
    }
}

/* FILE HANDLING (BONUS - ATM cash inventory): saves the cash left in the
   machine so the amount is remembered between runs. */
void Bank::saveAtmCash() {
    ofstream outFile(CASH_FILE.c_str());
    if (!outFile) {
        return;
    }
    outFile << moneyToText(atmCash) << "\n";
    outFile.close();
}

/* FILE HANDLING: counts the lines already in transactions.txt so the next
   transaction ID carries on from the last run instead of starting at 1. */
void Bank::loadTxnId() {
    nextTxnId = 1;

    ifstream inFile(TXN_FILE.c_str());
    if (!inFile) {
        return;
    }
    string line;
    long counted = 0;
    while (getline(inFile, line)) {
        if (!trim(line).empty()) {
            counted++;
        }
    }
    inFile.close();
    nextTxnId = counted + 1;
}

/* SHARED FILE HANDLING: adds one line to the end of transactions.txt.
   The file is opened in append mode so old records are never lost.
   Every line holds: ID | account number | type | amount | date-time | balance
   Deposit, withdraw, transfer and profit all call this same function. */
void Bank::recordTxn(long accNo, const string& type,
                     double amount, double newBalance) {
    ofstream outFile(TXN_FILE.c_str(), ios::app);   // ios::app = append
    if (!outFile) {
        return;
    }

    stringstream idText;
    idText << "TXN" << setw(5) << setfill('0') << nextTxnId;

    outFile << idText.str()             << "|"
            << accNo                    << "|"
            << type                     << "|"
            << moneyToText(amount)      << "|"
            << nowText()                << "|"
            << moneyToText(newBalance)  << "\n";
    outFile.close();

    nextTxnId++;
}

/* appends one timestamped line to audit_log.txt for every
   important event - account created, updated, deleted, unlocked, auto-locked,
   PIN changed, money transferred. */
void Bank::audit(const string& event) {
    ofstream outFile(LOG_FILE.c_str(), ios::app);
    if (!outFile) {
        return;
    }
    outFile << "[" << nowText() << "] " << event << "\n";
    outFile.close();
}

/* -------------------------------------------------------------------------
 *  BANK ADMINISTRATION OPERATIONS
 *--------------------------------------------------------------------------*/

/* ADMIN: opens a new account. Every rule is checked here, so the console and
   the web front-end cannot possibly disagree about who may open an account. */
Result Bank::createAccount(const string& name, const string& cnic,
                           const string& accType, int pin, double deposit) {
    if (trim(name).empty()) {
        return makeResult(false, "The customer name cannot be empty.");
    }
    // RULE: CNIC must be exactly 13 digits.
    if ((int)cnic.length() != CNIC_LEN || !isAllDigits(cnic)) {
        return makeResult(false, "CNIC must be exactly " + numToText(CNIC_LEN) +
                          " digits with no dashes.");
    }
    // RULE: unique records - one CNIC may only have one account.
    int clash = findByCnic(cnic);
    if (clash != -1) {
        return makeResult(false, "This CNIC is already used by account " +
                          numToText(accounts[clash].accNo) +
                          " (" + accounts[clash].name + ").");
    }
    if (accType != CURRENT && accType != SAVINGS) {
        return makeResult(false, "Account type must be current or savings.");
    }
    // RULE: the PIN must be exactly 4 digits.
    if (pin < MIN_PIN || pin > MAX_PIN) {
        return makeResult(false, "The PIN must be exactly 4 digits (" +
                          numToText(MIN_PIN) + " - " + numToText(MAX_PIN) + ").");
    }
    // RULE: money must be a positive number, and big enough to open with.
    if (deposit <= 0.0) {
        return makeResult(false, "The opening deposit must be greater than 0.");
    }
    if (deposit < MIN_DEPOSIT) {
        return makeResult(false, "The opening deposit must be at least " +
                          moneyToText(MIN_DEPOSIT) + ".");
    }

    Account fresh;
    fresh.accNo      = makeAccNo();
    fresh.name       = trim(name);
    fresh.cnic       = cnic;
    fresh.accType    = accType;
    fresh.pin        = pin;
    fresh.balance    = roundMoney(deposit);
    fresh.status     = ACTIVE;          // new accounts always start active
    fresh.tries      = 0;
    fresh.takenToday = 0.0;

    accounts.push_back(fresh);

    // PERSISTENCE: save straight away so nothing can be lost.
    saveAccounts();
    recordTxn(fresh.accNo, "OPEN", fresh.balance, fresh.balance);
    audit("ACCOUNT CREATED - number " + numToText(fresh.accNo) +
          ", name " + fresh.name + ", type " + fresh.accType);

    return makeResult(true, "Account " + numToText(fresh.accNo) +
                      " created for " + fresh.name +
                      " with balance " + moneyToText(fresh.balance) + ".");
}

/* ADMIN: changes a customer's name. */
Result Bank::updateName(long accNo, const string& newName) {
    int index = findByAccNo(accNo);
    if (index == -1) {
        return makeResult(false, "No account with number " + numToText(accNo) + ".");
    }
    if (trim(newName).empty()) {
        return makeResult(false, "The new name cannot be empty.");
    }
    string oldName = accounts[index].name;
    accounts[index].name = trim(newName);

    saveAccounts();     // PERSISTENCE
    audit("ACCOUNT UPDATED - number " + numToText(accNo) +
          ", name changed from " + oldName + " to " + accounts[index].name);

    return makeResult(true, "Name changed from " + oldName + " to " +
                      accounts[index].name + ".");
}

/* ADMIN: changes a customer's CNIC, keeping the unique record rule. */
Result Bank::updateCnic(long accNo, const string& newCnic) {
    int index = findByAccNo(accNo);
    if (index == -1) {
        return makeResult(false, "No account with number " + numToText(accNo) + ".");
    }
    if ((int)newCnic.length() != CNIC_LEN || !isAllDigits(newCnic)) {
        return makeResult(false, "CNIC must be exactly " + numToText(CNIC_LEN) +
                          " digits with no dashes.");
    }
    // RULE: the CNIC may not already belong to a DIFFERENT account.
    int clash = findByCnic(newCnic);
    if (clash != -1 && clash != index) {
        return makeResult(false, "That CNIC already belongs to account " +
                          numToText(accounts[clash].accNo) + ".");
    }
    string oldCnic = accounts[index].cnic;
    accounts[index].cnic = newCnic;

    saveAccounts();
    audit("ACCOUNT UPDATED - number " + numToText(accNo) +
          ", CNIC changed from " + oldCnic + " to " + newCnic);

    return makeResult(true, "CNIC updated.");
}

/* ADMIN: changes an account between current and savings. */
Result Bank::updateType(long accNo, const string& newType) {
    int index = findByAccNo(accNo);
    if (index == -1) {
        return makeResult(false, "No account with number " + numToText(accNo) + ".");
    }
    if (newType != CURRENT && newType != SAVINGS) {
        return makeResult(false, "Account type must be current or savings.");
    }
    string oldType = accounts[index].accType;
    accounts[index].accType = newType;

    saveAccounts();
    audit("ACCOUNT UPDATED - number " + numToText(accNo) +
          ", type changed from " + oldType + " to " + newType);

    return makeResult(true, "Account type changed from " + oldType +
                      " to " + newType + ".");
}

/* ADMIN: removes an account that is no longer needed. */
Result Bank::deleteAccount(long accNo) {
    int index = findByAccNo(accNo);
    if (index == -1) {
        return makeResult(false, "No account with number " + numToText(accNo) + ".");
    }
    string goneName    = accounts[index].name;
    double lastBalance = accounts[index].balance;

    accounts.erase(accounts.begin() + index);

    // PERSISTENCE: rewrite the file so the deleted account is really gone.
    saveAccounts();
    audit("ACCOUNT DELETED - number " + numToText(accNo) +
          ", name " + goneName +
          ", closing balance " + moneyToText(lastBalance));

    return makeResult(true, "Account " + numToText(accNo) + " (" + goneName +
                      ") has been deleted. Its old transactions stay as history.");
}

/* ADMIN: unlocks an account that locked itself after too many wrong PINs,
   and resets the attempt counter back to zero. */
Result Bank::unlockAccount(long accNo) {
    int index = findByAccNo(accNo);
    if (index == -1) {
        return makeResult(false, "No account with number " + numToText(accNo) + ".");
    }
    if (accounts[index].status == ACTIVE) {
        return makeResult(false, "Account " + numToText(accNo) +
                          " is already active. Nothing to do.");
    }
    // RULE: an account is only ever "active" or "locked".
    accounts[index].status = ACTIVE;
    accounts[index].tries  = 0;

    saveAccounts();
    audit("ACCOUNT UNLOCKED by admin - number " + numToText(accNo) +
          ", name " + accounts[index].name);

    return makeResult(true, "Account " + numToText(accNo) + " (" +
                      accounts[index].name +
                      ") is active again and the PIN counter is reset.");
}

/* ADMIN + BONUS (savings profit): adds profit to every active savings
   account at the set rate and writes each payment as a transaction.
   paidCount and totalPaid are filled in so the caller can show a summary. */
Result Bank::applyProfit(int& paidCount, double& totalPaid) {
    paidCount = 0;
    totalPaid = 0.0;

    for (size_t i = 0; i < accounts.size(); i++) {
        // Three conditions joined with && - all must be true.
        if (accounts[i].accType == SAVINGS &&
            accounts[i].status == ACTIVE &&
            accounts[i].balance > 0.0) {

            double profit = roundMoney(accounts[i].balance * PROFIT_RATE);
            accounts[i].balance = roundMoney(accounts[i].balance + profit);

            // The profit is recorded like any other financial activity.
            recordTxn(accounts[i].accNo, "PROFIT", profit, accounts[i].balance);

            totalPaid += profit;
            paidCount++;
        }
    }

    if (paidCount == 0) {
        return makeResult(false, "There are no active savings accounts with money in them.");
    }

    // PERSISTENCE: one save at the end covers all the changed balances.
    saveAccounts();
    audit("SAVINGS PROFIT APPLIED - " + numToText(paidCount) +
          " account(s), total " + moneyToText(totalPaid) +
          " at " + moneyToText(PROFIT_RATE * 100) + "%");

    return makeResult(true, "Profit paid into " + numToText(paidCount) +
                      " savings account(s). Total paid out " +
                      moneyToText(totalPaid) + ".");
}

/* -------------------------------------------------------------------------
 *  ATM CUSTOMER OPERATIONS
 *--------------------------------------------------------------------------*/

/* ATM: checks one account number and PIN and gives back the position of the
   account, or -1 when the login failed. msg is filled in with what to tell
   the customer.
   BONUS (automatic locking): after MAX_TRIES wrong PINs the account locks
   itself and only an administrator can open it again. */
int Bank::login(long accNo, int pin, string& msg) {
    int index = findByAccNo(accNo);
    if (index == -1) {
        msg = "There is no account with number " + numToText(accNo) + ".";
        return -1;
    }

    // RULE: a locked account cannot do anything until an admin unlocks it.
    if (accounts[index].status == LOCKED) {
        msg = "Account " + numToText(accNo) +
              " is LOCKED. Please contact the bank administrator to unlock it.";
        audit("LOGIN REFUSED - account " + numToText(accNo) + " is locked");
        return -1;
    }

    if (pin == accounts[index].pin) {
        accounts[index].tries = 0;      // a good PIN clears the counter
        refreshDaily(index);            // work out today's withdrawals
        saveAccounts();
        audit("LOGIN OK - account " + numToText(accNo));
        msg = "Welcome, " + accounts[index].name + ".";
        return index;
    }

    // Wrong PIN. The counter is saved IMMEDIATELY, so closing the program
    // cannot give someone a fresh set of three tries.
    accounts[index].tries++;
    int triesLeft = MAX_TRIES - accounts[index].tries;

    if (triesLeft <= 0) {
        // BONUS (automatic account locking): the tries have run out.
        accounts[index].status = LOCKED;
        saveAccounts();
        audit("AUTO-LOCK - account " + numToText(accNo) + " locked after " +
              numToText(MAX_TRIES) + " wrong PIN attempts");
        msg = numToText(MAX_TRIES) +
              " wrong PINs were entered. This account has been LOCKED for your safety.";
        return -1;
    }

    saveAccounts();     // PERSISTENCE: remember the failure
    msg = "Wrong PIN. You have " + numToText(triesLeft) + " attempt(s) left.";
    return -1;
}

/* ATM: works out how much this customer has already taken out TODAY by
   adding up today's WITHDRAW lines in transactions.txt.
   This is done at login, so the daily limit is still correct after the
   program has been closed and reopened, and it starts again on a new day. */
void Bank::refreshDaily(int index) {
    if (index < 0 || index >= (int)accounts.size()) {
        return;
    }

    string today = nowText().substr(0, 10);   // just the "YYYY-MM-DD" part
    long myNumber = accounts[index].accNo;
    double sumToday = 0.0;

    ifstream inFile(TXN_FILE.c_str());
    if (!inFile) {
        accounts[index].takenToday = 0.0;
        return;
    }

    string line;
    while (getline(inFile, line)) {
        vector<string> fields = splitLine(trim(line), '|');
        if (fields.size() != 6) {
            continue;                       // skip a damaged line
        }
        long lineAccount = 0;
        stringstream accStream(fields[1]);
        accStream >> lineAccount;

        string lineDate = fields[4].substr(0, 10);

        if (lineAccount == myNumber && fields[2] == "WITHDRAW" && lineDate == today) {
            double amount = 0.0;
            stringstream amtStream(fields[3]);
            amtStream >> amount;
            sumToday += amount;
        }
    }
    inFile.close();

    accounts[index].takenToday = roundMoney(sumToday);
}

/* ATM: puts money into the customer's own account.
   Note: a deposit does not change the ATM cash total in this simulation,
   because the money goes into the bank rather than into the cash drawer. */
Result Bank::deposit(int index, double amount) {
    if (index < 0 || index >= (int)accounts.size()) {
        return makeResult(false, "Not logged in.");
    }
    // RULE: money must be a positive number.
    if (amount <= 0.0) {
        return makeResult(false, "Amount must be greater than 0.");
    }

    amount = roundMoney(amount);
    accounts[index].balance = roundMoney(accounts[index].balance + amount);

    // PERSISTENCE: save the new balance, then write the transaction record.
    saveAccounts();
    recordTxn(accounts[index].accNo, "DEPOSIT", amount, accounts[index].balance);

    return makeResult(true, moneyToText(amount) + " has been deposited. New balance " +
                      moneyToText(accounts[index].balance) + ".");
}

/* ATM: takes money out. Three rules are checked BEFORE any money moves -
   the balance, the daily limit, and the cash actually inside the machine.
   BONUS (receipt file): a slip is written after a successful withdrawal,
   and its file name is passed back in receiptFile. */
Result Bank::withdraw(int index, double amount, string& receiptFile) {
    receiptFile = "";

    if (index < 0 || index >= (int)accounts.size()) {
        return makeResult(false, "Not logged in.");
    }
    if (amount <= 0.0) {
        return makeResult(false, "Amount must be greater than 0.");
    }
    amount = roundMoney(amount);

    // RULE 1: you cannot take out more than you have.
    if (amount > accounts[index].balance) {
        return makeResult(false, "Not enough money in the account. You asked for " +
                          moneyToText(amount) + " but your balance is only " +
                          moneyToText(accounts[index].balance) + ".");
    }
    // RULE 2: you cannot pass the daily withdrawal limit.
    if (accounts[index].takenToday + amount > DAILY_LIMIT) {
        return makeResult(false, "This would pass today's limit of " +
                          moneyToText(DAILY_LIMIT) + ". You have already taken " +
                          moneyToText(accounts[index].takenToday) +
                          " today, so you may still take " +
                          moneyToText(stillAllowedToday(index)) + ".");
    }
    // RULE 3 + BONUS (ATM cash inventory): the machine must hold the cash.
    if (amount > atmCash) {
        return makeResult(false, "This machine only has " + moneyToText(atmCash) +
                          " left. Please ask for a smaller amount.");
    }

    // All three rules passed - now the money can move.
    accounts[index].balance    = roundMoney(accounts[index].balance - amount);
    accounts[index].takenToday = roundMoney(accounts[index].takenToday + amount);
    atmCash                    = roundMoney(atmCash - amount);

    // PERSISTENCE: save the account, the machine total, and the record.
    saveAccounts();
    saveAtmCash();

    long receiptNumber = nextTxnId;      // the ID this transaction will get
    recordTxn(accounts[index].accNo, "WITHDRAW", amount, accounts[index].balance);

    /* BONUS (receipt file generation): a small text file is printed for the
       customer, exactly like a real ATM slip. */
    stringstream fileName;
    fileName << "receipt_" << accounts[index].accNo << "_" << receiptNumber << ".txt";

    ofstream receipt(fileName.str().c_str());
    if (receipt) {
        receipt << "==========================================\n";
        receipt << "        ATM WITHDRAWAL RECEIPT\n";
        receipt << "==========================================\n";
        receipt << " Date / time    : " << nowText() << "\n";
        receipt << " Account number : " << accounts[index].accNo << "\n";
        receipt << " Account holder : " << accounts[index].name << "\n";
        receipt << " Amount taken   : " << moneyToText(amount) << "\n";
        receipt << " New balance    : " << moneyToText(accounts[index].balance) << "\n";
        receipt << "==========================================\n";
        receipt << " Thank you for banking with us.\n";
        receipt.close();
        receiptFile = fileName.str();
    }

    return makeResult(true, "Please take your cash: " + moneyToText(amount) +
                      ". New balance " + moneyToText(accounts[index].balance) + ".");
}

/* ATM: moves money from this account to another different, active account.
   The OTP for large transfers is handled by the front-end, because the way
   a code is shown to the customer is a screen job, not a banking rule. */
Result Bank::transfer(int index, long toAccNo, double amount) {
    if (index < 0 || index >= (int)accounts.size()) {
        return makeResult(false, "Not logged in.");
    }
    int receiver = findByAccNo(toAccNo);

    // RULE: the receiving account must exist.
    if (receiver == -1) {
        return makeResult(false, "There is no account with number " +
                          numToText(toAccNo) + ".");
    }
    // RULE: a transfer must be between two DIFFERENT accounts.
    if (receiver == index) {
        return makeResult(false, "You cannot transfer money to your own account.");
    }
    // RULE: the receiving account must be active, not locked.
    if (!isActive(receiver)) {
        return makeResult(false, "Account " + numToText(toAccNo) +
                          " is locked and cannot receive money.");
    }
    if (amount <= 0.0) {
        return makeResult(false, "Amount must be greater than 0.");
    }
    amount = roundMoney(amount);

    // RULE: the sender must have enough money.
    if (amount > accounts[index].balance) {
        return makeResult(false, "Not enough money. Your balance is only " +
                          moneyToText(accounts[index].balance) + ".");
    }

    // Take the money off one account and put it on the other.
    accounts[index].balance    = roundMoney(accounts[index].balance - amount);
    accounts[receiver].balance = roundMoney(accounts[receiver].balance + amount);

    // PERSISTENCE: one save covers both changed accounts.
    saveAccounts();

    /* Two records are written, one for each side, so that BOTH customers see
       the transfer on their own mini statement. */
    recordTxn(accounts[index].accNo,    "TRANSFER-OUT", amount, accounts[index].balance);
    recordTxn(accounts[receiver].accNo, "TRANSFER-IN",  amount, accounts[receiver].balance);

    audit("TRANSFER - " + moneyToText(amount) +
          " from account " + numToText(accounts[index].accNo) +
          " to account " + numToText(accounts[receiver].accNo));

    return makeResult(true, moneyToText(amount) + " sent to " +
                      accounts[receiver].name + ". Your new balance " +
                      moneyToText(accounts[index].balance) + ".");
}

/* ATM: sets a new PIN, but only after the customer proves they know the old
   one. The PIN is never printed on the screen by either front-end. */
Result Bank::changePin(int index, int oldPin, int newPin) {
    if (index < 0 || index >= (int)accounts.size()) {
        return makeResult(false, "Not logged in.");
    }
    if (oldPin != accounts[index].pin) {
        audit("PIN CHANGE REFUSED - wrong old PIN on account " +
              numToText(accounts[index].accNo));
        return makeResult(false, "That is not your current PIN. The PIN was not changed.");
    }
    // RULE: the new PIN must be exactly 4 digits.
    if (newPin < MIN_PIN || newPin > MAX_PIN) {
        return makeResult(false, "The new PIN must be exactly 4 digits (" +
                          numToText(MIN_PIN) + " - " + numToText(MAX_PIN) + ").");
    }
    // A new PIN that is the same as the old one is not really a change.
    if (newPin == accounts[index].pin) {
        return makeResult(false, "The new PIN must be different from the old one.");
    }

    accounts[index].pin = newPin;

    // PERSISTENCE: the PIN is saved in coded form by saveAccounts().
    saveAccounts();
    audit("PIN CHANGED - account " + numToText(accounts[index].accNo));

    return makeResult(true, "Your PIN has been changed. Please remember it.");
}

/* -------------------------------------------------------------------------
 *  READ-ONLY HELPERS
 *  These just hand information out so each front-end can draw its own screen
 *  the way it likes - a table in the console, an HTML table in the browser.
 *--------------------------------------------------------------------------*/

// How many accounts the bank currently has.
int Bank::getAccountCount() {
    return (int)accounts.size();
}

// A copy of one account. A copy is given out, not the real one, so nobody
// can change a balance without going through the operations above.
Account Bank::getAccount(int index) {
    if (index < 0 || index >= (int)accounts.size()) {
        Account empty;
        empty.accNo = -1;
        empty.name = "";
        empty.cnic = "";
        empty.accType = "";
        empty.pin = 0;
        empty.balance = 0.0;
        empty.status = "";
        empty.tries = 0;
        empty.takenToday = 0.0;
        return empty;
    }
    return accounts[index];
}

// BONUS (ATM cash inventory): how much cash the machine is holding.
double Bank::getAtmCash() {
    return atmCash;
}

// How much of today's withdrawal limit this customer has left.
double Bank::stillAllowedToday(int index) {
    if (index < 0 || index >= (int)accounts.size()) {
        return 0.0;
    }
    double left = DAILY_LIMIT - accounts[index].takenToday;
    if (left < 0.0) {
        left = 0.0;
    }
    return left;
}

/* BONUS (transaction search / filter): reads transactions.txt and gives back
   only the lines belonging to this account, already split into fields.
   filter may be "all", "deposit", "withdraw" or "transfer". */
vector< vector<string> > Bank::getTxns(long accNo, const string& filter) {
    vector< vector<string> > found;

    ifstream inFile(TXN_FILE.c_str());
    if (!inFile) {
        return found;
    }

    string line;
    while (getline(inFile, line)) {
        vector<string> fields = splitLine(trim(line), '|');
        if (fields.size() != 6) {
            continue;                     // skip a damaged line
        }

        // Field 1 is the account number - keep only this customer's lines.
        long lineAccount = 0;
        stringstream accStream(fields[1]);
        accStream >> lineAccount;
        if (lineAccount != accNo) {
            continue;
        }

        string type = fields[2];
        bool isTransfer = (type == "TRANSFER-IN" || type == "TRANSFER-OUT");
        if (filter == "deposit"  && type != "DEPOSIT")  continue;
        if (filter == "withdraw" && type != "WITHDRAW") continue;
        if (filter == "transfer" && !isTransfer)        continue;

        found.push_back(fields);
    }
    inFile.close();

    return found;
}

#endif
