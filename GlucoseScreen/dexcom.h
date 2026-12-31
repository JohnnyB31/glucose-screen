#pragma once
// Reads the latest value from Dexcom Share, the service behind the Dexcom
// Follow app. This is not an official Dexcom interface, so it can change.
// The steps are the same as in github.com/gagebenne/pydexcom.
#include <stdlib.h>
#include <algorithm>
#include <string>
#include <ArduinoJson.h>
#include "reading.h"

struct Account {
  std::string username, password;
  bool outsideUs = true;
  bool complete() const { return !username.empty() && !password.empty(); }
  bool operator==(const Account &o) const {
    return username == o.username && password == o.password && outsideUs == o.outsideUs;
  }
};

// Too many logins can block the account, also for the phone app. So this decides
// how long to stay away from Dexcom after each thing that happens. The waits grow
// until a reading arrives, or for refused logins, until one is accepted.
class LoginLimit {
public:
  enum Event {
    NOT_SENT,   // Dexcom was not reached, so it knows of no login
    ACCEPTED,
    REFUSED,    // wrong username or password
    BLOCKED,    // Dexcom blocked the account for now
    KEEP_AWAY,  // Dexcom wants no more requests, for readings either
    NO_ANSWER,  // the login was sent, but nobody knows what Dexcom made of it
    ODD_ANSWER
  };
  Event last = NOT_SENT;
  const char *note = "";  // what the screen says during the wait

  // tries: how many logins in a row can go wrong before the waiting starts.
  explicit LoginLimit(int tries) : tries(tries) {}

  bool waiting(uint32_t now) const { return now - waitFrom < waitMs; }
  bool keepAway(uint32_t now) const { return last == KEEP_AWAY && waiting(now); }
  int minutesLeft(uint32_t now) const {
    return waiting(now) ? (waitMs - (now - waitFrom) + 59999) / 60000 : 0;
  }

  // Returns the note for the screen.
  const char *add(uint32_t now, Event event) {
    last = event;
    switch (event) {
      case NOT_SENT:
        return NO_ANSWER_NOTE;
      case ACCEPTED:
        if (reason != KEEP_AWAY) count = 0;
        addOne(errors);  // until a reading arrives, so that we don't log in over and over
        return wait(now, growing(5, 60, errors), errors > 1 ? "Dexcom error" : "Logging in");
      case REFUSED:
      case BLOCKED:
      case KEEP_AWAY:
        reason = event;
        addOne(count);
        if (event != REFUSED) count = std::max(count, tries);  // no more tries now
        return longWait(now);
      case NO_ANSWER:
      case ODD_ANSWER:
        addOne(errors);
        return wait(now, growing(5, 60, step(errors)), event == NO_ANSWER ? NO_ANSWER_NOTE : "Dexcom error");
    }
    return "";
  }

  // Dexcom answered a question about readings, so all is well. Still leaves 5
  // minutes between two logins. A blocked login keeps its wait: the session can go on
  // working when a login typed in setup got the account blocked.
  void readingWorked(uint32_t now) {
    if (last == BLOCKED && waiting(now)) return;
    count = errors = 0;
    waitMs = std::min(waitMs, uint32_t(5 * 60000));
  }

  // The wait after a refused or blocked login or a keep-away answer as one number,
  // to save it: the count, plus 100 for a blocked login or 200 for keeping away. The
  // other waits, of 5 to 60 minutes, don't survive a restart.
  int toSave() const {
    return count == 0 ? 0 : count + (reason == BLOCKED ? 100 : reason == KEEP_AWAY ? 200 : 0);
  }

  // After a restart: the same wait again, from the start.
  void restore(uint32_t now, int saved) {
    count = saved % 100;
    if (count == 0) return;
    last = reason = saved >= 200 ? KEEP_AWAY : saved >= 100 ? BLOCKED : REFUSED;
    longWait(now);
  }

  // The board restarted by itself, this many times in a row. It may go on doing that,
  // so don't log in straight away each time. A saved wait is long enough already.
  void restartedByItself(uint32_t now, int times) {
    if (times == 0 || waiting(now)) return;
    errors = times;
    wait(now, growing(5, 60, times), "Restarted");
  }

private:
  int tries;
  Event reason = REFUSED;  // of the last long wait
  int count = 0;           // long waits in a row, and the tries before them
  // Other things in a row: no answer or an odd one, accepted logins that no reading
  // followed, and restarts of the board by itself.
  int errors = 0;
  uint32_t waitFrom = 0, waitMs = 0;

  // Adds one to count or errors, which use up the tries together. When none are left,
  // the number itself is at least tries, so that it is also right after a restart.
  void addOne(int &n) {
    n = std::min(n + 1, 20);  // the waits have stopped growing long before 20
    if (count + errors >= tries) n = std::max(n, tries);
  }

