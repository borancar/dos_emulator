---
name: dos-game-reconstruction
description: Reverse-engineer a DOS game binary and reconstruct it as modern C. Use when porting a DOS executable to C/SDL from its disassembly, building an emulator as a correctness reference, transcribing 16-bit assembly routines, or verifying a port against the original. Also use for a 32-bit protected-mode DOS game (DOS/4GW, an LE executable), which is hosted rather than transcribed - its own code run natively with only DOS, DPMI and the hardware rewritten in C. Covers telling the two kinds apart, EXEPACK recovery, layered emulation, differential per-routine verification, frame lockstep, reaching unreached code, cycle-accurate timing, and for 32-bit games the C runner's Unicorn and native builds, fault-to-routine tracing and Lua scripting.
---

# Reconstructing a DOS game in C

The method: **two artefacts that check each other.** An emulator running the
original binary is the *reference* — it defines what "correct" means. The C
port is the *deliverable*. Neither is trusted alone, and nothing is finished
because it looks right on screen.

A blitter can be wrong in ways that still draw something plausible. A routine
is done when the original has been run against it and the two agreed.

## First: which kind of DOS program is this?

**Settle this before anything else, because the two kinds are worked in
different ways and most of this document is about only one of them.**

- **16-bit real mode** - an `MZ` executable and nothing after it, segments and
  offsets, `int 21h` with pointers in `DS:DX`. Usually 1981 to about 1993.
  **Everything in this document applies as written**, and the deliverable is a
  transcription of the game into C.
- **32-bit protected mode under a DOS extender** - an `MZ` stub followed by a
  linear executable, flat 32-bit pointers, a `DOS4GW.EXE` beside the game or
  bound into it. Usually 1993 onwards. **Go to *32-bit protected-mode games*
  below.** The original code is not transcribed at this stage: it runs as it
  is, natively, and only what it asked of DOS, DPMI and the hardware is
  written. The standing goal, *Transcribe. Do not implement.*, the pointer
  conversion and the per-routine verifier are the 16-bit method and do not
  describe that work.

How to tell, in the order that settles it fastest:

```sh
xxd -s 0x3c -l 4 GAME.EXE         # e_lfanew: where a newer header would be
strings -n 6 GAME.EXE | grep -i -m5 'dos/4g\|watcom\|pmode\|causeway\|phar lap\|go32'
ls | grep -i 'dos4gw\|pmodew\|cwsdpmi'
```

- **The two bytes at `e_lfanew`.** `LE` is a linear executable, and that is
  the format the C runner loads. Nothing sensible there, or an offset past the
  end of the file, is a plain real-mode `MZ`. `NE` is 16-bit protected mode
  (Windows, or DOS/16M) and neither method here covers it. An executable with
  the extender *bound in* may keep its `LE` header behind a second stub, where
  the first `MZ`'s `e_lfanew` does not point; search for `LE\0\0` before
  concluding there is none.
- **The run-time's banner.** `WATCOM C/C++32 Run-Time system` is the commonest
  32-bit answer. A Turbo C, Borland C++ or Microsoft C banner with no `LE` is
  the 16-bit world, and step 3 of *The order of work* takes it from there.
- **The disassembly.** Decode the entry as 16-bit and as 32-bit; only one
  reads as code. `push ebp / mov ebp, esp` prologues by the hundred are a
  32-bit compiler's.

**Other extenders exist, and the C runner does not load them.** PMODE/W's
compressed `PMW1`, `LX`, Phar Lap's `P3`, CauseWay's `3P` and DJGPP's COFF
behind a `go32` stub are all 32-bit flat programs to which the *approach* of
the 32-bit section applies, but the runner's loader reads `LE` and nothing
else, and its DPMI answers are the ones two DOS/4GW games asked for. A game in
another format needs a loader written first - say so rather than assume it
works.

**A 32-bit game can still contain 16-bit code**, and it matters: a sound
library that loads a real-mode driver (Miles' `.DIG` and `.MDI` files, reached
through a simulated interrupt) is 16-bit code inside a 32-bit game. That is
not a reason to treat the game as 16-bit. It is a piece of IO, and the 32-bit
section says what to do with it.

## Set up formatting when the project is created

**Both kinds. Do this without being asked, before the first C file is
written,** and add it to an existing reconstruction that lacks it. The user
edits these files by hand, and an editor that formats on save applies
`clang-format`'s own defaults to any tree that has no `.clang-format`: braces
moved, `{ 1, 2 }` closed up, includes sorted.

The two files are beside this one:

| copy | to | what it does |
| --- | --- | --- |
| `clang-format` | `.clang-format` at the repository's root | the house style for C that is ours |
| `clang-format-off` | `.clang-format` in `third_party/` | leaves vendored sources unmodified |

- **A directory of transcribed code gets `clang-format-off` too.** Where the
  layout mirrors the listing - routines laid out to be read beside the
  disassembly, tables shaped like the bytes, hand-aligned field comments - a
  reformat loses information and buries the real change in the diff. Put the
  file in that directory when it is created.
- **A directory published as a `git subtree` carries its own copy** of the file
  that applies to it: the root's is not in the subtree.
- **Never replace a `.clang-format` the project already has.** It is a decision
  somebody made; ask.
- **Adding the config is not a reason to reformat.** Run `clang-format` over
  existing files only when asked, as a commit of its own.

## The standing goal: transcribe everything discoverable, then ask

*This is the goal for a 16-bit real-mode game, and for any stage of any
project that is transcribing. It is not the goal while hosting a 32-bit game's
own code: there the work is the IO layer, and "done" is defined in the 32-bit
section.*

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

**A `seg:off` pair with arithmetic on one half is a pointer.** Two words is
how a 16-bit machine had to carry an address. The moment a routine does
`off++`, `off += n` or `(uint16_t)(off + n)` while the segment sits still, it
is holding one address, and a port with a flat memory space should hold it as
one: build the pointer where the pair is loaded and use ordinary pointer
arithmetic after that.

Two details keep it exact. Where the original **files the offset back** into
memory the two artefacts compare, compute it from the pointer and the segment
it started from - that reproduces the 16-bit truncation, which is the wrap the
original relied on. And where the offset is a **second life of a register**,
only the life that is an address converts; the other one is a counter that
happened to share the name.

The rule stops at a pair that is *stored for something else to walk*. A
decompression cursor kept in two globals is not a way of writing an address
down, it is the state of the decompressor, and its readers will index memory
by it.

**So a port ends up with two spellings of a far pointer, and which one a value
gets is decided by the code, not by taste.** Give the stored pair a type -
`struct far_ptr { off_t off; seg_t seg; }` - and keep the host pointer for
everything that is only dereferenced:

| | when |
| --- | --- |
| the two words | the pair is **stored** in guest memory, **compared**, or one half is **stepped** |
| a host pointer | the value is **only dereferenced** |

The three cases that force the two-word form are worth recognising on sight:

- **Stored.** The pair goes into guest memory and something else reads it back
  as `seg:off`. A host pointer has no pair to store.
- **Compared.** The guest tests two pairs for equality, or against zero. That
  is a comparison of the *words* - many `seg:off` pairs address the same byte,
  and the game does not normalise before testing, so comparing linear
  addresses asks a different question and will sometimes answer differently.
- **Stepped without renormalising.** The offset is advanced while the segment
  stays put and each intermediate value is used. Those are different `seg:off`
  pairs for addresses a host pointer would have collapsed into one.

Once the type exists the operations follow it, and each is a place a hand-rolled
line would have drifted: normalising (carry the paragraphs out of the offset
into the segment), equality, a null constant so `(off | seg) == 0` reads as the
question it asks, and - if the game has a record that stores the two words the
other way round - a conversion rather than a second guess about which is which.

**The boundary between the two is a conversion at the call**, and it is worth
making it visible: the two words at rest, a host pointer in motion. A routine
that walks segment boundaries takes the pair; one that dereferences takes the
pointer; `MK_FP` at the call site says which is which. The give-away that a
routine wants the pair is that it takes *the address of* one - a **near**
pointer to a variable holding a **far** pointer, which is a distinction the
port has to be able to write down.

**A BIOS or DOS call the port cannot answer is stubbed, never dropped.** The
`int NN` is one instruction, so a transcription that has nothing to say about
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

## A field's meaning is a measurement, not a reading — **break on it**

**This is the rule most easily skipped and the one that costs most.** A field's
name, the comment above it and the shape of the code around it are all somebody
else's earlier reading, and a wrong one propagates: it gets a type, the type
gets asserted, and the assertion then defends the mistake.

**When you are not sure what a field holds, stop and look at the value.**

In the port, with the developer build:

```sh
TIM_HEADLESS=1 TIM_GAMEDIR=<game> TIM_STOPFLIP=600 \
  gdb -q -batch -ex "b routine" -ex run -ex "p STRUCT.field" reconstruct/devtim
```

In **the original**, under the hybrid, which is the answer that settles an
argument about what the game does:

```sh
TIM_LUA=8731 tools/native/native &          # the scripting listener
tim.bp(0x29cb5)        -- a breakpoint in the original's own code
tim.peek16(0x4a8e)     -- a DGROUP word, as the original left it
tim.bps()              -- what each breakpoint saw
```

Worked example. A pair of words was typed `struct far_ptr` and commented "the
timer callback; its segment is a relocation". The listing showed the store
taking a *return value*, and the two words read **1 and 2** — the first and
second timer slots, not the `193e`/`2619` a function pointer would have shown.
Two independent handles wearing a pointer's type and a pointer's name.

**The same run tells you whether a check covers the code at all.** With
`-ex "ignore N 1000000"` and `-ex "info breakpoints"`, gdb counts executions:
`alloc_shape` runs 4,253 times in an intro the verifier reports as
"TRANSCRIBED, NEVER CALLED on these screens" — that verdict is about the
*emulated original's* coverage, not the port's. Measure before claiming either.

