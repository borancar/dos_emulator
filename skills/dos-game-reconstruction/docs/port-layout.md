# How the port's files are laid out

Referenced from `SKILL.md`, *16-bit: the order of work*, step 6.

## The original's translation units are visible in the layout — mirror them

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

## Every routine carries its address, and a check enforces it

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

## What the game's file holds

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

## `main.c` and `devmain.c`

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
