
#include <winsock2.h>   // socket, bind, listen, accept - the network functions
#include <ws2tcpip.h>   // extra socket helpers

#include "bank_core.h"  // struct Account, class Bank, the rules, the files

const int PORT = 8080;  // the door number the browser connects to
/* -------------------------------------------------------------------------
 * SECTION 4 - TEXT HELPERS THE WEB PART NEEDS
 *--------------------------------------------------------------------------*/

// A browser sends spaces as + or %20, so this turns the coded text back into
// normal text. For example "Reem%20Saleha" becomes "Reem Saleha".
string urlDecode(const string& coded) {
    string plain;
    for (size_t i = 0; i < coded.length(); i++) {
        if (coded[i] == '+') {
            plain += ' ';
        } else if (coded[i] == '%' && i + 2 < coded.length()) {
            // The two characters after % are a hex number for one character.
            string hex = coded.substr(i + 1, 2);
            int value = 0;
            stringstream hexStream(hex);
            hexStream >> std::hex >> value;
            plain += (char)value;
            i += 2;
        } else {
            plain += coded[i];
        }
    }
    return plain;
}

// Makes a piece of text safe to put inside JSON by escaping quotes.
string jsonEscape(const string& text) {
    string safe;
    for (size_t i = 0; i < text.length(); i++) {
        char c = text[i];
        if (c == '"' || c == '\\') {
            safe += '\\';
            safe += c;
        } else if (c == '\n' || c == '\r' || c == '\t') {
            safe += ' ';
        } else {
            safe += c;
        }
    }
    return safe;
}

// Pulls one value out of a web address such as  /api/atm/deposit?t=5&amt=300
// Asking for "amt" gives back "300". Gives back "" when it is not there.
string getParam(const string& query, const string& wanted) {
    vector<string> pairs = splitLine(query, '&');
    for (size_t i = 0; i < pairs.size(); i++) {
        size_t equals = pairs[i].find('=');
        if (equals == string::npos) {
            continue;
        }
        string key = pairs[i].substr(0, equals);
        if (key == wanted) {
            return urlDecode(pairs[i].substr(equals + 1));
        }
    }
    return "";
}

// Builds a small JSON reply, e.g.  {"ok":true,"msg":"Done","data":[...]}
string jsonReply(bool ok, const string& message, const string& data) {
    string out = "{\"ok\":";
    out += (ok ? "true" : "false");
    out += ",\"msg\":\"" + jsonEscape(message) + "\"";
    if (!data.empty()) {
        out += ",\"data\":" + data;
    }
    out += "}";
    return out;
}

/* -------------------------------------------------------------------------
 * SECTION 6 - SESSIONS
 *
 * When someone logs in, the program makes up a random number called a token
 * and gives it to the browser. Every later request has to send that token
 * back, which is how the program knows who is asking. This is the same idea
 * a real website uses.
 *--------------------------------------------------------------------------*/

Bank bank;                     // the one and only Bank object

long atmToken   = 0;           // token given to the logged in customer
int  atmIndex   = -1;          // which account that customer is
long adminToken = 0;           // token given to the logged in admin
int  pendingOtp = 0;           // BONUS: the OTP the program is waiting for

// Makes a new random token number.
long makeToken() {
    return 100000 + (rand() % 900000);
}

/* -------------------------------------------------------------------------
 * SECTION 7 - THE WEB PAGE
 *
 * The whole front-end (HTML for the layout, CSS for the look, JavaScript for
 * the buttons) is kept in one long piece of text and sent to the browser.
 * R"PAGE( ... )PAGE" is a raw string, which lets us write quotes and new
 * lines inside without escaping every one of them.
 *--------------------------------------------------------------------------*/

