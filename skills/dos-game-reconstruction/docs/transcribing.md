# Transcribing: the goal, the rule, and where the rule stops

Referenced from `SKILL.md`, *16-bit: the rules* and *16-bit: the loop*.

The method: **two artefacts that check each other.** An emulator running the
original binary is the *reference* — it defines what "correct" means. The C
port is the *deliverable*. Neither is trusted alone, and nothing is finished
because it looks right on screen.

A blitter can be wrong in ways that still draw something plausible. A routine
is done when the original has been run against it and the two agreed.

## The standing goal: transcribe everything discoverable, then ask

*This is the goal for a 16-bit real-mode game, and for any stage of any
project that is transcribing. It is not the goal while hosting a 32-bit game's
own code: there the work is the IO layer, and "done" is defined in
`hosting-32bit.md`.*

**The default mode of work is autonomous bulk transcription.** Before involving
the user in anything, port every routine the code map can reach on its own.
That is the goal, and it is not finished until the coverage tool says so.

Work it as a loop, and do not stop early:

1. Re-run the code map and the coverage tool. **Derive the remaining list every
   pass** — never work from a list remembered from earlier, because it goes
   stale the moment a newly transcribed routine reveals a call to something
   unmapped.
2. Take the next untranscribed routine. Disassemble it, transcribe it, wire it
   into the verifier's dispatch.
3. Verify it against the original if any reachable state calls it. If none
   does, say so in `STATUS.md` rather than counting it as done.
4. Repeat from 1.

The loop ends when the tool reports every reachable routine transcribed — not
when the interesting ones are done, not when the count stops moving easily, and
not at a natural-looking stopping point.

**Do not stop to ask permission to continue.** These are all failure modes:

- "I've transcribed 40 routines, shall I keep going?"
- stopping to summarise progress and waiting for a reply
- doing the easy routines and reporting the hard ones as a question
- treating a long task as a reason to check in rather than a reason to continue
- declaring the port done when what is done is the transcription — those are
  different claims, and the second is worth far less than the first

If you find yourself writing a progress report with no question in it, keep
working instead.

**Driving it with a Ralph loop.** This pattern suits the `ralph-loop` plugin:
set a completion promise the coverage tool can settle, so the loop feeds the
same prompt back until the work is genuinely finished. The promise must be
**true**, and a promise about transcription must not be worded so that
verification appears finished too. Never emit a false completion to escape a
loop that feels long — a run that stops at 90% and says it stopped is worth
more than one that claims 100%.

**When to involve the user** — these are the real reasons, and they are narrow:

- behaviour the emulator cannot settle, where the original is genuinely
  ambiguous and a guess would be invented rather than observed
- a **scope** decision: whether a screen should be ported at all, rather than
  how
- anything outward-facing or hard to reverse — publishing, force-pushing,
  deleting captures
- the discoverable set is exhausted and what remains needs a human to reach
  (an input sequence nothing automated can drive, a state behind a name entry)

Everything else — a routine that is tedious, a routine that is long, a routine
whose purpose is unclear until it is read — is the work, not a blocker.

## Transcribe. Do not implement.

**This is the single rule the rest of the method exists to serve, and breaking
it is what has cost the most time on every port so far.** The failure is never
that the code does not work. It is that it works, looks reasonable, passes
every comparison anyone thought to run, and is *not what the program does* -
and the difference surfaces months later as a player-visible bug nobody can
trace.

The temptation has a specific shape. You know how DOS games of the era work.
You know there is a BIOS key buffer at 0040:001E, that INT 33h reports mouse
buttons in BX, that a screen loop polls and returns what was chosen. That
knowledge is *usually right about the era and wrong about this program*, and it
produces code confident enough that nobody goes and reads the routine.

Three from one session, all in one subsystem:

- **A key queue.** The port drained host events into a ring, with a careful
  paragraph explaining that the original "polls a BIOS buffer once a pass, so a
  press between two polls is held rather than lost". The original does not
  touch the BIOS buffer. Its INT 9 handler keeps an 83-byte table, one entry
  per scancode, and the poll SCANS that table - with an auto-repeat countdown
  in the low seven bits of each entry, firing on the first look and then not
  again for twenty polls. The invented ring repeated at the host's rate instead
  of the game's. The comment was honest, detailed, and describing a program
  that does not exist.

