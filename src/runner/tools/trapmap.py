#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
"""Place the runner's addresses in the routines that contain them.

    MYGAME_BREAK=0x13adca ./mygame > out/log          # or any run that faulted
    python3 trapmap.py --exe GAME.EXE --map out/codemap.json log out/log

    MYGAME_SITES=out/sites.txt ./mygamen              # every trap site
    python3 trapmap.py --exe GAME.EXE --map out/codemap.json sites out/sites.txt

    python3 trapmap.py --exe GAME.EXE --map out/codemap.json at 0x13af8d ...

Routines are the code map's (codemap.py --json). `log` follows each [break],
[dump], [watch], [cpu] and [unhandled] report with a backtrace: the reported
address, then every stack word that has a `call` just before it. Compiled
code keeps no frame chain, so a stale return address left on the stack can
appear among the live ones.

`--names FILE` is the project's reading of the binary, as JSON:

    {"names": {"0x116210": "timer ISR (INT 08h)"},
     "handlers": ["0x116210"]}

`handlers` are routines entered by address and never called - interrupt
handlers - which the code map folds into the routine before them.
"""
import bisect
import collections
import json
import os
import re
import sys

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import leimage

class Map:
    def __init__(self, guest, map_path, names_path):
        if not os.path.exists(map_path):
            sys.exit(f"{map_path} is missing: run codemap.py --json {map_path}")
        self.names, handlers = {}, []
        if names_path:
            doc = json.load(open(names_path))
            self.names = {int(k, 0): v for k, v in doc.get("names", {}).items()}
            handlers = [int(h, 0) for h in doc.get("handlers", [])]
        spans = {r["start"]: r["span"] for r in json.load(open(map_path))["routines"]}
        for h in handlers:
            for start, span in list(spans.items()):
                if start < h < start + span:
                    spans[start], spans[h] = h - start, start + span - h
        self.routines = sorted(spans.items())
        self.starts = [s for s, _ in self.routines]
        self.guest = guest
        self.image = guest.image

    def routine_of(self, a):
        i = bisect.bisect_right(self.starts, a) - 1
        if i >= 0 and a < self.starts[i] + self.routines[i][1]:
            return self.starts[i]
        return None

    def describe(self, a):
        r = self.routine_of(a)
        if r is None:
            where = "in no mapped routine" if self.guest.in_code(a) else "outside the code"
            return f"{a:#08x}  {where}"
        name = self.names.get(r, "")
        return f"{a:#08x}  sub_{r:x}+{a - r:#x}" + (f"  {name}" if name else "")

    def is_return_address(self, a):
        """True if the bytes before `a` are a call: rel32, or FF /2."""
        if not self.guest.code_base + 7 <= a < self.guest.code_end:
            return False
        b = lambda back: self.image[a - back]
        if b(5) == 0xE8:
            target = (a + int.from_bytes(self.image[a - 4:a], "little", signed=True)) & 0xFFFFFFFF
            if self.guest.in_code(target):
                return True
        if b(2) == 0xFF and (b(1) & 0xF8) in (0xD0, 0x10) and b(1) & 7 not in (4, 5):
            return True
        if b(3) == 0xFF and (b(2) & 0xF8) == 0x50 and b(2) & 7 != 4:
            return True
        if b(6) == 0xFF and (b(5) == 0x15 or ((b(5) & 0xF8) == 0x90 and b(5) & 7 != 4)):
            return True
        return b(7) == 0xFF and b(6) == 0x14


def annotate_log(m, path):
    # A breakpoint names its address first; the other reports end with it.
    pc = re.compile(r"\[break\] (0x[0-9a-f]+)|\[(?:dump|cpu|watch|unhandled)\].*?\bat (0x[0-9a-f]+)")
    for line in open(path, errors="replace"):
        line = line.rstrip("\n")
        print(line)
        hit = pc.search(line)
        if hit:
            print("      pc   " + m.describe(int(hit.group(1) or hit.group(2), 16)))
        if re.search(r"\[(?:break|cpu|unhandled)\] stack:", line):
            for word in line.split("stack:", 1)[1].split():
                a = int(word, 16)
                if m.is_return_address(a):
                    print("      from " + m.describe(a))


def table(m, path):
    per = collections.defaultdict(collections.Counter)
    for line in open(path):
        eip, kind, n = line.split()
        eip = int(eip, 16)
        r = m.routine_of(eip)
        per[r if r is not None else eip][f"{kind}@{eip:#x}"] += int(n)
    for start, kinds in sorted(per.items(), key=lambda kv: -sum(kv[1].values())):
        print(f"{start:#08x}  {sum(kinds.values()):9d}  {m.names.get(start, '')}")
        print(" " * 19 + ", ".join(f"{k} x{v}" for k, v in kinds.most_common(4)))


def main():
    ap = leimage.arguments(__doc__)
    ap.add_argument("--map", required=True, help="codemap.py's --json output")
    ap.add_argument("--names", help="routine names and handlers, JSON")
    ap.add_argument("what", choices=("log", "sites", "at"))
    ap.add_argument("args", nargs="+")
    args = ap.parse_args()
    m = Map(leimage.Image(args.exe, args.delta), args.map, args.names)
    if args.what == "at":
        for a in args.args:
            print(m.describe(int(a, 16)))
    elif args.what == "log":
        annotate_log(m, args.args[0])
    else:
        table(m, args.args[0])


if __name__ == "__main__":
    main()
