/*
 * 24-hour analog face: the hour hand goes round once a day, midnight at the top, noon at the
 * bottom. The thin minute hand goes round once an hour, as on a normal watch.
 *
 * The ring behind the marks belongs to the hour hand and shows today at the place set in
 * menuconfig (Reykjavik by default): day, the three stages of twilight and night, a gold sun at
 * sunrise and a red one at sunset. A pale line runs along it while the moon is up, from a bright
 * dot at moonrise to a grey one at moonset. At high latitudes, a green glow marks the hours that
 * are dark enough for northern lights; it is not a forecast. In the middle is the moon in its
 * current phase. The corners hold the date, the battery, the day length and its change since
 * yesterday.
 */
#include "face.h"

#include "esp_heap_caps.h"
#include "daylight.h"
#include "dial.h"
#include "moon.h"
#include "sun.h"

#define R_RING    203      /* daylight ring */
#define RING_W    30
#define SUN_R     8        /* sunrise and sunset markers */
#define R_MOONUP  176      /* line while the moon is up */
#define MOONUP_W  2
#define DOT_R     6        /* moonrise and moonset markers */
#define AURORA_LAT 55      /* no aurora closer to the equator than this */
#define R_TICK    198      /* outer end of the tick marks */
#define R_NUMERAL 156
#define R_MOON    124
#define MOON_PX   (2 * R_MOON + 1)
#define HOUR_LEN  118      /* ends on the moon, clear of the numerals */
#define HOUR_W    7
#define MIN_LEN   188
#define MIN_W     4
#define HAND_TAIL 24
#define OUTLINE   2        /* black edge, so the hands stand out on a full moon */
#define HUB_R     8
#define CORNER_X  40       /* texts in the corners, outside the dial and clear of the round edges */
#define CORNER_Y  35

#define COL_NIGHT 0x0A0F24
#define COL_RISE  0xFFD060
#define COL_SET   0xFF6038
#define COL_MOON  0xE4E4DA
#define COL_MOONUP 0xA8AAA4
#define COL_MSET  0x7C8490
#define COL_HAND  0xD08A48 /* softer than DIAL_COL_AMBER */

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
#define SKY_DAY   (SKY_COUNT - 1)
#define SKY_DARK  1 /* end of nautical twilight */

static int s_noon;                 /* solar noon, local minutes after midnight */
static int s_half[SKY_COUNT];      /* minutes either side of solar noon */
static moon_day_t s_moon_day;      /* when the moon is up today */
static int s_year = -1, s_yday = -1;
static int s_hour = -1, s_min = -1; /* hand angles, tenths of a degree, -1 = not set yet */
static int s_moon_hour = -1;       /* hour the moon was last worked out in */
static float s_moon = -100;        /* phase in the picture, degrees */
static lv_image_dsc_t s_moon_img;
static uint16_t *s_moon_px;
static lv_obj_t *s_dial, *s_moon_obj, *s_hands;
static dial_text_t s_text;
static lv_obj_t *s_day_length, *s_day_change;

/* Part of a ring, in local minutes after midnight. */
static void draw_ring(lv_layer_t *layer, lv_point_t o, int radius, int width, int from, int to, uint32_t color)
{
    lv_draw_arc_dsc_t d;
    lv_draw_arc_dsc_init(&d);
    d.center.x = o.x + DIAL_CX;
    d.center.y = o.y + DIAL_CY;
    d.radius = radius;
    d.width = width;
    d.color = lv_color_hex(color);
    if (to - from >= 1436) { /* all day */
        d.start_angle = 0;
        d.end_angle = 360;
    } else {
        /* 4 minutes per degree; LVGL counts from 3 o'clock, this dial from the top. */
        d.start_angle = ((from + 2880 + 2) / 4 + 270) % 360;
        d.end_angle = ((to + 2880 + 2) / 4 + 270) % 360;
    }
    lv_draw_arc(layer, &d);
}

