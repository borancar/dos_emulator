# Traps that cost real time (hosting a 32-bit game)

Referenced from `SKILL.md`, *32-bit: host the original code*. Each of these
was a wrong belief first.

## Read this first

Do not read the file whole: go from the table to one section, or grep for the
symptom (`grep -n -i 'popfd\|iretd' traps-32bit.md`). Add a new trap to its
section as one bullet: the fact in bold, then what it looked like.

| symptom | section |
|---|---|
| the entry point disassembles as garbage; the screen clear lands in the game; the BIOS data area is wiped | 1 |
| a null-pointer store faults; `getenv` fails and the game has no sound | 1 |
| a timer handler mis-pops its frame; `int 10h` arrives as an exception; x87 results differ | 1 |
| Unicorn: garbage in a segment register, a stack corrupted at random, the game exits on its own timer check, a handler "did not return" | 1 |
| a real-mode driver call hangs, times out, or never gets its IRQ | 1 |
| planar pixels all on plane 0; linear drawing after a mode set; a clear that does not clear | 2 |
| one sound buffer played for ever; every IRQ 7 a phantom; no timer tick after the first; stereo at the wrong rate | 2 |
| a CD poll on INT 2Fh; mouse coordinates garbage; two runs disagree about the PIT divisor | 2 |
| native build: no ticks at all, a `cli` section that crawls, a `ret` to a small address, a fault inside the fault handler | 3 |
| native build: choppy sound, sound that never advances headless, a game stopped by its own logging | 3 |
| a 32-bit binary that cannot load its libraries; a socket that will not bind; a zsh command run as one word; a log that stops mid-run | 4 |

## 1. The loader and the machine

- **An LE's data-pages offset counts from the start of the file**, the `MZ`
  stub included, not from the LE header. Every page landed 0x2A50 bytes off
  and the entry point disassembled as garbage.
- **The LE's object bases are preferences.** Code at 0x10000 and data at
  0x80000 sit inside the megabyte the extender keeps for DOS and the VGA, and
  the game clears the screen at `ds:[0xa0000]`. Relocate every object above
  it, by one delta, and let the fixups make the addresses agree.
- **Write only the objects into memory.** A flat image is zero below the
  first object; copied from linear 0 it wiped the BIOS data area, a sound
  driver read the CRTC base port as 0 and polled port 6 for a retrace.
- **The first 64 KB cannot be mapped by a process, and games use it.** A
  store through a null pointer lands in the interrupt vector table under
  DOS/4GW and harms nothing. The runner keeps a buffer for those addresses
  and the native build decodes the faulting access into it.
- **The PSP names the environment by selector, and the CPU backend chooses
  the selectors.** A PSP built before the backend had chosen them held 0;
  every `getenv` failed, and the only symptom was a game with no sound,
  because that is what it did without its configuration variable.
- **A DPMI client's default handlers are 32-bit**, entered and left with a
  32-bit frame and `iretd`. A game's timer handler chains to the previous
  INT 08h; a 16-bit stub there mis-pops the frame.
- **Software `int nn` and CPU exceptions arrive at one Unicorn hook with one
  number.** `int 10h` reads as exception 16. Look at the two bytes behind
  EIP: a software interrupt leaves its `cd nn` there.
- **Unicorn starts the x87 control word at zero** - single precision, every
  exception unmasked. Set 0x037F.
- **`uc_reg_read` of a 16-bit register fills two bytes.** Read into an
  uninitialised `uint32_t`, a segment came back with garbage above it and a
  comparison with a sentinel address never matched.
- **Write back only what a service changed, from inside a Unicorn hook.**
  Writing EIP from a hook is a jump and flushes the translation state; done
  for every `int 21h`, a third of a million a second during a delay
  calibration, it corrupted the guest's stack at random.
- **Unicorn's timeout is too coarse to pace a timer.** Its thread woke 83
  times a second against a 140 Hz interrupt and the game, checking its own
  timer, exited. End slices from a block hook that reads the clock - **and
  exempt a nested run from that hook.** A handler run to its `iretd` from C,
  after the slice's deadline had passed, was stopped at its first check,
  reported as "did not return", and the instruction pointer restored into the
  middle of it.
- **A real-mode call cannot run inside the hook that asked for it.** An
  interrupt arriving meanwhile goes to the game's protected-mode handler, on
  the 32-bit core, which cannot be re-entered from its own hook. Defer the
  call to the end of the slice.
- **A real-mode call needs the hardware to keep running.** A driver's
  interrupt test starts a four-byte DMA transfer and waits for the IRQ; with
  the card clocked only between the 32-bit core's slices, nothing arrived,
  each attempt timed out after half a second, and no playback ever started.

