# 32-bit protected-mode games: host the original code, rewrite only the IO

Referenced from `SKILL.md`, *32-bit: host the original code*.

A game compiled for a DOS extender is **32-bit flat-model x86, and the host is
an x86 too.** Its pointers are linear addresses and its routines are ordinary
compiler output. Mapped into a 32-bit process at the addresses its loader
would have given it, it *is* a program for this CPU. What it cannot do on a
modern system is what it did through `int 21h`, `int 31h`, the BIOS, the VGA
registers, the timer, the interrupt controller, the keyboard controller and
the sound card. **That boundary is the whole of what gets written**, and the
result is a *hybrid native runner*: the original's own code, with a C program
as its machine.

This is a different deliverable from a transcription, and the difference has
to stay visible:

- **Nothing of the game's logic is rewritten at this stage**, so nothing of it
  can be transcribed wrongly - and nothing about it is understood either. A
  runner that plays the whole game proves the IO layer and says nothing about
  what any routine does.
- **No routine in the runner is a transcription of one in the binary.** If a
  piece of the original is replaced - a 16-bit sound driver that a native
  build cannot execute - it is replaced as IO, from its observable surface,
  and checked against the real one call by call.
- **Reconstructing the 32-bit code in C may come later** in a project, in its
  own directory beside the runner. **Byte-matching reconstruction has been run
  on one Watcom game** (`SKILL.md`, *The byte-match loop*;
  `docs/byte-matching.md`). On 2026-12-01 Worms had 793 of 836
  game functions byte-matched (94.9 %; 171,260 of 237,096 bytes, 72.2 %), 29
  reconstructed and not matched, and 14 not reconstructed (hand-written
  assembly, inferred). Some of the 793 count only through a jump's offset, a
  placeholder or forms its user approved, and are listed apart. No reconstructed C is part of either
  machine, and **no reconstructed function has been run against the original**:
  a match shows bytes, and behaviour in what does not match is a reading. No
  other method has been run here. The 16-bit files of this skill were earned on
  16-bit games; do not assume they transfer, and do not invent a procedure and
  write it down as if it had been used. When a project proves more, it goes
  into this skill afterwards.

## What "done" means here

Not a coverage figure. The claims a hosting project can make, weakest first,
each needing its own evidence:

1. the game loads and reaches its first screen
2. each screen and mode reached, with scripted input, in **both** builds
3. every service the game asked for in those runs was answered - the
   runner's report of unanswered services is empty, or each entry is a
   written-down decision (a film player it will not start, a network it does
   not have)
4. what it draws and plays agrees with an independent machine at deterministic
   points
5. a person has played it: a real window, a real keyboard and mouse, the
   sound heard

`STATUS.md` says which of these holds for which part of the game. "Reaches a
match headless" and "has been played" are different lines.

## Use the C runner, and know where it stops

**For a 32-bit DOS/4GW game, start in the C runner, not in the Python
emulator.** It lives in `dos_emulator/src/runner` and a game project supplies only
a description of itself - paths, environment, the card, hooks for anything
peculiar - and builds two binaries from it (`src/runner/README.md` there has the
interface and the build). Starting in Python and porting each service to C
afterwards is how the first two projects were done, and it meant every
service was written twice before the game ran at speed once.

**Call the game project's directory for it `hybrid/`**, because what it builds
is a hybrid: the original's code on this program's machine. It holds `game.c`,
the makefile and a README. `runner` is the name of the shared code in
`dos_emulator`.

What the C runner is, exactly, so that nothing is asked of it that it does not
do:

- it loads **`LE` executables** and answers the **DOS/4GW** contract. Not
  other extenders' formats
- it runs **32-bit games on x86 Linux**. The native build is a 32-bit process
  using `modify_ldt`, `memfd_create` and signals; nothing about it is portable
- it does **not** run a 16-bit real-mode program as a whole machine. Its
  16-bit core exists only to run real-mode code a 32-bit game *calls* - a
  sound driver - and only in the Unicorn build. **A 16-bit game stays with the
  Python emulator and the 16-bit method**
