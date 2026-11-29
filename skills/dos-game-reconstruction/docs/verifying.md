# Verifying a port against the original

Referenced from `SKILL.md`, *16-bit: the order of work*, steps 7 and 8.

## Step 7: verify differentially, per routine

Stop the emulator at a routine's entry, capture the machine, let the
**original** body run to its return, capture again. Run the C on the first
capture and diff: image, video memory, registers, return value.

This needs no determinism to mean anything — it compares the C and the original
on *the same call inside one run*, so the host clock and the game's RNG cannot
make it flaky.

**Compare against what the original *composes*, not only what it displays.**
A screen carries sprites, a cursor, a palette fade, a scroll offset and a
viewport; every one of those is a difference that is not the difference you
are looking for. A game that builds a level, a map or a sheet in memory before
showing it gives you something far better: break at the instruction *after*
the loop that builds it - that is the exact moment it is complete - and dump
the buffer. Then the comparison is two programs' data, with no presentation in
it at all. For PC Lemmings this took the check from "81% of a screen, and here
are nine hypotheses about the rest" to "100.00% of 49,741 terrain pixels", and
it was the same port both times.

## Step 8: lockstep the whole program

Run port and emulator side by side, syncing at one point in the main loop, and
compare video memory byte for byte every frame.

The trap: a sync point in the play loop compares **only** the play loop. Level
intros, results screens, endings and menus have loops of their own and are
compared by *nothing at all*. Add opt-in sync points for each. Bugs live for
months on screens no run can see.

## Coverage is where self-deception lives

Track three different numbers and never conflate them:

- **cited** — a function in the port carries that routine's address
- **transcribed** — the whole routine came across, not just its first half
- **verified** — the original has actually been run against it

A routine transcribed and never wired into the checker looks finished in the
notes and has never executed. Also separate *proven* (ran, did work, agreed)
from *agreed but every call was an early return* — the second is not evidence.

And note that a routine whose **caller** is being sampled is never sampled
itself, so a naive pass reports as unchecked a great many routines it ran
straight past. Chase callers explicitly.

**A check that reports on a run must first establish that the run happened.**
Every behavioural check here decides its verdict by reading what the port
*printed* - "level solved", a stream of sample blocks, a count of frames. None
of those stops being true because the process died four lines later. Two checks
were once green over a port that aborted on **every** level: one printed
"33 of 33 solved" because the solve message really was in the output, and the
other declared the samples identical off a single block against fifty-five,
because it aligns by content and is deliberately happy with different depths.

So make the abort greppable, have every check look at the exit status *and*
that banner, and refuse a verdict rather than scoring what the run managed
before it fell over. Then test the check itself in both directions - it must
pass on a healthy port and give **no verdict** on a deliberately broken one.
Solving and then dying is not solving.

**And notice what the whole suite cannot see.** Screen comparisons compare
pixels, save comparisons compare bytes, sound comparisons compare samples -
none of them looks at *memory*. A buffer overrun that lands on a local which is
written again before it is read will pass all of them indefinitely. A sanitizer
is the only instrument here that can see it, so build one and run it whenever
the frames or the record layouts change.

Two cautions on that. Its undefined-behaviour half is largely **not** a defect
list for this kind of port: the guest's records are packed and reached at odd
offsets by design, so "load of misaligned address" is the model working, and
that noise will bury the few reports that are real - shifts of negative values,
and signed overflow, which is the one a compiler will actually act on. Sift
rather than fix. And a developer build nobody builds cannot fail: check that
the sanitizer target still *compiles* as part of the ordinary test run, or it
will quietly rot until the day you need it.

### A cited address is not a transcribed routine

The gap between the first two is where whole features go missing, and the
usual provenance check cannot see it. A function that carries an address and
implements the first half of the routine passes exactly as one that implements
all of it.

In the Lemmings port this shipped a feature that did nothing: a six-line
function carried the address of a 156-byte level-code entry loop — ten cells,
a key read, backspace, Enter, a return — and the screen it belonged to
transcribed only the set-up half of *its* routine. Both passed the check. A
player reported that typing a code changed nothing on screen.

