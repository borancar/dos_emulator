# Contributing to the dos-game-reconstruction skill

The skill and the toolchain it drives live in one repository:
https://github.com/borancar/dos_emulator (the skill under
`skills/dos-game-reconstruction/`). If you used the skill on a game and it
taught you something, send it back as a pull request.

This file is for people other than the repository owner. The owner's own
sessions (origin is `borancar/dos_emulator`, with push access) do not open pull
requests: they commit and push straight to `master`.

## What to send

| you found | put it in |
|---|---|
| a trap that cost real time in a 16-bit port or its checks | `docs/traps.md`, in the section for the symptom; a row in its symptom table if none fits |
| a trap while hosting a 32-bit game | `docs/traps-32bit.md`, in its section |
| a new way to reach a state, drive input or measure something | `docs/verifying.md` (*Reaching the state*, *Timing*), or `docs/hosting-32bit.md` for the runner |
| a lesson about transcribing, pointers, file layout or C conventions | `docs/transcribing.md`, `docs/pointers.md`, `docs/port-layout.md`, `docs/c-conventions.md` |
| a lesson about comparing pictures or the diff tool | `docs/comparing-pictures.md` |
| a source shape, flag, method or comparer trap that moved a byte match, or one that failed | `docs/byte-matching.md`, in the section for the symptom |
| another flag set's or compiler's idea working (or inverting) on yours | the existing entry in `docs/byte-matching.md`: add your tag to its bracket, or one line under it |
| a correction to a step in `SKILL.md` | `SKILL.md`, as an instruction, without the backstory |
| a missing DOS, BIOS, DPMI or hardware service | the emulator or the runner itself (`src/`), with `STATUS.md` updated in the same change |

## Rules for an entry

- State what looked true and what it actually was. Keep the worked example
  concrete: the game, the figures, the instruction or the address.
- Merge with an existing entry where the lesson is the same; do not add a
  duplicate.
- A new file under `docs/` gets a row in *Which file to read when* in
  `SKILL.md`.
- A Python snippet meant to be copied goes in a ```` ```python ```` block, and
  `uv run python skills/dos-game-reconstruction/check_snippets.py` must pass.

## Rules for a byte-matching entry

These replace the first two rules above for `docs/byte-matching.md`.

- Tag it with the compiler build and flags: an existing tag, or a new one. For
  a new tag add a row to the tag table in *Read this first*, and the build to
  *Tags, statuses and figures*. Another release is another compiler, and an
  idea measured under one flag set is a hypothesis under another.
- State the image pattern or symptom and the source shape that produces it, so
  that a grep for either finds the entry.
- Give the evidence: the game, the function's address, and figures where they
  are known. Do not invent figures, causes or generality; mark a guess as one.
- Give it a status: **held**, **kept, not matched**, **number win**,
  **reverted/superseded**, **no effect** or **open**. Say how far it was
  checked: *(match)* or *(record)*, as that file defines them. Check a status
  by running the judge, not by copying a log.
- Before recording a win, check whether it was later undone. Reversals are the
  most useful entries: put them in section 1 with the rule they teach.
- Merge with an existing entry where the idea is the same.
- A lever that is not source goes under *Levers that are not source*, never in
  a themed section as an idea to try. One your project's user approved goes in
  its table of exceptions with the exact scope and what it gained; it stays
  forbidden by default for everyone else.
- A compiler decision read under a debugger names the build it was read in;
  give addresses only as that build's, and the function by its Open Watcom
  name where there is one.

## What not to send

- No game data, strings, tables, executables, disassembly dumps, decompiler
  output, screenshots or captures of copyrighted games. Short instruction
  patterns that illustrate a point are fine.
- No leaked or proprietary source, quoted or paraphrased.
- Nothing game-specific inside `src/`: no addresses, routine names, handler
  tables, paths or `PREFIX_`. That belongs in the game's repository, as a
  subclass or behind a runner hook.

## Opening the pull request

1. Fork https://github.com/borancar/dos_emulator and branch from `master`.
2. Make the change. Keep `SKILL.md` to instructions; detail goes under `docs/`.
3. Add one dated line to `skills/dos-game-reconstruction/CHANGELOG.md`.
4. For an emulator or runner change, follow the repository's `CLAUDE.md`:
   additive changes, a dependent project's verification sweep run before
   pushing, and for the runner both builds. Say which game exercised it.
5. Commit with a subject that starts `Skill:` for skill changes.
6. Open the pull request against `master`:
   `gh pr create --repo borancar/dos_emulator --base master`. Say which game
   the change comes from.

The repository is GPL-2.0-or-later; contributions are accepted under the same
licence.
