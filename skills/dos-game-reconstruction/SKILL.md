---
name: dos-game-reconstruction
description: Reverse-engineer a DOS game binary and reconstruct it as modern C. Use when porting a DOS executable to C/SDL from its disassembly, building an emulator as a correctness reference, transcribing 16-bit assembly routines, or verifying a port against the original. Also use for a 32-bit protected-mode DOS game (DOS/4GW, an LE executable), which is hosted rather than transcribed - its own code run natively with only DOS, DPMI and the hardware rewritten in C. Covers telling the two kinds apart, EXEPACK recovery, layered emulation, differential per-routine verification, frame lockstep, byte-matching reconstruction with the original Watcom compiler, reaching unreached code, cycle-accurate timing, and for 32-bit games the C runner's Unicorn and native builds, fault-to-routine tracing and Lua scripting.
---

# Reconstructing a DOS game in C

Keep two artefacts that check each other: an emulator running the original
binary is the reference, the C port is the deliverable. Trust neither alone.
Call a routine done when the original has been run against it and the two
agreed, never because it looks right on screen.

- Toolchain: `https://github.com/borancar/dos_emulator` (the Python emulator,
  the C runner in `src/runner/`, this skill). Windows games: use the
  `windows-game-reconstruction` skill.
- Detail is under `docs/` beside this file. Read the file for the step you are
  on (table in *Which file to read when*); do not read them all up front.
- When a step teaches something, write it into the matching file under
  `docs/`, keep this file to instructions, and add one line to `CHANGELOG.md`.
- **Send what you learn back.** Check `git -C <dos_emulator> remote get-url
  origin`. If it is `borancar/dos_emulator` and you can push (the owner's own
  sessions), commit and push straight to `master`: no branch, no pull request.
  Anyone else: open a pull request as `CONTRIBUTING.md` (beside this file)
  describes.

## First: which kind of DOS program

Settle this before anything else.

```sh
xxd -s 0x3c -l 4 GAME.EXE         # e_lfanew: where a newer header would be
strings -n 6 GAME.EXE | grep -i -m5 'dos/4g\|watcom\|pmode\|causeway\|phar lap\|go32'
ls | grep -i 'dos4gw\|pmodew\|cwsdpmi'
```

| after the `MZ` stub (the two bytes at `e_lfanew`) | kind | do |
|---|---|---|
| nothing sensible, or an offset past the end of the file | 16-bit real mode, plain `MZ` | the 16-bit sections below: transcribe |
| `LE` (search for `LE\0\0` too: a bound extender hides it behind a second stub) | 32-bit under DOS/4GW | *32-bit: host the original code* |
| `NE` | 16-bit protected mode | not covered: say so |
| `PMW1`, `LX`, `P3`, `3P`, COFF behind `go32` | 32-bit, another extender | the 32-bit approach applies, the C runner does not load it: say a loader is needed first |

- Confirm with the run-time banner (`WATCOM C/C++32 Run-Time system` is 32-bit;
  Turbo C, Borland C++ or Microsoft C with no `LE` is 16-bit) and by decoding
  the entry as 16-bit and as 32-bit: only one reads as code.
- Do not treat a 32-bit game as 16-bit because it loads a real-mode sound
  driver (Miles' `.DIG`, `.MDI`). That is IO.
- Details and edge cases: `docs/which-kind.md`.

## Project scaffolding

Both kinds. Create at the start, without being asked. Read `docs/project-setup.md` and
`docs/licensing.md` once, then:

- **Formatting, before the first C file.** Copy `clang-format` (beside this
  file) to `.clang-format` at the root. Copy `clang-format-off` to
  `.clang-format` in `third_party/` and in every directory of transcribed code
  laid out to mirror the listing. A directory published as a `git subtree`
  carries its own copy. Never replace a `.clang-format` the project has: ask.
  Reformat existing files only when asked, as a commit of its own.
- **`CLAUDE.md`** from `templates/CLAUDE.md` (fill `<...>`), only if the
  project has none. **Then leave it alone**:
  do not edit it to report progress, findings, tools, conventions or traps.
  Change it only when the user asks.
- **Report in the repository's own files**: status in `STATUS.md`, everything
  learned in `docs/`. A convention goes in `docs/conventions.md` with its
  reason as it is adopted; a tool in `docs/tools.md`. Start both from
  `templates/`, and in `conventions.md` delete the block for the other kind.
- **`STATUS.md`** from `templates/STATUS.md`. **It opens with the table**,
  directly under the title: functions and bytes, with shares, in total and in
  each state. A script in `tools/` writes it (`--write`, between its heading
  and its end marker); never type the numbers, and run it in every change that
  moves them. Below it: Done (what was checked, not what was written), Open,
  Next and Deferred. Date it, record retractions, name the variant ported and
  the non-goals.
- **`docs/`**: what the program is (addresses, formats, structures), argued
  back to bytes. Mark each claim confirmed or inherited.
- **Licence**: GPL-2.0-or-later unless the project states another (then ask).
  `LICENSE` (GPL v2 text), a README section saying "version 2 or (at your
  option) any later version" and what the licence does not cover. Your tools
  carry the SPDX line; reconstructed files carry a provenance header and no
  licence line.
