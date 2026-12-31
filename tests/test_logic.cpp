// Tests for reading.h (what the screen says, WiFi list, touches), dexcom.h (talking to Dexcom)
// and updates.h (which update is offered, and whether it stays).
// They run on a computer, without a board or internet. Start them with
// scripts/test.sh.
#include <cstdio>
#include <string>
#include <vector>
#include "../GlucoseScreen/dexcom.h"
#include "../GlucoseScreen/updates.h"
#include "../GlucoseScreen/settings.h"  // for TIME_ZONE

static int failed = 0, checked = 0;
#define CHECK(ok) (checked++, (ok) ? 0 : (failed++, printf("FAILED line %d: %s\n", __LINE__, #ok)))

const int64_t MIN = 60000, NOW = 1800000000000LL;

Reading reading(int mgdl, int64_t minutesOld, Trend t = FLAT) {
  Reading r;
  r.present = true;
  r.mgdl = mgdl;
  r.timeMs = NOW - minutesOld * MIN;
  r.trend = t;
  return r;
}
View view(const Reading &r, int64_t now = NOW) { return makeView(r, now, 0, 15, ""); }

void testScreenText() {
  View v = view(reading(112, 2));
  CHECK(v.current && v.big == std::string("112") && v.trend == FLAT);
  CHECK(v.line == std::string("2 min ago"));

  // An old number must never look like a current one.
  CHECK(view(reading(112, 14)).current);
  v = view(reading(112, 15));
  CHECK(!v.current && v.big == std::string("---") && v.trend == TREND_NONE);
  CHECK(v.line == std::string("Last: 112, 15 min ago"));
  CHECK(!view(reading(112, -6)).current);  // from the future
  CHECK(view(reading(112, -4)).current);   // clocks a little apart
  CHECK(!view(reading(112, 1), 0).current);  // clock not set
  CHECK(!view(Reading()).current);

  CHECK(view(Reading()).line == std::string("No reading yet"));
  CHECK(makeView(Reading(), NOW, 0, 15, "", false).line == std::string("Tap the gear to set up"));

  // "No WiFi" goes away with the connection, not with the next try.
  CHECK(noteToShow(false, true, "Check login") == std::string("No WiFi"));
  CHECK(noteToShow(true, false, "") == std::string("No clock"));
  CHECK(noteToShow(true, true, "Check login") == std::string("Check login"));
  CHECK(noteToShow(true, true, "") == std::string(""));

  CHECK(view(reading(38, 1)).big == std::string("---") && !view(reading(38, 1)).current);
  CHECK(view(reading(38, 1)).line == std::string("Sensor error"));
  CHECK(view(reading(38, 20)).line == std::string("Error, 20 min ago"));
  CHECK(view(reading(39, 20)).line == std::string("Last: LOW, 20 min ago"));
  CHECK(isSensorError(38) && !isSensorError(39));
  CHECK(view(reading(39, 1)).big == std::string("LOW"));
  CHECK(view(reading(40, 1)).big == std::string("40"));
  CHECK(view(reading(400, 1)).big == std::string("400"));
  CHECK(view(reading(401, 1)).big == std::string("HIGH"));
}

// The change since the reading before, only when it is a true one.
void testDelta() {
  auto delta = [](int before, int now, int64_t secondsApart, int64_t minutesOld = 1) {
    Reading r = reading(now, minutesOld);
    setDelta(r, before, r.timeMs - secondsApart * 1000);
    return std::string(view(r).delta);
  };
  CHECK(delta(107, 112, 300) == "+5" && delta(124, 112, 300) == "-12" && delta(112, 112, 300) == "0");
  CHECK(delta(40, 400, 300) == "+360");
  CHECK(delta(107, 112, 290) == "+5" && delta(107, 112, 315) == "+5");
  CHECK(delta(107, 112, 180) == "+5" && delta(107, 112, 420) == "+5");
  CHECK(delta(107, 112, 179) == "" && delta(107, 112, 421) == "");
  for (int64_t apart : {0, 60, 600, 900, -300}) CHECK(delta(107, 112, apart) == "");  // missed or odd
  // LOW, HIGH and errors are not numbers to subtract.
  for (int code : {0, 5, 38, 39, 401}) CHECK(delta(code, 112, 300) == "" && delta(112, code, 300) == "");
  CHECK(delta(107, 112, 300, 14) == "+5" && delta(107, 112, 300, 15) == "");  // too old
  CHECK(view(reading(112, 1)).delta == std::string(""));  // nothing known before it
  Reading a = reading(112, 1), b = a;
  setDelta(b, 107, b.timeMs - 5 * MIN);
  CHECK(!(view(a) == view(b)));  // or the screen would not be drawn again
  CHECK(view(arrived(a, b, NOW, 0)).delta == std::string("+5"));  // the missed one came later
}

void testLimits() {
  auto level = [](int mgdl, int64_t minutesOld = 1) {
    Limits l;
    l.low = 80;
    l.high = 160;
    return makeView(reading(mgdl, minutesOld), NOW, 0, 15, "", true, l).level;
  };
  CHECK(level(79) == UNDER_LIMIT && level(80) == IN_RANGE && level(160) == IN_RANGE && level(161) == OVER_LIMIT);
  CHECK(level(39) == UNDER_LIMIT && level(401) == OVER_LIMIT);   // LOW and HIGH
  CHECK(level(38) == IN_RANGE && level(60, 15) == IN_RANGE);     // an error, and too old
  CHECK(view(reading(69, 1)).level == UNDER_LIMIT && view(reading(70, 1)).level == IN_RANGE);
  CHECK(view(reading(180, 1)).level == IN_RANGE && view(reading(181, 1)).level == OVER_LIMIT);
  CHECK(!(view(reading(70, 1)) == makeView(reading(70, 1), NOW, 0, 15, "", true, limitsFromSaved(75, 180))));

  Limits l = limitsFromSaved(0, 0);  // nothing saved yet
  CHECK(l.low == 70 && l.high == 180);
  l = limitsFromSaved(85, 200);
  CHECK(l.low == 85 && l.high == 200);
  l = limitsFromSaved(200, 85);  // nonsense
  CHECK(l.low == 70 && l.high == 180);
  CHECK(movedLimit(70, 5, LOWEST_LOW, HIGHEST_LOW) == 75);
  CHECK(movedLimit(HIGHEST_LOW, 5, LOWEST_LOW, HIGHEST_LOW) == HIGHEST_LOW);
  CHECK(movedLimit(LOWEST_LOW, -5, LOWEST_LOW, HIGHEST_LOW) == LOWEST_LOW);
  CHECK(HIGHEST_LOW < LOWEST_HIGH);
}

