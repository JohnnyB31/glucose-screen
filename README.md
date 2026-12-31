# Glucose screen

**An always-on screen that shows a live glucose value from a Dexcom sensor, so nobody has to pick up a phone to check it.**

![The main screen: 13:12, 112 mg/dL, steady, 5 more than the reading before, 3 minutes ago](docs/main-screen.png)

It runs on an ESP32-2432S028, a cheap board with a 2.8 inch touch screen built in. There is nothing to wire: plug it in, choose the WiFi, log in, and leave it on a shelf.

> [!WARNING]
> This is a hobby project, not a medical device, and it has no alarm. Keep the phone's alarms on, and never decide on treatment from this screen.

> [!IMPORTANT]
> This project is not made, approved or supported by Dexcom, and has no connection with it. It reads Dexcom Share, which is not an official interface: it can stop working at any time. Dexcom's [terms](https://www.dexcom.com/en-us/legal/app-terms-of-use) don't allow unauthorised apps to connect, and end at once if you break them, so you could lose your account. Read them and decide for yourself. To avoid this route, use a Nightscout site instead.

**Status:** the main screen has worked on a real board. The setup pages, touch, limits, change since the last reading, clock, brightness steps and updates are tested on a computer or in an emulator, but not yet confirmed on a real board.

## What it does

- Shows the latest value in mg/dL (mmol/L is not supported), the trend arrow and how old the reading is.
- Shows the change since the previous reading, for example +5. It is left out when a reading was missed or when the sensor gives no number, because it wouldn't be true then.
- Turns the number red under your low limit and orange over your high limit. They start at 70 and 180 mg/dL, and you can change them on the screen.
- Shows the time of day at the top. It comes from the internet. **It is set to Bucharest time: change `TIME_ZONE` in `settings.h` for another place.** Summer time goes by itself. After a power cut the clock appears once the internet is there.
- Replaces the number with dashes when the reading is 15 minutes old, so an old value never looks like a current one.
- Asks for a new value about once per reading, every 5 minutes.
- Lets you choose the WiFi, enter the Dexcom account, set the low and high limits and choose one of 6 brightness steps on the screen itself. Everything is remembered when the power is off.
- Updates itself from GitHub, without a cable. When a new version is out, the gear gets a small yellow badge with an arrow. Nothing is installed until somebody taps Install in the setup menu. The menu also shows the version that is running. A new version that crashes, or gets no reading in time, is replaced by the old one.
- Has a demo mode with made-up readings that needs no WiFi.

| What the screen can say | Setup, opened with the gear |
| --- | --- |
| ![Four examples: high and rising fast in orange, low in red, LOW, and dashes with the last value](docs/screen-preview.png) | ![Setup menu, updates, low and high limits, WiFi list, keyboard, and the main screen with the update badge on the gear](docs/setup-preview.png) |

## What you need