/* Aurora along the hours when the sun is more than 12 degrees down. */
static void draw_aurora(lv_layer_t *layer, lv_point_t o)
{
    int light = s_half[SKY_DARK]; /* minutes from solar noon until it's dark */
    if (fabsf(DAYLIGHT_LAT) < AURORA_LAT || light >= 715) {
        return;
    }
    /* Overlapping strokes in three layers: a wavy curtain, brightest at the outer edge. */
    static const uint32_t COLOR[] = {0x0B2A30, 0x0E403A, 0x145A44};
    for (int layer_no = 0; layer_no < 3; layer_no++) {
        for (int m = light + 6; m < 1440 - light - 5; m += 6) { /* every 1.5 degrees */
            float a = m * 0.0131f;
            int len = 15 + lroundf(5 * sinf(3 * a) + 4 * sinf(7.3f * a + 1)); /* 6 to 24 */
            int angle = (s_noon + m + 1440) % 1440 * 10 / 4;
            dial_draw_line(layer, o, dial_polar(R_RING - 4, angle),
                           dial_polar(R_RING - 4 - len * (3 - layer_no) / 3, angle), 8, COLOR[layer_no]);
        }
    }
}

/* A dot on the ring, at local minutes after midnight. */
static void draw_dot(lv_layer_t *layer, lv_point_t o, int minute, int ring_r, int r, uint32_t color)
{
    lv_point_t p = dial_polar(ring_r, (minute + 1440) % 1440 * 10 / 4);
    o.x += p.x - DIAL_CX; /* dial_draw_disc() draws around the centre of the dial */
    o.y += p.y - DIAL_CY;
    dial_draw_disc(layer, o, r + OUTLINE, 0x000000);
    dial_draw_disc(layer, o, r, color);
}

static void draw_dial(lv_event_t *e)
{
    lv_layer_t *layer = lv_event_get_layer(e);
    lv_point_t o = dial_origin(lv_event_get_target_obj(e));

    draw_ring(layer, o, R_RING, RING_W, 0, 1440, COL_NIGHT);
    for (size_t i = 0; i < SKY_COUNT; i++) {
        if (s_half[i] > 2) {
            draw_ring(layer, o, R_RING, RING_W, s_noon - s_half[i], s_noon + s_half[i], SKY[i].color);
        }
    }
    draw_aurora(layer, o);
    for (int i = 0; i < s_moon_day.count; i++) {
        draw_ring(layer, o, R_MOONUP, MOONUP_W, s_moon_day.up[i].from, s_moon_day.up[i].to, COL_MOONUP);
    }

    for (int i = 0; i < 144; i++) { /* every 10 minutes */
        bool hour = i % 6 == 0, half = i % 3 == 0;
        int len = hour ? 18 : half ? 12 : 6;
        dial_draw_line(layer, o, dial_polar(R_TICK, i * 25), dial_polar(R_TICK - len, i * 25), hour ? 4 : 2,
                       hour ? DIAL_COL_RADIUM : half ? DIAL_COL_TICK : DIAL_COL_TICK_DIM);
    }
    if (s_half[SKY_DAY] > 2 && s_half[SKY_DAY] < 718) { /* the sun rises and sets today */
        draw_dot(layer, o, s_noon - s_half[SKY_DAY], R_RING - RING_W / 2, SUN_R, COL_RISE);
        draw_dot(layer, o, s_noon + s_half[SKY_DAY], R_RING - RING_W / 2, SUN_R, COL_SET);
    }
    for (int i = 0; i < s_moon_day.count; i++) { /* still up from yesterday or into tomorrow: no dot */
        if (s_moon_day.up[i].from > 0) {
            draw_dot(layer, o, s_moon_day.up[i].from, R_MOONUP, DOT_R, COL_MOON);
        }
        if (s_moon_day.up[i].to < 1440) {
            draw_dot(layer, o, s_moon_day.up[i].to, R_MOONUP, DOT_R, COL_MSET);
        }
    }
}

