# Which kind of DOS program is this?

Referenced from `SKILL.md`, *First: which kind of DOS program*.

**Settle this before anything else, because the two kinds are worked in
different ways and most of this skill is about only one of them.**

- **16-bit real mode** - an `MZ` executable and nothing after it, segments and
  offsets, `int 21h` with pointers in `DS:DX`. Usually 1981 to about 1993.
  **Everything in the 16-bit files applies as written**, and the deliverable is a
  transcription of the game into C.
- **32-bit protected mode under a DOS extender** - an `MZ` stub followed by a
  linear executable, flat 32-bit pointers, a `DOS4GW.EXE` beside the game or
  bound into it. Usually 1993 onwards. **Go to `hosting-32bit.md`.** The
  original code is not transcribed at this stage: it runs as it
  is, natively, and only what it asked of DOS, DPMI and the hardware is
  written. The standing goal, *Transcribe. Do not implement.*, the pointer
  conversion and the per-routine verifier are the 16-bit method and do not
  describe that work.

How to tell, in the order that settles it fastest:

```sh
xxd -s 0x3c -l 4 GAME.EXE         # e_lfanew: where a newer header would be
strings -n 6 GAME.EXE | grep -i -m5 'dos/4g\|watcom\|pmode\|causeway\|phar lap\|go32'
ls | grep -i 'dos4gw\|pmodew\|cwsdpmi'
```

- **The two bytes at `e_lfanew`.** `LE` is a linear executable, and that is
  the format the C runner loads. Nothing sensible there, or an offset past the
  end of the file, is a plain real-mode `MZ`. `NE` is 16-bit protected mode
  (Windows, or DOS/16M) and neither method here covers it. An executable with
  the extender *bound in* may keep its `LE` header behind a second stub, where
  the first `MZ`'s `e_lfanew` does not point; search for `LE\0\0` before
  concluding there is none.
- **The run-time's banner.** `WATCOM C/C++32 Run-Time system` is the commonest
  32-bit answer. A Turbo C, Borland C++ or Microsoft C banner with no `LE` is
  the 16-bit world, and step 3 of the order of work (`recon.md`) takes it
  from there.
- **The disassembly.** Decode the entry as 16-bit and as 32-bit; only one
  reads as code. `push ebp / mov ebp, esp` prologues by the hundred are a
  32-bit compiler's.

**Other extenders exist, and the C runner does not load them.** PMODE/W's
compressed `PMW1`, `LX`, Phar Lap's `P3`, CauseWay's `3P` and DJGPP's COFF
behind a `go32` stub are all 32-bit flat programs to which the *approach* of
`hosting-32bit.md` applies, but the runner's loader reads `LE` and nothing
else, and its DPMI answers are the ones two DOS/4GW games asked for. A game in
another format needs a loader written first - say so rather than assume it
works. (The Python `FlatMachine` does have a `PMW1` loader:
`FlatMachine.loader = PMW1`.)

**A 32-bit game can still contain 16-bit code**, and it matters: a sound
library that loads a real-mode driver (Miles' `.DIG` and `.MDI` files, reached
through a simulated interrupt) is 16-bit code inside a 32-bit game. That is
not a reason to treat the game as 16-bit. It is a piece of IO, and `hosting-32bit.md`,
*Real-mode code inside a 32-bit game*, says what to do with it.
