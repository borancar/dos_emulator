/* SPDX-License-Identifier: GPL-2.0-only */
#ifndef SDL_H
#define SDL_H
void sdl_open(void);
int  sdl_pump(void);                    /* 0 when the window was closed */
void sdl_present(void);
#endif
