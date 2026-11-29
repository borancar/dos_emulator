# dos_emulator — working notes

What this repository is for, and the rules that keep it usable by more than one
project. [STATUS.md](STATUS.md) is what it currently supports and which games
have exercised it; [README.md](README.md) is for someone arriving cold.

## What this is

An 8086 PC emulated well enough to serve as a **reference** — something that
runs an original DOS binary correctly enough that a reimplementation can be
checked against it, frame by frame and routine by routine. It is not trying to
be a good way to play DOS games.

It is **shared infrastructure**. Several game-reconstruction projects depend on
it, and their verification sweeps are the only thing that would notice a
regression here.

## The rules

**1. Nothing game-specific lives here.**
No addresses, no routine names, no handler tables, no level formats, no bots. If
a change needs to know something about one game, it belongs in that game's
repository as a subclass of `VgaDos` or `DosMachine`.

**2. Subclass, don't fork.**
When a project needs behaviour this does not have, the answer is an extension
point here plus an override there — a hook, an optional parameter, a method
worth overriding. If someone is copying a file to change three lines, that is a
missing extension point, not a reason to fork. A forked copy stops receiving
fixes the moment it is made.

**3. Do not break what already depends on it.**
- Prefer **additive** changes: new methods, new subclasses, new optional
  parameters whose defaults preserve today's behaviour exactly.
- Never quietly change a default that alters existing behaviour. If a
  behavioural change is right, make it opt-in first.
- If a signature must change, keep the old form working.
- **Run a dependent project's verification sweep before pushing.** A port's
  lockstep run and per-routine sweep test this emulator as much as they test
  the port. They are the closest thing this code has to a test suite, and they
  are very good at it.

**4. The read-only guarantee is not negotiable.**
The host filesystem is opened read-only and the guest's writes are satisfied
from an in-memory overlay. That is what makes a scripted run safe to repeat and
a capture worth trusting. Do not weaken it to add a feature — the moment writes
can escape, nothing is reproducible.

**5. Layering.**
`DOS/BIOS shim → video, input, timing → the window.` New behaviour goes in the
**top** layer that can carry it.

## The C runner

`src/runner/` hosts 32-bit DOS/4GW games: the game's own code under Unicorn or on
the host CPU, with DOS, DPMI and the hardware in C. It is shared the same way
the Python is, and the rules above hold for it with these particulars:

- **Nothing game-specific** means no game's name, address, path, environment
  or `PREFIX_` in `src/runner/`. A game is a `game_t` in *its* repository
  (`src/runner/game.h`); what is peculiar to it goes behind a hook there. A change
  that needs to know about one game is a missing field or hook.
- **The interface is `game.h` and `runner.mk`.** Projects build against them
  from a pinned checkout. Add fields and hooks; do not change the meaning of
  one that exists.
- **The read-only guarantee is the Python reference's.** The runner is a way
  to play the game and writes real files by default; `<PREFIX>_READONLY` keeps
  them in memory, and scripted runs use it.
- **A service is added when a game asks for it**, and what nothing answers
  must stay loud: failed, printed once with registers and stack, and listed
  in the end-of-run report (`unhandled()` in `io.c`). Never let an unanswered
  request fall through looking like success.
- **Both builds, both dependents.** A change here is checked by building a
  dependent project on it, warning-free, and taking it through its scripted
  runs in the Unicorn build *and* the native one. The two share the IO layer
  and nothing else; a fix verified in one has not been verified.
- **The runner and the Python machine answer a service the same way.** A
  divergence is a bug in one of them; settle which from the caller's code or
  the hardware, and fix it there.
- **C conventions**: `stdint` types, a register keeps its width; SDL3 for the
  window, input and sound, and nothing else; hex for addresses, decimal for
  quantities; one way out on SIGINT, SIGTERM and SIGHUP.
- **Comments in `src/runner/` state the constraint and nothing else**, and
  anything standing in for a DOS, DPMI, BIOS or hardware service names the
  interrupt and function, or the port. This is deliberately not the Python
  side's convention of citing the game in the comment: which game exercised
  what is recorded in [STATUS.md](STATUS.md), and why a change was made
  belongs in its commit.