const char* WEB_PAGE = R"PAGE(<!DOCTYPE html>
<html lang="en">
<head>
<meta charset="utf-8">
<meta name="viewport" content="width=device-width, initial-scale=1">
<title>Meridian Bank - Banking System and ATM Simulation</title>
<style>
  /* ---------------------------------------------------------------
     DESIGN TOKENS
     One place for every colour, radius and spacing value. Changing a
     token here changes it everywhere on the page, exactly the way the
     constants at the top of bank_core.h work for the banking rules.
     ---------------------------------------------------------------- */
  :root {
    --bg:          #0b1114;
    --bg-soft:     #101a1e;
    --surface:     #142127;
    --surface-2:   #1a2b32;
    --line:        #24383f;
    --line-soft:   #1c2c33;

    --text:        #e8f0f2;
    --text-dim:    #93a8af;
    --text-faint:  #6b8189;

    --accent:      #2ea89a;
    --accent-soft: #1d6b64;
    --accent-dim:  rgba(46,168,154,.12);

    --danger:      #d9634f;
    --danger-dim:  rgba(217,99,79,.12);
    --warn:        #d9a441;

    --r-sm: 6px;
    --r-md: 10px;
    --r-lg: 14px;

    --shadow: 0 1px 2px rgba(0,0,0,.4), 0 8px 24px -8px rgba(0,0,0,.5);
    --ring: 0 0 0 3px rgba(46,168,154,.25);
  }

  * { box-sizing: border-box; }

  html, body { height: 100%; }

  body {
    margin: 0;
    font-family: "Segoe UI Variable Text", "Segoe UI", system-ui, -apple-system, sans-serif;
    font-size: 14px;
    line-height: 1.5;
    background: var(--bg);
    color: var(--text);
    -webkit-font-smoothing: antialiased;
  }

  /* Numbers line up in columns only when every digit has the same width. */
  .tnum { font-variant-numeric: tabular-nums; }

  /* ---------------- app shell: sidebar + content ---------------- */
  .app { display: flex; min-height: 100dvh; }

  .side {
    width: 232px;
    flex: 0 0 232px;
    background: var(--bg-soft);
    border-right: 1px solid var(--line-soft);
    padding: 22px 16px;
    display: flex;
    flex-direction: column;
    gap: 26px;
  }

  .brand { display: flex; align-items: center; gap: 11px; padding: 0 6px; }
  .brand svg { flex: 0 0 30px; }
  .brand-name { font-size: 15px; font-weight: 600; letter-spacing: -.2px; }
  .brand-sub { font-size: 11px; color: var(--text-faint); margin-top: 1px; }

  .nav-label {
    font-size: 10px; text-transform: uppercase; letter-spacing: .09em;
    color: var(--text-faint); padding: 0 8px; margin-bottom: 8px;
  }
  .nav { display: flex; flex-direction: column; gap: 2px; }
  .nav button {
    display: flex; align-items: center; gap: 10px; width: 100%;
    padding: 9px 10px; border: 0; border-radius: var(--r-sm);
    background: transparent; color: var(--text-dim);
    font: inherit; font-size: 13.5px; text-align: left; cursor: pointer;
    transition: background .15s ease, color .15s ease;
  }
  .nav button svg { flex: 0 0 17px; opacity: .8; }
  .nav button:hover { background: var(--surface); color: var(--text); }
  .nav button.on { background: var(--accent-dim); color: var(--accent); }
  .nav button.on svg { opacity: 1; }
  .nav button:focus-visible { outline: none; box-shadow: var(--ring); }

  .side-foot { margin-top: auto; font-size: 11px; color: var(--text-faint); padding: 0 8px; }
  .side-foot code {
    font-family: "Cascadia Mono", Consolas, monospace;
    color: var(--text-dim); font-size: 11px;
  }

  /* ---------------- main column ---------------- */
  .main { flex: 1; min-width: 0; display: flex; flex-direction: column; }

  .topbar {
    display: flex; align-items: center; justify-content: space-between;
    gap: 16px; padding: 16px 28px;
    border-bottom: 1px solid var(--line-soft);
    background: var(--bg-soft);
    position: sticky; top: 0; z-index: 20;
  }
  .topbar h1 { font-size: 16px; font-weight: 600; margin: 0; letter-spacing: -.2px; }
  .topbar .crumb { font-size: 12px; color: var(--text-faint); margin-top: 2px; }

  .who {
    display: flex; align-items: center; gap: 10px;
    font-size: 12.5px; color: var(--text-dim);
  }
  .who .dot {
    width: 7px; height: 7px; border-radius: 50%;
    background: var(--accent); flex: 0 0 7px;
  }

  .content { padding: 24px 28px 56px; max-width: 1180px; width: 100%; }

  /* ---------------- panels ---------------- */
  .panel {
    background: var(--surface);
    border: 1px solid var(--line-soft);
    border-radius: var(--r-lg);
    margin-bottom: 18px;
    overflow: hidden;
  }
  .panel-head {
    padding: 15px 20px;
    border-bottom: 1px solid var(--line-soft);
    display: flex; align-items: center; justify-content: space-between; gap: 14px;
  }
  .panel-head h2 { font-size: 14px; font-weight: 600; margin: 0; }
  .panel-head p { font-size: 12px; color: var(--text-faint); margin: 2px 0 0; }
  .panel-body { padding: 20px; }

  /* ---------------- forms ---------------- */
  .grid { display: grid; gap: 14px; }
  .grid.c2 { grid-template-columns: repeat(2, minmax(0,1fr)); }
  .grid.c3 { grid-template-columns: repeat(3, minmax(0,1fr)); }

  .field { display: flex; flex-direction: column; gap: 6px; min-width: 0; }
  .field label { font-size: 12px; font-weight: 500; color: var(--text-dim); }
  .field .help { font-size: 11.5px; color: var(--text-faint); }

  input, select {
    width: 100%; padding: 9px 11px;
    font: inherit; font-size: 13.5px;
    color: var(--text);
    background: var(--bg);
    border: 1px solid var(--line);
    border-radius: var(--r-sm);
    transition: border-color .15s ease, box-shadow .15s ease;
  }
  input::placeholder { color: var(--text-faint); }
  input:hover, select:hover { border-color: var(--accent-soft); }
  input:focus, select:focus {
    outline: none; border-color: var(--accent); box-shadow: var(--ring);
  }
  select {
    appearance: none;
    background-image: url("data:image/svg+xml;charset=utf-8,%3Csvg xmlns='http://www.w3.org/2000/svg' width='12' height='12' viewBox='0 0 24 24' fill='none' stroke='%2393a8af' stroke-width='2.5' stroke-linecap='round'%3E%3Cpath d='M6 9l6 6 6-6'/%3E%3C/svg%3E");
    background-repeat: no-repeat;
    background-position: right 11px center;
    padding-right: 32px;
  }

  .actions { display: flex; flex-wrap: wrap; gap: 9px; margin-top: 16px; }

  button.btn {
    display: inline-flex; align-items: center; justify-content: center; gap: 7px;
    padding: 9px 15px; white-space: nowrap;
    font: inherit; font-size: 13.5px; font-weight: 500;
    border: 1px solid transparent; border-radius: var(--r-sm);
    cursor: pointer;
    transition: background .15s ease, border-color .15s ease, transform .06s ease;
  }
  button.btn:active { transform: translateY(1px); }
  button.btn:focus-visible { outline: none; box-shadow: var(--ring); }
  button.btn:disabled { opacity: .55; cursor: not-allowed; transform: none; }

  .btn.primary { background: var(--accent); color: #04221f; font-weight: 600; }
  .btn.primary:hover:not(:disabled) { background: #35bfaf; }

  .btn.ghost { background: var(--surface-2); color: var(--text); border-color: var(--line); }
  .btn.ghost:hover:not(:disabled) { background: #22383f; border-color: var(--accent-soft); }

  .btn.danger { background: transparent; color: var(--danger); border-color: rgba(217,99,79,.4); }
  .btn.danger:hover:not(:disabled) { background: var(--danger-dim); border-color: var(--danger); }

  .btn.sm { padding: 6px 11px; font-size: 12.5px; }

  /* ---------------- balance hero ---------------- */
  .balance-card {
    background: linear-gradient(135deg, #16323a 0%, #142127 62%);
    border: 1px solid var(--line);
    border-radius: var(--r-lg);
    padding: 22px 24px;
    margin-bottom: 18px;
  }
  .balance-top {
    display: flex; align-items: flex-start; justify-content: space-between;
    gap: 18px; flex-wrap: wrap;
  }
  .balance-label {
    font-size: 11px; text-transform: uppercase; letter-spacing: .09em;
    color: var(--text-faint);
  }
  .balance-amount {
    font-size: 38px; font-weight: 650; letter-spacing: -1.2px;
    margin-top: 6px; line-height: 1.1;
  }
  .balance-amount .cur {
    font-size: 17px; font-weight: 400; color: var(--text-dim);
    letter-spacing: 0; margin-right: 7px; vertical-align: 5px;
  }
  .holder { text-align: right; font-size: 13px; }
  .holder .nm { font-weight: 600; }
  .holder .no { color: var(--text-faint); font-size: 12px; margin-top: 2px; }

  /* daily limit meter */
  .meter-wrap { margin-top: 20px; }
  .meter-row {
    display: flex; justify-content: space-between; align-items: baseline;
    font-size: 12px; color: var(--text-dim); margin-bottom: 7px;
  }
  .meter {
    height: 5px; border-radius: 3px;
    background: rgba(255,255,255,.07); overflow: hidden;
  }
  .meter span {
    display: block; height: 100%; border-radius: 3px;
    background: var(--accent);
    transition: width .45s cubic-bezier(.16,1,.3,1);
  }
  .meter.high span { background: var(--warn); }
  .meter.full span { background: var(--danger); }

  .balance-foot {
    display: flex; gap: 22px; flex-wrap: wrap;
    margin-top: 16px; padding-top: 15px;
    border-top: 1px solid rgba(255,255,255,.07);
    font-size: 12px; color: var(--text-faint);
  }
  .balance-foot b { color: var(--text-dim); font-weight: 500; }

  /* ---------------- stat row (admin) ---------------- */
  .stats { display: grid; grid-template-columns: repeat(4, minmax(0,1fr)); gap: 12px; margin-bottom: 18px; }
  .stat {
    background: var(--surface); border: 1px solid var(--line-soft);
    border-radius: var(--r-md); padding: 15px 16px;
  }
  .stat .k { font-size: 11px; text-transform: uppercase; letter-spacing: .08em; color: var(--text-faint); }
  .stat .v { font-size: 22px; font-weight: 600; margin-top: 6px; letter-spacing: -.5px; }
  .stat .v small { font-size: 13px; font-weight: 400; color: var(--text-dim); margin-right: 4px; }

  /* ---------------- tables ---------------- */
  .table-scroll { overflow-x: auto; }
  table { width: 100%; border-collapse: collapse; font-size: 13px; }
  thead th {
    text-align: left; padding: 10px 20px;
    font-size: 10.5px; font-weight: 600;
    text-transform: uppercase; letter-spacing: .07em;
    color: var(--text-faint);
    background: var(--bg-soft);
    border-bottom: 1px solid var(--line-soft);
    white-space: nowrap;
  }
  tbody td {
    padding: 11px 20px;
    border-bottom: 1px solid var(--line-soft);
    color: var(--text-dim);
  }
  tbody tr:last-child td { border-bottom: 0; }
  tbody tr:hover td { background: rgba(255,255,255,.02); }
  td.num, th.num { text-align: right; font-variant-numeric: tabular-nums; }
  td.strong { color: var(--text); font-weight: 500; }

  /* key/value table used by the account lookup */
  table.kv tbody th {
    text-align: left; padding: 10px 20px; font-weight: 500;
    color: var(--text-faint); font-size: 12.5px;
    border-bottom: 1px solid var(--line-soft);
    width: 190px; white-space: nowrap;
  }
  table.kv tbody tr:last-child th { border-bottom: 0; }

  /* ---------------- badges ---------------- */
  .badge {
    display: inline-flex; align-items: center; gap: 5px;
    padding: 2.5px 9px; border-radius: 20px;
    font-size: 11px; font-weight: 500; white-space: nowrap;
  }
  .badge.active  { background: var(--accent-dim); color: var(--accent); }
  .badge.locked  { background: var(--danger-dim); color: var(--danger); }
  .badge.savings { background: rgba(217,164,65,.13); color: var(--warn); }
  .badge.current { background: rgba(255,255,255,.06); color: var(--text-dim); }

  /* transaction type pill, colour-coded by direction of money */
  .tx { display: inline-flex; align-items: center; gap: 6px; font-size: 12.5px; }
  .tx i {
    width: 18px; height: 18px; border-radius: 50%;
    display: inline-flex; align-items: center; justify-content: center;
    flex: 0 0 18px; font-style: normal; font-size: 11px; font-weight: 700;
  }
  .tx.in  i { background: var(--accent-dim); color: var(--accent); }
  .tx.out i { background: var(--danger-dim); color: var(--danger); }
  .amt.in  { color: var(--accent); }
  .amt.out { color: var(--danger); }

  /* ---------------- empty + loading states ---------------- */
  .empty { padding: 40px 20px; text-align: center; color: var(--text-faint); }
  .empty svg { opacity: .35; margin-bottom: 10px; }
  .empty p { margin: 0; font-size: 13px; }
  .empty .hint { font-size: 12px; margin-top: 5px; color: var(--text-faint); opacity: .8; }

  .skel { padding: 20px; }
  .skel div {
    height: 11px; border-radius: 4px; margin-bottom: 11px;
    background: linear-gradient(90deg, var(--surface-2) 25%, #223740 50%, var(--surface-2) 75%);
    background-size: 200% 100%;
    animation: shimmer 1.3s linear infinite;
  }
  .skel div:nth-child(2) { width: 82%; }
  .skel div:nth-child(3) { width: 64%; }
  @keyframes shimmer { from { background-position: 200% 0; } to { background-position: -200% 0; } }

  /* ---------------- toast messages ---------------- */
  /* Toasts sit clear of the sticky top bar so they never cover the controls. */
  .toasts {
    position: fixed; bottom: 20px; right: 20px; z-index: 100;
    display: flex; flex-direction: column-reverse; gap: 9px;
    max-width: 360px; pointer-events: none;
  }
  .toast {
    pointer-events: auto;
    display: flex; align-items: flex-start; gap: 10px;
    padding: 12px 14px;
    background: var(--surface-2);
    border: 1px solid var(--line);
    border-left: 3px solid var(--accent);
    border-radius: var(--r-md);
    box-shadow: var(--shadow);
    font-size: 13px; line-height: 1.45;
    animation: slide-in .28s cubic-bezier(.16,1,.3,1);
  }
  .toast.bad { border-left-color: var(--danger); }
  .toast svg { flex: 0 0 16px; margin-top: 1px; }
  .toast.out { animation: slide-out .22s ease forwards; }
  @keyframes slide-in  { from { opacity: 0; transform: translateY(12px); } to { opacity: 1; transform: none; } }
  @keyframes slide-out { to { opacity: 0; transform: translateY(8px); } }

  /* ---------------- modal (replaces prompt / confirm) ---------------- */
  .veil {
    position: fixed; inset: 0; z-index: 90;
    background: rgba(4,9,11,.68);
    display: flex; align-items: center; justify-content: center; padding: 20px;
    animation: fade .18s ease;
  }
  @keyframes fade { from { opacity: 0; } to { opacity: 1; } }
  .modal {
    background: var(--surface); border: 1px solid var(--line);
    border-radius: var(--r-lg); box-shadow: var(--shadow);
    width: 100%; max-width: 400px; padding: 22px;
    animation: pop .22s cubic-bezier(.16,1,.3,1);
  }
  @keyframes pop { from { opacity: 0; transform: translateY(8px) scale(.98); } to { opacity: 1; transform: none; } }
  .modal h3 { margin: 0 0 7px; font-size: 15px; font-weight: 600; }
  .modal p  { margin: 0 0 16px; font-size: 13px; color: var(--text-dim); }
  .modal .actions { margin-top: 18px; justify-content: flex-end; }
  .otp-hint {
    background: var(--bg); border: 1px dashed var(--line);
    border-radius: var(--r-sm); padding: 11px 13px; margin-bottom: 14px;
    font-size: 12.5px; color: var(--text-dim);
  }
  .otp-hint b {
    display: block; margin-top: 5px;
    font-family: "Cascadia Mono", Consolas, monospace;
    font-size: 21px; letter-spacing: .16em; color: var(--accent);
  }

  /* ---------------- login screen ---------------- */
  .login-wrap {
    min-height: 100dvh; display: flex;
    align-items: center; justify-content: center; padding: 24px;
  }
  .login {
    width: 100%; max-width: 396px;
    background: var(--surface);
    border: 1px solid var(--line-soft);
    border-radius: var(--r-lg);
    padding: 30px;
    box-shadow: var(--shadow);
  }
  .login .brand { justify-content: center; margin-bottom: 20px; }
  .login h2 { font-size: 17px; font-weight: 600; margin: 0 0 4px; text-align: center; }
  .login .lede { font-size: 12.5px; color: var(--text-faint); text-align: center; margin: 0 0 22px; }
  .login .btn { width: 100%; margin-top: 18px; }
  .login .note {
    margin-top: 18px; padding-top: 15px;
    border-top: 1px solid var(--line-soft);
    font-size: 11.5px; color: var(--text-faint); text-align: center; line-height: 1.55;
  }
  .switcher {
    display: flex; gap: 3px; padding: 3px; margin-bottom: 22px;
    background: var(--bg); border: 1px solid var(--line-soft); border-radius: var(--r-sm);
  }
  .switcher button {
    flex: 1; padding: 7px; border: 0; border-radius: 4px;
    background: transparent; color: var(--text-dim);
    font: inherit; font-size: 12.5px; cursor: pointer;
    transition: background .15s ease, color .15s ease;
  }
  .switcher button.on { background: var(--surface-2); color: var(--text); font-weight: 500; }
  .switcher button:focus-visible { outline: none; box-shadow: var(--ring); }

  .hide { display: none !important; }

  /* ---------------- responsive ---------------- */
  @media (max-width: 860px) {
    .app { flex-direction: column; }
    .side {
      width: 100%; flex: none; flex-direction: row; align-items: center;
      gap: 14px; padding: 12px 16px; overflow-x: auto;
      border-right: 0; border-bottom: 1px solid var(--line-soft);
    }
    .side .nav-label, .side-foot { display: none; }
    /* Keep the name on one line so the bar stays short on a phone. */
    .side .brand { flex: 0 0 auto; }
    .side .brand-name { white-space: nowrap; }
    .side .brand-sub { display: none; }
    .nav { flex-direction: row; gap: 4px; }
    .nav button { white-space: nowrap; padding: 8px 12px; }
    .content { padding: 18px 16px 44px; }
    .topbar { padding: 14px 16px; }
    .stats { grid-template-columns: repeat(2, minmax(0,1fr)); }
    .grid.c2, .grid.c3 { grid-template-columns: 1fr; }
    .balance-amount { font-size: 31px; }
    .holder { text-align: left; }
    thead th, tbody td { padding-left: 14px; padding-right: 14px; }
    table.kv tbody th { width: 130px; }
  }

  /* Motion is feedback only, so it all collapses when the user asks it to. */
  @media (prefers-reduced-motion: reduce) {
    *, *::before, *::after {
      animation-duration: .01ms !important;
      animation-iteration-count: 1 !important;
      transition-duration: .01ms !important;
    }
  }
</style>
</head>
<body>

<!-- Toast messages stack here. The server's msg text is shown unchanged, so
     the browser and the console program always say exactly the same thing. -->
<div class="toasts" id="toasts" aria-live="polite"></div>

<!-- Modal host: replaces the browser's prompt() and confirm() boxes. -->
<div id="modalHost"></div>

<!-- ================= LOGIN ================= -->
<div class="login-wrap" id="loginScreen">
  <div class="login">
    <div class="brand">
      <svg width="30" height="30" viewBox="0 0 32 32" fill="none" aria-hidden="true">
        <rect width="32" height="32" rx="8" fill="#2ea89a" fill-opacity=".14"/>
        <path d="M16 7l7 4v2H9v-2l7-4z" fill="#2ea89a"/>
        <path d="M11 15v7M16 15v7M21 15v7" stroke="#2ea89a" stroke-width="2" stroke-linecap="round"/>
        <path d="M8 24h16" stroke="#2ea89a" stroke-width="2" stroke-linecap="round"/>
      </svg>
      <div>
        <div class="brand-name">Meridian Bank</div>
        <div class="brand-sub">ATM and Branch Terminal</div>
      </div>
    </div>

    <div class="switcher" role="tablist">
      <button id="swAtm"   role="tab" onclick="setMode('atm')">ATM Customer</button>
      <button id="swAdmin" role="tab" onclick="setMode('admin')">Bank Staff</button>
    </div>

    <!-- customer login -->
    <div id="atmLoginForm">
      <h2>Customer sign in</h2>
      <p class="lede">Insert your details to reach your account.</p>
      <div class="grid">
        <div class="field">
          <label for="li_acc">Account number</label>
          <input id="li_acc" inputmode="numeric" placeholder="1002" autocomplete="off">
        </div>
        <div class="field">
          <label for="li_pin">4 digit PIN</label>
          <input id="li_pin" type="password" inputmode="numeric" maxlength="4" placeholder="0000" autocomplete="off">
        </div>
      </div>
      <button class="btn primary" id="btnAtmLogin" onclick="atmLogin()">Sign in</button>
      <div class="note">Three wrong PINs lock the account. Only bank staff can unlock it again.</div>
    </div>

    <!-- staff login -->
    <div id="adminLoginForm" class="hide">
      <h2>Staff sign in</h2>
      <p class="lede">Administration console for branch operations.</p>
      <div class="field">
        <label for="ad_pw">Administrator password</label>
        <input id="ad_pw" type="password" placeholder="Enter password" autocomplete="off">
      </div>
      <button class="btn primary" id="btnAdminLogin" onclick="adminLogin()">Sign in</button>
      <div class="note">Every sign in attempt, successful or not, is written to audit_log.txt.</div>
    </div>
  </div>
</div>

<!-- ================= APP SHELL ================= -->
<div class="app hide" id="appShell">
  <aside class="side">
    <div class="brand">
      <svg width="30" height="30" viewBox="0 0 32 32" fill="none" aria-hidden="true">
        <rect width="32" height="32" rx="8" fill="#2ea89a" fill-opacity=".14"/>
        <path d="M16 7l7 4v2H9v-2l7-4z" fill="#2ea89a"/>
        <path d="M11 15v7M16 15v7M21 15v7" stroke="#2ea89a" stroke-width="2" stroke-linecap="round"/>
        <path d="M8 24h16" stroke="#2ea89a" stroke-width="2" stroke-linecap="round"/>
      </svg>
      <div>
        <div class="brand-name">Meridian Bank</div>
        <div class="brand-sub" id="sideRole">ATM Terminal</div>
      </div>
    </div>

    <div>
      <div class="nav-label" id="navLabel">Menu</div>
      <nav class="nav" id="navList"></nav>
    </div>

    <div class="side-foot">
      Shared data files<br>
      <code>accounts.txt</code><br>
      <code>transactions.txt</code>
    </div>
  </aside>

  <div class="main">
    <header class="topbar">
      <div>
        <h1 id="pageTitle">Overview</h1>
        <div class="crumb" id="pageCrumb"></div>
      </div>
      <div class="who">
        <span class="dot"></span>
        <span id="whoText"></span>
        <button class="btn ghost sm" onclick="logout()">Sign out</button>
      </div>
    </header>

    <main class="content" id="views"></main>
  </div>
</div>
<script>
/* ===========================================================================
   The browser side of the bank.

   It holds no banking rules at all. Every decision about money is made by
   class Bank inside bank_core.h; this script only asks the server questions
   and draws the answers. That is why the console program and this page can
   never disagree.
   =========================================================================== */

var state = {
  mode:   'atm',   // which login form is showing
  role:   null,    // 'atm' or 'admin' once signed in
  token:  0,       // the session token the server gave us
  view:   '',      // which screen is on show
  acct:   null,    // the customer's own account details
  busy:   false    // true while a request is in flight
};

/* ---------- small helpers ---------- */
function el(id) { return document.getElementById(id); }

// Anything that came from a person (a name, a message) is escaped before it
// goes into the page, so a stray < or & can never break the layout.
function esc(text) {
  return String(text == null ? '' : text)
    .replace(/&/g, '&amp;').replace(/</g, '&lt;').replace(/>/g, '&gt;')
    .replace(/"/g, '&quot;').replace(/'/g, '&#39;');
}

// 70900.00  ->  70,900.00   (easier to read at a glance)
function commas(amount) {
  var parts = String(amount).split('.');
  parts[0] = parts[0].replace(/\B(?=(\d{3})+(?!\d))/g, ',');
  return parts.join('.');
}

var ICON = {
  ok:   '<svg width="16" height="16" viewBox="0 0 24 24" fill="none" stroke="#2ea89a" stroke-width="2.2" stroke-linecap="round" stroke-linejoin="round"><path d="M20 6L9 17l-5-5"/></svg>',
  bad:  '<svg width="16" height="16" viewBox="0 0 24 24" fill="none" stroke="#d9634f" stroke-width="2.2" stroke-linecap="round"><path d="M12 8v5M12 17v.01"/><circle cx="12" cy="12" r="9"/></svg>',
  home: '<svg width="17" height="17" viewBox="0 0 24 24" fill="none" stroke="currentColor" stroke-width="1.9" stroke-linecap="round" stroke-linejoin="round"><path d="M3 10l9-7 9 7v10a2 2 0 01-2 2H5a2 2 0 01-2-2z"/></svg>',
  cash: '<svg width="17" height="17" viewBox="0 0 24 24" fill="none" stroke="currentColor" stroke-width="1.9" stroke-linecap="round" stroke-linejoin="round"><rect x="2" y="6" width="20" height="12" rx="2"/><circle cx="12" cy="12" r="2.5"/></svg>',
  send: '<svg width="17" height="17" viewBox="0 0 24 24" fill="none" stroke="currentColor" stroke-width="1.9" stroke-linecap="round" stroke-linejoin="round"><path d="M22 2L11 13M22 2l-7 20-4-9-9-4z"/></svg>',
  list: '<svg width="17" height="17" viewBox="0 0 24 24" fill="none" stroke="currentColor" stroke-width="1.9" stroke-linecap="round" stroke-linejoin="round"><path d="M8 6h13M8 12h13M8 18h13M3 6h.01M3 12h.01M3 18h.01"/></svg>',
  lock: '<svg width="17" height="17" viewBox="0 0 24 24" fill="none" stroke="currentColor" stroke-width="1.9" stroke-linecap="round" stroke-linejoin="round"><rect x="4" y="11" width="16" height="10" rx="2"/><path d="M8 11V7a4 4 0 018 0v4"/></svg>',
  users:'<svg width="17" height="17" viewBox="0 0 24 24" fill="none" stroke="currentColor" stroke-width="1.9" stroke-linecap="round" stroke-linejoin="round"><path d="M16 21v-2a4 4 0 00-4-4H6a4 4 0 00-4 4v2"/><circle cx="9" cy="7" r="4"/><path d="M22 21v-2a4 4 0 00-3-3.87"/></svg>',
  plus: '<svg width="17" height="17" viewBox="0 0 24 24" fill="none" stroke="currentColor" stroke-width="1.9" stroke-linecap="round" stroke-linejoin="round"><path d="M12 5v14M5 12h14"/></svg>',
  tool: '<svg width="17" height="17" viewBox="0 0 24 24" fill="none" stroke="currentColor" stroke-width="1.9" stroke-linecap="round" stroke-linejoin="round"><path d="M14.7 6.3a4 4 0 01-5 5L4 17v3h3l5.7-5.7a4 4 0 015-5l-2.5-2.5z"/></svg>',
  bank: '<svg width="17" height="17" viewBox="0 0 24 24" fill="none" stroke="currentColor" stroke-width="1.9" stroke-linecap="round" stroke-linejoin="round"><path d="M3 10h18M5 10v9M19 10v9M9 10v9M15 10v9M2 21h20M12 3l9 5H3l9-5z"/></svg>',
  none: '<svg width="34" height="34" viewBox="0 0 24 24" fill="none" stroke="currentColor" stroke-width="1.4" stroke-linecap="round" stroke-linejoin="round"><rect x="3" y="4" width="18" height="16" rx="2"/><path d="M3 10h18M8 15h8"/></svg>'
};

/* ---------- toast messages ---------- */
// The server's wording is shown exactly as it was written, never reworded.
function say(ok, text) {
  if (!text) { return; }
  var box = document.createElement('div');
  box.className = 'toast' + (ok ? '' : ' bad');
  box.innerHTML = (ok ? ICON.ok : ICON.bad) + '<div>' + esc(text) + '</div>';
  el('toasts').appendChild(box);

  window.setTimeout(function () {
    box.className += ' out';
    window.setTimeout(function () {
      if (box.parentNode) { box.parentNode.removeChild(box); }
    }, 220);
  }, ok ? 3600 : 5200);
}

/* ---------- talking to the C++ server ---------- */
function ask(path, done) {
  state.busy = true;
  var x = new XMLHttpRequest();
  x.open('GET', path, true);
  x.onload = function () {
    state.busy = false;
    var reply;
    try { reply = JSON.parse(x.responseText); }
    catch (e) { say(false, 'The server sent a reply the page could not read.'); return; }
    // Quiet replies (like loading a balance) carry no message worth showing.
    if (reply.msg) { say(reply.ok, reply.msg); }
    if (done) { done(reply); }
  };
  x.onerror = function () {
    state.busy = false;
    say(false, 'Cannot reach the server. Is bankgui.exe still running?');
  };
  x.send();
}

// Reads an input box and empties it afterwards.
function take(id) {
  var box = el(id);
  if (!box) { return ''; }
  var value = box.value.trim();
  box.value = '';
  return value;
}

/* ---------- modal: replaces prompt() and confirm() ---------- */
function closeModal() { el('modalHost').innerHTML = ''; }

/* A yes / no question. onYes runs only when the user agrees. */
function confirmBox(title, message, confirmLabel, danger, onYes) {
  el('modalHost').innerHTML =
    '<div class="veil" onclick="if(event.target===this)closeModal()">' +
      '<div class="modal" role="dialog" aria-modal="true">' +
        '<h3>' + esc(title) + '</h3>' +
        '<p>' + esc(message) + '</p>' +
        '<div class="actions">' +
          '<button class="btn ghost" onclick="closeModal()">Cancel</button>' +
          '<button class="btn ' + (danger ? 'danger' : 'primary') + '" id="mYes">' +
            esc(confirmLabel) + '</button>' +
        '</div>' +
      '</div>' +
    '</div>';
  el('mYes').onclick = function () { closeModal(); onYes(); };
  el('mYes').focus();
}

/* BONUS (OTP): the code the server made is shown the way an SMS would show
   it, then the customer types it back to prove they received it. */
function otpBox(otp, onTyped) {
  el('modalHost').innerHTML =
    '<div class="veil" onclick="if(event.target===this)closeModal()">' +
      '<div class="modal" role="dialog" aria-modal="true">' +
        '<h3>Confirm this transfer</h3>' +
        '<p>Transfers above the OTP limit need a one time password.</p>' +
        '<div class="otp-hint">Text message to the account holder' +
          '<b>' + esc(otp) + '</b></div>' +
        '<div class="field">' +
          '<label for="otpIn">Enter the 6 digit code</label>' +
          '<input id="otpIn" inputmode="numeric" maxlength="6" placeholder="000000" autocomplete="off">' +
        '</div>' +
        '<div class="actions">' +
          '<button class="btn ghost" onclick="cancelOtp()">Cancel</button>' +
          '<button class="btn primary" id="otpGo">Confirm transfer</button>' +
        '</div>' +
      '</div>' +
    '</div>';

  var go = function () {
    var typed = el('otpIn').value.trim();
    closeModal();
    onTyped(typed);
  };
  el('otpGo').onclick = go;
  el('otpIn').onkeydown = function (e) { if (e.key === 'Enter') { go(); } };
  el('otpIn').focus();
}
function cancelOtp() {
  closeModal();
  say(false, 'Transfer cancelled. No money was moved.');
}

/* ---------- login screen ---------- */
function setMode(which) {
  state.mode = which;
  el('swAtm').className   = (which === 'atm')   ? 'on' : '';
  el('swAdmin').className = (which === 'admin') ? 'on' : '';
  el('atmLoginForm').className   = (which === 'atm')   ? '' : 'hide';
  el('adminLoginForm').className = (which === 'admin') ? '' : 'hide';
}

function atmLogin() {
  var acc = el('li_acc').value.trim();
  var pin = el('li_pin').value.trim();
  if (!acc || !pin) { say(false, 'Please type both the account number and the PIN.'); return; }

  ask('/api/atm/login?acc=' + encodeURIComponent(acc) + '&pin=' + encodeURIComponent(pin),
    function (reply) {
      el('li_pin').value = '';
      if (!reply.ok) { return; }
      state.role  = 'atm';
      state.token = reply.data.token;
      enterApp();
    });
}

function adminLogin() {
  var pw = el('ad_pw').value;
  if (!pw) { say(false, 'Please type the administrator password.'); return; }

  ask('/api/admin/login?pw=' + encodeURIComponent(pw), function (reply) {
    el('ad_pw').value = '';
    if (!reply.ok) { return; }
    state.role  = 'admin';
    state.token = reply.data.token;
    enterApp();
  });
}

function logout() {
  var wasCustomer = (state.role === 'atm');
  state.role = null; state.token = 0; state.acct = null;
  el('appShell').className = 'app hide';
  el('loginScreen').className = 'login-wrap';
  el('li_acc').value = ''; el('li_pin').value = '';
  setMode(wasCustomer ? 'atm' : 'admin');
  say(true, wasCustomer ? 'Signed out. Please take your card.' : 'Administrator signed out.');
}

// Pressing Enter on a login box signs in, the way a real terminal behaves.
document.addEventListener('keydown', function (e) {
  if (e.key !== 'Enter') { return; }
  if (el('loginScreen').className.indexOf('hide') !== -1) { return; }
  if (state.mode === 'atm') { atmLogin(); } else { adminLogin(); }
});

/* ---------- the shell, and which menu each role gets ---------- */
var MENUS = {
  atm: [
    { id: 'overview', label: 'Overview',     icon: 'home', title: 'Account overview', crumb: 'Your balance and today’s limit' },
    { id: 'cash',     label: 'Deposit and withdraw', icon: 'cash', title: 'Deposit and withdraw', crumb: 'Move cash in or out of your account' },
    { id: 'transfer', label: 'Transfer',     icon: 'send', title: 'Transfer money',   crumb: 'Send money to another account' },
    { id: 'history',  label: 'Transactions', icon: 'list', title: 'Transactions',     crumb: 'Your mini statement' },
    { id: 'pin',      label: 'Change PIN',   icon: 'lock', title: 'Change PIN',       crumb: 'Set a new 4 digit PIN' }
  ],
  admin: [
    { id: 'accounts', label: 'All accounts',  icon: 'users', title: 'All accounts',   crumb: 'Every account held at the branch' },
    { id: 'create',   label: 'Open account',  icon: 'plus',  title: 'Open an account', crumb: 'Register a new customer' },
    { id: 'manage',   label: 'Manage account',icon: 'tool',  title: 'Manage an account', crumb: 'Look up, update, unlock or close' },
    { id: 'branch',   label: 'Branch actions',icon: 'bank',  title: 'Branch actions', crumb: 'Bank wide operations' }
  ]
};

function enterApp() {
  el('loginScreen').className = 'login-wrap hide';
  el('appShell').className = 'app';
  el('sideRole').textContent = (state.role === 'atm') ? 'ATM Terminal' : 'Staff Console';
  el('navLabel').textContent = (state.role === 'atm') ? 'Your account' : 'Administration';

  var menu = MENUS[state.role];
  var html = '';
  for (var i = 0; i < menu.length; i++) {
    html += '<button onclick="go(\'' + menu[i].id + '\')" id="nav_' + menu[i].id + '">' +
              ICON[menu[i].icon] + '<span>' + esc(menu[i].label) + '</span></button>';
  }
  el('navList').innerHTML = html;

  el('whoText').textContent = (state.role === 'atm') ? 'Signed in' : 'Administrator';
  go(menu[0].id);
}

// Switches which screen is on show.
function go(viewId) {
  state.view = viewId;
  var menu = MENUS[state.role];
  for (var i = 0; i < menu.length; i++) {
    var button = el('nav_' + menu[i].id);
    if (button) { button.className = (menu[i].id === viewId) ? 'on' : ''; }
    if (menu[i].id === viewId) {
      el('pageTitle').textContent = menu[i].title;
      el('pageCrumb').textContent = menu[i].crumb;
    }
  }
  render();
}

function render() {
  var views = el('views');
  switch (state.view) {
    case 'overview': views.innerHTML = viewOverview(); atmBalance(); break;
    case 'cash':     views.innerHTML = viewCash();     atmBalance(); break;
    case 'transfer': views.innerHTML = viewTransfer();  break;
    case 'history':  views.innerHTML = viewHistory();  atmTxns(); break;
    case 'pin':      views.innerHTML = viewPin();      break;
    case 'accounts': views.innerHTML = viewAccounts(); adminAccounts(); break;
    case 'create':   views.innerHTML = viewCreate();    break;
    case 'manage':   views.innerHTML = viewManage();    break;
    case 'branch':   views.innerHTML = viewBranch();   adminCash(); break;
  }
}

/* =========================================================================
   ATM SCREENS
   ========================================================================= */

function balanceCard() {
  return '' +
  '<div class="balance-card">' +
    '<div class="balance-top">' +
      '<div>' +
        '<div class="balance-label">Available balance</div>' +
        '<div class="balance-amount tnum" id="balAmt">' +
          '<span class="cur">Rs</span>0.00</div>' +
      '</div>' +
      '<div class="holder">' +
        '<div class="nm" id="balName">&nbsp;</div>' +
        '<div class="no" id="balNo">&nbsp;</div>' +
      '</div>' +
    '</div>' +
    '<div class="meter-wrap">' +
      '<div class="meter-row">' +
        '<span>Daily withdrawal limit</span>' +
        '<span class="tnum" id="limitText">&nbsp;</span>' +
      '</div>' +
      '<div class="meter" id="meter"><span id="meterFill" style="width:0%"></span></div>' +
    '</div>' +
    '<div class="balance-foot">' +
      '<span>Taken today <b class="tnum" id="tookToday">-</b></span>' +
      '<span>Still available <b class="tnum" id="stillToday">-</b></span>' +
      '<span>Cash in machine <b class="tnum" id="machineCash">-</b></span>' +
    '</div>' +
  '</div>';
}

function viewOverview() {
  return balanceCard() +
  '<div class="panel">' +
    '<div class="panel-head"><div>' +
      '<h2>Recent activity</h2>' +
      '<p>The five most recent entries on this account</p>' +
    '</div>' +
    '<button class="btn ghost sm" onclick="go(\'history\')">View all</button></div>' +
    '<div id="recentBox"><div class="skel"><div></div><div></div><div></div></div></div>' +
  '</div>';
}

function viewCash() {
  return balanceCard() +
  '<div class="grid c2">' +
    '<div class="panel">' +
      '<div class="panel-head"><div><h2>Deposit</h2>' +
        '<p>Add cash to your account</p></div></div>' +
      '<div class="panel-body">' +
        '<div class="field">' +
          '<label for="dep_amt">Amount</label>' +
          '<input id="dep_amt" inputmode="decimal" placeholder="5000" autocomplete="off">' +
          '<span class="help">Any positive amount is accepted.</span>' +
        '</div>' +
        '<div class="actions"><button class="btn primary" onclick="atmDeposit()">Deposit</button></div>' +
      '</div>' +
    '</div>' +
    '<div class="panel">' +
      '<div class="panel-head"><div><h2>Withdraw</h2>' +
        '<p>Take cash out of your account</p></div></div>' +
      '<div class="panel-body">' +
        '<div class="field">' +
          '<label for="wd_amt">Amount</label>' +
          '<input id="wd_amt" inputmode="decimal" placeholder="3000" autocomplete="off">' +
          '<span class="help">Checked against your balance, the daily limit and the cash in the machine.</span>' +
        '</div>' +
        '<div class="actions"><button class="btn primary" onclick="atmWithdraw()">Withdraw</button></div>' +
      '</div>' +
    '</div>' +
  '</div>';
}

function viewTransfer() {
  return '' +
  '<div class="panel">' +
    '<div class="panel-head"><div><h2>Send money</h2>' +
      '<p>The receiving account must exist and be active</p></div></div>' +
    '<div class="panel-body">' +
      '<div class="grid c2">' +
        '<div class="field">' +
          '<label for="tr_to">Send to account number</label>' +
          '<input id="tr_to" inputmode="numeric" placeholder="1003" autocomplete="off">' +
        '</div>' +
        '<div class="field">' +
          '<label for="tr_amt">Amount</label>' +
          '<input id="tr_amt" inputmode="decimal" placeholder="10000" autocomplete="off">' +
        '</div>' +
      '</div>' +
      '<div class="actions"><button class="btn primary" onclick="atmTransfer()">Review and send</button></div>' +
      '<p class="help" style="margin-top:12px">Large transfers ask for a one time password before any money moves.</p>' +
    '</div>' +
  '</div>';
}

function viewHistory() {
  return '' +
  '<div class="panel">' +
    '<div class="panel-head">' +
      '<div><h2>Mini statement</h2><p id="txnCount">Loading your transactions</p></div>' +
      '<select id="filter" onchange="atmTxns()" style="width:auto;min-width:170px">' +
        '<option value="all">All transactions</option>' +
        '<option value="deposit">Deposits only</option>' +
        '<option value="withdraw">Withdrawals only</option>' +
        '<option value="transfer">Transfers only</option>' +
      '</select>' +
    '</div>' +
    '<div id="txnBox"><div class="skel"><div></div><div></div><div></div></div></div>' +
  '</div>';
}

function viewPin() {
  return '' +
  '<div class="panel" style="max-width:520px">' +
    '<div class="panel-head"><div><h2>Change your PIN</h2>' +
      '<p>You must know the current PIN to set a new one</p></div></div>' +
    '<div class="panel-body">' +
      '<div class="grid c2">' +
        '<div class="field">' +
          '<label for="pin_old">Current PIN</label>' +
          '<input id="pin_old" type="password" inputmode="numeric" maxlength="4" placeholder="0000" autocomplete="off">' +
        '</div>' +
        '<div class="field">' +
          '<label for="pin_new">New PIN</label>' +
          '<input id="pin_new" type="password" inputmode="numeric" maxlength="4" placeholder="0000" autocomplete="off">' +
        '</div>' +
      '</div>' +
      '<div class="actions"><button class="btn primary" onclick="atmChangePin()">Update PIN</button></div>' +
      '<p class="help" style="margin-top:12px">The new PIN must be 4 digits and different from the old one.</p>' +
    '</div>' +
  '</div>';
}

/* ---------- ATM actions ---------- */
function atmBalance() {
  ask('/api/atm/balance?t=' + state.token, function (reply) {
    if (!reply.ok || !reply.data) { return; }
    var d = reply.data;
    state.acct = d;

    if (el('balAmt')) {
      el('balAmt').innerHTML = '<span class="cur">Rs</span>' + commas(d.balance);
      el('balName').textContent = d.name;
      el('balNo').textContent = 'Account ' + d.accNo + ' · ' + d.type;
      el('tookToday').textContent   = 'Rs ' + commas(d.takenToday);
      el('stillToday').textContent  = 'Rs ' + commas(d.stillAllowed);
      el('machineCash').textContent = 'Rs ' + commas(d.atmCash);
      el('limitText').textContent = 'Rs ' + commas(d.takenToday) + ' of Rs ' + commas(d.dailyLimit);

      // The meter turns amber then red as the customer nears the limit.
      var used = parseFloat(d.takenToday), cap = parseFloat(d.dailyLimit);
      var pct = (cap > 0) ? Math.min(100, (used / cap) * 100) : 0;
      el('meterFill').style.width = pct + '%';
      el('meter').className = 'meter' + (pct >= 100 ? ' full' : (pct >= 70 ? ' high' : ''));
    }
    if (el('recentBox')) { loadRecent(d.accNo); }
  });
}

// The overview shows only the last five entries, newest first.
function loadRecent() {
  ask('/api/atm/txns?t=' + state.token + '&filter=all', function (reply) {
    if (!el('recentBox')) { return; }
    if (!reply.ok || !reply.data || reply.data.length === 0) {
      el('recentBox').innerHTML = emptyState('No transactions yet',
        'Your deposits, withdrawals and transfers will appear here.');
      return;
    }
    var rows = reply.data.slice(-5).reverse();
    el('recentBox').innerHTML = txnTable(rows);
  });
}

function atmDeposit() {
  var amount = take('dep_amt');
  if (!amount) { say(false, 'Please type an amount to deposit.'); return; }
  ask('/api/atm/deposit?t=' + state.token + '&amt=' + encodeURIComponent(amount),
      function () { atmBalance(); });
}

function atmWithdraw() {
  var amount = take('wd_amt');
  if (!amount) { say(false, 'Please type an amount to withdraw.'); return; }
  ask('/api/atm/withdraw?t=' + state.token + '&amt=' + encodeURIComponent(amount),
      function () { atmBalance(); });
}

function atmTransfer() {
  var to     = el('tr_to').value.trim();
  var amount = el('tr_amt').value.trim();
  if (!to || !amount) { say(false, 'Please type both the account number and the amount.'); return; }

  // BONUS (OTP): the server decides whether this amount needs a code.
  ask('/api/atm/otp?t=' + state.token + '&amt=' + encodeURIComponent(amount), function (reply) {
    if (reply.ok && reply.data && reply.data.needed) {
      otpBox(reply.data.otp, function (typed) { sendTransfer(to, amount, typed); });
    } else {
      confirmBox('Send this transfer?',
                 'Rs ' + commas(amount) + ' will be sent to account ' + to + '.',
                 'Send money', false,
                 function () { sendTransfer(to, amount, 0); });
    }
  });
}

function sendTransfer(to, amount, otp) {
  ask('/api/atm/transfer?t=' + state.token +
      '&to='  + encodeURIComponent(to) +
      '&amt=' + encodeURIComponent(amount) +
      '&otp=' + encodeURIComponent(otp),
      function (reply) {
        if (reply.ok) { el('tr_to').value = ''; el('tr_amt').value = ''; }
      });
}

function atmChangePin() {
  var oldPin = take('pin_old');
  var newPin = take('pin_new');
  if (!oldPin || !newPin) { say(false, 'Please type both the current PIN and the new PIN.'); return; }
  ask('/api/atm/changepin?t=' + state.token +
      '&old=' + encodeURIComponent(oldPin) +
      '&new=' + encodeURIComponent(newPin), null);
}

function atmTxns() {
  var box = el('txnBox');
  if (!box) { return; }
  var filter = el('filter').value;
  box.innerHTML = '<div class="skel"><div></div><div></div><div></div></div>';

  ask('/api/atm/txns?t=' + state.token + '&filter=' + filter, function (reply) {
    if (!el('txnBox')) { return; }
    if (!reply.ok || !reply.data) { el('txnBox').innerHTML = ''; return; }

    el('txnCount').textContent = reply.data.length +
      (reply.data.length === 1 ? ' transaction' : ' transactions');

    if (reply.data.length === 0) {
      el('txnBox').innerHTML = emptyState('Nothing to show',
        'No transactions of that kind on this account yet.');
      return;
    }
    el('txnBox').innerHTML = txnTable(reply.data.slice().reverse());
  });
}

// Money coming in is green, money going out is red, so the direction of a
// transaction can be read without stopping to think about the word.
function txnTable(rows) {
  var html = '<div class="table-scroll"><table><thead><tr>' +
             '<th>Reference</th><th>Type</th><th class="num">Amount</th>' +
             '<th>Date and time</th><th class="num">Balance after</th>' +
             '</tr></thead><tbody>';

  for (var i = 0; i < rows.length; i++) {
    var row = rows[i];
    var incoming = (row.type === 'DEPOSIT' || row.type === 'TRANSFER-IN' ||
                    row.type === 'PROFIT'  || row.type === 'OPEN');
    var mark = incoming ? '+' : '-';
    var css  = incoming ? 'in' : 'out';

    html += '<tr>' +
      '<td class="tnum">' + esc(row.id) + '</td>' +
      '<td><span class="tx ' + css + '"><i>' + mark + '</i>' + esc(row.type) + '</span></td>' +
      '<td class="num amt ' + css + '">' + mark + ' ' + commas(esc(row.amount)) + '</td>' +
      '<td>' + esc(row.when) + '</td>' +
      '<td class="num strong">' + commas(esc(row.balance)) + '</td>' +
    '</tr>';
  }
  return html + '</tbody></table></div>';
}

function emptyState(title, hint) {
  return '<div class="empty">' + ICON.none +
         '<p>' + esc(title) + '</p>' +
         '<p class="hint">' + esc(hint) + '</p></div>';
}

/* =========================================================================
   STAFF SCREENS
   ========================================================================= */

function viewAccounts() {
  return '' +
  '<div class="stats" id="statRow">' +
    '<div class="stat"><div class="k">Accounts</div><div class="v tnum" id="stAcc">-</div></div>' +
    '<div class="stat"><div class="k">Money held</div><div class="v tnum" id="stMoney"><small>Rs</small>-</div></div>' +
    '<div class="stat"><div class="k">Active</div><div class="v tnum" id="stActive">-</div></div>' +
    '<div class="stat"><div class="k">Locked</div><div class="v tnum" id="stLocked">-</div></div>' +
  '</div>' +
  '<div class="panel">' +
    '<div class="panel-head">' +
      '<div><h2>Account register</h2><p>Every account currently on file</p></div>' +
      '<button class="btn ghost sm" onclick="adminAccounts()">Refresh</button>' +
    '</div>' +
    '<div id="accBox"><div class="skel"><div></div><div></div><div></div></div></div>' +
  '</div>';
}

function viewCreate() {
  return '' +
  '<div class="panel" style="max-width:720px">' +
    '<div class="panel-head"><div><h2>New customer account</h2>' +
      '<p>The CNIC must not already belong to another account</p></div></div>' +
    '<div class="panel-body">' +
      '<div class="grid c2">' +
        '<div class="field">' +
          '<label for="c_name">Customer name</label>' +
          '<input id="c_name" placeholder="Amina Tariq" autocomplete="off">' +
        '</div>' +
        '<div class="field">' +
          '<label for="c_cnic">CNIC</label>' +
          '<input id="c_cnic" inputmode="numeric" maxlength="13" placeholder="3520112345671" autocomplete="off">' +
          '<span class="help">13 digits, no dashes.</span>' +
        '</div>' +
      '</div>' +
      '<div class="grid c3" style="margin-top:14px">' +
        '<div class="field">' +
          '<label for="c_type">Account type</label>' +
          '<select id="c_type">' +
            '<option value="current">Current</option>' +
            '<option value="savings">Savings</option>' +
          '</select>' +
        '</div>' +
        '<div class="field">' +
          '<label for="c_pin">Starting PIN</label>' +
          '<input id="c_pin" inputmode="numeric" maxlength="4" placeholder="1234" autocomplete="off">' +
        '</div>' +
        '<div class="field">' +
          '<label for="c_dep">Opening deposit</label>' +
          '<input id="c_dep" inputmode="decimal" placeholder="10000" autocomplete="off">' +
          '<span class="help">Minimum Rs 10,000.00.</span>' +
        '</div>' +
      '</div>' +
      // Named differently from the "Open account" menu item on the left, so
      // the two are never mistaken for each other on the same screen.
      '<div class="actions"><button class="btn primary" onclick="adminCreate()">Create account</button></div>' +
    '</div>' +
  '</div>';
}

function viewManage() {
  return '' +
  '<div class="panel">' +
    '<div class="panel-head"><div><h2>Find an account</h2>' +
      '<p>Look the account up first, then choose what to do with it</p></div></div>' +
    '<div class="panel-body">' +
      '<div class="grid c2">' +
        '<div class="field">' +
          '<label for="op_acc">Account number</label>' +
          '<input id="op_acc" inputmode="numeric" placeholder="1002" autocomplete="off">' +
        '</div>' +
        '<div class="field">' +
          '<label for="op_name">New name</label>' +
          '<input id="op_name" placeholder="Only needed when renaming" autocomplete="off">' +
        '</div>' +
      '</div>' +
      '<div class="actions">' +
        '<button class="btn primary" onclick="adminSearch()">Look up</button>' +
        '<button class="btn ghost"   onclick="adminUpdate()">Save new name</button>' +
        '<button class="btn ghost"   onclick="adminUnlock()">Unlock account</button>' +
        '<button class="btn danger"  onclick="adminDelete()">Close account</button>' +
      '</div>' +
    '</div>' +
    '<div id="searchBox"></div>' +
  '</div>';
}

function viewBranch() {
  return '' +
  '<div class="grid c2">' +
    '<div class="panel">' +
      '<div class="panel-head"><div><h2>Savings profit run</h2>' +
        '<p>Pays profit into every active savings account</p></div></div>' +
      '<div class="panel-body">' +
        '<p class="help">Each payment is written to transactions.txt as its own record, ' +
          'so customers can see it on their statement.</p>' +
        '<div class="actions">' +
          '<button class="btn primary" onclick="adminProfit()">Run profit payment</button>' +
        '</div>' +
      '</div>' +
    '</div>' +
    '<div class="panel">' +
      '<div class="panel-head"><div><h2>Cash inventory</h2>' +
        '<p>Notes currently loaded in the machine</p></div></div>' +
      '<div class="panel-body">' +
        '<div class="balance-label">Cash available to dispense</div>' +
        '<div class="balance-amount tnum" id="cashAmt" style="font-size:31px">' +
          '<span class="cur">Rs</span>-</div>' +
        '<div class="actions">' +
          '<button class="btn ghost" onclick="adminCash()">Refresh reading</button>' +
        '</div>' +
      '</div>' +
    '</div>' +
  '</div>';
}

/* ---------- staff actions ---------- */
function adminAccounts() {
  var box = el('accBox');
  if (box) { box.innerHTML = '<div class="skel"><div></div><div></div><div></div></div>'; }

  ask('/api/admin/accounts?t=' + state.token, function (reply) {
    if (!el('accBox')) { return; }
    if (!reply.ok || !reply.data) { el('accBox').innerHTML = ''; return; }

    var list = reply.data, money = 0, active = 0, locked = 0;
    for (var i = 0; i < list.length; i++) {
      money += parseFloat(list[i].balance.replace(/,/g, ''));
      if (list[i].status === 'active') { active++; } else { locked++; }
    }
    el('stAcc').textContent    = list.length;
    el('stMoney').innerHTML    = '<small>Rs</small>' + commas(money.toFixed(2));
    el('stActive').textContent = active;
    el('stLocked').textContent = locked;

    if (list.length === 0) {
      el('accBox').innerHTML = emptyState('No accounts yet',
        'Use "Open account" to register the first customer.');
      return;
    }

    var html = '<div class="table-scroll"><table><thead><tr>' +
               '<th>Account</th><th>Customer</th><th>CNIC</th><th>Type</th>' +
               '<th class="num">Balance</th><th>Status</th>' +
               '</tr></thead><tbody>';
    for (var j = 0; j < list.length; j++) {
      var a = list[j];
      html += '<tr>' +
        '<td class="tnum strong">' + esc(a.accNo) + '</td>' +
        '<td class="strong">' + esc(a.name) + '</td>' +
        '<td class="tnum">' + esc(a.cnic) + '</td>' +
        '<td><span class="badge ' + esc(a.type) + '">' + esc(a.type) + '</span></td>' +
        '<td class="num strong">' + commas(esc(a.balance)) + '</td>' +
        '<td><span class="badge ' + esc(a.status) + '">' + esc(a.status) + '</span></td>' +
      '</tr>';
    }
    el('accBox').innerHTML = html + '</tbody></table></div>';
  });
}

function adminCreate() {
  var name = el('c_name').value.trim();
  var cnic = el('c_cnic').value.trim();
  var pin  = el('c_pin').value.trim();
  var dep  = el('c_dep').value.trim();
  if (!name || !cnic || !pin || !dep) { say(false, 'Please fill in every field.'); return; }

  ask('/api/admin/create?t=' + state.token +
      '&name=' + encodeURIComponent(name) +
      '&cnic=' + encodeURIComponent(cnic) +
      '&type=' + encodeURIComponent(el('c_type').value) +
      '&pin='  + encodeURIComponent(pin) +
      '&dep='  + encodeURIComponent(dep),
    function (reply) {
      if (!reply.ok) { return; }
      el('c_name').value = ''; el('c_cnic').value = '';
      el('c_pin').value  = ''; el('c_dep').value  = '';
    });
}

function adminSearch() {
  var acc = el('op_acc').value.trim();
  if (!acc) { say(false, 'Please type an account number to look up.'); return; }

  ask('/api/admin/search?t=' + state.token + '&acc=' + encodeURIComponent(acc), function (reply) {
    if (!el('searchBox')) { return; }
    if (!reply.ok || !reply.data) { el('searchBox').innerHTML = ''; return; }
    var d = reply.data;

    el('searchBox').innerHTML =
      '<div class="table-scroll"><table class="kv"><tbody>' +
        kvRow('Account number', '<span class="tnum">' + esc(d.accNo) + '</span>') +
        kvRow('Customer name',  esc(d.name)) +
        kvRow('CNIC',           '<span class="tnum">' + esc(d.cnic) + '</span>') +
        kvRow('Account type',   '<span class="badge ' + esc(d.type) + '">' + esc(d.type) + '</span>') +
        kvRow('PIN',            '<span style="letter-spacing:.2em">&bull;&bull;&bull;&bull;</span> ' +
                                '<span class="help">never shown</span>') +
        kvRow('Balance',        '<span class="tnum strong">Rs ' + commas(esc(d.balance)) + '</span>') +
        kvRow('Status',         '<span class="badge ' + esc(d.status) + '">' + esc(d.status) + '</span>') +
        kvRow('Wrong PIN tries', esc(d.tries) + ' of 3') +
        kvRow('Withdrawn today', '<span class="tnum">Rs ' + commas(esc(d.takenToday)) + '</span>') +
      '</tbody></table></div>';
  });
}
function kvRow(key, value) {
  return '<tr><th>' + esc(key) + '</th><td>' + value + '</td></tr>';
}

function adminUpdate() {
  var acc  = el('op_acc').value.trim();
  var name = el('op_name').value.trim();
  if (!acc || !name) { say(false, 'Type the account number and the new name.'); return; }
  ask('/api/admin/update?t=' + state.token +
      '&acc='  + encodeURIComponent(acc) +
      '&name=' + encodeURIComponent(name),
      function (reply) { if (reply.ok) { el('op_name').value = ''; adminSearch(); } });
}

function adminUnlock() {
  var acc = el('op_acc').value.trim();
  if (!acc) { say(false, 'Type the account number to unlock.'); return; }
  ask('/api/admin/unlock?t=' + state.token + '&acc=' + encodeURIComponent(acc),
      function (reply) { if (reply.ok) { adminSearch(); } });
}

function adminDelete() {
  var acc = el('op_acc').value.trim();
  if (!acc) { say(false, 'Type the account number to close.'); return; }

  confirmBox('Close account ' + acc + '?',
             'The account is removed for good. Its past transactions stay in the records.',
             'Close account', true,
    function () {
      ask('/api/admin/delete?t=' + state.token + '&acc=' + encodeURIComponent(acc),
        function (reply) {
          if (reply.ok) { el('searchBox').innerHTML = ''; el('op_acc').value = ''; }
        });
    });
}

function adminProfit() {
  confirmBox('Run the profit payment?',
             'Profit is added to every active savings account that holds money.',
             'Run payment', false,
    function () { ask('/api/admin/profit?t=' + state.token, null); });
}

function adminCash() {
  ask('/api/admin/cash?t=' + state.token, function (reply) {
    if (!el('cashAmt') || !reply.ok || !reply.data) { return; }
    el('cashAmt').innerHTML = '<span class="cur">Rs</span>' + commas(reply.data.cash);
  });
}

/* The page opens on the customer login, the same way an ATM sits waiting. */
setMode('atm');
</script>
</body>
</html>
)PAGE";

/* -------------------------------------------------------------------------
 * SECTION 8 - ROUTING
 *
 * Decides which Bank function to run for the address the browser asked for.
 * This is the web version of the switch statement in the console menus - it
 * only chooses what to run, it contains no banking rules itself.
 *--------------------------------------------------------------------------*/

// Turns text into a whole number, giving back 0 when the text is not a number.
/* -------------------------------------------------------------------------
 * SECTION 8 - ROUTING
 *
 * Decides which Bank operation to run for the address the browser asked for,
 * then turns the Result it gets back into JSON. This is the web version of
 * the switch statement in the console menus: it only chooses what to run and
 * how to show the answer. Not one banking rule is written here.
 *--------------------------------------------------------------------------*/

// Turns text into a whole number, giving back 0 when the text is not a number.
long textToNum(const string& text) {
    if (text.empty() || !isAllDigits(text)) {
        return 0;
    }
    long value = 0;
    stringstream numStream(text);
    numStream >> value;
    return value;
}

// Turns text into an amount of money, giving back -1 when it is not a number.
// The browser sends text, so this is the web version of readMoney().
double textToMoney(const string& text) {
    if (!isNumber(text)) {
        return -1.0;
    }
    double value = 0.0;
    stringstream numStream(text);
    numStream >> value;
    return value;
}

// Turns a Result from class Bank straight into a JSON reply.
string resultToJson(const Result& r) {
    return jsonReply(r.ok, r.msg, "");
}

// Builds the JSON for one account, used by the admin screens.
string accountToJson(const Account& a) {
    string out = "{\"accNo\":" + numToText(a.accNo);
    out += ",\"name\":\""    + jsonEscape(a.name) + "\"";
    out += ",\"cnic\":\""    + jsonEscape(a.cnic) + "\"";
    out += ",\"type\":\""    + a.accType + "\"";
    out += ",\"balance\":\"" + moneyToText(a.balance) + "\"";
    out += ",\"status\":\""  + a.status + "\"";
    out += ",\"tries\":"     + numToText(a.tries);
    out += ",\"takenToday\":\"" + moneyToText(a.takenToday) + "\"";
    out += "}";
    return out;
}

string handleRequest(const string& path, const string& query) {

    /* ---- ADMIN ---- */
    if (path == "/api/admin/login") {
        if (getParam(query, "pw") != ADMIN_PW) {
            bank.audit("FAILED ADMIN LOGIN ATTEMPT (web GUI)");
            return jsonReply(false, "Wrong admin password.", "");
        }
        adminToken = makeToken();
        bank.audit("ADMIN LOGGED IN (web GUI)");
        return jsonReply(true, "Welcome, administrator.",
                         "{\"token\":" + numToText(adminToken) + "}");
    }

    // Every other admin address needs a matching token.
    if (path.rfind("/api/admin/", 0) == 0) {
        if (adminToken == 0 || textToNum(getParam(query, "t")) != adminToken) {
            return jsonReply(false, "Please log in as administrator first.", "");
        }

        if (path == "/api/admin/accounts") {
            string list = "[";
            double total = 0.0;
            for (int i = 0; i < bank.getAccountCount(); i++) {
                if (i > 0) {
                    list += ",";
                }
                Account a = bank.getAccount(i);
                list += accountToJson(a);
                total += a.balance;
            }
            list += "]";
            // The count and the total are drawn as figures at the top of the
            // screen, so they are sent as data rather than as a message.
            (void)total;
            return jsonReply(true, "", list);
        }

        if (path == "/api/admin/create") {
            string pinText = getParam(query, "pin");
            if (pinText.length() != 4 || !isAllDigits(pinText)) {
                return jsonReply(false, "The PIN must be exactly 4 digits.", "");
            }
            double deposit = textToMoney(getParam(query, "dep"));
            if (deposit < 0.0) {
                return jsonReply(false, "Opening deposit must be a positive number.", "");
            }
            // class Bank checks every other rule.
            return resultToJson(bank.createAccount(getParam(query, "name"),
                                                   getParam(query, "cnic"),
                                                   getParam(query, "type"),
                                                   (int)textToNum(pinText),
                                                   deposit));
        }

        if (path == "/api/admin/search") {
            int index = bank.findByAccNo(textToNum(getParam(query, "acc")));
            if (index == -1) {
                return jsonReply(false, "No account with that number.", "");
            }
            return jsonReply(true, "Account found.", accountToJson(bank.getAccount(index)));
        }

        if (path == "/api/admin/update") {
            return resultToJson(bank.updateName(textToNum(getParam(query, "acc")),
                                                getParam(query, "name")));
        }
        if (path == "/api/admin/delete") {
            return resultToJson(bank.deleteAccount(textToNum(getParam(query, "acc"))));
        }
        if (path == "/api/admin/unlock") {
            return resultToJson(bank.unlockAccount(textToNum(getParam(query, "acc"))));
        }
        if (path == "/api/admin/profit") {
            int paidCount = 0;
            double totalPaid = 0.0;
            return resultToJson(bank.applyProfit(paidCount, totalPaid));
        }
        if (path == "/api/admin/cash") {
            // The amount is sent as data as well as in the message, so the
            // screen can show it as a figure instead of only as a sentence.
            string cashData = "{\"cash\":\"" + moneyToText(bank.getAtmCash()) + "\"";
            cashData += ",\"loaded\":\"" + moneyToText(START_CASH) + "\"}";
            return jsonReply(true, "Cash inside the machine: " +
                             moneyToText(bank.getAtmCash()) + " (loaded with " +
                             moneyToText(START_CASH) + ").", cashData);
        }
    }

    /* ---- ATM ---- */
    if (path == "/api/atm/login") {
        string pinText = getParam(query, "pin");
        // RULE: the PIN must be exactly 4 digits.
        if (pinText.length() != 4 || !isAllDigits(pinText)) {
            return jsonReply(false, "The PIN must be exactly 4 digits.", "");
        }
        string msg;
        // class Bank counts the wrong tries and locks the account itself.
        int index = bank.login(textToNum(getParam(query, "acc")),
                               (int)textToNum(pinText), msg);
        if (index == -1) {
            return jsonReply(false, msg, "");
        }
        atmIndex = index;
        atmToken = makeToken();
        return jsonReply(true, msg, "{\"token\":" + numToText(atmToken) + "}");
    }

    // Every other ATM address needs a matching token.
    if (path.rfind("/api/atm/", 0) == 0) {
        if (atmToken == 0 || textToNum(getParam(query, "t")) != atmToken) {
            return jsonReply(false, "Please log in first.", "");
        }

        if (path == "/api/atm/balance") {
            Account a = bank.getAccount(atmIndex);
            string out = "{\"accNo\":" + numToText(a.accNo);
            out += ",\"name\":\""    + jsonEscape(a.name) + "\"";
            out += ",\"type\":\""    + a.accType + "\"";
            out += ",\"balance\":\"" + moneyToText(a.balance) + "\"";
            out += ",\"takenToday\":\"" + moneyToText(a.takenToday) + "\"";
            out += ",\"stillAllowed\":\"" + moneyToText(bank.stillAllowedToday(atmIndex)) + "\"";
            out += ",\"atmCash\":\"" + moneyToText(bank.getAtmCash()) + "\"";
            out += ",\"dailyLimit\":\"" + moneyToText(DAILY_LIMIT) + "\"";
            out += "}";
            // No message: loading a balance is housekeeping the screen does on
            // its own, not something the customer asked for and needs told.
            return jsonReply(true, "", out);
        }

        if (path == "/api/atm/deposit") {
            double amount = textToMoney(getParam(query, "amt"));
            if (amount < 0.0) {
                return jsonReply(false, "Amount must be a positive number (digits only).", "");
            }
            return resultToJson(bank.deposit(atmIndex, amount));
        }

        if (path == "/api/atm/withdraw") {
            double amount = textToMoney(getParam(query, "amt"));
            if (amount < 0.0) {
                return jsonReply(false, "Amount must be a positive number (digits only).", "");
            }
            string receiptFile;
            Result r = bank.withdraw(atmIndex, amount, receiptFile);
            if (r.ok && !receiptFile.empty()) {
                r.msg += " Receipt saved as " + receiptFile + ".";
            }
            return resultToJson(r);
        }

        if (path == "/api/atm/otp") {
            // BONUS (OTP): says whether this amount needs a code, and makes one.
            double amount = textToMoney(getParam(query, "amt"));
            if (amount > OTP_LIMIT) {
                pendingOtp = 100000 + (rand() % 900000);
                return jsonReply(true, "This transfer needs a one time password.",
                                 "{\"needed\":true,\"otp\":" + numToText(pendingOtp) + "}");
            }
            pendingOtp = 0;
            return jsonReply(true, "", "{\"needed\":false,\"otp\":0}");
        }

        if (path == "/api/atm/transfer") {
            double amount = textToMoney(getParam(query, "amt"));
            if (amount < 0.0) {
                return jsonReply(false, "Amount must be a positive number (digits only).", "");
            }
            int typedOtp = (int)textToNum(getParam(query, "otp"));

            // BONUS (OTP): a wrong code cancels before any money moves.
            if (amount > OTP_LIMIT) {
                if (pendingOtp == 0 || typedOtp != pendingOtp) {
                    bank.audit("TRANSFER CANCELLED - wrong OTP (web GUI)");
                    pendingOtp = 0;
                    return jsonReply(false,
                        "Wrong OTP. The transfer was cancelled and no money moved.", "");
                }
            }
            pendingOtp = 0;
            return resultToJson(bank.transfer(atmIndex,
                                              textToNum(getParam(query, "to")),
                                              amount));
        }

        if (path == "/api/atm/changepin") {
            string oldText = getParam(query, "old");
            string newText = getParam(query, "new");
            if (oldText.length() != 4 || !isAllDigits(oldText) ||
                newText.length() != 4 || !isAllDigits(newText)) {
                return jsonReply(false, "Both PINs must be exactly 4 digits.", "");
            }
            return resultToJson(bank.changePin(atmIndex, (int)textToNum(oldText),
                                                         (int)textToNum(newText)));
        }

        if (path == "/api/atm/txns") {
            // BONUS (transaction filter): class Bank does the filtering.
            Account a = bank.getAccount(atmIndex);
            vector< vector<string> > rows = bank.getTxns(a.accNo, getParam(query, "filter"));

            string list = "[";
            for (size_t i = 0; i < rows.size(); i++) {
                if (i > 0) {
                    list += ",";
                }
                list += "{\"id\":\""      + jsonEscape(rows[i][0]) + "\"";
                list += ",\"type\":\""    + jsonEscape(rows[i][2]) + "\"";
                list += ",\"amount\":\""  + jsonEscape(rows[i][3]) + "\"";
                list += ",\"when\":\""    + jsonEscape(rows[i][4]) + "\"";
                list += ",\"balance\":\"" + jsonEscape(rows[i][5]) + "\"}";
            }
            list += "]";
            // The screen prints the count in its own heading, so there is no
            // need to pop a message up as well every time the list refreshes.
            return jsonReply(true, "", list);
        }
    }

    return jsonReply(false, "Unknown request.", "");
}

/* -------------------------------------------------------------------------
 * SECTION 9 - THE WEB SERVER AND MAIN
 *
 * Only five socket functions are used:
 *   socket()  - make a connection point
 *   bind()    - attach it to port 8080 on this computer
 *   listen()  - start waiting for browsers
 *   accept()  - take the next browser that knocks
 *   recv/send - read its request and write the answer
 *--------------------------------------------------------------------------*/

// Wraps an answer in the few lines of HTTP header a browser expects.
string httpResponse(const string& contentType, const string& body) {
    stringstream out;
    out << "HTTP/1.1 200 OK\r\n";
    out << "Content-Type: " << contentType << "\r\n";
    out << "Content-Length: " << body.length() << "\r\n";
    out << "Connection: close\r\n";
    out << "\r\n";
    out << body;
    return out.str();
}

int main() {
    srand((unsigned int)time(0));

    // Windows needs sockets switched on before they can be used.
    WSADATA wsaData;
    if (WSAStartup(MAKEWORD(2, 2), &wsaData) != 0) {
        cout << "Could not start Windows sockets.\n";
        return 1;
    }

    // 1. Make a connection point.
    SOCKET listener = socket(AF_INET, SOCK_STREAM, 0);
    if (listener == INVALID_SOCKET) {
        cout << "Could not create the socket.\n";
        WSACleanup();
        return 1;
    }

    // Let the port be reused straight away if the program is restarted.
    int yes = 1;
    setsockopt(listener, SOL_SOCKET, SO_REUSEADDR, (char*)&yes, sizeof(yes));

    // 2. Attach it to port 8080 on this computer.
    sockaddr_in address;
    address.sin_family = AF_INET;
    address.sin_addr.s_addr = inet_addr("127.0.0.1");   // this computer only
    address.sin_port = htons(PORT);

    if (bind(listener, (sockaddr*)&address, sizeof(address)) == SOCKET_ERROR) {
        cout << "Port " << PORT << " is already in use. Close the other program "
             << "or change PORT at the top of this file.\n";
        closesocket(listener);
        WSACleanup();
        return 1;
    }

    // 3. Start waiting for browsers.
    if (listen(listener, 10) == SOCKET_ERROR) {
        cout << "Could not listen on port " << PORT << ".\n";
        closesocket(listener);
        WSACleanup();
        return 1;
    }

    cout << "\n";
    cout << "  ---------------------------------------------------------\n";
    cout << "     BANKING SYSTEM - WEB FRONT-END (bonus feature)\n";
    cout << "  ---------------------------------------------------------\n";
    cout << "     Loaded " << bank.getAccountCount() << " account(s) from "
         << ACC_FILE << ".\n\n";
    cout << "     Now open your browser at:  http://localhost:" << PORT << "\n\n";
    cout << "     Admin password: " << ADMIN_PW << "\n";
    cout << "     Press Ctrl+C in this window to stop the server.\n";
    cout << "  ---------------------------------------------------------\n\n";

    // 4. Serve one browser request at a time, for ever.
    while (true) {
        SOCKET client = accept(listener, NULL, NULL);
        if (client == INVALID_SOCKET) {
            continue;
        }

        // Read what the browser asked for.
        char buffer[8192];
        int got = recv(client, buffer, sizeof(buffer) - 1, 0);
        if (got <= 0) {
            closesocket(client);
            continue;
        }
        buffer[got] = '\0';
        string request(buffer);

        // The first line looks like:  GET /api/atm/balance?t=5 HTTP/1.1
        string firstLine = request.substr(0, request.find("\r\n"));
        vector<string> parts = splitLine(firstLine, ' ');

        string reply;
        if (parts.size() < 2) {
            reply = httpResponse("application/json",
                                 jsonReply(false, "Bad request.", ""));
        } else {
            string target = parts[1];
            string path = target;
            string query = "";
            size_t questionMark = target.find('?');
            if (questionMark != string::npos) {
                path  = target.substr(0, questionMark);
                query = target.substr(questionMark + 1);
            }

            if (path == "/" || path == "/index.html") {
                reply = httpResponse("text/html; charset=utf-8", string(WEB_PAGE));
            } else if (path == "/favicon.ico") {
                reply = httpResponse("text/plain", "");
            } else {
                cout << "  " << nowText() << "  " << path << "\n";
                reply = httpResponse("application/json", handleRequest(path, query));
            }
        }

        send(client, reply.c_str(), (int)reply.length(), 0);
        closesocket(client);
    }

    closesocket(listener);
    WSACleanup();
    return 0;
}
