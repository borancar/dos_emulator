/* SPDX-License-Identifier: GPL-2.0-or-later */
/* No 16-bit core: the native build's answer to real-mode code. */
#include "guest.h"
#include "rm.h"

int  rm_has_core(void) { return 0; }
void rm_core_init(void) {}

void rm_run(uint16_t cs, uint16_t ip, rmcall_t *c, int with_flags)
{
    (void)c; (void)with_flags;
    unhandled(1, "real-mode code at %04x:%04x asked for, and this build has no 16-bit core", cs, ip);
}

int rm_run_isr(uint8_t intno) { (void)intno; return 0; }
int rm_deliver(uint8_t intno) { (void)intno; return 0; }
int rm_if(void) { return 1; }
