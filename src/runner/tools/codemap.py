#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
"""Map a 32-bit LE's code before reading it.

Recursive descent from the entry point over the loaded image, following
calls, jumps and conditional branches, and reading switch tables where a
`jmp dword ptr [disp + reg*4]` names one. A compiler that keeps its jump
tables in the code object desynchronises a linear sweep at every table; the
only addresses worth trusting are the ones control flow reaches.

    python3 codemap.py --exe GAME.EXE                 # summary
    python3 codemap.py --exe GAME.EXE --ints          # which interrupts, with AX
    python3 codemap.py --exe GAME.EXE --routines      # every call target, sized
    python3 codemap.py --exe GAME.EXE --json out/codemap.json

Function starts are call targets plus the entry. A routine's extent is from
its start to the next start, which over-counts where data or padding sits
between two routines.

Seeds (`--seed ADDR`) add roots for code only reached through pointers the
descent cannot follow: interrupt handlers installed through DPMI, callbacks
stored in tables. The summary counts the `mov reg, imm` and `push imm` whose
immediate lands inside the code and is not reached: the pool such seeds come
from.

Needs capstone and dos_emulator.
"""
import collections
import json
import os
import struct
import sys

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import leimage

from capstone import Cs, CS_ARCH_X86, CS_MODE_32
from capstone.x86 import X86_OP_IMM, X86_OP_MEM, X86_REG_INVALID

CALL = "call"
JMP = "jmp"
COND = {"ja", "jae", "jb", "jbe", "jc", "je", "jz", "jg", "jge", "jl", "jle",
        "jna", "jnae", "jnb", "jnbe", "jnc", "jne", "jnz", "jng", "jnge", "jnl",
        "jnle", "jno", "jnp", "jns", "jo", "jp", "jpe", "jpo", "js", "jcxz",
        "jecxz", "loop", "loope", "loopne"}
STOP = {"ret", "retf", "iret", "iretd", "hlt"}


class CodeMap:
    def __init__(self, guest):
        self.guest = guest
        self.img = guest.image
        self.md = Cs(CS_ARCH_X86, CS_MODE_32)
        self.md.detail = True
        self.insns = {}            # address -> (size, mnemonic, op_str)
        self.calls = set()         # call targets
        self.callers = collections.defaultdict(set)
        self.jump_tables = {}      # table address -> entry count
        self.ints = []             # (address, intno, ax-or-None)
        self.imm_code_refs = collections.Counter()
        self.queue = []
        self.in_block_regs = {}

    def in_code(self, a):
        return self.guest.in_code(a)

    def read_table(self, table):
        """Consecutive dwords at `table` that point into the code object."""
        n = 0
        targets = []
        while n < 1024:
            a = table + n * 4
            if a + 4 > len(self.img):
                break
            v = struct.unpack_from("<I", self.img, a)[0]
            if not self.in_code(v):
                break
            targets.append(v)
            n += 1
        return targets

    def walk(self, start):
        if start in self.insns or not self.in_code(start):
            return
        self.queue.append(start)

    def run(self, roots):
        for r in roots:
            self.walk(r)
        while self.queue:
            a = self.queue.pop()
            self.block(a)
        # A jump table's bytes are data however they decode, and the descent
        # can flow into one: drop every instruction inside a table.
        for table, n in self.jump_tables.items():
            for a in list(self.insns):
                if table <= a < table + 4 * n:
                    del self.insns[a]

    def block(self, a):
        last_ax = None                  # last `mov eax/ax/ah/al, imm` seen
        while self.in_code(a) and a not in self.insns:
            ins = next(self.md.disasm(self.img[a:a + 16], a, count=1), None)
            if ins is None:
                self.insns[a] = (1, "(bad)", "")
                return
            self.insns[a] = (ins.size, ins.mnemonic, ins.op_str)
            m = ins.mnemonic
            ops = ins.operands
            if m == "mov" and len(ops) == 2 and ops[1].type == X86_OP_IMM:
                r = ins.reg_name(ops[0].reg) if ops[0].type == 1 else ""
                if r == "eax" or r == "ax":
                    last_ax = ops[1].imm & 0xFFFF
                elif r == "ah":
                    last_ax = ((ops[1].imm & 0xFF) << 8) | ((last_ax or 0) & 0xFF)
                elif r == "al":
                    last_ax = ((last_ax or 0) & 0xFF00) | (ops[1].imm & 0xFF)
                if self.in_code(ops[1].imm) and ops[0].type == 1:
                    self.imm_code_refs[ops[1].imm] += 1
            elif m == "push" and ops and ops[0].type == X86_OP_IMM and self.in_code(ops[0].imm):
                self.imm_code_refs[ops[0].imm] += 1
            if m == "int":
                self.ints.append((a, ops[0].imm, last_ax))
                last_ax = None
            if m == CALL:
                if ops[0].type == X86_OP_IMM:
                    t = ops[0].imm
                    self.calls.add(t)
                    self.callers[t].add(a)
                    self.walk(t)
                elif ops[0].type == X86_OP_MEM and ops[0].mem.base == X86_REG_INVALID \
                        and ops[0].mem.index != X86_REG_INVALID and ops[0].mem.scale == 4:
                    for t in self.read_table(ops[0].mem.disp):
                        self.calls.add(t)
                        self.callers[t].add(a)
                        self.walk(t)
                a += ins.size
                continue
            if m in COND:
                if ops[0].type == X86_OP_IMM:
                    self.walk(ops[0].imm)
                a += ins.size
                continue
            if m == JMP:
                if ops[0].type == X86_OP_IMM:
                    self.walk(ops[0].imm)
                elif ops[0].type == X86_OP_MEM and ops[0].mem.base == X86_REG_INVALID \
                        and ops[0].mem.index != X86_REG_INVALID and ops[0].mem.scale == 4:
                    table = ops[0].mem.disp
                    targets = self.read_table(table)
                    self.jump_tables[table] = len(targets)
                    for t in targets:
                        self.walk(t)
                return
            if m in STOP:
                return
            a += ins.size

    # ----------------------------------------------------------------- report
    def routines(self, extra_starts=()):
        starts = sorted(self.calls | set(extra_starts))
        out = []
        for i, s in enumerate(starts):
            nxt = starts[i + 1] if i + 1 < len(starts) else self.guest.code_end
            covered = sum(sz for a, (sz, _m, _o) in self.insns.items() if s <= a < nxt)
            out.append((s, nxt - s, covered, len(self.callers.get(s, ()))))
        return out


