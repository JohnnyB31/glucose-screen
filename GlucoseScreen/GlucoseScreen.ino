// Glucose screen for the ESP32-2432S028 board (2.8 inch touch screen).
// Shows the latest glucose value in mg/dL, the trend, the change since the reading
// before it, how old the reading is, and the time of day.
// Change things in the settings.h tab, not here.
//
// This is a convenience display. Keep the phone's alarms on, and never decide
// on treatment from it.

#include <WiFi.h>
#include <NetworkClientSecure.h>
#include <HTTPClient.h>
#include <ArduinoJson.h>
#include <esp_system.h>
#include <esp_task_wdt.h>
#include <esp_timer.h>
#include <sys/time.h>
#include <Preferences.h>

#define LGFX_ESP32_2432S028
#include <LovyanGFX.hpp>
#include <LGFX_AUTODETECT.hpp>

#include "settings.h"
#include "reading.h"
#include "screen.h"
#include "dexcom.h"
#include "setupscreen.h"
#include "version.h"
#include "updater.h"

// Fixed settings, for when the screen type isn't found automatically.
class FixedScreen : public lgfx::LGFX_Device {
  lgfx::Bus_SPI bus;
  lgfx::Light_PWM backlight;
  lgfx::Panel_ILI9341 ili9341;
  lgfx::Panel_ST7789 st7789;
  lgfx::Touch_XPT2046 touchChip;

public:
  explicit FixedScreen(int type) {
    auto b = bus.config();
    b.spi_host = HSPI_HOST;
    b.freq_write = 40000000;
    b.pin_sclk = 14;
    b.pin_mosi = 13;
    b.pin_miso = 12;
    b.pin_dc = 2;
    bus.config(b);

    auto l = backlight.config();
    l.pin_bl = 21;
    l.pwm_channel = 7;
    backlight.config(l);

    lgfx::Panel_LCD *panel = &st7789;
    if (type == 1) panel = &ili9341;
    auto p = panel->config();
    p.pin_cs = 15;
    p.offset_rotation = type == 1 ? 2 : 0;
    p.bus_shared = false;
    panel->config(p);
    panel->setBus(&bus);
    panel->setLight(&backlight);

    auto t = touchChip.config();
    t.x_min = 300;
    t.x_max = 3900;
    t.y_min = 3700;
    t.y_max = 200;
    t.spi_host = -1;  // the touch chip has its own pins
    t.pin_sclk = 25;
    t.pin_mosi = 32;
    t.pin_miso = 39;
    t.pin_cs = 33;
    t.bus_shared = false;
    t.offset_rotation = type == 1 ? 0 : 2;
    touchChip.config(t);
    panel->setTouch(&touchChip);
    setPanel(panel);
  }
};

LGFX autoScreen;
lgfx::LGFX_Device *lcd = &autoScreen;
LGFX_Sprite canvas;

Reading latest;
Updates updates;
Limits limits;  // chosen on the setup page
const char *problem = "";  // how the last try to get a reading went
bool mainShowing = false;  // the main screen is what the person sees now

int64_t nowMs() {
  struct timeval t;
  gettimeofday(&t, nullptr);
  if (t.tv_sec < 1700000000) return 0;  // the clock is not set yet
  return t.tv_sec * 1000LL + t.tv_usec / 1000;
}

// Milliseconds since the start. Internet time can't change this, and unlike
// millis() it doesn't start again after 49 days.
int64_t sinceStartMs() { return esp_timer_get_time() / 1000; }

// ---- WiFi ----------------------------------------------------

Preferences memory;  // keeps its contents when the power is off
// The names of some things in it. Don't change the texts, or what was saved is lost.
const char *const KEY_WAIT = "refused";             // see waitToSave() in dexcom.h
const char *const KEY_TYPED_WAIT = "refusedTyped";
const char *const KEY_DEXCOM_NAME = "dexUser";
const char *const KEY_DEXCOM_PW = "dexPass";
const char *const KEY_DEXCOM_REGION = "dexOus";     // true outside the USA
const char *const KEY_WIFI_NAME = "wifi";
const char *const KEY_WIFI_PW = "password";
const char *const KEY_TOUCH = "touch";              // the Corners
const char *const KEY_BRIGHTNESS = "light";         // the step, 1 to 6
const char *const KEY_OLD_BRIGHTNESS = "brightness";  // only read, see brightnessFromSaved()
const char *const KEY_LOW = "low";                  // the Limits, in mg/dL
const char *const KEY_HIGH = "high";
// updater.h has three more. The next ones are the choices from settings.h, see keptChoice().
const char *const KEY_SCREEN_TYPE = "screenType";
const char *const KEY_SWAP_COLOURS = "swapColours";
const char *const KEY_ROTATION = "rotation";
const char *const KEY_OLD_AFTER = "oldAfter";
const char *const KEY_TIME_ZONE = "timeZone";

