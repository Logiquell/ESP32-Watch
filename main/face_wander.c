/*
 * Wandering hours face, after the 17th-century night clocks.
 *
 * Three discs sit 120 degrees apart on a wheel that turns once in three hours. The lit disc
 * carries the current hour along a minute scale (0-60, also 120 degrees) at the top; when it
 * leaves at 60, the next hour arrives at 0. Away from the scale the discs dim, and they are
 * dark at the bottom, where a disc changes its number.
 */
#include "face.h"

#include <stdlib.h>
#include "dial.h"

#define R_TICK     196     /* outer end of the minute marks */
#define R_MINUTES  214     /* minute numerals, outside the marks */
#define R_DISC     112     /* centre of the discs */
#define DISC_R     45
#define POINTER_R  190     /* the pointer on the lit disc reaches into the minute marks */
#define HUB_R      8

#define HALF_SCALE 600     /* the scale runs from -60 to +60 degrees; angles in tenths */
#define DISC_STEP  1200    /* between discs */

#define COL_LIT    0xF2DDA0 /* candlelight */
#define COL_SPOKE  0x2E2919
#define COL_MARK   0xCDB878
#define COL_DIM    0x6B6040

enum { NOW, NEXT, LAST, DISCS };

static int s_angle;        /* of the lit disc */
static int s_hour = -1;    /* -1 = not set yet */
static lv_obj_t *s_wheel, *s_num[DISCS];
static dial_text_t s_text;

/* Angle of a disc, -1800 to 1800. The next hour is behind the lit disc, the last one ahead. */
static int disc_angle(int i)
{
    return i == NEXT ? s_angle - DISC_STEP : i == LAST ? s_angle + DISC_STEP : s_angle;
}

/* Brightness 0-255: full on the scale, a quick drop beyond it, then down to dark at the bottom. */
static int disc_level(int angle)
{
    int a = abs(angle);
    if (a <= HALF_SCALE) {
        return 255;
    }
    if (a <= 750) {
        return 255 - (a - HALF_SCALE) * 185 / 150;
    }
    return LV_MAX(0, 70 * (1800 - a) / 1050);
}

static uint32_t scale_color(uint32_t c, int level)
{
    uint32_t r = ((c >> 16) & 0xFF) * level / 255, g = ((c >> 8) & 0xFF) * level / 255, b = (c & 0xFF) * level / 255;
    return r << 16 | g << 8 | b;
}

static void draw_scale(lv_event_t *e)
{
    lv_layer_t *layer = lv_event_get_layer(e);
    lv_point_t o = dial_origin(lv_event_get_target_obj(e));
    for (int m = 0; m <= 60; m++) {
        bool quarter = m % 15 == 0, five = m % 5 == 0;
        int a = m * 20 - HALF_SCALE;
        dial_draw_line(layer, o, dial_polar(R_TICK, a), dial_polar(R_TICK - (quarter ? 18 : five ? 13 : 7), a),
                       quarter ? 4 : five ? 3 : 2, quarter ? COL_LIT : five ? COL_MARK : COL_DIM);
    }
}

static void draw_wheel(lv_event_t *e)
{
    if (s_hour < 0) {
        return;
    }
    lv_layer_t *layer = lv_event_get_layer(e);
    lv_point_t o = dial_origin(lv_event_get_target_obj(e));
    const lv_point_t centre = {DIAL_CX, DIAL_CY};
    for (int i = 0; i < DISCS; i++) {
        dial_draw_line(layer, o, centre, dial_polar(R_DISC, disc_angle(i)), 4, COL_SPOKE);
    }
    dial_draw_line(layer, o, dial_polar(R_DISC, s_angle), dial_polar(POINTER_R, s_angle), 5, DIAL_COL_AMBER);
    for (int i = 0; i < DISCS; i++) {
        lv_point_t p = dial_polar(R_DISC, disc_angle(i));
        lv_point_t at = {o.x + p.x - DIAL_CX, o.y + p.y - DIAL_CY};
        dial_draw_disc(layer, at, DISC_R + 2, COL_SPOKE); /* rim, so a dark disc is still visible */
        dial_draw_disc(layer, at, DISC_R, scale_color(COL_LIT, disc_level(disc_angle(i))));
    }
    dial_draw_disc(layer, o, HUB_R, COL_MARK);
}