static void draw_hand(lv_layer_t *layer, lv_point_t o, int angle, int len, int width)
{
    lv_point_t a = dial_polar(-HAND_TAIL, angle), b = dial_polar(len, angle);
    dial_draw_line(layer, o, a, b, width + 2 * OUTLINE, 0x000000);
    dial_draw_line(layer, o, a, b, width, COL_HAND);
}

static void draw_hands(lv_event_t *e)
{
    if (s_hour < 0) {
        return;
    }
    lv_layer_t *layer = lv_event_get_layer(e);
    lv_point_t o = dial_origin(lv_event_get_target_obj(e));
    draw_hand(layer, o, s_hour, HOUR_LEN, HOUR_W);
    draw_hand(layer, o, s_min, MIN_LEN, MIN_W);
    dial_draw_disc(layer, o, HUB_R, COL_HAND);
    dial_draw_disc(layer, o, 3, 0x000000);
}

/* Turn a hand: redraw where it was and where it is now. */
static void move_hand(int *angle, int to, int len, int width)
{
    if (*angle == to) {
        return;
    }
    lv_point_t o = dial_origin(s_hands);
    for (int i = 0; i < 2; i++) {
        if (*angle >= 0) {
            lv_area_t a = dial_line_area(dial_polar(-HAND_TAIL, *angle), dial_polar(len, *angle),
                                         width + 2 * OUTLINE);
            lv_area_move(&a, o.x, o.y);
            lv_obj_invalidate_area(s_hands, &a);
        }
        *angle = to;
    }
}

/* Work out today's light; only needed when the date changes. */
static void update_sky(const struct tm *tm)
{
    if (tm->tm_year == s_year && tm->tm_yday == s_yday) {
        return;
    }
    s_year = tm->tm_year;
    s_yday = tm->tm_yday;
    float decl;
    daylight_today(tm, &s_noon, &decl);
    for (size_t i = 0; i < SKY_COUNT; i++) {
        s_half[i] = (int)lroundf(sun_half_span(decl, DAYLIGHT_LAT, SKY[i].alt));
    }
    float length = sun_day_length(tm->tm_year + 1900, tm->tm_yday, DAYLIGHT_LAT, DAYLIGHT_LON);
    float before = sun_day_length(tm->tm_year + 1900, tm->tm_yday - 1, DAYLIGHT_LAT, DAYLIGHT_LON);
    int minutes = lroundf(length), change = lroundf(length - before);
    lv_label_set_text_fmt(s_day_length, "%dh %dm", minutes / 60, minutes % 60);
    lv_label_set_text_fmt(s_day_change, change ? "%+d min" : "%d min", change);
    struct tm t = *tm;
    double midnight = (double)mktime(&t) - (tm->tm_hour * 60 + tm->tm_min) * 60 - tm->tm_sec;
    s_moon_day = moon_day(midnight, DAYLIGHT_LAT, DAYLIGHT_LON);
    lv_obj_invalidate(s_dial);
}

/* Draw the moon again once its phase has visibly changed (about every 4 hours). */
static void update_moon(const struct tm *tm)
{
    if (tm->tm_hour == s_moon_hour || !s_moon_px) {
        return;
    }
    s_moon_hour = tm->tm_hour;
    struct tm t = *tm;
    float phase = moon_elongation((double)mktime(&t));
    if (fabsf(phase - s_moon) < 2) {
        return;
    }
    s_moon = phase;
    float dir = DAYLIGHT_LAT < 0 ? -1.0f / R_MOON : 1.0f / R_MOON; /* upside down in the south */
    uint16_t *px = s_moon_px;
    for (int y = -R_MOON; y <= R_MOON; y++) {
        for (int x = -R_MOON; x <= R_MOON; x++) {
            *px++ = lv_color_to_u16(lv_color_hex(moon_color(x * dir, -y * dir, phase)));
        }
    }
    lv_obj_invalidate(s_moon_obj);
}