## Converting pointers: two passes, and the names that keep them apart

**Do it in two passes, never one.**

1. **Every pair becomes a `struct far_ptr` first**, including the ones split
   across two `int16_t` fields. The layout stays byte-identical, so a
   difference at this stage is a mistake rather than a design choice.
2. **Then lift.** Parameters, returns and locals become host pointers; the
   pair survives only where the guest *stores* one.

**Keep the stored types — `dg_near_t`, `struct far_ptr` — for exactly one
reason: that memory is compared with the original's.** DGROUP and the records
in it are read back byte for byte against the emulated original, so a value
written there has to be the two words the original wrote, in its order, with
its segment. Nothing else forces the shape. A pointer that is only followed
never goes near that comparison, so it has no reason to be anything but a host
pointer — and a stored field that turns out *not* to be compared (a handle, a
counter) has no reason to keep the pair type at all.

**Convert at the moment the pair is read out — including into a function's
parameters.** A routine that takes `uint16_t es, uint16_t bx` and does `MK_FP`
in its body is still writing 16-bit assembly in C: make the parameter the
pointer and let the caller convert. The same for a local: build the pointer
where the pair is loaded, not at each use.

**Name the two directions symmetrically**, or every call site has to be read
twice:

| | file a pointer | read one back |
| --- | --- | --- |
| near (an offset into the data segment) | `dg_near(base, p)` | `dg_near_ptr(off)` |
| far (a `seg:off` pair) | `dg_far(base, p)`, `far_of(p)` | `dg_far_ptr(fp)` |

Two more earn their names: **`far_stepped(from, p)`** files the pair the
original files when it steps an offset inside a segment it already has —
`far_of` would renormalise and change the stored words — and a **typed
`X_PTR(fp)`** per record reads better than a cast at each use.

**Do not invent a helper for stepping.** `dg_far_ptr_step(p, n)` looks
symmetrical and is a wrapper around arithmetic: do the arithmetic outside, and
when something is *stepped*, give it a type that steps properly — a
`uint16_t *` for a word table, a `struct entry *` for a record — so `cur++` and
`table[i]` say what `+= 6` and `*(uint16_t *)(p + 2 * i)` did not.

### Split pairs, in both directions

- **Two `int16_t` fields used as a segment and an offset are one far pointer.**
  Worth a rule in the shape tool: it must follow locals, copies between frame
  slots, and an `off + N`, because the halves are usually loaded into two
  variables first — of four found by hand in one codebase, exactly one was
  written as a direct argument. A file-local macro over `MK_FP` hides the
  shape from a tool that reads the parse tree.
- **The reverse has no tool.** A `struct far_ptr` whose halves are two
  unrelated values — two timer handles, two counters — is found only by asking
  what the code does with each half. See the breakpoint rule above.

### A record read by offset is a struct, and the evidence fixes it

The **size** comes from the allocation (`dos_alloc_bytes(0x18, ...)`), the
**count** from what fits (192 patches of 28 bytes end exactly where the next
named thing starts), and both go into a `_Static_assert` with a per-field
offset assert. Name a field for **what the code does with it**: a table
described as "the channel each slot is on" turned out to be the register
offset the slot's operator answers to, and a byte named for a life count was a
count of how many passes a record waits before being put back — this game has
no lives.

### Mistakes a mechanical rewrite makes

- A search-and-replace that introduces a helper **rewrites the helper's own
  body** into a call to itself. Exclude the definition, and read the diff of
  the header before building.
- A cast that belonged to one *half* survives on the whole struct:
  `MK_FP((uint16_t)X.seg, (uint16_t)X.off)` becomes `f((uint16_t)X)`.
- Inserting a block above a routine **separates it from its provenance
  comment**, and only the comment directly above counts. The provenance check
  catches it; run it before believing the batch.
- Splitting one change into two commits after the fact is harder than staging
  them apart: `git add -A` sweeps in the second change and the message then
  lies about what was verified.

### What a pointer change owes as evidence

- When the change is a **pure spelling**, compare the compiled object —
  `objdump -d` of the one file, before and after. Identical code is a stronger
  answer than any behavioural run and takes a minute.
- When the verifier never reaches the code, **A/B the port against the previous
  build** on a scenario that does — and prove it does, with a breakpoint count,
  before trusting the result.
- **Check the check's own determinism first.** Comparing rendered FM audio
  across builds is worthless if the same binary answers 1423888, 1422864 and
  1421840 bytes on three runs; run old-against-old before old-against-new.
  Know the noise bands in the frame stream for the same reason.
- Say in the commit which routines were verified and over how many calls, and
  say plainly when something rests on reading rather than on execution.

**Write all of this into the project's `CLAUDE.md`** as the conventions go in —
the two passes, the two directions of naming, the breakpoint rule, and the
record-is-a-struct rule. They are the ones that decay first, because each
looks like tidiness until the day a wrong field type or an unmeasured guess
costs a day.

## The order of work

**1. Find out what is already known, before starting.**
DOS-era games often have a modding community that documented the file formats
years ago, and re-deriving a sprite container from scratch when a wiki page
describes it is wasted weeks.

Look at:

- **The game's own shipped documentation.** A readme, manual or `.DOC` beside
  the executable is a *primary source* — the authors' own word on the level
  editor, the speed utility's range, the menu keys, sometimes the licence.
  Read it first; it is the cheapest information you will ever get.
- **The ModdingWiki** (`moddingwiki.shikadi.net`) — the standard reference for
  DOS game file formats, frequently with the exact level, sprite, sound or
  archive container already described.
- **GitHub and GitLab** for existing extractors, loaders, ports or
  decompilations, and their issue trackers, where the hard parts get discussed.
- **Fan and preservation communities** — VOGONS, MobyGames, the author's own
  site if it survives, and any interview where they describe how it was built.

Treat everything found as a **hypothesis to check against the binary, not a
fact**. Third-party notes are usually right about the broad shape and wrong in
the details, and a format description that is ninety per cent right costs more
than no description at all if it is trusted. Verify each claim against the
bytes, and record in `docs/` which claims you confirmed and which you inherited
unverified — those are different kinds of knowledge and must not blur.

**Source dumps: naming and organisation only.** Leaked or unofficial source may
exist. The reconstruction must stay **clean-room**, so:

- Use it **only** for names and organisation — what a routine was called, how
  the original was split into files, what a struct field meant. A good name is
  worth having and is not the work.
- **Never** for reconstructing a function's logic, structure or algorithm. The
  C must come from the disassembly you read. If you have seen source for a
  routine, transcribe that routine from the bytes and check it against the
  emulator exactly as you would any other — the disassembly is the source of
  truth, not the leak.
- **Mark the provenance** of anything borrowed, so it can be scrubbed if the
  project's standard tightens later.
- Know that this is a pragmatic middle, not the strict standard: a true
  clean-room process has no exposure at all. If legal defensibility ever
  matters more than convenience, name from the binary's own evidence instead.
- **Officially released source under a licence is a different situation** —
  read the licence. Working from it may be perfectly allowed, but it makes the
  project a port of that source rather than a reverse-engineering one, which is
  a different claim to make about the result.

**2. Pick the one binary worth reconstructing, recover it, and prove the
recovery.**
A DOS game often shipped a *separate executable per display adapter* — a CGA
one, an EGA/VGA one, a Tandy one — dispatched by a launcher that autodetects
the hardware. **Reconstruct exactly one of them.** The game logic is the same
in all of them; only the presentation layer differs, so a second variant
re-derives the level format, the entity handlers and the main loop for no gain,
and doubles the surface that every later verification sweep has to cover.

Prefer, in this order:

- **VGA** — the best-looking build, so the port a player actually wants is
  also the one worth proving. If it uses mode 13h you get a bonus: linear and
  *chunky*, one byte per pixel, no planes and no latches, so a blitter
  transcribes as ordinary array writes and a frame check is a byte-for-byte
  compare. **Do not assume it does.** Plenty of "VGA" builds are 16-colour
  planar mode 0Dh and differ from the EGA build only in palette width — PC
  Lemmings is one, and its VGA executable serves both adapters from one menu.
  Check which mode the game actually sets before promising yourself a cheap
  frame comparison.
- **EGA** — 16 colours across four *bit-planes*, reached through the Graphics
  Controller's latches, map mask and bit mask. Every blit is a state machine in
  the video hardware as much as in the code, so the emulator has to model that
  hardware faithfully before any comparison means anything.
- **CGA** — last. Two bits per pixel in two interleaved half-frame banks, with
  the fixed palettes. The addressing is the most awkward of the three and the
  result is the least worth having.

Take a lower one only when the higher one was not shipped, or when the game is
*only* interesting in it. Note that the ordering is about which *result* is
worth having, not which is least work: a planar VGA build is more work than a
chunky one and still the right target. Say in `STATUS.md` which variant the port is of, and
list the others as deliberate non-goals rather than leaving them looking
unfinished.

Then the recovery itself. Most DOS-era binaries are packed (EXEPACK, LZEXE,
PKLITE). Run the unpacking stub under an emulator rather than reimplementing it — stubs rely on real 8086
behaviour, notably the 1 MB address wrap, so load at a high segment to
reproduce it. Then *prove* it: round-trip the emitted EXE against the stub's
own output. An unpack that is subtly wrong poisons everything downstream and
looks like a hundred transcription bugs.

**3. Identify what it was built with, and record it.**
Do this immediately after unpacking, before transcribing anything, because the
answer changes what "done" can mean.

The fastest single test is the **function prologue**: count `push bp / mov
bp,sp`. Compiled C has one at nearly every function; *zero* across a whole code
segment means hand-written assembly. Then look for:

