/* SPDX-License-Identifier: GPL-2.0-or-later */
/*
 * MSCDEX for one drive, D:, and the disc's audio tracks: INT 2Fh AH=15h,
 * reached through DPMI 0300h.
 *
 * The disc is a .cue sheet with one MODE1/2352 data track and the audio
 * tracks in Ogg Vorbis files. The data track's files are a directory
 * (game.cd_dir); only the table of contents and the play state are modelled
 * here. The play position follows the wall clock, with or without an audio
 * device.
 */
#include <pthread.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <vorbis/vorbisfile.h>

#include "guest.h"
#include "rm.h"
#include "cd.h"

#define FPS         75          /* sectors a second */
#define LEAD_IN     150         /* sectors before LBA 0 in MSF addresses */
#define SECTOR_PCM  588         /* stereo frames in an audio sector */
#define DRIVE       3           /* D: */

#define ST_DONE     0x0100
#define ST_BUSY     0x0200
#define ST_ERROR    0x8000

typedef struct {
    int number, audio;
    uint32_t start, length;
    char path[1100];
} track_t;

static track_t tracks[99];
static int ntracks;
static uint32_t leadout;

static pthread_mutex_t lock = PTHREAD_MUTEX_INITIALIZER;
static uint32_t play_start, play_end, paused_at;
static double play_t0 = -1;     /* < 0: not playing */
static int paused;
static uint32_t generation;     /* bumped when what should be heard changes */
static uint32_t calls_int2f, calls_request, calls_play;
static uint64_t frames_decoded, frames_audible;

static uint32_t ogg_sectors(const char *path)
{
    OggVorbis_File vf;
    if (ov_fopen(path, &vf)) {
        note("cannot open %s as Ogg Vorbis", path);
        return 0;
    }
    double seconds = (double)ov_pcm_total(&vf, -1) / ov_info(&vf, -1)->rate;
    ov_clear(&vf);
    return (uint32_t)(seconds * FPS + 0.5);
}

void cd_open(const char *sheet)
{
    FILE *f = fopen(sheet, "r");
    if (!f) {
        fop("[cd] no disc: cannot open %s", sheet);
        return;
    }
    char dir[1024];
    snprintf(dir, sizeof dir, "%s", sheet);
    char *slash = strrchr(dir, '/');
    if (slash) *slash = 0;
    else snprintf(dir, sizeof dir, ".");
    char line[256], file[256] = "", kind[32];
    while (fgets(line, sizeof line, f)) {
        int number;
        if (sscanf(line, " FILE \"%255[^\"]\"", file) == 1)
            continue;
        if (sscanf(line, " TRACK %d %31s", &number, kind) != 2 || ntracks >= 99)
            continue;
        track_t *t = &tracks[ntracks++];
        t->number = number;
        t->audio = strcmp(kind, "AUDIO") == 0;
        snprintf(t->path, sizeof t->path, "%s/%s", dir, file);
        t->start = leadout;
        if (t->audio) {
            t->length = ogg_sectors(t->path);
        } else {
            struct stat st;
            t->length = stat(t->path, &st) == 0 ? (uint32_t)(st.st_size / 2352) : 0;
        }
        leadout += t->length;
    }
    fclose(f);
    note("disc: %d tracks, %u sectors", ntracks, leadout);
}

static const track_t *track_at(uint32_t lba)
{
    for (int i = 0; i < ntracks; i++)
        if (lba >= tracks[i].start && lba < tracks[i].start + tracks[i].length)
            return &tracks[i];
    return &tracks[ntracks - 1];
}

/* An LBA as the driver's red book dword: frame, second, minute, 0. */
static uint32_t redbook(uint32_t lba)
{
    uint32_t f = lba + LEAD_IN;
    return (f % FPS) | (f / FPS % 60) << 8 | (f / (FPS * 60)) << 16;
}

/* Mode 0 is high sierra (an LBA), 1 is red book. */
static uint32_t from_address(int mode, uint32_t v)
{
    if (mode == 0)
        return v;
    return ((v >> 16) & 0xFF) * 60 * FPS + ((v >> 8) & 0xFF) * FPS + (v & 0xFF) - LEAD_IN;
}

