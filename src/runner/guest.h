/* SPDX-License-Identifier: GPL-2.0-or-later */
/*
 * The guest's world, as the runner sees it: a DOS/4GW program's memory, its
 * selectors and its registers at a trap.
 *
 * Guest memory is this process's memory. The runner is a 32-bit program:
 * linear address N is `(void *)N`, whichever CPU backend executes the game.
 */
#ifndef GUEST_H
#define GUEST_H

#include <stdint.h>
#include <stddef.h>

/* The first megabyte and the HMA, minus the first 64 KB, which a process
 * cannot map. LE objects go at their base plus game.load_delta, at or above
 * LOW_END. */
#define LOW_BASE        0x010000u
#define LOW_END         0x110000u
#define VGA_A000        0x0A0000u
#define VGA_A000_END    0x0B0000u
#define ROM_GDT         0x0FE000u       /* the descriptor table, under Unicorn */
#define ROM_STUBS       0x0F1000u       /* default handlers and sentinels */
#define STUB_INT08      (ROM_STUBS + 0x80)
#define STUB_IRET       (ROM_STUBS + 0x90)
#define STUB_RM_SENTINEL (ROM_STUBS + 0xC0)
#define STUB_PM_SENTINEL (ROM_STUBS + 0xD0)

/* The PSP, the environment and the DOS arena, in paragraphs. Above 64 KB. */
#define PSP_SEG         0x1000u
#define ENV_SEG         0x1010u
#define ARENA_SEG       0x1100u
#define ARENA_TOP       0x9FFFu

/* The selectors the program starts with. The backend chooses them:
 * backend_init sets these, and nothing may read them before it. */
extern uint16_t g_sel_code, g_sel_data, g_sel_psp, g_sel_env;
#define SEL_CODE        g_sel_code
#define SEL_DATA        g_sel_data
#define SEL_PSP         g_sel_psp
#define SEL_ENV         g_sel_env
#define SEL_FIRST_FREE  0x28

#define G8(a)   (*(uint8_t  *)(uintptr_t)(a))
#define G16(a)  (*(uint16_t *)(uintptr_t)(a))
#define G32(a)  (*(uint32_t *)(uintptr_t)(a))
#define GP(a)   ((void *)(uintptr_t)(a))

/* The CPU at a trap: the backend fills it before calling the IO layer and
 * writes it back after. */
typedef struct {
    uint32_t eax, ebx, ecx, edx, esi, edi, ebp, esp, eip, eflags;
    uint16_t cs, ds, es, fs, gs, ss;
} regs_t;

extern regs_t R;

#define CF_SET()    (R.eflags |= 1u)
#define CF_CLR()    (R.eflags &= ~1u)
#define AL          (R.eax & 0xFF)
#define AH          ((R.eax >> 8) & 0xFF)
#define AX          (R.eax & 0xFFFF)
#define BX          (R.ebx & 0xFFFF)
#define CX          (R.ecx & 0xFFFF)
#define DX          (R.edx & 0xFFFF)
#define SET_AX(v)   (R.eax = (R.eax & 0xFFFF0000u) | ((v) & 0xFFFF))
#define SET_BX(v)   (R.ebx = (R.ebx & 0xFFFF0000u) | ((v) & 0xFFFF))
#define SET_CX(v)   (R.ecx = (R.ecx & 0xFFFF0000u) | ((v) & 0xFFFF))
#define SET_DX(v)   (R.edx = (R.edx & 0xFFFF0000u) | ((v) & 0xFFFF))
#define SET_SI(v)   (R.esi = (R.esi & 0xFFFF0000u) | ((v) & 0xFFFF))
#define SET_DI(v)   (R.edi = (R.edi & 0xFFFF0000u) | ((v) & 0xFFFF))
#define SET_AL(v)   (R.eax = (R.eax & 0xFFFFFF00u) | ((v) & 0xFF))

/* Descriptors, kept by the backend. */
typedef struct {
    uint32_t base, limit;       /* limit in bytes */
    uint8_t  access, flags;     /* the descriptor's, flags = G|D nibble */
} desc_t;

int      cpu_desc_alloc(int count);                 /* first selector, or -1 */
void     cpu_desc_set(uint16_t sel, const desc_t *d);
void     cpu_desc_get(uint16_t sel, desc_t *d);
uint32_t cpu_desc_base(uint16_t sel);
void     cpu_stop(void);                            /* stop the current slice */

/* Linear 0..0xFFFF, which a process cannot map: the real-mode vector table
 * and the BIOS data area. `g_low64k_boot` is its state before the program
 * ran, to tell a vector the program installed. */
extern uint8_t g_low64k[0x10000];
extern uint8_t g_low64k_boot[0x10000];

double   now_seconds(void);

/* `note` prints under <PREFIX>_VERBOSE only; `fop` always. */
void     note(const char *fmt, ...);
void     fop(const char *fmt, ...);
void     die(const char *fmt, ...);
/* A service the program asked for and the runner does not answer: printed
 * with the registers and the stack the first time, counted for the report,
 * and under <PREFIX>_STRICT the run stops there. `with_regs` says R holds
 * the caller's registers. */
void     unhandled(int with_regs, const char *fmt, ...);

extern int g_verbose;
extern int g_finished;      /* the program has exited or faulted */

#endif
