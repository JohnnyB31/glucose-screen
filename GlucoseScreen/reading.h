#pragma once
// Decides what the screen should say, how bright it is, when to ask for a reading
// again, which WiFi networks to list and when a touch opens setup. No screen or WiFi code
// in here.
#include <string>
#include <utility>
#include <vector>
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include <ctype.h>
#include <time.h>

enum Trend { TREND_NONE, UP_FAST, UP, UP_SLOW, FLAT, DOWN_SLOW, DOWN, DOWN_FAST };

struct Reading {
  bool present = false;
  int mgdl = 0;
  int64_t timeMs = 0;  // when the sensor took it, milliseconds since 1970
  Trend trend = TREND_NONE;
  bool hasDelta = false;
  int delta = 0;  // change since the reading before it, in mg/dL. Filled in by setDelta().
  // For counting the age without the clock. Filled in by arrived().
  int64_t ageOnArrivalMs = 0, arrivedMs = 0;
};

// The wearer's own limits, in mg/dL. Under low the number is red, over high it is orange.
struct Limits {
  int low = 70, high = 180;
};
const int LIMIT_STEP = 5;
const int LOWEST_LOW = 50, HIGHEST_LOW = 110, LOWEST_HIGH = 120, HIGHEST_HIGH = 300;

// Moves a limit by one step, but never outside its range, so low stays under high.
inline int movedLimit(int value, int step, int lowest, int highest) {
  value += step;
  return value < lowest ? lowest : value > highest ? highest : value;
}

// The saved limits, or the normal ones when what was saved makes no sense.
inline Limits limitsFromSaved(int low, int high) {
  Limits l;
  if (low >= LOWEST_LOW && low <= HIGHEST_LOW) l.low = low;
  if (high >= LOWEST_HIGH && high <= HIGHEST_HIGH) l.high = high;
  return l;
}

enum Level { IN_RANGE, UNDER_LIMIT, OVER_LIMIT };

struct View {
  char big[8] = "---";
  char line[40] = "";
  char problem[24] = "";  // small note at the top, for example "No WiFi"
  char delta[8] = "";     // for example "+5", or "" when it isn't known
  char clock[6] = "";     // the time of day, for example "09:05", or "" when it isn't known
  Trend trend = TREND_NONE;
  Level level = IN_RANGE;
  bool current = false;   // true only when big shows a reading that is recent
  bool update = false;    // a new version is ready: a sign on the gear

  bool operator==(const View &o) const {
    return !strcmp(big, o.big) && !strcmp(line, o.line) &&
           !strcmp(problem, o.problem) && !strcmp(delta, o.delta) &&
           !strcmp(clock, o.clock) && trend == o.trend && level == o.level && current == o.current &&
           update == o.update;
  }
};

// The time of day in the time zone that was set on the board, or "" while the clock is
// not set yet (nowMs is 0).
inline void clockText(int64_t nowMs, char *out, size_t size) {
  *out = 0;
  if (nowMs == 0) return;
  const time_t seconds = nowMs / 1000;
  struct tm t;
  localtime_r(&seconds, &t);
  strftime(out, size, "%H:%M", &t);
}

// The brightness steps, from the least that the screen library can set to the most. 0 would
// switch the light off. The steps look about equally big: the eye notices small
// differences better when it is dark.
const int BRIGHTNESS[] = {1, 10, 32, 76, 148, 255};
const int BRIGHTNESS_STEPS = sizeof(BRIGHTNESS) / sizeof(BRIGHTNESS[0]);

// The step after a tap, counted from 1. The lowest comes after the highest.
inline int nextBrightness(int step) { return step % BRIGHTNESS_STEPS + 1; }

// The step to start with, counted from 1. saved is 0 when none was saved yet. Then
// savedBefore counts: older versions had 4 steps, 0 to 3, which looked like the last 4 here.
inline int brightnessFromSaved(int saved, int savedBefore) {
  if (saved >= 1 && saved <= BRIGHTNESS_STEPS) return saved;
  if (savedBefore >= 0 && savedBefore <= 3) return savedBefore + 3;
  return 5;
}

// Nightscout accepts several spellings, so compare without spaces, _ - or capitals.
inline Trend trendFromText(const char *text) {
  char key[24];
  size_t n = 0;
  for (; text && *text && n < sizeof(key) - 1; text++)
    if (!strchr(" _-", *text)) key[n++] = tolower((unsigned char)*text);
  key[n] = 0;
  if (!strcmp(key, "doubleup") || !strcmp(key, "tripleup")) return UP_FAST;
  if (!strcmp(key, "singleup") || !strcmp(key, "up")) return UP;
  if (!strcmp(key, "fortyfiveup") || !strcmp(key, "slightup") || !strcmp(key, "slideup")) return UP_SLOW;
  if (!strcmp(key, "flat")) return FLAT;
  if (!strcmp(key, "fortyfivedown") || !strcmp(key, "slightdown") || !strcmp(key, "slidedown")) return DOWN_SLOW;
  if (!strcmp(key, "singledown") || !strcmp(key, "down")) return DOWN;
  if (!strcmp(key, "doubledown") || !strcmp(key, "tripledown")) return DOWN_FAST;
  return TREND_NONE;
}

