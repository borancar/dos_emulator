/* SPDX-License-Identifier: GPL-2.0-or-later */
/*
 * A Sound Blaster, as far as two programs' drivers have asked: DSP reset and
 * version, speaker, the time constant (40h) and the SB16 sample rate (41h),
 * 8-bit DMA output - single-cycle 14h/91h, auto-init 1Ch/90h with the block
 * size of 48h, and the SB16's C0h-CFh - the mixer as a register file, one
 * 8237 channel, and the IRQ acknowledged at base+0Eh. The model of
 * dos_emulator/sb.py, in C.
 *
 * A write of the 8237's address or count while the channel is active reloads
 * its current registers. After a block that raised the IRQ the card waits for
 * the acknowledge: sb_wait_ack from the audio thread, sb_clock otherwise.
 */
#include <pthread.h>
#include <stdio.h>
#include <string.h>
#include <time.h>

#include "guest.h"
#include "hw.h"
#include "sb.h"

#define CARD(port) (base && (port) >= base && (port) <= base + 0x0F)

static uint16_t base;
int sb_irq;
volatile int sb_irq_pending;
static int unacked;
static int dma_ch;
static uint8_t dsp_major, dsp_minor;
static uint8_t out_q[16];
static int out_n, out_h;
static uint8_t cmd, params[4];
static int nparams, want;
static int speaker;
static uint32_t rate = 11025, tc_rate;     /* frames a second; 40h's bytes a second */
static int channels = 1;
static uint8_t mixer_index, mixer[256];
/* The 8237 channel: base and current registers. */
static uint16_t dma_addr, dma_count;
static uint8_t dma_page, dma_mode;
static int dma_masked = 1, dma_flipflop;
static uint32_t cur_addr, cur_remaining, block_size, block_left;
static int dma_active, autoinit, autoinit_exit;
uint32_t sb_blocks, sb_bytes, sb_unacked;
int sb_audio_driven;
void (*sb_irq_notify)(void);
static FILE *dump;

/* The guest's thread programs the card and the audio thread plays it. A port
 * access never nests inside another. */
static pthread_mutex_t lock = PTHREAD_MUTEX_INITIALIZER;
static pthread_cond_t acked = PTHREAD_COND_INITIALIZER;

void sb_init(uint16_t b, int irq, int dma, int maj, int min)
{
    base = b;
    sb_irq = irq;
    dma_ch = dma;
    dsp_major = (uint8_t)maj;
    dsp_minor = (uint8_t)min;
}

int sb_owns(uint16_t port)
{
    if (!base)
        return 0;
    return CARD(port) || port < 0x10 || port == 0x81 || port == 0x82 || port == 0x83 || port == 0x87;
}

void sb_dump_open(const char *path) { dump = fopen(path, "wb"); }

void sb_dump(const uint8_t *bytes, uint32_t n)
{
    if (dump && n)
        fwrite(bytes, 1, n, dump);
}

static void push(uint8_t v)
{
    if (out_n < 16)
        out_q[(out_h + out_n++) % 16] = v;
}

static void load_current(void)
{
    cur_addr = (uint32_t)dma_page << 16 | dma_addr;
    cur_remaining = (uint32_t)dma_count + 1;
}

static void start_dma(int auto_init, uint32_t block)
{
    static uint32_t said_rate;
    load_current();
    block_size = block_left = block;
    autoinit = auto_init;
    autoinit_exit = 0;
    dma_active = 1;
    if (g_verbose || rate != said_rate)
        fop("[sb] %s DMA: addr=%#x count=%u block=%u rate=%u channels=%d",
            auto_init ? "auto-init" : "single-cycle", cur_addr, cur_remaining, block, rate, channels);
    said_rate = rate;
}

static void raise_irq(void)
{
    sb_irq_pending = 1;
    unacked = 1;
    pic_raise(sb_irq);
}

/* Before the SB16's commands: the Pro's stereo switch is mixer register 0Eh
 * bit 1, and the time constant then counts bytes, not frames. */