// A version from GitHub is made with the normal settings.h, but this board may need other
// choices, for example for its screen type. So a version that comes by cable saves its
// choices, and one from GitHub (made with RELEASE_BUILD) uses what was saved.
int keptChoice(const char *key, int chosen) {
#ifdef RELEASE_BUILD
  return memory.getInt(key, chosen);
#else
  if (!memory.isKey(key) || memory.getInt(key) != chosen) memory.putInt(key, chosen);
  return chosen;
#endif
}

String keptChoice(const char *key, const char *chosen) {
#ifdef RELEASE_BUILD
  return memory.getString(key, chosen);
#else
  if (memory.getString(key, "") != chosen) memory.putString(key, chosen);
  return chosen;
#endif
}

int oldAfterMinutes = OLD_AFTER_MINUTES;

String wifiName, wifiPassword;

uint32_t lastWifiTry = 0;

void stopWifi() {
  WiFi.disconnect();
  delay(100);  // a search or a new connection doesn't work straight away
}

void startWifi(const char *name, const char *password) {
  lastWifiTry = millis();
  stopWifi();
  if (*name) WiFi.begin(name, password);
}

void startSavedWifi() { startWifi(wifiName.c_str(), wifiPassword.c_str()); }

// Returns "", or why this board can't use a network with this security.
const char *whyUnusable(wifi_auth_mode_t security) {
  switch (security) {
    case WIFI_AUTH_OPEN:
    case WIFI_AUTH_WPA2_PSK:
    case WIFI_AUTH_WPA_WPA2_PSK:
    case WIFI_AUTH_WPA3_PSK:
    case WIFI_AUTH_WPA2_WPA3_PSK:
      return "";
    case WIFI_AUTH_WPA_ENTERPRISE:  // company or school networks that need a user name
    case WIFI_AUTH_WPA2_ENTERPRISE:
    case WIFI_AUTH_WPA3_ENTERPRISE:
    case WIFI_AUTH_WPA2_WPA3_ENTERPRISE:
    case WIFI_AUTH_WPA3_ENT_192:
      return "needs login";
    default:  // WEP and the first WPA, which are not safe, and rare ones such as OWE
      return "won't work";
  }
}

std::vector<WifiNetwork> findNetworks() {
  std::vector<WifiNetwork> found;
  stopWifi();  // the search doesn't work while it is still connecting
  int count = WiFi.scanNetworks();  // strongest first
  for (int i = 0; i < count; i++) {
    WifiNetwork n;
    n.name = WiFi.SSID(i).c_str();
    int signal = WiFi.RSSI(i);
    n.bars = signal > -60 ? 4 : signal > -70 ? 3 : signal > -80 ? 2 : 1;
    wifi_auth_mode_t security = WiFi.encryptionType(i);
    n.locked = security != WIFI_AUTH_OPEN;
    n.unusable = whyUnusable(security);
    addNetwork(found, n);
  }
  WiFi.scanDelete();
  return found;
}

bool waitForWifi() {
  uint32_t start = millis();
  while (WiFi.status() != WL_CONNECTED && millis() - start < 20000) delay(100);
  return WiFi.status() == WL_CONNECTED;
}

bool tryWifi(const std::string &name, const std::string &password) {
  startWifi(name.c_str(), password.c_str());
  if (waitForWifi()) return true;
  stopWifi();  // or it could still connect later, without being saved
  return false;
}

// ---- Made-up readings ----------------------------------------

