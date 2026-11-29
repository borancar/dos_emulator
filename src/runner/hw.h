/* SPDX-License-Identifier: GPL-2.0-or-later */
#ifndef HW_H
#define HW_H
#include <stdint.h>

/* The PIC, the PIT, the keyboard controller, and when interrupts are due. */
void     hw_init(void);
void     hw_out(uint16_t port, uint8_t v);
uint8_t  hw_in(uint16_t port);
int      hw_owns(uint16_t port);
/* Between slices: deliver a timer tick or a scan code if one is due. */
void     hw_service(void);
/* A tick that is due now (the native backend's signal), and the keys. */
void     hw_tick(void);
void     hw_keys(void);
/* The backend is told when the PIT is reprogrammed. */
extern void (*hw_pit_changed)(uint32_t divisor);
/* From the window or a script: a key transition, XT set 1. */
void     kbd_press(uint8_t scancode, int down);

/* The mouse as INT 33h's driver keeps it. From the window: relative motion and
 * button transitions; `mouse_warp` writes the position, for scripted runs. */
void     mouse_motion(int dx, int dy);
void     mouse_button(int button, int down);
void     mouse_warp(int x, int y);
/* From INT 33h. */
void     mouse_state(int *x, int *y, int *buttons);
void     mouse_range(int vertical, int lo, int hi);
void     mouse_reset(void);

/* PIC state a driver looks at. */
extern uint8_t pic_mask, pic_isr, pic_irr;
void     pic_raise(int irq);
int      pic_may_deliver(int irq);     /* unmasked, and nothing as urgent in service */
extern uint32_t g_timer_ticks;
extern uint32_t g_pit0_div;
#endif
