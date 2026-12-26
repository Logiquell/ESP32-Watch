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

#include <math.h>
#include <stdio.h>
#include <string.h>
#include "decimal_time.h"

extern const uint8_t ttf_start[] asm("_binary_Ubuntu_Medium_ttf_start");
extern const uint8_t ttf_end[] asm("_binary_Ubuntu_Medium_ttf_end");

#define COL_BG       0x000000
#define COL_RADIUM   0xD8F8BC  /* hands, numerals: same paint as the flip face */
#define COL_TICK     0x9CC985
#define COL_TICK_DIM 0x4F6B47
#define COL_SECOND   0xFF9A3C  /* thin amber second hand, easy to tell apart */

/* Screen 410 x 502. The dial is centred; text sits above and below it. */
#define CX           205
#define CY           251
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
    [HAND_HOUR]   = {.len = 100, .tail = 0,  .width = 13, .color = COL_RADIUM, .angle = -1},
    [HAND_MINUTE] = {.len = 168, .tail = 0,  .width = 7,  .color = COL_RADIUM, .angle = -1},
    [HAND_SECOND] = {.len = 184, .tail = 34, .width = 3,  .color = COL_SECOND, .angle = -1},
};

static lv_obj_t *s_dial, *s_hands, *s_time, *s_date, *s_batt;

/* Point at radius r (negative = opposite side) and angle (tenths of a degree) on the dial. */
static lv_point_t polar(int r, int angle)
{
    float a = angle * (float)M_PI / 1800.0f;
    return (lv_point_t){CX + lroundf(r * sinf(a)), CY - lroundf(r * cosf(a))};
}

static lv_area_t line_area(lv_point_t a, lv_point_t b, int width)
{
    int m = width / 2 + 2; /* round ends and antialiasing */
    return (lv_area_t){LV_MIN(a.x, b.x) - m, LV_MIN(a.y, b.y) - m,
                       LV_MAX(a.x, b.x) + m, LV_MAX(a.y, b.y) + m};
}

/* Screen position of an object's top-left corner: not 0,0 while a page slides in or out. */
static lv_point_t origin(const lv_obj_t *obj)
{
    lv_area_t c;
    lv_obj_get_coords(obj, &c);
    return (lv_point_t){c.x1, c.y1};
}

/* The screen is drawn in 20-line strips; skip lines that don't touch the current one. */
static void draw_line(lv_layer_t *layer, lv_point_t o, lv_point_t a, lv_point_t b, int width, uint32_t color)
{
    a.x += o.x;
    a.y += o.y;
    b.x += o.x;
    b.y += o.y;
    lv_area_t area = line_area(a, b, width);
    const lv_area_t *clip = &layer->_clip_area;
    if (area.x2 < clip->x1 || area.x1 > clip->x2 || area.y2 < clip->y1 || area.y1 > clip->y2) {
        return;
    }
    lv_draw_line_dsc_t d;
    lv_draw_line_dsc_init(&d);
    d.p1.x = a.x;
    d.p1.y = a.y;
    d.p2.x = b.x;
    d.p2.y = b.y;
    d.width = width;
    d.color = lv_color_hex(color);
    d.round_start = 1;
    d.round_end = 1;
    lv_draw_line(layer, &d);
}

/* 100 minute marks: long at each hour, medium at each half hour. */
static void draw_dial(lv_event_t *e)
{
    lv_layer_t *layer = lv_event_get_layer(e);
    lv_point_t o = origin(lv_event_get_target_obj(e));
    for (int i = 0; i < 100; i++) {
        bool hour = i % 10 == 0, half = i % 5 == 0;
        int len = hour ? 20 : half ? 13 : 7;
        draw_line(layer, o, polar(R_TICK, i * 36), polar(R_TICK - len, i * 36),
                  hour ? 5 : half ? 3 : 2, hour ? COL_RADIUM : half ? COL_TICK : COL_TICK_DIM);
    }
}

static void draw_hands(lv_event_t *e)
{
    lv_layer_t *layer = lv_event_get_layer(e);
    lv_point_t o = origin(lv_event_get_target_obj(e));
    for (int i = 0; i < HAND_COUNT; i++) {
        const hand_t *h = &s_hand[i];
        if (h->angle >= 0) {
            draw_line(layer, o, polar(-h->tail, h->angle), polar(h->len, h->angle), h->width, h->color);
        }
    }
    lv_draw_rect_dsc_t d;
    lv_draw_rect_dsc_init(&d);
    d.radius = LV_RADIUS_CIRCLE;
    d.bg_color = lv_color_hex(COL_SECOND);
    int x = o.x + CX, y = o.y + CY;
    lv_draw_rect(layer, &d, &(lv_area_t){x - HUB_R, y - HUB_R, x + HUB_R, y + HUB_R});
}

