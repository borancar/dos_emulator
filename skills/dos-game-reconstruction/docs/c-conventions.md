# C conventions of a port

Referenced from `SKILL.md`, *16-bit: the order of work*, step 6.

## `stdint` types, and a register keeps its width

**Always use `stdint` types, without exception** — `uint8_t`, `uint16_t`,
`uint32_t`, `int16_t`, `int32_t`. Never `unsigned`, `unsigned char`, `short` or
`long`. `char` stays `char` for actual strings (paths, `printf`).

This is not a style preference. It is 16-bit assembly, where every value has a
width the original depended on: `int16_t` says "this truncation is the `imul`'s"
in a way `short` does not, `unsigned` hides whether a thing is a byte, a word or
a register holding one, and a bare `int` says nothing at all. The widths are
usually identical on a modern ABI, so getting this wrong compiles and runs and
silently loses the one fact the type was carrying.

**A register keeps its width.** The corollary that gets missed: when a routine
is a transposition of code that works in `SI` and `DI`, those stay `uint16_t` —
as parameters, as locals, and as return types. They are 16-bit registers, and a
`uint32_t` holding one is a value that no longer wraps where the original's
wraps. The same goes for the byte registers: a local that is `AL` is a
`uint8_t`, and writing `uint32_t al = expr & 0xff` is the mask doing what the
type is for.

This is worth stating separately because the wide version *works* almost
always. Offsets stay under 64K, positions stay under 256, and the truncation
the type would have done never happens — so the mistake survives every test
and only shows up on the one input that overflows. Write the width from what
the register is, not from what the values reach.

Write both rules into the project's `docs/conventions.md` at the start — see
`project-setup.md`, *What goes where*. It is the convention most likely to be
quietly dropped once the original context is gone.

## SDL3 for the window, input and sound

**The reconstruction's window, input and sound go through SDL3. Always.** Never
X11, never Win32, never Cocoa, never SDL2. Not behind an `#ifdef`, not as "the
optional viewer", not as a stopgap until something better arrives.

The reason is what the port *is*. A reconstruction's whole claim is that it is
the same game somewhere the original cannot run, and a platform-specific
display layer quietly takes that back — it makes the port a Linux program, or a
Windows one, that happens to contain a reconstruction. It also splits the
verification: a viewer that only builds on one platform is a viewer that only
gets *looked at* on one platform, and the screens nobody can open are the ones
bugs live on the longest.

Two practical corollaries:

- **One display path, not two.** "Renders to a file, and optionally opens a
  window if a display library is present" sounds cautious and is the trap: the
  windowed path and the file path drift, and only the one your build happens to
  take is ever checked. SDL3 is a hard dependency; the file writer is a
  *mode* of the same composed frame, not a parallel implementation of it.
- **The port shows a screen by default.** Running the reconstruction with no
  arguments should open the game, not write a bitmap. A reconstruction whose
  default output is a file is a converter; the burden of proof is to be the
  game.
- **Closing the window and `SIGTERM` both end the process at once, and both go
  in on the first day.** Not when the frame is finished, not when the game loop
  next looks — immediately, from wherever the process happens to be. *How* to
  write the way out is under *Leaving* below; what belongs here is that it is
  not a finishing touch.

  Closing the window is the half that gets written. The signal is the half that
  gets forgotten, and it is the one every tool depends on: `timeout`, a test
  harness, a script that runs the port and reads its frames, a person pressing
  Ctrl-C. **SDL is not enough on its own.** It turns a signal into an
  `SDL_EVENT_QUIT`, which only arrives wherever the port pumps events, so a run
  busy anywhere else ignores the signal entirely — and `timeout` without `-k`
  then waits forever for a child that will never leave, so both processes stay.
  Install a plain `SIGTERM`/`SIGINT`/`SIGHUP` handler beside whatever SDL does.

  The cost of not having it is invisible and compounding, which is why it has
  to be early. Here it was noticed only after **thirteen** abandoned runs had
  been burning a core each for hours, and every measurement taken while they
  were — frame rates, frame counts, anything with a clock in it — had to be
  thrown away and taken again on a quiet machine. A crash announces itself;
  this does not.