void testClock() {
  setenv("TZ", TIME_ZONE, 1);
  tzset();
  auto clock = [](int64_t utcSeconds) {
    char text[6] = "old";
    clockText(utcSeconds * 1000, text, sizeof(text));
    return std::string(text);
  };
  CHECK(clock(0) == "");  // not set yet
  CHECK(clock(1798671900) == "01:05");  // 30 December 2026, 23:05 GMT: 2 hours later
  CHECK(clock(1782856740) == "00:59");  // 30 June 2026, 21:59 GMT: 3 hours later
  // The clock change in 2027: 28 March at 3:00 and 31 October at 4:00.
  CHECK(clock(1806195599) == "02:59" && clock(1806195600) == "04:00");
  CHECK(clock(1824944399) == "03:59" && clock(1824944400) == "03:00");

  View a = view(reading(112, 1)), b = a;
  CHECK(a == b);
  snprintf(b.clock, sizeof(b.clock), "12:01");
  CHECK(!(a == b));  // or the clock would stand still until the next reading
}

void testBrightness() {
  CHECK(BRIGHTNESS_STEPS == 6 && BRIGHTNESS[0] == 1 && BRIGHTNESS[5] == 255);  // 0 is off
  for (int i = 1; i < BRIGHTNESS_STEPS; i++) CHECK(BRIGHTNESS[i] > BRIGHTNESS[i - 1]);

  for (int step = 1; step < 6; step++) CHECK(nextBrightness(step) == step + 1);
  CHECK(nextBrightness(6) == 1);

  for (int step = 1; step <= 6; step++) CHECK(brightnessFromSaved(step, 0) == step);
  // After the update: the steps of the older version were 25, 90, 160 and 255.
  const int before[] = {25, 90, 160, 255};
  for (int old = 0; old < 4; old++) {
    const int now = BRIGHTNESS[brightnessFromSaved(0, old) - 1];
    CHECK(now >= before[old] * 4 / 5 && now <= before[old] * 4 / 3);
  }
  CHECK(brightnessFromSaved(0, -1) == 5);  // nothing saved
  for (int odd : {-1, 7, 1000}) CHECK(brightnessFromSaved(odd, odd) == 5);
}

// Internet time can jump. An old reading must not look new again.
void testClockJumps() {
  const int64_t START = 1000000, HOUR = 60 * MIN, SECOND = 1000;  // START: when it arrived
  const Reading r = arrived(Reading(), reading(112, 2), NOW, START);
  // What the screen says some time after the arrival, when the clock is off by this much.
  auto later = [&](const Reading &x, int64_t passed, int64_t off) {
    return makeView(x, NOW + passed + off, START + passed, 15, "");
  };
  CHECK(later(r, 0, 0).line == std::string("2 min ago"));
  CHECK(later(r, 13 * MIN - 1, 0).current && !later(r, 13 * MIN, 0).current);

  // Back after it expired, by every number of minutes.
  for (int back = 0; back <= 120; back++) CHECK(!later(r, 20 * MIN, -back * MIN).current);
  CHECK(later(r, 20 * MIN, -20 * MIN).line == std::string("Last: 112, 22 min ago"));
  // Back while it is recent: the age goes on.
  CHECK(later(r, 5 * MIN, -6 * MIN).line == std::string("7 min ago"));
  // Forward: the clock may be right, so believe the higher age.
  CHECK(later(r, 5 * MIN, HOUR).line == std::string("Last: 112, 1 h ago"));

  // The same reading again, after the clock went back, is not new.
  Reading again = arrived(r, reading(112, 2), NOW, START + 20 * MIN);
  CHECK(!later(again, 20 * MIN, -20 * MIN).current);
  // A new one is.
  Reading next = arrived(r, reading(120, -3), NOW + 3 * MIN, START + 3 * MIN);
  CHECK(later(next, 3 * MIN, 0).current && later(next, 3 * MIN, 0).line == std::string("just now"));

  // The clock was an hour behind on arrival: never current, also not an hour later.
  Reading early = arrived(Reading(), reading(112, 0), NOW - HOUR, START);
  for (int m = 0; m <= 120; m++) CHECK(!later(early, m * MIN, -HOUR).current);

  // Small corrections: the age never goes down while the clock is a little behind.
  for (int off : {-5, -1, 1, 5}) {
    CHECK(later(r, 0, off * SECOND).current);
    CHECK(later(r, 30 * SECOND, off * SECOND).line == std::string("2 min ago"));
  }
  CHECK(later(r, MIN, -5 * SECOND).line == std::string("3 min ago"));
  Reading ahead = arrived(Reading(), reading(112, 0), NOW - 3 * SECOND, START);
  CHECK(later(ahead, 0, -3 * SECOND).line == std::string("just now"));
}

void testTrend() {
  CHECK(trendFromText("DoubleUp") == UP_FAST);
  CHECK(trendFromText("FortyFiveDown") == DOWN_SLOW);
  CHECK(trendFromText("forty-five_up") == UP_SLOW);
  CHECK(trendFromText("NOT COMPUTABLE") == TREND_NONE);
  CHECK(trendFromText(nullptr) == TREND_NONE);
}

void testHowOftenItAsks() {
  CHECK(waitBeforeAsking(reading(112, 0), NOW, 0) == 5 * MIN + 30000);
  CHECK(waitBeforeAsking(reading(112, 5), NOW, 0) == MIN);
  CHECK(waitBeforeAsking(reading(112, 20), NOW, 0) == 5 * MIN);
  CHECK(waitBeforeAsking(Reading(), NOW, 0) == 5 * MIN);
  CHECK(waitBeforeAsking(reading(112, 0), NOW, 1) == MIN);
  CHECK(waitBeforeAsking(reading(112, 0), NOW, 2) == 5 * MIN);
}

// A pretend Dexcom that gives the prepared answers in order.
struct Answer { int code; std::string text; };
std::vector<Answer> answers;
int calls = 0;
int pretendPost(const Account &, const char *, const std::string &, std::string &reply) {
  if (calls >= (int)answers.size()) { calls++; return -1; }
  reply = answers[calls].text;
  return answers[calls++].code;
}
void prepare(std::vector<Answer> a) { answers = a; calls = 0; }

const std::string ID = "\"11111111-2222-3333-4444-555555555555\"";
const std::string ZERO = "\"00000000-0000-0000-0000-000000000000\"";
const std::string VALUE = R"j([{"WT":"Date(1800000000000)","Value":112,"Trend":"Flat"}])j";
const Answer REFUSED = {500, R"({"Code":"AccountPasswordInvalid"})"};
const Answer BLOCKED = {500, R"({"Code":"SSO_AuthenticateMaxAttemptsExceeded"})"};