def main():
    ap = leimage.arguments(__doc__)
    ap.add_argument("--seed", action="append", default=[], help="extra root, hex")
    ap.add_argument("--ints", action="store_true")
    ap.add_argument("--routines", action="store_true")
    ap.add_argument("--json", default="")
    args = ap.parse_args()
    guest = leimage.Image(args.exe, args.delta)
    cm = CodeMap(guest)
    roots = [guest.entry] + [int(s, 0) for s in args.seed]
    size = guest.code_end - guest.code_base
    cm.run(roots)
    covered = sum(sz for sz, _m, _o in cm.insns.values())
    print(f"reached: {len(cm.insns)} instructions, {covered} bytes of "
          f"{size} in the code ({100.0 * covered / size:.1f}%)")
    print(f"call targets: {len(cm.calls)}; jump tables: {len(cm.jump_tables)} "
          f"({sum(cm.jump_tables.values())} entries)")
    unknown = [a for a in cm.imm_code_refs if a not in cm.calls and a not in cm.insns]
    print(f"immediates into the code that are not reached: {len(unknown)}"
          f" (seed candidates)")
    if args.ints:
        c = collections.Counter()
        for a, n, ax in cm.ints:
            c[(n, ax)] += 1
        for (n, ax), k in sorted(c.items(), key=lambda kv: (kv[0][0], kv[0][1] or -1)):
            axs = f"AX={ax:04x}" if ax is not None else "AX=?"
            sites = [f"{a:06x}" for a, nn, aa in cm.ints if (nn, aa) == (n, ax)]
            print(f"  INT {n:02x}h {axs:8s} x{k:<3d} at {' '.join(sites[:6])}"
                  f"{' ...' if len(sites) > 6 else ''}")
    if args.routines:
        for s, span, cov, ncall in cm.routines([guest.entry]):
            print(f"  {s:06x}  span {span:6d}  reached {cov:6d}  callers {ncall}")
    if args.json:
        with open(args.json, "w") as f:
            json.dump({"roots": roots,
                       "routines": [{"start": s, "span": sp, "reached": cv, "callers": nc}
                                    for s, sp, cv, nc in cm.routines([guest.entry])],
                       "ints": [{"at": a, "int": n, "ax": ax} for a, n, ax in cm.ints],
                       "jump_tables": {f"{k:#x}": v for k, v in cm.jump_tables.items()},
                       "seed_candidates": sorted(unknown)}, f, indent=1)
        print(f"wrote {args.json}")


if __name__ == "__main__":
    main()