- **Grab the mouse, and always give it a release.** A DOS game that uses the
  mouse owns it completely: it hides the driver's pointer, sets its own range
  in its own coordinates, and draws its own cursor. A window that lets the
  host pointer wander out of it while the game still thinks the pointer is
  moving does not reproduce that — the game's cursor stops at the edge of your
  desktop instead of at the edge of the game's range, and the two disagree
  about where the pointer is.

  So capture it: SDL3's relative mouse mode, tracking `xrel`/`yrel` rather
  than an absolute position — which is also what the original works in, since
  it asks the driver for *mickeys* and sets the mickey-to-pixel ratio itself.

  **A grab without a release is a bug, not a feature.** Bind Ctrl+Alt to hand
  the pointer back — the gesture DOSBox trained everyone to reach for — and
  take it again on a click in the window. Release it on the way out, too: a
  window that exits still holding the pointer leaves the user with no mouse
  and no obvious reason why.

Do not reach for SDL's higher-level conveniences to stand in for something the
original did itself. The composed frame is the port's own 8-bit indexed buffer,
built by transcribed code; SDL3 gets it to a window and hands back input, and
that is the whole of its job. If SDL is scaling, filtering or blending
something the original decided for itself, the port has quietly stopped being
the reconstruction.

## Leaving: a transcribed loop has no way out, and that is the transcription being right

The original owns the machine. Its screens end when the game says so, there is
no window to close and no shell to interrupt, so its loops leave on the keys
the game gives them and on nothing else. Transcribe one faithfully and the
port has no escape at all.

In the Lemmings port a level-code screen was transcribed from a loop that
leaves on Enter and nothing else. SDL delivers Ctrl+C as a quit *event*, the
loop dropped it along with every other key outside A-Z, and the process could
only be killed. A player reported it as a lock-up.

**Leaving: put the way out in the IO layer, once.** A "has it closed" flag
threaded through every transcribed loop puts a host concern inside routines
that are meant to read as the game, and has to be remembered at every new loop
— which is exactly how it gets missed. One function that ends the process,
called from every quit-event site and from a `SIGINT`/`SIGTERM` handler, and no
transcribed loop needs to know it can happen.

**It must `_exit`, not `exit`.** Calling the toolkit's shutdown and then
`exit` runs whatever teardown is registered with `atexit` over the same
handles — closing the window segfaulted, while Ctrl+C did not, because the
signal path was already `_exit`. Two ways out of a program are two teardowns
that will differ. The window manager reclaims a window from a process that is
gone.

**And a page flip has to be told which buffer is up.** The original points the
display at whatever it just composed and cannot get this wrong; a port holding
a pointer can, silently — the same screen reported "nothing changes when I
type", because the flip still aimed at the previous screen's buffer. Set it
from every screen that runs its own loop, and clear it when that buffer is
freed.

## Lay a packed struct over the image; do not write `#define` per address

The obvious way to reach the program's variables is a define per address and
`g_image[FOO]` at each use. It works and it is a trap, for two reasons the
compiler cannot see: the *width* of a field is chosen afresh at every call site,
so a byte read as a word is a bug nothing catches, and a wrong address is
simply a wrong address.

Instead declare the load image as one packed struct with explicit padding, and
**assert every field's offset at compile time**:

```c
typedef struct __attribute__((packed)) {
    uint8_t  _pad_00[5253];
    uint8_t  speed_step;                /* 0x1485 */
    uint16_t frame_delay;               /* 0x1487 */
} game_vars;

#define gv (*(game_vars *)g_image)      /* the same bytes as g_image */

/* _Static_assert is C11; in C99 the negative-array-size trick names the
 * field in the error message, which is what you want at 3am. */
#define ENSURE_IMG_AT(field, off) \
    typedef char ensure_img_at_##field[offsetof(game_vars, field) == (off) ? 1 : -1]
ENSURE_IMG_AT(frame_delay, 0x1487);
```

Now every address in the disassembly is machine-checked. Get one padding length
wrong and every field after it shifts, the build fails, and it names the first
one that moved.

Practical rules, each of which was learned the hard way:

