#pragma once
// The setup pages: a menu, a list of WiFi networks, the Dexcom account, the low and
// high limits, updates, and a keyboard. This file only draws them and works out what was tapped.
// GlucoseScreen.ino does the connecting and saving.
#include <string>
#include <vector>
#include "screen.h"
#include "dexcom.h"  // for Account
#include "updates.h"

class SetupScreen {
public:
  enum Action { NOTHING, REDRAW, FIND_WIFI, CONNECT, SAVE_ACCOUNT, SAVE_LIMITS, BRIGHTNESS_STEP, FIX_TOUCH, CHECK_UPDATE,
                INSTALL_UPDATE, CLOSE };

  // Filled in by GlucoseScreen.ino before the pages are shown.
  std::string wifiInUse;
  int brightnessStep = 1;
  Account accountInUse;
  Limits limits;  // changed on its page, and saved with SAVE_LIMITS after every tap
  Updates updates;
  bool hasAccount = true;  // false when the readings don't come from Dexcom

  // What the person chose and typed. account starts as the one in use.
  std::string wifiName, wifiPassword;
  Account account;

  // Leaving the account page without saving drops what was typed there.
  void showMenu() {
    account = accountInUse;
    open(MENU);
  }

  void showNetworks(const std::vector<WifiNetwork> &found) {
    networks = found;
    listPage = 0;
    open(NETWORKS);
  }

  void showAccount(const char *text = "") {
    note = text;
    open(ACCOUNT);
  }

  // text says why looking or installing failed, or "".
  // lookFailed says which: "Try again" repeats that, and never installs after a failed look.
  void showUpdates(const char *text = "", bool lookFailed = false) {
    note = text;
    lookAgain = lookFailed;
    open(UPDATES);
  }

  void showWifiPassword(const char *text = "") { type(WIFI_PASSWORD, wifiPassword, text); }

  void showMessage(const char *line1, const char *line2 = "") {
    message1 = line1;
    message2 = line2;
    open(MESSAGE);
  }

  // Call again and again while the screen is touched. A key counts only after
  // the same one was seen twice, because a single touch reading can be wrong.
  Action touch(int x, int y) {
    int hit = -1;
    for (size_t i = 0; i < keys.size(); i++) {
      const Key &k = keys[i];
      if (x >= k.x && x < k.x + k.w && y >= k.y && y < k.y + k.h) hit = i;
    }
    bool sure = hit == lastHit;
    lastHit = hit;
    if (!sure || hit == pressed) return NOTHING;
    pressed = hit;
    return REDRAW;
  }

  // Forget the highlighted key without doing what it says.
  void cancelTouch() { pressed = lastHit = -1; }

  // Call when the finger is lifted. Does what the highlighted key says.
  Action release() {
    int hit = pressed;
    cancelTouch();
    if (hit < 0) return NOTHING;
    int code = keys[hit].code;
    switch (code) {
      case K_CLOSE:      return CLOSE;
      case K_WIFI:       return FIND_WIFI;
      case K_TOUCH:      return FIX_TOUCH;
      case K_BRIGHTNESS: return BRIGHTNESS_STEP;
      case K_UPDATES:    return CHECK_UPDATE;
      case K_INSTALL:    return INSTALL_UPDATE;
      case K_MENU:       showMenu(); return REDRAW;
      case K_ACCOUNT:    showAccount(); return REDRAW;
      case K_LIMITS:     open(LIMITS); return REDRAW;
      case K_LOW_LESS:   return moveLow(-LIMIT_STEP);
      case K_LOW_MORE:   return moveLow(LIMIT_STEP);
      case K_HIGH_LESS:  return moveHigh(-LIMIT_STEP);
      case K_HIGH_MORE:  return moveHigh(LIMIT_STEP);
      case K_PREV:       listPage--; open(NETWORKS); return REDRAW;
      case K_NEXT:       listPage++; open(NETWORKS); return REDRAW;
      case K_USERNAME:   type(USERNAME, account.username); return REDRAW;
      case K_PASSWORD:   type(PASSWORD, ""); return REDRAW;  // never show the old one
      case K_REGION:     account.outsideUs = !account.outsideUs; showAccount(); return REDRAW;
      case K_SAVE:
        if (account.complete()) return SAVE_ACCOUNT;
        showAccount("Fill in both first");
        return REDRAW;
    }
    if (code >= K_NETWORK) return choose(networks[code - K_NETWORK]);
    return keyboard(code);
  }

