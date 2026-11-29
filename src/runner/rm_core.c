/* SPDX-License-Identifier: GPL-2.0-or-later */
/*
 * The 16-bit core: the program's real-mode code on a second Unicorn engine
 * over the same memory - what a DPMI host does when asked to run real-mode
 * code. Only the Unicorn build links it.
 *
 * Ports go to the same IO layer. Between its slices the card and the timer
 * are serviced, and an interrupt that falls due goes to the program's
 * protected-mode handler first (cpu_run_pm_handler), as a DPMI host
 * reflects it.
 */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unicorn/unicorn.h>

#include "guest.h"
#include "io.h"
#include "hw.h"
#include "rm.h"
#include "game.h"

#define RM_SLICE 20000          /* instructions between looks at the hardware */
#define RM_BUDGET 20000000      /* instructions a call may take */

static uc_engine *rm;

int rm_has_core(void) { return 1; }

/* Enter the handler at `vec` as `int` does: FLAGS, CS, IP pushed, IF and TF
 * cleared. */
static void enter_vector(uint32_t vec)
{
    /* A 16-bit register read fills two bytes: start from zero. */
    uint32_t sp = 0, ss = 0, cs = 0, ip = 0, fl = 0;
    uc_reg_read(rm, UC_X86_REG_ESP, &sp); uc_reg_read(rm, UC_X86_REG_SS, &ss);
    uc_reg_read(rm, UC_X86_REG_CS, &cs); uc_reg_read(rm, UC_X86_REG_EIP, &ip);
    uc_reg_read(rm, UC_X86_REG_EFLAGS, &fl);
    uint32_t base = ss * 16;
    uint16_t w;
    sp = (sp - 2) & 0xFFFF; w = (uint16_t)fl; uc_mem_write(rm, base + sp, &w, 2);
    sp = (sp - 2) & 0xFFFF; w = (uint16_t)cs; uc_mem_write(rm, base + sp, &w, 2);
    sp = (sp - 2) & 0xFFFF; w = (uint16_t)ip; uc_mem_write(rm, base + sp, &w, 2);
    uc_reg_write(rm, UC_X86_REG_ESP, &sp);
    uint32_t ncs = vec >> 16, nip = vec & 0xFFFF;
    uc_reg_write(rm, UC_X86_REG_CS, &ncs); uc_reg_write(rm, UC_X86_REG_EIP, &nip);
    fl &= ~0x300u;
    uc_reg_write(rm, UC_X86_REG_EFLAGS, &fl);
}

/* `int nn` from real-mode code: INT 21h AH=25h/35h on the real-mode vectors,
 * and a vector the program installed itself is entered as the CPU would. */
static void on_intr(uc_engine *uc, uint32_t intno, void *ud)
{
    (void)ud;
    uint32_t eax = 0, ebx = 0, edx = 0, v = 0;
    uc_reg_read(uc, UC_X86_REG_EAX, &eax);
    uint8_t ah = eax >> 8 & 0xFF;
    if (intno == 0x21 && ah == 0x35) {
        uint32_t vec = rm_get_vector(eax & 0xFF);
        v = vec >> 16; uc_reg_write(uc, UC_X86_REG_ES, &v);
        uc_reg_read(uc, UC_X86_REG_EBX, &ebx);
        ebx = (ebx & 0xFFFF0000u) | (vec & 0xFFFF);
        uc_reg_write(uc, UC_X86_REG_EBX, &ebx);
        return;
    }
    if (intno == 0x21 && ah == 0x25) {
        uc_reg_read(uc, UC_X86_REG_DS, &v); uc_reg_read(uc, UC_X86_REG_EDX, &edx);
        rm_set_vector(eax & 0xFF, (uint16_t)v, edx & 0xFFFF);
        return;
    }
    if (rm_vector_hooked((uint8_t)intno)) {
        enter_vector(rm_get_vector((uint8_t)intno));
        return;
    }
    uint32_t cs = 0, ip = 0;
    uc_reg_read(uc, UC_X86_REG_CS, &cs); uc_reg_read(uc, UC_X86_REG_EIP, &ip);
    unhandled(0, "INT %02xh AX=%04x from real-mode code at %04x:%04x", intno, eax & 0xFFFF, cs, ip & 0xFFFF);
}

static uint32_t on_in(uc_engine *uc, uint32_t port, int size, void *ud)
{ (void)uc; (void)ud; return io_in(port, size); }
static void on_out(uc_engine *uc, uint32_t port, int size, uint32_t value, void *ud)
{ (void)uc; (void)ud; io_out(port, size, value); }

void rm_core_init(void)
{
    uc_err e = uc_open(UC_ARCH_X86, UC_MODE_16, &rm);
    if (e) die("uc_open 16-bit: %s", uc_strerror(e));
    uc_mem_map_ptr(rm, 0, 0x10000, UC_PROT_ALL, g_low64k);
    uc_mem_map_ptr(rm, LOW_BASE, LOW_END - LOW_BASE, UC_PROT_ALL, GP(LOW_BASE));
    uc_hook h;
    uc_hook_add(rm, &h, UC_HOOK_INTR, on_intr, NULL, 1, 0);
    uc_hook_add(rm, &h, UC_HOOK_INSN, on_in, NULL, 1, 0, UC_X86_INS_IN);
    uc_hook_add(rm, &h, UC_HOOK_INSN, on_out, NULL, 1, 0, UC_X86_INS_OUT);
}

static uint32_t linear_pc(void)
{
    uint32_t cs = 0, ip = 0;
    uc_reg_read(rm, UC_X86_REG_CS, &cs); uc_reg_read(rm, UC_X86_REG_EIP, &ip);
    return cs * 16 + (ip & 0xFFFF);
}

