/* SPDX-License-Identifier: GPL-2.0-or-later */
#ifndef LE_H
#define LE_H
#include <stdint.h>

typedef struct {
    uint32_t vsize, base, flags, page_index, page_count;
} le_object_t;

typedef struct {
    uint8_t     *file;
    uint32_t     file_size;
    uint32_t     le;                /* offset of the LE header */
    uint32_t     page_size, pages, last_page_bytes;
    uint32_t     eip_obj, eip, esp_obj, esp;
    uint32_t     obj_count;
    le_object_t  obj[8];
    uint32_t     entry, stack_top;  /* linear, after loading */
    uint32_t     image_end;         /* linear, page-rounded */
} le_t;

/* Parse the executable, map the objects at LE base + game.load_delta and the
 * rest of guest memory, apply the fixups. */
void le_load(le_t *le, const char *path);
#endif
