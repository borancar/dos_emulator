/* SPDX-License-Identifier: GPL-2.0-or-later */
/*
 * Real mode as a DPMI client sees it: the interrupt vector table in the
 * buffer standing for the first 64 KB, and the simulated interrupts and far
 * calls of INT 31h AX=0300h-0303h.
 *
 * A simulated interrupt is answered, in this order, by the game project's
 * hook, by the program's own real-mode handler on the 16-bit core (rm_core.c;
 * the native build has none), or by the runner's own services below.
 */
#include <stdio.h>
#include <string.h>

#include "guest.h"
#include "io.h"
#include "rm.h"
#include "cd.h"
#include "game.h"

uint16_t rm_stack_seg;
int rm_active;
uint32_t rm_calls;
double rm_max_seconds, rm_total_seconds;

void rm_init(void)
{
    rm_core_init();
    /* hlt: where a real-mode call and a handler run from C return to. */
    G8(STUB_RM_SENTINEL) = 0xF4;
    G8(STUB_PM_SENTINEL) = 0xF4;
}

uint32_t rm_get_vector(uint8_t n)
{
    const uint8_t *v = g_low64k + n * 4;
    return (uint32_t)(v[2] | v[3] << 8) << 16 | (uint32_t)(v[0] | v[1] << 8);
}

void rm_set_vector(uint8_t n, uint16_t seg, uint16_t off)
{
    uint8_t *v = g_low64k + n * 4;
    v[0] = off & 0xFF; v[1] = off >> 8; v[2] = seg & 0xFF; v[3] = seg >> 8;
    if (game.rm_vector_set)
        game.rm_vector_set(n, seg, off);
}

int rm_vector_hooked(uint8_t n)
{
    return rm_get_vector(n) && memcmp(g_low64k + n * 4, g_low64k_boot + n * 4, 4) != 0;
}

/* DPMI 0303h. The address is handed out; calling it is not modelled. */
int rm_alloc_callback(uint16_t sel, uint32_t eip, uint32_t st, uint16_t *seg, uint16_t *off)
{
    static int n;
    (void)st;
    *seg = 0xF400;
    *off = (uint16_t)(n++ * 0x10);
    fop("[rm] callback %d for %04x:%08x at %04x:%04x; calling it is not modelled", n - 1, sel, eip, *seg, *off);
    return 1;
}

int rm_call_hooked(uint8_t intno, rmcall_t *c)
{
    if (!rm_has_core() || !rm_vector_hooked(intno))
        return 0;
    uint32_t vec = rm_get_vector(intno);
    rm_run(vec >> 16, vec & 0xFFFF, c, 1);
    return 1;
}

static void set_ax(rmcall_t *c, uint16_t v) { c->eax = (c->eax & 0xFFFF0000u) | v; }

/* INT 21h from real mode, where DOS's own handler would have run: memory
 * (AH=48h/49h/4Ah, segments), AH=30h, and the real-mode vectors (25h/35h). */
static int dos_from_rm(rmcall_t *c)
{
    uint8_t ah = c->eax >> 8 & 0xFF;
    uint32_t largest;
    c->flags &= (uint16_t)~1u;
    switch (ah) {
    case 0x48: {
        uint32_t seg = dos_alloc_paras(c->ebx & 0xFFFF);
        fop("RM ALLOC %#x paragraphs -> seg %04x", c->ebx & 0xFFFF, seg);
        if (!seg) { c->ebx = dos_largest_paras(); set_ax(c, 8); c->flags |= 1; }
        else set_ax(c, (uint16_t)seg);
        return 1;
    }
    case 0x49:
        if (!dos_free_paras(c->es)) { set_ax(c, 9); c->flags |= 1; }
        return 1;
    case 0x4A:
        if (!dos_resize_paras(c->es, c->ebx & 0xFFFF, &largest)) { c->ebx = largest; set_ax(c, 8); c->flags |= 1; }
        return 1;
    case 0x30: c->eax = 0x0005; c->ebx = 0; return 1;
    case 0x35: {
        uint32_t v = rm_get_vector(c->eax & 0xFF);
        c->es = v >> 16;
        c->ebx = v & 0xFFFF;
        return 1;
    }
    case 0x25: rm_set_vector(c->eax & 0xFF, c->ds, c->edx & 0xFFFF); return 1;
    }
    return 0;
}

int rm_interrupt(uint8_t intno, uint32_t st)
{
    rmcall_t *c = GP(st);
    if (game.rm_int && game.rm_int(intno, c)) {
        CF_CLR();
        return 1;
    }
    if (rm_has_core() && rm_vector_hooked(intno))
        return 0;
    int served = 0;
    if (intno == 0x2F) {
        served = cd_int2f(c);
        if (!served) {
            /* The multiplex interrupt with no program answering this number
             * returns with the registers as they came. Said once per AH. */
            static uint8_t said[32];
            uint8_t ah = c->eax >> 8 & 0xFF;
            if (!(said[ah >> 3] & (1 << (ah & 7)))) {
                said[ah >> 3] |= (uint8_t)(1 << (ah & 7));
                fop("[rm] INT 2Fh AX=%04x: nothing installed for AH=%02xh, returned unchanged", c->eax & 0xFFFF, ah);
            }
            served = 1;
        }
    } else if (intno == 0x21) {
        served = dos_from_rm(c);
    }
    if (served) {
        CF_CLR();
        return 1;
    }
    if (rm_vector_hooked(intno)) {
        uint32_t vec = rm_get_vector(intno);
        unhandled(1, "DPMI 0300h RM INT %02xh AX=%04x: the program's handler at %04x:%04x is real-mode code and this build has no 16-bit core",
                  intno, c->eax & 0xFFFF, vec >> 16, vec & 0xFFFF);
    } else {
        unhandled(1, "DPMI 0300h RM INT %02xh AX=%04x BX=%04x CX=%04x DX=%04x",
                  intno, c->eax & 0xFFFF, c->ebx & 0xFFFF, c->ecx & 0xFFFF, c->edx & 0xFFFF);
    }
    CF_SET();
    SET_AX(0x8021);
    return 1;
}

void rm_interrupt_deferred(uint8_t intno, uint32_t st)
{
    uint32_t vec = rm_get_vector(intno);
    rm_run(vec >> 16, vec & 0xFFFF, GP(st), 1);
    CF_CLR();
}

void rm_procedure(uint16_t fn, uint32_t st)
{
    rmcall_t *c = GP(st);
    rm_run(c->cs, c->ip, c, fn == 0x0302);
    CF_CLR();
}