void testDexcom() {
  Reading r;
  DexcomShare good({"user", "pass"}, pretendPost);
  prepare({{200, ID}, {200, ID}, {200, VALUE}});
  CHECK(good.fetch(0, r) == std::string(""));
  CHECK(r.present && r.mgdl == 112 && r.timeMs == NOW && r.trend == FLAT);
  prepare({{200, VALUE}});  // stays logged in
  CHECK(good.fetch(300000, r) == std::string("") && calls == 1);

  // The session ends: log in again, without asking for the account again.
  prepare({{500, R"({"Code":"SessionIdNotFound"})"}, {200, ID}, {200, VALUE}});
  CHECK(good.fetch(600000, r) == std::string("Logging in"));
  CHECK(good.fetch(900000, r) == std::string("") && calls == 3);

  // Two readings: the delta. The second one is never needed for the first.
  auto two = [&](const char *second) {
    prepare({{200, VALUE.substr(0, VALUE.size() - 1) + "," + second + "]"}});
    return good.fetch(900000, r) == std::string("") && calls == 1 && r.mgdl == 112 && r.timeMs == NOW;
  };
  // Each case starts with a delta, to see that it doesn't stay.
  auto good5 = [&]() { return two(R"j({"WT":"Date(1799999700000)","Value":107})j") && r.hasDelta && r.delta == 5; };
  CHECK(good5() && two(R"j({"WT":"Date(1799999400000)","Value":107})j") && !r.hasDelta);  // one was missed
  CHECK(good5() && two(R"j({"WT":"odd","Value":107})j") && !r.hasDelta);
  CHECK(good5() && two("null") && !r.hasDelta);
  CHECK(good5());
  prepare({{200, VALUE}});
  CHECK(good.fetch(900000, r) == std::string("") && !r.hasDelta);
  // The other way round: still the newest, with the right sign.
  prepare({{200, R"j([{"WT":"Date(1799999700000)","Value":107},)j" + VALUE.substr(1)}});
  CHECK(good.fetch(900000, r) == std::string("") && r.mgdl == 112 && r.timeMs == NOW && r.trend == FLAT);
  CHECK(r.hasDelta && r.delta == 5);

  prepare({{200, "[]"}});
  CHECK(good.fetch(1200000, r) == std::string("Is sharing on?"));
  prepare({{200, "<html>"}});
  CHECK(good.fetch(1500000, r) == std::string("Odd answer"));

  DexcomShare empty({"", ""}, pretendPost);
  prepare({});
  CHECK(empty.fetch(0, r) == std::string("Add Dexcom login") && calls == 0);
}

const uint32_t MINUTE = 60000;

// Too many wrong logins can block the account, also for the phone app.
void testRefusedLogin() {
  Reading r;
  DexcomShare bad({"user", "wrong"}, pretendPost);
  std::vector<Answer> refusals(20, REFUSED);
  prepare(refusals);
  uint32_t now = 1000;
  int expected = 0;
  for (uint32_t minutes : {30, 60, 120, 240, 360, 360}) {
    CHECK(bad.fetch(now, r) == std::string("Check login"));
    expected++;
    CHECK(bad.waitToSave() == expected && calls == expected);
    CHECK(bad.fetch(now + minutes * MINUTE - 1, r) == std::string("Check login"));
    CHECK(calls == expected);  // still waiting: Dexcom was not asked
    now += minutes * MINUTE;
  }

  DexcomShare zero({"user", "wrong"}, pretendPost);
  prepare({{200, ZERO}});
  CHECK(zero.fetch(0, r) == std::string("Check login") && zero.waitToSave() == 1);

  DexcomShare offline({"user", "pass"}, pretendPost);
  prepare({});
  CHECK(offline.fetch(0, r) == std::string("No answer") && offline.waitToSave() == 0);
}

// A restart must not send a refused login again at once.
void testRestart() {
  Reading r;
  DexcomShare again({"user", "wrong"}, pretendPost);
  again.restoreWaits(500, 3, 0);
  prepare({REFUSED, {200, ID}, {200, ID}, {200, VALUE}});
  CHECK(again.fetch(500 + 120 * MINUTE - 1, r) == std::string("Check login") && calls == 0);
  uint32_t now = 500 + 120 * MINUTE;
  again.fetch(now, r);
  CHECK(calls == 1 && again.waitToSave() == 4);
  again.fetch(now + 240 * MINUTE - 1, r);
  CHECK(calls == 1);
  CHECK(again.fetch(now + 240 * MINUTE, r) == std::string("") && again.waitToSave() == 0);

  DexcomShare fine({"user", "pass"}, pretendPost);
  fine.restoreWaits(500, 0, 0);
  prepare({{200, ID}, {200, ID}, {200, VALUE}});
  CHECK(fine.fetch(500, r) == std::string(""));
}

// Errors we don't know: the wait grows, so that a login isn't repeated all day.
void testLoginErrors() {
  Reading r;
  DexcomShare odd({"user", "pass"}, pretendPost);
  prepare(std::vector<Answer>(20, {500, "<html>"}));
  uint32_t now = 0;
  int expected = 0;
  for (uint32_t minutes : {5, 10, 20, 40, 60, 60}) {
    CHECK(odd.fetch(now, r) == std::string("Dexcom error"));
    CHECK(calls == ++expected && odd.waitToSave() == 0);
    odd.fetch(now + minutes * MINUTE - 1, r);
    CHECK(calls == expected);
    now += minutes * MINUTE;
  }
  for (int code : {401, 403, 429}) {
    DexcomShare away({"user", "pass"}, pretendPost);
    prepare({{code, ""}, {code, ""}, {code, ""}});
    away.fetch(0, r);
    away.fetch(30 * MINUTE - 1, r);
    CHECK(calls == 1);
    away.fetch(30 * MINUTE, r);
    away.fetch(90 * MINUTE - 1, r);
    CHECK(calls == 2);
  }
}

// A session can also end with an answer we don't know.
void testDeadSession() {
  Reading r;
  DexcomShare d({"user", "pass"}, pretendPost);
  Answer html = {500, "<html>"};
  prepare({{200, ID}, {200, ID}, {200, VALUE}, html, html, {200, VALUE}, html, html, html, {200, ID}, {200, VALUE}});
  uint32_t now = 0;
  for (int i = 0; i < 7; i++) d.fetch(now += 5 * MINUTE, r);
  CHECK(calls == 9);  // two in a row were not enough for a new login, three are
  CHECK(d.fetch(now + 5 * MINUTE, r) == std::string("") && calls == 11);
}