static uint32_t position(void)
{
    if (play_t0 < 0)
        return paused ? paused_at : play_start;
    uint32_t pos = play_start + (uint32_t)((now_seconds() - play_t0) * FPS);
    if (pos >= play_end) {
        play_t0 = -1;
        paused = 0;
        return play_end;
    }
    return pos;
}

static int playing(void)
{
    position();
    return play_t0 >= 0;
}

static void play(uint32_t start, uint32_t count)
{
    play_start = start;
    play_end = start + count;
    play_t0 = now_seconds();
    paused = 0;
    generation++;
    calls_play++;
    if (ntracks)
        fop("[cd] play track %d, lba %u for %u sectors", track_at(start)->number, start, count);
}

/* The first stop pauses, so that resume has a place to go. */
static void stop(void)
{
    if (playing()) {
        paused_at = position();
        paused = 1;
        play_t0 = -1;
    } else {
        paused = 0;
    }
    generation++;
}

static void put32(uint8_t *p, uint32_t v) { memcpy(p, &v, 4); }
static uint32_t get32(const uint8_t *p) { uint32_t v; memcpy(&v, p, 4); return v; }
static uint8_t bcd(uint32_t v) { return (uint8_t)((v / 10) << 4 | (v % 10)); }

static int ioctl_input(uint8_t *b)
{
    uint32_t pos, f, rel;
    const track_t *t = NULL;
    switch (b[0]) {
    case 1:                         /* head location, in the mode asked */
        pos = position();
        put32(b + 2, b[1] ? redbook(pos) : pos);
        return 1;
    case 4: {                       /* audio channel info: straight through, full volume */
        static const uint8_t info[8] = { 0, 255, 1, 255, 2, 0, 3, 0 };
        memcpy(b + 1, info, 8);
        return 1;
    }
    case 6: put32(b + 1, 0x210); return 1;     /* device status */
    case 8: put32(b + 1, leadout); return 1;   /* volume size */
    case 9: b[1] = 1; return 1;                /* media not changed */
    case 10:                        /* audio disk info */
        b[1] = (uint8_t)tracks[0].number;
        b[2] = (uint8_t)tracks[ntracks - 1].number;
        put32(b + 3, redbook(leadout));
        return 1;
    case 11:                        /* audio track info */
        for (int i = 0; i < ntracks; i++)
            if (tracks[i].number == b[1])
                t = &tracks[i];
        if (!t)
            return 0;
        put32(b + 2, redbook(t->start));
        b[6] = t->audio ? 0x00 : 0x40;
        return 1;
    case 12:                        /* Q channel */
        pos = position();
        t = track_at(pos);
        rel = pos - t->start;
        f = pos + LEAD_IN;
        b[1] = t->audio ? 0x01 : 0x41;
        b[2] = bcd((uint32_t)t->number);
        b[3] = 1;
        b[4] = (uint8_t)(rel / (FPS * 60));
        b[5] = (uint8_t)(rel / FPS % 60);
        b[6] = (uint8_t)(rel % FPS);
        b[7] = 0;
        b[8] = (uint8_t)(f / (FPS * 60));
        b[9] = (uint8_t)(f / FPS % 60);
        b[10] = (uint8_t)(f % FPS);
        return 1;
    case 15:                        /* audio status */
        b[1] = paused ? 1 : 0;
        b[2] = 0;
        put32(b + 3, redbook(play_start));
        put32(b + 7, redbook(play_end));
        return 1;
    }
    return 0;
}

/* A device driver request header. */
static void request(uint8_t *h)
{
    uint8_t command = h[2];
    uint16_t status = ST_DONE;
    calls_request++;
    if (command == 3 || command == 12) {
        uint32_t far = get32(h + 0x0E);
        uint8_t *block = GP((far >> 16) * 16 + (far & 0xFFFF));
        /* IOCTL output: eject, lock, reset, channel control, close. */
        int ok = command == 3 ? ioctl_input(block)
                              : block[0] <= 3 || block[0] == 5;
        if (!ok) {
            unhandled(0, "MSCDEX IOCTL %s, control block code %u", command == 3 ? "input" : "output", block[0]);
            status |= ST_ERROR | 3;
        }
    } else if (command == 131) {                /* seek */
        play_start = from_address(h[0x0D], get32(h + 0x14));
        play_t0 = -1;
        paused = 0;
        generation++;
    } else if (command == 132) {                /* play audio */
        play(from_address(h[0x0D], get32(h + 0x0E)), get32(h + 0x12));
    } else if (command == 133) {
        stop();
    } else if (command == 136) {                /* resume */
        if (paused)
            play(paused_at, play_end - paused_at);
    } else {
        unhandled(0, "MSCDEX device request, command %u", command);
        status |= ST_ERROR | 3;
    }
    if (playing())
        status |= ST_BUSY;
    memcpy(h + 3, &status, 2);
}

