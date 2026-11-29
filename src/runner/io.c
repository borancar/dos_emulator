/* SPDX-License-Identifier: GPL-2.0-or-later */
/*
 * The IO layer's front door: which service answers what, and the record of
 * what nothing answered.
 */
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

#include "guest.h"
#include "io.h"
#include "vga.h"
#include "hw.h"
#include "sb.h"
#include "cd.h"
#include "rm.h"
#include "backend.h"
#include "game.h"

regs_t R;
uint8_t g_low64k[0x10000], g_low64k_boot[0x10000];
uint16_t g_sel_code, g_sel_data, g_sel_psp, g_sel_env;
int g_verbose;
int g_finished;
int g_int_counts[256];
static double t0;

const char *game_switch(const char *name)
{
    char var[96];
    snprintf(var, sizeof var, "%s_%s", game.env_prefix, name);
    return getenv(var);
}

double now_seconds(void)
{
    struct timespec ts;
    clock_gettime(CLOCK_MONOTONIC, &ts);
    double t = ts.tv_sec + ts.tv_nsec / 1e9;
    if (t0 == 0) t0 = t;
    return t - t0;
}

void note(const char *fmt, ...)
{
    if (!g_verbose) return;
    va_list ap; va_start(ap, fmt);
    printf("    "); vprintf(fmt, ap); printf("\n");
    va_end(ap);
}

void fop(const char *fmt, ...)
{
    va_list ap; va_start(ap, fmt);
    printf("  "); vprintf(fmt, ap); printf("\n");
    va_end(ap);
    fflush(stdout);
}

void die(const char *fmt, ...)
{
    va_list ap; va_start(ap, fmt);
    fprintf(stderr, "fatal: "); vfprintf(stderr, fmt, ap); fprintf(stderr, "\n");
    va_end(ap);
    exit(1);
}

#define MAX_UNHANDLED 128
static struct { char what[160]; uint32_t at, n; } unanswered[MAX_UNHANDLED];
static int n_unanswered;
static uint32_t unanswered_dropped;

void unhandled(int with_regs, const char *fmt, ...)
{
    static int strict = -1;
    char what[160];
    va_list ap; va_start(ap, fmt);
    vsnprintf(what, sizeof what, fmt, ap);
    va_end(ap);
    for (int i = 0; i < n_unanswered; i++)
        if (!strcmp(unanswered[i].what, what)) { unanswered[i].n++; return; }
    if (n_unanswered == MAX_UNHANDLED) { unanswered_dropped++; return; }
    uint32_t at = with_regs ? R.eip : backend_pc();
    memcpy(unanswered[n_unanswered].what, what, sizeof what);
    unanswered[n_unanswered].at = at;
    unanswered[n_unanswered].n = 1;
    n_unanswered++;
    if (with_regs) {
        printf("  [unhandled] %s at %#x EAX=%08x EBX=%08x ECX=%08x EDX=%08x ESI=%08x EDI=%08x EBP=%08x ESP=%08x DS=%04x ES=%04x\n",
               what, at, R.eax, R.ebx, R.ecx, R.edx, R.esi, R.edi, R.ebp, R.esp, R.ds, R.es);
        if (R.ss == SEL_DATA && R.esp >= LOW_BASE) {
            const uint32_t *sp = GP(R.esp);
            printf("  [unhandled] stack:");
            for (int i = 0; i < 16; i++) printf(" %08x", sp[i]);
            printf("\n");
        }
    } else {
        printf("  [unhandled] %s at %#x\n", what, at);
    }
    fflush(stdout);
    if (strict < 0) strict = game_switch("STRICT") != NULL;
    if (strict) {
        g_finished = 1;
        cpu_stop();
    }
}

/* The BIOS data area: the equipment word (0040:0010), the memory size
 * (0040:0013), the CRTC's base port (0040:0063). */
static void bios_data_init(void)
{
    uint16_t v;
    v = 0x0021; memcpy(g_low64k + 0x410, &v, 2);
    v = 640;    memcpy(g_low64k + 0x413, &v, 2);
    v = 0x3D4;  memcpy(g_low64k + 0x463, &v, 2);
}

void io_init(const char *game_dir, uint32_t image_end)
{
    bios_data_init();
    memcpy(g_low64k_boot, g_low64k, sizeof g_low64k);
    dos_init(game_dir);
    dpmi_init(image_end);
    vga_init();
    hw_init();
    rm_init();
    now_seconds();
}