// Logins typed on the setup page: 3 tries, then the growing wait.
void testTypedLogin() {
  Reading r;
  const char *note;
  DexcomShare d({"user", "pass"}, pretendPost);
  prepare({{200, ID}, {200, ID}, {200, VALUE}});
  d.fetch(0, r);

  prepare(std::vector<Answer>(20, REFUSED));
  uint32_t now = 1000;
  for (int i = 1; i <= 3; i++) {
    CHECK(!d.changeLogin(now, {"user", "typo"}, note) && note == std::string("Check login"));
    CHECK(calls == i && d.typedWaitToSave() == i && d.waitToSave() == 0);
  }
  int expected = 3;
  for (uint32_t minutes : {30, 60, 120, 240, 360, 360}) {
    CHECK(!d.changeLogin(now + minutes * MINUTE - 1, {"other", "typo"}, note));
    CHECK(note == std::string("Wait 1 min") && calls == expected);
    now += minutes * MINUTE;
    d.changeLogin(now, {"other", "typo"}, note);
    CHECK(calls == ++expected);
  }
  d.changeLogin(now, {"other", "typo"}, note);
  CHECK(note == std::string("Wait 6 h") && calls == expected);

  // The login in use still works, and doesn't end the wait for typed ones.
  prepare({{200, VALUE}});
  CHECK(d.fetch(now, r) == std::string("") && d.typedWaitToSave() == 9);

  // The wait is still there after a restart. An accepted login ends it.
  DexcomShare e({"user", "pass"}, pretendPost);
  e.restoreWaits(0, 2, 3);
  prepare({{200, ID}, {200, ID}, {200, VALUE}});
  CHECK(!e.changeLogin(0, {"user", "new"}, note) && note == std::string("Wait 30 min") && calls == 0);
  CHECK(e.changeLogin(30 * MINUTE, {"user", "new"}, note) && note == std::string(""));
  CHECK(e.waitToSave() == 0 && e.typedWaitToSave() == 0);
  CHECK(e.fetch(30 * MINUTE, r) == std::string("") && calls == 3);

  // A saved login that is refused doesn't use up the tries.
  DexcomShare f({"user", "old"}, pretendPost);
  f.restoreWaits(0, 6, 0);
  prepare({REFUSED, {-1, ""}, REFUSED, BLOCKED});
  CHECK(!f.changeLogin(0, {"user", "new"}, note) && note == std::string("Check login"));
  CHECK(!f.changeLogin(0, {"user", "new"}, note) && note == std::string("No answer"));
  CHECK(f.typedWaitToSave() == 1);  // "No answer" doesn't clear the count

  // "Login blocked" starts the wait at once.
  DexcomShare g({"user", "pass"}, pretendPost);
  prepare({BLOCKED});
  CHECK(!g.changeLogin(0, {"user", "typo"}, note) && note == std::string("Login blocked"));
  CHECK(!g.changeLogin(0, {"user", "typo"}, note) && note == std::string("Wait 30 min") && calls == 1);
}

// Save with the login in use, or with the same username.
void testSameUsername() {
  Reading r;
  const char *note;
  const Account same = {"user", "pass"}, corrected = {"user", "new"}, usa = {"user", "pass", false};
  const std::vector<Answer> good = {{200, ID}, {200, ID}, {200, VALUE}};

  // Refused: the same login must wait, but a corrected one may be tried at once.
  for (const Account &typed : {corrected, usa}) {
    DexcomShare d(same, pretendPost);
    prepare({REFUSED});
    d.fetch(0, r);
    CHECK(!d.changeLogin(0, same, note) && note == std::string("Wait 30 min") && calls == 1);
    CHECK(d.typedWaitToSave() == 0);  // doesn't use up a try
    prepare(good);
    CHECK(d.changeLogin(0, typed, note) && calls == 2);
  }

  // Blocked or keep away: no password helps, but another username may be tried.
  for (const Answer &answer : {BLOCKED, Answer{403, ""}}) {
    DexcomShare d(same, pretendPost);
    prepare({answer});
    d.fetch(0, r);
    for (const Account &typed : {same, corrected, usa})
      CHECK(!d.changeLogin(MINUTE, typed, note) && note == std::string("Wait 29 min") && calls == 1);
    prepare(good);
    CHECK(d.changeLogin(MINUTE, {"other", "pass"}, note) && calls == 2);
  }

  // Keep away as the answer about readings, also after a restart.
  DexcomShare d(same, pretendPost), e(same, pretendPost);
  prepare({{200, ID}, {200, ID}, {429, ""}});
  d.fetch(0, r);
  CHECK(!d.changeLogin(0, corrected, note) && note == std::string("Wait 30 min") && calls == 3);
  e.restoreWaits(0, d.waitToSave(), 0);
  CHECK(!e.changeLogin(0, corrected, note) && note == std::string("Wait 30 min") && calls == 3);
  prepare(good);
  CHECK(e.changeLogin(30 * MINUTE, corrected, note) && calls == 2);

  // Pressing Save again and again with a login that Dexcom accepted sends no new
  // login, not even when the session doesn't work.
  const Answer ended = {500, R"({"Code":"SessionIdNotFound"})"};
  DexcomShare f({"", ""}, pretendPost);
  prepare({{200, ID}, {200, ID}, ended, {200, ID}, {200, VALUE}});
  for (int i = 0; i < 20; i++) {
    CHECK(f.changeLogin(i, same, note) && note == std::string(""));
    f.fetch(i, r);
  }
  CHECK(calls == 3);
  CHECK(f.fetch(5 * MINUTE, r) == std::string("") && calls == 5);
}

// Only the very first login is kept without a yes from Dexcom.
void testFirstLogin() {
  Reading r;
  const char *note;
  DexcomShare d({"", ""}, pretendPost);
  prepare({REFUSED, {-1, ""}, REFUSED});
  CHECK(!d.changeLogin(0, {"user", "typo"}, note) && d.typedWaitToSave() == 1);
  CHECK(d.fetch(0, r) == std::string("Add Dexcom login"));
  CHECK(d.changeLogin(0, {"user", "pass"}, note) && note == std::string("No answer"));
  CHECK(d.typedWaitToSave() == 1 && d.waitToSave() == 0);
  CHECK(d.fetch(MINUTE, r) == std::string("Check login") && d.waitToSave() == 1);
  d.fetch(30 * MINUTE, r);
  CHECK(calls == 3);  // waits after one refusal, like every saved login

  DexcomShare busy({"", ""}, pretendPost);
  prepare({{429, ""}});
  CHECK(busy.changeLogin(0, {"user", "pass"}, note) && note == std::string("Dexcom error"));
  busy.fetch(30 * MINUTE - 1, r);
  CHECK(calls == 1);  // the wait goes along
}

// "Keep away" as the answer to a question about readings.
void testKeepAwayFromReadings() {
  Reading r;
  for (int code : {401, 403, 429}) {
    DexcomShare d({"user", "pass"}, pretendPost);
    prepare({{200, ID}, {200, ID}, {code, ""}, {code, ""}, {200, ID}, {200, VALUE}});
    CHECK(d.fetch(0, r) == std::string("Dexcom error") && calls == 3);
    CHECK(d.fetch(30 * MINUTE - 1, r) == std::string("Dexcom error") && calls == 3);
    CHECK(d.waitToSave() == 201);
    d.fetch(30 * MINUTE, r);
    CHECK(calls == 4);  // one question, or for 401 one login, which is refused here too
    d.fetch(90 * MINUTE - 1, r);
    CHECK(calls == 4);
  }

  // 401: one new login after the wait. Without a working reading the wait still grows.
  DexcomShare d({"user", "pass"}, pretendPost);
  prepare({{200, ID}, {200, ID}, {401, ""}, {200, ID}, {401, ""}, {200, ID}, {200, VALUE}, {429, ""}});
  d.fetch(0, r);
  d.fetch(30 * MINUTE, r);
  CHECK(calls == 5 && d.waitToSave() == 202);
  d.fetch(90 * MINUTE - 1, r);
  CHECK(calls == 5);
  CHECK(d.fetch(90 * MINUTE, r) == std::string("") && d.waitToSave() == 0);
  d.fetch(95 * MINUTE, r);
  CHECK(calls == 8 && d.waitToSave() == 201);  // starts at 30 minutes again

  // A body that says the session ended counts more than the code.
  DexcomShare ended({"user", "pass"}, pretendPost);
  prepare({{200, ID}, {200, ID}, {401, R"({"Code":"SessionNotValid"})"}});
  CHECK(ended.fetch(0, r) == std::string("Logging in") && ended.waitToSave() == 0);
}