  // Which wait in the row comes after n things went wrong. 0 while there are tries left.
  int step(int n) const { return std::max(0, n - tries + 1); }

  static int growing(int first, int most, int step) {
    return step == 0 ? 0 : std::min(most, first << std::min(step - 1, 10));
  }

  // 30 minutes, then 1 hour, 2 hours, 4 hours, and then 6 hours each time.
  const char *longWait(uint32_t now) {
    const char *why = reason == BLOCKED ? "Login blocked" : reason == KEEP_AWAY ? "Dexcom error" : "Check login";
    return wait(now, growing(30, 360, step(count)), why);
  }

  const char *wait(uint32_t now, int minutes, const char *why) {
    waitFrom = now;
    waitMs = minutes * 60000UL;
    note = why;
    return why;
  }
};

// True when a reading arrives an hour or more after the start: the board runs well again,
// and the restarts before it are forgotten. Not sooner, because a board that restarts
// after every first reading would then log in all day. note is what fetch() returned.
inline bool runsWell(const char *note, int64_t sinceStartMs) {
  return !*note && sinceStartMs >= 60 * 60000;
}

class DexcomShare {
public:
  // Sends body to path on the server for this account. Returns the HTTP code, or
  // a negative number from HTTPClient when there was no answer. Puts the answer in
  // reply.
  typedef int (*Post)(const Account &account, const char *path, const std::string &body, std::string &reply);

  DexcomShare(const Account &account, Post post) : login(account), post(post) {}

  const Account &account() const { return login; }

  // The waits to save, for the login in use and for logins typed on the setup page.
  // The board saves them, so that a restart doesn't end the wait.
  int waitToSave() const { return limit.toSave(); }
  int typedWaitToSave() const { return typedLimit.toSave(); }
  void restoreWaits(uint32_t now, int saved, int savedTyped) {
    limit.restore(now, saved);
    typedLimit.restore(now, savedTyped);
  }
  // Call after restoreWaits(). times is 0 when a person switched the board on.
  void restartedByItself(uint32_t now, int times) { limit.restartedByItself(now, times); }

  // Tries a login typed on the setup page, and uses it from now on when Dexcom
  // accepts it. The very first login is also kept when there was no real answer,
  // to try again later. Returns false when the typed login is not kept. note is ""
  // when all is well, or says what is wrong.
  bool changeLogin(uint32_t now, const Account &typed, const char *&note) {
    const bool unchanged = typed == login;
    // A new password doesn't end these waits, but it can put right a refused login.
    const bool sameWait = typed.username == login.username && limit.waiting(now) &&
                          (limit.last == LoginLimit::BLOCKED || limit.last == LoginLimit::KEEP_AWAY ||
                           (limit.last == LoginLimit::REFUSED && unchanged));
    if (unchanged && !sameWait) {  // already saved: fetch() logs in when that is needed and allowed
      note = "";
      return true;
    }
    const LoginLimit &wait = sameWait ? limit : typedLimit;
    if (wait.waiting(now)) {
      int minutes = wait.minutesLeft(now);
      if (minutes < 100) snprintf(waitText, sizeof(waitText), "Wait %d min", minutes);
      else snprintf(waitText, sizeof(waitText), "Wait %d h", (minutes + 59) / 60);
      note = waitText;
      return false;
    }
    DexcomShare other(typed, post);
    note = other.logIn(now);
    LoginLimit::Event result = other.limit.last;
    if (result != LoginLimit::ACCEPTED) {
      typedLimit.add(now, result);
      // The login in use must stay away too. When its account is blocked, it can go on
      // asking for readings, but not log in.
      if (result == LoginLimit::KEEP_AWAY ||
          (result == LoginLimit::BLOCKED && typed.username == login.username)) limit.add(now, result);
      if (login.complete() || result == LoginLimit::REFUSED || result == LoginLimit::BLOCKED) return false;
      other.typedLimit = typedLimit;
    }
    *this = other;
    return true;
  }

