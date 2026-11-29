/* SPDX-License-Identifier: GPL-2.0-or-later */
/*
 * The VGA: the sequencer's map mask and chain-4 (3C4h/3C5h), the Graphics
 * Controller's write modes and latches (3CEh/3CFh), the CRTC's start address
 * (3D4h/3D5h), the DAC (3C8h/3C9h) and the retrace bit (3DAh). The model
 * dos_emulator's VgaDos carries, in C, for mode 13h chained and unchained.
 *
 * Memory is four planes. A backend that traps A000 accesses routes them
 * through vga_write/vga_read.
 */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "guest.h"
#include "vga.h"
#include "game.h"

vga_t vga;
static uint8_t plane_store[4][0x10000];

void vga_init(void)
{
    memset(&vga, 0, sizeof vga);
    for (int p = 0; p < 4; p++)
        vga.planes[p] = plane_store[p];
    vga.mode = 3;
    vga.chain4 = 1;
    vga.map_mask = 0x0F;
    vga.vsync_hz = 70.0;
    static const uint8_t gc0[9] = { 0, 0, 0, 0, 0, 0, 0, 0x0F, 0xFF };
    memcpy(vga.gc, gc0, 9);
}

void vga_set_mode(uint8_t mode)
{
    vga.mode = mode;
    /* INT 10h AH=00h reprograms the card: chained, every plane, GC reset,
     * CRTC in doubleword mode with the start at 0, and cleared memory. */
    vga.chain4 = 1;
    vga.map_mask = 0x0F;
    static const uint8_t gc0[9] = { 0, 0, 0, 0, 0, 0, 0, 0x0F, 0xFF };
    memcpy(vga.gc, gc0, 9);
    memset(vga.latches, 0, 4);
    memset(vga.crtc, 0, sizeof vga.crtc);
    /* Read back by programs that unchain by read-modify-write: the values
     * the BIOS leaves for mode 13h. */
    vga.gc[5] = 0x40;
    vga.gc[6] = 0x05;
    vga.crtc[0x09] = 0x41;
    vga.crtc[0x13] = 40;
    vga.crtc[0x14] = 0x40;
    vga.crtc[0x17] = 0xA3;
    vga.start_addr = 0;
    vga.crtc_offset = 40;
    for (int p = 0; p < 4; p++)
        memset(vga.planes[p], 0, 0x10000);
    if (vga.linear)
        memset(vga.linear, 0, 0x10000);
    if (mode == 0x13) {
        /* Not the BIOS's default 256-colour palette: a grey ramp. */
        for (int i = 0; i < 256; i++)
            vga.dac[i][0] = vga.dac[i][1] = vga.dac[i][2] = (uint8_t)(i & 0x3F);
    }
}

void vga_out(uint16_t port, uint8_t v)
{
    static int trace_crtc = -1;
    switch (port) {
    case 0x3C4: vga.seq_index = v; return;
    case 0x3C5:
        if (vga.seq_index == 2) vga.map_mask = v & 0x0F;
        else if (vga.seq_index == 4) {
            int c4 = (v & 0x08) != 0;
            if (c4 != vga.chain4) fop("[vga] chain-4 %s", c4 ? "ON" : "OFF (Mode X)");
            vga.chain4 = c4;
        }
        return;
    case 0x3CE: vga.gc_index = v; return;
    case 0x3CF: if (vga.gc_index < 9) vga.gc[vga.gc_index] = v; return;
    case 0x3D4: vga.crtc_index = v; return;
    case 0x3D5:
        if (trace_crtc < 0) trace_crtc = game_switch("CRTC") != NULL;
        if (trace_crtc) fop("[crtc] %02x = %02x", vga.crtc_index, v);
        if (vga.crtc_index < 0x20) vga.crtc[vga.crtc_index] = v;
        if (vga.crtc_index == 0x0C || vga.crtc_index == 0x0D)
            vga.start_addr = (uint32_t)vga.crtc[0x0C] << 8 | vga.crtc[0x0D];
        else if (vga.crtc_index == 0x13)
            vga.crtc_offset = v;
        return;
    case 0x3C8: vga.dac_index = v; vga.dac_phase = 0; return;
    case 0x3C9:
        vga.dac_rgb[vga.dac_phase++] = v & 0x3F;
        if (vga.dac_phase == 3) {
            memcpy(vga.dac[vga.dac_index], vga.dac_rgb, 3);
            vga.dac_index++;
            vga.dac_phase = 0;
            vga.dac_writes++;
        }
        return;
    case 0x3C0: return;             /* attribute controller: not modelled */
    case 0x3C6: case 0x3C2: case 0x3DA: return;
    }
}