static void legacy_format(void)
{
    channels = dsp_major == 3 && (mixer[0x0E] & 2) ? 2 : 1;
    if (tc_rate)
        rate = tc_rate / (uint32_t)channels;
}

static void dsp_command(uint8_t c)
{
    cmd = c;
    nparams = 0;
    want = 0;
    if (c >= 0xB0 && c <= 0xCF) { want = 3; return; }
    switch (c) {
    case 0x10: case 0x40: case 0xE0: want = 1; return;
    case 0x14: case 0x41: case 0x48: case 0x80: want = 2; return;
    case 0x1C: case 0x90:
        legacy_format();
        start_dma(1, block_size ? block_size : (uint32_t)dma_count + 1);
        return;
    case 0x91:
        legacy_format();
        start_dma(0, block_size ? block_size : (uint32_t)dma_count + 1);
        return;
    case 0xD0: dma_active = 0; return;
    case 0xD1: speaker = 1; return;
    case 0xD3: speaker = 0; return;
    case 0xD4: dma_active = 1; return;
    case 0xD8: push(speaker ? 0xFF : 0); return;
    case 0xDA: autoinit_exit = 1; return;
    case 0xE1: push(dsp_major); push(dsp_minor); return;
    case 0xF2: raise_irq(); return;
    }
    unhandled(0, "Sound Blaster DSP command %02xh", c);
}

static void dsp_param(uint8_t v)
{
    params[nparams++] = v;
    if (nparams < want)
        return;
    want = 0;
    if (cmd >= 0xB0 && cmd <= 0xCF) {
        /* Mode byte, then the length in samples less one. */
        if (cmd < 0xC0 || (cmd & 0x08)) {
            unhandled(0, "Sound Blaster DSP command %02xh mode %02xh", cmd, params[0]);
            return;
        }
        channels = (params[0] & 0x20) ? 2 : 1;
        start_dma((cmd & 0x04) != 0, ((uint32_t)params[2] << 8 | params[1]) + 1);
        return;
    }
    switch (cmd) {
    case 0x10: return;              /* direct DAC: one sample, not played */
    case 0x40: tc_rate = rate = 1000000 / (256 - v); return;
    case 0x41: tc_rate = 0; rate = (uint32_t)params[0] << 8 | params[1]; return;
    case 0x48: block_size = ((uint32_t)params[1] << 8 | params[0]) + 1; return;
    case 0x14: legacy_format(); start_dma(0, ((uint32_t)params[1] << 8 | params[0]) + 1); return;
    case 0xE0: push((uint8_t)~v); return;
    }
}

static void dma_register(uint16_t *reg, uint8_t v)
{
    if (!dma_flipflop)
        *reg = (uint16_t)((*reg & 0xFF00) | v);
    else
        *reg = (uint16_t)((*reg & 0x00FF) | v << 8);
    dma_flipflop ^= 1;
}

static void out_locked(uint16_t port, uint8_t v)
{
    if (CARD(port)) {
        switch (port - base) {
        case 0x4: mixer_index = v; return;
        case 0x5: mixer[mixer_index] = v; return;
        case 0x6:
            if (!(v & 1)) { out_n = 0; push(0xAA); want = 0; dma_active = 0; autoinit = 0; }
            return;
        case 0xC: if (want) dsp_param(v); else dsp_command(v); return;
        }
        return;
    }
    if (port == dma_ch * 2) {
        dma_register(&dma_addr, v);
        if (dma_active && !dma_flipflop)
            cur_addr = (uint32_t)dma_page << 16 | dma_addr;
        return;
    }
    if (port == dma_ch * 2 + 1) {
        dma_register(&dma_count, v);
        if (dma_active && !dma_flipflop)
            cur_remaining = (uint32_t)dma_count + 1;
        return;
    }
    switch (port) {
    case 0x0A: if ((v & 3) == dma_ch) dma_masked = (v & 4) != 0; return;
    case 0x0B: if ((v & 3) == dma_ch) dma_mode = v; return;
    case 0x0C: dma_flipflop = 0; return;
    case 0x0F: dma_masked = (v >> dma_ch) & 1; return;
    case 0x83: if (dma_ch == 1) dma_page = v; return;
    case 0x81: if (dma_ch == 2) dma_page = v; return;
    case 0x82: if (dma_ch == 3) dma_page = v; return;
    case 0x87: if (dma_ch == 0) dma_page = v; return;
    }
}

