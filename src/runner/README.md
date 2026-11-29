# runner — a 32-bit DOS game, natively hosted

A DOS/4GW game's own code, straight out of its executable, run on a modern
x86 Linux machine, with this as the machine around it: the DOS and DPMI
services DOS/4GW gave it, the VGA, the timer, the interrupt controller, the
keyboard, a mouse driver, a Sound Blaster and a CD-ROM drive.

The game's logic is not rewritten. A 32-bit flat-model program mapped at the
addresses its loader would have given it is a program for this CPU; what it
cannot do in a Linux process is `int`, `in` and `out`. That boundary is what
this directory implements, once, for every game.

Two builds share the IO layer:

| build | the CPU | for |
| --- | --- | --- |
| `NAME` | Unicorn, over the same memory at the same addresses | bringing a game up and finding faults: breakpoints, a write watch, a memory dump at an address, a block trace, and a 16-bit core for real-mode code the game calls |
| `NAMEn` | the host's | playing it: privileged instructions fault into the IO layer and interrupts are signals. No emulator is linked |

## What it is not

- **Not for 16-bit real-mode games.** It does not run one as a machine. Its
  16-bit core runs real-mode code that a 32-bit game calls through DPMI, in
  the Unicorn build only. A 16-bit game belongs to the Python emulator in
  `../dos_emulator`.
- **LE executables under the DOS/4GW contract only.** No PMODE/W `PMW1`, no
  `LX`, no Phar Lap, no DJGPP.
- **x86 Linux only**, as a 32-bit process. The native build uses
  `modify_ldt`, `memfd_create`, `process_vm_readv` and POSIX timers.
- **Only the hardware two games asked for** - see *What it answers*.
- **Not a reference.** It writes real files by default, has no single-step
  debugger and no snapshots, and nothing here has been compared with a real
  machine. `../../STATUS.md` says what has been checked.

## Using it from a game project

The game project keeps one C file describing the game, and a makefile:

```make
# mygame/hybrid/Makefile
NAME       := mygame
GAME_SRC   := game.c
DOS_RUNNER := ../dos_emulator/src/runner # a pinned checkout
WITH_CD    := 1                          # MSCDEX and CD audio; needs libvorbisfile
include $(DOS_RUNNER)/runner.mk
```

```c
/* mygame/hybrid/game.c */
#include "game.h"

static const char *const environment[] = {
    "COMSPEC=C:\\COMMAND.COM", "PATH=C:\\", "BLASTER=A220 I7 D1 H5 T6", NULL,
};

game_t game = {
    .name = "My Game",
    .env_prefix = "MYGAME",              /* MYGAME_HEADLESS, MYGAME_STOP, ... */
    .lua_name = "mygame",                /* a second name for Lua's `game` */
    .default_dir = "../game",            /* the player's copy; C: */
    .exe = "MYGAME.EXE",
    .program_path = "C:\\MYGAME.EXE",
    .environment = environment,
    .load_delta = 0x100000,              /* LE object bases + this */
    .ext_bytes = 32u << 20,              /* extended memory for DPMI */
    .sb = { 0x220, 7, 1, 4, 5 },         /* base, IRQ, DMA, DSP 4.05; base 0: no card */
    .cd_sheet = "MYGAME.CUE",            /* or NULL: no drive */
    .cd_dir = "cd",                      /* the subdirectory that is D: */
    .mouse = 1,                          /* an INT 33h driver is installed */
};
```

`make` builds `mygame` and `mygamen` beside the makefile, objects under
`obj/`. `game.h` is the whole interface. Its hooks, all optional:

| hook | when |
| --- | --- |
| `setup(dir)` | before the card and CPU exist; may change `game`'s fields (read the card's settings from the game's own configuration file) |
| `rm_int(intno, call)` | DPMI 0300h, before anything else looks: answer a simulated real-mode interrupt natively |
| `rm_vector_set(intno, seg, off)` | the program installed a real-mode vector |
| `audio` | a stand-in for the card as the sound source, pulled by the audio device |
| `report()` | appended to the report a run ends with |

`rm.h` gives a hook `rm_has_core()`, `rm_vector_hooked()` and
`rm_call_hooked()`, so a native stand-in for a real-mode driver can be
compared with the real driver, call by call, in the Unicorn build.

**Pin the checkout.** `DOS_RUNNER` should point at a commit the game
project names - a git submodule, or a sibling checkout whose commit its
`STATUS.md` records. Do not copy these files into the project and edit them;
add the hook or the service here.

**Needs**, all as 32-bit libraries: SDL3; Unicorn for `NAME`; with
`WITH_CD=1`, libvorbisfile, libvorbis and libogg (and the vorbis headers).
Lua 5.5.1 is built from `../../third_party/lua`. The makefile uses
`/usr/bin/gcc` and `/usr/bin/ld` when they exist, whatever `CC` and `PATH`
say: a toolchain from elsewhere links a C library that cannot load the
system's 32-bit ones. `make CC=...` overrides.

## Running

