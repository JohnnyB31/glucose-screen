# Delta and low/high limits

Status: resolved

Asked for by JB on 2026-12-30. JB agreed to every point below.

## What it does

1. The main screen shows the change since the previous sensor reading, about 5 minutes
   earlier: "+5", "-12" or "0".
2. It is large, next to the arrow. The age is smaller, on the right.
3. It is hidden when a reading was missed, when either reading is LOW, HIGH or an error,
   and when the number itself has become dashes. LOW and HIGH themselves stay.
4. It is always on. There is no switch for it.
5. It costs no extra requests to Dexcom.
6. The wearer has their own low and high limit. The number stays, and turns red under the
   low limit and orange over the high one. The words LOW and HIGH still appear under 40
   and over 400, where the sensor gives no number.
7. The limits start at 70 and 180 mg/dL and are changed on the setup page. They are saved
   on the board.
8. Colour only: no sound and no flashing. Alarms stay with the Dexcom app.

## Premortem

Lessons are in `docs/premortem.md`.

| What would go wrong | Guard | Proof |
|---|---|---|
| The change over a missed reading looks like a sudden jump (1) | `setDelta()` needs 3 to 7 minutes between the two | `testDelta`: just inside and outside both edges, and 0, 1, 10, 15 and -5 minutes |
| LOW, HIGH or an error code is subtracted as if it were a number (1) | `isMeasured()` for both readings | `testDelta`: codes 0, 5, 38, 39, 401 |
| The delta or the colour stays when the number is dashes (1) | `makeView()` fills them in only for a current reading | `testDelta` and `testLimits` at 15 minutes |
| Asking for the earlier reading doubles the requests (2) | One request with `maxCount=2` | `testWholeDay`: at most 290 a day; `testDexcom`: one call |
| The request still asks for one reading, so no delta ever appears, and the pretend Dexcom hides it (3, 7) | The pretend Dexcom gives only as many readings as asked for | `testWholeDay` checks the delta |
| A strange or missing second reading loses the good first one (3) | The second is read apart, and only adds the delta | `testDexcom`: odd, null and missing |
| The delta of a reading before stays with a new one (1) | Each answer starts from an empty `Reading` | `testDexcom`: each case follows one that had a delta |
| The readings arrive oldest first: an old number is shown, and the board asks every minute (2, 3) | `newestOf()` picks by time, for Dexcom and Nightscout | `testDexcom`: the two the other way round |
| Low ends up over high, or a saved value is nonsense (5) | Separate ranges that don't overlap, checked at every step and on loading | `testLimits` |
| A tap changes a limit that isn't saved, or the menu shows another one (5) | Each tap saves, and the page and menu read the same `Limits` | simulated taps on every button (done by hand on 2026-12-30, not part of `scripts/test.sh`) |
| The fifth menu row or a long delta doesn't fit (8) | Smaller rows, and a smaller font from 100 up | pictures of the menu, "-12" with "14 min ago", and "+120" |
| The README, pictures or "colour limits come later" are out of date (6) | Updated in the same change | read through |

**Accepted:** a mis-tap can move a limit by 5. It shows at once, and one tap undoes it.
Dexcom giving two readings has not been tried on the real service from here. If only one
comes, the delta is missing and all else works.
