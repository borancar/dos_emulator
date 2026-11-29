/* SPDX-License-Identifier: GPL-2.0-or-later */
/*
 * The 8259 interrupt controller (ports 20h/21h), the 8253 timer (40h-43h),
 * the keyboard controller (60h/61h) and the INT 33h driver's mouse state.
 */
#include <stdio.h>
#include <string.h>

#include "guest.h"
#include "io.h"
#include "hw.h"

uint8_t pic_mask = 0xFF, pic_isr, pic_irr;
static int pic_read_isr;
uint32_t g_timer_ticks;
uint32_t g_pit0_div = 0x10000;
static uint8_t pit_ctl, pit_lo, pit_phase;
static double pit_next = -1;

/* The keyboard: a queue of scan codes waiting for IRQ 1, and the last one
 * latched into port 0x60. */
static uint8_t scan_queue[64];
static int sq_head, sq_tail;
static uint8_t last_scancode;

void hw_init(void) {}

int hw_owns(uint16_t port)
{
    return port == 0x20 || port == 0x21 || port == 0xA0 || port == 0xA1 ||
           (port >= 0x40 && port <= 0x43) || port == 0x60 || port == 0x61 || port == 0x201;
}

void pic_raise(int irq)
{
    pic_irr |= 1 << irq;
}

/* The 8259's fixed priority: a request waits while its own level or a more
 * urgent one is in service, whatever the interrupt flag says. */
int pic_may_deliver(int irq)
{
    return !((pic_mask >> irq) & 1) && !(pic_isr & ((2u << irq) - 1));
}

void hw_out(uint16_t port, uint8_t v)
{
    switch (port) {
    case 0x20:
        if ((v & 0x18) == 0x08) {
            if ((v & 3) == 2) pic_read_isr = 0;
            else if ((v & 3) == 3) pic_read_isr = 1;
        } else if ((v & 0x18) == 0) {
            if ((v & 0xE0) == 0x20) {
                for (int b = 0; b < 8; b++)
                    if (pic_isr & (1 << b)) { pic_isr &= ~(1 << b); break; }
            } else if ((v & 0xE0) == 0x60) {
                pic_isr &= ~(1 << (v & 7));
            }
        }
        return;
    case 0x21: pic_mask = v; return;
    case 0x43: pit_ctl = v; pit_phase = 0; return;
    case 0x40:
        if ((pit_ctl & 0x30) == 0x30) {
            if (pit_phase == 0) { pit_lo = v; pit_phase = 1; }
            else {
                g_pit0_div = ((uint32_t)v << 8 | pit_lo);
                if (!g_pit0_div) g_pit0_div = 0x10000;
                pit_phase = 0;
                fop("[pit] channel 0 divisor %u (%.1f Hz)", g_pit0_div, 1193182.0 / g_pit0_div);
                if (hw_pit_changed) hw_pit_changed(g_pit0_div);
            }
        }
        return;
    }
}

uint8_t hw_in(uint16_t port)
{
    static uint32_t n;
    switch (port) {
    case 0x20: return pic_read_isr ? pic_isr : pic_irr;
    case 0x21: return pic_mask;
    case 0xA1: return 0xFF;
    case 0x60: return last_scancode;
    case 0x61: return 0x20;
    case 0x201: return 0xFF;
    case 0x40: case 0x41: case 0x42:
        n++;
        return (uint8_t)(0xFFFF - n * 37);
    }
    return 0;
}

void kbd_press(uint8_t scancode, int down)
{
    uint8_t code = down ? scancode : (scancode | 0x80);
    int next = (sq_tail + 1) % 64;
    if (next == sq_head)
        return;
    scan_queue[sq_tail] = code;
    sq_tail = next;
}


void (*hw_pit_changed)(uint32_t divisor);

void hw_tick(void)
{
    if (io_pm_vector_installed(0x08) && cpu_if() && !(pic_isr & 1)) {
        g_timer_ticks++;
        /* In service before the handler runs: it may run to its EOI inside
         * cpu_deliver. */
        pic_isr |= 1;
        if (!cpu_deliver(0x08))
            pic_isr &= ~1;
    }
}

void hw_keys(void)
{
    if (sq_head != sq_tail && io_pm_vector_installed(0x09) && cpu_if() && !(pic_isr & 3)) {
        uint8_t code = scan_queue[sq_head];
        uint8_t before = last_scancode;
        last_scancode = code;
        pic_isr |= 2;
        if (cpu_deliver(0x09)) {
            sq_head = (sq_head + 1) % 64;
        } else {
            pic_isr &= ~2;
            last_scancode = before;
        }
    }
}

void hw_service(void)
{
    /* The timer, paced on the clock at the PIT's rate; one tick per call,
     * and only with interrupts enabled - the handler must reach its iretd
     * before the next arrives. */
    double period = g_pit0_div / 1193182.0;
    double t = now_seconds();
    if (pit_next < 0)
        pit_next = t + period;
    else if (t >= pit_next) {
        pit_next = t + period;
        hw_tick();
    }
    hw_keys();
}

/* ---------------------------------------------------------------- mouse */
/* The INT 33h driver's own state: position within the ranges the program set,
 * and the buttons held. */
static int mx = 320, my = 100, mbuttons;
static int mx_lo = 0, mx_hi = 639, my_lo = 0, my_hi = 199;

static int clamp(int v, int lo, int hi) { return v < lo ? lo : v > hi ? hi : v; }

void mouse_warp(int x, int y)
{
    mx = clamp(x, mx_lo, mx_hi);
    my = clamp(y, my_lo, my_hi);
}

void mouse_motion(int dx, int dy) { mouse_warp(mx + dx, my + dy); }

void mouse_button(int button, int down)
{
    if (down) mbuttons |= 1 << button;
    else mbuttons &= ~(1 << button);
}

void mouse_state(int *x, int *y, int *buttons)
{
    *x = mx;
    *y = my;
    *buttons = mbuttons;
}

void mouse_range(int vertical, int lo, int hi)
{
    if (lo > hi) { int t = lo; lo = hi; hi = t; }
    if (vertical) { my_lo = lo; my_hi = hi; }
    else { mx_lo = lo; mx_hi = hi; }
    mouse_warp(mx, my);
}

void mouse_reset(void)
{
    mx_lo = 0; mx_hi = 639; my_lo = 0; my_hi = 199;
    mouse_warp(320, 100);
}