- An **ESP32-2432S028** board, the version with a micro-USB port. Some have a USB-C port as well.
- A micro-USB **data** cable. Some cheap cables only charge.
- The [Arduino IDE](https://www.arduino.cc/en/software).
- A Dexcom account with **Share** turned on and at least one follower. Use the login of the person wearing the sensor. A follower's login does not work.

## Put it on the board

1. In the Arduino IDE, open the Boards Manager and install **esp32** by Espressif, version 4.0.0.
2. Open the Library Manager and install **LovyanGFX** 1.3.2 and **ArduinoJson** 7.4.3.
3. Open `GlucoseScreen/GlucoseScreen.ino`.
4. Choose the board **ESP32 Dev Module**, then Tools > Partition Scheme > **Minimal SPIFFS (1.9MB APP with OTA)**. Leave Tools > Erase All Flash Before Sketch Upload on **Disabled**, or the board forgets the WiFi, login and other choices.
5. Connect the micro-USB port, choose its port in the IDE, and press Upload.
6. On the screen, tap the four corners as shown, choose the WiFi, and enter the Dexcom login. Set **Account from** to USA if the account was made there. It starts on outside USA.

To use Nightscout, set `SOURCE` to `NIGHTSCOUT` and fill in `NIGHTSCOUT_URL` and `NIGHTSCOUT_TOKEN` in `GlucoseScreen/settings.h`. Never publish that file with your token in it.

Later versions can come over WiFi: tap the gear, then Updates. That works for the Dexcom version, and keeps the choices you made in `settings.h`.

If you changed the program itself, an update replaces your changes. To publish updates from your own copy on GitHub, put its name in `UPDATE_REPO` in `settings.h`. Set it to `""` to switch updates off.

To try it without an account, set `SOURCE` to `DEMO` in `GlucoseScreen/settings.h` before uploading.

## If something is wrong

| What you see | What to do |
| --- | --- |
| Taps land in the wrong place | Hold a finger anywhere for about 10 seconds. Setup opens after 2 seconds, and 8 seconds later you can redo the corners. You can also lift it when setup opens, and then hold it again for 8 seconds. |
| Dark screen or garbage | Set `SCREEN_TYPE` in `settings.h` to 1, then to 2. |
| Almost black after choosing the lowest brightness | Tap the Brightness row again: each tap is one step brighter. If setup has closed, tap the top right corner first. |
| White background | Set `SWAP_COLOURS` in `settings.h` to 1. |
| Picture upside down | Set `SCREEN_ROTATION` in `settings.h` to 3. |
| "Check login" | Fix the login in setup. Don't keep guessing: too many wrong tries can block the account, also for the phone app. |
| "Login blocked" | Dexcom has blocked the login for now. Wait, and check that the phone app still works. |
| "Dexcom error" for hours | Dexcom doesn't want requests now, or its service has a problem. The board tries again by itself, at most 6 hours later. Leave it on. |
| "Wait 30 min" in setup | Setup waits before it sends another login: after 3 that were refused or got no answer, or after only one if Dexcom blocked the login or wants no requests. 5 or 30 minutes at first, then longer each time. A saved login that was refused also waits, until you correct it. Restarting the board doesn't help after a refusal: the wait starts again. |
| "Restarted" | The board restarted by itself, often because of a weak USB adapter or cable: try another one. It waits before it logs in again, 5 minutes at first and up to an hour if it keeps happening. Unplug it and plug it in again to skip the wait. |
| "No WiFi" | The board tries again by itself. If it stays, check the router, or choose the WiFi again in setup. |
| "No clock" | The board can't get the time from the internet, and needs it before it can ask for readings. Some routers block this (NTP, UDP port 123): allow it, or try another WiFi. |
| "No answer" | The board couldn't reach the service, or its answer got lost. It tries again by itself. If it stays, check that the internet works. |
| "Add Dexcom login" | No Dexcom login is saved yet. Tap the gear, then Dexcom, and enter it. |
| "Odd answer" | The answer had no reading in it that the board understands. It tries again by itself. If it stays for hours, the service may have changed. |
| "Sensor error" | The sensor sent an error instead of a value. Look in the phone app. |
| LOW or HIGH instead of a number | The value is outside what the sensor can measure: LOW is under 40 mg/dL, HIGH is over 400. |
| No +5 or -5 next to the arrow | A reading was missed, or this or the previous one was LOW, HIGH or an error. It comes back after two normal readings in a row. |
| A WiFi says "won't work" | It uses security that this board can't use: an old kind (WEP or the first WPA) or a rare one, such as OWE ("Enhanced Open"). Set the router to WPA2 or WPA3. |
| A WiFi says "needs login" | It is a company or school network that asks for a user name. The board can't use it: choose another WiFi. |
| Your WiFi is not in the list | Tap "Search again". A WiFi with a hidden name can't be chosen. |
| A WiFi name is partly unreadable | The screen can't draw accented or non-Latin letters. You can still choose that WiFi. |
| "Reading time is wrong" | The reading seems to come from the future, so its age is unknown. Check the time on the phone. If that is right, unplug the board and plug it in again. |
| "Check token", "Check address", "Nightscout error" or "No readings" | Only with Nightscout. Check `NIGHTSCOUT_TOKEN` or `NIGHTSCOUT_URL` in `settings.h`. "Nightscout error" means that the site answered with an error: it tries again by itself, and if it stays, check that the site works. "No readings" means that the site answered, but has no glucose values. |
| "needs the cable" next to Updates | The board was last set up with room for only one program. Upload the program by cable once, with the partition scheme from step 4. |
| "update undone" next to Version | The last update crashed, got no reading within 20 minutes (90 if Dexcom makes it wait), or the power was cut before its first reading. The old version came back by itself. You can install it again under Updates. |
| "testing it" next to Version | The update is running, and stays as soon as it has shown a reading. |
| "Download stopped", "Download failed", "The file was damaged" or "Couldn't install it" | The update didn't arrive whole, so nothing was changed. Try again. |
| "No update found" or "Couldn't reach GitHub" | GitHub has no usable version for this board, or it can't be reached. Try again later. |
| "Is sharing on?" | Turn on Share in the Dexcom app and add a follower. |

## Privacy

The WiFi password and Dexcom login are typed on the screen and stay on the board. The Dexcom login is sent only to Dexcom. They are saved **unencrypted**, so anyone holding the board could read them out.

Once a day the board asks GitHub whether there is a new version. GitHub then sees the internet address of the home, as with any website, but no login and no glucose value.

The Dexcom steps follow [pydexcom](https://github.com/gagebenne/pydexcom).

## Work on it

| Path | What it is |
| --- | --- |
| `GlucoseScreen/` | The program. `reading.h` decides what the screen says and when a touch opens setup, `dexcom.h` talks to Dexcom, `screen.h` and `setupscreen.h` draw. |
| `GlucoseScreen/updates.h`, `updater.h` | Updates: what is offered and whether it stays, and the part that writes it to the board. |
| `tests/` | Logic tests that run on a computer, without a board. They need ArduinoJson: set `ARDUINO_LIBS` to your Arduino libraries folder if it isn't `~/Documents/Arduino/libraries`. |
| `scripts/` | `test.sh` runs the tests. `build.sh all` compiles all three versions with arduino-cli. `release.sh` makes the files of an update. |
| `CLAUDE.md` | Rules and background for Claude Code. |
| `docs/premortem.md` | Mistakes made in this project, and the questions to ask before building something new. |

### Publish an update

1. Try the new version on a board by cable first. Everybody who installs the update gets exactly this program.
2. Add 1 to `VERSION` in `GlucoseScreen/version.h` and push it to `main`.
3. GitHub runs the tests, builds the program and publishes it under Releases. That takes several minutes, and needs no password or key. Boards show it within a day, or at once after a tap on Updates.

If a version turns out to be bad, delete its release but keep its tag, and boards that don't have it yet stop offering it. For the boards that do, publish the older code under a higher number: a board never installs a lower one.

After cloning, run these once in the folder:

```sh
git config core.hooksPath .githooks    # refuses commits that contain a login
claude plugin install mattpocock-skills@claude-plugins-official --scope project
```

The second line is only for Claude Code.

## Licence

[MIT](LICENSE). The large digits in `GlucoseScreen/bigdigits.h` are made from the DejaVu Sans Bold font, which has [its own licence](LICENSES/DejaVu-fonts.txt). The libraries are not part of this repository and keep their own licences. A built program contains them: see [THIRD-PARTY-NOTICES.txt](THIRD-PARTY-NOTICES.txt).

Dexcom, Dexcom Share and Dexcom ONE+ are trademarks of Dexcom, Inc. The names are used here only to say what this works with.