struct DemoStep { int mgdl; int before; int minutesOld; const char *direction; };
const DemoStep demoSteps[] = {  // before is the reading 5 minutes earlier, 0 when it was missed
  { 112, 112, 0, "Flat" },         { 124, 117, 2, "FortyFiveUp" },   { 158, 147, 1, "SingleUp" },
  { 213, 196, 4, "DoubleUp" },     { 187, 193, 0, "FortyFiveDown" }, { 131, 0, 3, "SingleDown" },
  { 84, 101, 1, "DoubleDown" },    { 65, 71, 0, "FortyFiveDown" },   { 39, 48, 0, "NOT COMPUTABLE" },
  { 401, 390, 2, "NONE" },         { 5, 110, 0, "NONE" },            { 112, 110, 23, "Flat" },
};

View demoView() {
  const size_t count = sizeof(demoSteps) / sizeof(demoSteps[0]);
  const DemoStep &s = demoSteps[(millis() / 5000) % count];
  const int64_t pretendNow = 1800000000000LL;
  Reading r;
  r.present = true;
  r.mgdl = s.mgdl;
  r.timeMs = pretendNow - s.minutesOld * 60000LL;
  r.trend = trendFromText(s.direction);
  setDelta(r, s.before, r.timeMs - 5 * 60000LL);
  return makeView(r, pretendNow, 0, oldAfterMinutes, "", true, limits);
}

// ---- Main screen ---------------------------------------------

// Draws the main screen when something on it changed.
void showMain() {
  static View shown;
#if SOURCE == DEMO
  View v = demoView();
#else
  const char *note = noteToShow(WiFi.status() == WL_CONNECTED, nowMs() != 0, problem);
  View v = makeView(latest, nowMs(), sinceStartMs(), oldAfterMinutes, note, wifiName.length() > 0,
                    limits);
  v.update = updates.available();
#endif
  clockText(nowMs(), v.clock, sizeof(v.clock));
  if (mainShowing && v == shown) return;
  drawView(canvas, v, SOURCE == DEMO);
  canvas.pushSprite(lcd, 0, 0);
  shown = v;
  mainShowing = true;
}

// ---- Real readings -------------------------------------------

// Call before every request. One can take 45 seconds and a reading can need three,
// so tell the watchdog that all is well, and keep the age on the screen right.
void prepare(NetworkClientSecure &client, HTTPClient &http) {
  if (mainShowing) {  // the setup pages have no watchdog
    feedLoopWDT();
    showMain();
  }
  client.useBuiltinCACertBundle();  // checks that we talk to the real site
  client.setHandshakeTimeout(15);
  http.setConnectTimeout(10000);
  http.setTimeout(10000);
}

#if SOURCE == DEXCOM

static_assert(HTTPC_ERROR_CONNECTION_REFUSED == -1 && HTTPC_ERROR_SEND_HEADER_FAILED == -2,
              "notSent() in dexcom.h needs these numbers");

int postToDexcom(const Account &account, const char *path, const std::string &body, std::string &reply) {
  NetworkClientSecure client;
  HTTPClient http;
  prepare(client, http);
  String url = account.outsideUs ? "https://shareous1.dexcom.com" : "https://share2.dexcom.com";
  url += "/ShareWebServices/Services/";
  url += path;
  if (!http.begin(client, url)) return -1;
  http.addHeader("Content-Type", "application/json");
  http.addHeader("Accept", "application/json");
  int code = http.POST((uint8_t *)body.data(), body.size());
  if (code > 0) reply = http.getString().c_str();
  Serial.printf("Dexcom answered with code %d\n", code);
  return code;
}

DexcomShare dexcom(Account(), postToDexcom);

// How many times in a row the board restarted by itself, for example because of a weak
// USB supply. This memory survives such a restart, but holds nonsense after power on:
// then the second number doesn't match the first.
RTC_NOINIT_ATTR uint32_t restarts, restartsCheck;

void setRestarts(uint32_t n) {
  restarts = n;
  restartsCheck = ~n;
}

void countRestart() {
  if (restartsCheck != ~restarts) setRestarts(0);
  switch (esp_reset_reason()) {
    case ESP_RST_PANIC:
    case ESP_RST_INT_WDT:
    case ESP_RST_TASK_WDT:
    case ESP_RST_WDT:
    case ESP_RST_BROWNOUT:
      setRestarts(restarts + 1);
      break;
    default:  // a person switched it on or pressed the reset button
      setRestarts(0);
  }
}

