# Before transcribing: what is known, which binary, what built it, the code map

Referenced from `SKILL.md`, *16-bit: the order of work*, steps 1 to 4.

## Step 1: find out what is already known, before starting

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

## Step 2: pick the one binary worth reconstructing, recover it, and prove the recovery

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

## Step 3: identify what it was built with, and record it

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

If it was compiled, carry the memory-model keywords as tags from the first C
file on: `pointers.md`, *Carry the memory-model keywords as tags*. The
translation units the compiler left visible decide the port's files:
`port-layout.md`.

Whether compiled or hand-written, put the finding and the evidence for it in `docs/` — and say which
world you are in near the top of `STATUS.md`, because it sets what the project
is aiming at.

## Step 4: map the code before reading it

Hand-written assembly desynchronises a linear disassembly constantly — data
sits between routines, and jumps land mid-instruction. Use recursive descent
from the entry point, **seeded with every handler table the game dispatches
through**. Finding those tables is the single highest-leverage early task: a
game's entity handlers, its cell-value handlers, its menu keys. Everything the
tables reach is code; everything else is suspect.