// Same rules as Nightscout: 39 means LOW, above 400 means HIGH, and anything
// under 39 is a sensor error code, not a glucose value.
inline bool isSensorError(int mgdl) { return mgdl < 39; }

// Under 40 and over 400 the sensor only says LOW or HIGH, not how much.
inline bool isMeasured(int mgdl) { return mgdl >= 40 && mgdl <= 400; }

// Fills in the change since the reading before r. Only for two real numbers about 5
// minutes apart: after a missed reading, the change would look faster than it is.
inline void setDelta(Reading &r, int mgdlBefore, int64_t timeBeforeMs) {
  const int64_t apart = r.timeMs - timeBeforeMs;
  r.hasDelta = isMeasured(r.mgdl) && isMeasured(mgdlBefore) && apart >= 3 * 60000 && apart <= 7 * 60000;
  r.delta = r.hasDelta ? r.mgdl - mgdlBefore : 0;
}

// The newest of two readings, with its delta. Services send the newest first, but if one
// ever doesn't, an older number must not be shown as the latest. b may be missing.
inline Reading newestOf(Reading a, Reading b) {
  if (b.present && b.timeMs > a.timeMs) std::swap(a, b);
  if (b.present) setDelta(a, b.mgdl, b.timeMs);
  return a;
}

inline void valueText(int mgdl, char *out, size_t size) {
  if (isSensorError(mgdl)) snprintf(out, size, "---");
  else if (mgdl == 39) snprintf(out, size, "LOW");
  else if (mgdl > 400) snprintf(out, size, "HIGH");
  else snprintf(out, size, "%d", mgdl);
}

inline void ageText(int64_t minutes, char *out, size_t size) {
  if (minutes < 1) snprintf(out, size, "just now");
  else if (minutes < 60) snprintf(out, size, "%d min ago", (int)minutes);
  else if (minutes < 48 * 60) snprintf(out, size, "%d h ago", (int)(minutes / 60));
  else snprintf(out, size, "days ago");
}

// The clock comes from the internet and can jump back, which would make an old
// reading look new. So also remember when a reading arrived, in milliseconds since
// the board started. The same reading again keeps its first arrival.
inline Reading arrived(const Reading &before, Reading r, int64_t nowMs, int64_t sinceStartMs) {
  if (before.present && before.timeMs == r.timeMs) {
    r.ageOnArrivalMs = before.ageOnArrivalMs;
    r.arrivedMs = before.arrivedMs;
  } else {
    r.ageOnArrivalMs = nowMs > r.timeMs ? nowMs - r.timeMs : 0;
    r.arrivedMs = sinceStartMs;
  }
  return r;
}

// nowMs is 0 while the clock is not set yet. sinceStartMs is the time since the board
// started. hasWifi is false until a WiFi was chosen.
inline View makeView(const Reading &r, int64_t nowMs, int64_t sinceStartMs, int oldAfterMinutes,
                     const char *problem, bool hasWifi = true, const Limits &limits = Limits()) {
  View v;
  snprintf(v.problem, sizeof(v.problem), "%s", problem);
  if (!r.present) {
    snprintf(v.line, sizeof(v.line), hasWifi ? "No reading yet" : "Tap the gear to set up");
    return v;
  }
  if (nowMs == 0) {
    snprintf(v.line, sizeof(v.line), "Setting the clock");
    return v;
  }
  int64_t ageMs = nowMs - r.timeMs;
  if (ageMs < -5 * 60000LL) {  // from the future: we can't tell how old it is
    snprintf(v.line, sizeof(v.line), "Reading time is wrong");
    return v;
  }
  int64_t leastAgeMs = r.ageOnArrivalMs + sinceStartMs - r.arrivedMs;
  if (ageMs < leastAgeMs) ageMs = leastAgeMs;
  int64_t minutes = ageMs / 60000;

  char value[8], age[20];
  valueText(r.mgdl, value, sizeof(value));
  ageText(minutes, age, sizeof(age));
  if (minutes >= oldAfterMinutes) {
    if (isSensorError(r.mgdl)) snprintf(v.line, sizeof(v.line), "Error, %s", age);
    else snprintf(v.line, sizeof(v.line), "Last: %s, %s", value, age);
    return v;
  }
  if (isSensorError(r.mgdl)) {
    snprintf(v.line, sizeof(v.line), "Sensor error");
    return v;
  }
  snprintf(v.big, sizeof(v.big), "%s", value);
  snprintf(v.line, sizeof(v.line), "%s", age);
  if (r.hasDelta) snprintf(v.delta, sizeof(v.delta), r.delta ? "%+d" : "%d", r.delta);
  v.trend = r.trend;
  v.level = r.mgdl < limits.low ? UNDER_LIMIT : r.mgdl > limits.high ? OVER_LIMIT : IN_RANGE;
  v.current = true;
  return v;
}

