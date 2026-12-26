/*
 * Analog decimal-time face (see decimal_time.h).
 *
 * The dial has 10 hours: 10 at the top is midnight, 5 at the bottom is noon. The hour hand
 * goes round once a day, the minute hand once per decimal hour (2 h 24 min) and the second
 * hand once per decimal minute (86.4 s). Normal time is shown in digits above the dial.
 *
 * Layers, bottom to top: tick marks (drawn by the dial object), numerals, hands. The hands
 * are one full-size object that draws all three; when one moves, only the areas it left and
 * entered are redrawn.
 */
#include "face.h"

#include "decimal_time.h"
#include "dial.h"

#define R_TICK       196       /* outer end of the tick marks */
#define R_NUMERAL    148
#define HUB_R        9

typedef struct {
    int len, tail, width;
    uint32_t color;
    int angle;                 /* tenths of a degree, -1 = not set yet */
} hand_t;

enum { HAND_HOUR, HAND_MINUTE, HAND_SECOND, HAND_COUNT };
static hand_t s_hand[HAND_COUNT] = {
    [HAND_HOUR]   = {.len = 100, .tail = 0,  .width = 13, .color = DIAL_COL_RADIUM, .angle = -1},
    [HAND_MINUTE] = {.len = 168, .tail = 0,  .width = 7,  .color = DIAL_COL_RADIUM, .angle = -1},
    [HAND_SECOND] = {.len = 184, .tail = 34, .width = 3,  .color = DIAL_COL_AMBER, .angle = -1},
};

static lv_obj_t *s_hands;
static dial_text_t s_text;

/* 100 minute marks: long at each hour, medium at each half hour. */
static void draw_dial(lv_event_t *e)
{
    lv_layer_t *layer = lv_event_get_layer(e);
    lv_point_t o = dial_origin(lv_event_get_target_obj(e));
    for (int i = 0; i < 100; i++) {
        bool hour = i % 10 == 0, half = i % 5 == 0;
        int len = hour ? 20 : half ? 13 : 7;
        dial_draw_line(layer, o, dial_polar(R_TICK, i * 36), dial_polar(R_TICK - len, i * 36),
                  hour ? 5 : half ? 3 : 2, hour ? DIAL_COL_RADIUM : half ? DIAL_COL_TICK : DIAL_COL_TICK_DIM);
    }
}

static void draw_hands(lv_event_t *e)
{
    lv_layer_t *layer = lv_event_get_layer(e);
    lv_point_t o = dial_origin(lv_event_get_target_obj(e));
    for (int i = 0; i < HAND_COUNT; i++) {
        const hand_t *h = &s_hand[i];
        if (h->angle >= 0) {
            dial_draw_line(layer, o, dial_polar(-h->tail, h->angle), dial_polar(h->len, h->angle), h->width, h->color);
        }
    }
    dial_draw_disc(layer, o, HUB_R, DIAL_COL_AMBER);
}

/* Redraw the area a hand covers now. */
static void invalidate_hand(const hand_t *h)
{
    if (h->angle < 0) {
        return;
    }
    lv_area_t a = dial_line_area(dial_polar(-h->tail, h->angle), dial_polar(h->len, h->angle), h->width);
    lv_point_t o = dial_origin(s_hands);
    lv_area_move(&a, o.x, o.y);
    lv_obj_invalidate_area(s_hands, &a);
}

static void hand_set(hand_t *h, int angle)
{
    if (h->angle == angle) {
        return;
    }
    invalidate_hand(h); /* where it was */
    h->angle = angle;
    invalidate_hand(h); /* where it is now */
}

static void create(lv_obj_t *scr)
{
    dial_screen_init(scr);
    dial_layer(scr, draw_dial);
    lv_font_t *numerals = dial_font(40);
    for (int i = 1; i <= 10; i++) {
        lv_obj_t *l = dial_label(scr, numerals, DIAL_COL_RADIUM);
        lv_label_set_text_fmt(l, "%d", i);
        lv_point_t p = dial_polar(R_NUMERAL, (i % 10) * 360);
        lv_obj_align(l, LV_ALIGN_CENTER, p.x - DIAL_CX, p.y - DIAL_CY);
    }
    dial_text_create(&s_text, scr);
    s_hands = dial_layer(scr, draw_hands);
}

static void set_time(const struct tm *tm, int ms, bool blink)
{
    (void)blink;
    int32_t t = day_ms(tm->tm_hour, tm->tm_min, tm->tm_sec, ms);
    hand_set(&s_hand[HAND_HOUR], dec_hour_angle(t));
    hand_set(&s_hand[HAND_MINUTE], dec_minute_angle(t));
    hand_set(&s_hand[HAND_SECOND], dec_second_angle(t));
    dial_text_time(&s_text, tm);
}

static void set_battery(const battery_info_t *b, bool blink) { dial_text_battery(&s_text, b, blink); }

static void set_sync(wifi_time_state_t state, bool blink)
{
    (void)state; /* shown on the STATUS page instead */
    (void)blink;
}

static void show_low_battery(void) { dial_text_low_battery(&s_text); }

static void skip_animation(void) {} /* hands always show the current time */

const face_ops_t face_decimal = {
    .name = "Decimal",
    .create = create,
    .set_time = set_time,
    .set_battery = set_battery,
    .set_sync = set_sync,
    .show_low_battery = show_low_battery,
    .skip_animation = skip_animation,
};
