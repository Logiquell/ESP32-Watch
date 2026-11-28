#pragma once

#include "lvgl.h"
#include "settings.h"

/* Settings page: brightness and screen timeout with -/+ buttons. Builds its content on scr.
   initial: the values loaded at boot (already applied to the screen module). */
void page_settings_create(lv_obj_t *scr, const settings_t *initial);
