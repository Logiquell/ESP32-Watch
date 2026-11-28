#pragma once

/*
 * Page navigation: the watch face plus extra full-screen pages, switched by swiping
 * left / right. Page order: [watch face] [info] ...
 * The screen always comes back on showing the watch face.
 * All functions run with the LVGL lock held (e.g. from an LVGL timer or event).
 */

/* Call once after face_create(): adopts the active screen as the watch-face page. */
void pages_init(void);

/* Jump straight to the watch face, no animation (used right before the screen wakes). */
void pages_show_face(void);
