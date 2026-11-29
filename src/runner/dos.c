/* SPDX-License-Identifier: GPL-2.0-or-later */
/*
 * DOS, as DOS/4GW presented it: INT 21h with flat pointers in EDX and EBX,
 * counts in ECX, memory as selectors, vectors in protected mode.
 *
 * C: is the game directory. With a CD-ROM drive, D: is its game.cd_dir
 * subdirectory, read only. What the program writes to C: is written to the
 * real files, unless <PREFIX>_READONLY keeps it in memory for the run.
 */
#define _GNU_SOURCE
#include <ctype.h>
#include <dirent.h>
#include <errno.h>
#include <fcntl.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include <sys/mman.h>
#include <sys/stat.h>
#include <time.h>
#include <unistd.h>

#include "guest.h"
#include "io.h"
#include "cd.h"
#include "game.h"

int g_dos_counts[256];
static char game_dir[1024];
static int read_only;

/* DOS memory: blocks of paragraphs between ARENA_SEG and ARENA_TOP. */
typedef struct { uint32_t seg, paras; int used; } arena_t;
static arena_t arena[64];
static int narena;

void dos_init(const char *dir)
{
    snprintf(game_dir, sizeof game_dir, "%s", dir);
    read_only = game_switch("READONLY") != NULL;
    arena[0].seg = ARENA_SEG;
    arena[0].paras = ARENA_TOP - ARENA_SEG;
    arena[0].used = 0;
    narena = 1;
}

static void coalesce(void)
{
    for (int i = 0; i + 1 < narena;) {
        if (!arena[i].used && !arena[i + 1].used && arena[i].seg + arena[i].paras == arena[i + 1].seg) {
            arena[i].paras += arena[i + 1].paras;
            memmove(&arena[i + 1], &arena[i + 2], (narena - i - 2) * sizeof arena[0]);
            narena--;
        } else {
            i++;
        }
    }
}

uint32_t dos_largest_paras(void)
{
    uint32_t m = 0;
    for (int i = 0; i < narena; i++)
        if (!arena[i].used && arena[i].paras > m)
            m = arena[i].paras;
    return m;
}

uint32_t dos_alloc_paras(uint32_t paras)
{
    for (int i = 0; i < narena; i++) {
        if (!arena[i].used && arena[i].paras >= paras) {
            if (arena[i].paras > paras && narena < 64) {
                memmove(&arena[i + 1], &arena[i], (narena - i) * sizeof arena[0]);
                narena++;
                arena[i + 1].seg = arena[i].seg + paras;
                arena[i + 1].paras = arena[i].paras - paras;
                arena[i + 1].used = 0;
                arena[i].paras = paras;
            }
            arena[i].used = 1;
            return arena[i].seg;
        }
    }
    return 0;
}

int dos_free_paras(uint32_t seg)
{
    for (int i = 0; i < narena; i++) {
        if (arena[i].seg == seg && arena[i].used) {
            arena[i].used = 0;
            coalesce();
            return 1;
        }
    }
    return 0;
}

int dos_resize_paras(uint32_t seg, uint32_t paras, uint32_t *largest)
{
    for (int i = 0; i < narena; i++) {
        if (arena[i].seg == seg && arena[i].used) {
            uint32_t avail = arena[i].paras;
            if (i + 1 < narena && !arena[i + 1].used)
                avail += arena[i + 1].paras;
            if (paras > avail) { *largest = avail; return 0; }
            if (i + 1 < narena && !arena[i + 1].used) {
                arena[i].paras += arena[i + 1].paras;
                memmove(&arena[i + 1], &arena[i + 2], (narena - i - 2) * sizeof arena[0]);
                narena--;
            }
            if (arena[i].paras > paras && narena < 64) {
                memmove(&arena[i + 1], &arena[i], (narena - i) * sizeof arena[0]);
                narena++;
                arena[i + 1].seg = arena[i].seg + paras;
                arena[i + 1].paras = arena[i].paras - paras;
                arena[i + 1].used = 0;
                arena[i].paras = paras;
            }
            return 1;
        }
    }
    *largest = 0;
    return 0;
}

/* ---------------------------------------------------------------- files */
/* DOS handles 5.. map onto host fds. 0-2 are the console. */
#define MAX_HANDLES 32
static int fds[MAX_HANDLES];
static char names[MAX_HANDLES][64];

static int on_cd(const char *dos)
{
    return cd_present() && game.cd_dir && (dos[0] == 'D' || dos[0] == 'd') && dos[1] == ':';
}