- **Four readers of one byte.** Each screen got the button handling it needed,
  written where it was needed: one with its own latched state, one with its own
  pump, one taking a callback, one reading the shared byte. The original has
  ONE byte, `ds:0x14`, and every screen polls it. The four independent event
  pumps meant three of them swallowed key releases without telling the
  keyboard handler - so a held-key bit stayed set for ever, and Escape ending a
  level left Escape pressed into the next one, which ended instantly. A player
  found it. No comparison here could: they all compare pictures.

- **A shape the original does not have.** `menu_show_until_dismissed(screen)
  -> what was chosen` is a perfectly sensible function and the original has
  nothing like it. What it has is a routine that fades a palette up, polls two
  words, fades down, and JUMPS to whichever screen the answer names. Written as
  a returning function with a callback and a click id, the caller could not
  tell Escape from a click and every briefing played the level.

And from earlier ports: a sprite index computed as `base + n * step` because
that is how tables work (the store is backwards, and only one of the four
values was reachable, so the check passed); a compositing rule fitted from four
plausible candidates, narrowed convincingly, and not in the family the real
rule belonged to.

**The rule:**

> If the original has a routine for it, go and read that routine. Do not write
> what you believe it does, however confident the belief and however well the
> result matches.

**The one exception is IO, and it is narrow.** The card, the PIT, the DAC, the
disk, the mouse driver, the key matrix - those have no counterpart on a modern
machine and must be replaced rather than transcribed. Everything else is
transcription, including things that *feel* like IO:

- a palette is not the card. The original keeps its slots in its own data
  segment and pushes one at the DAC; only the push is the hardware's.
- a keyboard handler is not the hardware. What port 0x60 produced is; the
  table the ISR builds out of it, and everything that reads that table, is the
  game.
- a loop that waits for a button is not the window. The wait is the game's; the
  event queue behind the button is the host's.

The test is mechanical: **the file that talks to the host must contain no
routine the binary has an address for.** Grep it for the platform's API after
moving anything, and grep the game file for the platform's API too - it must
have none. When something has a sequence in it, it belongs with the game
however much hardware it touches; split the hardware's share out as a primitive
the transcription calls, and name in that primitive's comment the address of
the thing it stands in for.

**Transcribe the VISIBLE behaviour, not the hardware mechanism.** This is
where the rule stops, and it stops earlier than "transcribe everything"
suggests. What you owe is the pixels, the samples and the state the program
produces - not the sequence of port writes it produced them with.

A blit is the clearest case. The original programs a map mask, a bit mask, a
set/reset value and a write function, then stores one byte and lets the card
spread it across four planes through the latches. A port has no card. Writing
an emulated Graphics Controller so the same `stosb` can go through it would be
modelling the MECHANISM, and it buys nothing: the observable result is which
pixels changed and to what. Work out what the registers MEAN - "this pass
writes plane 2 wherever the mask bit is set, OR-ed with what is there" - and
write that.

The same applies to any hardware idiom used for speed. If the latches are set
up to copy one byte to four planes at once, as Wolfenstein's do, the
transcription is four copies - not a latch model that makes one copy look like
four. If a routine unrolls a loop sixteen times because the 286 had no cache,
write the loop. If it self-modifies an immediate to avoid a branch, write the
branch.

**But the mechanism still decides where the boundary falls, so read it before
you decide it does not matter.** Two things routinely hide inside "just how the
card works" and are not:

- **How many passes there are, and in what order.** A four-pass plane loop that
  re-reads the destination each pass is not the same as one pass that computes
  everything at once - it is only the same when the passes happen not to
  interact, and knowing that requires reading them. Getting this wrong produces
  code that is right on the data you tested and wrong on data you did not.
- **What a register is computed FROM.** A bit mask derived from a read of the
  destination is a data dependency, not a configuration step. Flatten it into a
  constant and the routine still works on most inputs.

So: model the mechanism when it changes what is produced, and skip it when it
only changes how. The test is whether you can state the rule in terms of
inputs and outputs - "this pixel becomes that value" - without naming a
register. If you can, write that. If you cannot yet, you have not finished
reading.

**How the drift actually happens**, because it is never a decision:

1. A routine is needed and reading it would take an hour.
2. Something plausible is written, and it works.
3. A comment is added explaining the reasoning - which makes it look *more*
   researched, not less.
4. Nobody reads the original, because the comment says what it does.

Step 3 is the dangerous one. A confidently-worded comment on invented code is
worse than no comment, because it stops the next reader going to look.
`sub_1558` with no explanation gets read; "the original polls a BIOS buffer" does
not.

