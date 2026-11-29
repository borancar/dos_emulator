/* SPDX-License-Identifier: GPL-2.0-or-later */
/*
 * The window, the keyboard, the mouse and the speaker: SDL3, and nothing
 * else. The host side of the card, the keyboard controller, the mouse, the
 * drive and the DAC.
 */
#include <SDL3/SDL.h>
#include <stdio.h>
#include <string.h>

#include "guest.h"
#include "vga.h"
#include "hw.h"
#include "sb.h"
#include "cd.h"
#include "sdl.h"
#include "game.h"

#define WINDOW_W 960
#define WINDOW_H 600

static SDL_Window *win;
static SDL_Renderer *ren;
static SDL_Texture *tex;
static SDL_AudioStream *card, *disc;
static int grabbed;

/* SDL scancodes to XT set-1 scan codes. */
static const struct { SDL_Scancode s; uint8_t xt; } keymap[] = {
    { SDL_SCANCODE_ESCAPE, 0x01 }, { SDL_SCANCODE_1, 0x02 }, { SDL_SCANCODE_2, 0x03 },
    { SDL_SCANCODE_3, 0x04 }, { SDL_SCANCODE_4, 0x05 }, { SDL_SCANCODE_5, 0x06 },
    { SDL_SCANCODE_6, 0x07 }, { SDL_SCANCODE_7, 0x08 }, { SDL_SCANCODE_8, 0x09 },
    { SDL_SCANCODE_9, 0x0A }, { SDL_SCANCODE_0, 0x0B }, { SDL_SCANCODE_MINUS, 0x0C },
    { SDL_SCANCODE_EQUALS, 0x0D }, { SDL_SCANCODE_BACKSPACE, 0x0E }, { SDL_SCANCODE_TAB, 0x0F },
    { SDL_SCANCODE_Q, 0x10 }, { SDL_SCANCODE_W, 0x11 }, { SDL_SCANCODE_E, 0x12 }, { SDL_SCANCODE_R, 0x13 },
    { SDL_SCANCODE_T, 0x14 }, { SDL_SCANCODE_Y, 0x15 }, { SDL_SCANCODE_U, 0x16 }, { SDL_SCANCODE_I, 0x17 },
    { SDL_SCANCODE_O, 0x18 }, { SDL_SCANCODE_P, 0x19 }, { SDL_SCANCODE_LEFTBRACKET, 0x1A },
    { SDL_SCANCODE_RIGHTBRACKET, 0x1B }, { SDL_SCANCODE_RETURN, 0x1C }, { SDL_SCANCODE_LCTRL, 0x1D },
    { SDL_SCANCODE_A, 0x1E }, { SDL_SCANCODE_S, 0x1F }, { SDL_SCANCODE_D, 0x20 }, { SDL_SCANCODE_F, 0x21 },
    { SDL_SCANCODE_G, 0x22 }, { SDL_SCANCODE_H, 0x23 }, { SDL_SCANCODE_J, 0x24 }, { SDL_SCANCODE_K, 0x25 },
    { SDL_SCANCODE_L, 0x26 }, { SDL_SCANCODE_SEMICOLON, 0x27 }, { SDL_SCANCODE_APOSTROPHE, 0x28 },
    { SDL_SCANCODE_GRAVE, 0x29 }, { SDL_SCANCODE_LSHIFT, 0x2A }, { SDL_SCANCODE_BACKSLASH, 0x2B },
    { SDL_SCANCODE_Z, 0x2C }, { SDL_SCANCODE_X, 0x2D }, { SDL_SCANCODE_C, 0x2E }, { SDL_SCANCODE_V, 0x2F },
    { SDL_SCANCODE_B, 0x30 }, { SDL_SCANCODE_N, 0x31 }, { SDL_SCANCODE_M, 0x32 }, { SDL_SCANCODE_COMMA, 0x33 },
    { SDL_SCANCODE_PERIOD, 0x34 }, { SDL_SCANCODE_SLASH, 0x35 }, { SDL_SCANCODE_RSHIFT, 0x36 },
    { SDL_SCANCODE_KP_MULTIPLY, 0x37 }, { SDL_SCANCODE_LALT, 0x38 }, { SDL_SCANCODE_SPACE, 0x39 },
    { SDL_SCANCODE_CAPSLOCK, 0x3A }, { SDL_SCANCODE_F1, 0x3B }, { SDL_SCANCODE_F2, 0x3C },
    { SDL_SCANCODE_F3, 0x3D }, { SDL_SCANCODE_F4, 0x3E }, { SDL_SCANCODE_F5, 0x3F }, { SDL_SCANCODE_F6, 0x40 },
    { SDL_SCANCODE_F7, 0x41 }, { SDL_SCANCODE_F8, 0x42 }, { SDL_SCANCODE_F9, 0x43 }, { SDL_SCANCODE_F10, 0x44 },
    { SDL_SCANCODE_KP_7, 0x47 }, { SDL_SCANCODE_KP_8, 0x48 }, { SDL_SCANCODE_KP_9, 0x49 },
    { SDL_SCANCODE_KP_MINUS, 0x4A }, { SDL_SCANCODE_KP_4, 0x4B }, { SDL_SCANCODE_KP_5, 0x4C },
    { SDL_SCANCODE_KP_6, 0x4D }, { SDL_SCANCODE_KP_PLUS, 0x4E }, { SDL_SCANCODE_KP_1, 0x4F },
    { SDL_SCANCODE_KP_2, 0x50 }, { SDL_SCANCODE_KP_3, 0x51 }, { SDL_SCANCODE_KP_0, 0x52 },
    { SDL_SCANCODE_KP_PERIOD, 0x53 }, { SDL_SCANCODE_F11, 0x57 }, { SDL_SCANCODE_F12, 0x58 },
    /* The grey block, without its E0 prefix: the numeric keypad's codes. */
    { SDL_SCANCODE_UP, 0x48 }, { SDL_SCANCODE_LEFT, 0x4B }, { SDL_SCANCODE_RIGHT, 0x4D },
    { SDL_SCANCODE_DOWN, 0x50 }, { SDL_SCANCODE_HOME, 0x47 }, { SDL_SCANCODE_END, 0x4F },
    { SDL_SCANCODE_PAGEUP, 0x49 }, { SDL_SCANCODE_PAGEDOWN, 0x51 }, { SDL_SCANCODE_INSERT, 0x52 },
    { SDL_SCANCODE_DELETE, 0x53 }, { SDL_SCANCODE_RCTRL, 0x1D }, { SDL_SCANCODE_RALT, 0x38 },
};