// Keeps the waits after refused logins and keep-away answers when the power is off. Writes
// only changes, because the memory wears out.
void saveWaits() {
  static int saved = memory.getInt(KEY_WAIT, 0), savedTyped = memory.getInt(KEY_TYPED_WAIT, 0);
  if (dexcom.waitToSave() != saved) memory.putInt(KEY_WAIT, saved = dexcom.waitToSave());
  if (dexcom.typedWaitToSave() != savedTyped) memory.putInt(KEY_TYPED_WAIT, savedTyped = dexcom.typedWaitToSave());
}

const char *fetchReading() {
  Reading r = latest;
  const char *note = dexcom.fetch(millis(), r);
  latest = arrived(latest, r, nowMs(), sinceStartMs());
  saveWaits();
  if (runsWell(note, sinceStartMs())) setRestarts(0);
  return note;
}

#elif SOURCE == NIGHTSCOUT

// One reading from the answer. It is not present when we don't understand it.
Reading nightscoutEntry(JsonVariant entry) {
  Reading r;
  if (!entry["sgv"].is<double>() || !entry["date"].is<double>()) return r;
  r.present = true;
  r.mgdl = (int)entry["sgv"].as<double>();
  r.timeMs = (int64_t)entry["date"].as<double>();
  r.trend = trendFromText(entry["direction"] | "");
  return r;
}

// Returns "" when it worked, or a short note for the top of the screen.
const char *fetchReading() {
  NetworkClientSecure client;
  HTTPClient http;
  prepare(client, http);
  http.setFollowRedirects(HTTPC_STRICT_FOLLOW_REDIRECTS);
  String url = String(NIGHTSCOUT_URL) + "/api/v1/entries/sgv.json?count=2";  // newest first
  if (strlen(NIGHTSCOUT_TOKEN)) url += String("&token=") + NIGHTSCOUT_TOKEN;
  if (!http.begin(client, url)) return "Check address";

  int code = http.GET();
  Serial.printf("Nightscout answered with code %d\n", code);
  const char *note = nightscoutNote(code);
  if (*note) return note;

  JsonDocument doc;
  if (deserializeJson(doc, http.getString())) return "Odd answer";
  Reading r = nightscoutEntry(doc[0]);
  if (!r.present) return "No readings";
  r = newestOf(r, nightscoutEntry(doc[1]));
  latest = arrived(latest, r, nowMs(), sinceStartMs());
  return "";
}

#endif

#if SOURCE != DEMO
uint32_t lastTry = 0, waitMs = 0;
int failures = 0;  // failed tries in a row

// note says how a try to get a reading went. Decides when the next one is.
void finishTry(const char *note) {
  problem = note;
  Serial.printf("Latest reading: %d mg/dL. Note: %s\n", latest.mgdl, *problem ? problem : "none");
  failures = *problem ? failures + 1 : 0;
  waitMs = waitBeforeAsking(latest, nowMs(), failures);
  lastTry = millis();
}

// After choosing another WiFi: don't wait because of what went wrong on the old one.
// The waits that protect the login are in dexcom.h, and go on.
void forgetOldWifi() {
  if (!newWifiMayHelp(problem)) return;
  problem = "";
  failures = 0;
  waitMs = 0;  // ask at once
}

void updateReading() {
  if (WiFi.status() != WL_CONNECTED) {
    if (millis() - lastWifiTry >= 30000) startSavedWifi();
    return;
  }
  if (nowMs() == 0) return;  // without the clock we can't tell how old a reading is
  if (millis() - lastTry >= waitMs) finishTry(fetchReading());
}
#endif

// ---- Updates -------------------------------------------------

#if SOURCE == DEXCOM  // only this version is published

// Opens a file on GitHub, which sends us on to other addresses first. Each step is a new
// connection, so that the watchdog hears from us in between. Returns the last HTTP code.
int openFile(NetworkClientSecure &client, HTTPClient &http, std::string url) {
  int code = -1;
  for (int step = 0; step < 5; step++) {
    if (!isSafeAddress(url)) return -1;
    http.end();
    client.stop();
    prepare(client, http);
    http.setReuse(false);
    if (!http.begin(client, url.c_str())) return -1;
    code = http.GET();
    Serial.printf("GitHub answered with code %d\n", code);
    if (!isRedirect(code)) break;
    url = http.getLocation().c_str();
  }
  return code;
}

