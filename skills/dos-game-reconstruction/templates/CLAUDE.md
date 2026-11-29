# Working on this repo

<GAME> (<studio>, <year>, DOS, <16-bit real mode | 32-bit DOS/4GW>),
reconstructed against an emulated original. This file is **how to work on
it**: tools, conventions, and the traps that change what you do. Facts about
the game go in `docs/`.

- **Status goes in `STATUS.md`**: what is proven, what is open, what is next,
  with measured numbers the sweep writes. Update it in the change that makes it
  untrue, and record retractions.
- **Findings go in `docs/`**: addresses, data formats, structures, file
  layouts, argued back to bytes; each claim marked confirmed or inherited.
- Write a convention in here when it is adopted, with its reason.

## Layout

| | |
|---|---|
| `reconstruct/` (16-bit) or `hybrid/` (32-bit) | the deliverable; published to `master` with `git subtree`; own `README.md` and `LICENSE` |
| `tools/` | the emulator adapter, the code map, coverage, the verifier, the diff tool |
| `docs/` | findings |
| `<game directory>` | the player's copy of the game. Not in the repo. |
| `https://github.com/borancar/dos_emulator` | the shared emulator and C runner, pinned to commit `<sha>` |

## Tools

| tool | what it is for |
|---|---|
| `<tools/codemap...>` | <the code map: recursive descent seeded with the handler tables> |
| `<tools/coverage...>` | <cited, transcribed, verified; depth as well as presence> |
| `<reconstruct/tests/provenance.py>` | <every function has an address or says it is ours> |
| `<tools/diff_png.py>` | <original, port and diff images> |

## Standing rules

- **Transcribe; do not implement.** If the original has a routine for it, read
  the routine. Writing our own is right for IO and nothing else. The port is
  structured C that reads as a game, checked against the emulator rather than
  assumed.
- **Licence: GPL-2.0-or-later**, stated in the README. Reconstructed files
  carry a provenance header naming the binary and no licence line; our own
  tools carry the SPDX line.
- **Nothing of the game's goes in the repository**: no files, extracted
  assets, screenshots, captures, snapshots or tables pasted into source. Read
  it at run time from the player's copy.
- **The emulator is shared.** What does not name this game goes upstream to
  `dos_emulator`; what does stays here as a subclass or a hook. Moving the pin
  means re-running the verification sweep.
- Where a name or a type is a guess, say so.

## Conventions, 16-bit transcription (delete for a hosted 32-bit game)

- **`stdint` types only.** Every value has a width the original depended on:
  `int16_t` says "this truncation is the `imul`'s" and `short` does not.
  `char` only for strings.
- **`SI` and `DI` are `uint16_t`, byte registers are `uint8_t`.** Where a
  routine transposes what the original does in a register, the C carries that
  register's width. A wider type passes every test until something overflows.
- **SDL3 for the window, input and sound**, never a platform-specific library
  and never as an optional path beside a file writer. The port shows a screen
  by default.
- **One way out, in the IO layer.** Closing the window and Ctrl+C both end the
  process immediately, through a single function called from every quit-event
  site and from a signal handler, using `_exit` so a registered teardown does
  not run twice. Transcribed loops leave on the keys the game gives them and
  are not taught about windows.
- **Addresses are image offsets unless written `seg:off`**, and every
  transcribed routine and every transcribed table carries the one it came
  from, as a comment directly above the thing itself.
- **Hex for addresses, decimal for quantities.** A row, a column, a width, a
  pixel count, a scan line and a padding length are counts.
- **A cited address is not a transcribed routine.** `<depth tool>` measures
  how much of a routine came across; `<provenance tool>` measures presence.
  <What shipped broken because nothing measured depth.>
- **The `.c` files mirror the original's translation units**, functions in
  address order. A boundary added for porting (the IO file, the harness file)
  says so in its header.
- **Pointers.** Convert in two passes: every pair a `struct far_ptr` first,
  then lift parameters, returns and locals to host pointers. Stored types
  (`dg_near_t`, `struct far_ptr`) stay only where memory is compared with the
  original's. File with `dg_near(base, p)`, `dg_far(base, p)`, `far_of(p)`,
  `far_stepped(from, p)`; read back with `dg_near_ptr(off)`, `dg_far_ptr(fp)`.
- **When unsure what a field holds, break on it** in the port and in the
  original before naming or typing it.
- **A record read by offset is a struct**, its size and field offsets
  asserted.

## Conventions, hosted 32-bit game (delete for a 16-bit transcription)

- **Nothing in `hybrid/` is a transcription of a routine in the binary.** A
  replaced piece (a 16-bit sound driver) is IO, written from its observable
  surface and checked against the real one per call.
- **The runner is upstream's, unedited**, at the pinned commit. A missing
  capability is a hook or a service added upstream.
- **Answer what the game asked, and nothing else.** An unanswered service
  stays loud; each entry left in the report is a written-down decision.
- **Addresses are linear addresses after loading**, everywhere.
- **Both builds.** A change is taken through the scripted runs in the Unicorn
  build and the native one.
- Lua scripts live here, with their coordinates explained. The names file is
  our reading of the binary; a guess says it is a guess.

## Where findings live

| topic | file |
|---|---|
| the binary: variant, packer, compiler, memory model | `docs/<...>` |
| memory map, handler tables, data formats | `docs/<...>` |