/* The device's callback is the card's clock: the DMA model is advanced by the
 * samples the device asks for, a block at a time, on the device's own thread.
 * A completed block raises the card's interrupt on the guest's thread, and
 * the card waits up to 4 ms for the handler's acknowledge. A game's stand-in
 * for the card is pulled the same way, without the wait. */
static void card_pull(void *ud, SDL_AudioStream *s, int additional, int total)
{
    (void)ud; (void)total;
    static uint8_t buf[4096];
    static uint32_t rate;
    static int channels;
    int standin = game.audio && game.audio->active();
    uint32_t r = standin ? game.audio->rate() : sb_rate();
    int ch = standin ? game.audio->channels() : sb_channels();
    if (r && (r != rate || ch != channels)) {
        rate = r;
        channels = ch;
        SDL_AudioSpec src = { SDL_AUDIO_U8, channels, (int)rate };
        SDL_SetAudioStreamFormat(s, &src, NULL);
    }
    while (additional > 0) {
        uint32_t want = additional < (int)sizeof buf ? (uint32_t)additional : (uint32_t)sizeof buf;
        uint32_t n;
        if (standin) {
            n = game.audio->pull(buf, want);
            sb_dump(buf, n);
        } else {
            n = sb_run(buf, want);
        }
        if (!n) {
            memset(buf, 0x80, want);
            n = want;
        }
        SDL_PutAudioStreamData(s, buf, (int)n);
        additional -= (int)n;
        if (!standin)
            sb_wait_ack(4000);
    }
}

static void disc_pull(void *ud, SDL_AudioStream *s, int additional, int total)
{
    (void)ud; (void)total;
    static int16_t buf[2048 * 2];
    while (additional > 0) {
        int frames = (additional + 3) / 4;
        if (frames > 2048)
            frames = 2048;
        cd_pull(buf, frames);
        SDL_PutAudioStreamData(s, buf, frames * 4);
        additional -= frames * 4;
    }
}