// Asks GitHub for the newest version. Returns "", or a note for the updates page.
const char *lookForUpdate() {
  NetworkClientSecure client;
  HTTPClient http;
  const int code = openFile(client, http, newestReleaseUrl(UPDATE_REPO));
  if (code < 0) return "Couldn't reach GitHub";
  if (code != 200 || http.getSize() <= 0 || http.getSize() > 1000) return "No update found";
  const Release r = releaseFromText(http.getString().c_str());
  if (!r.version) return "No update found";
  updates.newest = r;
  return "";
}

void lookOnceADay() {
  static DailyLook daily;
  if (!updates.on || !updates.hasRoom || WiFi.status() != WL_CONNECTED || nowMs() == 0) return;
  const uint32_t waited = millis() - lastTry;
  if (!daily.due(millis(), latest.present && !*problem, waited < waitMs ? waitMs - waited : 0)) return;
  const char *note = lookForUpdate();
  Serial.printf("Newest version: %d. %s\n", updates.newest.version, note);
  daily.done(millis());
}

// Downloads the newest version and restarts into it. Only returns when that didn't work,
// with a note for the updates page.
const char *installUpdate(std::function<void(int percent)> progress) {
  NetworkClientSecure client;
  HTTPClient http;
  const Release r = updates.newest;
  // Now, and not after the download, which can take minutes.
  const bool hasReading = makeView(latest, nowMs(), sinceStartMs(), oldAfterMinutes, "").current;
  const int code = openFile(client, http, programUrl(UPDATE_REPO, r.version));
  if (code < 0) return "Couldn't reach GitHub";
  if (code != 200 || http.getSize() != r.size) return "Download failed";
  const char *note = writeProgram(memory, http.getStream(), r, hasReading, progress);
  if (*note) return note;
  Serial.printf("Restarting into version %d\n", r.version);
  delay(1000);
  ESP.restart();
  return "";
}

#endif

// ---- Setup pages ---------------------------------------------

int brightnessStep;  // from 1 to BRIGHTNESS_STEPS

typedef uint16_t Corners[8];  // what the touch chip measures in the four corners

void useBrightness() { lcd->setBrightness(BRIGHTNESS[brightnessStep - 1]); }

// At the lowest brightness the light is on for only a tiny part of each pulse. The library
// makes 12000 pulses a second for this board, which can be too short for the light to
// react. With 1200 they are ten times longer, and still too fast to see.
void slowBacklight() {
  auto light = static_cast<lgfx::Light_PWM *>(lcd->light());
  if (!light) return;
  auto c = light->config();
  c.freq = 1200;
  light->config(c);
  light->init(lcd->getBrightness());
}

void loadSaved() {
  Corners corners;
  if (memory.getBytesLength(KEY_TOUCH) == sizeof(corners)) {
    memory.getBytes(KEY_TOUCH, corners, sizeof(corners));
    lcd->setTouchCalibrate(corners);
  }
  brightnessStep = brightnessFromSaved(memory.getInt(KEY_BRIGHTNESS, 0), memory.getInt(KEY_OLD_BRIGHTNESS, -1));
  limits = limitsFromSaved(memory.getInt(KEY_LOW, 0), memory.getInt(KEY_HIGH, 0));
  WiFi.persistent(false);
  WiFi.mode(WIFI_STA);
  wifiName = memory.getString(KEY_WIFI_NAME, "");
  wifiPassword = memory.getString(KEY_WIFI_PW, "");
#if SOURCE == DEXCOM
  Account account;
  account.username = memory.getString(KEY_DEXCOM_NAME, "").c_str();
  account.password = memory.getString(KEY_DEXCOM_PW, "").c_str();
  account.outsideUs = memory.getBool(KEY_DEXCOM_REGION, true);
  dexcom = DexcomShare(account, postToDexcom);
  dexcom.restoreWaits(millis(), memory.getInt(KEY_WAIT, 0), memory.getInt(KEY_TYPED_WAIT, 0));
  countRestart();
  dexcom.restartedByItself(millis(), restarts);
#endif
}

