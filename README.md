# dos_emulator

An 8086 PC, emulated well enough to be a **reference**.

The point is not to play DOS games — there are better emulators for that. The
point is to run an original binary correctly enough that a *reimplementation*
can be checked against it: frame by frame, routine by routine, byte for byte.
Everything here exists to make a port provable rather than plausible.

```sh
uv run dos-emulator GAME.EXE --scale 3
```

## The method it serves

This emulator is one part of a way of working, and the rest of it is written
down beside it: **[`skills/dos-game-reconstruction`](skills/dos-game-reconstruction/SKILL.md)**.

It is a [Claude Code skill](https://docs.claude.com/en/docs/claude-code/skills),
and it is also just a document — worth reading whether or not you use Claude:
`SKILL.md` is the instructions, and the reasoning and worked examples behind
each step are the files under
[`docs/`](skills/dos-game-reconstruction/docs/). It covers the whole arc: finding what a modding community already documented,
recovering a packed executable and proving the recovery, identifying which
compiler built the original (and what that means for whether a *byte-exact*
reconstruction is possible), mapping code that a linear disassembler cannot
follow, transcribing it, and then the part that matters most — proving each
routine against the original rather than against the screen.

To use it with Claude Code, link it into your skills directory:

```sh
ln -s "$PWD/skills/dos-game-reconstruction" ~/.claude/skills/
```

`uv sync` installs it; `python -m dos_emulator GAME.EXE` works too, and so does
importing it, which is the point — see *Layering* below.

**As a dependency**, pin the commit. A coverage figure or a cycle count is only
reproducible if you can say which emulator produced it:

```toml
dependencies = [
  "dos-emulator @ git+https://github.com/borancar/dos_emulator@<tag-or-sha>",
]
```

## Two things live here

- **The Python emulator** (`src/dos_emulator`), the reference: an 8086 PC for
  16-bit real-mode programs, and a 386 in flat mode with the DOS/4GW contract
  (`FlatMachine`, `LE`) for 32-bit ones. The rest of this page is about it.
- **The C runner** ([`src/runner/`](src/runner/README.md)), a way to *host* a 32-bit
  DOS/4GW game: the game's own code run under Unicorn or on the host CPU,
  with the DOS, DPMI and hardware it expected written once, in C, for every
  game. A game project supplies a description of itself and builds against
  it. It does not run 16-bit games, and it is not a reference - see its
  README for what it is and [STATUS.md](STATUS.md) for what has been checked.

Which one a game needs is the first question the skill answers.

## What it provides

- an 8086 under [Unicorn](https://www.unicorn-engine.org/), with a DOS and BIOS
  shim: INT 21h file and memory services, INT 16h keyboard, INT 33h mouse, the
  interrupt vector table, a PSP and an environment block
- **CGA** modes 04h/05h/06h with the real palettes, mode 03h text with a CP437
  translation, the mode-control and colour-select ports, and vertical retrace
  on 0x3da
- a *hardware* keyboard — programs that install their own INT 09h and read scan
  codes off port 0x60 work, not only those that call the BIOS
- **VGA** mode 13h, and Mode X when the program turns chain-4 off: the
  sequencer's map mask, the CRTC start address and offset, and the DAC
- a mouse, a PC speaker, and optional Sound Blaster and XMS
- a control socket into the running machine: keys, captures, breakpoints,
  memory, a disassembly

## The read-only guarantee

**The host filesystem is opened read-only.** Writes the guest attempts are
satisfied from an in-memory overlay and logged, never applied to real files.

A guest may therefore save its game, rewrite its high scores, or run its level
editor and save over its own data files, and nothing on disk changes. That
makes every experiment safe to repeat, which is what allows a run to be scripted
and thrown away.

That guarantee is the reason the bottom layer exists. Do not weaken it to add a
feature — the moment writes can escape, no run is repeatable and no capture is
trustworthy.

## The guest's world

A DOS program's files *were* its directory. So the guest sees exactly one
directory — the program's own, or `--game-dir DIR` — and every DOS path is
resolved inside it, **case-insensitively**, because the guest will ask for
`LEVELS.DAT` and the host has `levels.dat`.

## Running unattended

Neither of these needs a display:

```sh
# script input against the wall clock, and write PNGs
uv run dos-emulator GAME.EXE --keys 11:f1,14:space \
    --shots 4 --shot-every 4 --shot-dir out --run-seconds 30

# a DOS command tail, as `GAME LEVELS` would give it
uv run dos-emulator GAME.EXE --cmdline LEVELS
```

`--keys` times presses against the **wall clock**, and emulator speed varies
with what the guest is doing — so a script tuned on one run can miss on the
next. For a program that sits waiting for input, drive it from a cue the guest
gives instead: that it has drained the keyboard buffer and come back for more,
or that execution reached a particular code offset (`@1c3f:f1`).

Or ask the machine. `--control-socket PATH` opens a Unix socket that answers
one-line commands while the program runs, so a driver can *look* before it
presses:

```sh
uv run dos-emulator GAME.EXE --control-socket /tmp/game.sock &
printf 'status\n'        | nc -U /tmp/game.sock   # frame, video mode, CS:IP
printf 'key space\n'     | nc -U /tmp/game.sock   # once it is on the title
printf 'break i+0x1c3f\n' | nc -U /tmp/game.sock   # stop at a routine
printf 'regs\n'          | nc -U /tmp/game.sock
```

The same socket is a debugger — breakpoints, `step`, `until`, `finish`, a
stack walk, memory reads and pokes, a disassembly — and a project puts its own
names on the addresses by subclassing `Control`. `src/dos_emulator/control.py`
documents the verbs.

## Layering, and where changes go

```
DOS/BIOS shim  ->  video, input, timing  ->  the window
```

New behaviour goes in the **top** layer. Per-game behaviour does not go here at
all: subclass `VgaDos` in that game's own repository and override what differs.
If that means copying a file to change three lines, this repository is missing
an extension point — add the hook here and subclass there, because a forked
copy stops receiving fixes the moment it is made.

Changes must not break the projects already using it. Prefer additive ones: new
methods, new subclasses, new optional parameters whose defaults preserve today's
behaviour exactly. The verification sweeps in those projects are the closest
thing this code has to a test suite, and they are very good at it — run one
before pushing.

## Files

| | |
| --- | --- |
| `src/dos_emulator/emulator.py` | the machine, the DOS/BIOS shim, the video and input layers, and the CLI |
| `src/dos_emulator/sb.py` | a Sound Blaster model — DSP commands, the mixer, DMA playback |
| `src/dos_emulator/xms.py` | an XMS driver: the `INT 2Fh` hook, handles, and block moves |
| `src/dos_emulator/control.py` | the control socket: keys, captures and a debugger into a running machine |
| `src/dos_emulator/flat.py`, `le.py` | a 386 in flat mode with DOS/4GW's DPMI contract, and the LE loader |
| `src/runner/` | the C runner for 32-bit DOS/4GW games: the IO layer, two CPU backends, Lua control, and its tools |
| `third_party/lua/` | Lua 5.5.1, unmodified, which the runner embeds |
| `src/dos_emulator/__init__.py` | what a dependent project imports |
| `skills/dos-game-reconstruction/` | the method: how to reverse a DOS game and reconstruct it, and how to prove the result |

A `src/` layout on purpose: it cannot be imported from the working directory
without installing, so a packaging mistake fails here rather than in the
project that depends on it.

## Licence

GNU General Public License, version 2 or (at your option) any later version
(SPDX: `GPL-2.0-or-later`). See [LICENSE](LICENSE). `third_party/lua` is Lua's
own, MIT; its notice is at the end of `lua.h`.

Nothing of any game is included here, and nothing about one is assumed.
