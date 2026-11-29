/* SPDX-License-Identifier: GPL-2.0-or-later */
#ifndef SB_H
#define SB_H
#include <stdint.h>

/* A Sound Blaster: the DSP, the mixer chip as a register file, one 8237 DMA
 * channel, and the IRQ. `dsp_major` 3 is a Pro, 4 a 16. base 0 = no card. */
void    sb_init(uint16_t base, int irq, int dma, int dsp_major, int dsp_minor);
int     sb_owns(uint16_t port);
void    sb_out(uint16_t port, uint8_t v);
uint8_t sb_in(uint16_t port);

/* Play up to `max` bytes of the DMA transfer into `out` (8-bit unsigned,
 * sb_channels() interleaved), stopping after a block that raised the IRQ.
 * Returns the bytes produced; 0 when nothing is playing. */
uint32_t sb_run(uint8_t *out, uint32_t max);
/* Advance by the wall clock, when no audio device does. */
void     sb_clock(void);
/* From the audio thread: give the guest's handler up to `micros` to
 * acknowledge the block that just completed. */
void     sb_wait_ack(unsigned micros);

uint32_t sb_rate(void);                 /* frames a second */
int      sb_channels(void);
int      sb_playing(void);
/* <PREFIX>_WAV: every byte played, raw. sb_dump adds what a stand-in for
 * the card played. */
void     sb_dump_open(const char *path);
void     sb_dump(const uint8_t *bytes, uint32_t n);

/* The audio device's callback is the card's clock. */
extern int sb_audio_driven;
/* Called after a block raises the IRQ, from the thread that played it. */
extern void (*sb_irq_notify)(void);
extern volatile int sb_irq_pending;     /* raised, not yet delivered */
extern int sb_irq;
extern uint32_t sb_blocks, sb_bytes, sb_unacked;
#endif