**When you catch yourself implementing**, the tells are:

- the comment explains a MECHANISM rather than citing an address
- it says "the original probably", "this is how DOS games", "so that a press is
  not lost"
- the function's shape is a convenience the caller wanted
- you are reasoning about what would be sensible rather than about what is at
  an offset

Any of those means stop and read the routine. It is nearly always faster than
the rounds of measurement that follow a wrong implementation - and there is
usually no measurement that would have caught it at all.

## A BIOS or DOS call the port cannot answer is stubbed, never dropped

The `int NN` is one instruction, so a transcription that has nothing to say about
it can simply not write a line - and then nothing marks the gap. The routine
around it still reads as a complete transcription, every other instruction is
there, and the comment above it is true.

`mouse_move_to` is the shape. The original quarters its two arguments, files
them at DGROUP 0x4740 and 0x4742, calls INT 33h function 4 to warp the driver's
pointer, and answers 1. The port had the two stores and the 1 and no call, so
the pointer never moved; the routine was verified, because a one-call
comparison of DGROUP and the return value cannot see an absent interrupt.

So the call becomes a named primitive in the IO file, taking what the registers
took and answering what they answered, even when the answer is nothing:
`io_bios_font_ptr` returns `{es, bp}` of zero because fonts are not
reconstructed here, and the assignment the original makes out of ES:BP is
written out as it stands. That leaves the deviation visible in three places -
the primitive's comment, the verifier's `deviation=`, and STATUS.md - instead
of nowhere.

Auditing for the ones already dropped is mechanical: disassemble each
transcribed routine from its entry to its first `ret`, and for every `int` in
that window ask whether the port's body has anything at that point. Take the
extent seriously, or the scan reads into the *next* routine and flags eight
where one is real. Of the eight this found, four were that; three factor the
call through another transcribed routine, which the scan cannot see; one was
genuinely gone.

## Structured C, and transcribing by default

**Transcribe as structured C that reads as a game.**
Not transliterated register-shuffling. Where a routine genuinely cannot be
written honestly as structured C, write it literally and say why.

**Default to transcribing.** If a routine does something the original does, go
and find it and read it, rather than writing a version that behaves the same.
The two are not equivalent: a behavioural match is only as good as the states
you happened to compare, and this port has repeatedly shipped a plausible
routine that agreed with every capture and was still wrong — a compositing rule
fitted to four screens, a sprite index whose sign only mattered at values
nothing could reach, an object placement sixteen pixels out that no comparison
covered. Writing your own is right for **IO and nothing else**.

The practical test when you are about to write a helper: *does the original
have to do this too?* If yes, it has a routine for it — find the routine. If it
is only necessary because you are on a modern machine with a window and a
filesystem, it is the port's, and it goes in the port's file.

## Composing a screen from measured geometry loses the call graph

It is the tempting shortcut and it works: fit every position and size against captures
until the screen matches, and you get a pixel-exact reconstruction. What you do
not get is a single entry point. The PC Lemmings port built its menu that way,
reached 100.00%, and left **184 of 211 call targets never reached** — because
nothing in that process ever followed the original's control flow. A
transcription hands you its callees; a fitted spec hands you a picture.

The cheap way back: **find the routine everything funnels through — a blitter,
a text drawer, a sound call — and record the return address at its entry.** A
`call` pushes it; a far `lcall` pushes `CS:IP`, so `[SP]` and `[SP+2]` name the
caller. One hook, and a list of rectangles becomes a call graph. In this port
it produced twelve call sites at once, one of them a routine that had been
marked *"address unknown"* after both a pixel search and a geometry fit had
failed to find it.

**And a spare parameter buys a perfect score while hiding a wrong model.** That
same port drew two animated sprites whose frame it had concluded was
independent of the scroll — a fit over four captures had found no consistent
relation. Reading the routine gave `frame = (scroll >> 2) & 15` in six
instructions. The fit never had the information: a capture pins the scroll only
modulo 16 and the relation needs it modulo 64, and *underdetermined was read as
independent*.

The tell was there to be seen and was not: the port scored **0 differing at
every rating** with **two free parameters where the original has one**. Forced
to one, it scored 66–120 until the missing constant turned up — the scroll
variable's initial value, four, in the routine's own set-up.

So when a screen matches perfectly, **count the parameters**. If the port has
more knobs than the original has variables, the score is telling you about the
knobs.
