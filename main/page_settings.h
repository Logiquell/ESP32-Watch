#pragma once

#include "lvgl.h"
#include "settings.h"

/* Settings page: brightness, screen timeout, watch face and raise-to-wake. Builds its content on scr.
   initial: the values loaded at boot (already applied to the screen module). */
void page_settings_create(lv_obj_t *scr, const settings_t *initial);

/* Switch to the next watch face and save the choice. Returns its name. */
const char *page_settings_next_face(void);