- **Generate the struct from a table; never hand-write padding.** Keep
  `(offset, name, type, size, comment)` somewhere and emit the struct and its
  asserts. The generator should **refuse overlaps** — that check is worth more
  than the convenience.
- **Hex for addresses, decimal for quantities.** An offset, a handler, a mask
  and a cell value are what the program means as addresses or bit patterns, so
  they stay hex. A padding length, a row, a column, a width, a pixel count and
  a scan line are counts of things, and hex invites reading them as addresses.
  `reveal[7][1092]`, not `reveal[7][0x444]`.

  The disassembly spells *every* immediate in hex, so a transcription inherits
  hex everywhere and this has to be applied deliberately. Do it as you write
  each routine rather than as a sweep afterwards: the same literal is a
  quantity on one line and an address on the next - a stride of `0x34` bytes
  and a screen offset of `0x34` can sit four lines apart - so a later pass
  cannot be done by substitution and has to be read line by line. If you do
  end up sweeping, the check is cheap and total: the built binary should be
  **byte-identical** before and after, because none of it changes behaviour.
- **Records get their own types**, with the size asserted too — the entity
  node, the ball, the level, the per-player save. `sizeof(ball_t) == 0x1e`
  catches what field offsets alone cannot.
- **Name the checks so a failure names itself.** `ENSURE_IMG_AT`,
  `ENSURE_BALL_AT`, `ENSURE_SIZE`, and generate the typedef with the same
  prefix — the error you read at 3am should say which check caught it.
- **The packing is load-bearing.** The struct must land on the program's own
  addresses, and in a 16-bit binary most words sit at odd offsets. There is no
  "unpacked, naturally aligned" variant that is still the image, and no
  build-time choice between them: drop the attribute and the fields move, which
  the asserts refuse to compile. Worth knowing before someone proposes it as an
  optimisation — and on x86 it buys nothing anyway, since unaligned access is
  native.

  The packing is a symptom, not the problem: it is forced by the image being
  the authoritative store. Having both layouts from one definition — `#ifdef`
  around the padding and the attribute — is easy; *earning the right to compile
  the unpacked one* is the work, and it divides in two. Most struct-to-offset
  bridges turn out to be self-inflicted: a routine takes an offset because the
  verifier dispatches it by address with the original's register arguments, so
  `draw(img_off(b->sprite))` only wants to be `draw(b->sprite)`. What is real is
  where the original **stores** an image address inside its own data — a linked
  list's next pointer, an address parked in a record and compared against
  another. Those are the game's own 16-bit values, and until they have a
  representation that is not an offset, the unpacked struct cannot be the
  state. Count both before estimating: the first kind is mechanical, the second
  is design.
- **Some offsets must stay offsets.** Where the original passed an image
  address in a register, or *stored* one in a structure, the value is an
  address and has to remain one. Bridge with a helper — `img_off(&gv.balls[i])`
  and `ball_at(off)` — rather than changing every signature.
- **It assumes little-endian**, where a hand-written `lo | hi << 8` accessor did
  not. For a DOS binary that is a fair trade; write it down rather than let it
  be discovered.
- **Convert in themed batches and verify each** against the original. Choose
  the route that exercises *that* batch: the keyboard route for the input
  fields, the menu route for the banner.

What this finds, which is the real argument for it. On one 8,000-line
transcription it turned up: four variables named after the wrong feature
entirely (a laser's, when the writes came from the safety net); three bytes
carrying two names each, defined in two different files; a pool declared as
four records when only three fit before the next variable, with the wrong
count duplicated in a second file under different member names; and a field
that looked six bytes long whose seventh and eighth were a different variable
altogether. None of these were behaving incorrectly. All of them were lies in
the notes, and the padding arithmetic is what refused them.

Two things it will not catch, so check them by hand:

- **The trailing length of the last field before padding.** Offsets are pinned
  on one side only. If a table is really three entries and you declare four,
  nothing objects unless it collides with what follows.
- **An array in a boolean context.** Converting `img_w(TABLE)` to `gv.table`
  where the field is an array gives a pointer, which is *always true* — the
  exact inversion of a test that was always false. It compiles silently. It
  wants `gv.table[0]`.