/* Resolve a DOS path inside the game directory, case-insensitively. */
static int host_path(const char *dos, char *out, size_t n)
{
    char rel[256];
    const char *p = dos;
    if (p[1] == ':') p += 2;
    while (*p == '\\' || *p == '/') p++;
    snprintf(rel, sizeof rel, "%s", p);
    for (char *q = rel; *q; q++)
        if (*q == '\\') *q = '/';
    /* Walk component by component, matching case-insensitively. */
    char cur[1024];
    if (on_cd(dos)) snprintf(cur, sizeof cur, "%.900s/%.100s", game_dir, game.cd_dir);
    else snprintf(cur, sizeof cur, "%.1000s", game_dir);
    char *save = NULL;
    for (char *comp = strtok_r(rel, "/", &save); comp; comp = strtok_r(NULL, "/", &save)) {
        DIR *d = opendir(cur);
        int found = 0;
        if (d) {
            struct dirent *e;
            while ((e = readdir(d)) != NULL) {
                if (strcasecmp(e->d_name, comp) == 0) {
                    size_t l = strlen(cur);
                    snprintf(cur + l, sizeof cur - l, "/%s", e->d_name);
                    found = 1;
                    break;
                }
            }
            closedir(d);
        }
        if (!found) {
            size_t l = strlen(cur);
            snprintf(cur + l, sizeof cur - l, "/%s", comp);
        }
    }
    snprintf(out, n, "%s", cur);
    return 0;
}

/* ----------------------------------------------------------- directories */
/* AH=4Eh/4Fh answer into the disk transfer area AH=1Ah named. */
static uint32_t dta;
static struct { DIR *dir; char path[1024], pattern[16]; int attributes; } find;

/* DOS matches the name and the extension separately: `*` is any name with no
 * extension, and `*.*` is everything. */
static int field_matches(const char *v, size_t vn, const char *p, size_t pn)
{
    size_t i = 0;
    for (size_t k = 0; k < pn; k++, i++) {
        if (p[k] == '*')
            return 1;
        if (p[k] == '?')
            continue;
        if (i >= vn || toupper((unsigned char)v[i]) != toupper((unsigned char)p[k]))
            return 0;
    }
    return i >= vn;
}

static int dos_matches(const char *name, const char *pattern)
{
    const char *nd = strrchr(name, '.'), *pd = strrchr(pattern, '.');
    size_t nb = nd ? (size_t)(nd - name) : strlen(name), pb = pd ? (size_t)(pd - pattern) : strlen(pattern);
    const char *ne = nd ? nd + 1 : "", *pe = pd ? pd + 1 : "";
    if (nb > 8 || strlen(ne) > 3 || name[0] == '.')
        return 0;
    return field_matches(name, nb, pattern, pb) && field_matches(ne, strlen(ne), pe, strlen(pe));
}

static int find_next(void)
{
    struct dirent *e;
    while (find.dir && (e = readdir(find.dir)) != NULL) {
        if (!dos_matches(e->d_name, find.pattern))
            continue;
        char full[1400];
        snprintf(full, sizeof full, "%s/%s", find.path, e->d_name);
        struct stat st;
        if (stat(full, &st) || (S_ISDIR(st.st_mode) && !(find.attributes & 0x10)))
            continue;
        struct tm *tm = localtime(&st.st_mtime);
        uint8_t *d = GP(dta);
        memset(d + 0x15, 0, 0x2B - 0x15);
        d[0x15] = S_ISDIR(st.st_mode) ? 0x10 : 0x20;
        G16(dta + 0x16) = (uint16_t)(tm->tm_hour << 11 | tm->tm_min << 5 | tm->tm_sec / 2);
        G16(dta + 0x18) = (uint16_t)((tm->tm_year - 80) << 9 | (tm->tm_mon + 1) << 5 | tm->tm_mday);
        uint32_t size = (uint32_t)st.st_size;
        memcpy(d + 0x1A, &size, 4);
        for (int i = 0; i < 12 && e->d_name[i]; i++)
            d[0x1E + i] = (uint8_t)toupper((unsigned char)e->d_name[i]);
        return 1;
    }
    if (find.dir) {
        closedir(find.dir);
        find.dir = NULL;
    }
    return 0;
}

static int find_first(const char *dos, int attributes)
{
    char dir[256];
    snprintf(dir, sizeof dir, "%s", dos);
    char *cut = strrchr(dir, '\\');
    if (!cut) cut = strrchr(dir, '/');
    const char *pattern;
    if (cut) {
        pattern = dos + (cut - dir) + 1;
        *cut = 0;
    } else {
        pattern = on_cd(dos) || (dos[0] && dos[1] == ':') ? dos + 2 : dos;
        dir[pattern - dos] = 0;
    }
    if (find.dir)
        closedir(find.dir);
    host_path(dir, find.path, sizeof find.path);
    snprintf(find.pattern, sizeof find.pattern, "%s", pattern);
    find.attributes = attributes;
    find.dir = opendir(find.path);
    return find_next();
}

