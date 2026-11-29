/* SPDX-License-Identifier: GPL-2.0-or-later */
/*
 * Load a DOS/4GW LE executable into this process: what DOS/4GW did with the
 * file. The loader of dos_emulator.le.LE, in C; the two must agree.
 */
#define _GNU_SOURCE
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/mman.h>

#include "guest.h"
#include "le.h"
#include "game.h"

static uint32_t rd32(const uint8_t *p) { return p[0] | p[1] << 8 | p[2] << 16 | (uint32_t)p[3] << 24; }
static uint32_t rd16(const uint8_t *p) { return p[0] | p[1] << 8; }

static void *map_fixed(uint32_t at, uint32_t size, int exec)
{
    void *p = mmap((void *)(uintptr_t)at, size,
                   PROT_READ | PROT_WRITE | (exec ? PROT_EXEC : 0),
                   MAP_PRIVATE | MAP_ANONYMOUS | MAP_FIXED_NOREPLACE, -1, 0);
    if (p == MAP_FAILED || p != (void *)(uintptr_t)at)
        die("cannot map guest memory at %#x (%u bytes)", at, size);
    return p;
}

static const uint8_t *page_bytes(const le_t *le, uint32_t page_no, uint32_t *size)
{
    uint32_t off = rd32(le->file + le->le + 0x80) + (page_no - 1) * le->page_size;
    *size = (page_no == le->pages && le->last_page_bytes) ? le->last_page_bytes : le->page_size;
    if (off + *size > le->file_size)
        die("page %u past the end of the file", page_no);
    return le->file + off;
}

void le_load(le_t *le, const char *path)
{
    FILE *f = fopen(path, "rb");
    if (!f)
        die("cannot open %s", path);
    fseek(f, 0, SEEK_END);
    le->file_size = (uint32_t)ftell(f);
    fseek(f, 0, SEEK_SET);
    le->file = malloc(le->file_size);
    if (fread(le->file, 1, le->file_size, f) != le->file_size)
        die("short read of %s", path);
    fclose(f);
    if (le->file[0] != 'M' || le->file[1] != 'Z')
        die("%s is not an MZ executable", path);
    le->le = rd32(le->file + 0x3C);
    if (memcmp(le->file + le->le, "LE\0\0", 4) != 0)
        die("%s: no LE header at %#x", path, le->le);
    const uint8_t *h = le->file + le->le;
    le->pages = rd32(h + 0x14);
    le->eip_obj = rd32(h + 0x18);
    le->eip = rd32(h + 0x1C);
    le->esp_obj = rd32(h + 0x20);
    le->esp = rd32(h + 0x24);
    le->page_size = rd32(h + 0x28);
    le->last_page_bytes = rd32(h + 0x2C);
    le->obj_count = rd32(h + 0x44);
    if (le->obj_count > 8)
        die("too many objects");
    const uint8_t *ot = h + rd32(h + 0x40);
    uint32_t top = 0;
    for (uint32_t i = 0; i < le->obj_count; i++) {
        le_object_t *o = &le->obj[i];
        o->vsize = rd32(ot + i * 24);
        o->base = rd32(ot + i * 24 + 4);
        o->flags = rd32(ot + i * 24 + 8);
        o->page_index = rd32(ot + i * 24 + 12);
        o->page_count = rd32(ot + i * 24 + 16);
        uint32_t at = o->base + game.load_delta;
        uint32_t size = (o->vsize + 0xFFF) & ~0xFFFu;
        if (at < LOW_END)
            die("object %u at %#x is below %#x: load_delta is too small", i + 1, at, LOW_END);
        map_fixed(at, size, (o->flags & 4) != 0);
        /* Every object writable and executable: a program may patch its own
         * code, and the native backend patches it too. */
        mprotect(GP(at), size, PROT_READ | PROT_WRITE | PROT_EXEC);
        for (uint32_t k = 0; k < o->page_count; k++) {
            uint32_t n;
            const uint8_t *b = page_bytes(le, o->page_index + k, &n);
            memcpy(GP(at + k * le->page_size), b, n);
        }
        if (at + size > top)
            top = at + size;
    }
    le->image_end = top;

    /* Fixups: per page, records of source type, flags, source offset(s),
     * target object, target offset. Only internal 32-bit offsets here. */
    const uint8_t *fpt = h + rd32(h + 0x68);
    const uint8_t *frt = h + rd32(h + 0x6C);
    uint32_t count = 0;
    for (uint32_t p = 0; p < le->pages; p++) {
        /* Which object and page-in-object this page is. */
        const le_object_t *owner = NULL;
        uint32_t k = 0;
        for (uint32_t i = 0; i < le->obj_count; i++) {
            const le_object_t *o = &le->obj[i];
            if (p + 1 >= o->page_index && p + 1 < o->page_index + o->page_count) {
                owner = o;
                k = p + 1 - o->page_index;
            }
        }
        const uint8_t *r = frt + rd32(fpt + p * 4), *end = frt + rd32(fpt + (p + 1) * 4);
        while (r < end) {
            uint8_t src = r[0], flags = r[1];
            r += 2;
            uint8_t stype = src & 0x0F;
            int list = (src & 0x20) != 0;
            uint32_t nsrc = 1;
            int16_t soff = 0;
            if (list) {
                nsrc = *r++;
            } else {
                soff = (int16_t)rd16(r);
                r += 2;
            }
            if ((flags & 3) != 0)
                die("fixup target type %u not handled", flags & 3);
            uint32_t objn = (flags & 0x40) ? rd16(r) : *r;
            r += (flags & 0x40) ? 2 : 1;
            uint32_t toff = 0;
            if (stype != 2) {
                toff = (flags & 0x10) ? rd32(r) : rd16(r);
                r += (flags & 0x10) ? 4 : 2;
            }
            uint32_t target = le->obj[objn - 1].base + game.load_delta + toff;
            for (uint32_t j = 0; j < nsrc; j++) {
                int32_t s = list ? (int16_t)rd16(r + j * 2) : soff;
                if (!owner)
                    die("fixup on a page no object owns");
                uint32_t at = owner->base + game.load_delta + k * le->page_size + (uint32_t)s;
                if (stype == 7)
                    G32(at) = target;
                else if (stype == 5)
                    G16(at) = (uint16_t)target;
                else
                    die("fixup source type %u not handled", stype);
                count++;
            }
            if (list)
                r += nsrc * 2;
        }
    }
    le->entry = le->obj[le->eip_obj - 1].base + game.load_delta + le->eip;
    le->stack_top = le->obj[le->esp_obj - 1].base + game.load_delta + le->esp;
    note("loaded %s: %u objects, %u fixups, entry %#x, stack %#x, image end %#x",
         path, le->obj_count, count, le->entry, le->stack_top, le->image_end);

    /* Conventional memory with the VGA aperture, and extended memory above
     * the image. */
    map_fixed(LOW_BASE, LOW_END - LOW_BASE, 1);
    map_fixed(le->image_end, game.ext_bytes, 0);
}
