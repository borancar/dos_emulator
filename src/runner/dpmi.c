/* SPDX-License-Identifier: GPL-2.0-or-later */
/*
 * DPMI, as DOS/4GW presented it to the program: INT 31h. The contract
 * dos_emulator/flat.py serves, in C: descriptors, DOS memory, vectors in
 * both modes, real-mode calls, extended memory by handle, the interrupt
 * flag.
 */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "guest.h"
#include "io.h"
#include "rm.h"
#include "game.h"

int g_dpmi_counts[0x1000];

static vector_t pm_vectors[256];
static uint16_t exc_sel[32];
static uint32_t exc_eip[32];

/* Extended memory: a free list of page-rounded blocks above the image. */
typedef struct { uint32_t addr, size; } block_t;
static block_t ext_free[64];
static int ext_nfree;
static block_t ext_used[256];      /* index + 1 is the handle */
static int ext_nused;
/* A DOS-memory selector per segment handed out, so a free by selector can
 * find its block. */
static struct { uint16_t seg, sel; } seg_sels[128];
static int nseg_sels;
/* A real-mode call waiting for the slice to end: the 16-bit core cannot run
 * inside the hook that asked for it. */
static struct { int pending; uint16_t ax; uint8_t intno; uint32_t st; } deferred;

void dpmi_init(uint32_t image_end)
{
    ext_free[0].addr = image_end;
    ext_free[0].size = game.ext_bytes;
    ext_nfree = 1;
}

vector_t io_pm_vector(uint8_t n)
{
    if (pm_vectors[n].sel || pm_vectors[n].eip)
        return pm_vectors[n];
    vector_t v = { SEL_CODE, n == 0x08 ? STUB_INT08 : STUB_IRET };
    return v;
}

int io_pm_vector_installed(uint8_t n)
{
    return pm_vectors[n].sel || pm_vectors[n].eip;
}

void dpmi_set_pm_vector(uint8_t n, uint16_t sel, uint32_t eip)
{
    pm_vectors[n].sel = sel;
    pm_vectors[n].eip = eip;
    fop("PM vector %02xh -> %04x:%08x", n, sel, eip);
}

uint16_t dpmi_seg_to_sel(uint16_t seg)
{
    for (int i = 0; i < nseg_sels; i++)
        if (seg_sels[i].seg == seg)
            return seg_sels[i].sel;
    int sel = cpu_desc_alloc(1);
    desc_t d = { seg * 16u, 0xFFFF, 0x92, 0 };
    cpu_desc_set((uint16_t)sel, &d);
    if (nseg_sels < 128) {
        seg_sels[nseg_sels].seg = seg;
        seg_sels[nseg_sels].sel = (uint16_t)sel;
        nseg_sels++;
    }
    return (uint16_t)sel;
}

/* A selector for a DOS block of `paras` paragraphs at `seg`. */
uint16_t dpmi_dos_block_sel(uint16_t seg, uint32_t paras)
{
    uint16_t sel = dpmi_seg_to_sel(seg);
    desc_t d = { seg * 16u, paras ? paras * 16u - 1 : 0, 0x92, 0 };
    cpu_desc_set(sel, &d);
    return sel;
}

static uint32_t ext_alloc(uint32_t size)
{
    size = (size + 0xFFF) & ~0xFFFu;
    for (int i = 0; i < ext_nfree; i++) {
        if (ext_free[i].size >= size) {
            uint32_t addr = ext_free[i].addr;
            ext_free[i].addr += size;
            ext_free[i].size -= size;
            if (ext_free[i].size == 0) {
                memmove(&ext_free[i], &ext_free[i + 1], (ext_nfree - i - 1) * sizeof ext_free[0]);
                ext_nfree--;
            }
            return addr;
        }
    }
    return 0;
}

static void ext_release(uint32_t addr, uint32_t size)
{
    /* Insert sorted, then coalesce. */
    int i = 0;
    while (i < ext_nfree && ext_free[i].addr < addr)
        i++;
    if (ext_nfree >= 64)
        return;
    memmove(&ext_free[i + 1], &ext_free[i], (ext_nfree - i) * sizeof ext_free[0]);
    ext_free[i].addr = addr;
    ext_free[i].size = size;
    ext_nfree++;
    for (int j = 0; j + 1 < ext_nfree;) {
        if (ext_free[j].addr + ext_free[j].size == ext_free[j + 1].addr) {
            ext_free[j].size += ext_free[j + 1].size;
            memmove(&ext_free[j + 1], &ext_free[j + 2], (ext_nfree - j - 2) * sizeof ext_free[0]);
            ext_nfree--;
        } else {
            j++;
        }
    }
}