static const char *guest_str(uint32_t addr)
{
    return (const char *)GP(addr);
}

static int new_handle(int fd, const char *name)
{
    for (int h = 5; h < MAX_HANDLES; h++) {
        if (fds[h] == 0) {
            fds[h] = fd;
            snprintf(names[h], sizeof names[h], "%s", name);
            return h;
        }
    }
    close(fd);
    return -1;
}

static void dos_fail(uint16_t code)
{
    CF_SET();
    SET_AX(code);
}

static void con_write(const uint8_t *p, uint32_t n)
{
    fwrite(p, 1, n, stdout);
    fflush(stdout);
}

/* <PREFIX>_READONLY: a file the program writes or creates is a memory file
 * for the rest of the run, found again by its host path. AH=4Eh/4Fh do not
 * see these. */
#define MAX_OVERLAY 64
static struct { char path[1024]; int fd; } overlay[MAX_OVERLAY];   /* fd -1: deleted */
static int noverlay;

static int overlay_find(const char *path)
{
    for (int i = 0; i < noverlay; i++)
        if (!strcmp(overlay[i].path, path))
            return i;
    return -1;
}

static int overlay_add(const char *path)
{
    int i = overlay_find(path);
    if (i < 0) {
        if (noverlay == MAX_OVERLAY)
            return -1;
        i = noverlay++;
        snprintf(overlay[i].path, sizeof overlay[i].path, "%s", path);
        overlay[i].fd = -1;
    }
    return i;
}

/* open(2) for the program: `create` is AH=3Ch/5Bh, `excl` AH=5Bh. */
static int open_file(const char *path, int mode, int create, int excl)
{
    if (!read_only)
        return create ? open(path, O_RDWR | O_CREAT | O_TRUNC | (excl ? O_EXCL : 0), 0644) : open(path, mode);
    int i = overlay_find(path);
    if (i < 0 && !create && mode == O_RDONLY)
        return open(path, O_RDONLY);
    int there = i >= 0 ? overlay[i].fd >= 0 : access(path, F_OK) == 0;
    if (create ? excl && there : !there) {
        errno = create ? EEXIST : ENOENT;
        return -1;
    }
    if (i < 0 || overlay[i].fd < 0) {
        i = overlay_add(path);
        if (i < 0 || (overlay[i].fd = memfd_create("overlay", 0)) < 0)
            return -1;
        int src = create ? -1 : open(path, O_RDONLY);
        char buf[65536];
        ssize_t n;
        while (src >= 0 && (n = read(src, buf, sizeof buf)) > 0)
            if (write(overlay[i].fd, buf, (size_t)n) != n)
                break;
        if (src >= 0)
            close(src);
    }
    if (create && ftruncate(overlay[i].fd, 0) != 0)
        return -1;
    /* A second description: each handle keeps its own position. */
    char link[64];
    snprintf(link, sizeof link, "/proc/self/fd/%d", overlay[i].fd);
    return open(link, O_RDWR);
}

static int delete_file(const char *path)
{
    if (!read_only)
        return unlink(path);
    int i = overlay_find(path);
    if (i >= 0 ? overlay[i].fd < 0 : access(path, F_OK) != 0)
        return -1;
    i = overlay_add(path);
    if (i < 0)
        return -1;
    if (overlay[i].fd >= 0)
        close(overlay[i].fd);
    overlay[i].fd = -1;
    return 0;
}

#define OPEN_NAMES 64
static char open_names[OPEN_NAMES][80];
static uint32_t opens;

/* Written on the guest thread and read on the main one: the count moves
 * after the name is in place. */
static void record_open(const char *name)
{
    snprintf(open_names[opens % OPEN_NAMES], sizeof open_names[0], "%.79s", name);
    __atomic_store_n(&opens, opens + 1, __ATOMIC_RELEASE);
}

uint32_t dos_open_count(void) { return __atomic_load_n(&opens, __ATOMIC_ACQUIRE); }

const char *dos_open_name(uint32_t n)
{
    uint32_t count = dos_open_count();
    if (n < 1 || n > count || count - n >= OPEN_NAMES)
        return NULL;
    return open_names[(n - 1) % OPEN_NAMES];
}