  void draw(LGFX_Sprite &c) {
    c.fillScreen(C_BLACK);
    c.setTextSize(1);
    c.setFont(&fonts::DejaVu18);
    c.setTextDatum(textdatum_t::middle_left);
    c.setTextColor(C_WHITE);
    switch (page) {
      case MESSAGE:
        c.setTextDatum(textdatum_t::middle_center);
        c.drawString(message1.c_str(), 160, 100);
        c.setTextColor(C_YELLOW);
        c.drawString(fit(c, message2, 310, false).c_str(), 160, 135);
        return;
      case MENU:
        c.drawString("Set up", 8, 16);
        c.drawString("Version", 10, 226);
        c.setTextDatum(textdatum_t::middle_right);
        c.setTextColor(C_GREY);
        c.drawString(updates.versionText().c_str(), 310, 226);
        break;
      case NETWORKS:
        c.drawString(networks.empty() ? "No WiFi found" : "Choose your WiFi", 8, 16);
        break;
      case ACCOUNT:
        if (*note) c.setTextColor(C_YELLOW);
        c.drawString(*note ? note : "Dexcom account", 8, 16);
        break;
      case LIMITS:
        c.drawString("Low and high", 8, 16);
        c.drawString("Low: under", 8, 71);
        c.drawString("High: over", 8, 131);
        c.setTextDatum(textdatum_t::middle_center);
        c.setTextColor(C_RED);
        c.drawNumber(limits.low, 228, 71);
        c.setTextColor(C_ORANGE);
        c.drawNumber(limits.high, 228, 131);
        c.setTextColor(C_GREY);
        c.drawString("The number turns red when", 160, 184);
        c.drawString("low and orange when high.", 160, 208);
        break;
      case UPDATES:
        drawUpdates(c);
        break;
      case KEYBOARD: {
        std::string title = typing == USERNAME ? "Username or email" : typing == PASSWORD ? "Dexcom password" : wifiName;
        c.setTextColor(*note ? C_YELLOW : C_GREY);
        c.drawString(fit(c, *note ? note : title, 228, false).c_str(), 8, 16);
        c.drawRect(4, 36, 312, 34, C_GREY);
        c.setTextColor(C_WHITE);
        c.drawString((fit(c, typed, 286, true) + "_").c_str(), 12, 53);
        break;
      }
    }
    for (size_t i = 0; i < keys.size(); i++) drawKey(c, keys[i], (int)i == pressed);
  }

private:
  enum Page { MENU, NETWORKS, ACCOUNT, LIMITS, UPDATES, KEYBOARD, MESSAGE };
  enum Typing { WIFI_PASSWORD, USERNAME, PASSWORD };
  // Codes 32 to 126 are the characters themselves.
  enum { K_CLOSE = 1, K_WIFI, K_TOUCH, K_BRIGHTNESS, K_MENU, K_ACCOUNT, K_PREV, K_NEXT, K_USERNAME,
         K_PASSWORD, K_REGION, K_SAVE, K_BACK, K_SHIFT, K_SYMBOL, K_ABC, K_DELETE, K_OK,
         K_LIMITS, K_LOW_LESS, K_LOW_MORE, K_HIGH_LESS, K_HIGH_MORE, K_UPDATES, K_INSTALL, K_NETWORK = 200 };
  struct Key { int x, y, w, h, code; std::string label, value; };

  static const int ROWS = 4;  // networks per page

  Page page = MENU;
  Typing typing = WIFI_PASSWORD;
  std::vector<WifiNetwork> networks;
  std::vector<Key> keys;
  std::string message1, message2, typed;
  const char *note = "";
  bool lookAgain = false;  // on the updates page
  int listPage = 0, layer = 0;  // layers: small letters, capitals, symbols, more symbols
  int pressed = -1, lastHit = -1;

  void open(Page p) {
    page = p;
    build();
  }

  void type(Typing what, const std::string &start, const char *text = "") {
    typing = what;
    typed = start;
    note = text;
    layer = 0;
    open(KEYBOARD);
  }

  Action choose(const WifiNetwork &n) {
    if (*n.unusable) return REDRAW;  // only takes the highlight away
    if (n.name != wifiName) wifiPassword.clear();
    wifiName = n.name;
    if (!n.locked) {
      wifiPassword.clear();
      return CONNECT;
    }
    showWifiPassword();
    return REDRAW;
  }

  Action keyboard(int code) {
    note = "";
    switch (code) {
      case K_BACK:   open(typing == WIFI_PASSWORD ? NETWORKS : ACCOUNT); return REDRAW;
      case K_SHIFT:  layer = layer == 1 ? 0 : 1; break;
      case K_SYMBOL: layer = layer == 2 ? 3 : 2; break;
      case K_ABC:    layer = 0; break;
      case K_DELETE: if (!typed.empty()) typed.pop_back(); break;
      case K_OK:     return finishTyping();
      default:       if (typed.size() < 64) typed += (char)code;
    }
    build();
    return REDRAW;
  }

