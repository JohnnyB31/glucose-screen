#pragma once
// Decides about updates from GitHub: which version is offered, whether a new one may stay,
// and what the setup page says about it. No hardware code in here. updater.h does the work.
#include <string>
#include <stdint.h>
#include <string.h>
#include <ArduinoJson.h>

const int PROGRAM_SPACE = 0x1E0000;  // the size of app0 and app1 in partitions.csv

// A published version, as update.json describes it.
struct Release {
  int version = 0;  // 0 when there is none
  int size = 0;
  std::string sha256;  // the fingerprint of the program file, 64 letters and digits
};

// scripts/release.sh writes this text. Anything odd in it means: no release.
inline Release releaseFromText(const std::string &text) {
  JsonDocument doc;
  if (deserializeJson(doc, text)) return Release();
  Release r;
  r.version = doc["version"] | 0;
  r.size = doc["size"] | 0;
  r.sha256 = doc["sha256"] | "";
  const bool good = r.version > 0 && r.size > 0 && r.size <= PROGRAM_SPACE && r.sha256.size() == 64 &&
                    r.sha256.find_first_not_of("0123456789abcdef") == std::string::npos;
  return good ? r : Release();
}

// repo is for example "somebody/glucose-screen".
inline std::string newestReleaseUrl(const std::string &repo) {
  return "https://github.com/" + repo + "/releases/latest/download/update.json";
}

// Names the version, so that a release published a moment later can't get mixed in.
inline std::string programUrl(const std::string &repo, int version) {
  return "https://github.com/" + repo + "/releases/download/v" + std::to_string(version) + "/GlucoseScreen.bin";
}

inline bool isRedirect(int code) { return code == 301 || code == 302 || code == 303 || code == 307 || code == 308; }
inline bool isSafeAddress(const std::string &url) { return url.compare(0, 8, "https://") == 0; }

// What is known about updates.
struct Updates {
  bool on = false;       // false hides the row: no address, or not the Dexcom version
  bool hasRoom = true;   // false when the board still has only one place for a program
  bool onTrial = false;  // this version is new and may still be taken back
  int running = 0;
  int undone = 0;        // the version that was installed and taken back, or 0
  Release newest;        // the last one that was found

  bool newer() const { return newest.version > running; }
  // For the sign on the gear. A version that was taken back doesn't ask for attention.
  bool available() const { return on && hasRoom && !onTrial && newer() && newest.version != undone; }
  bool canInstall() const { return on && hasRoom && !onTrial && newer(); }

  std::string rowText() const {
    if (!hasRoom) return "needs the cable";
    return available() ? "update available" : "tap to check";
  }
  std::string versionText() const {
    std::string text = std::to_string(running);
    if (onTrial) return text + " (testing it)";
    if (undone > running) return text + " (update undone)";
    return text;
  }
};

// A new version is on trial until it has shown a reading. A crash or a power cut before
// that brings the old version back.
enum Trial { TRIAL_GOES_ON, KEEP_NEW, GO_BACK };
const int TRIAL_MINUTES = 20;  // enough for a slow router and four new readings
const int WAITING_TRIAL_MINUTES = 90;  // when Dexcom made us wait: its first wait is 30 minutes

class TrialJudge {
public:
  // hadReading: the old version had a recent reading when the update was installed. If not,
  // the new version can't be blamed for having none. mustWait: Dexcom refused the login or
  // wants no requests. The longer time then stays, or one lost answer right after the wait
  // would end the trial.
  Trial judge(bool hasReading, int64_t sinceStartMs, bool hadReading, bool mustWait) {
    if (mustWait) waited = true;
    if (hasReading) return KEEP_NEW;
    if (sinceStartMs < (waited ? WAITING_TRIAL_MINUTES : TRIAL_MINUTES) * 60000LL) return TRIAL_GOES_ON;
    return hadReading ? GO_BACK : KEEP_NEW;
  }

private:
  bool waited = false;
};

// When to look for an update by itself: once a day, and only when the next reading is not
// due for a while, because looking can take 2 minutes when the internet is bad. A reading
// goes first, but after an hour without one it looks anyway: the update may be the repair.
class DailyLook {
public:
  // Call again and again. readingsWork is false while the last try went wrong.
  bool due(uint32_t now, bool readingsWork, uint32_t untilNextReadingMs) {
    if (readingsWork) lastWorked = now;
    if (!readingsWork && now - lastWorked < 60 * 60000UL) return false;
    if (untilNextReadingMs < 150000) return false;
    return !looked || now - last >= 24 * 60 * 60000UL;
  }
  void done(uint32_t now) {
    looked = true;
    last = now;
  }

private:
  bool looked = false;
  uint32_t last = 0, lastWorked = 0;  // lastWorked starts as the moment the board started
};
