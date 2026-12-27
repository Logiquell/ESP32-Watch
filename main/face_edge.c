/*
 * Edge watch face: the seconds run along the edge of the glass, with the time in large digits
 * inside. A mark lights up every second and an orange dot leads; the track empties at the full
 * minute. Only the marks and dots that change are redrawn.
 */
#include "face.h"

#include <ctype.h>

#include "dial.h"
#include "screen_shape.h"

#define COL_MARK_OFF 0x2C3C28
#define MARK_OUT     6   /* px in from the glass */
#define MARK_IN      18
#define MARK_IN_5    28  /* every fifth mark is longer */
#define DOT_INSET    12
#define DOT_R        9
#define DIGITS_PX    170

static struct {
    lv_point_t out, in, dot;
} s_mark[60];

static lv_obj_t *s_track, *s_hour, *s_min, *s_date;
static dial_text_t s_text;                      /* only the battery is used */
static int s_sec, s_shown_hour = -1, s_shown_min = -1, s_shown_day = -1;

static lv_point_t edge_point(int sec, int inset)
{
    float x, y;
    screen_edge_point(sec / 60.0f, inset, &x, &y);
    return (lv_point_t){lroundf(x), lroundf(y)};
}

static int mark_width(int i)
{
    return i % 5 == 0 ? 6 : 4;
}

static void draw(lv_event_t *e)
{
    lv_layer_t *layer = lv_event_get_layer(e);
    lv_point_t o = dial_origin(lv_event_get_target_obj(e));
    for (int i = 0; i < 60; i++) {
        bool five = i % 5 == 0;
        uint32_t color = i <= s_sec ? (five ? DIAL_COL_AMBER : DIAL_COL_RADIUM)
                                    : (five ? DIAL_COL_TICK_DIM : COL_MARK_OFF);
        dial_draw_line(layer, o, s_mark[i].out, s_mark[i].in, mark_width(i), color);
    }
    o.x += s_mark[s_sec].dot.x - DIAL_CX; /* dial_draw_disc() draws around the centre of the dial */
    o.y += s_mark[s_sec].dot.y - DIAL_CY;
    dial_draw_disc(layer, o, DOT_R, DIAL_COL_AMBER);
}

/* Redraw one second's mark and dot. */
static void invalidate_mark(int i)
{
    lv_point_t o = dial_origin(s_track), p = s_mark[i].dot;
    lv_area_t line = dial_line_area(s_mark[i].out, s_mark[i].in, mark_width(i));
    lv_area_t dot = {p.x - DOT_R - 1, p.y - DOT_R - 1, p.x + DOT_R + 1, p.y + DOT_R + 1};
    lv_area_move(&line, o.x, o.y);
    lv_area_move(&dot, o.x, o.y);
    lv_obj_invalidate_area(s_track, &line);
    lv_obj_invalidate_area(s_track, &dot);
}

static lv_obj_t *text(lv_obj_t *scr, int size, uint32_t color, int y)
{
    lv_obj_t *l = dial_label(scr, dial_font(size), color);
    lv_obj_align(l, LV_ALIGN_CENTER, 0, y - SCREEN_H / 2);
    return l;
}

static void create(lv_obj_t *scr)
{
    dial_screen_init(scr);
    for (int i = 0; i < 60; i++) {
        s_mark[i].out = edge_point(i, MARK_OUT);
        s_mark[i].in = edge_point(i, i % 5 == 0 ? MARK_IN_5 : MARK_IN);
        s_mark[i].dot = edge_point(i, DOT_INSET);
    }
    s_track = dial_layer(scr, draw);
    s_hour = text(scr, DIGITS_PX, DIAL_COL_RADIUM, 170);
    s_min = text(scr, DIGITS_PX, DIAL_COL_TICK, 318);
    s_date = text(scr, 28, DIAL_COL_TICK, 72);
    s_text.batt = text(scr, 28, DIAL_COL_TICK, 430);
}

static void set_time(const struct tm *tm, int ms, bool blink)
{
    (void)ms;
    (void)blink;
    int sec = LV_CLAMP(0, tm->tm_sec, 59); /* a leap second would be 60 */
    if (sec != s_sec) {
        int old = s_sec;
        s_sec = sec;
        if (sec > old) {
            for (int i = old; i <= sec; i++) {
                invalidate_mark(i);
            }
        } else { /* a new minute, or the clock was set back */
            lv_obj_invalidate(s_track);
        }
    }
    if (tm->tm_hour != s_shown_hour) {
        s_shown_hour = tm->tm_hour;
        lv_label_set_text_fmt(s_hour, "%02d", tm->tm_hour);
    }
    if (tm->tm_min != s_shown_min) {
        s_shown_min = tm->tm_min;
        lv_label_set_text_fmt(s_min, "%02d", tm->tm_min);
    }
    if (tm->tm_yday != s_shown_day) {
        s_shown_day = tm->tm_yday;
        char txt[16];
        strftime(txt, sizeof(txt), "%a %d %b", tm);
        for (char *c = txt; *c; c++) {
            *c = (char)toupper((unsigned char)*c);
        }
        lv_label_set_text(s_date, txt);
    }
}

static void set_battery(const battery_info_t *b, bool blink)
{
    dial_text_battery(&s_text, b, blink);
}

static void set_sync(wifi_time_state_t state, bool blink)
{
    (void)state; /* shown on the STATUS page instead */
    (void)blink;
}

static void show_low_battery(void)
{
    lv_label_set_text(s_date, "LOW BATTERY");
    s_shown_day = -1; /* show the date again if the shutdown is cancelled */
}

static void skip_animation(void)
{
}

const face_ops_t face_edge = {
    .name = "Edge",
    .create = create,
    .set_time = set_time,
    .set_battery = set_battery,
    .set_sync = set_sync,
    .show_low_battery = show_low_battery,
    .skip_animation = skip_animation,
};