  Action finishTyping() {
    if (typing == WIFI_PASSWORD) {
      if (typed.size() < 8) {
        note = "At least 8 characters";
        return REDRAW;
      }
      wifiPassword = typed;
      return CONNECT;
    }
    if (typing == USERNAME) {
      while (!typed.empty() && typed.back() == ' ') typed.pop_back();
      if (typed != account.username) account.password.clear();  // belongs to the old name
      account.username = typed;
    } else if (!typed.empty()) {
      account.password = typed;
    }
    typed.clear();
    open(ACCOUNT);
    return REDRAW;
  }

  Action moveLow(int step) {
    limits.low = movedLimit(limits.low, step, LOWEST_LOW, HIGHEST_LOW);
    return SAVE_LIMITS;
  }

  Action moveHigh(int step) {
    limits.high = movedLimit(limits.high, step, LOWEST_HIGH, HIGHEST_HIGH);
    return SAVE_LIMITS;
  }

  // The menu has room for 6 rows, the account page for 3 bigger ones.
  void addRow(int row, int code, const char *label, const std::string &value) {
    if (page == MENU) keys.push_back({2, 34 + row * 30, 316, 28, code, label, value});
    else keys.push_back({2, 40 + row * 48, 316, 44, code, label, value});
  }

  void build() {
    keys.clear();
    cancelTouch();
    if (page == MENU) {
      keys.push_back({236, 2, 82, 30, K_CLOSE, "Close", ""});
      int row = 0;
      addRow(row++, K_WIFI, "WiFi", wifiInUse.empty() ? "not set" : wifiInUse);
      if (hasAccount) addRow(row++, K_ACCOUNT, "Dexcom", accountInUse.username.empty() ? "not set" : accountInUse.username);
      addRow(row++, K_LIMITS, "Low and high", std::to_string(limits.low) + " and " + std::to_string(limits.high));
      addRow(row++, K_BRIGHTNESS, "Brightness", std::to_string(brightnessStep) + " of " + std::to_string(BRIGHTNESS_STEPS));
      addRow(row++, K_TOUCH, "Fix touch", "taps are off?");
      if (updates.on) addRow(row++, K_UPDATES, "Updates", updates.rowText());
    } else if (page == NETWORKS) {
      keys.push_back({236, 2, 82, 30, K_MENU, "Back", ""});
      int first = listPage * ROWS, count = networks.size();
      for (int i = first; i < count && i < first + ROWS; i++)
        keys.push_back({2, 36 + (i - first) * 41, 316, 38, K_NETWORK + i, networks[i].name, ""});
      keys.push_back({2, 204, 150, 34, K_WIFI, "Search again", ""});
      if (listPage > 0) keys.push_back({214, 204, 51, 34, K_PREV, "<", ""});
      if (first + ROWS < count) keys.push_back({267, 204, 51, 34, K_NEXT, ">", ""});
    } else if (page == ACCOUNT) {
      keys.push_back({236, 2, 82, 30, K_MENU, "Back", ""});
      addRow(0, K_USERNAME, "User", account.username.empty() ? "tap to type" : account.username);
      addRow(1, K_PASSWORD, "Password", account.password.empty() ? "tap to type" : "********");
      addRow(2, K_REGION, "Account from", account.outsideUs ? "outside USA" : "USA");
      keys.push_back({170, 192, 148, 44, K_SAVE, "Save", ""});
    } else if (page == UPDATES) {
      keys.push_back({236, 2, 82, 30, K_MENU, "Back", ""});
      if (lookAgain) keys.push_back({86, 188, 148, 44, K_UPDATES, "Try again", ""});
      else if (updates.canInstall()) keys.push_back({86, 188, 148, 44, K_INSTALL, *note ? "Try again" : "Install", ""});
    } else if (page == LIMITS) {
      keys.push_back({236, 2, 82, 30, K_MENU, "Back", ""});
      keys.push_back({138, 46, 60, 50, K_LOW_LESS, "-", ""});
      keys.push_back({258, 46, 60, 50, K_LOW_MORE, "+", ""});
      keys.push_back({138, 106, 60, 50, K_HIGH_LESS, "-", ""});
      keys.push_back({258, 106, 60, 50, K_HIGH_MORE, "+", ""});
    } else if (page == KEYBOARD) {
      keys.push_back({246, 2, 72, 30, K_BACK, "Back", ""});
      static const char *const rows[4][3] = {
        {"qwertyuiop", "asdfghjkl", "zxcvbnm"},
        {"QWERTYUIOP", "ASDFGHJKL", "ZXCVBNM"},
        {"1234567890", "@#$%&*()-", "_+=!?/:"},
        {"[]{}<>\\|~`", "^\"';,.", ""},
      };
      for (int r = 0; r < 3; r++) {
        const char *row = rows[layer][r];
        int x = (320 - (int)strlen(row) * 32) / 2;
        for (; *row; row++, x += 32) keys.push_back({x + 1, 76 + r * 41, 30, 38, *row, std::string(1, *row), ""});
      }
      if (layer < 2) keys.push_back({1, 158, 44, 38, K_SHIFT, layer ? "abc" : "ABC", ""});
      else keys.push_back({1, 158, 44, 38, K_SYMBOL, layer == 2 ? "[ ]" : "123", ""});
      keys.push_back({275, 158, 44, 38, K_DELETE, "Del", ""});
      keys.push_back({1, 200, 54, 38, layer < 2 ? K_SYMBOL : K_ABC, layer < 2 ? "123" : "abc", ""});
      keys.push_back({57, 200, 34, 38, '@', "@", ""});
      keys.push_back({93, 200, 34, 38, '.', ".", ""});
      keys.push_back({129, 200, 94, 38, ' ', "space", ""});
      keys.push_back({225, 200, 94, 38, K_OK, typing == WIFI_PASSWORD ? "Connect" : "OK", ""});
    }
  }

