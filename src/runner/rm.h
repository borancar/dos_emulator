/* SPDX-License-Identifier: GPL-2.0-or-later */
/* Real mode as a DPMI client reaches it: simulated interrupts, far calls and
 * the real-mode vector table. */
#ifndef RM_H
#define RM_H
#include <stdint.h>

/* DPMI 0300h-0302h: the real-mode call structure at ES:EDI. */
typedef struct rmcall {
    uint32_t edi, esi, ebp, res, ebx, edx, ecx, eax;
    uint16_t flags, es, ds, fs, gs, ip, cs, sp, ss;
} __attribute__((packed)) rmcall_t;

void     rm_init(void);
uint32_t rm_get_vector(uint8_t intno);              /* seg << 16 | off */
void     rm_set_vector(uint8_t intno, uint16_t seg, uint16_t off);
/* The program, not the runner, put this vector there. */
int      rm_vector_hooked(uint8_t intno);

/* DPMI 0300h. 1 = served now; 0 = the program's own real-mode handler has to
 * run, which only a build with a 16-bit core can do, between slices. */
int      rm_interrupt(uint8_t intno, uint32_t st);
/* The deferred part of 0300h, and 0301h/0302h. Sets carry and AX in R. */
void     rm_interrupt_deferred(uint8_t intno, uint32_t st);
void     rm_procedure(uint16_t fn, uint32_t st);
/* DPMI 0303h. */
int      rm_alloc_callback(uint16_t sel, uint32_t eip, uint32_t st, uint16_t *seg, uint16_t *off);

/* The 16-bit core: rm_core.c under Unicorn, rm_none.c natively. */
int      rm_has_core(void);
void     rm_core_init(void);
void     rm_run(uint16_t cs, uint16_t ip, rmcall_t *c, int with_flags);
/* A hardware interrupt whose only handler is in the real-mode table. */
int      rm_run_isr(uint8_t intno);
/* A hardware interrupt arriving while the 16-bit core runs. */
int      rm_deliver(uint8_t intno);
int      rm_if(void);
/* For a game hook: run the program's own real-mode handler for `intno` now.
 * 0 when there is none or no core. */
int      rm_call_hooked(uint8_t intno, rmcall_t *c);

extern int rm_active;                   /* the 16-bit core has the machine */
extern uint16_t rm_stack_seg;
extern uint32_t rm_calls;
extern double rm_max_seconds, rm_total_seconds;
#endif