void sdl_open(void)
{
    if (!SDL_Init(SDL_INIT_VIDEO))
        die("SDL_Init: %s", SDL_GetError());
    /* SDL_WINDOW_UTILITY: a tiling window manager floats it at this size. */
    win = SDL_CreateWindow(game.name, WINDOW_W, WINDOW_H, SDL_WINDOW_UTILITY);
    if (!win)
        die("SDL_CreateWindow: %s", SDL_GetError());
    ren = SDL_CreateRenderer(win, NULL);
    tex = SDL_CreateTexture(ren, SDL_PIXELFORMAT_RGB24, SDL_TEXTUREACCESS_STREAMING, 320, 200);
    SDL_SetTextureScaleMode(tex, SDL_SCALEMODE_NEAREST);
    if (!SDL_InitSubSystem(SDL_INIT_AUDIO)) {
        fop("[audio] no sound: %s", SDL_GetError());
        return;
    }
    SDL_SetHint(SDL_HINT_AUDIO_DEVICE_SAMPLE_FRAMES, "512");
    if (game.sb.base || game.audio) {
        SDL_AudioSpec card_spec = { SDL_AUDIO_U8, 1, 22050 };
        card = SDL_OpenAudioDeviceStream(SDL_AUDIO_DEVICE_DEFAULT_PLAYBACK, &card_spec, card_pull, NULL);
    }
    if (cd_present()) {
        SDL_AudioSpec disc_spec = { SDL_AUDIO_S16LE, 2, 44100 };
        disc = SDL_OpenAudioDeviceStream(SDL_AUDIO_DEVICE_DEFAULT_PLAYBACK, &disc_spec, disc_pull, NULL);
    }
    if (card) {
        sb_audio_driven = 1;
        SDL_ResumeAudioStreamDevice(card);
    }
    if (disc)
        SDL_ResumeAudioStreamDevice(disc);
}

/* Ctrl+Alt gives the pointer back; a click in the window takes it again. */
static void grab(int on)
{
    char title[160];
    grabbed = on;
    SDL_SetWindowRelativeMouseMode(win, on != 0);
    SDL_SetWindowMouseGrab(win, on != 0);
    snprintf(title, sizeof title, "%s%s", game.name, on ? "  (Ctrl+Alt releases the mouse)" : "");
    SDL_SetWindowTitle(win, title);
    if (!on)
        for (int b = 0; b < 3; b++)
            mouse_button(b, 0);
}

/* The window's motion in the driver's units: one a 320x200 screen pixel. */
static void motion(float dx, float dy)
{
    static float rx, ry;
    rx += dx * 320 / WINDOW_W;
    ry += dy * 200 / WINDOW_H;
    int ix = (int)rx, iy = (int)ry;
    rx -= (float)ix;
    ry -= (float)iy;
    if (ix || iy)
        mouse_motion(ix, iy);
}

int sdl_pump(void)
{
    SDL_Event ev;
    while (SDL_PollEvent(&ev)) {
        switch (ev.type) {
        case SDL_EVENT_QUIT:
            return 0;
        case SDL_EVENT_KEY_DOWN: case SDL_EVENT_KEY_UP: {
            int down = ev.type == SDL_EVENT_KEY_DOWN;
            if (ev.key.repeat)
                break;
            if (down && grabbed && (ev.key.mod & SDL_KMOD_CTRL) && (ev.key.mod & SDL_KMOD_ALT))
                grab(0);
            for (size_t i = 0; i < sizeof keymap / sizeof keymap[0]; i++)
                if (keymap[i].s == ev.key.scancode) {
                    kbd_press(keymap[i].xt, down);
                    break;
                }
            break;
        }
        case SDL_EVENT_MOUSE_MOTION:
            if (grabbed)
                motion(ev.motion.xrel, ev.motion.yrel);
            break;
        case SDL_EVENT_MOUSE_BUTTON_DOWN: case SDL_EVENT_MOUSE_BUTTON_UP: {
            int down = ev.type == SDL_EVENT_MOUSE_BUTTON_DOWN;
            if (!game.mouse)
                break;
            if (!grabbed) {
                if (down)
                    grab(1);
                break;
            }
            /* INT 33h's order: left, right, middle. */
            int b = ev.button.button == SDL_BUTTON_LEFT ? 0 : ev.button.button == SDL_BUTTON_RIGHT ? 1 : 2;
            mouse_button(b, down);
            break;
        }
        case SDL_EVENT_WINDOW_FOCUS_LOST:
            if (grabbed)
                grab(0);
            break;
        }
    }
    return 1;
}

void sdl_present(void)
{
    static uint8_t idx[320 * 400], rgb[320 * 400 * 3], pal[256][3];
    static int tex_h = 200;
    int w, h;
    vga_frame(idx, &w, &h);
    if (h != tex_h) {
        /* The frame's height follows the CRTC; the window keeps its size. */
        SDL_DestroyTexture(tex);
        tex = SDL_CreateTexture(ren, SDL_PIXELFORMAT_RGB24, SDL_TEXTUREACCESS_STREAMING, w, h);
        SDL_SetTextureScaleMode(tex, SDL_SCALEMODE_NEAREST);
        tex_h = h;
    }
    vga_palette_rgb(pal);
    for (int i = 0; i < w * h; i++)
        memcpy(rgb + i * 3, pal[idx[i]], 3);
    SDL_UpdateTexture(tex, NULL, rgb, w * 3);
    SDL_RenderClear(ren);
    SDL_RenderTexture(ren, tex, NULL, NULL);
    SDL_RenderPresent(ren);
}
