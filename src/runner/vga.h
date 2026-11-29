/* SPDX-License-Identifier: GPL-2.0-or-later */
#ifndef VGA_H
#define VGA_H
#include <stdint.h>

/* The card's state as the program sets it through the ports, and the planes. */
typedef struct {
    uint8_t  mode;
    int      chain4;
    uint8_t  map_mask;
    uint8_t  seq_index, gc_index, crtc_index, attr_index;
    uint8_t  gc[9];
    uint8_t  crtc[0x20];
    uint8_t  latches[4];
    uint8_t *planes[4];             /* 64 KB each; the backend says where */
    uint8_t *linear;                /* chained mode's flat 64 KB, natively; NULL = interleave the planes */
    uint8_t  dac[256][3];           /* 6-bit */
    uint8_t  dac_index, dac_phase, dac_rgb[3];
    int      dac_writes;
    uint32_t start_addr;
    uint8_t  crtc_offset;
    uint32_t a000_writes, a000_reads;
    double   vsync_hz;
} vga_t;

extern vga_t vga;

void     vga_init(void);
void     vga_set_mode(uint8_t mode);
void     vga_out(uint16_t port, uint8_t v);
uint8_t  vga_in(uint16_t port);
/* A CPU access to the A000 aperture, for a backend that can trap them. */
void     vga_write(uint32_t addr, int size, uint32_t value);
uint32_t vga_read(uint32_t addr, int size);
/* Compose the visible frame as palette indices, 320x200 (or w*h). */
void     vga_frame(uint8_t *out, int *w, int *h);
void     vga_palette_rgb(uint8_t rgb[256][3]);
#endif