- its hardware is what two games needed: VGA mode 13h, chained and unchained;
  a Sound Blaster's 8-bit DMA output; MSCDEX with CD audio; an INT 33h mouse.
  No text mode, no 16-colour planar modes, no OPL, no 16-bit samples, no
  joystick. The upstream `STATUS.md` has the current list, and it separates
  *exercised* from *present*
- it has no single-step debugger: a breakpoint prints and the game runs on.
  The Python emulator's control socket can stop, step and look around - it
  was built on the 16-bit machine, so try a verb on a flat one before
  depending on it

**The Python emulator's `FlatMachine` is still wanted**, for a different job:
it is the second machine (see *What checks the runner* below), and it keeps
the guest's writes in memory always, where the runner writes real files
unless `<PREFIX>_READONLY` is set.

## Two builds, in this order

The same IO layer, linked against two CPUs. They are not alternatives; each
does something the other cannot.

1. **The Unicorn build** - the game's code under a CPU emulator, over the
   same memory at the same addresses. Slow, and **the debuggable one**: an
   address breakpoint that prints the registers and stack, a write watch on a
   range, a memory dump taken the first time an address is reached, a ring of
   the last basic blocks printed with any fault. It also carries a 16-bit core,
   so a real-mode driver the game loads actually runs. **Bring a new game up
   here.**
2. **The native build** - the host CPU executes the game. `int`, `in`, `out`,
   `cli`, `sti` and `hlt` are privileged at ring 3 and fault; the fault
   handler decodes the instruction, serves it from the same IO layer and
   resumes after it. Hardware interrupts are signals on the game's thread.
   This is the deliverable, and it is where timing, sound and feel are
   judged. It has **no breakpoints, no watch and no block trace**: when it
   faults it prints the registers, the stack and the last interrupts
   delivered, and anything deeper is reproduced under the Unicorn build.

**A fault in the native build that the Unicorn build does not reproduce is a
finding about the native backend**, not about the game: the interrupt-flag
model, a delivery into the wrong context, an instruction form the fault
decoder does not know. Those are fixed upstream.

## Discovering what the game asks for

The loop that replaces "transcribe the next routine":

1. **Run it.** The runner answers what it knows and **reports what it does
   not**: an `[unhandled]` line naming the interrupt and function, or the
   port, with the registers and the top of the stack, once per distinct
   request. The same requests are counted and listed again in the report
   every run ends with, under *unanswered services*. A developer switch
   (`<PREFIX>_STRICT=1`) stops the run at the first one instead, which is the
   right mode while bringing a game up.
2. **Find who asked.** The runner's `tools/trapmap.py log` puts each reported
   address in
   its routine and turns the stack words into a backtrace - every word that
   has a `call` just before it. Compiled 32-bit code keeps no frame chain, so
   a stale return address can appear among the live ones; read the list as
   candidates.
3. **Read that routine** in the disassembly, far enough to know what it
   expects back: which registers it reads afterwards, whether it tests carry,
   what it does on failure. **This is the one place the method's rule about
   reading applies in full** - a service answered from what the interrupt
   list says it *should* return, without reading what this caller does with
   the answer, is the same mistake as implementing a routine from its
   observed behaviour.
4. **Answer it, in the right place.** Something any DOS/4GW game could ask -
   an INT 21h function, a DPMI call, a DSP command, a VGA register - goes
   upstream into the runner. Something that is this game's alone goes in the
   project, behind one of the runner's hooks. The comment on the answer names
   the interrupt and function or the port.
5. **Run again, to the next one.**

Rules that keep the loop honest:

- **Answer what has been asked, and nothing else.** A service implemented
  because it is in the DPMI specification, with no caller, is untested code
  that reads as a feature. Both first projects kept to this, and the list of
  what a game asks is short: Worms uses seven DPMI functions.