  void drawUpdates(LGFX_Sprite &c) {
    c.drawString("Updates", 8, 16);
    c.drawString(("This is version " + std::to_string(updates.running)).c_str(), 8, 60);
    auto say = [&](const char *line1, const char *line2 = "", const char *line3 = "") {
      c.drawString(line1, 8, 96);
      c.setTextColor(C_GREY);
      c.drawString(line2, 8, 126);
      c.drawString(line3, 8, 152);
    };
    c.setTextColor(C_YELLOW);
    if (!updates.hasRoom) return say("This board needs a cable once", "Upload the program from a", "computer. Then this works.");
    if (updates.onTrial) return say("Testing this version first", "It stays after the first reading.", "Updates work again after that.");
    if (*note) return say(note, "Nothing changed. This version", "still works.");
    if (!updates.newer()) {
      c.setTextColor(C_WHITE);
      return say("That is the newest one.");
    }
    const std::string ready = "Version " + std::to_string(updates.newest.version) + " is ready";
    if (updates.newest.version == updates.undone)
      return say(ready.c_str(), "It was tried and undone once.", "No glucose for a few minutes.");
    say(ready.c_str(), "There is no glucose for about", "2 minutes. Leave it plugged in.");
  }

  // Shortens text to the given width, from the start or from the end.
  static std::string fit(LGFX_Sprite &c, std::string text, int width, bool keepEnd) {
    if (c.textWidth(text.c_str()) <= width) return text;
    while (text.size() > 1 && c.textWidth((text + "..").c_str()) > width) {
      if (keepEnd) text.erase(0, 1);
      else text.pop_back();
    }
    return keepEnd ? ".." + text : text + "..";
  }

  void drawKey(LGFX_Sprite &c, const Key &k, bool down) {
    bool blue = k.code == K_OK || k.code == K_SAVE || k.code == K_INSTALL || (k.code == K_UPDATES && page == UPDATES);
    c.fillRoundRect(k.x, k.y, k.w, k.h, 4, down ? C_YELLOW : blue ? C_BLUE : C_DARK);
    c.setTextColor(down ? C_BLACK : C_WHITE);
    int middle = k.y + k.h / 2;
    if (k.code >= K_NETWORK) {
      const WifiNetwork &n = networks[k.code - K_NETWORK];
      if (*n.unusable) c.setTextColor(C_GREY);
      c.setTextDatum(textdatum_t::middle_left);
      c.drawString(fit(c, k.label, !*n.unusable && n.locked ? 260 : 150, false).c_str(), k.x + 8, middle);
      c.setTextDatum(textdatum_t::middle_right);
      c.drawString(*n.unusable ? n.unusable : n.locked ? "" : "open", k.x + 282, middle);
      for (int b = 0; b < 4; b++) {
        int h = 5 + b * 5;
        c.fillRect(k.x + 288 + b * 6, k.y + 29 - h, 4, h, b < n.bars ? (down ? C_BLACK : C_WHITE) : C_GREY);
      }
    } else if (!k.value.empty()) {  // a row with a name on the left and its value on the right
      c.setTextDatum(textdatum_t::middle_left);
      c.drawString(k.label.c_str(), k.x + 8, middle);
      int room = k.w - 28 - c.textWidth(k.label.c_str());
      if (!down) c.setTextColor(k.code == K_UPDATES && updates.available() ? C_YELLOW : C_GREY);
      c.setTextDatum(textdatum_t::middle_right);
      c.drawString(fit(c, k.value, room, false).c_str(), k.x + k.w - 8, middle);
    } else {
      c.setTextDatum(textdatum_t::middle_center);
      c.drawString(k.label.c_str(), k.x + k.w / 2, middle);
    }
  }
};