void sb_out(uint16_t port, uint8_t v)
{
    pthread_mutex_lock(&lock);
    out_locked(port, v);
    pthread_mutex_unlock(&lock);
}

static uint8_t in_locked(uint16_t port)
{
    if (CARD(port)) {
        switch (port - base) {
        case 0x5: return mixer[mixer_index];
        case 0xA:
            if (out_n) {
                uint8_t v = out_q[out_h];
                out_h = (out_h + 1) % 16;
                out_n--;
                return v;
            }
            return 0;
        case 0xC: return 0x00;
        case 0xE:
            sb_irq_pending = 0;
            if (unacked) {
                unacked = 0;
                pthread_cond_signal(&acked);
            }
            return out_n ? 0x80 : 0x00;
        case 0xF: sb_irq_pending = 0; return 0;
        }
        return 0;
    }
    if (port == dma_ch * 2 || port == dma_ch * 2 + 1) {
        uint16_t v = port == dma_ch * 2 ? (uint16_t)cur_addr
                                        : (uint16_t)(cur_remaining ? cur_remaining - 1 : 0xFFFF);
        dma_flipflop ^= 1;
        return dma_flipflop ? v & 0xFF : v >> 8;
    }
    return 0;
}

uint8_t sb_in(uint16_t port)
{
    pthread_mutex_lock(&lock);
    uint8_t v = in_locked(port);
    pthread_mutex_unlock(&lock);
    return v;
}

uint32_t sb_run(uint8_t *out, uint32_t max)
{
    uint32_t done = 0;
    int fired = 0;
    pthread_mutex_lock(&lock);
    while (done < max && dma_active && !dma_masked && !fired) {
        uint32_t take = max - done;
        if (take > cur_remaining) take = cur_remaining;
        if (take > block_left) take = block_left;
        for (uint32_t i = 0; i < take; i++) {
            uint32_t a = cur_addr + i;
            out[done + i] = a >= LOW_BASE && a < LOW_END ? G8(a) : 0x80;
        }
        done += take;
        cur_addr += take;
        cur_remaining -= take;
        block_left -= take;
        if (!block_left) {
            fired = 1;
            block_left = block_size;
            if (autoinit_exit)
                dma_active = autoinit_exit = 0;
        }
        if (!cur_remaining) {
            if (autoinit)
                load_current();
            else
                dma_active = 0;
        }
    }
    sb_bytes += done;
    if (fired) {
        sb_blocks++;
        raise_irq();
    }
    sb_dump(out, done);
    pthread_mutex_unlock(&lock);
    if (fired && sb_irq_notify)
        sb_irq_notify();
    return done;
}

void sb_wait_ack(unsigned micros)
{
    struct timespec until;
    clock_gettime(CLOCK_REALTIME, &until);
    until.tv_nsec += (long)micros * 1000;
    if (until.tv_nsec >= 1000000000L) {
        until.tv_sec++;
        until.tv_nsec -= 1000000000L;
    }
    pthread_mutex_lock(&lock);
    while (unacked)
        if (pthread_cond_timedwait(&acked, &lock, &until)) {
            sb_unacked++;
            break;
        }
    pthread_mutex_unlock(&lock);
}

void sb_clock(void)
{
    static double last = -1;
    static double owed;
    double t = now_seconds();
    if (last < 0)
        last = t;
    if (sb_audio_driven || !dma_active) {
        last = t;
        owed = 0;
        return;
    }
    owed += (t - last) * rate * channels;
    last = t;
    if (owed > 4096)
        owed = 4096;
    if (unacked)
        return;
    static uint8_t scratch[4096];
    uint32_t n = sb_run(scratch, (uint32_t)owed);
    owed -= n;
}

uint32_t sb_rate(void) { return rate; }
int sb_channels(void) { return channels; }
int sb_playing(void) { return dma_active; }
