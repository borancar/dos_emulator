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

## What not to send

- No game data, executables, disassembly dumps, screenshots or captures of
  copyrighted games. Short instruction patterns that illustrate a point are
  fine.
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
