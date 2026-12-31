# Updates over the air

Status: resolved

Asked for by JB on 2026-12-30: update the board from GitHub without a laptop.

## What it does

1. Once a day the board asks GitHub for the newest release.
2. When there is one, the gear gets a yellow badge with an arrow (JB: "a suggestive symbol,
   not a number"), and the Updates row in the menu says "update available".
3. Updates in the menu looks again and has an Install button. Nothing is installed by itself.
4. The menu shows the version, so that JB can see whether an update landed.
5. The last upload by cable splits the memory in two places for a program.
6. Raising `VERSION` on `main` makes GitHub build and publish the release.

## Premortem

Lessons are in `docs/premortem.md`.

| What would go wrong | Guard | Proof |
|---|---|---|
| The new version crashes at the start, and the screen is dead until somebody brings a laptop | It is on trial: the board's start program goes back to the old one after any restart. The Arduino core normally accepts a new version before it has started, so `verifyRollbackLater()` postpones that | emulator: a version that crashes |
| The new version runs but never gets a reading (1) | Back to the old one after 20 minutes, unless the old one had no recent reading either, and after 90 when Dexcom makes it wait | `testTrial`, emulator |
| The download stops or the power is cut halfway | It is written to the free place. The old version starts until the last step | emulator: a stopped download |
| The file is damaged, or not the one that was published | HTTPS with a certificate check on each address, the size and SHA-256 of `update.json`, and the check of the image itself | `testReleaseText`, emulator: one changed bit |
| A release comes out between the two requests, and the fingerprint belongs to another file (3) | The program's address contains the version | `testReleaseText` |
| Installing during the trial overwrites the version to go back to | No install while on trial | `testUpdateOffered` |
| "Try again" after a failed look installs without a warning | It looks again (found in review) | tapped on a computer |
| The badge keeps asking for a version that was taken back | No badge for that version. The menu says "update undone" | `testUpdateOffered` |
| The number disappears without anyone knowing why (1) | Only after a tap, and the page says so first | pictures |
| Looking for an update delays a reading (1) | Only when the next one is more than 2.5 minutes away. Each step to GitHub is a new request, so the watchdog of 90 seconds hears from us in between | `testDailyLook` |
| Readings stop working, and the repair is never offered | After an hour without one it looks anyway (found in review) | `testDailyLook` |
| More logins (2) | An update costs one extra login, and going back one more. Waits after a refusal are saved | read through |
| A board with another screen type, rotation or time zone gets the normal ones and turns dark (5) | `keptChoice()` saves them, and releases use the saved ones | read through |
| The WiFi and login are lost with the new split (5) | `nvs` stays in the same place | compared the partition tables; emulator: a saved value survives updates |
| The wrong partition scheme is chosen in the IDE, and updates never work (6) | `partitions.csv` overrules it. A board without room says "needs the cable" | built with Huge APP: right table |
| The demo is published by accident, or a copy of the repository publishes too | `release.sh` needs `SOURCE DEXCOM`, the workflow needs `UPDATE_REPO` to be its own name | tried by hand |
| Texts don't fit, 6 rows and a version (8) | Rows of 28 pixels, short texts | pictures |

**Accepted:**
- The release isn't signed with a key of its own. Whoever can publish in the repository can
  put a program on the boards, and that program could read the saved login. So the GitHub
  account needs two-step login. A key would have to be kept safe for years, and losing it
  would mean the cable again.
- A version that shows readings but has a broken setup page stays. Then it takes the cable.
- When Dexcom is down for the 20 minutes after an update, a good version is taken back.
- While looking for an update, a few seconds a day, the screen doesn't react to a tap.
