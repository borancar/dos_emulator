# SPDX-License-Identifier: GPL-2.0-or-later
"""The loaded LE as the runner maps it: what the tools here share.

Offset N of `image` is linear address N. The code is every executable
object; `delta` must be the game's `load_delta` (game.h).
"""
import argparse

from dos_emulator.le import LE


class Image:
    def __init__(self, exe, delta):
        le = LE(open(exe, "rb").read())
        self.image = le.image(delta)
        self.entry = le.entry(delta)
        code = [o for o in le.objects if o.flags & 4]
        self.code_base = min(o.base for o in code) + delta
        self.code_end = max(o.end for o in code) + delta

    def in_code(self, a):
        return self.code_base <= a < self.code_end


def arguments(doc):
    ap = argparse.ArgumentParser(description=doc, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("--exe", required=True, help="the LE executable")
    ap.add_argument("--delta", type=lambda s: int(s, 0), default=0x100000,
                    help="the game's load_delta (default 0x100000)")
    return ap
