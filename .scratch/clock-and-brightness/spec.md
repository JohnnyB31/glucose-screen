# Clock and brightness steps

Status: resolved

Asked for by JB on 2026-12-30.

## What it does

1. The main screen shows the time of day in the middle of the top row, in line with
   "mg/dL" and the gear, in the same font and size, as "09:05". (JB moved it there on 2026-12-31. It was first right
   above the value.) Notes such as "No WiFi" are on a line of their own under it.
2. The time comes from the internet, in Bucharest time: GMT+2, and GMT+3 in summer. The
   change happens by itself. (JB wrote "GMT+2 bucharest time". This reading keeps the clock
   right in summer.)
3. While the board doesn't know the time, there is no clock.
4. The brightness has 6 steps, from the lowest at which the light is still on to the
   highest. Each tap in the menu goes one step up, and from the highest back to the lowest.

## Premortem

Lessons are in `docs/premortem.md`.

| What would go wrong | Guard | Proof |
|---|---|---|
| The clock stands still between readings (1) | `View` compares the clock, so a new minute is drawn | `testClock` |
| The clock shows 1970 or a wrong hour before the internet answers (1) | `clockText()` is empty while `nowMs()` is 0 | `testClock` |
| The clock is an hour off in summer (1) | `TIME_ZONE` holds the rule for the change | `testClock`: both sides of both changes in 2027 |
| The age of a reading changes with the time zone (1) | Ages use the seconds since 1970, which have no zone | only `clockText()` uses local time (searched for) |
| The clock costs requests to Dexcom (2) | The board's own time service gives it, as before | nothing new is sent |
| The lowest step is black, and nobody finds the way back (4) | Level 1 and not 0, and slower pulses in `slowBacklight()`. The next tap in the same place is brighter | `testBrightness`; whether it can be seen needs the real board |
| After the update the screen is suddenly almost dark, because the saved step now means something else (5) | A new key, and `brightnessFromSaved()` translates the old one | `testBrightness` |
| Nonsense saved as brightness (5) | `brightnessFromSaved()` gives step 5 | `testBrightness` |
| The clock touches the number or a note (8) | The notes have their own line, and the number and the words moved down | pictures with "Nightscout error", LOW, HIGH, dashes and three digits |
| README, pictures and `CLAUDE.md` are out of date (6) | Updated in the same change | read through |

The lines in `GlucoseScreen.ino` that connect all this have no automatic test. They were read
through, and all three versions compile.

**Accepted:** while the board waits for an answer from the internet, the clock can be up to
about 45 seconds late, like the age. Without internet the clock goes on by itself, and after
a power cut it stays away until the internet is back.
