# Traps that cost real time (16-bit ports)

Referenced from `SKILL.md`, *When something differs*. The traps of hosting a
32-bit game are a separate list, `traps-32bit.md`.

## Read this first

This header is the part to read every time. Do not read the file whole: go
from the table to one section, or grep for the symptom
(`grep -n -i 'capture\|palette' traps.md`). Add a new trap to the section for
its symptom, in the shape that would have saved the time: what looked true,
and what it actually was.

**The rules** (each is a trap recorded below):

1. Run sound from the audio device's callback, never from the game loop.
2. Keep the build at zero warnings, with `-Wshadow` and `-Wunused`; grep for
   `warning:`.
3. Before wiring a routine to input, find its caller and the state at that
   moment.
4. Search for the address and decode around each hit, not for opcode forms.
5. Reach more than one value of a parameter before calling a routine verified.
6. Make a probe fail loudly on input it could not send; count a negative only
   beside a positive control from the same run.
7. Test each direction from a value that can move, and watch the variable.
8. Assert that a planted fault landed before believing the rebuilt binary.
9. Rebuild at the previous commit and run the same check before diagnosing.
10. When a difference survives every hypothesis about the port, doubt the
    reference. Do not argue a known gap away.
11. Do not compare against DOSBox, or propose it, unless the user asks.
12. Measure the noise floor and check the reference against a second one
    before reading a score.
13. Delete the target before a capture, check the exit status, and have the
    comparing tool regenerate what it compares.
14. Judge a capture on its rendered colours against what the data says it
    should be; capture on the guest's cue, never on a frame count.
15. When a change touches the display path, end the check at the screen.
16. Bucket a residual by band and check whether it is static before
    explaining it.
17. Reach the state, capture it, and verify from the capture.

**Where to look**

| symptom | section |
|---|---|
| sound lags, freezes on some screens, or outlives its stop | 1 |
| a rename or mechanical edit broke something the compiler named | 1 |
| a transcribed routine passes its tests and does nothing in the game | 2 |
| "nothing writes this byte"; an offset reads as garbage | 2 |
| a control looks inert; a key sweep found nothing | 3 |
| a check passes at one value; a search found nothing; a planted fault did not fire | 3 |
| a check fails after a change | 3 |
| the score is near the noise; two references disagree; right shape, wrong colours | 4 |
| a simulation or a timing figure is far from reality | 4 |
| a capture is black, faded, stale or wrongly coloured; a snapshot never fired | 5 |
| frames are byte-identical and the window is dead | 5 |
| a residual "is animation"; `--verify` never reaches the screen | 6 |

## 1. Sound and the build

- **Sound came from an interrupt, so it must not come from the game loop.**
  A game of this era ticks its music driver from the timer ISR - the PIT calls
  it fifty to a hundred times a second whatever the program is doing - and the
  sound chip plays continuously in hardware. The main loop touches audio
  nowhere.

  Port that as a queue the game tops up once a frame and you inherit three
  faults that look unrelated and are one: **latency**, because an effect is
  rendered behind whatever is already queued; **freezing**, because any screen
  whose loop forgets to pump stops the sound, and the next screen that
  remembers resumes it mid-decay; and **a residue** that outlives the driver's
  own stop and has to be cleared by hand. Each was reported separately by a
  player, and each got a local fix before the shape was visible.

  **The audio device's own callback is the ISR's counterpart.** Modern audio
  APIs will call you from their thread when the hardware wants more, which is
  exactly the relationship the chip had with the timer: the driver then runs
  on the DEVICE's clock, the queue is one device period rather than a tuned
  number of milliseconds, and no screen can forget to feed it. Generate the
  samples by advancing the transcribed ISR at the rate the requested sample
  count implies. Take the stream's lock around anything the game writes into
  driver state - that lock is the `cli` the original got for free by sharing
  one processor with its interrupt.

  And when the push model goes, **its checks have to go with it**: a target
  depth, a "does the pump keep up" probe, tests that model a queue nothing
  fills any more. A check that models a mechanism the code no longer has is
  worse than no check, because it keeps agreeing.

- **Read the build's warnings; grep for `warning:`, not just `error`.** Three
  player-visible bugs in one afternoon came out of a single mechanical rename
  that turned locals into globals of the same name — one producing
  `g_tex = g_tex;`, which left the game drawing nothing, and one a shadowed
  `int grabbed = 1;`, which ate the first mouse click of every level. The
  compiler named both, on the exact line, with `-Wshadow`. The build output was
  being grepped for `error`. **Keep the build at zero warnings** so a new one
  is visible at all, and turn on `-Wshadow` and `-Wunused` before you start:
  a rename is the commonest large edit in this work and shadowing is its
  commonest failure.

## 2. Reading the original

