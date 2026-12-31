#pragma once
// Writes a new version next to the running one, and keeps or undoes it after the restart.
// updates.h decides, this file works with the board's memory.
#include <Arduino.h>
#include <Preferences.h>
#include <Update.h>
#include <esp_ota_ops.h>
#include <functional>
#include <memory>
#include "updates.h"

// Names in the saved memory. Don't change the texts.
const char *const KEY_TRYING = "trying";          // the version that was installed last
const char *const KEY_HAD_READING = "hadReading"; // see TrialJudge
const char *const KEY_UNDONE = "undone";          // the version that was taken back

// Without this, the board keeps every new version before the program has even started.
extern "C" bool verifyRollbackLater() { return true; }

// False on a board that was last set up by cable with only one place for a program.
inline bool hasRoomForUpdate() {
  const esp_partition_t *next = esp_ota_get_next_update_partition(nullptr);
  return next && next != esp_ota_get_running_partition() && next->size >= PROGRAM_SPACE;
}

inline bool isOnTrial() {
  esp_ota_img_states_t state;
  return esp_ota_get_state_partition(esp_ota_get_running_partition(), &state) == ESP_OK &&
         state == ESP_OTA_IMG_PENDING_VERIFY;
}

// Call once at the start. Finds out if the last update stayed.
inline void loadUpdates(Preferences &memory, Updates &u, int version) {
  u.running = version;
  u.hasRoom = hasRoomForUpdate();
  u.onTrial = isOnTrial();
  const int trying = memory.getInt(KEY_TRYING, 0);
  if (trying && !u.onTrial) {
    // Not on trial and still "trying": the board went back to the old version. The same
    // number means that it was put on by cable afterwards.
    if (trying != version) memory.putInt(KEY_UNDONE, trying);
    memory.remove(KEY_TRYING);
  }
  u.undone = memory.getInt(KEY_UNDONE, 0);
}

// Call again and again while on trial. Going back restarts the board.
inline void continueTrial(Preferences &memory, Updates &u, bool hasReading, int64_t sinceStartMs,
                          bool mustWait) {
  if (!u.onTrial) return;
  static TrialJudge judge;
  const Trial verdict = judge.judge(hasReading, sinceStartMs, memory.getBool(KEY_HAD_READING, false), mustWait);
  if (verdict == TRIAL_GOES_ON) return;
  if (verdict == GO_BACK) {
    Serial.println("No reading with the new version: going back to the old one");
    esp_ota_mark_app_invalid_rollback_and_reboot();
    // Only gets here when the old version is gone. Then keep this one.
  }
  esp_ota_mark_app_valid_cancel_rollback();
  memory.remove(KEY_TRYING);
  if (u.undone) memory.remove(KEY_UNDONE);
  u.undone = 0;
  u.onTrial = false;
  Serial.printf("Version %d stays\n", u.running);
}

// Writes the program from in to the free place. The running version isn't touched, and
// stays the one that starts until the whole file has arrived and its fingerprint is right.
// hadReading: this version has a recent reading. Returns "" when the new version will start
// next, on trial, or a note.
inline const char *writeProgram(Preferences &memory, Stream &in, const Release &r, bool hadReading,
                                std::function<void(int percent)> progress) {
  const uint32_t MOST = 5 * 60000, QUIET = 20000;
  const size_t CHUNK = 1024;
  std::unique_ptr<uint8_t[]> chunk(new (std::nothrow) uint8_t[CHUNK]);
  if (!chunk || !Update.begin(r.size) || !Update.setSHA256(r.sha256.c_str())) {
    Update.abort();
    return "Couldn't install it";
  }
  const uint32_t start = millis();
  uint32_t lastData = start;
  int left = r.size, shown = -1;
  while (left > 0) {
    const uint32_t now = millis();
    if (now - start > MOST || now - lastData > QUIET) {
      Update.abort();
      return "Download stopped";
    }
    int count = in.available();
    if (count <= 0) {
      delay(10);
      continue;
    }
    count = min(count, min(left, (int)CHUNK));
    count = in.readBytes(chunk.get(), count);
    if (count > 0 && Update.write(chunk.get(), count) != (size_t)count) {
      Update.abort();
      return "Couldn't install it";
    }
    if (count > 0) lastData = millis();
    left -= count;
    const int percent = (int64_t)(r.size - left) * 100 / r.size;
    if (percent / 5 != shown) progress(percent);
    shown = percent / 5;
  }
  // Before end(), which makes the new version start next: after a power cut in between, the
  // new version must know this too.
  memory.putBool(KEY_HAD_READING, hadReading);
  memory.putInt(KEY_TRYING, r.version);
  if (Update.end()) return "";
  memory.remove(KEY_TRYING);
  Serial.printf("Update refused: %s\n", Update.errorString());
  return "The file was damaged";
}