So **measure depth as well as presence**: for each call target, weigh the span
up to the next one against the size of the function claiming it. A dozen bytes
of original per line of C is the smell. Two cautions:

- It is a smell, not a verdict. A transcribed table is three lines for eighty
  bytes and complete, and a routine split across several port functions needs
  a total rather than the largest claimant.
- **Do not measure citation density.** Counting how many addresses inside a
  routine the port mentions scores *comments*, not code — the failing case
  above cited five addresses while implementing one of them. Check any new
  coverage tool against the commit where the bug was live; if it does not
  flag it there, it does not work.

**Write this into the project's `docs/conventions.md`**, with its own tool named, the
way the other conventions go in. It is the one that decays invisibly: each
omission is a routine someone meant to come back to, and nothing in the build
ever mentions it again.

## Reaching the state

**Reaching the state is the actual skill.** Most of what is wrong in a port is
in code no run ever executed. Getting a
routine to run at all is most of the work. In rough order of preference:

- **Stop on a rule, not a frame.** "Stop the first time execution reaches this
  routine" is reproducible on another machine and after the scratchpad is
  cleared. "Run for 4 seconds and hope" is not.
- **Poke to fast-forward, not to fake.** Clearing the brick count is what the
  play loop already watches for, so the game runs its own level-done path from
  there. The state is the game's own, only sooner.
- **Give the guest a real allocator before believing anything it draws.** A
  DOS memory call that returns the same segment for every request is a
  plausible-looking stub and a disaster: a program that allocates twice gets
  two names for one block and quietly overwrites itself, and the damage shows
  up as *subtly* wrong graphics rather than a crash. PC Lemmings' skill panel
  drew as mottled noise for exactly this reason. Implement the free list, and
  answer "how much memory is there" honestly — a program told the truth about
  a small machine will say so, which is a much better failure than silent
  corruption.
- **Bias the RNG tables.** A 7-in-255 outcome is never reached by playing. Zero
  the cumulative weights up to the wanted entry and it comes out every time —
  and because the poke lives in the snapshot, *both sides see the same table*,
  so the comparison stays as honest as any other.
- **Chain snapshots.** Reach a state in stages and capture each one; a check
  that starts *at* a screen beats one that plays to it for two minutes.
- **Drive input from the guest's own cue.** Wall-clock key scripts miss,
  because emulator speed varies with what the guest is doing — the same script
  reaches a screen on one run and misses on the next. Trigger on a code offset
  ("press F1 when execution reaches the menu's key read"), or on the guest
  having drained the keyboard buffer and come back for more.
- **Or ask the machine, over the control socket.** `--control-socket PATH`
  answers one-line commands while the guest runs: `status` says which video
  mode it is in and where CS:IP is, `key space` presses a key, `snap` asks for
  a capture, `break i+0x1c3f` stops at a routine, and `regs`, `read`, `stack`
  and `disasm` say why. A driver that *looks* before it presses — "is it on
  the title yet?" — reaches the same screen every run, and the same socket is
  how a test reaches a state a snapshot was taken just short of. Subclass
  `Control` in the project to put its routine and variable names on the
  addresses.

## Timing

**Measure the original, in cycles.** Not the port in wall clock — that only
says how fast its own sleeps run — and not by adding up the delay loops, which
misses everything they do not cover. Hook every instruction under the emulator
and sum a real cycle table (the iAPX 86/88 manual's, for 8086). Report the
mnemonics the table could not cost so coverage of the estimate is visible.

**Watch for compensation loops.** A game may spend N empty loops and then take
most of them *back* when it did some real work, so both branches cost the same.
If the port does that work for free in native code, it only ever runs the cheap
branch and comes out far too fast. This is easy to miss and hard to see.

Once the rate is known, pace on an **absolute clock**, not on emulated delays.
A sleep of a fraction of a millisecond is at the mercy of the host scheduler,
which makes the game's speed a property of the machine rather than of the game.