  // now is a running count of milliseconds. Returns "" when it worked, or a
  // short note for the top of the screen.
  const char *fetch(uint32_t now, Reading &out) {
    if (limit.keepAway(now)) return limit.note;
    if (session.empty()) {
      const char *note = logIn(now);
      if (*note) return note;
    }
    std::string reply;
    std::string path = "Publisher/ReadPublisherLatestGlucoseValues?sessionId=" + session +
                       "&minutes=1440&maxCount=2";  // newest first, and the one before it for the delta
    int code = post(login, path.c_str(), "{}", reply);
    if (code < 0) return NO_ANSWER_NOTE;
    JsonDocument doc;
    bool bad = (bool)deserializeJson(doc, reply);
    if (code != 200) {
      const char *error = doc["Code"] | "";
      if (!strcmp(error, "SessionIdNotFound") || !strcmp(error, "SessionNotValid")) {
        endSession();  // expired, which is normal: log in again next time
        return "Logging in";
      }
      if (meansKeepAway(code)) {
        // 401 can also mean that the session ended. After the wait, log in once.
        // For 403 and 429 the session is kept, because a new login doesn't help.
        if (code == 401) endSession();
        return limit.add(now, LoginLimit::KEEP_AWAY);
      }
      return badAnswer("Dexcom error");
    }
    if (bad || !doc.is<JsonArray>()) return badAnswer("Odd answer");
    badAnswers = 0;
    limit.readingWorked(now);
    JsonVariant entry = doc[0];
    if (entry.isNull()) return "Is sharing on?";

    Reading newest, before;
    if (!readEntry(entry, newest)) return "Odd answer";
    readEntry(doc[1], before);
    out = newestOf(newest, before);
    return "";
  }

private:
  // Returns false when there is no reading in it that we understand.
  static bool readEntry(JsonVariant entry, Reading &r) {
    // The time looks like Date(1745081013817) or Date(1745081013817-0400).
    const char *when = entry["WT"] | (entry["DT"] | "");
    const char *digits = strchr(when, '(');
    if (!entry["Value"].is<double>() || !digits) return false;
    r.timeMs = strtoll(digits + 1, nullptr, 10);
    if (r.timeMs <= 0) return false;  // r.present stays false
    r.present = true;
    r.mgdl = (int)entry["Value"].as<double>();
    r.trend = trendFromText(entry["Trend"] | "");
    return true;
  }

  Account login;
  Post post;
  std::string accountId, session;
  int badAnswers = 0;  // in a row, to questions about the reading
  // The saved login waits after everything that goes wrong. A person at the setup
  // page gets 3 tries first, to correct a typo.
  LoginLimit limit{1}, typedLimit{3};
  char waitText[24] = "";

  void endSession() {
    session.clear();
    badAnswers = 0;
  }

  // Perhaps the session ended in a way we don't know: log in again after 3 of these.
  const char *badAnswer(const char *note) {
    if (++badAnswers >= 3) endSession();
    return note;
  }

  static bool meansKeepAway(int code) { return code == 401 || code == 403 || code == 429; }

  // HTTPClient says -1 when it could not connect, and -2 when the connection broke
  // before the login was sent. After the others Dexcom may have seen the login.
  static bool notSent(int code) { return code == -1 || code == -2; }

  const char *logIn(uint32_t now) {
    if (!login.complete()) return "Add Dexcom login";
    if (limit.waiting(now)) return limit.note;
    if (accountId.empty()) {
      const char *note = ask(now, "General/AuthenticatePublisherAccount", "accountName", login.username, accountId);
      if (*note) return note;
    }
    const char *note = ask(now, "General/LoginPublisherAccountById", "accountId", accountId, session);
    if (*note) return note;
    limit.add(now, LoginLimit::ACCEPTED);
    return "";
  }

  const char *ask(uint32_t now, const char *path, const char *idName, const std::string &id, std::string &result) {
    JsonDocument question;
    question[idName] = id;
    question["password"] = login.password;
    question["applicationId"] = "d89443d2-327c-4a6f-89e5-496bbb0317db";
    std::string body, reply;
    serializeJson(question, body);
    int code = post(login, path, body, reply);
    if (code < 0) return limit.add(now, notSent(code) ? LoginLimit::NOT_SENT : LoginLimit::NO_ANSWER);

    JsonDocument doc;
    bool bad = (bool)deserializeJson(doc, reply);
    if (code == 200 && !bad && doc.is<const char *>()) {
      std::string value = doc.as<const char *>();
      if (value.size() == 36 && value != "00000000-0000-0000-0000-000000000000") {
        result = value;
        return "";
      }
      return refused(now, LoginLimit::REFUSED);
    }
    const char *error = doc["Code"] | "";
    const char *message = doc["Message"] | "";
    if (!strcmp(error, "SSO_AuthenticateMaxAttemptsExceeded")) return refused(now, LoginLimit::BLOCKED);
    if (!strcmp(error, "AccountPasswordInvalid") || !strcmp(error, "InvalidArgument") ||
        strstr(message, "Cannot Authenticate"))
      return refused(now, LoginLimit::REFUSED);
    return limit.add(now, meansKeepAway(code) ? LoginLimit::KEEP_AWAY : LoginLimit::ODD_ANSWER);
  }

  const char *refused(uint32_t now, LoginLimit::Event event) {
    accountId.clear();
    return limit.add(now, event);
  }
};
