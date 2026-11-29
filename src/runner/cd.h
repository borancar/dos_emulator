/* SPDX-License-Identifier: GPL-2.0-or-later */
/* The CD-ROM drive: MSCDEX behind INT 2Fh, and the audio tracks. */
#ifndef CD_H
#define CD_H
#include <stdint.h>
#include "rm.h"

void cd_open(const char *sheet);        /* the disc's cue sheet */
int  cd_present(void);
/* DPMI 0300h with INT 2Fh AH=15h. 1 if served. */
int  cd_int2f(rmcall_t *c);
/* `frames` stereo frames at 44100 Hz of whatever the drive is playing, or
 * silence. From the audio thread. */
void cd_pull(int16_t *out, int frames);
void cd_report(void);
#endif