No command line. The game directory is `default_dir`, or `$<PREFIX>_DIR`.
Developer switches are environment variables, `<PREFIX>` being the game's
`env_prefix`:

| variable | effect |
| --- | --- |
| `_DIR=path` | the game directory |
| `_HEADLESS=1` | no window, no audio device |
| `_STOP=SECONDS` | stop after that long and print the report |
| `_SCRIPT=file.lua` | run a Lua script against the game |
| `_LUA=path` | serve a Lua shell on a Unix socket at `path` |
| `_STRICT=1` | stop at the first service nothing answers |
| `_READONLY=1` | keep the program's file writes, creations and deletions in memory |
| `_WAV=file` | every byte the sound card plays, raw 8-bit |
| `_VERBOSE=1` | log file and sound traffic |
| `_CRTC=1` | log CRTC register writes |
| `_BREAK=addr,...` | Unicorn build: registers and stack on reaching an address |
| `_WATCH=lo:hi` | Unicorn build: report writes to a range of guest memory |
| `_DUMP=addr:lo:hi:file` | Unicorn build: write memory the first time an address is reached |
| `_TRACE=N` | Unicorn build: keep the last N basic blocks, printed with a fault |
| `_RMTRACE=1` | Unicorn build: every real-mode call, registers in and out |
| `_SITES=file` | native build: count every trap by instruction |
| `_IFTRACE=1` | native build: report each instruction patched for the interrupt flag |

With a window: closing it quits. If the game has a mouse, a click in the
window gives it the pointer and Ctrl+Alt takes it back.

SIGINT, SIGTERM and SIGHUP end the process at once.

## What a run tells you

Every run ends with a report: the interrupts used, the INT 21h and DPMI
functions with counts, the ports read, the protected-mode vectors installed,
the native build's traps by kind - and **the services nothing answered**.

A request the runner has no answer for is failed, never ignored, and printed
the first time with the registers and the stack:

    [unhandled] INT 21h AH=4Bh EXEC '.\dos4gw.com' refused at 0x152f9c EAX=... ESP=...
    [unhandled] stack: 0000002b 0000002b 00380ee4 ...

and listed again, counted, at the end:

    === unanswered services: 4 ===
      x1        first at 0x152f9c  INT 21h AH=4Bh EXEC '.\dos4gw.com' refused

That covers software interrupts and their functions, DPMI functions, simulated
real-mode interrupts, real-mode code the build cannot run, ports no device
claims, Sound Blaster DSP commands and MSCDEX requests. It does **not** cover
a register *within* a claimed device that the model accepts and ignores - the
VGA's attribute controller, most CRTC registers, the mixer.

`tools/trapmap.py log` turns the addresses into routines and the stack into a
backtrace.

## Lua

    MYGAME_SCRIPT=scripts/menu.lua ./mygamen     # a script
    MYGAME_LUA=out/lua.sock ./mygamen            # a shell, and then:
    python3 $DOS_RUNNER/tools/luash.py out/lua.sock   # or: nc -U out/lua.sock

Both work in both builds, together or alone, with a window or headless. The
table is `game`, and also the game's `lua_name`. `game.help()` lists the
calls:

    game.time()                       seconds since the start
    game.wait(s)                      let the game run for s seconds
    game.wait_until(fn [,timeout])    until fn() is true; nil on timeout
    game.wait_open(text [,timeout [,mark]])   until the game opens a file named like text
    game.pos(x,y)  game.move(dx,dy)   set or move the mouse driver's position
    game.mouse()                      x, y, buttons
    game.down([b]) game.up([b]) game.click([hold [,b]])
    game.keydown(c) game.keyup(c) game.key(c [,hold])     c: XT scan code
    game.shot(path)                   the screen as a PPM
    game.pixel(x,y)                   palette index, r, g, b
    game.read(a,n) game.write(a,bytes)
    game.peek8/16/32(a) game.poke8/16/32(a,v)
    game.open_count() game.open_name(n)
    game.pc()                         where the game last was
    game.quit([status])               end the run

- A script or a shell line runs on the main loop and has to let it go: after
  2 s without `game.wait` it is stopped with an error. Under the Unicorn
  build the game stands still while Lua runs; under the native build it runs
  on, so memory read in several calls can change between them.
- Paths are relative to the runner's working directory.
- When a script ends the game carries on. `game.quit(n)` ends the run with
  status `n`. A run whose script failed, or had not finished, exits with 1.
- Lua can do anything you can. The socket is readable and writable by its
  owner only, and there is no network listener. One client at a time; a
  client that leaves takes its running line with it. A Unix socket's path is
  limited to about 100 bytes: use a relative one.
- There are no breakpoints from Lua.

## The tools

`tools/`, Python. They read the executable through `dos_emulator.le`, so run
them where `dos_emulator` is installed; `codemap.py` also needs capstone.
`--delta` is the game's `load_delta`.