- **The game's content stays out of the repository.** Files, extracted or
  converted assets, screenshots, captures, snapshots, tables pasted into `.c`
  files, traced replacements. Read it at run time from the player's copy,
  commit the extractor, set up `.gitignore` before the first extraction, and
  check `git status` before every commit. If something of the game's would go
  in, stop and tell the user first.
- **Branches**: `develop` (default) holds everything; `master` holds only the
  deliverable directory, published with
  `git subtree push --prefix=reconstruct origin master`. Do it from the first
  push and always the same way. The deliverable directory has its own README
  and `LICENSE`. For a 32-bit game the directory is `hybrid/`; decide how it
  reaches the runner sources before the first push.
- Put deliberate non-goals in the port as no-ops with a comment saying why, and
  keep them out of the verifier's dispatch.

## 16-bit: the rules

Each rule has its reasons and worked examples in the file named. Read that file
before the first time the rule applies.

1. **Transcribe. Do not implement.** If the original has a routine for it, read
   that routine. Do not write what you believe it does. The only exception is
   IO (the card, the PIT, the DAC, the disk, the mouse driver, the key matrix).
   `docs/transcribing.md`
2. **The file that talks to the host contains no routine the binary has an
   address for**, and the game file contains no host API. Grep both after
   moving anything.
3. **Transcribe the visible behaviour, not the hardware mechanism**: state the
   rule as "this pixel becomes that value" without naming a register. Read the
   mechanism first: the number and order of passes, and what each register is
   computed from, can change the result.
4. **Stop and read the routine** when a comment explains a mechanism instead of
   citing an address, says "the original probably", or the function's shape is
   a convenience the caller wanted.
5. **Stub an `int NN` the port cannot answer; never drop it.** Make it a named
   primitive in the IO file, and record the deviation in its comment, the
   verifier's `deviation=` and `STATUS.md`.
6. **When unsure what a field holds, break on it and look at the value**, in
   the port (gdb) and in the original. `docs/pointers.md`
7. **Far pointers**: the two words (`struct far_ptr`) where the pair is stored
   in guest memory, compared, or stepped without renormalising; a host pointer
   where it is only dereferenced. Convert in two passes, at the moment the pair
   is read out. `docs/pointers.md`
8. **A record read by offset is a struct**, its size and field offsets
   asserted. Name a field for what the code does with it.
9. **`stdint` types only; a register keeps its width** (`SI`, `DI` are
   `uint16_t`, `AL` is `uint8_t`). `char` only for strings.
   `docs/c-conventions.md`
10. **Hex for addresses, decimal for quantities.** Apply it as each routine is
    written.
11. **SDL3 for the window, input and sound, always.** One display path; the
    port opens the game by default; grab the mouse (relative mode) and release
    it on Ctrl+Alt and on exit.
12. **One way out, in the IO layer, from the first day**: one function calling
    `_exit`, reached from every quit event and from a `SIGINT`/`SIGTERM`/
    `SIGHUP` handler. Transcribed loops are not taught about windows.
13. **Lay a packed struct over the image**, generated from a table, every
    field's offset asserted. No `#define` per address.
14. **Mirror the original's translation units**: functions in address order,
    plus exactly two files the original lacks, an IO file and a harness file
    (linked into the core). `docs/port-layout.md`
15. **Every routine and every transcribed table carries its address in the
    comment directly above it**, enforced by a provenance check in the test
    target with three outcomes: transcribed, ours, neither (fails).
16. **`main.c` starts the game and nothing else**; developer flags go in
    `devmain.c`, a second binary, which `tools/` calls.
17. **Track cited, transcribed and verified separately**, and measure depth
    (bytes of original per line of C), not only presence.
    `docs/verifying.md`
18. **Every check first establishes that the run happened**: exit status and a
    greppable abort banner. Build a sanitizer target and keep it compiling.
19. **Keep the build at zero warnings** with `-Wshadow` and `-Wunused`; grep
    for `warning:`.
20. **Do not compare against DOSBox, or propose it, unless the user asks.**

## 16-bit: the order of work

