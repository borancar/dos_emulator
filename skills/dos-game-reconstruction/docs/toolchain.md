# The shared toolchain: `dos_emulator`

Referenced from `SKILL.md`, *16-bit: the order of work*, step 5, and *32-bit: host the
original code*.

## Build the emulator in layers, and keep them separate

```
DOS/BIOS shim  ->  video + input + timing  ->  window / driver
```

The generic layers are not written fresh for each game — they live upstream in
`dos_emulator` and are **subclassed** locally, as the next section says.

Make the bottom layer **read-only on the host filesystem**: serve reads from
the real game directory, satisfy writes from an in-memory overlay. That single
guarantee means every experiment is safe — you can let the game save, let the
level editor write files, and never touch the originals. New behaviour goes in
the *top* layer. Weakening the read-only guarantee to add a feature destroys
the reason it exists.

## What is upstream, what is local, and how to depend on it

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
is the fork *Subclass, don't fork* forbids. The second 32-bit project began as a copy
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
