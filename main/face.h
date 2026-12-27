#pragma once

#include <stdbool.h>
#include <time.h>
#include "lvgl.h"
#include "battery.h"
#include "wifi_time.h"

/*
 * Watch faces. All are compiled in; one is current, picked on the SETTINGS page or by
 * holding a finger on the face:
 *   face_flip.c    - vintage flip clock with radium-glow numerals (default)
 *   face_segment.c - slanted seven-segment digits: glowing, or dark on a coloured backlight
 *   face_decimal.c - analog decimal (10-hour) dial, with normal time in digits
 *   face_24h.c     - analog 24-hour dial shaded with today's daylight and twilight
 *   face_nixie.c   - glowing Nixie digits, a new colour each minute
 *   face_wander.c  - wandering hours: the hour travels along a minute scale
 *   face_lazy.c    - the time in rough words, with a remark
 *   face_edge.c    - seconds along the edge of the glass, large digits inside
 * Each face lives on its own LVGL screen, created the first time it's selected and then kept.
 * All functions must run with the LVGL lock held (e.g. from an lv_timer).
 * Updates only touch the screen when something actually changed.
 */
typedef enum { FACE_FLIP, FACE_SEGMENT, FACE_DECIMAL, FACE_24H, FACE_NIXIE, FACE_WANDER, FACE_LAZY, FACE_EDGE, FACE_BACKLIGHT, FACE_COUNT } face_id_t; /* stored in NVS: append only */

/* What a face implements. All members are required. */
typedef struct {
    const char *name; /* shown on the SETTINGS page */
    void (*create)(lv_obj_t *scr);
    void (*set_time)(const struct tm *tm, int ms, bool blink);
    void (*set_battery)(const battery_info_t *b, bool blink);
    void (*set_sync)(wifi_time_state_t state, bool blink);
    void (*show_low_battery)(void);
    void (*skip_animation)(void);
} face_ops_t;

extern const face_ops_t face_flip, face_segment, face_decimal, face_24h, face_nixie, face_wander, face_lazy, face_edge, face_backlight;

/* Make a face current and return its screen (not loaded). Out-of-range ids give the default. */
lv_obj_t *face_select(int id);
const char *face_name(int id);

/* The rest act on the current face. */

/* ms: milliseconds within the second. blink: 1 Hz phase (used by faces that blink a colon). */
void face_set_time(const struct tm *tm, int ms, bool blink);

/* blink: shared blink phase, used for low battery. */
void face_set_battery(const battery_info_t *b, bool blink);

/* blink: shared blink phase, used while syncing. */
void face_set_sync(wifi_time_state_t state, bool blink);

/* Show critical battery, about to power off. */
void face_show_low_battery(void);

/* Next face_set_time() jumps straight to the time without animating (e.g. on screen wake). */
void face_skip_animation(void);