static uint32_t ext_largest(void)
{
    uint32_t m = 0;
    for (int i = 0; i < ext_nfree; i++)
        if (ext_free[i].size > m)
            m = ext_free[i].size;
    return m;
}

static uint32_t ext_total_free(void)
{
    uint32_t m = 0;
    for (int i = 0; i < ext_nfree; i++)
        m += ext_free[i].size;
    return m;
}

static void fail(uint16_t code)
{
    CF_SET();
    SET_AX(code);
}

static uint32_t es_edi(void) { return cpu_desc_base(R.es) + R.edi; }

void dpmi_int31(void)
{
    uint16_t ax = AX, bx = BX, cx = CX, dx = DX;
    g_dpmi_counts[ax & 0xFFF]++;
    CF_CLR();
    switch (ax) {
    case 0x0000: {                           /* allocate descriptors */
        int first = cpu_desc_alloc(cx ? cx : 1);
        if (first < 0) { fail(0x8011); return; }
        SET_AX(first);
        return;
    }
    case 0x0001: return;                     /* free descriptor */
    case 0x0002: SET_AX(dpmi_seg_to_sel(bx)); return;  /* segment to descriptor */
    case 0x0003: SET_AX(8); return;          /* selector increment */
    case 0x0006: {                           /* get segment base */
        uint32_t base = cpu_desc_base(bx);
        SET_CX(base >> 16);
        SET_DX(base & 0xFFFF);
        return;
    }
    case 0x0007: {                           /* set segment base */
        desc_t d; cpu_desc_get(bx, &d);
        d.base = (uint32_t)cx << 16 | dx;
        cpu_desc_set(bx, &d);
        return;
    }
    case 0x0008: {                           /* set segment limit */
        desc_t d; cpu_desc_get(bx, &d);
        d.limit = (uint32_t)cx << 16 | dx;
        cpu_desc_set(bx, &d);
        return;
    }
    case 0x0009: {                           /* set access rights */
        desc_t d; cpu_desc_get(bx, &d);
        /* CL the access byte, CH bits 6-7 the D/B and G bits. DPL stays 0:
         * under Unicorn the CPU runs at ring 0. */
        d.access = ((cx & 0xFF) & ~0x60) | 0x80;
        d.flags = (d.flags & 0x3) | (((cx >> 8) & 0xC0) >> 4);
        cpu_desc_set(bx, &d);
        return;
    }
    case 0x000A: {                           /* create alias */
        desc_t d; cpu_desc_get(bx, &d);
        int sel = cpu_desc_alloc(1);
        d.access = 0x92;
        cpu_desc_set((uint16_t)sel, &d);
        SET_AX(sel);
        return;
    }
    case 0x000B: {                           /* get descriptor */
        desc_t d; cpu_desc_get(bx, &d);
        uint32_t lim = d.limit, fl = d.flags;
        if (lim > 0xFFFFF) { lim >>= 12; fl |= 8; }
        uint32_t lo = (lim & 0xFFFF) | (d.base & 0xFFFF) << 16;
        uint32_t hi = ((d.base >> 16) & 0xFF) | (uint32_t)d.access << 8 | ((lim >> 16) & 0xF) << 16 | (fl & 0xF) << 20 | (d.base & 0xFF000000u);
        G32(es_edi()) = lo;
        G32(es_edi() + 4) = hi;
        return;
    }
    case 0x000C: {                           /* set descriptor */
        uint32_t lo = G32(es_edi()), hi = G32(es_edi() + 4);
        desc_t d;
        d.base = (lo >> 16) | (hi & 0xFF) << 16 | (hi & 0xFF000000u);
        d.limit = (lo & 0xFFFF) | ((hi >> 16) & 0xF) << 16;
        d.flags = (hi >> 20) & 0xF;
        if (d.flags & 8) d.limit = d.limit << 12 | 0xFFF;
        d.access = (((hi >> 8) & 0xFF) & ~0x60) | 0x80;
        cpu_desc_set(bx, &d);
        return;
    }
    case 0x0100: {                           /* allocate DOS memory */
        uint32_t seg = dos_alloc_paras(bx);
        if (!seg) { SET_BX(dos_largest_paras()); fail(0x0008); return; }
        uint16_t sel = dpmi_dos_block_sel((uint16_t)seg, bx);
        SET_AX(seg);
        SET_DX(sel);
        fop("DPMI ALLOC DOS %#x paragraphs -> seg %04x sel %04x", bx, seg, sel);
        return;
    }
    case 0x0101: {                           /* free DOS memory */
        uint32_t seg = cpu_desc_base(dx) >> 4;
        int ok = dos_free_paras(seg);
        fop("DPMI FREE DOS seg %04x -> %s", seg, ok ? "ok" : "NOT A BLOCK");
        if (!ok) fail(0x0009);
        return;
    }
    case 0x0102: {                           /* resize DOS memory */
        uint32_t seg = cpu_desc_base(dx) >> 4, largest;
        if (!dos_resize_paras(seg, bx, &largest)) { SET_BX(largest); fail(0x0008); return; }
        dpmi_dos_block_sel((uint16_t)seg, bx);
        return;
    }
    case 0x0200: {                           /* get real-mode vector */
        uint32_t v = rm_get_vector(bx & 0xFF);
        SET_CX(v >> 16);
        SET_DX(v & 0xFFFF);
        return;
    }
    case 0x0201:                             /* set real-mode vector */
        rm_set_vector(bx & 0xFF, cx, dx);
        fop("DPMI set RM vector %02xh -> %04x:%04x", bx & 0xFF, cx, dx);
        return;
    case 0x0202:                             /* get exception handler */
        SET_CX(exc_sel[bx & 0x1F] ? exc_sel[bx & 0x1F] : SEL_CODE);
        R.edx = exc_eip[bx & 0x1F];
        return;
    case 0x0203:                             /* set exception handler */
        exc_sel[bx & 0x1F] = cx;
        exc_eip[bx & 0x1F] = R.edx;
        return;
    case 0x0204: {                           /* get protected-mode vector */
        vector_t v = io_pm_vector(bx & 0xFF);
        SET_CX(v.sel);
        R.edx = v.eip;
        return;
    }
    case 0x0205:                             /* set protected-mode vector */
        dpmi_set_pm_vector(bx & 0xFF, cx, R.edx);
        return;
    case 0x0300:                             /* simulate real-mode interrupt */
        if (rm_interrupt(bx & 0xFF, es_edi()))
            return;
        /* fall through */
    case 0x0301: case 0x0302:                    /* call real-mode procedure, far or iret frame */
        if (!rm_has_core()) {
            const rmcall_t *c = GP(es_edi());
            unhandled(1, "DPMI %04xh: real-mode code at %04x:%04x, and this build has no 16-bit core", ax, c->cs, c->ip);
            fail(0x8021);
            return;
        }
        deferred.pending = 1;
        deferred.ax = ax;
        deferred.intno = bx & 0xFF;
        deferred.st = es_edi();
        cpu_stop();
        return;
    case 0x0303: {                           /* allocate real-mode callback */
        uint16_t seg, off;
        if (!rm_alloc_callback(R.ds, R.esi, es_edi(), &seg, &off)) { fail(0x8015); return; }
        SET_CX(seg);
        SET_DX(off);
        return;
    }
    case 0x0304: return;                     /* free real-mode callback */
    case 0x0400:                             /* version: 0.90, 386, PICs at 08h and 70h */
        SET_AX(0x005A);
        SET_BX(0x0003);
        SET_CX(0x0003);
        SET_DX(0x0870);
        return;
    case 0x0500: {                           /* free memory information */
        uint8_t *info = GP(es_edi());
        memset(info, 0xFF, 0x30);
        uint32_t largest = ext_largest(), total = ext_total_free();
        G32((uintptr_t)info + 0x00) = largest;
        G32((uintptr_t)info + 0x04) = largest >> 12;
        G32((uintptr_t)info + 0x08) = largest >> 12;
        G32((uintptr_t)info + 0x0C) = game.ext_bytes >> 12;
        G32((uintptr_t)info + 0x10) = total >> 12;
        G32((uintptr_t)info + 0x14) = game.ext_bytes >> 12;
        G32((uintptr_t)info + 0x18) = game.ext_bytes >> 12;
        G32((uintptr_t)info + 0x1C) = total >> 12;
        return;
    }
    case 0x0501: {                           /* allocate memory block */
        uint32_t size = (uint32_t)bx << 16 | cx;
        uint32_t addr = ext_alloc(size);
        if (!addr || ext_nused >= 256) { fail(0x8013); return; }
        ext_used[ext_nused].addr = addr;
        ext_used[ext_nused].size = (size + 0xFFF) & ~0xFFFu;
        ext_nused++;
        uint32_t h = (uint32_t)ext_nused;
        SET_BX(addr >> 16);
        SET_CX(addr & 0xFFFF);
        SET_SI(h >> 16);
        SET_DI(h & 0xFFFF);
        fop("DPMI ALLOC %#x -> %#x handle %u", size, addr, h);
        return;
    }
    case 0x0502: {                           /* free memory block */
        uint32_t h = (R.esi & 0xFFFF) << 16 | (R.edi & 0xFFFF);
        if (h == 0 || h > (uint32_t)ext_nused || ext_used[h - 1].size == 0) { fail(0x8023); return; }
        ext_release(ext_used[h - 1].addr, ext_used[h - 1].size);
        fop("DPMI FREE handle %u", h);
        ext_used[h - 1].size = 0;
        return;
    }
    case 0x0503: {                           /* resize memory block */
        uint32_t h = (R.esi & 0xFFFF) << 16 | (R.edi & 0xFFFF);
        uint32_t size = (uint32_t)bx << 16 | cx;
        if (h == 0 || h > (uint32_t)ext_nused || ext_used[h - 1].size == 0) { fail(0x8023); return; }
        uint32_t addr = ext_alloc(size);
        if (!addr || ext_nused >= 256) { fail(0x8013); return; }
        block_t old = ext_used[h - 1];
        memcpy(GP(addr), GP(old.addr), old.size < size ? old.size : size);
        ext_release(old.addr, old.size);
        ext_used[h - 1].size = 0;
        ext_used[ext_nused].addr = addr;
        ext_used[ext_nused].size = (size + 0xFFF) & ~0xFFFu;
        ext_nused++;
        uint32_t nh = (uint32_t)ext_nused;
        SET_BX(addr >> 16);
        SET_CX(addr & 0xFFFF);
        SET_SI(nh >> 16);
        SET_DI(nh & 0xFFFF);
        fop("DPMI RESIZE handle %u -> %#x at %#x handle %u", h, size, addr, nh);
        return;
    }
    case 0x0600: case 0x0601: case 0x0602: case 0x0603: return;     /* lock, unlock: nothing pages */
    case 0x0604: SET_BX(0); SET_CX(0x1000); return;  /* page size */
    case 0x0800: case 0x0801: return;            /* physical address mapping */
    case 0x0900: case 0x0901: case 0x0902: {     /* virtual interrupt state */
        int was = cpu_if();
        if (ax == 0x0900) R.eflags &= ~0x200u;
        if (ax == 0x0901) R.eflags |= 0x200u;
        SET_AL(was);
        return;
    }
    case 0x0E00: SET_AX(0x004D); return;     /* coprocessor status */
    case 0x0E01: return;                     /* set coprocessor emulation */
    }
    unhandled(1, "DPMI %04xh BX=%04x CX=%04x DX=%04x", ax, bx, cx, dx);
    fail(0x8001);
}

int dpmi_pending_rm(void)
{
    if (!deferred.pending)
        return 0;
    deferred.pending = 0;
    if (deferred.ax == 0x0300)
        rm_interrupt_deferred(deferred.intno, deferred.st);
    else
        rm_procedure(deferred.ax, deferred.st);
    return 1;
}

void dpmi_report(void)
{
    printf("=== DPMI functions used ===\n");
    for (int i = 0; i < 0x1000; i++)
        if (g_dpmi_counts[i])
            printf("  AX=%04xh x%d\n", i, g_dpmi_counts[i]);
    printf("=== protected-mode vectors installed ===\n");
    for (int i = 0; i < 256; i++)
        if (pm_vectors[i].sel || pm_vectors[i].eip)
            printf("  INT %02xh -> %04x:%08x\n", i, pm_vectors[i].sel, pm_vectors[i].eip);
}