// Waits until the finger is lifted, but not longer than mostMs after start.
void waitUntilLifted(uint32_t start, uint32_t mostMs) {
  lgfx::touch_point_t p;
  Lifted lifted;
  while (!lifted.check(lcd->getTouchRaw(&p)) && millis() - start < mostMs) delay(20);
}

// Shows an arrow in each corner and measures the taps. The same steps as
// LovyanGFX's calibrateTouch, but that one waits for ever. Returns false when
// it isn't finished after 2 minutes.
bool measureCorners(uint16_t *corners) {
  if (!lcd->touch()) return false;
  const uint32_t start = millis(), MOST = 120000;
  auto late = [&]() { return millis() - start >= MOST; };
  lgfx::touch_point_t a, b;
  waitUntilLifted(start, MOST);
  delay(300);

  // Turn the picture the way the touch chip sees it.
  const int rotation = lcd->getRotation();
  const int panelTurn = lcd->panel()->config().offset_rotation;
  const int touchTurn = lcd->touch()->config().offset_rotation;
  lcd->setRotation(((touchTurn ^ panelTurn) & 4) | (-(touchTurn + panelTurn) & 3));
  for (int i = 0; i < 4 && !late(); i++) {
    const int size = 30;
    int x = i & 2 ? lcd->width() - 1 : 0, y = i & 1 ? lcd->height() - 1 : 0;
    int dx = x ? -1 : 1, dy = y ? -1 : 1;
    lcd->fillTriangle(x, y, x + dx * 20, y, x, y + dy * 20, TFT_WHITE);
    for (int w = -2; w <= 2; w++) lcd->drawLine(x + dx * 8 + w, y + dy * 8, x + dx * 26 + w, y + dy * 26, TFT_WHITE);
    delay(512);
    int32_t sumX = 0, sumY = 0;
    for (int n = 0; n < 8 && !late();) {  // 8 times two measurements that agree
      delay(2);
      if (!lcd->getTouchRaw(&a)) continue;
      delay(10);
      if (!lcd->getTouchRaw(&b) || abs(a.x - b.x) > 20 || abs(a.y - b.y) > 20) continue;
      sumX += a.x + b.x;
      sumY += a.y + b.y;
      n++;
    }
    corners[i * 2] = sumX / 16;
    corners[i * 2 + 1] = sumY / 16;
    lcd->fillRect(x ? x - size : 0, y ? y - size : 0, size + 1, size + 1, TFT_BLACK);
    waitUntilLifted(start, MOST);  // so that one tap doesn't count for two corners
  }
  lcd->setRotation(rotation);
  return !late();
}

// Four taps in the corners teach the board where the touchscreen is. Returns
// false when nobody did it. Then nothing changes.
bool fixTouch() {
  canvas.fillScreen(C_BLACK);
  canvas.setFont(&fonts::DejaVu18);
  canvas.setTextDatum(textdatum_t::middle_center);
  canvas.setTextColor(C_WHITE);
  canvas.drawString("Tap the tip of the arrow", 160, 105);
  canvas.drawString("in each corner", 160, 135);
  canvas.pushSprite(lcd, 0, 0);
  Corners corners;
  if (!measureCorners(corners)) return false;
  lcd->setTouchCalibrate(corners);
  memory.putBytes(KEY_TOUCH, corners, sizeof(corners));
  return true;
}

#if SOURCE == DEXCOM
// Waits for the WiFi and for the clock, which secure connections need. False when one of
// them doesn't come.
bool online() {
  if (WiFi.status() != WL_CONNECTED) startSavedWifi();
  if (!waitForWifi()) return false;
  for (int i = 0; i < 100 && nowMs() == 0; i++) delay(100);
  return nowMs() != 0;
}