1. **Find what is already known**: the game's shipped documentation, the
   ModdingWiki, existing extractors and ports, fan communities. Treat it all as
   hypotheses to check against the bytes. Leaked source: names and organisation
   only, provenance marked. `docs/recon.md`
2. **Pick one binary** (VGA, then EGA, then CGA; check which mode it really
   sets). Unpack it by running its own stub under the emulator at a high load
   segment, and prove the unpack by round trip.
3. **Identify what built it** (count `push bp / mov bp,sp`; banners, calling
   convention, memory model, runtime fingerprints) and record it in `docs/` and
   `STATUS.md`. Compiled: carry `near`/`far`/`huge` as tags
   (`docs/pointers.md`) and find the translation units
   (`docs/port-layout.md`).
4. **Map the code** by recursive descent from the entry point, seeded with
   every handler table the game dispatches through.
5. **Build the emulator by subclassing `dos_emulator`**, pinned to a commit
   with `uv`, reached through one local adapter module. Host files read-only,
   guest writes in an in-memory overlay. Push what is generic upstream.
   `docs/toolchain.md`
6. **Transcribe** as structured C that reads as a game, under the rules above.
   `docs/transcribing.md`, `docs/port-layout.md`, `docs/c-conventions.md`
7. **Verify per routine**: stop the emulator at the routine's entry, capture,
   let the original run to its return, capture, run the C on the first capture,
   diff image, video memory, registers and return value. Compare against what
   the original composes in memory where it builds one. `docs/verifying.md`
8. **Lockstep the whole program**, video memory byte for byte every frame, with
   a sync point in every loop: intros, results, endings and menus too.

## 16-bit: the loop

Work autonomously until the coverage tool says every reachable routine is
transcribed.

1. Re-run the code map and the coverage tool. Derive the remaining list every
   pass; never work from a remembered one.
2. Take the next untranscribed routine. Disassemble it, transcribe it, wire it
   into the verifier's dispatch.
3. Verify it if any reachable state calls it. If none does, say so in
   `STATUS.md`; do not count it as done.
4. Repeat from 1.

- Do not stop to ask permission to continue, to summarise, or because the
  remaining routines are hard. Do not call the port done when the transcription
  is.
- With the `ralph-loop` plugin, set a completion promise the coverage tool can
  settle. Never emit a false completion.
- Involve the user only for: behaviour the emulator cannot settle; a scope
  decision; anything outward-facing or hard to reverse (publishing,
  force-pushing, deleting captures); a state nothing automated can reach.

To reach a state (`docs/verifying.md`, *Reaching the state*): stop on a rule,
not a frame; poke to fast-forward; give the guest a real allocator; bias the
RNG tables in the snapshot; chain snapshots; drive input from the guest's own
cue or over `--control-socket PATH` (`status`, `key`, `snap`, `break`, `regs`,
`read`, `stack`, `disasm`).

For timing (`docs/verifying.md`, *Timing*): measure the original in cycles
under the emulator, watch for compensation loops, pace the port on an absolute
clock.

## When something differs

1. Write three images and look at them before reading the score:
   `<name>-original.png`, `<name>-port.png`, `<name>-diff.png` (each side
   through its own palette, differing indices in magenta, agreement dimmed,
   cropped and scaled nearest-neighbour). `docs/comparing-pictures.md` has the
   tool and a PNG writer.
2. When a composed screen is nearly right, log the video-hardware writes and
   attribute each write to the instruction that made it. Do not fit models.
   Test keyed against opaque per sprite. A blit source in anonymous memory is a
   scratch buffer: find what writes into it.
3. When a screen matches perfectly, count the port's parameters against the
   original's variables.
4. Look the symptom up in `docs/traps.md`: read its *Read this first* header
   (rules and symptom table), then the one section. Do not read it whole.
5. When a difference survives every hypothesis about the port, doubt the
   reference.

## 32-bit: host the original code

Read `docs/hosting-32bit.md` before starting. The game's own code runs as it
is; write only what it asked of DOS, DPMI and the hardware. Transcribe nothing
at this stage, and claim nothing about what any routine does.

1. **Start in the C runner** (`dos_emulator/src/runner`, interface in
   `src/runner/README.md`), not in the Python emulator. Put the game's side in
   `hybrid/`: `game.c`, a makefile that includes upstream's `runner.mk` from a
   checkout pinned to a commit, a README. Never copy or edit the runner's
   files. The runner loads `LE` only and runs on x86 Linux only; a 16-bit
   game stays with the Python emulator.
