#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
"""Compare two captures of one screen, pixel by pixel.

    python3 compare_frames.py REFERENCE RUN [--name out/cmp]

Each is a PPM (the runner's `game.shot`) or a PNG (the Python emulator's,
whose window scale is undone here). Prints the count of differing pixels and
writes three images - reference, run, and the run with every differing pixel
in magenta - so a difference can be looked at rather than only counted.

Rendered RGB is compared, not palette indices: two DAC entries holding one
colour compare equal.
"""
import argparse
import os
import struct
import sys
import zlib

os.environ.setdefault("SDL_VIDEODRIVER", "dummy")
import pygame


def load(path):
    if path.endswith(".ppm"):
        with open(path, "rb") as f:
            assert f.readline().strip() == b"P6"
            w, h = map(int, f.readline().split())
            f.readline()
            data = f.read(w * h * 3)
        return w, h, data
    s = pygame.image.load(path)
    w, h = s.get_size()
    # The emulator scales its window; bring it back to the frame.
    scale = w // 320 if w % 320 == 0 else 1
    out = bytearray()
    for y in range(0, h, scale):
        for x in range(0, w, scale):
            out += bytes(s.get_at((x, y))[:3])
    return w // scale, h // scale, bytes(out)


def write_png(path, w, h, rows):
    raw = bytearray()
    for r in rows:
        raw.append(0)
        raw += r
    def chunk(tag, data):
        return struct.pack(">I", len(data)) + tag + data + struct.pack(">I", zlib.crc32(tag + data) & 0xFFFFFFFF)
    with open(path, "wb") as f:
        f.write(b"\x89PNG\r\n\x1a\n")
        f.write(chunk(b"IHDR", struct.pack(">IIBBBBB", w, h, 8, 2, 0, 0, 0)))
        f.write(chunk(b"IDAT", zlib.compress(bytes(raw), 9)))
        f.write(chunk(b"IEND", b""))


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("reference")
    ap.add_argument("runner")
    ap.add_argument("--name", default="out/cmp")
    ap.add_argument("--scale", type=int, default=2)
    args = ap.parse_args()
    pygame.init()
    w1, h1, a = load(args.reference)
    w2, h2, b = load(args.runner)
    if (w1, h1) != (w2, h2):
        raise SystemExit(f"sizes differ: {w1}x{h1} vs {w2}x{h2}")
    diff = 0
    rows_a, rows_b, rows_d = [], [], []
    for y in range(h1):
        ra, rb, rd = bytearray(), bytearray(), bytearray()
        for x in range(w1):
            i = (y * w1 + x) * 3
            pa, pb = a[i:i + 3], b[i:i + 3]
            same = pa == pb
            if not same:
                diff += 1
            for _ in range(args.scale):
                ra += pa
                rb += pb
                rd += bytes((255, 0, 255)) if not same else bytes(c // 4 for c in pb)
        for _ in range(args.scale):
            rows_a.append(bytes(ra)); rows_b.append(bytes(rb)); rows_d.append(bytes(rd))
    print(f"region {w1}x{h1}")
    print(f"differing : {diff} of {w1 * h1}  ({100.0 * (w1 * h1 - diff) / (w1 * h1):.2f}% agree)")
    for suffix, rows in (("reference", rows_a), ("runner", rows_b), ("diff", rows_d)):
        write_png(f"{args.name}-{suffix}.png", w1 * args.scale, h1 * args.scale, rows)
        print(f"  {args.name}-{suffix}.png")


if __name__ == "__main__":
    main()