/* Redraw the area a hand covers now. */
static void invalidate_hand(const hand_t *h)
{
    if (h->angle < 0) {
        return;
    }
    lv_area_t a = line_area(polar(-h->tail, h->angle), polar(h->len, h->angle), h->width);
    lv_point_t o = origin(s_hands);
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

static lv_obj_t *layer_obj(lv_obj_t *scr, lv_event_cb_t draw)
{
    lv_obj_t *o = lv_obj_create(scr);
    lv_obj_remove_style_all(o);
    lv_obj_set_size(o, lv_pct(100), lv_pct(100));
    lv_obj_remove_flag(o, LV_OBJ_FLAG_SCROLLABLE | LV_OBJ_FLAG_CLICKABLE);
    lv_obj_add_event_cb(o, draw, LV_EVENT_DRAW_MAIN, NULL);
    return o;
}

static lv_obj_t *text(lv_obj_t *parent, const lv_font_t *font, uint32_t color)
{
    lv_obj_t *l = lv_label_create(parent);
    lv_label_set_text(l, "");
    lv_obj_set_style_text_font(l, font, 0);
    lv_obj_set_style_text_color(l, lv_color_hex(color), 0);
    return l;
}

static void set_text(lv_obj_t *label, const char *txt)
{
    if (strcmp(lv_label_get_text(label), txt) != 0) {
        lv_label_set_text(label, txt);
    }
}

static void create(lv_obj_t *scr)
{
    const size_t ttf_size = ttf_end - ttf_start;
    lv_font_t *numerals = lv_tiny_ttf_create_data(ttf_start, ttf_size, 40);
    lv_font_t *small = lv_tiny_ttf_create_data(ttf_start, ttf_size, 28);

    lv_obj_set_style_bg_color(scr, lv_color_hex(COL_BG), 0);
    lv_obj_set_style_bg_opa(scr, LV_OPA_COVER, 0);
    lv_obj_remove_flag(scr, LV_OBJ_FLAG_SCROLLABLE);

    s_dial = layer_obj(scr, draw_dial);
    for (int i = 1; i <= 10; i++) {
        lv_obj_t *l = text(scr, numerals, COL_RADIUM);
        lv_label_set_text_fmt(l, "%d", i);
        lv_point_t p = polar(R_NUMERAL, (i % 10) * 360);
        lv_obj_align(l, LV_ALIGN_CENTER, p.x - CX, p.y - CY);
    }
    s_time = text(scr, small, COL_TICK);
    lv_obj_align(s_time, LV_ALIGN_TOP_MID, 0, 12);
    s_date = text(scr, small, COL_TICK); /* side by side, clear of the rounded corners */
    lv_obj_align(s_date, LV_ALIGN_BOTTOM_MID, -62, -12);
    s_batt = text(scr, small, COL_TICK);
    lv_obj_align(s_batt, LV_ALIGN_BOTTOM_MID, 62, -12);
    s_hands = layer_obj(scr, draw_hands);
}

static void set_time(const struct tm *tm, int ms, bool blink)
{
    (void)blink;
    int32_t t = day_ms(tm->tm_hour, tm->tm_min, tm->tm_sec, ms);
    hand_set(&s_hand[HAND_HOUR], dec_hour_angle(t));
    hand_set(&s_hand[HAND_MINUTE], dec_minute_angle(t));
    hand_set(&s_hand[HAND_SECOND], dec_second_angle(t));

    char txt[12];
    strftime(txt, sizeof(txt), "%H:%M", tm);
    set_text(s_time, txt);
    strftime(txt, sizeof(txt), "%d %b", tm);
    set_text(s_date, txt);
}

static void set_battery(const battery_info_t *b, bool blink)
{
    char txt[16] = "";
    if (b->valid && b->present && b->percent >= 0) {
        bool low = b->percent <= 15 && !b->charging;
        if (!low || blink) { /* low battery: blink */
            snprintf(txt, sizeof(txt), "%d%%%s", b->percent, b->charging ? " +" : "");
        }
    } else if (b->valid && b->usb_power) {
        strcpy(txt, "USB");
    }
    set_text(s_batt, txt);
}

static void set_sync(wifi_time_state_t state, bool blink)
{
    (void)state; /* shown on the STATUS page instead */
    (void)blink;
}

static void show_low_battery(void)
{
    set_text(s_date, "LOW");
    set_text(s_batt, "BATT");
}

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