void io_int(uint8_t n)
{
    g_int_counts[n]++;
    switch (n) {
    case 0x21: dos_int21(); return;
    case 0x31: dpmi_int31(); return;
    case 0x10: bios_int10(); return;
    case 0x16: bios_int16(); return;
    case 0x33: bios_int33(); return;
    case 0x20: fop("INT 20h: program ended"); g_finished = 1; cpu_stop(); return;
    }
    unhandled(1, "INT %02xh AX=%04x", n, AX);
}

static uint32_t port_in_counts[0x400];
static uint8_t port_said[2][0x10000 / 8];

/* A port no device claims: reported once per port and direction. */
static void unclaimed(int out, uint16_t port)
{
    if (port_said[out][port >> 3] & (1 << (port & 7)))
        return;
    port_said[out][port >> 3] |= (uint8_t)(1 << (port & 7));
    unhandled(0, "%s port %#x", out ? "OUT" : "IN", port);
}

uint32_t io_in(uint16_t port, int size)
{
    if (port < 0x400) port_in_counts[port]++;
    if (size == 2) return io_in(port, 1) | io_in(port + 1, 1) << 8;
    if (size == 4) return io_in(port, 2) | io_in(port + 2, 2) << 16;
    if (sb_owns(port)) return sb_in(port);
    if (hw_owns(port)) return hw_in(port);
    if (port >= 0x3C0 && port <= 0x3DF) return vga_in(port);
    unclaimed(0, port);
    return 0xFF;
}

void io_out(uint16_t port, int size, uint32_t value)
{
    if (size == 2) { io_out(port, 1, value & 0xFF); io_out(port + 1, 1, value >> 8 & 0xFF); return; }
    if (size == 4) { io_out(port, 2, value & 0xFFFF); io_out(port + 2, 2, value >> 16); return; }
    uint8_t v = value & 0xFF;
    if (sb_owns(port)) { sb_out(port, v); return; }
    if (hw_owns(port)) { hw_out(port, v); return; }
    if (port >= 0x3C0 && port <= 0x3DF) { vga_out(port, v); return; }
    unclaimed(1, port);
}

/* Between slices of either Unicorn core: the card's clock when no audio
 * device is, its interrupt, the timer and the keys. */
void io_service(void)
{
    sb_clock();
    if (sb_irq_pending && pic_may_deliver(sb_irq) && cpu_if()) {
        /* In service before the handler's first instruction, as after INTA. */
        pic_isr |= 1 << sb_irq;
        sb_irq_pending = 0;
        if (cpu_deliver(0x08 + sb_irq)) {
            pic_irr &= ~(1 << sb_irq);
        } else {
            pic_isr &= ~(1 << sb_irq);
            sb_irq_pending = 1;
        }
    }
    hw_service();
}

void io_report(void)
{
    printf("=== interrupts used ===\n");
    for (int i = 0; i < 256; i++)
        if (g_int_counts[i]) printf("  INT %02xh x%d\n", i, g_int_counts[i]);
    printf("=== INT 21h functions used ===\n");
    for (int i = 0; i < 256; i++)
        if (g_dos_counts[i]) printf("  AH=%02xh x%d\n", i, g_dos_counts[i]);
    dpmi_report();
    printf("=== port reads ===\n");
    for (int i = 0; i < 0x400; i++)
        if (port_in_counts[i]) printf("  IN %#05x x%u\n", i, port_in_counts[i]);
    printf("=== timer ticks %u, sb blocks %u bytes %u, A000 writes %u reads %u, DAC writes %d ===\n",
           g_timer_ticks, sb_blocks, sb_bytes, vga.a000_writes, vga.a000_reads, vga.dac_writes);
    if (rm_calls)
        printf("=== real-mode calls %u (longest %.1f ms, total %.2f s) ===\n",
               rm_calls, rm_max_seconds * 1e3, rm_total_seconds);
    cd_report();
    printf("=== unanswered services: %d ===\n", n_unanswered);
    for (int i = 0; i < n_unanswered; i++)
        printf("  x%-8u first at %#x  %s\n", unanswered[i].n, unanswered[i].at, unanswered[i].what);
    if (unanswered_dropped)
        printf("  and %u more reports, not kept\n", unanswered_dropped);
}
