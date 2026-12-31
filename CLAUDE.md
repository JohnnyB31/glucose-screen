# Glucose screen

Arduino program for an ESP32-2432S028 board that shows a live glucose value from a
Dexcom sensor. People may rely on it at home, so safe and clear comes first.

## Commands

- `scripts/test.sh`: logic tests on the computer, a few seconds. Run after every change.
- `scripts/build.sh`: compiles the version chosen in `settings.h`.
- `scripts/build.sh all`: compiles DEXCOM, DEMO and NIGHTSCOUT. Run before a commit
  that touches `GlucoseScreen/`.
- `scripts/release.sh`: builds the files of an update. The workflow in `.github/workflows/`
  runs it and publishes them when `VERSION` in `version.h` goes up on `main`. Only raise it
  when the boards should get the change.
- Upload: `arduino-cli upload -p <port> --input-dir build/chosen/out GlucoseScreen`,
  or the Arduino IDE. Only when asked, because it replaces what is on the board.

Versions known to build: esp32 core 4.0.0, LovyanGFX 1.3.2, ArduinoJson 7.4.3.

## Files in GlucoseScreen/

- `GlucoseScreen.ino`: start, main loop, WiFi, saved settings, setup page actions.
- `reading.h`: decides what the screen says, the brightness steps, when to ask again, which WiFi networks to
  list and when a touch opens setup. No hardware code, tested.
- `dexcom.h`: Dexcom Share login and reading. Gets its network function passed in, tested.
- `screen.h`: draws the main screen. `setupscreen.h`: setup pages and keyboard.
  Every choice the user may want to change belongs on the setup pages, saved on the board.
- `updates.h`: which update is offered, and whether a new version stays. No hardware code,
  tested. `updater.h` writes it to the board and goes back. `version.h`: the version number.
- `settings.h`: choices made before compiling. `bigdigits.h`: generated font, don't edit.

The folder must keep the same name as the `.ino` file. A follower's Dexcom
login can't read the values: only the wearer's can.

## Rules that keep people safe

- An old or unknown number must never look current. After 15 minutes it becomes dashes.
  39 means LOW, over 400 means HIGH, under 39 is a sensor error. Internet time can jump
  back, so the age also counts with the time since the board started (`arrived()`).
- The delta is only shown when it is true: two measured numbers about 5 minutes apart
  (`setDelta()`). It goes away together with the number.
- The low and high limits only change the colour of the number. The words LOW and HIGH
  are for values that the sensor can't measure. Alarms stay with the Dexcom app.
- Wrong Dexcom logins can block the account, also for the phone app. Keep the growing
  wait after a refused login, and ask Dexcom only about once per new reading. The wait
  is in `LoginLimit` in `dexcom.h`: the saved login waits after every refusal or lost
  answer, setup gives 3 tries first, but only one after a blocked login or a keep-away
  answer. Saving the login in use again never sends an extra login. An accepted login
  also waits before the next one, longer each time until a reading arrives. That growing
  wait doesn't cover a different login typed in setup, because a person has to type it
  each time. The waits after a refused or blocked login or a keep-away answer are saved,
  so a restart doesn't end them. The other waits are not. But after a crash, a watchdog
  restart or a power dip the board waits before its first login, 5 minutes growing to 60
  (`restartedByItself()`).
- 401, 403 and 429 from Dexcom mean stay away, for readings too: 30 minutes, growing to
  6 hours. Also when a login typed in setup gets that answer: then the login in use waits
  as well. When the typed login is blocked and has the username in use, only new logins
  wait, and a working session goes on.
- An update is only installed after a tap, and never touches the running version. A new
  version is on trial until it has a reading (`TrialJudge`): a crash, a power cut or 20
  minutes without one (90 while Dexcom makes it wait) bring the old version back. Never call
  `esp_ota_mark_app_valid_cancel_rollback()` anywhere else.
- After an update the old version may come back, so both must understand what is saved:
  don't change the name or the meaning of a saved key.
- Dexcom Share is not an official interface. Follow github.com/gagebenne/pydexcom.
- Never put a WiFi password, login or token in a file, a commit or a chat. They are typed
  on the screen and saved on the board, unencrypted, which the README says.
  The Nightscout token is in `settings.h`: never commit it filled in.

## Hardware facts

- Use the micro-USB port. The USB-C port doesn't work with C-to-C cables.
- `partitions.csv` splits the memory into two places for a program of 1,966,080 bytes each,
  and overrules the choice in the Arduino IDE. The program needs about 1,350,000. Never
  change it: boards only get a new one by cable. `nvs`, with everything that is saved, is
  in the same place as in the older Huge APP version.
- Never name a file here like one from a library with other capitals, such as `update.h`
  next to `Update.h`: a Mac and Windows can't tell them apart, and only they fail to build.
- A board only looks for updates in the `UPDATE_REPO` that it was built with.
- A version from GitHub is built with `RELEASE_BUILD` and takes the choices of `settings.h`
  from the board's memory (`keptChoice()`).
- Brightness 0 switches the light off, so the lowest step is 1. `slowBacklight()` makes the
  pulses longer than the library does, so that the light can react to that step.
- The screen type (ILI9341 or ST7789) is found at start. `SCREEN_TYPE` overrides it.

## Decided, don't bring up again

xDrip, Bluetooth and the follower login are dropped.

## Status on 2026-12-31

Updates: nothing can be downloaded until the repository is public. Going back, a damaged
and a stopped download were tried in the ESP32 emulator. The download from GitHub itself
and everything on the real board are untested.

The version before the on-screen setup works on a real board. The
setup pages, touch, WiFi search, delta, limits, clock and brightness steps compile and passed simulated taps, but nobody has
confirmed them on a board yet. Update this section and the README when somebody does.

## Before building something

Go through `docs/premortem.md`, this project's own lessons, before writing code, at every
fix and before calling the work finished. Use this one, not the `/premortem` skill.

## Agent skills

The mattpocock-skills plugin is switched on in `.claude/settings.json`.

### Issue tracker

Issues are markdown files under `.scratch/` in this folder. See `docs/agents/issue-tracker.md`.

### Triage labels

The five default labels. See `docs/agents/triage-labels.md`.

### Domain docs

Single-context: `GLOSSARY.md` and `docs/adr/`, created when first needed. See `docs/agents/domain.md`.
