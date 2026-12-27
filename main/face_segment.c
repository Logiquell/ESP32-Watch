/*
 * Two faces with slanted seven-segment digits, like those of an old desk clock, in the colours
 * of the Nixie face: a new one each minute.
 *   Segment:   glowing segments on black
 *   Backlight: dark segments on a coloured backlight
 *
 * segment.h paints the whole face into one picture. When the minute changes the old picture
 * fades out over the new one; when only the battery changes, just that part is painted again.
 * The two faces are never shown together, so they share all memory for painting.
 */
#include "face.h"

#include <ctype.h>
#include <stdio.h>
#include <string.h>
#include "esp_heap_caps.h"
#include "esp_log.h"
#include "esp_timer.h"
#include "dial.h"
#include "segment.h"

extern const uint8_t segment_start[] asm("_binary_segment_bin_start");
extern const uint8_t segment_end[] asm("_binary_segment_bin_end");

static const char *TAG = "segment";

#define FADE_MS 300

typedef struct {
    bool backlight;
    lv_image_dsc_t dsc[2];      /* the part of each picture that this face paints */
    lv_obj_t *now, *old;        /* old: the previous picture on top, fading out */
} segment_t;

static segment_t s_glow, s_back = {.backlight = true};

/* Shared, see above. */
static uint16_t *s_px[2];
static uint8_t *s_time;         /* distance field with the time and date */
static uint8_t *s_field;        /* the same with the battery added */
static uint8_t *s_unlit, *s_light;
static seg_table_t *s_table;
static int s_color = -1;        /* colour in s_table */
static int s_front;             /* the picture shown */
static const segment_t *s_owner; /* face that painted it */
static int s_minute = -1;       /* what it shows, -1 = no time */
static int s_bars = -1;         /* battery symbol, -1 = none */
static char s_level[SEG_LEVEL_LEN + 1]; /* and the text next to it */
static bool s_skip_anim = true;
static int s_frames;            /* drawn in the current fade */

static seg_rect_t area(const segment_t *f)
{
    return f->backlight ? SEG_ALL : SEG_GLOW;
}

static void paint(const segment_t *f, int pic, seg_rect_t r)
{
    if (f->backlight) {
        seg_paint_backlight(s_px[pic], s_field, s_light, s_table, r);
    } else {
        seg_paint_glow(s_px[pic], s_field, s_unlit, s_table, r);
    }
}

static void fade_cb(void *obj, int32_t opa)
{
    lv_obj_set_style_image_opa(obj, (lv_opa_t)opa, 0);
    s_frames++;
}

static void fade_done_cb(lv_anim_t *a)
{
    lv_obj_add_flag(a->var, LV_OBJ_FLAG_HIDDEN);
    ESP_LOGI(TAG, "fade: %d steps", s_frames);
}

/* Paint a new picture: digits (NULL = none lit) and a date in a colour. */
static void show(segment_t *f, const int digits[4], const char *date, int color, bool fade)
{
    int64_t start = esp_timer_get_time();
    lv_anim_delete(f->old, fade_cb);
    lv_obj_add_flag(f->old, LV_OBJ_FLAG_HIDDEN);
    if (color != s_color) {
        s_color = color;
        seg_table(s_table, color);
    }
    seg_time(s_time, segment_start, digits, date);
    memcpy(s_field, s_time, SEG_W * SEG_H);
    seg_level(s_field, segment_start, s_bars, s_level);
    int back = 1 - s_front;
    paint(f, back, area(f));
    lv_image_set_src(f->now, &f->dsc[back]);
    if (fade) {
        lv_image_set_src(f->old, &f->dsc[s_front]);
        lv_obj_set_style_image_opa(f->old, LV_OPA_COVER, 0);
        lv_obj_remove_flag(f->old, LV_OBJ_FLAG_HIDDEN);
        s_frames = 0;
        lv_anim_t a;
        lv_anim_init(&a);
        lv_anim_set_var(&a, f->old);
        lv_anim_set_exec_cb(&a, fade_cb);
        lv_anim_set_values(&a, LV_OPA_COVER, LV_OPA_TRANSP);
        lv_anim_set_duration(&a, FADE_MS);
        lv_anim_set_completed_cb(&a, fade_done_cb);
        lv_anim_start(&a);
    }
    s_front = back;
    s_owner = f;
    ESP_LOGI(TAG, "painted in %d ms", (int)((esp_timer_get_time() - start) / 1000));
}

/* Only the battery has changed. */
static void show_level(segment_t *f)
{
    const seg_rect_t r = SEG_LEVEL;
    for (int y = r.y; y < r.y + r.h; y++) { /* take the old one off */
        memcpy(s_field + y * SEG_W + r.x, s_time + y * SEG_W + r.x, r.w);
    }
    seg_level(s_field, segment_start, s_bars, s_level);
    paint(f, s_front, r);
    lv_area_t c;
    lv_obj_get_coords(f->now, &c);
    int x = c.x1 + r.x, y = c.y1 + r.y - area(f).y;
    lv_obj_invalidate_area(f->now, &(lv_area_t){x, y, x + r.w - 1, y + r.h - 1});
}