/* Redraw everything a disc covers, with its spoke and pointer. */
static void invalidate_disc(int i)
{
    lv_point_t p = dial_polar(R_DISC, disc_angle(i));
    const lv_point_t centre = {DIAL_CX, DIAL_CY};
    lv_area_t a[] = {
        {p.x - DISC_R - 3, p.y - DISC_R - 3, p.x + DISC_R + 3, p.y + DISC_R + 3},
        dial_line_area(centre, p, 4),
        dial_line_area(p, dial_polar(POINTER_R, disc_angle(i)), 5),
    };
    lv_point_t o = dial_origin(s_wheel);
    for (size_t n = 0; n < sizeof(a) / sizeof(a[0]); n++) {
        lv_area_move(&a[n], o.x, o.y);
        lv_obj_invalidate_area(s_wheel, &a[n]);
    }
}

static void create(lv_obj_t *scr)
{
    dial_screen_init(scr);
    dial_layer(scr, draw_scale);
    lv_font_t *small = dial_font(24), *big = dial_font(60);
    for (int m = 0; m <= 60; m += 15) {
        lv_obj_t *l = dial_label(scr, small, COL_MARK);
        lv_label_set_text_fmt(l, "%d", m);
        lv_point_t p = dial_polar(R_MINUTES, m * 20 - HALF_SCALE);
        lv_obj_align(l, LV_ALIGN_CENTER, p.x - DIAL_CX, p.y - DIAL_CY);
    }
    s_wheel = dial_layer(scr, draw_wheel);
    for (int i = 0; i < DISCS; i++) {
        s_num[i] = dial_label(scr, big, 0x000000);
    }
    dial_text_create(&s_text, scr);
    lv_obj_set_style_text_color(s_text.date, lv_color_hex(COL_MARK), 0);
    lv_obj_set_style_text_color(s_text.batt, lv_color_hex(COL_MARK), 0);
    lv_obj_add_flag(s_text.time, LV_OBJ_FLAG_HIDDEN); /* this face shows the time its own way */
}

static void set_time(const struct tm *tm, int ms, bool blink)
{
    (void)ms;
    (void)blink;
    dial_text_time(&s_text, tm);

    int angle = (tm->tm_min * 60 + LV_MIN(tm->tm_sec, 59)) / 3 - HALF_SCALE; /* 2 degrees per minute */
    if (angle == s_angle && tm->tm_hour == s_hour) {
        return;
    }
    if (s_hour >= 0) {
        for (int i = 0; i < DISCS; i++) {
            invalidate_disc(i); /* where it was */
        }
    }
    s_angle = angle;
    s_hour = tm->tm_hour;
    const int hours[DISCS] = {[NOW] = s_hour, [NEXT] = (s_hour + 1) % 24, [LAST] = (s_hour + 23) % 24};
    for (int i = 0; i < DISCS; i++) {
        invalidate_disc(i); /* where it is now */
        lv_label_set_text_fmt(s_num[i], "%d", hours[i]);
        lv_point_t p = dial_polar(R_DISC, disc_angle(i));
        lv_obj_align(s_num[i], LV_ALIGN_CENTER, p.x - DIAL_CX, p.y - DIAL_CY);
    }
}

static void set_battery(const battery_info_t *b, bool blink) { dial_text_battery(&s_text, b, blink); }

static void set_sync(wifi_time_state_t state, bool blink)
{
    (void)state; /* shown on the STATUS page instead */
    (void)blink;
}

static void show_low_battery(void) { dial_text_low_battery(&s_text); }

static void skip_animation(void) {} /* the wheel always shows the current time */

const face_ops_t face_wander = {
    .name = "Wander",
    .create = create,
    .set_time = set_time,
    .set_battery = set_battery,
    .set_sync = set_sync,
    .show_low_battery = show_low_battery,
    .skip_animation = skip_animation,
};