uint8_t vga_in(uint16_t port)
{
    switch (port) {
    case 0x3DA: {
        /* Bit 3 vertical retrace at the frame rate, bit 0 display enable
         * toggling per read: the rule of dos_emulator's VgaDos. */
        static uint32_t n;
        n++;
        double t = now_seconds() * vga.vsync_hz;
        double phase = t - (double)(long)t;
        uint8_t vs = phase > 0.92 ? 0x08 : 0x00;
        return vs | (n & 1);
    }
    case 0x3C2: return 0x10;
    case 0x3C5: return vga.seq_index == 2 ? vga.map_mask : vga.seq_index == 4 ? (vga.chain4 ? 0x0E : 0x06) : 0;
    case 0x3CF: return vga.gc_index < 9 ? vga.gc[vga.gc_index] : 0;
    case 0x3D5: return vga.crtc_index < 0x20 ? vga.crtc[vga.crtc_index] : 0;
    case 0x3C9: return 0;
    case 0x3C7: return 0;
    }
    return 0;
}

static void write_byte(uint32_t off, uint8_t v)
{
    if (vga.chain4) {
        vga.planes[off & 3][off >> 2] = v;
        return;
    }
    off &= 0xFFFF;
    uint8_t mode = vga.gc[5] & 3, mask = vga.gc[8], rot = vga.gc[3] & 7, fn = (vga.gc[3] >> 3) & 3;
    for (int p = 0; p < 4; p++) {
        if (!(vga.map_mask & (1 << p)))
            continue;
        uint8_t val;
        if (mode == 1) {
            val = vga.latches[p];
        } else {
            uint8_t d;
            if (mode == 0) {
                d = (uint8_t)((v >> rot) | (v << (8 - rot)));
                if (vga.gc[1] & (1 << p))
                    d = (vga.gc[0] & (1 << p)) ? 0xFF : 0x00;
            } else if (mode == 2) {
                d = (v & (1 << p)) ? 0xFF : 0x00;
            } else {
                d = (vga.gc[0] & (1 << p)) ? 0xFF : 0x00;
                mask = vga.gc[8] & v;
            }
            uint8_t l = vga.latches[p];
            if (mode == 0 || mode == 2) {
                if (fn == 1) d &= l; else if (fn == 2) d |= l; else if (fn == 3) d ^= l;
            }
            val = (d & mask) | (l & ~mask);
        }
        vga.planes[p][off] = val;
    }
}

void vga_write(uint32_t addr, int size, uint32_t value)
{
    uint32_t off = addr - VGA_A000;
    vga.a000_writes++;
    for (int i = 0; i < size; i++)
        write_byte(off + i, (value >> (8 * i)) & 0xFF);
}

uint32_t vga_read(uint32_t addr, int size)
{
    uint32_t off = addr - VGA_A000, v = 0;
    vga.a000_reads++;
    for (int i = 0; i < size; i++) {
        uint32_t o = off + i;
        uint8_t b;
        if (vga.chain4) {
            b = vga.planes[o & 3][o >> 2];
        } else {
            o &= 0xFFFF;
            for (int p = 0; p < 4; p++)
                vga.latches[p] = vga.planes[p][o];
            b = vga.latches[vga.gc[4] & 3];
        }
        v |= (uint32_t)b << (8 * i);
    }
    return v;
}

void vga_frame(uint8_t *out, int *w, int *h)
{
    /* Mode 13h scans 400 lines and doubles each; a maximum-scan-line
     * register of 0 stops the doubling and shows 400 rows. */
    int doubled = (vga.crtc[0x09] & 0x1F) != 0 || vga.chain4;
    *w = 320;
    *h = doubled ? 200 : 400;
    if (vga.chain4) {
        /* Linear: byte n is pixel n - the planes interleaved four ways, or
         * the flat buffer a native backend maps at A000. */
        for (int y = 0; y < 200; y++)
            for (int x = 0; x < 320; x++) {
                uint32_t a = vga.start_addr * 4 + y * 320 + x;
                out[y * 320 + x] = vga.linear ? vga.linear[a & 0xFFFF]
                                              : vga.planes[a & 3][(a >> 2) & 0xFFFF];
            }
        return;
    }
    /* Mode X: each address holds four pixels, one per plane; a row is
     * offset*2 addresses; the start address is in bytes/words/dwords per
     * the CRTC's mode bits. */
    uint32_t mult = (vga.crtc[0x14] & 0x40) ? 4 : (vga.crtc[0x17] & 0x40) ? 1 : 2;
    uint32_t pitch = vga.crtc_offset ? vga.crtc_offset * 2 : 80;
    uint32_t start = vga.start_addr * mult;
    for (int y = 0; y < *h; y++)
        for (int x = 0; x < 320; x++) {
            uint32_t a = (start + y * pitch + (x >> 2)) & 0xFFFF;
            out[y * 320 + x] = vga.planes[x & 3][a];
        }
}

void vga_palette_rgb(uint8_t rgb[256][3])
{
    for (int i = 0; i < 256; i++)
        for (int c = 0; c < 3; c++) {
            uint8_t v = vga.dac[i][c] & 0x3F;
            rgb[i][c] = (uint8_t)((v << 2) | (v >> 4));
        }
}