static void *psram(size_t size)
{
    void *p = heap_caps_malloc(size, MALLOC_CAP_SPIRAM);
    LV_ASSERT_MALLOC(p);
    return p;
}

static void create_shared(void)
{
    if (s_table) {
        return;
    }
    LV_ASSERT(segment_end - segment_start >= SEG_BYTES);
    s_px[0] = psram(SEG_W * SEG_H * 2);
    s_px[1] = psram(SEG_W * SEG_H * 2);
    s_time = psram(SEG_W * SEG_H);
    s_field = psram(SEG_W * SEG_H);
    s_unlit = psram(SEG_W * SEG_H);
    s_light = psram(SEG_W * SEG_H);
    s_table = psram(sizeof(*s_table));
    const int all[4] = {8, 8, 8, 8};
    seg_time(s_field, segment_start, all, "***88***");
    seg_level(s_field, segment_start, SEG_BARS, "888%^");
    seg_background(s_unlit, s_light, s_field);
}

static lv_obj_t *image(lv_obj_t *scr, int y)
{
    lv_obj_t *o = lv_image_create(scr);
    lv_obj_set_pos(o, 0, y);
    return o;
}

static void create(segment_t *f, lv_obj_t *scr)
{
    create_shared();
    dial_screen_init(scr);
    seg_rect_t r = area(f);
    for (int i = 0; i < 2; i++) {
        lv_image_dsc_t *d = &f->dsc[i];
        d->header.magic = LV_IMAGE_HEADER_MAGIC;
        d->header.cf = LV_COLOR_FORMAT_RGB565;
        d->header.w = SEG_W;
        d->header.h = r.h;
        d->header.stride = SEG_W * 2;
        d->data_size = SEG_W * 2 * r.h;
        d->data = (const uint8_t *)(s_px[i] + r.y * SEG_W);
    }
    f->now = image(scr, r.y);
    f->old = image(scr, r.y);
    lv_obj_add_flag(f->old, LV_OBJ_FLAG_HIDDEN);
}

static void set_time(segment_t *f, const struct tm *tm)
{
    int minute = tm->tm_hour * 60 + tm->tm_min;
    if (minute != s_minute || f != s_owner) {
        const int digits[4] = {tm->tm_hour / 10, tm->tm_hour % 10, tm->tm_min / 10, tm->tm_min % 10};
        char date[SEG_DATE_LEN + 1];
        strftime(date, sizeof(date), "%a%d%b", tm);
        for (char *c = date; *c; c++) {
            *c = (char)toupper((unsigned char)*c);
        }
        show(f, digits, date, minute % NEON_COLORS, !s_skip_anim && f == s_owner && s_minute >= 0);
    }
    s_minute = minute;
    s_skip_anim = false;
}

static void set_battery(segment_t *f, const battery_info_t *b, bool blink)
{
    int bars = -1;
    char text[16] = "";
    if (b->valid && b->present && b->percent >= 0) {
        int percent = LV_MIN(b->percent, 100);
        bool low = percent <= 15 && !b->charging;
        bars = (percent + 10) / 20; /* nearest: 90 % and more is full */
        if (!low || blink) {        /* low battery: blink the number */
            snprintf(text, sizeof(text), "%3d%%%s", percent, b->charging ? "^" : "");
        }
    } else if (b->valid && b->usb_power) {
        strcpy(text, "USB");
    }
    if (bars != s_bars || strcmp(text, s_level) != 0) {
        s_bars = bars;
        strcpy(s_level, text);
        if (f == s_owner) { /* otherwise set_time() paints everything */
            show_level(f);
        }
    }
}

static void show_low_battery(segment_t *f)
{
    s_bars = 0;
    s_level[0] = '\0';
    show(f, NULL, "LOW  BAT", s_color < 0 ? 0 : s_color, false);
    s_minute = -1; /* show the time again if the shutdown is cancelled */
}

static void set_sync(wifi_time_state_t state, bool blink)
{
    (void)state; /* shown on the STATUS page instead */
    (void)blink;
}

static void skip_animation(void)
{
    s_skip_anim = true;
}

/* The face interface has no context argument, so each face gets its own small functions. */
#define SEGMENT_FACE(id, label, state)                                             \
    static void id##_create(lv_obj_t *scr) { create(&state, scr); }                \
    static void id##_time(const struct tm *tm, int ms, bool blink)                 \
    {                                                                              \
        (void)ms;                                                                  \
        (void)blink;                                                               \
        set_time(&state, tm);                                                      \
    }                                                                              \
    static void id##_battery(const battery_info_t *b, bool blink)                  \
    {                                                                              \
        set_battery(&state, b, blink);                                             \
    }                                                                              \
    static void id##_low(void) { show_low_battery(&state); }                       \
    const face_ops_t face_##id = {                                                 \
        .name = label,                                                             \
        .create = id##_create,                                                     \
        .set_time = id##_time,                                                     \
        .set_battery = id##_battery,                                               \
        .set_sync = set_sync,                                                      \
        .show_low_battery = id##_low,                                              \
        .skip_animation = skip_animation,                                          \
    }

SEGMENT_FACE(segment, "Segment", s_glow);
SEGMENT_FACE(backlight, "Backlight", s_back);
