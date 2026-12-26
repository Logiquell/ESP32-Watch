/*
 * 24-hour analog face: one hand goes round once a day, midnight at the top, noon at the bottom.
 *
 * The disc in the middle shows the light at the place set in menuconfig (Reykjavik by default):
 * day, the three stages of twilight, and night, for today's date. The marks are 10 minutes
 * apart; the exact time is shown in digits above the dial.
 */
#include "face.h"

#include "dial.h"
#include "sun.h"

#define R_TICK    196      /* outer end of the tick marks */
#define R_NUMERAL 160
#define R_SKY     138
#define R_THIN    132      /* the hand is thin from here out, so numerals stay readable */
#define HAND_LEN  190
#define HAND_TAIL 26
#define HAND_W    9
#define HUB_R     9

#define COL_NIGHT 0x070A18

/* Drawn on top of each other from darkest to brightest, all centred on solar noon. */
static const struct {
    float alt;
    uint32_t color;
} SKY[] = {
    {SUN_ALT_ASTRO,    0x0D1838},
    {SUN_ALT_NAUTICAL, 0x172C60},
    {SUN_ALT_CIVIL,    0x2C5590},
    {SUN_ALT_DAY,      0x6FA8D8},
};
#define SKY_COUNT (sizeof(SKY) / sizeof(SKY[0]))

static int s_noon;                 /* solar noon, local minutes after midnight */
static int s_half[SKY_COUNT];      /* minutes either side of solar noon */
static int s_year = -1, s_yday = -1;
static int s_angle = -1;           /* tenths of a degree, -1 = not set yet */
static lv_obj_t *s_dial, *s_hand;
static dial_text_t s_text;

static void draw_dial(lv_event_t *e)
{
    lv_layer_t *layer = lv_event_get_layer(e);
    lv_point_t o = dial_origin(lv_event_get_target_obj(e));

    dial_draw_disc(layer, o, R_SKY, COL_NIGHT);
    for (size_t i = 0; i < SKY_COUNT; i++) {
        if (s_half[i] >= 718) { /* light all day */
            dial_draw_disc(layer, o, R_SKY, SKY[i].color);
        } else if (s_half[i] > 2) {
            lv_draw_arc_dsc_t d;
            lv_draw_arc_dsc_init(&d);
            d.center.x = o.x + DIAL_CX;
            d.center.y = o.y + DIAL_CY;
            d.radius = R_SKY;
            d.width = R_SKY;
            d.color = lv_color_hex(SKY[i].color);
            /* 4 minutes per degree; LVGL counts from 3 o'clock, this dial from the top. */
            d.start_angle = ((s_noon - s_half[i] + 2880 + 2) / 4 + 270) % 360;
            d.end_angle = ((s_noon + s_half[i] + 2880 + 2) / 4 + 270) % 360;
            lv_draw_arc(layer, &d);
        }
    }

    for (int i = 0; i < 144; i++) { /* every 10 minutes */
        bool hour = i % 6 == 0, half = i % 3 == 0;
        int len = hour ? 18 : half ? 12 : 6;
        dial_draw_line(layer, o, dial_polar(R_TICK, i * 25), dial_polar(R_TICK - len, i * 25), hour ? 4 : 2,
                       hour ? DIAL_COL_RADIUM : half ? DIAL_COL_TICK : DIAL_COL_TICK_DIM);
    }
}

static void draw_hand(lv_event_t *e)
{
    if (s_angle < 0) {
        return;
    }
    lv_layer_t *layer = lv_event_get_layer(e);
    lv_point_t o = dial_origin(lv_event_get_target_obj(e));
    dial_draw_line(layer, o, dial_polar(R_THIN, s_angle), dial_polar(HAND_LEN, s_angle), 3, DIAL_COL_AMBER);
    dial_draw_line(layer, o, dial_polar(-HAND_TAIL, s_angle), dial_polar(R_THIN, s_angle), HAND_W, DIAL_COL_AMBER);
    dial_draw_disc(layer, o, HUB_R, DIAL_COL_RADIUM);
}

static void invalidate_hand(void)
{
    if (s_angle < 0) {
        return;
    }
    lv_area_t a = dial_line_area(dial_polar(-HAND_TAIL, s_angle), dial_polar(HAND_LEN, s_angle), HAND_W);
    lv_point_t o = dial_origin(s_hand);
    lv_area_move(&a, o.x, o.y);
    lv_obj_invalidate_area(s_hand, &a);
}

/* Minutes that local time is ahead of UTC. */
static int utc_offset_min(const struct tm *local)
{
    struct tm l = *local, u;
    time_t t = mktime(&l);
    gmtime_r(&t, &u);
    int d = (l.tm_hour - u.tm_hour) * 60 + l.tm_min - u.tm_min;
    if (l.tm_yday != u.tm_yday) {
        bool ahead = l.tm_year != u.tm_year ? l.tm_year > u.tm_year : l.tm_yday > u.tm_yday;
        d += ahead ? 1440 : -1440;
    }
    return d;
}

/* Work out today's light; only needed when the date changes. */
static void update_sky(const struct tm *tm)
{
    if (tm->tm_year == s_year && tm->tm_yday == s_yday) {
        return;
    }
    s_year = tm->tm_year;
    s_yday = tm->tm_yday;
    sun_day_t sun = sun_day(tm->tm_year + 1900, tm->tm_yday, CONFIG_WATCH_LONGITUDE_X100 / 100.0f);
    s_noon = (int)lroundf(sun.noon_utc) + utc_offset_min(tm);
    for (size_t i = 0; i < SKY_COUNT; i++) {
        s_half[i] = (int)lroundf(sun_half_span(sun.decl, CONFIG_WATCH_LATITUDE_X100 / 100.0f, SKY[i].alt));
    }
    lv_obj_invalidate(s_dial);
}

static void create(lv_obj_t *scr)
{
    dial_screen_init(scr);
    s_dial = dial_layer(scr, draw_dial);
    lv_font_t *numerals = dial_font(24);
    for (int h = 1; h <= 24; h++) {
        lv_obj_t *l = dial_label(scr, numerals, h % 6 == 0 ? DIAL_COL_RADIUM : DIAL_COL_TICK);
        lv_label_set_text_fmt(l, "%d", h);
        lv_point_t p = dial_polar(R_NUMERAL, (h % 24) * 150);
        lv_obj_align(l, LV_ALIGN_CENTER, p.x - DIAL_CX, p.y - DIAL_CY);
    }
    dial_text_create(&s_text, scr);
    s_hand = dial_layer(scr, draw_hand);
}

static void set_time(const struct tm *tm, int ms, bool blink)
{
    (void)ms;
    (void)blink;
    update_sky(tm);
    int angle = (tm->tm_hour * 60 + tm->tm_min) * 10 / 4; /* a quarter of a degree per minute */
    if (angle != s_angle) {
        invalidate_hand(); /* where it was */
        s_angle = angle;
        invalidate_hand(); /* where it is now */
    }
    dial_text_time(&s_text, tm);
}

static void set_battery(const battery_info_t *b, bool blink) { dial_text_battery(&s_text, b, blink); }

static void set_sync(wifi_time_state_t state, bool blink)
{
    (void)state; /* shown on the STATUS page instead */
    (void)blink;
}

static void show_low_battery(void) { dial_text_low_battery(&s_text); }

static void skip_animation(void) {} /* the hand always shows the current time */

const face_ops_t face_24h = {
    .name = "24-hour",
    .create = create,
    .set_time = set_time,
    .set_battery = set_battery,
    .set_sync = set_sync,
    .show_low_battery = show_low_battery,
    .skip_animation = skip_animation,
};