2. **Bring the game up in the Unicorn build** with `<PREFIX>_STRICT=1`.
3. **For each `[unhandled]` report**: find who asked
   (`tools/trapmap.py log`), read that routine far enough to know what it
   expects back, answer it (upstream if any DOS/4GW game could ask it, behind a
   hook in the project if it is this game's alone), run again.
   `tools/codemap.py --ints` previews the list.
4. **Answer only what has been asked.** Unanswered stays loud: failed, reported
   and listed. A refusal is listed too.
5. **A real-mode driver**: run the real one on the Unicorn build's 16-bit core,
   map its surface (`<PREFIX>_RMTRACE`), write a stand-in as IO behind the
   real-mode-interrupt hook, check it against the real one per call.
6. **Reach states with Lua** (script file or socket shell): `wait_open`,
   `wait_until`, not fixed waits. Keep the scripts in the project.
7. **Then the native build**, for timing, sound and feel. Reproduce its faults
   under the Unicorn build; one that does not reproduce there is a bug in the
   native backend, fixed upstream.
8. **Check against the Python `FlatMachine`** at deterministic points (an
   address reached, a file opened, a variable's value): a frame, a memory
   range, the service census. Measure run-to-run variation on one machine
   first. A divergence between the two machines is a bug in one: fix it
   upstream.
9. **Trace a report's address to its routine** with `codemap.py` and
   `trapmap.py`; keep one address space (linear, after loading) and a names
   file in the project.
10. **State in `STATUS.md` which claim holds for which part**: loads; each
    screen reached by script in both builds; no unanswered service; agrees
    with an independent machine; played by a person.

On a symptom, read the header of `docs/traps-32bit.md` and go to its section.

## The byte-match loop

For a hosted 32-bit game whose C is to compile back to the original's bytes
with the original compiler. Run on one Watcom game so far. A match shows bytes,
not that names, types, prototypes or behaviour are right. Before the first
function, read the header of `docs/byte-matching.md` (*Read this first*: tags,
rules, symptom table). Do not read that file whole: go from the table to a
section, or grep for the instruction pattern. Hand a matching agent that header
and these rules.

1. **Fix the compiler first**: the release whose libraries the linked runtime
   equals (library fixups masked), then CPU switch, calling convention and
   optimisation letters, tested on the game's own functions. Check the
   compiler's files by hash. Repeat the sweep over everything reconstructed as
   it grows, one translation unit at a time.
2. **Write the judge before the C.** It compiles one unit and compares each
   function: bytes with linker fields masked, each field's target by name, jump
   tables entry by entry, and the length. It refuses inline assembly and code
   bytes. **Only its `MATCH` counts**; no agent's report does. Give every
   difference it masks a check that the targets agree
   (`docs/byte-matching.md`, *Method*). A jump into another function whose
   distance differs may count where it lands at the original's offset in the
   original's function, only while that function is `MATCH`; list such matches
   apart. Any change to what the judge accepts is the user's decision.
3. **Write the matcher's rules into the project** before the first job: what it
   may edit (its unit, the names file, the findings), no version control,
   behaviour first, typed structs, no subscript past its bounds, `volatile`
   only with both sides' accesses shown, and every rewrite that did not reach
   `MATCH` undone. **No lever** (*Levers that are not source*) is allowed by
   default: for each form an agent wants, ask the user, apply it only where the
   answer says, and count every match that uses or depends on it apart.
4. **Split the work in three.** One decompiler agent reconstructs a batch from
   the disassembly (read with the `kuna-decompiler` skill) into a new unit file
   and queues it. **One** matcher takes the queue; a queued unit is its alone
   until the job is reported done. The matcher never commits or stages.
5. **A third party verifies and commits.** Run the judge over every unit of the
   staged tree and of `HEAD`, each from its own copy, and compare per address:
   no `MATCH` lost, no function missing, no unexpected status. Check that the
   matcher changed nothing it may not, and read its diff for experiments left
   behind, flag lines changed and levers. Do this after merges, shared-header
   edits and flag changes too. For every function that newly matches, also
   through another one's change, recheck the comments that say what differs,
   in it and in the functions that jump into it.
6. **On a mismatch**, re-read the disassembly, run the judge's instruction
   diff, find which bytes differ, then look the symptom up in
   `docs/byte-matching.md` before changing the C. Try your flags' entries
   first, others as hypotheses. Where no spelling moves a register, a slot or
   an order and the compiler runs natively, stop it under a debugger, force
   the decision, find the smallest set that matches, and derive the source
   property from it (*Reading the compiler's decisions*). Nothing forced is
   committed.
7. **Join translation units as jumps show them**: a jump into the middle of
   another function puts both in one object. Compare every function before and
   after. Before parking a unit's small misses, join its files in a scratch
   copy, and cut that copy where it keeps the original's shared tails. A form
   that matches only in a cut or joined copy is recorded as kept, not matched,
   and is not counted.
8. **Experiment on copies.** Flag sweeps, joins and permutations never run in a
   tree another agent is editing, and agents sharing a tree never check out,
   restore or stash its files. Search in cut-down units (one body kept), judge
   the best in the whole file. Run every search under a memory cap, with a
   worker limit shared by all agents, and wait on a PID, not `pgrep -f`
   (*Traps in running the work*). A rewriter that splits a statement adds
   braces.
9. **Count with a script** from the judge's output into `STATUS.md`: matched,
   reconstructed but not matched, not reconstructed, and under them, by name,
   the matches that depend on a jump's offset, a placeholder or a lever the
   user approved. Say that matching is not running the function against the
   original.
10. **Record every matching idea in `docs/byte-matching.md`**, not in this
    file: failures and reversals too, tagged and with a status
    (`CONTRIBUTING.md`, *Rules for a byte-matching entry*). Search the history
    for a later revert first.

Worms' repository (not part of this skill) has one working set to copy from:
`tools/bytematch.py` (the judge), `tools/matchq.py` (the queue), `tools/wcc.py`
(runs the Watcom compiler on Linux through `tools/pe_run`, its PE loader, under
which `gdb` can stop the compiler), `tools/statustable.py` (the counts),
`docs/bytematching.md` (the matcher's rules) and `docs/units.md` (translation
units).

## Which file to read when

| when | file |
|---|---|
| Deciding 16-bit or 32-bit; an odd header or extender | `docs/which-kind.md` |
| Creating the project: formatting, what goes in `CLAUDE.md`, `docs/` and `STATUS.md`, `develop` and the `master` subtree, the subtree README | `docs/project-setup.md` |
| Licence, the game's assets, a screenshot, redistribution | `docs/licensing.md` |
| Steps 1 to 4: prior knowledge and leaked source, choosing and unpacking the binary, identifying the compiler, the code map | `docs/recon.md` |
| Step 5; adding to or depending on `dos_emulator`; what is upstream and what is local | `docs/toolchain.md` |
| Before the first routine; when tempted to write instead of read; the autonomous loop; a dropped `int`; a screen fitted from geometry | `docs/transcribing.md` |
| A `seg:off` pair, a field of unknown meaning, a record read by offset, a mechanical pointer rewrite, the `near`/`far` tags | `docs/pointers.md` |
| Deciding which `.c` file something goes in; the provenance check; `main.c` and `devmain.c` | `docs/port-layout.md` |
| Types and widths, SDL3, the way out, the mouse grab, the packed struct over the image | `docs/c-conventions.md` |
| Steps 7 and 8; coverage numbers and tools; reaching a state; the control socket; timing | `docs/verifying.md` |
| A picture differs: the three images, the diff tool, hardware-write attribution, keyed or opaque, scratch buffers | `docs/comparing-pictures.md` |
| A symptom in a 16-bit port or its checks (header first, then one section) | `docs/traps.md` |
| A 32-bit game: the runner, the two builds, the service loop, real-mode drivers, Lua, the second machine, fault tracing, frame comparison | `docs/hosting-32bit.md` |
| A symptom while hosting a 32-bit game (header first, then one section) | `docs/traps-32bit.md` |
| Byte-matching a hosted game's C with Watcom: a function differs, flags, translation units, the judge (header first, then one section or grep) | `docs/byte-matching.md` |

## Where things live

| | |
|---|---|
| Emulator, runner and this skill | `https://github.com/borancar/dos_emulator` (`README.md`, `STATUS.md`: what is exercised and by which game) |
| C runner interface and switches | `src/runner/README.md`, `src/runner/game.h`, `src/runner/runner.mk` |
| Runner tools | `src/runner/tools/` (`codemap.py`, `trapmap.py`, `compare_frames.py`, `leimage.py`, `luash.py`) |
| C formatting configs | `clang-format`, `clang-format-off` (beside this file) |
| Starting text: `CLAUDE.md`, `STATUS.md`, `docs/conventions.md`, `docs/tools.md` | `templates/` |
| Byte-matching ideas, tagged by compiler and flags | `docs/byte-matching.md` |
| A worked judge, matcher queue and compiler wrapper | the Worms repository: `tools/bytematch.py`, `tools/matchq.py`, `tools/wcc.py` |
| Snippet check for this skill | `uv run python skills/dos-game-reconstruction/check_snippets.py` |
| Changes to this skill | `CHANGELOG.md` |
| How to contribute | `CONTRIBUTING.md` |
