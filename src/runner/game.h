/* SPDX-License-Identifier: GPL-2.0-or-later */
/*
 * What a game project supplies. The runner defines `main`; the project
 * defines `game` and links against the runner's objects (runner.mk).
 */
#ifndef GAME_H
#define GAME_H

#include <stddef.h>
#include <stdint.h>
#include "rm.h"

/* A stand-in for the card as the sound source. While active() is true the
 * audio device takes pull()'s bytes (8-bit unsigned, channels() interleaved,
 * rate() frames a second) in place of the Sound Blaster model's. pull() is
 * called from the audio thread, or from the main loop when there is no audio
 * device; it returns the bytes it produced. */
typedef struct {
    int      (*active)(void);
    uint32_t (*pull)(uint8_t *out, uint32_t n);
    uint32_t (*rate)(void);
    int      (*channels)(void);
} game_audio_t;

typedef struct {
    /* The window's title and the Lua shell's greeting. */
    const char *name;
    /* Developer switches are <env_prefix>_HEADLESS, <env_prefix>_STOP, ... */
    const char *env_prefix;
    /* A second global name for the Lua table `game`, or NULL. */
    const char *lua_name;

    /* The guest's C:, unless <env_prefix>_DIR names another directory. */
    const char *default_dir;
    /* The LE executable, relative to that directory. */
    const char *exe;
    /* Its DOS path, as the environment block's tail names it. */
    const char *program_path;
    /* NAME=value strings, NULL-terminated. */
    const char *const *environment;

    /* Added to every LE object base. Objects must land at or above LOW_END. */
    uint32_t load_delta;
    /* Extended memory DPMI can hand out, mapped above the image. */
    uint32_t ext_bytes;

    /* Sound Blaster: base port, IRQ, 8-bit DMA channel, DSP version.
     * base 0 = no card. */
    struct { uint16_t base; int irq, dma, dsp_major, dsp_minor; } sb;

    /* The disc's cue sheet, relative to the game directory, and the
     * subdirectory that is D:. NULL = no CD-ROM drive. */
    const char *cd_sheet;
    const char *cd_dir;

    /* An INT 33h driver is installed. */
    int mouse;

    /* --- hooks; any may be NULL --- */

    /* Before the card and the CPU exist: may change the fields above. */
    void (*setup)(const char *game_dir);
    /* DPMI 0300h, a simulated real-mode interrupt, before anything else
     * looks at it. 1 = served: `c` holds the answer. */
    int (*rm_int)(uint8_t intno, rmcall_t *c);
    /* The program set a real-mode vector (DPMI 0201h, or INT 21h AH=25h from
     * real-mode code). */
    void (*rm_vector_set)(uint8_t intno, uint16_t seg, uint16_t off);
    /* A stand-in for the card as the sound source, or NULL. */
    const game_audio_t *audio;
    /* Appended to the report a run ends with. */
    void (*report)(void);
} game_t;

extern game_t game;

/* The developer switch <env_prefix>_<name>, or NULL. */
const char *game_switch(const char *name);

#endif