// The long waits survive a restart, each with its own note.
void testRestartKeepsReason() {
  Reading r;
  const char *note;
  struct { Answer answer; const char *note; } cases[] = {
    {REFUSED, "Check login"}, {BLOCKED, "Login blocked"}, {{429, ""}, "Dexcom error"}};
  for (auto &c : cases) {
    DexcomShare before({"user", "pass"}, pretendPost), after({"user", "pass"}, pretendPost);
    prepare({c.answer, c.answer, {200, ID}, {200, ID}, {200, VALUE}});
    before.fetch(0, r);
    before.fetch(30 * MINUTE, r);
    CHECK(calls == 2);
    after.restoreWaits(500, before.waitToSave(), 0);
    CHECK(after.waitToSave() == before.waitToSave());
    CHECK(after.fetch(500 + 60 * MINUTE - 1, r) == std::string(c.note) && calls == 2);
    CHECK(after.fetch(500 + 60 * MINUTE, r) == std::string("") && after.waitToSave() == 0);
  }
  for (const Answer &answer : {BLOCKED, Answer{403, ""}}) {
    DexcomShare before({"user", "pass"}, pretendPost), after({"user", "pass"}, pretendPost);
    prepare({answer});
    CHECK(!before.changeLogin(0, {"user", "new"}, note));
    after.restoreWaits(0, before.waitToSave(), before.typedWaitToSave());
    for (const char *name : {"user", "other"})
      CHECK(!after.changeLogin(0, {name, "new"}, note) && note == std::string("Wait 30 min") && calls == 1);
  }
}

// What Dexcom says about a login typed in setup can also hold for the login in use.
void testTypedLoginStopsSaved() {
  Reading r;
  const char *note;
  const Account same = {"user", "pass"}, typo = {"user", "typo"}, other = {"other", "pass"};
  const std::vector<Answer> good = {{200, ID}, {200, ID}, {200, VALUE}};
  const Answer ended = {500, R"({"Code":"SessionIdNotFound"})"};

  // Keep away: no readings either, also after a restart. Then it goes on by itself.
  for (int code : {401, 403, 429}) for (const Account &typed : {typo, other}) {
    DexcomShare d(same, pretendPost), after(same, pretendPost);
    prepare(good);
    d.fetch(0, r);
    prepare({{code, ""}, {200, VALUE}, {200, VALUE}});
    CHECK(!d.changeLogin(MINUTE, typed, note) && note == std::string("Dexcom error"));
    CHECK(d.waitToSave() == 201);
    after.restoreWaits(0, d.waitToSave(), d.typedWaitToSave());
    CHECK(d.fetch(31 * MINUTE - 1, r) == std::string("Dexcom error") && calls == 1);
    CHECK(d.fetch(31 * MINUTE, r) == std::string("") && calls == 2 && d.waitToSave() == 0);
    CHECK(d.fetch(36 * MINUTE, r) == std::string("") && calls == 3);
    prepare(good);
    CHECK(after.fetch(30 * MINUTE - 1, r) == std::string("Dexcom error") && calls == 0);
    CHECK(after.fetch(30 * MINUTE, r) == std::string("") && calls == 3 && after.waitToSave() == 0);
  }

  // Blocked, with the username in use: the session goes on, but a new login waits.
  DexcomShare d(same, pretendPost), after(same, pretendPost);
  prepare(good);
  d.fetch(0, r);
  prepare({BLOCKED, {200, VALUE}, ended, {200, ID}, {200, VALUE}});
  CHECK(!d.changeLogin(MINUTE, typo, note) && note == std::string("Login blocked"));
  CHECK(d.fetch(5 * MINUTE, r) == std::string("") && calls == 2 && d.waitToSave() == 101);
  after.restoreWaits(0, d.waitToSave(), d.typedWaitToSave());
  CHECK(d.fetch(10 * MINUTE, r) == std::string("Logging in") && calls == 3);
  CHECK(d.fetch(31 * MINUTE - 1, r) == std::string("Login blocked") && calls == 3);
  CHECK(d.fetch(31 * MINUTE, r) == std::string("") && calls == 5 && d.waitToSave() == 0);
  prepare(good);
  CHECK(after.fetch(30 * MINUTE - 1, r) == std::string("Login blocked") && calls == 0);
  CHECK(after.fetch(30 * MINUTE, r) == std::string("") && calls == 3);

  // The session lasts longer than the wait: the first reading after it ends the row.
  DexcomShare lasting(same, pretendPost);
  prepare(good);
  lasting.fetch(0, r);
  prepare({BLOCKED, {200, VALUE}, {200, VALUE}});
  lasting.changeLogin(0, typo, note);
  CHECK(lasting.fetch(30 * MINUTE - 1, r) == std::string("") && lasting.waitToSave() == 101);
  CHECK(lasting.fetch(30 * MINUTE, r) == std::string("") && lasting.waitToSave() == 0);

  // Blocked with another username, or refused: the login in use has nothing to do with it.
  for (const Answer &answer : {BLOCKED, REFUSED}) {
    DexcomShare e(same, pretendPost);
    prepare({answer, {200, ID}, {200, ID}, {200, VALUE}});
    CHECK(!e.changeLogin(0, other, note) && e.waitToSave() == 0);
    CHECK(e.fetch(0, r) == std::string("") && calls == 4);
  }
}

void testNightscoutNote() {
  CHECK(nightscoutNote(200) == std::string(""));
  for (int code : {-1, -11}) CHECK(nightscoutNote(code) == std::string("No answer"));
  for (int code : {401, 403}) CHECK(nightscoutNote(code) == std::string("Check token"));
  CHECK(nightscoutNote(404) == std::string("Check address"));
  for (int code : {204, 302, 429, 500, 503}) CHECK(nightscoutNote(code) == std::string("Nightscout error"));
}

// The login was sent, but the answer got lost: Dexcom may have counted it.
void testLostAnswer() {
  Reading r;
  const char *note;
  for (int code : {-3, -4, -5, -11}) {
    DexcomShare d({"user", "pass"}, pretendPost);
    prepare({{code, ""}, {code, ""}});
    CHECK(d.fetch(0, r) == std::string("No answer"));
    CHECK(d.fetch(5 * MINUTE - 1, r) == std::string("No answer") && calls == 1);
    d.fetch(5 * MINUTE, r);
    d.fetch(15 * MINUTE - 1, r);
    CHECK(calls == 2);
  }
  for (int code : {-1, -2}) {  // never sent: no reason to wait
    DexcomShare d({"user", "pass"}, pretendPost);
    prepare({{code, ""}, {200, ID}, {200, ID}, {200, VALUE}});
    CHECK(d.fetch(0, r) == std::string("No answer"));
    CHECK(d.fetch(1, r) == std::string("") && calls == 4);
  }

  // On the setup page they use up the 3 tries, together with refusals.
  const Answer LOST = {-11, ""};
  DexcomShare typed({"user", "pass"}, pretendPost);
  prepare({LOST, REFUSED, LOST, LOST});
  for (int i = 0; i < 3; i++) typed.changeLogin(0, {"user", "new"}, note);
  CHECK(note == std::string("No answer") && calls == 3);
  CHECK(!typed.changeLogin(0, {"user", "new"}, note) && note == std::string("Wait 5 min") && calls == 3);

  // The very first login is kept, and waits like every saved login.
  DexcomShare first({"", ""}, pretendPost);
  prepare({LOST, LOST});
  CHECK(first.changeLogin(0, {"user", "pass"}, note) && note == std::string("No answer"));
  first.fetch(5 * MINUTE - 1, r);
  CHECK(calls == 1);
}