// The note when a try got no answer.
const char *const NO_ANSWER_NOTE = "No answer";

// The note at the top. A missing connection matters more than how the last try went.
inline const char *noteToShow(bool connected, bool clockSet, const char *lastTry) {
  if (!connected) return "No WiFi";
  if (!clockSet) return "No clock";
  return lastTry;
}

// True when the last try got no answer, which can be the fault of the WiFi. The other
// notes are about the login or about what the service answered, so they stay.
inline bool newWifiMayHelp(const char *lastTry) { return !strcmp(lastTry, NO_ANSWER_NOTE); }

// What the screen says about the HTTP code from Nightscout, or "" when all is well. The
// code is negative when there was no answer.
inline const char *nightscoutNote(int code) {
  if (code < 0) return NO_ANSWER_NOTE;
  if (code == 401 || code == 403) return "Check token";
  if (code == 404) return "Check address";
  return code == 200 ? "" : "Nightscout error";
}

struct WifiNetwork {
  std::string name;
  int bars;         // signal strength, 1 to 4
  bool locked;      // needs a password
  const char *unusable;  // why this board can't use it, or ""
};

// Adds a network to the list for the setup page. Add the strongest first. Of several
// boxes with the same name only one is shown: the strongest that this board can use. One
// with a password goes before an open one, which may be somebody else's.
inline void addNetwork(std::vector<WifiNetwork> &found, const WifiNetwork &n) {
  if (n.name.empty()) return;  // hidden
  auto rank = [](const WifiNetwork &w) { return *w.unusable ? 0 : w.locked ? 2 : 1; };
  for (size_t i = 0; i < found.size(); i++) {
    if (found[i].name != n.name) continue;
    if (rank(n) <= rank(found[i])) return;
    found.erase(found.begin() + i);
    break;
  }
  found.push_back(n);
}

// Tells when the finger was lifted. The touch chip misses a finger now and then, so
// only 3 misses in a row count.
class Lifted {
public:
  bool check(bool touched) {
    misses = touched ? 0 : misses + 1;
    return misses >= 3;
  }

private:
  int misses = 0;
};

// Decides when a touch on the main screen opens setup: a tap on the gear, or a finger
// held anywhere for 2 seconds, in case the taps land in the wrong place.
class SetupTouch {
public:
  // Call again and again. Returns true once for each touch that opens setup.
  bool opens(bool touched, bool onGear, uint32_t now) {
    if (lifted.check(touched)) {
      seen = onGearSeen = 0;
      opened = false;
    }
    if (!touched || opened) return false;
    if (!seen++) start = now;
    onGearSeen = onGear ? onGearSeen + 1 : 0;
    // One touch sample can be wrong, so the gear needs 2. Holding needs 10, because the
    // time also passes while the program waits for the internet.
    opened = onGearSeen >= 2 || (seen >= 10 && now - start >= 1800);
    return opened;
  }

private:
  Lifted lifted;
  uint32_t start = 0;
  int seen = 0, onGearSeen = 0;
  bool opened = false;  // by this touch: it must be lifted first
};

// Follows the finger on the setup pages. The finger that opened them never presses a key:
// it must be lifted first. A finger held for 8 seconds redoes the corners, also that one.
class PageTouch {
public:
  enum Event { NOTHING, PRESSING, LIFTED, HELD };

  // Call again and again.
  Event check(bool touched, uint32_t now) {
    if (lifted.check(touched)) {
      const bool pressed = touching && !ignored;
      touching = ignored = false;
      return pressed ? LIFTED : NOTHING;
    }
    if (!touched) return NOTHING;
    if (!touching) start = now;
    touching = true;
    if (now - start > 8000) {
      *this = PageTouch();  // this finger is done
      return HELD;
    }
    return ignored ? NOTHING : PRESSING;
  }

private:
  Lifted lifted;
  uint32_t start = 0;
  bool touching = false;
  bool ignored = true;  // until the first time that no finger is there
};

// How long to wait before asking for a reading again. The sensor makes a new one
// every 5 minutes, so ask just after the next one is due, and not more often.
// failures counts the failed tries in a row.
inline uint32_t waitBeforeAsking(const Reading &r, int64_t nowMs, int failures) {
  const int64_t MINUTE = 60000;
  if (failures == 1) return MINUTE;
  if (failures > 1 || !r.present) return 5 * MINUTE;
  int64_t age = nowMs - r.timeMs;
  if (age < 0 || age >= 10 * MINUTE) return 5 * MINUTE;  // wrong time, or no new readings
  int64_t untilDue = 5 * MINUTE + 30000 - age;
  return untilDue > MINUTE ? untilDue : MINUTE;
}