// Tries the login that was typed, and saves it when changeLogin() keeps it.
// Returns "" when it was saved, or a note for the account page.
const char *saveAccount(const Account &typed) {
  online();
  const char *note;
  const bool unchanged = typed == dexcom.account();
  bool kept = dexcom.changeLogin(millis(), typed, note);
  saveWaits();
  if (!kept) return note;
  memory.putString(KEY_DEXCOM_NAME, typed.username.c_str());
  memory.putString(KEY_DEXCOM_PW, typed.password.c_str());
  memory.putBool(KEY_DEXCOM_REGION, typed.outsideUs);
  if (!unchanged) latest = Reading();  // the old one belongs to the other account
  finishTry(*note ? note : fetchReading());
  return "";
}
#endif

void runSetup() {
  mainShowing = false;
  disableLoopWDT();  // these pages wait for a person
  SetupScreen pages;
  pages.wifiInUse = wifiName.c_str();
  pages.brightnessStep = brightnessStep;
  pages.limits = limits;
  pages.updates = updates;
#if SOURCE == DEXCOM
  pages.account = pages.accountInUse = dexcom.account();
#else
  pages.hasAccount = false;
#endif
  auto show = [&]() { pages.draw(canvas); canvas.pushSprite(lcd, 0, 0); };
  auto findWifi = [&]() {
    pages.showMessage("Looking for WiFi...");
    show();
    pages.showNetworks(findNetworks());
  };
  auto accountMissing = [&]() { return pages.hasAccount && !pages.accountInUse.complete(); };

  // Without the corners (the first start) and with nobody there to tap them, the
  // main screen comes back. The corners are asked for again next time.
  bool open = memory.getBytesLength(KEY_TOUCH) == sizeof(Corners) || fixTouch();
  if (open) {
    if (SOURCE != DEMO && !wifiName.length()) findWifi();
    else if (accountMissing()) pages.showAccount();
    else pages.showMenu();
    show();
  }

  uint32_t lastTouch = millis();
  int32_t x, y;
  PageTouch finger;
  while (open && millis() - lastTouch < 120000) {  // 2 minutes without a touch: close
    delay(15);
    SetupScreen::Action action = SetupScreen::NOTHING;
    const bool touched = lcd->getTouch(&x, &y);
    if (touched) lastTouch = millis();
    switch (finger.check(touched, millis())) {
      case PageTouch::NOTHING:  break;
      case PageTouch::PRESSING: action = pages.touch(x, y); break;
      case PageTouch::LIFTED:   action = pages.release(); break;
      // Way out when the taps land in the wrong place: hold anywhere.
      case PageTouch::HELD:     action = SetupScreen::FIX_TOUCH; break;
    }
    if (action == SetupScreen::NOTHING) continue;

    if (action == SetupScreen::CLOSE) open = false;
    if (action == SetupScreen::FIND_WIFI) findWifi();
    if (action == SetupScreen::BRIGHTNESS_STEP) {
      brightnessStep = nextBrightness(brightnessStep);
      memory.putInt(KEY_BRIGHTNESS, brightnessStep);
      useBrightness();
      pages.brightnessStep = brightnessStep;
      pages.showMenu();
    }
    if (action == SetupScreen::SAVE_LIMITS) {
      if (pages.limits.low != limits.low) memory.putInt(KEY_LOW, pages.limits.low);
      if (pages.limits.high != limits.high) memory.putInt(KEY_HIGH, pages.limits.high);
      limits = pages.limits;
    }
    if (action == SetupScreen::FIX_TOUCH) {
      if (!fixTouch()) open = false;
      pages.cancelTouch();
    }
    if (action == SetupScreen::CONNECT) {
      pages.showMessage("Connecting...", pages.wifiName.c_str());
      show();
      if (tryWifi(pages.wifiName, pages.wifiPassword)) {
        wifiName = pages.wifiName.c_str();
        wifiPassword = pages.wifiPassword.c_str();
        memory.putString(KEY_WIFI_NAME, wifiName);
        memory.putString(KEY_WIFI_PW, wifiPassword);
        pages.wifiInUse = pages.wifiName;
#if SOURCE != DEMO
        forgetOldWifi();
#endif
        pages.showMessage("Connected", "Saved for next time");
        show();
        delay(1500);
        if (accountMissing()) pages.showAccount();
        else pages.showMenu();
      } else if (pages.wifiPassword.empty()) {
        pages.showMessage("Couldn't connect", pages.wifiName.c_str());
        show();
        delay(2500);
        findWifi();
      } else {
        pages.showWifiPassword("Check the password");
      }
    }
#if SOURCE == DEXCOM
    if (action == SetupScreen::CHECK_UPDATE) {
      const char *note = "";
      if (updates.hasRoom && !updates.onTrial) {
        pages.showMessage("Looking for updates...");
        show();
        note = online() ? lookForUpdate() : "No internet";
      }
      pages.updates = updates;
      pages.showUpdates(note, *note);
    }
    if (action == SetupScreen::INSTALL_UPDATE) {
      auto progress = [&](int percent) {
        char text[24];
        snprintf(text, sizeof(text), "Updating: %d%%", percent);
        pages.showMessage(text, "Leave it plugged in");
        show();
      };
      progress(0);
      pages.showUpdates(online() ? installUpdate(progress) : "No internet");
    }
    if (action == SetupScreen::SAVE_ACCOUNT) {
      pages.showMessage("Logging in to Dexcom...", pages.account.username.c_str());
      show();
      const char *note = saveAccount(pages.account);
      if (*note) {
        pages.showAccount(note);
      } else {
        pages.showMessage("Account saved", problem);  // problem says if something else is wrong
        show();
        delay(*problem ? 3000 : 1500);
        open = false;
      }
    }
#endif
    lastTouch = millis();
    show();
  }
  if (WiFi.status() != WL_CONNECTED) startSavedWifi();
  enableLoopWDT();
}