// Lost answers and refusals use up the tries together. The wait after that must grow
// and survive a restart like any other.
void testMixedTries() {
  const char *note;
  const Answer LOST = {-11, ""};
  const Account typed = {"user", "new"};
  DexcomShare d({"user", "pass"}, pretendPost), after({"user", "pass"}, pretendPost);
  prepare({LOST, LOST, REFUSED, REFUSED, REFUSED, REFUSED, REFUSED});
  d.changeLogin(0, typed, note);
  d.changeLogin(0, typed, note);
  uint32_t now = 0;
  int expected = 2;
  for (uint32_t minutes : {30, 60, 120, 240, 360}) {
    CHECK(!d.changeLogin(now, typed, note) && note == std::string("Check login"));
    CHECK(calls == ++expected);
    after.restoreWaits(now, 0, d.typedWaitToSave());
    for (DexcomShare *x : {&d, &after}) {
      CHECK(!x->changeLogin(now + minutes * MINUTE - 1, typed, note) && calls == expected);
      CHECK(note == std::string("Wait 1 min"));
    }
    now += minutes * MINUTE;
  }

  // The other way round: 5 minutes, then 10.
  DexcomShare e({"user", "pass"}, pretendPost);
  prepare({REFUSED, LOST, LOST, LOST});
  for (int i = 0; i < 3; i++) e.changeLogin(0, typed, note);
  CHECK(!e.changeLogin(0, typed, note) && note == std::string("Wait 5 min") && calls == 3);
  e.changeLogin(5 * MINUTE, typed, note);
  CHECK(!e.changeLogin(5 * MINUTE, typed, note) && note == std::string("Wait 10 min") && calls == 4);
}

// A board that restarts by itself must not log in at every start.
void testRestartedByItself() {
  Reading r;
  const std::vector<Answer> good = {{200, ID}, {200, ID}, {200, VALUE}};
  int times = 0;
  for (uint32_t minutes : {0, 5, 10, 20, 40, 60, 60}) {
    DexcomShare d({"user", "pass"}, pretendPost);
    d.restoreWaits(500, 0, 0);
    d.restartedByItself(500, times++);
    prepare(good);
    if (minutes) CHECK(d.fetch(500 + minutes * MINUTE - 1, r) == std::string("Restarted") && calls == 0);
    CHECK(d.fetch(500 + minutes * MINUTE, r) == std::string("") && calls == 3);
  }

  // Only a reading an hour after the start ends the row.
  CHECK(runsWell("", 60 * MIN) && !runsWell("", 60 * MIN - 1) && !runsWell("No answer", 90 * MIN));

  // A saved wait stays, with its own note.
  DexcomShare refused({"user", "wrong"}, pretendPost);
  refused.restoreWaits(0, 2, 0);
  refused.restartedByItself(0, 1);
  prepare(good);
  CHECK(refused.fetch(60 * MINUTE - 1, r) == std::string("Check login") && calls == 0);
  CHECK(refused.waitToSave() == 2);

  // A person at the setup page can still log in.
  const char *note;
  DexcomShare typed({"user", "pass"}, pretendPost);
  typed.restartedByItself(0, 3);
  prepare(good);
  CHECK(typed.changeLogin(0, {"user", "new"}, note) && typed.fetch(0, r) == std::string("") && calls == 3);
}

// After choosing another WiFi the board tries at once, but the login still waits.
void testNewWifi() {
  Reading r;
  struct { Answer answer; bool helps; } cases[] = {
    {{-1, ""}, true}, {{-11, ""}, true}, {REFUSED, false}, {BLOCKED, false}, {{429, ""}, false}, {{500, ""}, false}};
  for (auto &c : cases) {
    DexcomShare d({"user", "pass"}, pretendPost);
    prepare({c.answer, REFUSED});
    std::string note = d.fetch(0, r);
    CHECK(newWifiMayHelp(note.c_str()) == c.helps);
    std::string again = d.fetch(1, r);
    if (c.answer.code == -1) CHECK(calls == 2);  // never sent, so there is no wait
    else CHECK(calls == 1 && again == note);     // the note comes back without a login
  }
  for (const char *note : {"", "Logging in", "Restarted", "Add Dexcom login", "Is sharing on?"})
    CHECK(!newWifiMayHelp(note));
}

// Several boxes with the same name: show the strongest that the board can use, and one
// with a password before an open one.
void testNetworkList() {
  std::vector<WifiNetwork> found;
  addNetwork(found, {"home", 4, true, "won't work"});
  addNetwork(found, {"", 4, true, ""});  // hidden
  addNetwork(found, {"cafe", 3, false, ""});
  addNetwork(found, {"home", 2, false, ""});
  addNetwork(found, {"home", 1, true, ""});
  addNetwork(found, {"cafe", 1, true, "needs login"});
  addNetwork(found, {"old", 1, true, "won't work"});
  addNetwork(found, {"old", 1, true, "needs login"});
  CHECK(found.size() == 3);
  CHECK(found[0].name == "cafe" && found[0].bars == 3 && !*found[0].unusable);
  CHECK(found[1].name == "home" && found[1].bars == 1 && found[1].locked && !*found[1].unusable);
  CHECK(found[2].name == "old" && found[2].unusable == std::string("won't work"));

  // The one with a password stays, whatever comes after it.
  addNetwork(found, {"home", 1, false, ""});
  addNetwork(found, {"home", 1, true, "won't work"});
  CHECK(found.size() == 3 && found[1].name == "home" && found[1].locked && !*found[1].unusable);
}

// Counts how often setup opens. Each character is one touch sample, 50 ms apart:
// g on the gear, x somewhere else, . nothing seen, | a pause of 45 seconds.
int opens(const std::string &samples) {
  SetupTouch touch;
  uint32_t now = 1000;
  int count = 0;
  for (char c : samples) {
    now += c == '|' ? 45000 : 50;
    if (c != '|') count += touch.opens(c != '.', c == 'g', now);
  }
  return count;
}