- **A transcription tells you what a routine DOES, never that it RUNS.** A
  dispatch on a keyboard byte was read correctly, transcribed correctly, given
  unit tests that drove it directly and passed — and the keys did nothing in
  the real game, because the frame loop cleared that byte three instructions
  before the only caller read it. A sibling routine reading the SAME byte
  worked, because it is called from inside the keyboard interrupt, a few
  instructions after the store.

  So before wiring a transcribed routine to anything a player can press,
  **find its caller and ask what the state looks like at that moment**. A test
  that calls your function proves the arithmetic and is silent about
  reachability. Dead code in the original is worth transcribing and worth
  leaving unwired, with the evidence in the comment — the next reader will
  find the same instructions and have the same idea.

- **Searching for the opcodes you thought of finds the opcodes you thought
  of.** Asked whether anything ever wrote that byte, I scanned for three store
  forms, found only stores of zero, and concluded it was never set. The form I
  had not thought of — `mov [mem], ah` — is the one that sets it. The
  conclusion happened to be right and the reason was wrong, which is worse
  than being wrong outright, because it gets written down as settled.
  **Search for the ADDRESS and decode what surrounds each hit**; that finds
  every form, including the ones through a register or a segment override.

- **When an instrument disagrees with an established fact, suspect the
  instrument first.** Reading an *image* offset in a *file* forgets the EXE
  header in front of it; the resulting garbage looks exactly like a discovery.
  Confirm against the loaded image before rewriting a doc.

## 3. Probes and controls

- **A check at one value of a parameter says nothing about the parameter.**
  PC Lemmings' menu draws the difficulty name from
  `RATING_BASE + rating * RATING_STEP`. The four sprites are stored
  *backwards*, so that is right for exactly one of the four values it takes —
  and only rating 0 was reachable, because the control that changes it looked
  inert. **At `rating == 0` the sign of the step does not matter.** The
  comparison passed at 99.4%, repeatedly, and was structurally incapable of
  catching the one thing that was wrong. If a routine takes a parameter, reach
  more than one value before calling it verified; if you cannot reach the
  others, record that where the score is reported, not in a comment beside the
  code.

- **"Not delivered" and "delivered, no effect" are different findings.** A key
  sweep concluded that a menu control answered to nothing, having "tried
  twenty-five keys". Four of them were rejected by the input layer — the
  control socket resolves names with `pygame.key.key_code`, which names
  punctuation by the character, so `"minus"` is not a key name and `-` is —
  and the sweep printed `error: unknown key name` in the same column as a real
  measurement. Two keys that *do* work were never in the list, though the
  prose named them as ruled out. **Make the probe fail loudly on input it
  could not send**, and treat a negative result as evidence only if a positive
  control fired in the same run.

- **A null result measured from the boundary is not a null result.** The same
  sweep watched the control's own pixels with the value already at its
  minimum, where the "decrease" key is *supposed* to do nothing. A correct key
  is indistinguishable from a dead one there. Watch the variable rather than
  the redraw — one byte settles what a pixel box cannot — and test each
  direction from somewhere it can actually move.

- **A negative search proves nothing without a positive control.** "I searched
  every data file and the artwork is not there" is only evidence if the same
  search finds something you know *is* there. Run both in the same breath and
  report both numbers — 0 matches against 298 for a known-stored control is an
  argument; 0 matches alone is a search that might simply be broken.

- **A planted fault that was never planted proves nothing.** The usual control
  here is "break it and check the test fails". Twice that control lied: once a
  `sed` did not match because of trailing whitespace, so the build was
  unchanged and the test passing read as a test too weak to catch the bug;
  once a `git stash` reverted the fix AND the new warning together, so nothing
  could have fired and silence read as "the bug was not real". **Assert that
  the edit landed** — a replacement count, a grep for the new text — before
  believing what the rebuilt binary says.

- **Check the baseline before diagnosing a failure.** If a comparison fails
  after a change, rebuild at the previous commit and run the *same* check. Half
  the time the divergence was already there and belongs to someone else.

## 4. The reference and the instrument

- **A "known gap" you argued away is the most expensive kind.** Writing a gap
  down is not the same as bounding it, and an argument for why it cannot
  matter is exactly the thing to distrust. This emulator listed "reads of
  planar memory return flat memory" as a gap and dismissed it because the
  game's blitter appeared to discard the value it read. It did not: two
  instructions later that value became the Graphics Controller's bit mask, so
  the read *was* the game's "do not overwrite" test. The result had the right
  shape and the wrong colours, looked plausible on screen, and was attributed
  to the reimplementation for several rounds while hypotheses about the port
  were tested and rejected one after another. **When a difference survives
  every hypothesis about the thing you are checking, start doubting the thing
  you are checking it against.**

- **Do not compare against DOSBox, or propose it, unless the user asks.**

