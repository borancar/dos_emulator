# Working on this repo

<GAME> (<studio>, <year>, DOS, <16-bit real mode | 32-bit DOS/4GW>),
reconstructed against an emulated original. This file holds the
standing rules. **It is not a log: do not edit it unless the user asks.**

- **Status goes in `STATUS.md`**, which opens with the table a script writes:
  then what is proven, what is open, what is next. Update it in the change that makes it
  untrue, and record retractions.
- **Findings go in `docs/`**: addresses, data formats, structures, file
  layouts, argued back to bytes; each claim marked confirmed or inherited.
- **How to work goes in `docs/` too**: read `docs/conventions.md` before
  writing code and `docs/tools.md` before running a tool. Add a convention
  (with its reason), a tool or a trap there when it is adopted or found.

## Layout

| | |
|---|---|
| `reconstruct/` (16-bit) or `hybrid/` (32-bit) | the deliverable; published to `master` with `git subtree`; own `README.md` and `LICENSE` |
| `tools/` | the emulator adapter, the code map, coverage, the verifier, the diff tool |
| `docs/` | findings, conventions, tools |
| `<game directory>` | the player's copy of the game. Not in the repo. |
| `https://github.com/borancar/dos_emulator` | the shared emulator and C runner, pinned to the commit `STATUS.md` names |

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
