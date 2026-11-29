/* SPDX-License-Identifier: GPL-2.0-or-later */
/* The IO layer's entry points, called by whichever backend runs the CPU. */
#ifndef IO_H
#define IO_H
#include <stdint.h>
#include "guest.h"

void     io_init(const char *game_dir, uint32_t image_end);
void     io_int(uint8_t intno);            /* a software interrupt, R filled */
uint32_t io_in(uint16_t port, int size);
void     io_out(uint16_t port, int size, uint32_t value);
void     io_service(void);                 /* between slices: timer, keys, sound */
void     io_report(void);

/* Vectors: what the program installed, per interrupt. (0,0) = the default. */
typedef struct { uint16_t sel; uint32_t eip; } vector_t;
vector_t io_pm_vector(uint8_t intno);
int      io_pm_vector_installed(uint8_t intno);

/* Deliver a hardware interrupt to the program's handler: the backend does
 * the frame. Returns 1 if a handler took it. */
int      cpu_deliver(uint8_t intno);
int      cpu_if(void);                     /* the interrupt flag */
/* Run a protected-mode handler to its iretd, now. Only while the 16-bit core
 * has the machine. */
void     cpu_run_pm_handler(uint16_t sel, uint32_t eip);

/* INT 21h, as DOS/4GW presented it. */
void     dos_init(const char *game_dir);
void     dos_int21(void);
/* The files the program has opened (INT 21h AH=3Ch, 3Dh, 5Bh), numbered from
 * 1; only the last 64 names are kept. */
uint32_t dos_open_count(void);
const char *dos_open_name(uint32_t n);
uint32_t dos_alloc_paras(uint32_t paras);  /* segment, or 0 */
int      dos_free_paras(uint32_t seg);
int      dos_resize_paras(uint32_t seg, uint32_t paras, uint32_t *largest);
uint32_t dos_largest_paras(void);

/* INT 31h. */
void     dpmi_init(uint32_t image_end);
void     dpmi_int31(void);
void     dpmi_report(void);
int      dpmi_pending_rm(void);            /* run a deferred real-mode call; 1 if one ran */
uint16_t dpmi_seg_to_sel(uint16_t seg);
void     dpmi_set_pm_vector(uint8_t intno, uint16_t sel, uint32_t eip);
uint16_t dpmi_dos_block_sel(uint16_t seg, uint32_t paras);

/* INT 10h, INT 16h, INT 33h. */
void     bios_int10(void);
void     bios_int16(void);
void     bios_int33(void);

extern int g_int_counts[256];
extern int g_dos_counts[256];
extern int g_dpmi_counts[0x1000];
#endif
