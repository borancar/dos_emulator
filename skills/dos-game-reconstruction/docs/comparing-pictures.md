# When the picture differs

Referenced from `SKILL.md`, *When something differs*.

## When the picture disagrees, read the registers — do not fit models

The single most expensive mistake available in this work: the port draws a
screen, it is *nearly* right, and you start proposing rules that would explain
the difference. Keyed or opaque? A shadow? A mask? An outline? Each one is
cheap to test, each scores 93-96%, and none of them is the answer, because the
answer is not a rule about pixels — it is what the original's blitter actually
programmed into the hardware.

A reconstruction of PC Lemmings spent **three sessions and seven models** on a
black halo around its menu sprites, plateauing at 96.42%. Recording the guest's
writes to the EGA sequencer and graphics controller — 32,806 of them in one
screen — then attributing each write into the affected rows to the
**instruction** that made it, found the cause in one pass: a second sprite, the
same size as the first, blitted ten rows lower in black. A drop shadow.

So when a composed screen is nearly right:

1. **Log the video-hardware writes.** Map mask, enable set/reset, write mode,
   bit mask. These say opaque or masked, and which planes are even involved.
2. **Attribute writes to the destination by instruction.** "What wrote this
   pixel?" is answerable and "what rule explains this pixel?" is not. Two
   different sprites landing in one region look like one strange sprite.
3. **Only then reason about compositing.**

A model that fits at 96% is not nearly right. It is wrong, and the shape of
the wrongness is telling you a second thing is being drawn.

### Sprites are not all composited the same way

Expect **both** in the same screen, and expect the choice to follow from what
the sprite is *for*:

- **Keyed** (index 0 transparent) is the default for artwork that sits on a
  background.
- **Opaque** — its own black included — for anything that must **erase** what
  it replaces. A label that swaps between two words, a rating name that cycles,
  an input field the player types into. If a sprite can change without the
  screen being redrawn, it is almost certainly opaque, and keying it out leaves
  the background showing through where the original has black.

Testing both costs a minute and settles it. Assuming one rule for the whole
screen cost this port four separate rounds.

### Blit sources point at scratch buffers

A game drawing at a **non-byte-aligned x** cannot just blit: it copies the
artwork into a scratch buffer and shifts the whole buffer right one bit at a
time (`shr`, then `rcr` down the bytes, repeated per bit), then blits that
byte-aligned. PC Lemmings does this at image `0x09360`.

So following a blit's source address lands on **anonymous memory**, not on
artwork, and it will do so every time. Three separate mysteries in that port —
a background "generated at run time", a bar of "solid fills", a font that was
"nowhere in any file" — were the same scratch buffer seen three times. The move
is to find what writes *into* the buffer, one step further back, and probe
*those* sources against the data files.

## When a comparison differs, emit three images and look at them

A percentage says how much is wrong. It never says **what**, and a number that
is perfectly accurate will still support a wrong conclusion. So the moment a
comparison is not zero, write three files and open them:

    <name>-original.png   what the emulator's screen actually holds
    <name>-port.png       what the port composed
    <name>-diff.png       the port, every differing pixel in magenta and
                          everything that agrees dimmed to a quarter

Render each side through **its own palette** rather than a shared one, so a
palette error shows as a colour difference instead of silently cancelling.
Crop with a row/column range and scale up; a 39-row strip at 2× is worth more
than the whole screen at 1×.

This is cheap — a PNG writer is twenty lines of `zlib` and `struct`, so it
needs no dependency — and it repeatedly finds in one glance what a score
cannot say at all:

- A residue reported as "114 pixels, almost all at piece edges, scattered" was
  a **single horizontal magenta line**: the top row of a preview the port drew
  one row too high. The fix was one constant, and the difference went to zero.
  The "scattered edges" description had been written down twice.
- A feature was declared absent because including it made the score worse —
  187 differing against 167. The differing pixels were in two tight clusters
  exactly where the level's objects are; the objects were there all along and
  the port was drawing them sixteen pixels to the right. **An aggregate score
  is a poor way to decide whether a feature belongs on a screen.**

Both of those cost a full round each, and in both the image would have shown
it immediately. Make the three-image dump the *first* thing you do with a
difference, not the last.

### Building it

One tool per project, because only the two file formats are project-specific.
`tools/diff_png.py` in the PC Lemmings reconstruction is the worked example:

```
uv run python tools/diff_png.py --capture out/menu.scrn --raw out/port.raw \
    --name out/menu [--rows Y0 Y1] [--cols X0 X1] [--scale N]

  region 640x78 at (0,0)
  differing : 114 of 49920  (99.77% agree)
    out/menu-original.png
    out/menu-port.png
    out/menu-diff.png
```

Four things about it are worth copying rather than reinventing:

- **Write PNG from the standard library.** No Pillow, no numpy — a
  reconstruction's whole claim is that its measurements are reproducible, and
  a picture-drawing dependency is a poor thing to stake that on. The entire
  encoder is below, and `check_snippets.py` in the skill's directory extracts it,
  parses it and runs it, so it cannot rot into something that merely looks
  right:

  ```python
  def write_png(path, w, h, rows):          # rows: h bytearrays of 3*w, RGB
      raw = bytearray()
      for r in rows:
          raw.append(0)                     # filter type 0
          raw += r
      def chunk(tag, data):
          return (struct.pack(">I", len(data)) + tag + data
                  + struct.pack(">I", zlib.crc32(tag + data) & 0xFFFFFFFF))
      with open(path, "wb") as f:
          f.write(b"\x89PNG\r\n\x1a\n")
          f.write(chunk(b"IHDR", struct.pack(">IIBBBBB", w, h, 8, 2, 0, 0, 0)))
          f.write(chunk(b"IDAT", zlib.compress(bytes(raw), 9)))
          f.write(chunk(b"IEND", b""))
  ```

- **Each side through its own palette.** The capture carries the guest's DAC;
  the port carries its own table. Convert both to RGB independently. Sharing
  one palette hides exactly the class of bug where the port's colours are
  wrong, and that class is common.

- **Compare indices, colour the diff.** Decide "differs" on the palette
  *index*, not the RGB — two different indices can share a colour, and you
  want to see that. Then draw the difference in a colour the game cannot
  produce (magenta on a 16-colour EGA palette) and dim the agreement, so the
  eye goes straight to the residue while the surrounding shape still reads.

- **Crop and scale.** `--rows 0 77 --scale 2` on a 39-row strip shows a
  one-pixel row offset that is invisible in a 640×350 thumbnail. Print the
  region and the count alongside, so the image and the number are never
  reported apart.

Nearest-neighbour scaling only, and never smooth or resample: the point is to
see individual pixels, and an interpolated diff image is a lie about which
ones differ.
