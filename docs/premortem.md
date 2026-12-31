# Premortem for the glucose screen

Before building something: assume it is on somebody's shelf and went wrong a week
later. Work out why now. The lessons below come only from this project's own mistakes.

## How to use it

1. **Before writing code**, list what the change shows, asks from Dexcom, saves on the
   board, and lets a finger do. Answer the question of every lesson that touches one of
   these: how would this happen here?
2. Keep what ordinary use can cause: a restart, bad WiFi, a missed reading, a wrong tap,
   a week without anyone looking. Give each one a guard, the cheapest that works: reuse
   the function that already decides it, make it impossible, or add a test that fails.
3. Write the guards and their tests in the feature's `spec.md`, under "Premortem".
4. **At every fix, and before calling it finished**, go through the lessons again on the
   finished code. Break each guard on purpose once and see its test fail.
5. When something got through, add it here: one or two sentences, what happened and what
   it could have cost. Sharpen a lesson before adding a new one.

## Lessons

### 1. A number that looks right but isn't
**Ask:** when can what I show be old, guessed or from something else? Does it disappear
together with the value it belongs to?
- A clock that jumped back made an old reading look new. The age now also counts the time
  since the board started.
- "No WiFi" stayed on the screen after the WiFi was back, so the notes could not be trusted.

### 2. The account gets blocked
**Ask:** does this add requests or logins, on a normal day and on the worst day? What about
a restart, or Save pressed again and again?
- The first version asked Dexcom every 30 seconds, 2,880 times a day, for a value that
  changes every 5 minutes.
- Restarting the board, or pressing Save again, got around the wait after a refused login.
  Too many wrong logins also lock the wearer out of the phone app.

### 3. The outside world answers differently
**Ask:** what is known from a real answer, and what is a guess? What if a part is missing,
late, in another order, or an error page?
- A follower's login was accepted, then could not read the values. A small test found
  that before anything was built for the board.
- A lost answer to a login was treated as if nothing was sent. Dexcom may have counted it.

### 4. Fingers and the touch chip
**Ask:** what if one touch sample is missing or wrong, the finger stays down, or it is the
finger that opened this page? What if nobody finishes the page?
- One missed sample closed setup right after the gear had opened it.
- "Fix touch" waited for ever, so the glucose value never came back.

### 5. What is saved, and what is not
**Ask:** what happens after the power goes off, after an update, with nothing saved yet, or
with nonsense saved? Does the page show what is really in use?
- The setup menu showed a typed account that had not been saved as if it were in use.
- Renaming a saved key loses what was saved under it, so the names never change.

### 6. The words say something else
**Ask:** do the README, `CLAUDE.md`, the pictures and the words on the screen still tell the
truth? Would a non-technical person know what to do?
- Several notes that the screen could show were not explained anywhere.
- The README's picture of the main screen lacked the gear after the gear was added.

### 7. Green tests on a pretend board
**Ask:** would the test fail if I broke this? What can only be seen on the real board?
- Touch, saving and WiFi search passed every test on a computer, and are still not
  confirmed on the real board. Say so when delivering.
- A file named `update.h` hid the library's `Update.h` on a Mac, where the program is built,
  while the Linux build here stayed green.
- A test checked that an old delta was gone, but the case before it had none, so it passed
  with the fault built in. First put the thing there, then check that it goes away.

### 8. It must fit
**Ask:** does the longest text fit on 320 by 240 pixels, and the program in its space?
- The Dexcom version filled 99% of the default program space, so it needs Huge APP.

### 9. A button or a wait that belongs to something else
**Ask:** when two things can fail on one page, which one does "Try again" repeat? When two
waits meet, which one is longer?
- "Try again" after a failed look for updates would have installed one without a warning.
- A new version had 20 minutes to get a reading, but a saved wait for Dexcom takes 30. A good
  update would have been undone.
- The board looked for updates only after a good reading, so never when it needed one.
