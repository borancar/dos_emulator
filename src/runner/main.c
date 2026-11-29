/* SPDX-License-Identifier: GPL-2.0-or-later */
/*
 * The entry point: a DOS/4GW game run from its own executable, with this
 * runner as its machine. What is the game's is in `game` (game.h).
 *
 * No command line. The game's directory is game.default_dir, or
 * $<PREFIX>_DIR. Developer switches are environment variables:
 *
 *   <PREFIX>_HEADLESS=1       no window, no audio device
 *   <PREFIX>_STOP=SECONDS     stop after that long
 *   <PREFIX>_SCRIPT=file.lua  run a Lua script against the game
 *   <PREFIX>_LUA=path         serve a Lua shell on a Unix socket at path
 *   <PREFIX>_STRICT=1         stop at the first service nothing answers
 *   <PREFIX>_READONLY=1       keep the program's file writes in memory
 *   <PREFIX>_WAV=PATH         every byte the sound card plays, raw 8-bit
 *   <PREFIX>_VERBOSE=1        log file and sound traffic
 *
 * and each backend's own (README.md).
 */
#define _GNU_SOURCE
#include <signal.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

#include "guest.h"
#include "io.h"
#include "le.h"
#include "vga.h"
#include "hw.h"
#include "sb.h"
#include "cd.h"
#include "backend.h"
#include "sdl.h"
#include "script.h"
#include "game.h"

/* The one way out for SIGINT, SIGTERM and SIGHUP. */
static void leave(int sig)
{
    (void)sig;
    script_unlink();
    _exit(0);
}

/* The PSP's environment field is a selector (PSP:002Ch), and the backend
 * chooses the selectors: only after backend_init. */
static void psp_setup(void)
{
    uint8_t *psp = GP(PSP_SEG * 16);
    memset(psp, 0, 0x100);
    psp[0] = 0xCD; psp[1] = 0x20;
    G16(PSP_SEG * 16 + 0x02) = 0x9000;
    G16(PSP_SEG * 16 + 0x2C) = SEL_ENV;
    psp[0x80] = 0; psp[0x81] = 0x0D;
    char *env = GP(ENV_SEG * 16);
    size_t n = 0, room = (ARENA_SEG - ENV_SEG) * 16;
    for (const char *const *e = game.environment; e && *e; e++) {
        if (n + strlen(*e) + strlen(game.program_path) + 8 > room)
            die("the environment does not fit in %u bytes", (unsigned)room);
        memcpy(env + n, *e, strlen(*e) + 1);
        n += strlen(*e) + 1;
    }
    env[n++] = 0;
    env[n++] = 1; env[n++] = 0;
    memcpy(env + n, game.program_path, strlen(game.program_path) + 1);
}

/* With no audio device, a stand-in for the card is clocked by the wall. */
static void standin_clock(void)
{
    static double last = -1, owed;
    static uint8_t scratch[4096];
    double t = now_seconds();
    if (last < 0 || sb_audio_driven || !game.audio || !game.audio->active()) {
        last = t;
        owed = 0;
        return;
    }
    owed += (t - last) * game.audio->rate() * game.audio->channels();
    last = t;
    if (owed > sizeof scratch)
        owed = sizeof scratch;
    uint32_t n = game.audio->pull(scratch, (uint32_t)owed);
    sb_dump(scratch, n);
    owed -= n;
}

int main(void)
{
    signal(SIGINT, leave);
    signal(SIGTERM, leave);
    signal(SIGHUP, leave);
    const char *dir = game_switch("DIR") ? game_switch("DIR") : game.default_dir;
    g_verbose = game_switch("VERBOSE") != NULL;
    int headless = game_switch("HEADLESS") != NULL;
    double stop_at = game_switch("STOP") ? atof(game_switch("STOP")) : 0;

    if (game.setup)
        game.setup(dir);
    char path[1100];
    snprintf(path, sizeof path, "%s/%s", dir, game.exe);
    le_t le;
    le_load(&le, path);
    io_init(dir, le.image_end);
    if (game.cd_sheet) {
        snprintf(path, sizeof path, "%s/%s", dir, game.cd_sheet);
        cd_open(path);
    }
    sb_init(game.sb.base, game.sb.irq, game.sb.dma, game.sb.dsp_major, game.sb.dsp_minor);
    if (game_switch("WAV"))
        sb_dump_open(game_switch("WAV"));
    backend_init(&le);
    psp_setup();
    if (!headless)
        sdl_open();

    script_open(game_switch("SCRIPT"), game_switch("LUA"));

    long frames = 0;
    double next_frame = 0, start = now_seconds();
    while (backend_run(1000)) {
        double t = now_seconds() - start;
        if (!script_poll())
            break;
        standin_clock();
        if (t >= next_frame) {
            next_frame = t + 1.0 / 70;
            frames++;
            if (!headless) {
                if (!sdl_pump())
                    break;
                backend_before_frame();
                sdl_present();
            }
        }
        if (stop_at && t >= stop_at)
            break;
    }
    fop("stopped after %ld display updates, %.1fs, pc %#x IF=%d pic_isr=%02x pic_mask=%02x sb_irq_pending=%d",
        frames, now_seconds() - start, backend_pc(), cpu_if(), pic_isr, pic_mask, sb_irq_pending);
    if (sb_unacked)
        fop("[audio] %u blocks the card ran past unacknowledged", sb_unacked);
    backend_stats();
    io_report();
    if (game.report)
        game.report();
    return script_close();
}
