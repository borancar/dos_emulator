# SPDX-License-Identifier: GPL-2.0-or-later
#
# dos_emulator - run a DOS program under an emulated PC, as a reference for
# reimplementing it. Copyright (C) 2026 Boran Car.
#
# This program is free software; you can redistribute it and/or modify it
# under the terms of the GNU General Public License as published by the Free
# Software Foundation; either version 2 of the License, or (at your option)
# any later version.
"""A PMODE/W executable (a real-mode MZ stub followed by a `PMW1` payload).

PMODE/W is a DOS extender in the DOS/4GW mould: the program is 32-bit flat
code in a few objects, loaded wherever the extender finds room, with every
absolute address patched by a relocation. This class is the part of it that
`FlatMachine` needs and that LE gives it for DOS/4GW: the objects, the flat
memory image, the entry point and the stack - with the same interface as
`le.LE`, so a subclass can set `FlatMachine.loader = PMW1`.

Format, as read from the stub's own loader (PMODE/W v1.22):
  header   'PMW1', version major/minor, flags u16, entry object u32, entry
           offset u32, stack object u32, stack offset u32, object table
           offset, object count, relocation table offset, data offset
  object   virtual size, packed size, flags, relocation offset, relocation
           block count, unpacked size (six dwords); data follows in order
  reloc    block header (packed u16, unpacked u16), then 10-byte entries:
           type u8, source u32 (offset in this object), target object u8,
           target u32 (offset in that object). Only type 7 (32-bit offset)
           has been seen. Blocks and objects are packed with the LZ scheme
           below when packed < unpacked.
The packed stream is the one the stub's decoder at stub offset 0x1e1c reads:
a 32-bit bit reader, most significant bit first, 32 bits to the dword.
"""
import struct


def decode(src, expected):
    """PMODE/W's LZ decoder (PMW1 objects and relocation blocks)."""
    si = 0
    out = bytearray()
    ebp = 0
    dl = 0

    def lodsb():
        nonlocal si
        v = src[si]
        si += 1
        return v

    def getbit():
        nonlocal ebp, dl, si
        dl = (dl - 1) & 0xFF
        if dl & 0x80:
            ebp = struct.unpack_from("<I", src, si)[0]
            si += 4
            dl = 0x1F
        cf = (ebp >> 31) & 1
        ebp = (ebp << 1) & 0xFFFFFFFF
        return cf

    out.append(lodsb())                  # the first byte is a literal
    while True:
        if not getbit():                 # 0: a literal byte
            out.append(lodsb())
            continue
        bl = lodsb()
        bx = bl
        if getbit():
            if getbit():
                cl = (1 + getbit()) << 1
                bh = 0
                for _ in range(cl):
                    bh = ((bh << 1) | getbit()) & 0xFF
                bx = (bh << 8) | bl
            dh = 2
            n = 0
            while True:
                dh += 1
                n += 1
                if getbit():
                    cnt = dh
                    break
                if n == 4:
                    if getbit():
                        cnt = lodsb() + 0xF
                    else:
                        dh = 0
                        for _ in range(3):
                            dh = ((dh << 1) | getbit()) & 0xFF
                        cnt = (dh + 7) & 0xFF
                    break
        else:
            if getbit():
                bh = 0
                for _ in range(3):
                    bh = ((bh << 1) | getbit()) & 0xFF
                bx = (bh << 8) | bl
                cnt = 2
            else:
                bx = bl - 1
                if bx < 0:
                    break                # the end marker
                cnt = 2
        off = -bx - 1
        for _ in range(cnt):
            out.append(out[len(out) + off])
    if len(out) != expected:
        raise ValueError(f"decoded {len(out)} bytes, the header says {expected}")
    return bytes(out)


class Object:
    __slots__ = ("index", "vsize", "base", "flags", "data", "relocs")

    def __init__(self, index, vsize, base, flags, data, relocs):
        self.index, self.vsize, self.base = index, vsize, base
        self.flags, self.data, self.relocs = flags, data, relocs

    @property
    def end(self):
        return self.base + self.vsize


class PMW1:
    """The parsed executable. `image()` gives the flat, relocated memory."""

    DEFAULT_DELTA = 0x100000
    # PMODE/W chooses where objects go; a PMW1 has no preferred base. Ours
    # start at 0x10000 (as DD's code object does under LE) and each next one
    # at the next 64 KB boundary, so `base + delta` is the linear address.
    FIRST_BASE = 0x10000
    ALIGN = 0x10000

    def __init__(self, data):
        last, pages = struct.unpack_from("<2H", data, 2)
        mz = (pages - 1) * 512 + (last or 512)
        p = data[mz:]
        (sig, self.vmaj, self.vmin, self.flags, self.entry_obj, self.entry_off,
         self.stack_obj, self.stack_off, otab, n, rt, dat) = \
            struct.unpack_from("<4sBBHIIIIIIII", p, 0)
        if sig != b"PMW1":
            raise ValueError("not a PMW1 executable")
        self.objects = []
        base = self.FIRST_BASE
        pos = dat
        for i in range(n):
            vsize, psize, oflags, roff, nrel, usize = struct.unpack_from("<6I", p, otab + 24 * i)
            raw = p[pos:pos + psize]
            pos += psize
            body = decode(raw, usize) if psize < usize else raw
            blocks = []
            q = rt + roff
            for _ in range(nrel):
                pk, uk = struct.unpack_from("<2H", p, q)
                chunk = p[q + 4:q + 4 + pk]
                q += 4 + pk
                if pk < uk:
                    chunk = decode(chunk, uk)
                blocks += [struct.unpack_from("<BIBI", chunk, o) for o in range(0, len(chunk), 10)]
            self.objects.append(Object(i + 1, vsize, base, oflags, body, blocks))
            base = (base + vsize + self.ALIGN - 1) & ~(self.ALIGN - 1)

    def image(self, delta=DEFAULT_DELTA):
        top = max(o.end for o in self.objects) + delta
        img = bytearray(top)
        for o in self.objects:
            img[o.base + delta:o.base + delta + len(o.data)] = o.data
        for o in self.objects:
            for rtype, src, tobj, target in o.relocs:
                if rtype != 7:
                    raise NotImplementedError(f"relocation type {rtype}")
                struct.pack_into("<I", img, o.base + delta + src,
                                 (self.objects[tobj - 1].base + delta + target) & 0xFFFFFFFF)
        return img

    def entry(self, delta=DEFAULT_DELTA):
        return self.objects[self.entry_obj - 1].base + delta + self.entry_off

    def stack_top(self, delta=DEFAULT_DELTA):
        return self.objects[self.stack_obj - 1].base + delta + self.stack_off

    def describe(self, out=print, delta=DEFAULT_DELTA):
        out(f"PMW1 v{self.vmaj}.{self.vmin}; {len(self.objects)} objects; "
            f"loaded at base + {delta:#x}")
        for o in self.objects:
            out(f"  object {o.index}: linear {o.base + delta:#08x}-{o.end + delta:#08x}"
                f"  vsize {o.vsize:#x}  data {len(o.data):#x}  flags {o.flags:#x}"
                f"  relocs {len(o.relocs)}")
        out(f"  entry  {self.entry(delta):#08x}  (object {self.entry_obj} + {self.entry_off:#x})")
        out(f"  stack  {self.stack_top(delta):#08x}  (object {self.stack_obj} + {self.stack_off:#x})")
