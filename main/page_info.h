#pragma once

#include "lvgl.h"

/* Status page: battery, power source, time sync, uptime. Builds its content on scr. */
void page_info_create(lv_obj_t *scr);

/* Re-read the values shown. Call while the page is visible. */
void page_info_refresh(void);
