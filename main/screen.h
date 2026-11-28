#pragma once

#include <stdbool.h>
#include <stdint.h>

/*
 * Screen sleep / wake.
 *  - Fades the AMOLED off after CONFIG_WATCH_SCREEN_TIMEOUT_S without touch.
 *  - Wakes on touch, on the BOOT button (GPIO0), which also puts it to sleep, or on a wrist
 *    raise (raise.c, if enabled).
 * Call after bsp_display_start(), with the display lock held.
 * on_wake runs in the LVGL task right as the screen turns back on (may be NULL).
 */
void screen_init(void (*on_wake)(void));

bool screen_is_awake(void);

/* Runtime settings (start at the menuconfig defaults). Call with the LVGL lock held. */
void screen_set_brightness(int pct);      /* 5-100 %, applied at once if the screen is on */
void screen_set_timeout_s(uint32_t seconds);
int screen_brightness(void);
uint32_t screen_timeout_s(void);