- **Compiler banner strings**, which are usually left in the binary verbatim —
  `Turbo-C - Copyright (c) 19xx Borland Intl.`, `Borland C++ - Copyright`,
  Microsoft C's startup and `_matherr` strings, Watcom's `WATCOM` markers,
  Turbo Pascal's runtime error text.
- **Calling convention** — arguments pushed right-to-left and cleaned by the
  caller is cdecl, so C. Arguments passed in registers and threaded across
  calls is a person.
- **Memory model** — the mix of near and far calls, and how the segment
  registers are set up, distinguishes tiny/small/compact/medium/large/huge.
- **Runtime library fingerprints** — `printf` format machinery, `__ctype`
  tables, the floating-point emulator, a stack-check routine at the head of
  every function, an overlay manager (Borland's VROOMM). Library-signature
  matching (FLIRT-style) will name the exact runtime version if you have it.
- **Linker and packer artifacts** — Microsoft `LINK /E` produces EXEPACK, and
  LZEXE and PKLITE each have their own stub, which dates the toolchain.

**Why it matters later.** If the game was *compiled*, byte-exact reconstruction
from source is on the table: write C, compile it with the **same compiler,
version, memory model and optimisation flags** under DOSBox, and diff the
output against the original. That is the "matching decompilation" standard, and
it is a far stronger result than behavioural equivalence — the proof is the
bytes, not a test. It also changes how you transcribe *now*: knowing the
compiler tells you which idioms in the disassembly are the compiler's rather
than the author's, so you do not carefully preserve register-shuffling that was
never a decision anyone made.

If it is **hand-written assembly**, matching is not meaningfully available.
Behavioural equivalence through differential verification is the standard, and
every instruction is a decision someone made and worth reading as one.

**And there is an intermediate step that keeps the matching door open for
almost nothing: carry the memory-model keywords as tags.**

    #ifndef __BORLANDC__
    #  define near   /* one kind of pointer here */
    #  define far    /* likewise */
    #  define huge   /* likewise */
    #endif

    void far_copy(uint8_t far *dst, const uint8_t far *src, uint16_t count);

On the host they erase and the type is exactly what it was, so this costs the
running port nothing; under the original compiler they are the real keywords.
The declaration then says which of the three pointer kinds the original meant,
which is information the disassembly had and a modern `uint8_t *` throws away.

Do it early. It is a rename, and a rename is cheap in proportion to how much
code exists when you do it.

**Prove it changed nothing rather than assuming it.** The check is that
whatever the port generates - shims, a symbol table, the verification table -
comes out **byte for byte identical** across the rename. If it does not, the
difference is real and worth finding before going on.

**Three things bite, and all three are found by building and running:**

- **A tag erases any identifier of that name.** Something in the tree will be
  called `near` or `far`, and a macro will silently delete it. Search *every*
  directory that includes the header, not just the one being worked on, and
  read the whole list rather than the first screen of it - both of those cost
  a round here.
- **`far_t a, b;` becomes `uint8_t far *a, b;`** when the typedef is spelled
  out, and `b` is then not a pointer. The compiler catches it; the point is to
  expect it.
- **Any tool that keys on the old type *name* stops working, quietly.** A shim
  generator deciding one guest word against two, or converting a returned host
  pointer back into an offset, is reading the parameter's type as text. Keyed
  on the name it stopped firing and truncated host pointers - and the comment
  above that branch was the one explaining why it must never happen. Move
  those onto the tag in the same commit.

**A tag is a spelling, not a semantics.** On the host a `far` pointer does not
wrap at 64K the way the real one does. Where the wrap actually matters the port
still needs the two-word form and the explicit arithmetic; the tag documents the
intent and, under the original compiler, restores the behaviour for free.

### The original's translation units are visible in the layout — mirror them

**This decides how many `.c` files the port has, and it is not a matter of
taste.** Compilers of the era emitted one `.OBJ` per source file, and the
linker concatenated each module's contribution to a segment in link order,
whole and unbroken. So:

- a **contiguous run of addresses is one original source file**, and
- **address order is source order** inside it.

That is a fact about the binary you can read off, and it is the only division
of the program that the original author actually made. Splitting the port by
modern instinct — a file per "concern", a header per struct — throws that away
and replaces it with something no evidence supports. It also makes every later
question harder: "which file does image `0x3F5C` live in?" stops having an
answer.

So **mirror the translation units**. Most 1980s-90s games are one or two
modules plus the runtime, which means the port is `game.c` and `game.h` and
not a dozen tidy files. That looks wrong to modern eyes and is right.

Finding the boundaries:

- Look for **runs of call targets with no external calls into their middle**,
  then a jump in address style — the compiler's per-module ordering breaks.
- The **runtime library modules cluster at one end** of the segment, in the
  linker's own order; anything after the last game routine is the C library.
- **DGROUP contributions are laid out per module too**, so a module's statics
  sit together and in the same relative order as its code.
- With **hand-written assembly**, the same reasoning applies to the author's
  `.ASM` files. If it was one file, the port is one file.

**The files the ORIGINAL does not have need naming too, and there are exactly
two.** Mirroring translation units tells you where transcribed code goes; it
says nothing about the rest, and the rest will otherwise settle wherever it
was first written. Give it two homes and hold the line:

- an **IO file** for what the hardware used to do — the DAC's widening, the
  planar-to-chunky assembly, the window, the event queues, the frees DOS did.
- a **harness file** for what neither the game nor the hardware does: a
  recorded input script, a flat view of a struct for a Python tool, a frame
  sink, a viewer that exists so a person can look at a screen.

Then every function answers "where did this come from" with one of three
things: an image address, "what the card did", or "nothing in the original —
it is here to check the game". A routine with an address goes in the game file
**even when it ends in a window**; split the hardware's share out as a
primitive the transcription calls, and check the split was honest rather than
a relocation by grepping the game file for your graphics library's prefix. It
should find nothing.

**Link the harness file into the CORE, not into the harness binary.** This is
the counter-intuitive part and it is where the reasoning usually goes wrong:
the unit tests and the ctypes shared library link the game and IO objects and
**not** the harness binary's `main`, so anything a test or a tool calls has to
be in the core. "Move the harness code to the harness binary" breaks both. The
harness binary is the harness's COMMAND LINE; the harness file is its
machinery. Before moving anything on the grounds that it is harness code,
check which binaries link it — the link sets decide, not the name.

Two things a port legitimately adds, and both must say so in the file header:

- **An I/O boundary chosen for porting.** Splitting the hardware and DOS
  primitives into their own file so a modern backend can replace them is a
  boundary *you* chose, not one the binary proves. Say that in as many words.
- **Your own backend.** The SDL layer is yours, is not a reconstruction of
  anything, and belongs in its own file, plainly named.

Do not renumber, reorder or regroup functions to read better. Keep them in
address order and let the file look like the binary.

Either way, put the finding and the evidence for it in `docs/` — and say which
world you are in near the top of `STATUS.md`, because it sets what the project
is aiming at.

**4. Map the code before reading it.**
Hand-written assembly desynchronises a linear disassembly constantly — data
sits between routines, and jumps land mid-instruction. Use recursive descent
from the entry point, **seeded with every handler table the game dispatches
through**. Finding those tables is the single highest-leverage early task: a
game's entity handlers, its cell-value handlers, its menu keys. Everything the
tables reach is code; everything else is suspect.

**5. Build the emulator in layers, and keep them separate.**

```
DOS/BIOS shim  ->  video + input + timing  ->  window / driver
```

The generic layers are not written fresh for each game — they live upstream in
`dos_emulator` and are **subclassed** locally. See *The shared toolchain* below.

Make the bottom layer **read-only on the host filesystem**: serve reads from
the real game directory, satisfy writes from an in-memory overlay. That single
guarantee means every experiment is safe — you can let the game save, let the
level editor write files, and never touch the originals. New behaviour goes in
the *top* layer. Weakening the read-only guarantee to add a feature destroys
the reason it exists.

**6. Transcribe as structured C that reads as a game.**
Not transliterated register-shuffling. Where a routine genuinely cannot be
written honestly as structured C, write it literally and say why.

**Every routine carries the address it was read from, as a comment on the
function itself.** Not in a table somewhere, not only in `docs/`, not only on
the interesting ones — on each function, every time, so any line can be argued
back to a byte in the binary. This is the convention that decays first, because
each individual omission is trivial and the loss is only felt later, when a
verifier disagrees and there is no way to find the routine it disagreed about.
A file whose functions are in address order and each labelled with that address
can be read next to the disassembly; one without it cannot be checked at all.

The same goes for transcribed *data* — a palette, a jump table, a string table
lifted out of the executable is as much a transcription as a routine, and takes
the same comment.

**The game's file holds the game, and nothing else.** The port's `.c` files
mirror the original's translation units — that is the only division of the
program its authors made. So a file named after the game holds *transcribed
routines*, and everything the original did not contain goes in the boundary
file the port chose: the window, input, timing, file writing, the command line,
test scaffolding, memory helpers.

A function marked "the port's own" **inside the game's file is a smell**. It
means one of two things, and both need acting on:

- it is **IO** — it replaces something the original did through the BIOS, the
  EGA or a disk interrupt — and belongs in the boundary file; or
- it is **game logic you wrote yourself instead of transcribing**, which is
  the thing this whole method exists to avoid.

**Keep `main.c` and `devmain.c` apart, and build two binaries.** A DOS game
has no command line: it starts, shows its menu, and plays. So `main.c` mirrors
that and nothing else, and every developer flag — render one screen to a file,
force a rating or a scroll position, skip a stage, dump indices for a
comparison — goes in `devmain.c` and links into a second binary.

It drifts the other way on its own, because each flag is easier to add where
the argument parsing already is. In the PC Lemmings port that produced a
four-hundred-line `main.c` in which the actual start-up — the part that
corresponds to the original — was a dozen lines lost in the middle of the
options. A reader opening the file named after the program's entry point found
a developer console.

The split also keeps the tools honest: `tools/` calls the dev binary, so
nothing a comparison depends on can quietly become part of what ships.

While you are there, be suspicious of a file writer in the game path at all.
That port had a `--out` that wrote a BMP, and nothing wanted one — a BMP
throws away the palette *index* a pixel had, which is exactly what a
comparison against the original's video memory needs, and two different
indices can share a colour. `--raw` carried the indices; pictures were the
diff tool's job. The flag had been passing `--out /dev/null` in the proof
script for a very long time.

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

**Composing a screen from measured geometry loses the call graph.** It is the
tempting shortcut and it works: fit every position and size against captures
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

**Enforce it with a check, because saying it is not enough.** The PC Lemmings
port states this convention in its `CLAUDE.md`, in the very words above, and
then decayed anyway: audited after a long session, **13 functions carried an
address, 12 said they were the port's own, and 45 said nothing at all.** Most
of the 45 were written by the same session that had the convention in front of
it. A convention nothing tests is a preference.

So `reconstruct/tests/provenance.py` reads every function definition, and the
comment block **immediately above it**, and fails while any function has
neither an address nor an explicit "not transcribed". Wire it into the test
target so it cannot rot again.

Two things about writing that check:

- **Only the comment directly above the definition counts.** The first version
  searched a forty-line window and reported `menu_run` as transcribed from
  `0x07D54` and `menu_set_scroll` from `0x0E45E` — both wrong, inherited from
  whatever routine came before. A window makes the file look annotated when it
  is not, which is worse than no check.
- **Three outcomes, not two.** *Transcribed* (an address), *ours* (said so
  explicitly), and *neither* — and only the third is a failure. Collapsing
  "ours" into "not transcribed" loses the distinction the whole convention
  exists to record.

The number that matters is not how many routines exist but **how many can be
argued back to a byte**. Keep it visible: in `STATUS.md`, as transcribed
against the total call targets, and separately from how many are *verified* —
those are different claims and the second is worth far more.

**Always use `stdint` types, without exception** — `uint8_t`, `uint16_t`,
`uint32_t`, `int16_t`, `int32_t`. Never `unsigned`, `unsigned char`, `short` or
`long`. `char` stays `char` for actual strings (paths, `printf`).

This is not a style preference. It is 16-bit assembly, where every value has a
width the original depended on: `int16_t` says "this truncation is the `imul`'s"
in a way `short` does not, `unsigned` hides whether a thing is a byte, a word or
a register holding one, and a bare `int` says nothing at all. The widths are
usually identical on a modern ABI, so getting this wrong compiles and runs and
silently loses the one fact the type was carrying.

**A register keeps its width.** The corollary that gets missed: when a routine
is a transposition of code that works in `SI` and `DI`, those stay `uint16_t` —
as parameters, as locals, and as return types. They are 16-bit registers, and a
`uint32_t` holding one is a value that no longer wraps where the original's
wraps. The same goes for the byte registers: a local that is `AL` is a
`uint8_t`, and writing `uint32_t al = expr & 0xff` is the mask doing what the
type is for.

This is worth stating separately because the wide version *works* almost
always. Offsets stay under 64K, positions stay under 256, and the truncation
the type would have done never happens — so the mistake survives every test
and only shows up on the one input that overflows. Write the width from what
the register is, not from what the values reach.

Write both rules into the project's `CLAUDE.md` at the start — see *What goes
where* below. It is the convention most likely to be quietly dropped once the
original context is gone.

**The reconstruction's window, input and sound go through SDL3. Always.** Never
X11, never Win32, never Cocoa, never SDL2. Not behind an `#ifdef`, not as "the
optional viewer", not as a stopgap until something better arrives.

The reason is what the port *is*. A reconstruction's whole claim is that it is
the same game somewhere the original cannot run, and a platform-specific
display layer quietly takes that back — it makes the port a Linux program, or a
Windows one, that happens to contain a reconstruction. It also splits the
verification: a viewer that only builds on one platform is a viewer that only
gets *looked at* on one platform, and the screens nobody can open are the ones
bugs live on the longest.

Two practical corollaries:

- **One display path, not two.** "Renders to a file, and optionally opens a
  window if a display library is present" sounds cautious and is the trap: the
  windowed path and the file path drift, and only the one your build happens to
  take is ever checked. SDL3 is a hard dependency; the file writer is a
  *mode* of the same composed frame, not a parallel implementation of it.
- **The port shows a screen by default.** Running the reconstruction with no
  arguments should open the game, not write a bitmap. A reconstruction whose
  default output is a file is a converter; the burden of proof is to be the
  game.
- **Closing the window and `SIGTERM` both end the process at once, and both go
  in on the first day.** Not when the frame is finished, not when the game loop
  next looks — immediately, from wherever the process happens to be. *How* to
  write the way out is under **Leaving** below; what belongs here is that it is
  not a finishing touch.

  Closing the window is the half that gets written. The signal is the half that
  gets forgotten, and it is the one every tool depends on: `timeout`, a test
  harness, a script that runs the port and reads its frames, a person pressing
  Ctrl-C. **SDL is not enough on its own.** It turns a signal into an
  `SDL_EVENT_QUIT`, which only arrives wherever the port pumps events, so a run
  busy anywhere else ignores the signal entirely — and `timeout` without `-k`
  then waits forever for a child that will never leave, so both processes stay.
  Install a plain `SIGTERM`/`SIGINT`/`SIGHUP` handler beside whatever SDL does.

  The cost of not having it is invisible and compounding, which is why it has
  to be early. Here it was noticed only after **thirteen** abandoned runs had
  been burning a core each for hours, and every measurement taken while they
  were — frame rates, frame counts, anything with a clock in it — had to be
  thrown away and taken again on a quiet machine. A crash announces itself;
  this does not.
- **Grab the mouse, and always give it a release.** A DOS game that uses the
  mouse owns it completely: it hides the driver's pointer, sets its own range
  in its own coordinates, and draws its own cursor. A window that lets the
  host pointer wander out of it while the game still thinks the pointer is
  moving does not reproduce that — the game's cursor stops at the edge of your
  desktop instead of at the edge of the game's range, and the two disagree
  about where the pointer is.

  So capture it: SDL3's relative mouse mode, tracking `xrel`/`yrel` rather
  than an absolute position — which is also what the original works in, since
  it asks the driver for *mickeys* and sets the mickey-to-pixel ratio itself.

  **A grab without a release is a bug, not a feature.** Bind Ctrl+Alt to hand
  the pointer back — the gesture DOSBox trained everyone to reach for — and
  take it again on a click in the window. Release it on the way out, too: a
  window that exits still holding the pointer leaves the user with no mouse
  and no obvious reason why.

Do not reach for SDL's higher-level conveniences to stand in for something the
original did itself. The composed frame is the port's own 8-bit indexed buffer,
built by transcribed code; SDL3 gets it to a window and hands back input, and
that is the whole of its job. If SDL is scaling, filtering or blending
something the original decided for itself, the port has quietly stopped being
the reconstruction.

**Lay a packed struct over the image; do not write `#define` per address.**
The obvious way to reach the program's variables is a define per address and
`g_image[FOO]` at each use. It works and it is a trap, for two reasons the
compiler cannot see: the *width* of a field is chosen afresh at every call site,
so a byte read as a word is a bug nothing catches, and a wrong address is
simply a wrong address.

Instead declare the load image as one packed struct with explicit padding, and
**assert every field's offset at compile time**:

```c
typedef struct __attribute__((packed)) {
    uint8_t  _pad_00[5253];
    uint8_t  speed_step;                /* 0x1485 */
    uint16_t frame_delay;               /* 0x1487 */
} game_vars;

#define gv (*(game_vars *)g_image)      /* the same bytes as g_image */

/* _Static_assert is C11; in C99 the negative-array-size trick names the
 * field in the error message, which is what you want at 3am. */
#define ENSURE_IMG_AT(field, off) \
    typedef char ensure_img_at_##field[offsetof(game_vars, field) == (off) ? 1 : -1]
ENSURE_IMG_AT(frame_delay, 0x1487);
```

Now every address in the disassembly is machine-checked. Get one padding length
wrong and every field after it shifts, the build fails, and it names the first
one that moved.

Practical rules, each of which was learned the hard way:

- **Generate the struct from a table; never hand-write padding.** Keep
  `(offset, name, type, size, comment)` somewhere and emit the struct and its
  asserts. The generator should **refuse overlaps** — that check is worth more
  than the convenience.
- **Hex for addresses, decimal for quantities.** An offset, a handler, a mask
  and a cell value are what the program means as addresses or bit patterns, so
  they stay hex. A padding length, a row, a column, a width, a pixel count and
  a scan line are counts of things, and hex invites reading them as addresses.
  `reveal[7][1092]`, not `reveal[7][0x444]`.

  The disassembly spells *every* immediate in hex, so a transcription inherits
  hex everywhere and this has to be applied deliberately. Do it as you write
  each routine rather than as a sweep afterwards: the same literal is a
  quantity on one line and an address on the next - a stride of `0x34` bytes
  and a screen offset of `0x34` can sit four lines apart - so a later pass
  cannot be done by substitution and has to be read line by line. If you do
  end up sweeping, the check is cheap and total: the built binary should be
  **byte-identical** before and after, because none of it changes behaviour.
- **Records get their own types**, with the size asserted too — the entity
  node, the ball, the level, the per-player save. `sizeof(ball_t) == 0x1e`
  catches what field offsets alone cannot.
- **Name the checks so a failure names itself.** `ENSURE_IMG_AT`,
  `ENSURE_BALL_AT`, `ENSURE_SIZE`, and generate the typedef with the same
  prefix — the error you read at 3am should say which check caught it.
- **The packing is load-bearing.** The struct must land on the program's own
  addresses, and in a 16-bit binary most words sit at odd offsets. There is no
  "unpacked, naturally aligned" variant that is still the image, and no
  build-time choice between them: drop the attribute and the fields move, which
  the asserts refuse to compile. Worth knowing before someone proposes it as an
  optimisation — and on x86 it buys nothing anyway, since unaligned access is
  native.

  The packing is a symptom, not the problem: it is forced by the image being
  the authoritative store. Having both layouts from one definition — `#ifdef`
  around the padding and the attribute — is easy; *earning the right to compile
  the unpacked one* is the work, and it divides in two. Most struct-to-offset
  bridges turn out to be self-inflicted: a routine takes an offset because the
  verifier dispatches it by address with the original's register arguments, so
  `draw(img_off(b->sprite))` only wants to be `draw(b->sprite)`. What is real is
  where the original **stores** an image address inside its own data — a linked
  list's next pointer, an address parked in a record and compared against
  another. Those are the game's own 16-bit values, and until they have a
  representation that is not an offset, the unpacked struct cannot be the
  state. Count both before estimating: the first kind is mechanical, the second
  is design.
- **Some offsets must stay offsets.** Where the original passed an image
  address in a register, or *stored* one in a structure, the value is an
  address and has to remain one. Bridge with a helper — `img_off(&gv.balls[i])`
  and `ball_at(off)` — rather than changing every signature.
- **It assumes little-endian**, where a hand-written `lo | hi << 8` accessor did
  not. For a DOS binary that is a fair trade; write it down rather than let it
  be discovered.
- **Convert in themed batches and verify each** against the original. Choose
  the route that exercises *that* batch: the keyboard route for the input
  fields, the menu route for the banner.

What this finds, which is the real argument for it. On one 8,000-line
transcription it turned up: four variables named after the wrong feature
entirely (a laser's, when the writes came from the safety net); three bytes
carrying two names each, defined in two different files; a pool declared as
four records when only three fit before the next variable, with the wrong
count duplicated in a second file under different member names; and a field
that looked six bytes long whose seventh and eighth were a different variable
altogether. None of these were behaving incorrectly. All of them were lies in
the notes, and the padding arithmetic is what refused them.

Two things it will not catch, so check them by hand:

- **The trailing length of the last field before padding.** Offsets are pinned
  on one side only. If a table is really three entries and you declare four,
  nothing objects unless it collides with what follows.
- **An array in a boolean context.** Converting `img_w(TABLE)` to `gv.table`
  where the field is an array gives a pointer, which is *always true* — the
  exact inversion of a test that was always false. It compiles silently. It
  wants `gv.table[0]`.

**7. Verify differentially, per routine.**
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

**8. Lockstep the whole program.**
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

**Write this into the project's `CLAUDE.md`**, with its own tool named, the
way the other conventions go in. It is the one that decays invisibly: each
omission is a routine someone meant to come back to, and nothing in the build
ever mentions it again.

## A transcribed loop has no way out, and that is the transcription being right

The original owns the machine. Its screens end when the game says so, there is
no window to close and no shell to interrupt, so its loops leave on the keys
the game gives them and on nothing else. Transcribe one faithfully and the
port has no escape at all.

In the Lemmings port a level-code screen was transcribed from a loop that
leaves on Enter and nothing else. SDL delivers Ctrl+C as a quit *event*, the
loop dropped it along with every other key outside A-Z, and the process could
only be killed. A player reported it as a lock-up.

**Leaving: put the way out in the IO layer, once.** A "has it closed" flag
threaded through every transcribed loop puts a host concern inside routines
that are meant to read as the game, and has to be remembered at every new loop
— which is exactly how it gets missed. One function that ends the process,
called from every quit-event site and from a `SIGINT`/`SIGTERM` handler, and no
transcribed loop needs to know it can happen.

**It must `_exit`, not `exit`.** Calling the toolkit's shutdown and then
`exit` runs whatever teardown is registered with `atexit` over the same
handles — closing the window segfaulted, while Ctrl+C did not, because the
signal path was already `_exit`. Two ways out of a program are two teardowns
that will differ. The window manager reclaims a window from a process that is
gone.

**And a page flip has to be told which buffer is up.** The original points the
display at whatever it just composed and cannot get this wrong; a port holding
a pointer can, silently — the same screen reported "nothing changes when I
type", because the flip still aimed at the previous screen's buffer. Set it
from every screen that runs its own loop, and clear it when that buffer is
freed.

## Reaching the state is the actual skill

Most of what is wrong in a port is in code no run ever executed. Getting a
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

## When the picture disagrees, read the registers — do not fit models

The single most expensive mistake available in this work: the port draws a
screen, it is *nearly* right, and you start proposing rules that would explain
the difference. Keyed or opaque? A shadow? A mask? An outline? Each one is
cheap to test, each scores 93-96%, and none of them is the answer, because the
answer is not a rule about pixels — it is what the original's blitter actually
programmed into the hardware.

A reconstruction of PC Lemmings spent **three sessions and seven models** on a
black halo around its menu sprites, plateauing at 96.42%. Recording the guest's
writes to the EGA sequencer and graphics controller — 32,806 of them in one
screen — then attributing each write into the affected rows to the
**instruction** that made it, found the cause in one pass: a second sprite, the
same size as the first, blitted ten rows lower in black. A drop shadow.

So when a composed screen is nearly right:

1. **Log the video-hardware writes.** Map mask, enable set/reset, write mode,
   bit mask. These say opaque or masked, and which planes are even involved.
2. **Attribute writes to the destination by instruction.** "What wrote this
   pixel?" is answerable and "what rule explains this pixel?" is not. Two
   different sprites landing in one region look like one strange sprite.
3. **Only then reason about compositing.**

A model that fits at 96% is not nearly right. It is wrong, and the shape of
the wrongness is telling you a second thing is being drawn.

### Sprites are not all composited the same way

Expect **both** in the same screen, and expect the choice to follow from what
the sprite is *for*:

- **Keyed** (index 0 transparent) is the default for artwork that sits on a
  background.
- **Opaque** — its own black included — for anything that must **erase** what
  it replaces. A label that swaps between two words, a rating name that cycles,
  an input field the player types into. If a sprite can change without the
  screen being redrawn, it is almost certainly opaque, and keying it out leaves
  the background showing through where the original has black.

Testing both costs a minute and settles it. Assuming one rule for the whole
screen cost this port four separate rounds.

### Blit sources point at scratch buffers

A game drawing at a **non-byte-aligned x** cannot just blit: it copies the
artwork into a scratch buffer and shifts the whole buffer right one bit at a
time (`shr`, then `rcr` down the bytes, repeated per bit), then blits that
byte-aligned. PC Lemmings does this at image `0x09360`.

So following a blit's source address lands on **anonymous memory**, not on
artwork, and it will do so every time. Three separate mysteries in that port —
a background "generated at run time", a bar of "solid fills", a font that was
"nowhere in any file" — were the same scratch buffer seen three times. The move
is to find what writes *into* the buffer, one step further back, and probe
*those* sources against the data files.

## When a comparison differs, emit three images and look at them

A percentage says how much is wrong. It never says **what**, and a number that
is perfectly accurate will still support a wrong conclusion. So the moment a
comparison is not zero, write three files and open them:

    <name>-original.png   what the emulator's screen actually holds
    <name>-port.png       what the port composed
    <name>-diff.png       the port, every differing pixel in magenta and
                          everything that agrees dimmed to a quarter

Render each side through **its own palette** rather than a shared one, so a
palette error shows as a colour difference instead of silently cancelling.
Crop with a row/column range and scale up; a 39-row strip at 2× is worth more
than the whole screen at 1×.

This is cheap — a PNG writer is twenty lines of `zlib` and `struct`, so it
needs no dependency — and it repeatedly finds in one glance what a score
cannot say at all:

- A residue reported as "114 pixels, almost all at piece edges, scattered" was
  a **single horizontal magenta line**: the top row of a preview the port drew
  one row too high. The fix was one constant, and the difference went to zero.
  The "scattered edges" description had been written down twice.
- A feature was declared absent because including it made the score worse —
  187 differing against 167. The differing pixels were in two tight clusters
  exactly where the level's objects are; the objects were there all along and
  the port was drawing them sixteen pixels to the right. **An aggregate score
  is a poor way to decide whether a feature belongs on a screen.**

Both of those cost a full round each, and in both the image would have shown
it immediately. Make the three-image dump the *first* thing you do with a
difference, not the last.

### Building it

One tool per project, because only the two file formats are project-specific.
`tools/diff_png.py` in the PC Lemmings reconstruction is the worked example:

```
uv run python tools/diff_png.py --capture out/menu.scrn --raw out/port.raw \
    --name out/menu [--rows Y0 Y1] [--cols X0 X1] [--scale N]

  region 640x78 at (0,0)
  differing : 114 of 49920  (99.77% agree)
    out/menu-original.png
    out/menu-port.png
    out/menu-diff.png
```

Four things about it are worth copying rather than reinventing:

- **Write PNG from the standard library.** No Pillow, no numpy — a
  reconstruction's whole claim is that its measurements are reproducible, and
  a picture-drawing dependency is a poor thing to stake that on. The entire
  encoder is below, and `check_snippets.py` beside this file extracts it,
  parses it and runs it, so it cannot rot into something that merely looks
  right:

  ```python
  def write_png(path, w, h, rows):          # rows: h bytearrays of 3*w, RGB
      raw = bytearray()
      for r in rows:
          raw.append(0)                     # filter type 0
          raw += r
      def chunk(tag, data):
          return (struct.pack(">I", len(data)) + tag + data
                  + struct.pack(">I", zlib.crc32(tag + data) & 0xFFFFFFFF))
      with open(path, "wb") as f:
          f.write(b"\x89PNG\r\n\x1a\n")
          f.write(chunk(b"IHDR", struct.pack(">IIBBBBB", w, h, 8, 2, 0, 0, 0)))
          f.write(chunk(b"IDAT", zlib.compress(bytes(raw), 9)))
          f.write(chunk(b"IEND", b""))
  ```

- **Each side through its own palette.** The capture carries the guest's DAC;
  the port carries its own table. Convert both to RGB independently. Sharing
  one palette hides exactly the class of bug where the port's colours are
  wrong, and that class is common.

- **Compare indices, colour the diff.** Decide "differs" on the palette
  *index*, not the RGB — two different indices can share a colour, and you
  want to see that. Then draw the difference in a colour the game cannot
  produce (magenta on a 16-colour EGA palette) and dim the agreement, so the
  eye goes straight to the residue while the surrounding shape still reads.

- **Crop and scale.** `--rows 0 77 --scale 2` on a 39-row strip shows a
  one-pixel row offset that is invisible in a 640×350 thumbnail. Print the
  region and the count alongside, so the image and the number are never
  reported apart.

Nearest-neighbour scaling only, and never smooth or resample: the point is to
see individual pixels, and an interpolated diff image is a lie about which
ones differ.

## Traps that cost real time

*The traps of hosting a 32-bit game are a separate list, at the end of the
32-bit section.*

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
- **When an instrument disagrees with an established fact, suspect the
  instrument first.** Reading an *image* offset in a *file* forgets the EXE
  header in front of it; the resulting garbage looks exactly like a discovery.
  Confirm against the loaded image before rewriting a doc.
- **Calibrating against the port measures the port.** See timing above.
- **A stale output file reads as a successful run.** Delete the target before a
  capture, and check the exit status — a crashed run leaves yesterday's file
  sitting there looking plausible. **Engineer against this rather than
  remembering it**: the tool that compares should regenerate what it compares,
  with no flag to skip. One port wrote that warning down twice and still lost
  three measurements to it — plates that "matched 18%" and in fact matched 93%,
  and a 100% proof that read 83.65% because the capture predated the fix.
- **Map a residual before explaining it.** "The rest is animation" is a guess,
  and counting the difference *by band* rather than in total is what disproves
  it. One port wrote off 10,740 differing pixels that way; bucketing them by
  16-row band showed every band carrying a few at one screen edge — a
  background drawn 640 pixels wide where the original drew 632. That single
  fix took another screen to pixel-exact. **Check whether the residual is
  static**, too: if it does not move between two captures, it is not animation,
  whatever it looks like.
- **A negative search proves nothing without a positive control.** "I searched
  every data file and the artwork is not there" is only evidence if the same
  search finds something you know *is* there. Run both in the same breath and
  report both numbers — 0 matches against 298 for a known-stored control is an
  argument; 0 matches alone is a search that might simply be broken.
- **A simulation that disagrees with reality by an order of magnitude is a bug
  in the simulation.** Not a finding about the original. Sanity-check it
  against a case you already know before believing what it says about one you
  do not.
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
- **Know your file formats.** `--shot` writing BMP while named `.png` wastes a
  cycle; so does assuming a scan code is decimal when it is parsed as hex.
- **A frame count is not a guest state.** "Snapshot at display frame 900"
  worked in a window and never fired headless, because the display loop ran at
  a different rate and the guest's own page flips did not care. A frame number
  is a wall clock in disguise; capture on the guest's cue — a socket `snap`
  once `status` shows the mode you wanted, or a breakpoint — and it happens on
  every machine.
- **`--verify` from a cold start measures the loader.** Comparing every native
  against the original from the program's entry point spends its first minutes
  checking one-byte config reads thousands of times and never reaches the
  screen anyone wanted checked. Reach the state plainly, capture it, and verify
  from the capture.

## What goes where

Split the writing in two, or one crowds out the other:

- **`docs/`** — what the program *is*: addresses, data formats, structures,
  cell values, file layouts. Reference material, argued back to bytes.
- **`CLAUDE.md`** — how to *work on* it: the tools, the conventions, and the
  traps that change what you do. Long-term instructions and notes, not facts
  about the game.
- **`STATUS.md`** — where the port has got to, what is **proven**, and what is
  next. See below; this one is not optional.

**Record the conventions in `CLAUDE.md` early, before they are needed.** At
minimum:

- **`stdint` types only**, with the reason — the rule alone reads as fussiness
  and gets dropped; the reason is what makes it stick.
- **`SI` and `DI` are `uint16_t`, byte registers are `uint8_t`** — wherever a
  routine is transposing operations that the original does in a register, the
  C carries that register's width. A wider type compiles, runs, and passes
  every test until something overflows.
- **SDL3 for the window, input and sound — never a platform-specific library**,
  and never as an optional path beside a file writer. The port shows a screen
  by default.
- **one way out, in the IO layer** — closing the window and Ctrl+C both end the
  process immediately, through a single function called from every quit-event
  site and from a signal handler, using `_exit` so a registered teardown does
  not run twice. Transcribed loops leave on the keys the game gives them and
  must not be taught about windows
- addresses are image offsets unless written `seg:off`, and every transcribed
  routine **and every transcribed table** carries the one it came from, as a
  comment on the thing itself
- **hex for addresses, decimal for quantities** — a row, a column, a width, a
  pixel count, a scan line and a padding length are counts, and the
  disassembly's all-hex immediates will otherwise carry into the C and read as
  addresses
- **a cited address is not a transcribed routine** — carrying an address says
  where a function came from and nothing about how much of it came across, and
  a half-transcribed routine passes the provenance check exactly as a whole
  one does. Name the tool that measures depth beside the one that measures
  presence, and say what shipped broken because nothing did
- the port's `.c` files mirror the **original's translation units**, functions
  in address order; any boundary you added for porting says so in its header
- where a name or a type is a guess, say so
- **GPL-2.0-or-later**, stated in the README. Reconstructed files carry a
  provenance header naming the binary and no licence line; your own tools carry
  the SPDX line
- the port is structured C that reads as a game, checked against the emulator
  rather than assumed

These survive context loss; a decision made once in conversation does not. A
convention that has to be re-derived is a convention that will be re-derived
differently.

Deliberate non-goals belong in the port as **no-ops with a comment saying why**,
not as gaps waiting to be filled — and out of the verifier's dispatch, since
comparing a no-op against the original reports a decision as a difference.

## Licensing: GPL-2.0-or-later by default, and say what it does not cover

**License a reconstruction project GPL-2.0-or-later, tools and reconstructed
code alike, without being asked.** A project that already states another
licence keeps it: changing one is its authors' decision, so ask.

Set it up with the project:

- **`LICENSE`** at the repository's root, the GPL version 2 text
  (`dos_emulator`'s is a copy of it).
- **A licence section in the README** that says "version 2 or (at your option)
  any later version" in those words, with the SPDX identifier
  `GPL-2.0-or-later`. The `LICENSE` text alone does not say "or later".
- **Your own tools carry that SPDX line.** The same section of `CLAUDE.md`
  records the choice.

The README also says what the licence does not cover:

- **The original game.** It belongs to its authors or whoever holds their
  rights, and the project's licence grants no rights to it. Reconstructed code
  is derived from their binary: the licence can only cover what the project has
  the right to license. Say so, and do not present the licence as settling it.
- **The original's licence is usually unknown**, and "abandonware" is not a
  licence. Say so plainly rather than picking one for it.
- **`third_party/` keeps its own terms.** Read what each copy states. A
  `GPL-2.0-only` component built into a program leaves that build
  distributable under version 2 only: say that too.

**Reconstructed sources carry a provenance header, not a licence line.** Name
the binary they came from, its authors and year if known, and what the file
corresponds to in it - the segment, the address range. That header says what
the file *is*; the licence is stated once, in the README. An SPDX line at the
top of a transcribed file travels with a copy of it and leaves the paragraph
above behind.

**Copied code keeps the licence it came with.** Check what the source states
before writing a header on the copy: a project's `LICENSE` file is the same
text for "only" and "or later", so look at its README and file headers.

### Proprietary art and assets stay out, and cannot be GPL

**The game's content is not yours, and the project's licence cannot make it
yours. Nothing of it can be released under the GPL.** Putting it in a GPL
repository does not relicense it; it publishes someone else's work beside a
file that tells readers they may copy it. **Keep it out of the repository by
default, and warn the user before anything of it goes in.**

It is more than the game's directory. Look for it in every form:

- **the files themselves** - executables, data and archive files, disc images,
  CD tracks, the installer, manuals and box art
- **anything extracted or converted** - sprites as PNG, music and effects as
  WAV or MIDI, films, fonts, levels, scripts and text. A new format is the same
  work
- **pictures and recordings of it** - screenshots, contact sheets, frame
  captures, video, audio captures. Your port drew the frame; what is in it is
  still the game's art
- **test data** - golden frames, memory and video snapshots, DAC dumps, save
  states, replays, which hold the program or its art in memory
- **data pasted into source** - palettes, font bitmaps, sprite and tile arrays,
  maps, tables of text, byte arrays lifted from the executable. **This is the
  one that slips through:** it is in a `.c` file, it looks like code, and it
  gets committed as reconstruction. A string needed to name or test something
  is a quotation; a table of content is the content
- **replacements traced from the originals** - redrawn or upscaled art, and
  re-recorded or transcribed music. Do not assume they are free of the
  original's rights

How to work instead:

- **Read it at run time from the player's own copy.** A routine that needs a
  table reads it from the loaded executable or data file, at its address.
- **Commit the extractor, not what it extracts.** It writes to a directory
  `.gitignore` already names. Set the ignores up before the first extraction.
- **Check what is about to be committed**, every time: `git status` and the
  staged list, looking for images, audio, binaries, archives, dumps and large
  literal arrays. A `!*.png` negation or `git add -f` is a decision to explain,
  not a way past the ignore rule. Do the same before a first push and before a
  `git subtree` is published, over **history** as well as the tree: deleting a
  file in a later commit leaves it in every clone.
- **Publishing is wider than committing.** An artifact page, a paste, an issue
  attachment or a release binary with assets inside distributes them too.

**When something of the game's would go in - because the user asks, or a README
or a test seems to want it - stop and say so first:** what it is, that it is
proprietary, and that the GPL cannot cover it. The decision is the user's. If
they include it, keep it in a directory of its own, and have the README and a
notice beside the files say that it is **not** under the project's licence,
whose it is, and on what basis it is there. Do not call that basis permission
or fair use unless you have established it. If you find such content already
committed, report it and ask: do not rewrite history on your own.

## STATUS.md, and keeping it honest

A port of any size outlives its context many times over. `STATUS.md` is what
makes it possible to pick the work up cold, and it is the only place that
distinguishes *written* from *proven*. Create it at the start, not when the
project is big enough to need it.

Three sections earn their place:

- **Done** — each claim stated as what was *checked*, not what was written.
  "Every reachable routine is transcribed" and "the transcription is checked
  against the original, not against the screen" are two different headings, and
  the second is the one that matters.
- **Open** — what is known to be wrong or unproven, including the coverage
  table *as last measured*, with the number of routines proven, shallow
  (agreed but every call was an early return), differing, and never reached.
- **Next** — and **Deferred**, for the things deliberately not being worked.

Rules that keep it worth reading:

- **Carry measured numbers, not remembered ones.** Have the sweep write the
  coverage table into the file rather than transcribing it by hand. A figure
  someone retyped is a figure nobody can reproduce.
- **Date it**, and update it in the same change that makes it untrue.
- **Record retractions.** When something claimed as proven turns out not to be
  — the check never reached the code, or the instrument was wrong — say so in
  the file. A status document that only ever gains claims is a marketing
  document.

## 32-bit protected-mode games: host the original code, rewrite only the IO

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
- **Transcribing the 32-bit code into C may come later** in a project, in its
  own directory beside the runner. **No method for that has been proven here.**
  The 16-bit sections of this document were earned on 16-bit games; do not
  assume they transfer, and do not invent a procedure and write it down as if
  it had been used. When a project does it, the method goes here afterwards.

### What "done" means here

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

### Use the C runner, and know where it stops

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
  Python emulator and the rest of this document**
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

### Two builds, in this order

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

### Discovering what the game asks for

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

### Real-mode code inside a 32-bit game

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
   after each call. That is the per-routine differential method of this
   document, applied to the one thing that was replaced.

### Reaching a state: Lua, not the wall clock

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

### What checks the runner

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
  above.

**When the C runner and the Python machine answer one service differently,
that is a bug in one of them**, and which one is settled by the caller's code,
or the hardware's documentation - not by which was written
first. Fix it upstream in the one that is wrong; a game project that works
around a divergence locally has hidden a bug from the next game.

**Keep the reference run cheap enough to use.** The Python machine is slow -
single-digit frames a second while a game writes planar video memory - so
script it to the point of interest, skip intros with keys, and compare there,
rather than expecting it to keep pace.

### Tracing a fault to its routine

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

### Comparing frames, and what makes two right frames differ

The three-image comparison of *When a comparison differs* applies unchanged.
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

### Traps that cost real time, 32-bit

Each of these was a wrong belief first. The loader and the machine:

- **An LE's data-pages offset counts from the start of the file**, the `MZ`
  stub included, not from the LE header. Every page landed 0x2A50 bytes off
  and the entry point disassembled as garbage.
- **The LE's object bases are preferences.** Code at 0x10000 and data at
  0x80000 sit inside the megabyte the extender keeps for DOS and the VGA, and
  the game clears the screen at `ds:[0xa0000]`. Relocate every object above
  it, by one delta, and let the fixups make the addresses agree.
- **Write only the objects into memory.** A flat image is zero below the
  first object; copied from linear 0 it wiped the BIOS data area, a sound
  driver read the CRTC base port as 0 and polled port 6 for a retrace.
- **The first 64 KB cannot be mapped by a process, and games use it.** A
  store through a null pointer lands in the interrupt vector table under
  DOS/4GW and harms nothing. The runner keeps a buffer for those addresses
  and the native build decodes the faulting access into it.
- **The PSP names the environment by selector, and the CPU backend chooses
  the selectors.** A PSP built before the backend had chosen them held 0;
  every `getenv` failed, and the only symptom was a game with no sound,
  because that is what it did without its configuration variable.
- **A DPMI client's default handlers are 32-bit**, entered and left with a
  32-bit frame and `iretd`. A game's timer handler chains to the previous
  INT 08h; a 16-bit stub there mis-pops the frame.
- **Software `int nn` and CPU exceptions arrive at one Unicorn hook with one
  number.** `int 10h` reads as exception 16. Look at the two bytes behind
  EIP: a software interrupt leaves its `cd nn` there.
- **Unicorn starts the x87 control word at zero** - single precision, every
  exception unmasked. Set 0x037F.
- **`uc_reg_read` of a 16-bit register fills two bytes.** Read into an
  uninitialised `uint32_t`, a segment came back with garbage above it and a
  comparison with a sentinel address never matched.
- **Write back only what a service changed, from inside a Unicorn hook.**
  Writing EIP from a hook is a jump and flushes the translation state; done
  for every `int 21h`, a third of a million a second during a delay
  calibration, it corrupted the guest's stack at random.
- **Unicorn's timeout is too coarse to pace a timer.** Its thread woke 83
  times a second against a 140 Hz interrupt and the game, checking its own
  timer, exited. End slices from a block hook that reads the clock - **and
  exempt a nested run from that hook.** A handler run to its `iretd` from C,
  after the slice's deadline had passed, was stopped at its first check,
  reported as "did not return", and the instruction pointer restored into the
  middle of it.
- **A real-mode call cannot run inside the hook that asked for it.** An
  interrupt arriving meanwhile goes to the game's protected-mode handler, on
  the 32-bit core, which cannot be re-entered from its own hook. Defer the
  call to the end of the slice.
- **A real-mode call needs the hardware to keep running.** A driver's
  interrupt test starts a four-byte DMA transfer and waits for the IRQ; with
  the card clocked only between the 32-bit core's slices, nothing arrived,
  each attempt timed out after half a second, and no playback ever started.

The hardware:

- **A word `out` is two byte `out`s.** `out dx, ax` to 0x3C4 is `outpw()`:
  index in AL, data in AH. Taking the low byte only left the map mask alone
  and every plane's pixels went to plane 0.
- **A BIOS mode set reprograms the card.** A game unchains mode 13h for its
  menus, sets mode 13h again for the race and draws linear, trusting the BIOS
  to have chained it back.
- **The VGA's registers must read back as the BIOS left them.** A game that
  unchains by reading a register, changing a bit and writing it back gets
  whatever the model returns for the bits it did not change.
- **A write to several planes at once cannot be recovered from a copy.** The
  native build maps one plane at A000; for a mask naming several, a scratch
  copy diffed afterwards loses a store of the value already there - a clear
  to zero over zeros. Make the window inaccessible and decode each store.
- **An 8237 loads its current registers with its base registers.** A game
  that repoints the DMA channel at its other buffer on every block, without
  restarting the DSP, plays one buffer for ever on a model that reloads only
  on auto-init.
- **The in-service bit is set before the handler's first instruction.** A
  sound driver's IRQ 7 handler reads the PIC's in-service register on entry
  to tell a real interrupt from a spurious one; a PIC that answers 0 makes
  every interrupt a phantom. And where a handler is run to completion inside
  the delivery, setting the bit *after* delivering sets it after the
  handler's own EOI: it then never clears, and no timer tick is delivered
  again.
- **The Sound Blaster Pro's stereo switch is a mixer bit, and it halves the
  rate.** The time constant then counts bytes, not frames.
- **INT 2Fh with nothing installed returns the registers unchanged.** A game
  polling for a CD-ROM that is not there is answered correctly by doing
  nothing - which is not the same as an unanswered service, and has to be
  told apart from one in the log.
- **A mouse driver's registers are 16 bits.** The game's wrappers pass 16-bit
  values in 32-bit registers; a model reading whole ECX and EDX read garbage
  above them.
- **The timer's rate depends on what is installed.** One game ran the PIT at
  140 Hz with its sound driver loaded and at its own rate without. Two runs
  that disagree about the divisor may differ only in whether the card was
  found.

The native build:

- **Signals are per thread, and a new thread inherits the mask.** The window
  thread blocks the timer signal so that it never sees it; the game's thread,
  created afterwards, inherited the block and received no ticks at all.
- **Ring 3 does not fault on `popfd` or `iretd`, and does not let them change
  IF.** The interrupt flag has to be a model. The first time a `cli` section
  runs it is single-stepped, and the instruction that ends it is patched to
  trap from then on. Stepping every time made a mixer that runs thirty
  thousand instructions with interrupts off take sixty milliseconds a block.
- **Never take the patch sites from the static map.** A jump table's first
  byte decodes as `popfd`; patching it sent the game into the middle of an
  instruction. Sites are found by running them.
- **Patch an instruction after it has run, not while stepping to it.**
  Patched before, the `popfd` being stepped to never executed, the stack was
  four bytes out, and a `ret` went to address 0x20.
- **Deliver an interrupt only into the game's context.** A signal can
  interrupt the fault handler's own tail on the alternate stack; an interrupt
  delivered there runs the game's handler on that stack, and the next nested
  fault's frame lands on it.
- **The audio device's callback is the card's clock.** Producing samples from
  the timer signal was choppy - the signal reaches a busy thread with gaps of
  50 to 400 ms. The device asks for samples; the DMA model advances by that
  many; a finished block raises the IRQ on the game's thread. *Sound came
  from an interrupt* in the 16-bit traps is the same lesson.
- **With no audio device, something else must clock the card** - and any
  stand-in for it - or a headless run measures a game whose sound never
  advances.
- **Logging from the game's thread can stop the game.** Enough output from
  the fault handlers fills a pipe, blocks the thread, and its timer with it.
  File-by-file logging is opt-in.

The surroundings:

- **Another compiler or `ld` first in `PATH`** builds a 32-bit binary that
  cannot load the system's 32-bit libraries. The runner's makefile names the
  system's own.
- **A Unix socket's path is short** - about a hundred bytes. A long absolute
  path fails to bind; use a relative one.
- **zsh does not split `$cmd` into words.** A command line kept in a variable
  runs as one word.
- **A run put in the background of a command that then returns is killed
  with it**, and leaves a log that stops mid-run and reads as a hang. `wait`
  for it in the same command.

## The shared toolchain: `dos_emulator`

The Python tooling is **not per-game**, and neither is the C runner that hosts
32-bit games. Both live in <https://github.com/borancar/dos_emulator> and are
maintained across projects. Part of the job on any reconstruction is noticing
what is generic and pushing it upstream, so the next game starts with a
working emulator instead of a blank file.

**What belongs upstream** — anything that does not name a specific game:

- the DOS/BIOS shim: INT 21h/16h/33h, the IVT, the PSP, the read-only overlay
- the CPU wrapper, and executable recovery (EXEPACK, LZEXE, PKLITE)
- video: CGA/EGA/VGA modes, palettes, retrace, the text-mode renderer and its
  code-page tables
- input, timing, the machine snapshot format, the deterministic key driver,
  the control socket and its debugger verbs
- the cycle-cost model, the disassembly and code-mapping helpers, the
  differential-verify scaffolding

- for 32-bit games, the C runner: the LE loader, INT 21h and DPMI as DOS/4GW
  presented them, the VGA, the PIC, PIT and keyboard, the Sound Blaster,
  MSCDEX, both CPU backends, the Lua control, and the tools that map an
  address to a routine

**What stays local** — anything keyed to one game: its memory map, routine
names, handler tables, sync-point offsets, its bot, its level formats. For a
hosted 32-bit game that is one small C file describing it to the runner - its
executable, environment, sound card, disc - plus any hook that is its alone (a
stand-in for one library's sound driver), its Lua scripts with their
coordinates, and its names file.

**Subclass, don't fork.** Local derivations subclass the upstream classes and
override what differs. If you find yourself copying an upstream file to change
three lines, that is the signal that upstream is missing an extension point —
add the hook, the optional parameter or the overridable method *there*, and
subclass here. A forked copy stops receiving fixes the moment it is made.

**Do not break what already depends on it.** Other games' repositories use this
code, and their verification sweeps are the only thing that would catch a
regression.

- Prefer **additive** changes: new methods, new subclasses, new optional
  parameters whose defaults preserve today's behaviour exactly.
- Never quietly change a default that alters existing behaviour. If a
  behavioural change is genuinely right, make it opt-in first.
- If a signature has to change, keep the old form working.
- **Run an existing game's verification sweep against the change before
  pushing.** A port's lockstep run and per-routine sweep are a regression test
  for the emulator as much as for the port — they are the closest thing this
  toolchain has to a test suite, and they are very good at it.

**Depend on it with `uv`, pinned to a commit.** This is the default; do not
hand-roll a venv and a `requirements.txt`.

```toml
# the game repository's pyproject.toml
dependencies = [
  "dos-emulator @ git+https://github.com/borancar/dos_emulator@<sha>",
  "capstone", "unicorn", "pygame-ce", "numpy",
]

[tool.uv]
package = false          # a directory of scripts, not a package
```

`uv sync` builds the environment, `uv run tool.py ...` runs anything, and
`uv.lock` pins *every* dependency, not just the interesting one.

**Pin the emulator to a commit, and mean it.** A game repository's numbers — its
coverage table, its measured frame rate — are measurements taken against a
specific emulator. A measurement whose instrument cannot be named is not
reproducible. So moving the pin is a deliberate act, and the verification sweep
gets re-run afterwards; that is also what stops an upstream change from silently
invalidating a figure someone is about to publish.

**The C runner is consumed as source, at a pinned commit.** A game project's
`hybrid/` directory holds its `game.c` and a five-line makefile that includes
upstream's `src/runner/runner.mk`; the upstream `src/runner/README.md` has the
interface. Point the makefile at a checkout pinned the same way the Python
dependency is - a submodule, or a sibling checkout whose commit `STATUS.md`
names. **Do not copy the runner's files into the project and edit them**: that
is the fork the rule above forbids. The second 32-bit project began as a copy
of the first one's runner, found three bugs in it, and fixed them in the copy;
the original still had all three until the runner moved upstream. A missing
capability is a hook or a service added upstream.

**Reach the emulator through one local module.** Give the game repository a
small adapter — its game directory, its unpacked executable, its code-segment
base, and a command line that defaults to this game — and have every tool
import the emulator *through it* rather than importing upstream directly. When
the shared code moves underneath, there is one file to fix instead of nine.

**When to extract.** Build it locally first, where the real requirements are;
then, once it works, ask of every tool and class: *does this mention an
address, a routine name, or the game's title?* If not, it belongs upstream —
move it promptly rather than letting a pile of generic code accumulate in one
game's repository, which is how the next project ends up copying files.

Keep upstream's own README current as tools are added: what each one is for and
why it exists, in the same style as the per-game `CLAUDE.md` tool table.

## Repository layout: `develop`, and `master` as a subtree

The work and the deliverable want different audiences, and one repository can
serve both without mixing them.

- **`develop` is the default branch and holds everything**: the emulator, the
  disassembly tooling, the verification harness, `docs/`, `CLAUDE.md`,
  `STATUS.md`, and the reconstruction in a subdirectory (`reconstruct/`).
- **`master` holds only the reconstructed code**, published with
  `git subtree`. Someone who wants to build and play the port clones it and
  gets a small tree with no emulator, no Python, no research notes.

For a hosted 32-bit game the deliverable directory is `hybrid/`,
and it has a complication a transcription does not: it builds against
upstream's runner sources, which a subtree of that one directory does not
contain. Nobody has published one this way yet. Until a project settles it,
the honest choices are a pinned copy of upstream's `src/runner/` and
`third_party/lua` kept *unedited* under the project's `hybrid/`, with
the commit recorded beside it, or a subtree README that says which commit of
`dos_emulator` to check out next to it. Decide before the first push, since
the split cannot be changed afterwards.

```sh
git push origin develop
git subtree push --prefix=reconstruct origin master
```

Do this from the beginning. Retrofitting the split later means rewriting the
subdirectory's history or losing it.

**The split is deterministic, and everything depends on that.** The same
commits over the same prefix produce the same hashes every time, which is the
only reason each update *fast-forwards* what is already published instead of
replacing it. So it has to keep being done the same way: a different prefix, a
`filter-branch`, or a hand-assembled commit yields different hashes, the next
push needs `--force`, and every clone of the subtree breaks. If you ever need
to look before you leap, do the split as its own step and check it:

```sh
git subtree split --prefix=reconstruct -b master-split
git merge-base --is-ancestor origin/master master-split      # extends, not rewrites
test "$(git rev-parse master-split^{tree})" = "$(git rev-parse develop:reconstruct)"
git push origin master-split:master
```

The tree check is the one that matters. It says the split reproduces
`develop`'s subdirectory **byte for byte**, so the published branch cannot
quietly drift from the tree the harness verified. `master-split` is a
throwaway: it goes stale as soon as `develop` moves, and the next split
rebuilds it.

**Tags live on `develop` and have no counterpart on `master`**, because the
hashes differ - the two histories share messages and content but not identity,
and they never merge. Tag milestones on `develop` and say in the tag what state
the port was in, since a hash on the subtree cannot be pointed at.

**The reconstruction directory gets its own `README.md`**, and it is a
different document from the repository's. The top-level one explains the
project — the reversing, the emulator, the method. The subtree's is read by
someone who has *only* that tree, so it must stand alone:

- what it is and how to build and run it (`make && ./game`)
- what it needs — dependencies, and where it reads the original's data from
- **how it is known to be right**, briefly, with a link back to the `develop`
  repository for the harness and the disassembly notes
- **where it deviates from the original**, deliberately — the timing model, any
  screen not transcribed, any flag removed. A reader of the subtree has no
  `CLAUDE.md` to discover these in, so anything not written here is invisible.
- the licence position for both works, which are not the same work: the game's,
  and the reconstruction's (GPL-2.0-or-later by default). The subtree carries
  its own `LICENSE`: the root's is not in it

**A screenshot would help this README, and it shows the game's art.** Do not add
one unasked: warn the user first, as "Proprietary art and assets stay out"
says. If they want it, it goes in a directory whose notice says it is not under
the GPL, with a `.gitignore` negation for those files only.

## Redistribution

Decide it knowingly. If the authors placed the work in the public domain, carry
**their exact words and any condition attached** ("not for commercial use
without prior agreement") alongside the files. A declaration in a readme is the
authors' word about their own distribution — it is not automatically a licence
grant you can re-publish under, and serving a binary from a web page is broader
distribution than a git repo. When in doubt, ship the port and let it read the
player's own copy at run time.