void testTouch() {
  Lifted lifted;
  for (bool touched : {true, false, false, true, false, false}) CHECK(!lifted.check(touched));
  CHECK(lifted.check(false));
  CHECK(!lifted.check(true));

  const std::string held(60, 'x');
  CHECK(opens("gg") == 1 && opens("g.g") == 1);  // a quick tap
  CHECK(opens("g") == 0 && opens("g...g") == 0 && opens("xxgxx") == 0);  // one wrong sample
  CHECK(opens("gg.gg..gg") == 1);  // still the same touch
  CHECK(opens("gg...gg") == 2);
  CHECK(opens(held) == 1);
  CHECK(opens(std::string(30, 'x')) == 0);
  CHECK(opens("xxxxxxxxxx.xxxxxxxxxx..xxxxxxxxxxxxxxxxxxxx") == 1);  // misses don't end the hold
  CHECK(opens(held + "." + held + ".." + held) == 1);
  CHECK(opens("xxxxxxxxxxxxxxxxxxxx...xxxxxxxxxxxxxxxxxxxx") == 0);  // two short touches
  CHECK(opens("x|x") == 0 && opens("x.|xxx") == 0);  // not held during the pause
}

// What the setup pages make of these touches, 50 ms apart: x touched, . nothing seen.
// P: a key was pressed, C: the corners were redone.
std::string onPages(const std::string &samples) {
  PageTouch finger;
  uint32_t now = 1000;
  std::string result;
  bool pressing = false;
  for (char c : samples) {
    PageTouch::Event e = finger.check(c == 'x', now += 50);
    if (e == PageTouch::PRESSING) pressing = true;
    if (e == PageTouch::LIFTED && pressing) result += 'P';
    if (e == PageTouch::HELD) result += 'C';
    if (e == PageTouch::LIFTED || e == PageTouch::HELD) pressing = false;
  }
  return result;
}

void testPageTouch() {
  const std::string second(20, 'x'), up = "...";
  auto held = [&](int seconds) { std::string s; while (seconds--) s += second; return s; };
  CHECK(onPages(up + "xx" + up) == "P");
  CHECK(onPages(up + "xx.xx..xx" + up + "xx" + up) == "PP");
  // The finger that opened setup never presses a key, however long it stays.
  for (int seconds = 1; seconds <= 8; seconds++) CHECK(onPages(held(seconds) + up) == "");
  CHECK(onPages(".xx..x" + up) == "");
  CHECK(onPages("xx" + up + "xx" + up) == "P");
  // One long hold or two: both redo the corners, and nothing is pressed.
  CHECK(onPages(held(9) + up) == "C");
  CHECK(onPages(held(1) + up + held(9) + up) == "C");
  CHECK(onPages(held(5) + ".." + held(5) + up) == "C");  // misses don't end the hold
  CHECK(onPages(held(5) + up + held(5) + up) == "P");    // two shorter touches
  CHECK(onPages(held(9) + up + "xx" + up) == "CP");      // keys work again after it
}

// A whole day against a pretend Dexcom that always does the same thing.
struct Day { int logins = 0, readings = 0; int deltas = 0; } day;
int64_t dayNow;
Answer loginAnswer, readingAnswer;
int dayPost(const Account &, const char *path, const std::string &, std::string &reply) {
  bool isReading = strstr(path, "ReadPublisher");
  if (isReading) day.readings++;
  // A login is two requests, but only one when the first goes wrong.
  else if (strstr(path, "ById") || loginAnswer.code != 200) day.logins++;
  Answer a = isReading ? readingAnswer : loginAnswer;
  if (isReading && a.text.empty() && a.code == 200) {  // a new value every 5 minutes, 5 higher
    const char *most = strstr(path, "maxCount=");
    for (int i = 0; most && i < atoi(most + 9); i++) {  // newest first, never more than asked for
      const int64_t number = dayNow / (5 * MIN) - i;
      a.text += std::string(i ? "," : "[") + "{\"WT\":\"Date(" + std::to_string(number * 5 * MIN) +
                ")\",\"Value\":" + std::to_string(100 + number % 20 * 5) + "}";
    }
    a.text += "]";
  }
  reply = a.text;
  return a.code;
}

Day wholeDay(Answer login, Answer aboutReadings) {
  loginAnswer = login;
  readingAnswer = aboutReadings;
  day = Day();
  Reading r;
  DexcomShare d({"user", "pass"}, dayPost);
  int failures = 0;
  for (int64_t ms = 0; ms < 24 * 60 * MIN;) {
    dayNow = NOW + ms;
    failures = *d.fetch(ms, r) ? failures + 1 : 0;
    if (r.hasDelta && (r.delta == 5 || r.delta == -95)) day.deltas++;  // -95 when it starts again
    ms += waitBeforeAsking(r, dayNow, failures);
  }
  printf("  %d logins and %d questions about readings\n", day.logins, day.readings);
  return day;
}

// A day with a restart every so many minutes, while Dexcom works well.
int loginsWithRestarts(int everyMinutes) {
  loginAnswer = {200, ID};
  readingAnswer = {200, ""};
  day = Day();
  int times = 0;
  for (int64_t start = 0; start < 24 * 60 * MIN; start += everyMinutes * MIN) {
    Reading r;
    DexcomShare d({"user", "pass"}, dayPost);
    d.restartedByItself(0, times);
    int failures = 0;
    for (int64_t ms = 0; ms < everyMinutes * MIN;) {
      dayNow = NOW + start + ms;
      const char *note = d.fetch(ms, r);
      if (runsWell(note, ms)) times = 0;
      failures = *note ? failures + 1 : 0;
      ms += waitBeforeAsking(r, dayNow, failures);
    }
    times++;
  }
  return day.logins;
}

void testWholeDay() {
  printf("A day when all is well:\n");
  Day d = wholeDay({200, ID}, {200, ""});
  CHECK(d.logins == 1 && d.readings >= 280 && d.readings <= 290 && d.deltas == d.readings);
  printf("A day of 429 for readings:\n");
  d = wholeDay({200, ID}, {429, ""});
  CHECK(d.logins == 1 && d.readings <= 8);
  printf("A day of 401 for readings:\n");
  d = wholeDay({200, ID}, {401, ""});
  CHECK(d.logins <= 8 && d.readings <= 8);
  printf("A day when no session works:\n");
  d = wholeDay({200, ID}, {500, R"({"Code":"SessionIdNotFound"})"});
  CHECK(d.logins <= 28 && d.readings <= 28);
  printf("A day of unknown errors for readings:\n");
  d = wholeDay({200, ID}, {500, "<html>"});
  CHECK(d.logins <= 28);
  printf("A day of lost login answers:\n");
  d = wholeDay({-11, ""}, {200, ""});
  CHECK(d.logins <= 28 && d.readings == 0);
  printf("A day with sharing off:\n");
  d = wholeDay({200, ID}, {200, "[]"});
  CHECK(d.logins == 1);
  int most = 0;
  for (int minutes = 1; minutes <= 180; minutes++) most = std::max(most, loginsWithRestarts(minutes));
  printf("A day with restarts: at most %d logins\n", most);
  CHECK(most <= 28);
}