- **A quiet wrong answer is worse than a loud missing one.** Unanswered must
  never mean "returned with the registers unchanged and carry as the caller
  left it" - that reads as success. The runner fails the call *and* reports
  it. When adding a service, keep that property for the functions of it you
  did not write.
- **A refusal is an answer, and is still listed.** A game that tries to start
  another program is told the file was not found, carries on, and the attempt
  stays in the unanswered list so that the decision is visible in every log.
- **The report's census is evidence.** Which interrupts, which INT 21h
  functions, which DPMI functions, which ports were read, how many times - a
  run prints all of it. Two machines that disagree about the *counts* at the
  same point in the game disagree about something real.
- **The runner's `tools/codemap.py --ints`** lists the static `int` sites with the `AX`
  loaded before each. It is a preview of the list, not a substitute: compiled
  runtimes reach most interrupts through one `int386`-style table, which the
  static map sees as a single site.

## Real-mode code inside a 32-bit game

A sound library that loads a 16-bit driver into DOS memory and calls it
through DPMI's simulated interrupt is the commonest case. The order that
worked:

1. **Run the real driver first**, in the Unicorn build, on its 16-bit core.
   It will program the emulated card through the same ports as everything
   else. This finds out whether the *card* is modelled well enough - a driver
   is a far stricter test of a Sound Blaster model than a game's own mixer.
2. **Map the driver's surface** from its disassembly and a trace of every
   call (`<PREFIX>_RMTRACE` prints the registers in and out): the functions,
   what each returns, and **what it writes into memory the 32-bit side reads
   directly**. The library does not only call its driver; it reads the
   driver's data block.
3. **Write the stand-in as IO**, in the game project, behind the runner's
   real-mode-interrupt hook. The native build has no 16-bit core and cannot
   do without it.
4. **Check it against the real driver per call**: with both present in the
   Unicorn build, run the real one on the real block and the stand-in on a
   copy with the same registers, and compare every register and every byte
   after each call. That is the per-routine differential method of
   `verifying.md`, applied to the one thing that was replaced.

## Reaching a state: Lua, not the wall clock

The runner embeds Lua. A script file, or a shell on a Unix socket, can wait,
move and click the mouse, press keys, take a screenshot, read a pixel, and
read and write guest memory - in both builds, with a window or without
(`src/runner/README.md` has the calls).

- **Wait on what the game does, not on how long it usually takes.** The
  runner records every file the game opens; `wait_open("back1", 90)` returns
  when the game opens a file with that in its name. A loading screen is then
  waited for by the file it loads, and a script survives a slower host.
  Screens that open nothing get fixed waits, and those are the ones that
  break.
- **Wait on memory or a pixel for the rest**: `wait_until(function() ... end)`
  polls any condition.
- **A script yields or is stopped.** Lua runs on the runner's main loop. Under
  the Unicorn build the game stands still while Lua runs; under the native
  build it runs on beside it, so two reads of guest memory can straddle a
  frame. A chunk that runs two seconds without waiting is ended with an
  error, and the game carries on.
- **Keep the scripts in the game project**, with the coordinates explained.
  "Click at (252, 414)" is a fact about one game's menu.
- **Use the shell to find the next step** - look at a screenshot, try a click,
  read a variable - and move what worked into the script.
- There are no breakpoints from Lua.

## What checks the runner

**A runner cannot be its own reference**, and the two builds share the whole
IO layer, so their agreeing proves only that the two CPUs execute the game the
same way. What is independent, and of what:

- **The Python `FlatMachine`** runs the same executable under a separately
  written machine: its own loader, its own DOS and DPMI code, its own VGA and
  sound card, a different host for the CPU. Agreement with it at a
  deterministic point - a frame, a memory range dumped when an address is
  first reached, the service census - is real evidence about the loader, the
  CPU boundary and the hardware models. It is **weaker evidence about a
  service both got from one reading of one document**: the C models were
  ported from the Python ones, and a misunderstanding of a DSP command can be
  in both.
