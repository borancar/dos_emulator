/* SPDX-License-Identifier: GPL-2.0-or-later */
/* What a CPU backend gives the runner, beside guest.h's cpu_* calls. */
#ifndef BACKEND_H
#define BACKEND_H
#include "le.h"
void     backend_init(const le_t *le);  /* sets g_sel_* */
int      backend_run(uint32_t micros);  /* a slice; 0 when the program has ended */
uint32_t backend_pc(void);
void     backend_before_frame(void);
void     backend_stats(void);
/* Something other than the game wrote to its memory. */
void     backend_mem_written(uint32_t addr, uint32_t size);
#endif
