/* SPDX-License-Identifier: GPL-2.0-or-later */
/* No CD-ROM drive: for a build without libvorbisfile (WITH_CD=0). */
#include "guest.h"
#include "cd.h"

void cd_open(const char *sheet) { die("%s: this build has no CD-ROM drive (WITH_CD=0)", sheet); }
int  cd_present(void) { return 0; }
int  cd_int2f(rmcall_t *c) { (void)c; return 0; }
void cd_pull(int16_t *out, int frames) { (void)out; (void)frames; }
void cd_report(void) {}
