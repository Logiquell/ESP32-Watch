#pragma once

#include "lvgl.h"
#include "settings.h"

/*
 * Page navigation: the watch face plus extra full-screen pages, switched by swiping
 * left / right. Page order: [watch face] [status] [settings]
 * Holding a finger on the watch face switches to the next face.
 * The screen always comes back on showing the watch face.
 * All functions run with the LVGL lock held (e.g. from an LVGL timer or event).
 */

/* Call once, after loading the watch face's screen: adopts it as the watch-face page.
   settings: values loaded at boot, shown on the settings page. */
void pages_init(const settings_t *settings);

/* Jump straight to the watch face, no animation (used right before the screen wakes). */
void pages_show_face(void);

/* Use another screen (from face_select()) as the watch-face page. */
void pages_set_face(lv_obj_t *scr);