// True when the gear was tapped, or a finger was held anywhere for 2 seconds.
bool setupWanted() {
  static SetupTouch setupTouch;
  int32_t x = 0, y = 0;
  const bool touched = lcd->getTouch(&x, &y);
  return setupTouch.opens(touched, onGear(x, y), millis());
}

// ---- Start and repeat ----------------------------------------

void setup() {
  Serial.begin(115200);
  Serial.println("\nGlucose screen starting");

  memory.begin("glucose");
  const int screenType = keptChoice(KEY_SCREEN_TYPE, SCREEN_TYPE);
  const int swapColours = keptChoice(KEY_SWAP_COLOURS, SWAP_COLOURS);
  const int rotation = keptChoice(KEY_ROTATION, SCREEN_ROTATION);
  const String timeZone = keptChoice(KEY_TIME_ZONE, TIME_ZONE);
  oldAfterMinutes = keptChoice(KEY_OLD_AFTER, OLD_AFTER_MINUTES);
  loadUpdates(memory, updates, VERSION);
  updates.on = SOURCE == DEXCOM && strlen(UPDATE_REPO) > 0;
  Serial.printf("Version %d%s\n", VERSION, updates.onTrial ? ", on trial" : "");

  if (screenType == 0 && autoScreen.init()) {
    Serial.println("Screen type found automatically");
  } else {
    int type = screenType == 1 ? 1 : 2;
    Serial.printf("Using screen type %d from fixed settings\n", type);
    lcd = new FixedScreen(type);
    lcd->init();
  }
  lcd->setRotation(rotation);
  if (swapColours) lcd->invertDisplay(!lcd->getInvert());
  if (!prepareCanvas(canvas)) Serial.println("Not enough memory for the picture");

  // If the program ever hangs for 90 seconds, restart it, so that an old
  // number can't stay on the screen looking fresh.
  esp_task_wdt_config_t watchdog = {};
  watchdog.timeout_ms = 90000;
  watchdog.trigger_panic = true;
  esp_task_wdt_reconfigure(&watchdog);
  enableLoopWDT();

  loadSaved();
  useBrightness();
  slowBacklight();
  startSavedWifi();
  configTzTime(timeZone.c_str(), "pool.ntp.org", "time.google.com");
#if SOURCE != DEMO
  bool ready = wifiName.length() > 0;
#if SOURCE == DEXCOM
  ready = ready && dexcom.account().complete();
#endif
  if (!ready) runSetup();
#endif
}

void loop() {
  if (setupWanted()) runSetup();
  showMain();
#if SOURCE != DEMO
  updateReading();
#endif
#if SOURCE == DEXCOM
  continueTrial(memory, updates, latest.present, sinceStartMs(), dexcom.waitToSave() != 0);
  lookOnceADay();
#endif
  delay(50);
}