| tool | what for |
| --- | --- |
| `codemap.py --exe GAME.EXE` | recursive descent from the entry; `--ints` the static interrupt sites, `--json` the map the next tool reads |
| `trapmap.py --exe GAME.EXE --map MAP log\|sites\|at` | addresses to routines; a report's stack to a backtrace; the native build's trap census by routine. `--names` takes the project's routine names |
| `luash.py SOCKET` | a client for the Lua shell, with line editing |
| `compare_frames.py REF RUN` | pixel comparison of two captures, with a difference image |

## What it answers

Only what a game has asked for. Everything else is reported as unanswered.

- **INT 21h**, as DOS/4GW presents it (flat pointers, selectors for memory,
  protected-mode vectors): 01h 06h 07h 08h 0Bh 19h 1Ah 25h 2Ah 2Ch 30h 33h
  35h 38h 39h 3Ch 3Dh 3Eh 3Fh 40h 41h 42h 44h/00h 47h 48h 49h 4Ah 4Ch 4Dh 4Eh
  4Fh 5Bh 62h EDh FF00h. 4Bh (EXEC) is refused. C: is the game directory,
  resolved case-insensitively; D: is `cd_dir`, read only.
- **INT 31h**: 0000h-0003h 0006h-000Ch 0100h-0102h 0200h-0205h 0300h-0304h
  0400h 0500h-0503h 0600h-0604h 0800h 0801h 0900h-0902h 0E00h 0E01h.
- **INT 10h**: 00h (mode 13h), 0Fh, 1001h, 1A00h, 12h/BL=10h. **INT 16h**:
  01h/11h (never a key: keys go to INT 09h), 02h. **INT 33h**: 0000h 0003h
  0004h 0007h 0008h 001Ch.
- **Simulated real-mode interrupts** (DPMI 0300h): the game's hook; then, in
  the Unicorn build, a real-mode handler the program itself installed; then
  INT 2Fh AH=15h (MSCDEX) and INT 21h 25h 30h 35h 48h 49h 4Ah. INT 2Fh for
  anything not installed returns unchanged, as it does under DOS.
- **VGA**: mode 13h chained and unchained (Mode X), the map mask, the Graphics
  Controller's write modes and latches, the CRTC start address, offset and
  maximum scan line (320x400), the DAC, the retrace bit at 70 Hz.
- **8259, 8253, keyboard controller**: IRQ 0 at the rate programmed, IRQ 1
  with scan codes at port 60h, the in-service register, fixed priority.
- **Sound Blaster**: DSP reset and version, 10h 14h 1Ch 40h 41h 48h 90h 91h
  D0h D1h D3h D4h D8h DAh E0h E1h F2h and the SB16's C0h-C7h; 8-bit output
  only; the Pro's stereo bit; one 8237 channel.
- **MSCDEX**: 1500h 150Bh 150Ch 150Dh 1510h, with the IOCTL inputs for
  position, channels, status, volume size, media change, disc and track
  information, Q channel and audio status, and play, stop, resume and seek.
  The disc is a cue sheet whose audio tracks are Ogg Vorbis files.

## Where it deviates from a DOS machine, on purpose

- **Files the game writes are written**, into the game directory, unless
  `_READONLY` is set. The Python emulator never writes; this is a way to play
  the game, and a save should be there tomorrow. **Scripted runs should set
  `_READONLY`**, or run on a copy. Under it, find-first does not see files
  the program created.
- **Timing is the wall clock**: the timer interrupt at the rate the game
  programs, the retrace bit at 70 Hz, the card at its sample rate. No CPU
  speed is modelled.
- **The sound card waits for its handler** for up to 4 ms after each block,
  because the audio device asks for more than one block at a time.
- **The CD's play position follows the wall clock**, not the samples heard.
- **EXEC is refused**: there is no second program.
- **The mouse** moves one 320x200 pixel for each such pixel of window motion.
- **`hlt` is a no-op** in the native build.

## Files

| file | what |
| --- | --- |
| `game.h` | what a game project supplies |
| `runner.mk` | the build, included from the project's makefile |
| `guest.h` | the memory layout, the registers at a trap, the reporting calls |
| `backend.h` `io.h` | what a CPU backend provides, and what it calls |
| `main.c` | the entry point and the main loop |
| `le.c` | loads the executable; agrees with `dos_emulator.le` |
| `io.c` | which device answers what; the record of what nothing answered |
| `dos.c` `dpmi.c` `bios.c` | INT 21h, INT 31h, INT 10h/16h/33h |
| `rm.c` `rm_core.c` `rm_none.c` | simulated real-mode interrupts; the 16-bit core, and its absence |
| `vga.c` `hw.c` `sb.c` | the VGA; PIC, PIT, keyboard, mouse; the Sound Blaster |
| `cd.c` `cd_none.c` | MSCDEX and the audio tracks, and a build without them |
| `backend_uc.c` `backend_native.c` | the CPU, twice |
| `sdl.c` | the window, input and sound: SDL3 |
| `script.c` | Lua |

## Licences

GPL-2.0-or-later, as the rest of this repository. Lua (`../../third_party/lua`) is
MIT and unmodified; its notice is at the end of `lua.h`.

Nothing of any game is here. A game's executable and data are read from the
player's own copy at start-up, and a game project's `game.c` describes that
game and belongs to that project.