- **Check the reference against a second reference before believing a score.**
  A comparison that lands near its own noise floor is more often a broken
  instrument than a broken result. PC Lemmings' level scored 59.59% against
  DOSBox and 81% against our own emulator; the gap was not the port at all but
  a **6-bit DAC expanded the wrong way** — `v * 255 / 63` instead of the
  hardware's bit replication `(v << 2) | (v >> 4)`. They agree at 0 and 63 and
  differ by one in the middle, so every mid-tone pixel compared as different.
  Correcting it moved the same comparison to 79.15% and made the two
  references agree with each other, which is what finally showed the residual
  difference was real.

- **Know your noise floor.** Two unrelated renderings of the same level agreed
  on ~58% of pixels simply because a few colours dominate. A score is only
  evidence to the extent it sits above that, so measure the floor — compare
  something deliberately wrong — before reading anything into a percentage.

- **A simulation that disagrees with reality by an order of magnitude is a bug
  in the simulation.** Not a finding about the original. Sanity-check it
  against a case you already know before believing what it says about one you
  do not.

- **Calibrating against the port measures the port.** See `verifying.md`,
  *Timing*.

## 5. Captures

- **A stale output file reads as a successful run.** Delete the target before a
  capture, and check the exit status — a crashed run leaves yesterday's file
  sitting there looking plausible. **Engineer against this rather than
  remembering it**: the tool that compares should regenerate what it compares,
  with no flag to skip. One port wrote that warning down twice and still lost
  three measurements to it — plates that "matched 18%" and in fact matched 93%,
  and a 100% proof that read 83.65% because the capture predated the fix.

- **A blank capture scores as a perfect match, and a *faded* one is worse.**
  Comparing a reimplementation against a capture taken before the screen was
  drawn compares two empty images and reports 100%. The version that actually
  bit: a screen caught **mid palette-fade** has a perfectly varied set of
  pixel indices and a palette in which every entry is black, so a guard that
  checks index diversity passes it, every pixel still renders as black, the
  port's empty margin matches it exactly, and the run prints EXACT MATCH.
  Judge a capture on its **rendered colours**, not its indices, and refuse one
  that is nearly all a single colour. Then take the capture on a cue — poll
  until the picture is actually bright, and keep the **brightest** sample
  rather than the last, because a fade at the end of a level will otherwise
  hand you black just as the timeout expires.

- **Judge a capture against what it should look like, not against a proxy.**
  "Wait until the screen is bright" sounds like the guest's own cue and is
  not: a palette fade passes through intermediate tables whose peak component
  is high while the hues are badly wrong, so "keep the brightest sample"
  happily kept a level drawn in red, green and magenta. The cue that works is
  the real thing — score each sample's palette against the palette the level's
  own data file says it should have, and keep the closest. And check the
  selection actually survives: a harness that picks the best sample and then
  writes the file again afterwards throws its own choice away, which is a bug
  that looks exactly like a bad capture.

- **A frame count is not a guest state.** "Snapshot at display frame 900"
  worked in a window and never fired headless, because the display loop ran at
  a different rate and the guest's own page flips did not care. A frame number
  is a wall clock in disguise; capture on the guest's cue — a socket `snap`
  once `status` shows the mode you wanted, or a breakpoint — and it happens on
  every machine.

- **Know your file formats.** `--shot` writing BMP while named `.png` wastes a
  cycle; so does assuming a scan code is decimal when it is parsed as hex.

- **A byte-identical output can be a dead window.** After a refactor that
  moved the display loop, the check used to justify it was a frame sink: the
  port writes each composed frame to a file, and the files were byte-identical
  to the previous build's. They were, and the game drew nothing — the sink
  writes the composed BUFFER and never touches the texture the window shows.
  Composition and presentation are two stages, and a harness that captures the
  first cannot see the second fail.

  When a change touches the display path the check has to end **at the
  screen**: run the real binary and look. And make the silent path loud — the
  upload returned early on a null handle and said nothing, which is why a
  completely dead window looked exactly like a quiet frame.

## 6. Residuals and where to start a check

- **Map a residual before explaining it.** "The rest is animation" is a guess,
  and counting the difference *by band* rather than in total is what disproves
  it. One port wrote off 10,740 differing pixels that way; bucketing them by
  16-row band showed every band carrying a few at one screen edge — a
  background drawn 640 pixels wide where the original drew 632. That single
  fix took another screen to pixel-exact. **Check whether the residual is
  static**, too: if it does not move between two captures, it is not animation,
  whatever it looks like.

- **`--verify` from a cold start measures the loader.** Comparing every native
  against the original from the program's entry point spends its first minutes
  checking one-byte config reads thousands of times and never reaches the
  screen anyone wanted checked. Reach the state plainly, capture it, and verify
  from the capture.