void rm_run(uint16_t cs, uint16_t ip, rmcall_t *c, int with_flags)
{
    static int trace = -1;
    if (trace < 0) trace = game_switch("RMTRACE") != NULL;
    if (!rm_stack_seg) rm_stack_seg = (uint16_t)dos_alloc_paras(0x100);
    uint32_t ss = c->ss, sp = c->sp;
    if (ss == 0 && sp == 0) { ss = rm_stack_seg; sp = 0x1000; }
    if (with_flags) {
        sp -= 2;
        uint16_t f = c->flags | 0x200;
        uc_mem_write(rm, ss * 16 + sp, &f, 2);
    }
    sp -= 4;
    uint16_t ret[2] = { (uint16_t)(STUB_RM_SENTINEL - ROM_STUBS), (uint16_t)(ROM_STUBS >> 4) };
    uc_mem_write(rm, ss * 16 + sp, ret, 4);
    uint32_t v = 0;
#define W(r, val) do { v = (val); uc_reg_write(rm, r, &v); } while (0)
    W(UC_X86_REG_EAX, c->eax); W(UC_X86_REG_EBX, c->ebx); W(UC_X86_REG_ECX, c->ecx); W(UC_X86_REG_EDX, c->edx);
    W(UC_X86_REG_ESI, c->esi); W(UC_X86_REG_EDI, c->edi); W(UC_X86_REG_EBP, c->ebp);
    W(UC_X86_REG_DS, c->ds); W(UC_X86_REG_ES, c->es); W(UC_X86_REG_FS, c->fs); W(UC_X86_REG_GS, c->gs);
    W(UC_X86_REG_SS, ss); W(UC_X86_REG_ESP, sp); W(UC_X86_REG_CS, cs); W(UC_X86_REG_EIP, ip);
    W(UC_X86_REG_EFLAGS, (c->flags & ~0x100u) | 0x2);
#undef W
    rm_calls++;
    if (trace)
        fop("[rm] > %04x:%04x AX=%04x BX=%04x CX=%04x DX=%04x SI=%04x DI=%04x DS=%04x ES=%04x %s",
            cs, ip, c->eax & 0xFFFF, c->ebx & 0xFFFF, c->ecx & 0xFFFF, c->edx & 0xFFFF,
            c->esi & 0xFFFF, c->edi & 0xFFFF, c->ds, c->es, with_flags ? "int" : "far");
    rm_active = 1;
    double t0 = now_seconds();
    uint32_t at = cs * 16u + ip, spent = 0;
    while (spent < RM_BUDGET) {
        uc_err e = uc_emu_start(rm, at, STUB_RM_SENTINEL, 0, RM_SLICE);
        spent += RM_SLICE;
        at = linear_pc();
        if (e) { fop("[rm] fault %s at %#x", uc_strerror(e), at); break; }
        if (at == STUB_RM_SENTINEL || g_finished)
            break;
        io_service();
        at = linear_pc();
    }
    rm_active = 0;
    double took = now_seconds() - t0;
    if (took > rm_max_seconds) rm_max_seconds = took;
    rm_total_seconds += took;
    if (at != STUB_RM_SENTINEL)
        fop("[rm] call %04x:%04x AX=%04x did not return: at %#x", cs, ip, c->eax & 0xFFFF, at);
#define Rd(r, dst) do { v = 0; uc_reg_read(rm, r, &v); dst = v; } while (0)
    Rd(UC_X86_REG_EAX, c->eax); Rd(UC_X86_REG_EBX, c->ebx); Rd(UC_X86_REG_ECX, c->ecx); Rd(UC_X86_REG_EDX, c->edx);
    Rd(UC_X86_REG_ESI, c->esi); Rd(UC_X86_REG_EDI, c->edi); Rd(UC_X86_REG_EBP, c->ebp);
    Rd(UC_X86_REG_DS, c->ds); Rd(UC_X86_REG_ES, c->es); Rd(UC_X86_REG_FS, c->fs); Rd(UC_X86_REG_GS, c->gs);
    Rd(UC_X86_REG_EFLAGS, c->flags);
#undef Rd
    if (trace)
        fop("[rm] <           AX=%04x BX=%04x CX=%04x DX=%04x SI=%04x DI=%04x CF=%d %.1fms",
            c->eax & 0xFFFF, c->ebx & 0xFFFF, c->ecx & 0xFFFF, c->edx & 0xFFFF,
            c->esi & 0xFFFF, c->edi & 0xFFFF, c->flags & 1, took * 1e3);
}

/* A hardware interrupt hooked only in the real-mode table, arriving while
 * the program is in protected mode: run to its iret on a stack of the
 * runner's. */
int rm_run_isr(uint8_t intno)
{
    if (!rm_vector_hooked(intno))
        return 0;
    uint32_t vec = rm_get_vector(intno);
    rmcall_t c;
    memset(&c, 0, sizeof c);
    c.flags = 0x202;
    rm_run(vec >> 16, vec & 0xFFFF, &c, 1);
    return 1;
}

int rm_deliver(uint8_t intno)
{
    if (io_pm_vector_installed(intno)) {
        vector_t vec = io_pm_vector(intno);
        cpu_run_pm_handler(vec.sel, vec.eip);
        return 1;
    }
    if (!rm_vector_hooked(intno))
        return 0;
    enter_vector(rm_get_vector(intno));
    return 1;
}

int rm_if(void)
{
    uint32_t fl = 0;
    uc_reg_read(rm, UC_X86_REG_EFLAGS, &fl);
    return (fl & 0x200) != 0;
}