static void create_moon(lv_obj_t *scr)
{
    size_t size = MOON_PX * MOON_PX * sizeof(uint16_t);
    s_moon_px = heap_caps_calloc(1, size, MALLOC_CAP_SPIRAM);
    if (!s_moon_px) {
        return; /* a dial without a moon still tells the time */
    }
    s_moon_img.header.magic = LV_IMAGE_HEADER_MAGIC;
    s_moon_img.header.cf = LV_COLOR_FORMAT_RGB565;
    s_moon_img.header.w = MOON_PX;
    s_moon_img.header.h = MOON_PX;
    s_moon_img.header.stride = MOON_PX * sizeof(uint16_t);
    s_moon_img.data_size = size;
    s_moon_img.data = (const uint8_t *)s_moon_px;
    s_moon_obj = lv_image_create(scr);
    lv_image_set_src(s_moon_obj, &s_moon_img);
    lv_obj_set_pos(s_moon_obj, DIAL_CX - R_MOON, DIAL_CY - R_MOON);
}

static void create(lv_obj_t *scr)
{
    dial_screen_init(scr);
    s_dial = dial_layer(scr, draw_dial);
    create_moon(scr);
    lv_font_t *numerals = dial_font(24);
    for (int h = 1; h <= 24; h++) {
        lv_obj_t *l = dial_label(scr, numerals, h % 6 == 0 ? DIAL_COL_RADIUM : DIAL_COL_TICK);
        lv_label_set_text_fmt(l, "%d", h);
        lv_point_t p = dial_polar(R_NUMERAL, (h % 24) * 150);
        lv_obj_align(l, LV_ALIGN_CENTER, p.x - DIAL_CX, p.y - DIAL_CY);
    }
    dial_text_create(&s_text, scr);
    s_day_length = dial_label(scr, numerals, COL_RISE);
    s_day_change = dial_label(scr, numerals, COL_RISE);
    lv_obj_set_style_text_font(s_text.date, numerals, 0); /* smaller, to fit between dial and edge */
    lv_obj_set_style_text_font(s_text.batt, numerals, 0);
    lv_obj_align(s_text.date, LV_ALIGN_TOP_LEFT, CORNER_X, CORNER_Y);
    lv_obj_align(s_text.batt, LV_ALIGN_TOP_RIGHT, -CORNER_X, CORNER_Y);
    lv_obj_align(s_day_length, LV_ALIGN_BOTTOM_LEFT, CORNER_X, -CORNER_Y);
    lv_obj_align(s_day_change, LV_ALIGN_BOTTOM_RIGHT, -CORNER_X, -CORNER_Y);
    s_hands = dial_layer(scr, draw_hands);
}

static void set_time(const struct tm *tm, int ms, bool blink)
{
    (void)ms;
    (void)blink;
    update_sky(tm);
    update_moon(tm);
    move_hand(&s_hour, (tm->tm_hour * 60 + tm->tm_min) * 10 / 4, HOUR_LEN, HOUR_W); /* 1/4 degree a minute */
    move_hand(&s_min, tm->tm_min * 60, MIN_LEN, MIN_W);
    dial_text_time(&s_text, tm);
}

static void set_battery(const battery_info_t *b, bool blink) { dial_text_battery(&s_text, b, blink); }

static void set_sync(wifi_time_state_t state, bool blink)
{
    (void)state; /* shown on the STATUS page instead */
    (void)blink;
}

static void show_low_battery(void) { dial_text_low_battery(&s_text); }

static void skip_animation(void) {} /* the hands always show the current time */

const face_ops_t face_24h = {
    .name = "24-hour",
    .create = create,
    .set_time = set_time,
    .set_battery = set_battery,
    .set_sync = set_sync,
    .show_low_battery = show_low_battery,
    .skip_animation = skip_animation,
};
