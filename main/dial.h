#pragma once

#include <stdbool.h>
#include <time.h>
#include "lvgl.h"
#include "battery.h"

/*
 * Drawing helpers shared by the analog faces. The dial is centred on the 410 x 502 screen;
 * text sits above and below it. Angles are tenths of a degree, clockwise from the top.
 */
#define DIAL_CX 205
#define DIAL_CY 251

#define DIAL_COL_RADIUM   0xD8F8BC /* hands, numerals: same paint as the flip face */
#define DIAL_COL_TICK     0x9CC985
#define DIAL_COL_TICK_DIM 0x4F6B47
#define DIAL_COL_AMBER    0xFF9A3C

/* Point at radius r (negative = opposite side) and an angle on the dial. */
lv_point_t dial_polar(int r, int angle);
/* Area covered by a line, including round ends and antialiasing. */
lv_area_t dial_line_area(lv_point_t a, lv_point_t b, int width);
/* Screen position of an object's top-left corner: not 0,0 while a page slides in or out. */
lv_point_t dial_origin(const lv_obj_t *obj);

/* Drawing, for LV_EVENT_DRAW_MAIN callbacks. o: dial_origin() of the object being drawn. */
void dial_draw_line(lv_layer_t *layer, lv_point_t o, lv_point_t a, lv_point_t b, int width, uint32_t color);
void dial_draw_disc(lv_layer_t *layer, lv_point_t o, int radius, uint32_t color);

/* The three text fields every analog face has. */
typedef struct {
    lv_obj_t *time, *date, *batt;
} dial_text_t;

void dial_screen_init(lv_obj_t *scr);
/* Full-screen transparent object that is drawn by a callback. */
lv_obj_t *dial_layer(lv_obj_t *scr, lv_event_cb_t draw);
/* Ubuntu Medium in a size; each size is created once and shared, with its glyph cache. */
lv_font_t *dial_font(int size);
lv_obj_t *dial_label(lv_obj_t *parent, const lv_font_t *font, uint32_t color);
void dial_text_create(dial_text_t *t, lv_obj_t *scr);
void dial_text_time(dial_text_t *t, const struct tm *tm);
void dial_text_battery(dial_text_t *t, const battery_info_t *b, bool blink);
void dial_text_low_battery(dial_text_t *t);