void testReleaseText() {
  const std::string sum(64, 'a');
  auto text = [&](const std::string &version, const std::string &size, const std::string &sha) {
    return "{\"version\":" + version + ",\"size\":" + size + ",\"sha256\":\"" + sha + "\"}";
  };
  Release r = releaseFromText(text("7", "1340000", sum));
  CHECK(r.version == 7 && r.size == 1340000 && r.sha256 == sum);
  CHECK(releaseFromText(text("7", std::to_string(PROGRAM_SPACE), sum)).version == 7);
  CHECK(releaseFromText(text("7", std::to_string(PROGRAM_SPACE + 1), sum)).version == 0);  // doesn't fit
  for (const char *version : {"0", "-1", "\"7\"", "null", "7.5"}) CHECK(!releaseFromText(text(version, "1340000", sum)).version);
  for (const char *size : {"0", "-5", "null"}) CHECK(!releaseFromText(text("7", size, sum)).version);
  CHECK(!releaseFromText(text("7", "1340000", "")).version);
  CHECK(!releaseFromText(text("7", "1340000", sum + "a")).version);
  CHECK(!releaseFromText(text("7", "1340000", std::string(63, 'a') + "g")).version);
  for (const char *odd : {"", "Not Found", "<html>", "[]", "{}", "{\"version\":7}"}) CHECK(!releaseFromText(odd).version);

  CHECK(newestReleaseUrl("a/b") == "https://github.com/a/b/releases/latest/download/update.json");
  CHECK(programUrl("a/b", 12) == "https://github.com/a/b/releases/download/v12/GlucoseScreen.bin");
  CHECK(isRedirect(302) && isRedirect(307) && !isRedirect(200) && !isRedirect(304) && !isRedirect(404) && !isRedirect(-1));
  CHECK(isSafeAddress("https://github.com/x") && !isSafeAddress("http://github.com/x") && !isSafeAddress(""));
}

void testUpdateOffered() {
  Updates u;
  u.on = true;
  u.running = 3;
  CHECK(!u.available() && !u.canInstall());  // nothing found yet
  u.newest.version = 3;
  CHECK(!u.available() && !u.canInstall());
  u.newest.version = 2;  // never an older one
  CHECK(!u.available() && !u.canInstall());
  u.newest.version = 4;
  CHECK(u.available() && u.canInstall() && u.rowText() == "update available" && u.versionText() == "3");

  // The sign shows on the main screen, and goes away with the update.
  View a = view(reading(112, 1)), b = a;
  b.update = true;
  CHECK(!(a == b));

  Updates v = u;
  v.undone = 4;  // tried and taken back: no sign, but a person may try again
  CHECK(!v.available() && v.canInstall() && v.versionText() == "3 (update undone)");
  v.newest.version = 5;
  CHECK(v.available());
  v.running = 4;  // put on by cable after all
  CHECK(v.versionText() == "4");

  v = u;
  v.onTrial = true;  // installing now would overwrite the version to go back to
  CHECK(!v.available() && !v.canInstall() && v.versionText() == "3 (testing it)");
  v = u;
  v.hasRoom = false;
  CHECK(!v.available() && !v.canInstall() && v.rowText() == "needs the cable");
  v = u;
  v.on = false;
  CHECK(!v.available() && !v.canInstall());
}

void testTrial() {
  const int64_t LIMIT = TRIAL_MINUTES * MIN, LONG = WAITING_TRIAL_MINUTES * MIN;
  for (bool mustWait : {false, true}) {
    const int64_t most = mustWait ? LONG : LIMIT;
    CHECK(TrialJudge().judge(true, 1000, true, mustWait) == KEEP_NEW && TrialJudge().judge(true, most, true, mustWait) == KEEP_NEW);
    CHECK(TrialJudge().judge(false, 0, true, mustWait) == TRIAL_GOES_ON && TrialJudge().judge(false, most - 1, true, mustWait) == TRIAL_GOES_ON);
    CHECK(TrialJudge().judge(false, most, true, mustWait) == GO_BACK);
    CHECK(TrialJudge().judge(false, most - 1, false, mustWait) == TRIAL_GOES_ON && TrialJudge().judge(false, most, false, mustWait) == KEEP_NEW);
  }

  TrialJudge j;  // the wait is over, but the login was only just accepted
  CHECK(j.judge(false, 25 * MIN, true, true) == TRIAL_GOES_ON && j.judge(false, 31 * MIN, true, false) == TRIAL_GOES_ON);
  CHECK(j.judge(false, LONG, true, false) == GO_BACK);

  // A saved wait starts again after the update. The trial must be longer, or a good version
  // is undone before it was allowed to ask.
  static int logins;
  logins = 0;
  DexcomShare d(Account{"user", "secret", true}, [](const Account &, const char *, const std::string &, std::string &) {
    logins++;
    return 429;
  });
  Reading r;
  d.restoreWaits(0, 201, 0);  // stay away, the first time
  d.fetch(LIMIT, r);
  CHECK(logins == 0 && d.waitToSave() != 0);
  d.fetch(LONG - 1, r);
  CHECK(logins == 1);
}

void testDailyLook() {
  const uint32_t DAY = 24 * 60 * MIN, LATER = 4 * MIN;
  DailyLook d;
  CHECK(!d.due(1000, false, LATER));    // first a reading
  CHECK(!d.due(1000, true, MIN));       // a reading is due soon
  CHECK(d.due(1000, true, LATER));
  d.done(1000);
  CHECK(!d.due(1000 + DAY - 1, true, LATER) && d.due(1000 + DAY, true, LATER));
  d.done(0xFFFFFFF0u);                  // millis() starts again after 49 days
  CHECK(!d.due(5, true, LATER) && d.due(DAY, true, LATER));

  // Readings stopped working: the update may be the repair.
  const uint32_t HOUR = 60 * MIN;
  DailyLook broken;  // never had one since the start
  CHECK(!broken.due(HOUR - 1, false, LATER) && !broken.due(HOUR, false, MIN) && broken.due(HOUR, false, LATER));
  broken.done(HOUR);
  CHECK(!broken.due(HOUR + DAY - 1, false, LATER) && broken.due(HOUR + DAY, false, LATER));
  DailyLook stopped;
  stopped.due(5 * HOUR, true, 0);
  CHECK(!stopped.due(6 * HOUR - 1, false, LATER) && stopped.due(6 * HOUR, false, LATER));
}

int main() {
  testScreenText();
  testDelta();
  testLimits();
  testClock();
  testBrightness();
  testClockJumps();
  testTrend();
  testHowOftenItAsks();
  testDexcom();
  testRefusedLogin();
  testRestart();
  testLoginErrors();
  testDeadSession();
  testTypedLogin();
  testSameUsername();
  testFirstLogin();
  testKeepAwayFromReadings();
  testRestartKeepsReason();
  testTypedLoginStopsSaved();
  testNightscoutNote();
  testLostAnswer();
  testMixedTries();
  testRestartedByItself();
  testNewWifi();
  testNetworkList();
  testTouch();
  testPageTouch();
  testReleaseText();
  testUpdateOffered();
  testTrial();
  testDailyLook();
  testWholeDay();
  printf("%d checks, %d failed\n", checked, failed);
  return failed ? 1 : 0;
}