int cd_present(void) { return ntracks > 0; }

int cd_int2f(rmcall_t *c)
{
    uint16_t ax = c->eax & 0xFFFF;
    if ((ax >> 8) != 0x15 || !ntracks)
        return 0;
    calls_int2f++;
    pthread_mutex_lock(&lock);
    int served = 1;
    switch (ax) {
    case 0x1500: c->ebx = 1; c->ecx = DRIVE; break;
    case 0x150B:
        c->ebx = 0xADAD;
        c->eax = (c->ecx & 0xFFFF) == DRIVE;
        break;
    case 0x150C: c->ebx = 0x0217; break;        /* MSCDEX 2.23 */
    case 0x150D: G8(c->es * 16u + (c->ebx & 0xFFFF)) = DRIVE; break;
    case 0x1510: request(GP(c->es * 16u + (c->ebx & 0xFFFF))); break;
    default: served = 0; break;
    }
    pthread_mutex_unlock(&lock);
    if (served)
        c->flags &= (uint16_t)~1u;
    return served;
}

void cd_pull(int16_t *out, int frames)
{
    static OggVorbis_File vf;
    static int open_track = -1;
    static uint32_t seen;
    static uint64_t cursor, end;        /* disc position in stereo frames */
    memset(out, 0, (size_t)frames * 4);

    pthread_mutex_lock(&lock);
    uint32_t now_gen = generation;
    int on = play_t0 >= 0 && playing();
    uint64_t from = (uint64_t)position() * SECTOR_PCM, to = (uint64_t)play_end * SECTOR_PCM;
    pthread_mutex_unlock(&lock);

    int fresh = now_gen != seen;
    if (fresh) {
        seen = now_gen;
        cursor = from;
        end = to;
    }
    if (!on)
        return;
    int done = 0;
    while (done < frames && cursor < end) {
        const track_t *t = track_at((uint32_t)(cursor / SECTOR_PCM));
        int index = (int)(t - tracks);
        if (!t->audio)
            return;
        if (index != open_track || fresh) {
            if (index != open_track) {
                if (open_track >= 0)
                    ov_clear(&vf);
                open_track = -1;
                if (ov_fopen(t->path, &vf))
                    return;
                open_track = index;
            }
            ov_pcm_seek(&vf, (ogg_int64_t)(cursor - (uint64_t)t->start * SECTOR_PCM));
            fresh = 0;
        }
        uint64_t track_end = (uint64_t)(t->start + t->length) * SECTOR_PCM;
        uint64_t left = (end < track_end ? end : track_end) - cursor;
        int want = frames - done;
        if ((uint64_t)want > left)
            want = (int)left;
        int section;
        long got = ov_read(&vf, (char *)(out + done * 2), want * 4, 0, 2, 1, &section);
        if (got <= 0) {
            /* The decoded length is a few frames short of whole sectors. */
            cursor = track_end;
            continue;
        }
        for (long i = 0; i < got / 4; i++)
            frames_audible += out[(done + i) * 2] != 0 || out[(done + i) * 2 + 1] != 0;
        frames_decoded += (uint64_t)(got / 4);
        done += (int)(got / 4);
        cursor += (uint64_t)(got / 4);
    }
}

void cd_report(void)
{
    if (!ntracks)
        return;
    printf("=== MSCDEX: %u INT 2Fh calls, %u driver requests, %u plays ===\n",
           calls_int2f, calls_request, calls_play);
    printf("=== CD audio: %llu frames decoded, %llu not silent ===\n",
           (unsigned long long)frames_decoded, (unsigned long long)frames_audible);
}