void dos_int21(void)
{
    uint8_t ah = AH, al = AL;
    g_dos_counts[ah]++;
    CF_CLR();
    uint32_t ds_base = cpu_desc_base(R.ds);
    switch (ah) {
    case 0x4B:                   /* EXEC: there is no second program; file not found */
        unhandled(1, "INT 21h AH=4Bh EXEC '%s' refused", guest_str(ds_base + R.edx));
        dos_fail(2);
        return;
    case 0x4D:                   /* the child's return code */
        R.eax = 0;
        return;
    case 0x25:                   /* set vector: the protected-mode one */
        dpmi_set_pm_vector(al, R.ds, R.edx);
        return;
    case 0x35: {                 /* get vector */
        vector_t v = io_pm_vector(al);
        R.es = v.sel;
        R.ebx = v.eip;
        return;
    }
    case 0x30:                   /* version */
        R.eax = 0x0005;          /* DOS 5.0; the high word must be clear */
        R.ebx = 0;
        return;
    case 0xED:                   /* a DOS/4G private; AL=0 takes the plain path */
        R.eax = 0;
        return;
    case 0xFF:
        if (AX == 0xFF00) {      /* DOS/4G identification: AL != 0 */
            R.eax = 1;
            return;
        }
        break;
    case 0x2A: {                 /* date */
        time_t t = time(NULL);
        struct tm *tm = localtime(&t);
        SET_CX(tm->tm_year + 1900);
        SET_DX((tm->tm_mon + 1) << 8 | tm->tm_mday);
        SET_AL(tm->tm_wday);
        return;
    }
    case 0x2C: {                 /* time */
        struct timespec ts;
        clock_gettime(CLOCK_REALTIME, &ts);
        struct tm *tm = localtime(&ts.tv_sec);
        SET_CX(tm->tm_hour << 8 | tm->tm_min);
        SET_DX(tm->tm_sec << 8 | (int)(ts.tv_nsec / 10000000));
        return;
    }
    case 0x48: {                 /* allocate: AX = a selector */
        uint32_t want = R.ebx & 0xFFFF;
        uint32_t seg = dos_alloc_paras(want);
        if (!seg) {
            R.ebx = dos_largest_paras();
            dos_fail(8);
            fop("ALLOC %#x paragraphs REFUSED", want);
            return;
        }
        uint16_t sel = dpmi_dos_block_sel((uint16_t)seg, want);
        SET_AX(sel);
        fop("ALLOC %#x paragraphs -> seg %04x sel %04x", want, seg, sel);
        return;
    }
    case 0x49: case 0x4A: {      /* free, resize: ES = the block's selector */
        if (R.es == SEL_DATA || R.es == SEL_CODE || R.es == R.ds) {
            /* The program resizing its own block at start-up: nothing to do. */
            return;
        }
        uint32_t seg = cpu_desc_base(R.es) >> 4;
        if (ah == 0x49) {
            int ok = dos_free_paras(seg);
            fop("FREE seg %04x -> %s", seg, ok ? "ok" : "NOT A BLOCK");
            if (!ok) dos_fail(9);
        } else {
            uint32_t largest;
            if (!dos_resize_paras(seg, R.ebx & 0xFFFF, &largest)) {
                R.ebx = largest;
                dos_fail(8);
            } else {
                dpmi_dos_block_sel((uint16_t)seg, R.ebx & 0xFFFF);
            }
        }
        return;
    }
    case 0x4C:                   /* exit */
        fop("program exited with code %u", al);
        g_finished = 1;
        cpu_stop();
        return;
    case 0x3C: case 0x3D: case 0x5B: {   /* create, open, create new */
        const char *name = guest_str(ds_base + R.edx);
        char path[1024];
        host_path(name, path, sizeof path);
        if (on_cd(name) && (ah != 0x3D || (al & 3))) { dos_fail(5); return; }
        int fd;
        if (ah == 0x3D) {
            int mode = (al & 3) == 0 ? O_RDONLY : (al & 3) == 1 ? O_WRONLY : O_RDWR;
            fd = open_file(path, mode, 0, 0);
        } else {
            fd = open_file(path, O_RDWR, 1, ah == 0x5B);
        }
        if (fd < 0) {
            int exists = errno == EEXIST;
            fop("%s '%s' -> %s", ah == 0x3D ? "OPEN" : "CREATE", name, exists ? "EXISTS" : "NOT FOUND");
            dos_fail(exists ? 0x50 : 2);
            return;
        }
        int h = new_handle(fd, name);
        if (h < 0) { dos_fail(4); return; }
        record_open(name);
        struct stat st;
        fstat(fd, &st);
        if (g_verbose)
            fop("%s '%s' -> handle %d (%lld bytes)", ah == 0x3D ? "OPEN" : "CREATE", name, h, (long long)st.st_size);
        SET_AX(h);
        return;
    }
    case 0x3E: {                 /* close */
        uint32_t h = R.ebx & 0xFFFF;
        if (h < 5 || h >= MAX_HANDLES || !fds[h]) { fop("CLOSE handle %u -> NOT OPEN", h); dos_fail(6); return; }
        if (g_verbose) fop("CLOSE handle %u '%s'", h, names[h]);
        close(fds[h]);
        fds[h] = 0;
        return;
    }
    case 0x3F: {                 /* read: ECX bytes to DS:EDX */
        uint32_t h = R.ebx & 0xFFFF, n = R.ecx;
        if (h >= MAX_HANDLES || (h >= 5 && !fds[h])) { fop("READ handle %u -> NOT OPEN", h); dos_fail(6); return; }
        if (h < 5) { R.eax = 0; return; }
        ssize_t got = read(fds[h], GP(ds_base + R.edx), n);
        if (got < 0) { dos_fail(5); return; }
        if (g_verbose) fop("READ handle %u '%s' %u bytes -> %ld into %#x", h, names[h], n, (long)got, ds_base + R.edx);
        R.eax = (uint32_t)got;
        return;
    }
    case 0x40: {                 /* write */
        uint32_t h = R.ebx & 0xFFFF, n = R.ecx;
        if (h < 5) { con_write(GP(ds_base + R.edx), n); R.eax = n; return; }
        if (h >= MAX_HANDLES || !fds[h]) { dos_fail(6); return; }
        ssize_t put = write(fds[h], GP(ds_base + R.edx), n);
        if (put < 0) { dos_fail(5); return; }
        fop("WRITE %u bytes to '%s'%s", n, names[h], read_only ? " (kept in memory)" : "");
        R.eax = (uint32_t)put;
        return;
    }
    case 0x41: {                 /* delete */
        const char *name = guest_str(ds_base + R.edx);
        char path[1024];
        host_path(name, path, sizeof path);
        if (on_cd(name)) { dos_fail(5); return; }
        if (delete_file(path) != 0) { fop("DELETE '%s' -> not found", name); dos_fail(2); return; }
        fop("DELETE '%s'%s", name, read_only ? " (in memory)" : "");
        return;
    }
    case 0x42: {                 /* seek: CX:DX, 16-bit halves */
        uint32_t h = R.ebx & 0xFFFF;
        if (h >= MAX_HANDLES || !fds[h]) { dos_fail(6); return; }
        int32_t off = (int32_t)((R.ecx & 0xFFFF) << 16 | (R.edx & 0xFFFF));
        off_t r = lseek(fds[h], off, al == 0 ? SEEK_SET : al == 1 ? SEEK_CUR : SEEK_END);
        if (r < 0) { dos_fail(1); return; }
        R.eax = (uint32_t)r & 0xFFFF;
        R.edx = (uint32_t)r >> 16;
        return;
    }
    case 0x44: {                 /* IOCTL: device information */
        if (al == 0) {
            uint32_t h = R.ebx & 0xFFFF;
            SET_DX(h < 5 ? 0x80D3 : 0x0000);
            SET_AX(DX);
            return;
        }
        break;
    }
    case 0x39: {                 /* make directory */
        const char *name = guest_str(ds_base + R.edx);
        char path[1024];
        host_path(name, path, sizeof path);
        if (read_only) { fop("MKDIR '%s' not made", name); return; }
        if (mkdir(path, 0755) != 0 && errno != EEXIST) { dos_fail(3); return; }
        return;
    }
    case 0x01: case 0x0B: case 0x06: case 0x07: case 0x08:   /* console input: none */
        SET_AL(0);
        return;
    case 0x19: SET_AL(2); return;            /* current drive: C: */
    case 0x1A: dta = ds_base + R.edx; return;    /* set the disk transfer area */
    case 0x4E: {                 /* find first */
        const char *name = guest_str(ds_base + R.edx);
        if (!dta || !find_first(name, R.ecx & 0xFF))
            dos_fail(0x12);
        else
            SET_AX(0);
        return;
    }
    case 0x4F:                   /* find next */
        if (!dta || !find_next())
            dos_fail(0x12);
        else
            SET_AX(0);
        return;
    case 0x33: case 0x38: return;            /* break flag, country: unchanged */
    case 0x47:                   /* current directory: the root */
        strcpy(GP(ds_base + R.esi), "");
        return;
    case 0x62: SET_BX(SEL_PSP); return;      /* PSP: a selector */
    }
    unhandled(1, "INT 21h AH=%02xh AX=%04x", ah, AX);
    dos_fail(1);
}
