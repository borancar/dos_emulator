/* SPDX-License-Identifier: GPL-2.0-or-later */
/* The BIOS services: INT 10h video, INT 16h keyboard, and the INT 33h mouse
 * driver. */
#include <stdio.h>
#include "guest.h"
#include "io.h"
#include "vga.h"
#include "hw.h"
#include "game.h"

void bios_int10(void)
{
    uint8_t ah = AH, al = AL;
    switch (ah) {
    case 0x00:                          /* set mode */
        vga_set_mode(al & 0x7F);
        fop("[vga] set mode %#04x", al & 0x7F);
        if ((al & 0x7F) != 0x13 && (al & 0x7F) != 0x03)
            unhandled(1, "INT 10h AH=00h mode %02xh: only 13h is composed", al & 0x7F);
        return;
    case 0x10:                          /* AX=1001h: the border colour; none here */
        if (al == 0x01) return;
        break;
    case 0x0F:                          /* current mode, 80 columns, page 0 */
        SET_AX(80 << 8 | vga.mode);
        SET_BX(0);
        return;
    case 0x1A:                          /* AX=1A00h: display combination, VGA colour */
        if (al == 0) { SET_AL(0x1A); SET_BX(0x0008); return; }
        break;
    case 0x12:                          /* BL=10h: EGA information, 256 KB colour */
        if ((R.ebx & 0xFF) == 0x10) { SET_BX(0x0003); SET_CX(0x0009); return; }
        break;
    }
    unhandled(1, "INT 10h AH=%02xh AX=%04x BX=%04x", ah, AX, BX);
}

void bios_int16(void)
{
    uint8_t ah = AH;
    switch (ah) {
    case 0x01: case 0x11:               /* keystroke waiting? Never: keys go to INT 09h */
        R.eflags |= 0x40u;
        return;
    case 0x02: SET_AL(0); return;       /* shift flags */
    }
    unhandled(1, "INT 16h AH=%02xh", ah);
}

/* Only the low words of the registers are the driver's. */
void bios_int33(void)
{
    uint16_t ax = AX;
    int x, y, buttons;
    if (!game.mouse) {
        if (ax == 0x0000) { SET_AX(0); SET_BX(0); return; }     /* reset: no driver */
        unhandled(1, "INT 33h AX=%04x with no mouse driver", ax);
        SET_AX(0);
        return;
    }
    switch (ax) {
    case 0x0000:                        /* reset: installed, three buttons */
        mouse_reset();
        SET_AX(0xFFFF);
        SET_BX(3);
        return;
    case 0x0003:                        /* position and buttons */
        mouse_state(&x, &y, &buttons);
        SET_BX(buttons);
        SET_CX(x);
        SET_DX(y);
        return;
    case 0x0004:                        /* set position */
        mouse_warp(R.ecx & 0xFFFF, R.edx & 0xFFFF);
        return;
    case 0x0007: case 0x0008:           /* horizontal, vertical range */
        fop("[mouse] %s range %u..%u", ax == 7 ? "horizontal" : "vertical", R.ecx & 0xFFFF, R.edx & 0xFFFF);
        mouse_range(ax == 8, (int16_t)(R.ecx & 0xFFFF), (int16_t)(R.edx & 0xFFFF));
        return;
    case 0x001C:                        /* driver interrupt rate: nothing to set */
        return;
    }
    unhandled(1, "INT 33h AX=%04x", ax);
}