## 2. The hardware

- **A word `out` is two byte `out`s.** `out dx, ax` to 0x3C4 is `outpw()`:
  index in AL, data in AH. Taking the low byte only left the map mask alone
  and every plane's pixels went to plane 0.
- **A BIOS mode set reprograms the card.** A game unchains mode 13h for its
  menus, sets mode 13h again for the race and draws linear, trusting the BIOS
  to have chained it back.
- **The VGA's registers must read back as the BIOS left them.** A game that
  unchains by reading a register, changing a bit and writing it back gets
  whatever the model returns for the bits it did not change.
- **A write to several planes at once cannot be recovered from a copy.** The
  native build maps one plane at A000; for a mask naming several, a scratch
  copy diffed afterwards loses a store of the value already there - a clear
  to zero over zeros. Make the window inaccessible and decode each store.
- **An 8237 loads its current registers with its base registers.** A game
  that repoints the DMA channel at its other buffer on every block, without
  restarting the DSP, plays one buffer for ever on a model that reloads only
  on auto-init.
- **The in-service bit is set before the handler's first instruction.** A
  sound driver's IRQ 7 handler reads the PIC's in-service register on entry
  to tell a real interrupt from a spurious one; a PIC that answers 0 makes
  every interrupt a phantom. And where a handler is run to completion inside
  the delivery, setting the bit *after* delivering sets it after the
  handler's own EOI: it then never clears, and no timer tick is delivered
  again.
- **The Sound Blaster Pro's stereo switch is a mixer bit, and it halves the
  rate.** The time constant then counts bytes, not frames.
- **INT 2Fh with nothing installed returns the registers unchanged.** A game
  polling for a CD-ROM that is not there is answered correctly by doing
  nothing - which is not the same as an unanswered service, and has to be
  told apart from one in the log.
- **A mouse driver's registers are 16 bits.** The game's wrappers pass 16-bit
  values in 32-bit registers; a model reading whole ECX and EDX read garbage
  above them.
- **The timer's rate depends on what is installed.** One game ran the PIT at
  140 Hz with its sound driver loaded and at its own rate without. Two runs
  that disagree about the divisor may differ only in whether the card was
  found.

## 3. The native build

- **Signals are per thread, and a new thread inherits the mask.** The window
  thread blocks the timer signal so that it never sees it; the game's thread,
  created afterwards, inherited the block and received no ticks at all.
- **Ring 3 does not fault on `popfd` or `iretd`, and does not let them change
  IF.** The interrupt flag has to be a model. The first time a `cli` section
  runs it is single-stepped, and the instruction that ends it is patched to
  trap from then on. Stepping every time made a mixer that runs thirty
  thousand instructions with interrupts off take sixty milliseconds a block.
- **Never take the patch sites from the static map.** A jump table's first
  byte decodes as `popfd`; patching it sent the game into the middle of an
  instruction. Sites are found by running them.
- **Patch an instruction after it has run, not while stepping to it.**
  Patched before, the `popfd` being stepped to never executed, the stack was
  four bytes out, and a `ret` went to address 0x20.
- **Deliver an interrupt only into the game's context.** A signal can
  interrupt the fault handler's own tail on the alternate stack; an interrupt
  delivered there runs the game's handler on that stack, and the next nested
  fault's frame lands on it.
- **The audio device's callback is the card's clock.** Producing samples from
  the timer signal was choppy - the signal reaches a busy thread with gaps of
  50 to 400 ms. The device asks for samples; the DMA model advances by that
  many; a finished block raises the IRQ on the game's thread. *Sound came
  from an interrupt* in `traps.md` is the same lesson.
- **With no audio device, something else must clock the card** - and any
  stand-in for it - or a headless run measures a game whose sound never
  advances.
- **Logging from the game's thread can stop the game.** Enough output from
  the fault handlers fills a pipe, blocks the thread, and its timer with it.
  File-by-file logging is opt-in.

## 4. The surroundings

- **Another compiler or `ld` first in `PATH`** builds a 32-bit binary that
  cannot load the system's 32-bit libraries. The runner's makefile names the
  system's own.
- **A Unix socket's path is short** - about a hundred bytes. A long absolute
  path fails to bind; use a relative one.
- **zsh does not split `$cmd` into words.** A command line kept in a variable
  runs as one word.
- **A run put in the background of a command that then returns is killed
  with it**, and leaves a log that stops mid-run and reads as a hang. `wait`
  for it in the same command.