- **The original's own code is a check on the IO layer.** A game that
  calibrates a delay loop, tests its sound card's interrupt, verifies its CD
  or times its own frames will notice a machine that is wrong, and usually
  says so by exiting. Read its exit code and its messages; a sound-card test
  that takes eight attempts is a finding.
- **A replaced piece is checked against the piece it replaces**, per call, as
  above (*Real-mode code inside a 32-bit game*).

**When the C runner and the Python machine answer one service differently,
that is a bug in one of them**, and which one is settled by the caller's code,
or the hardware's documentation - not by which was written
first. Fix it upstream in the one that is wrong; a game project that works
around a divergence locally has hidden a bug from the next game.

**Keep the reference run cheap enough to use.** The Python machine is slow -
single-digit frames a second while a game writes planar video memory - so
script it to the point of interest, skip intros with keys, and compare there,
rather than expecting it to keep pace.

## Tracing a fault to its routine

Every report the runner prints carries addresses: `[break]`, `[watch]`,
`[dump]`, `[cpu]` (a fault), `[unhandled]`. All addresses are **linear
addresses after loading** - LE base plus the load delta - and the same in the
Python machine, the C runner, the flat image and the disassembly. Keep it that
way; a project with two address spaces spends its time converting.

```sh
T=../dos_emulator/src/runner/tools                                # the pinned checkout
python3 $T/codemap.py --exe GAME.EXE --json out/codemap.json      # once
MYGAME_BREAK=0x13adca ./mygame > out/the.log                      # Unicorn build
python3 $T/trapmap.py --exe GAME.EXE --map out/codemap.json \
        --names names.json log out/the.log
```

- Reproduce under the **Unicorn** build, where the block trace and the watch
  exist. The native build's fault report is enough to find the routine and
  rarely enough to find the cause.
- **Interrupt handlers are installed by address and never called**, so a
  recursive-descent map folds each into whatever routine precedes it. Name
  them as handlers in the project's names file and the map splits them out.
- **The native build can count every trap by instruction**
  (`<PREFIX>_SITES=file`), and `trapmap.py sites` groups the counts by
  routine. That table is the profile of the native build: two routines - the
  runtime's `cli; ret` and `sti; ret` - were eleven million signals a minute
  in one game, and nothing else came close.
- The names file is the project's reading of the binary. A guess says it is a
  guess.

## Comparing frames, and what makes two right frames differ

The three-image comparison of `comparing-pictures.md` applies unchanged.
What is particular to a hosted game:

- **Compare at a deterministic point, never at a time.** Two machines of very
  different speed are at different frames at the same second. Capture when
  an address is reached, when a file has been opened, or when a variable has
  a value.
- **Two captures of one screen can both be right and differ.** A game that
  picks a theme, a landscape or scenery at random differs between two runs of
  the *same* machine. Measure that first - same machine, same script, twice -
  and compare only what is stable. In Worms the bottom panel of team select
  was identical between machines while 11,000 pixels of scenery above it
  differed between two runs of one.
- **The palette is part of the picture.** Four palette entries of an
  otherwise fixed panel belonged to the randomly chosen theme. A difference
  confined to a few indices is a palette load, not a blitter.
- **An animation caught in two phases is not a difference.** A flashing
  button was the whole of a 1,931-pixel disagreement between two builds.
  Look at the difference image before counting.
- **The frame's height is the CRTC's.** Mode 13h scans 400 lines and doubles
  each; a game that writes 0 to the maximum-scan-line register is showing 320
  by 400. A composer fixed at 200 rows shows the top half, and it looks like
  a cropped picture rather than a bug.
- **Compare indices where you can.** A rendered RGB comparison cannot see two
  palette entries holding one colour, and a 6-bit DAC value widened two
  different ways (`v << 2 | v >> 4` against `v * 255 / 63`) differs by one in
  every mid-tone.
- **A capture taken through the wrong door can be black.** The Python control
  socket's indexed `screen` verb returned black in Mode X in one project
  where its `snap` did not. A black reference is checked before it is
  believed.