- **`third_party/` is unmodified upstream source.** Lua's files are the
  release's, byte for byte; only the `README.md` beside them is ours.

## The skill is maintained here

`skills/dos-game-reconstruction/` is the **canonical copy** of the
method this emulator serves: `SKILL.md` holds the instructions, `docs/` beside
it the findings and worked examples behind them. A checkout linked into
`~/.claude/skills/` is a symlink to it, not a fork — edit it here, and the
linked copy follows.

It belongs in this repository rather than in one game's, because it is about
*all* of them, and because the emulator and the method move together: a new
capability here usually implies a new technique there, and a technique with no
tool to carry it out is a wish.

So **update the skill in the same change that makes it stale**:

- a new way to reach a state, drive input, or measure something goes in
  `docs/verifying.md` (*Reaching the state*, *Timing*), or
  `docs/hosting-32bit.md` for the runner, as soon as the tool for it lands here
- a trap that cost real time goes in `docs/traps.md`, or `docs/traps-32bit.md`
  for a hosted game, in the shape that would have saved it — what looked true,
  and what it actually was
- when the emulator gains a capability that changes what a project should do
  (a timer interrupt, planar VGA, an unpacker), say so in the step of
  `SKILL.md` it belongs to and the `docs/` file behind it, not only in
  STATUS.md
- `SKILL.md` stays instructions only; findings and backstory go under `docs/`,
  and each change adds one line to the skill's `CHANGELOG.md`
- keep the worked examples concrete. "Bias the RNG so a rare capsule always
  drops" teaches; "consider adjusting randomness" does not

The skill and [STATUS.md](STATUS.md) answer different questions and both are
needed: STATUS.md is what this emulator *can do*, the skill is what to *do with
it*. Neither substitutes for the other.

## Keep the record current

**Update [STATUS.md](STATUS.md) in the same change that makes it untrue.** It is
the only place that separates what is *exercised* from what is merely
*present*, and that distinction rots fastest.

In particular:

- **When a new game is run through this, add it to the games table** — what it
  exercised, and how far it was checked. That table is the real feature list:
  "CGA mode 05h" means much more when a game shipped in 1988 ran on it and a
  reimplementation was proved against it frame by frame.
- **Keep referencing the games.** A comment saying *why* a behaviour exists —
  which program depended on it and what broke without it — is worth more than
  one describing what the code does. Name the game. "Popcorn installs its own
  INT 09h and reads scan codes directly, so the BIOS path alone is not enough"
  explains a design; "handles keyboard input" explains nothing. These
  references are deliberate and should not be scrubbed for looking
  project-specific — they are the evidence.
- **When a feature moves from inherited to verified, say so.** `sb.py` and
  `xms.py` came from an earlier project and no current game exercises them;
  they are marked as such, and that marking should change only when a game
  actually proves them.
- **Record what is missing**, in *Known gaps*. A gap someone has already found
  and written down costs the next project an afternoon; one they rediscover
  costs a week.
- Move an item out of *Next* when it is done, rather than letting the list
  become a wish.

## Conventions

- Python 3, `unicorn` and `pygame-ce`, and nothing else — this has to be easy
  to drop into a project. Managed with `uv`; `uv sync` sets up, `uv run
  dos-emulator` runs. (`src/runner/tools/codemap.py` alone wants `capstone`, and
  says so.)
- The runner is C11 built 32-bit with the system's `gcc`, against SDL3,
  Unicorn for the debuggable build, and libvorbisfile when a game has a CD.
- `src/` layout, so the package cannot be imported without being installed.
  Anything a dependent project needs is re-exported from `__init__.py`; adding
  to that list is how the public API grows, and it is worth being deliberate
  about, since removing from it later breaks somebody.
- Comments explain **why**, and cite the program that motivated the behaviour.
- GPL-2.0-or-later. New files carry the SPDX header the existing ones do.
