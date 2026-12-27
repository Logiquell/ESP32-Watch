/*
 * Nixie face: HH:MM in glowing digits, inside three thin lines that follow the edge of the
 * glass. Everything takes a new colour each minute, starting from the orange of a real tube.
 *
 * The digits are painted by neon.h into one picture when the minute changes, and the old
 * picture fades out over it. On the hour all four run through every digit once, as real Nixie
 * clocks do to keep the unused digits clean.
 */
#include "face.h"

#include <stdio.h>
#include <string.h>
#include "esp_heap_caps.h"
#include "esp_log.h"
#include "esp_timer.h"
#include "dial.h"
#include "neon.h"
#include "screen_shape.h"

extern const uint8_t nixie_start[] asm("_binary_nixie_bin_start");
extern const uint8_t nixie_end[] asm("_binary_nixie_bin_end");

static const char *TAG = "nixie";

#define PICTURE_Y 128       /* top of the picture, the glow included */
#define FADE_MS   300
#define ROLL_MS   90        /* per digit when all run on the hour */
#define LINES     3
#define LINE_W    2
#define LINE_STEP 4         /* from one line to the next */

static const float LINE_LIGHT[LINES] = {1.0f, 0.42f, 0.15f}; /* dimmer inwards */

static struct {
    lv_image_dsc_t dsc;
    uint16_t *px;
} s_pic[2];
static uint8_t *s_field;
static uint16_t (*s_table)[256];     /* neon_table_t */
static int s_front;                  /* the picture shown */
static int s_color = -1;             /* colour in s_table */
static lv_obj_t *s_now, *s_old;      /* s_old: the previous picture on top, fading out */
static lv_obj_t *s_line[LINES], *s_date, *s_batt;
static lv_timer_t *s_roll;           /* running while the digits run through */
static int s_roll_step;
static int s_hour = -1;
static int s_shown = -1;             /* minute of the day in the picture, -1 = none */
static bool s_skip_anim = true;

/* The digits fade to the new colour; the thin lines and texts change with them in one step. */
static void set_colors(int color)
{
    for (int i = 0; i < LINES; i++) {
        lv_obj_set_style_border_color(s_line[i], lv_color_hex(neon_rgb(color, LINE_LIGHT[i])), 0);
    }
    lv_color_t text = lv_color_hex(neon_rgb(color, 0.5f));
    lv_obj_set_style_text_color(s_date, text, 0);
    lv_obj_set_style_text_color(s_batt, text, 0);
}

static void fade_cb(void *obj, int32_t opa)
{
    lv_obj_set_style_image_opa(obj, (lv_opa_t)opa, 0);
}

static void fade_done_cb(lv_anim_t *a)
{
    lv_obj_add_flag(a->var, LV_OBJ_FLAG_HIDDEN);
}

static void show(const int digits[4], int color, bool fade)
{
    lv_anim_delete(s_old, fade_cb);
    lv_obj_add_flag(s_old, LV_OBJ_FLAG_HIDDEN);
    if (color != s_color) {
        s_color = color;
        neon_table(s_table, color);
        set_colors(color);
    }
    int back = 1 - s_front;
    neon_paint(s_pic[back].px, s_field, nixie_start, (const uint16_t (*)[256])s_table, digits);
    lv_image_set_src(s_now, &s_pic[back].dsc);
    if (fade) {
        lv_image_set_src(s_old, &s_pic[s_front].dsc);
        lv_obj_set_style_image_opa(s_old, LV_OPA_COVER, 0);
        lv_obj_remove_flag(s_old, LV_OBJ_FLAG_HIDDEN);
        lv_anim_t a;
        lv_anim_init(&a);
        lv_anim_set_var(&a, s_old);
        lv_anim_set_exec_cb(&a, fade_cb);
        lv_anim_set_values(&a, LV_OPA_COVER, LV_OPA_TRANSP);
        lv_anim_set_duration(&a, FADE_MS);
        lv_anim_set_completed_cb(&a, fade_done_cb);
        lv_anim_start(&a);
    }
    s_front = back;
    lv_obj_remove_flag(s_now, LV_OBJ_FLAG_HIDDEN);
}

static void roll_stop(void)
{
    if (s_roll) {
        lv_timer_delete(s_roll);
        s_roll = NULL;
    }
}

static void roll_cb(lv_timer_t *timer)
{
    (void)timer;
    if (s_roll_step >= 10) {
        roll_stop(); /* the next set_time(), within 250 ms, shows the time again */
        return;
    }
    int digits[4];
    for (int i = 0; i < 4; i++) {
        digits[i] = (s_roll_step + i * 3) % 10;
    }
    show(digits, s_color, false);
    s_shown = -1;
    s_roll_step++;
}

static void set_text(lv_obj_t *label, const char *txt)
{
    if (strcmp(lv_label_get_text(label), txt) != 0) {
        lv_label_set_text(label, txt);
    }
}

static lv_obj_t *image(lv_obj_t *scr)
{
    lv_obj_t *o = lv_image_create(scr);
    lv_obj_set_pos(o, 0, PICTURE_Y);
    lv_obj_add_flag(o, LV_OBJ_FLAG_HIDDEN);
    return o;
}

static void *psram(size_t size)
{
    void *p = heap_caps_malloc(size, MALLOC_CAP_SPIRAM);
    LV_ASSERT_MALLOC(p);
    return p;
}

static void create(lv_obj_t *scr)
{
    LV_ASSERT(nixie_end - nixie_start >= NEON_TILES * NEON_TILE_W * NEON_TILE_H);
    for (int i = 0; i < 2; i++) {
        lv_image_dsc_t *d = &s_pic[i].dsc;
        d->header.magic = LV_IMAGE_HEADER_MAGIC;
        d->header.cf = LV_COLOR_FORMAT_RGB565;
        d->header.w = NEON_W;
        d->header.h = NEON_TILE_H;
        d->header.stride = NEON_W * 2;
        d->data_size = NEON_W * 2 * NEON_TILE_H;
        s_pic[i].px = psram(d->data_size);
        d->data = (const uint8_t *)s_pic[i].px;
    }
    s_field = psram(NEON_W * NEON_TILE_H);
    s_table = psram(sizeof(neon_table_t));

    dial_screen_init(scr);
    s_now = image(scr);
    s_old = image(scr);
    for (int i = 0; i < LINES; i++) { /* on top of the glow */
        int inset = SCREEN_HIDDEN + i * LINE_STEP;
        lv_obj_t *l = s_line[i] = lv_obj_create(scr);
        lv_obj_remove_style_all(l);
        lv_obj_remove_flag(l, LV_OBJ_FLAG_CLICKABLE);
        lv_obj_set_pos(l, inset, inset);
        lv_obj_set_size(l, SCREEN_W - 2 * inset, SCREEN_H - 2 * inset);
        lv_obj_set_style_radius(l, SCREEN_R - i * LINE_STEP, 0); /* same centre for all */
        lv_obj_set_style_border_width(l, LINE_W, 0);
        lv_obj_set_style_border_opa(l, LV_OPA_COVER, 0);
    }

    lv_font_t *font = dial_font(30);
    s_date = dial_label(scr, font, 0);
    lv_obj_align(s_date, LV_ALIGN_TOP_MID, 0, 52);
    s_batt = dial_label(scr, font, 0);
    lv_obj_align(s_batt, LV_ALIGN_BOTTOM_MID, 0, -52);
}

static void set_time(const struct tm *tm, int ms, bool blink)
{
    (void)ms;
    (void)blink;
    char date[24];
    strftime(date, sizeof(date), "%a %d %b", tm);
    set_text(s_date, date);

    if (s_skip_anim) {
        roll_stop();
    } else if (!s_roll && tm->tm_hour != s_hour) {
        s_roll_step = 0;
        s_roll = lv_timer_create(roll_cb, ROLL_MS, NULL);
    }
    s_hour = tm->tm_hour;
    int minute = tm->tm_hour * 60 + tm->tm_min;
    if (!s_roll && minute != s_shown) {
        const int digits[4] = {tm->tm_hour / 10, tm->tm_hour % 10, tm->tm_min / 10, tm->tm_min % 10};
        int64_t start = esp_timer_get_time();
        show(digits, minute % NEON_COLORS, !s_skip_anim && s_shown >= 0);
        ESP_LOGI(TAG, "painted in %d ms", (int)((esp_timer_get_time() - start) / 1000));
        s_shown = minute;
    }
    s_skip_anim = false;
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
    roll_stop();
    lv_anim_delete(s_old, fade_cb);
    lv_obj_add_flag(s_old, LV_OBJ_FLAG_HIDDEN);
    lv_obj_add_flag(s_now, LV_OBJ_FLAG_HIDDEN); /* no digit lit */
    s_shown = -1; /* show the time again if the shutdown is cancelled */
    set_text(s_batt, "LOW BATTERY");
}

static void skip_animation(void)
{
    s_skip_anim = true;
}

const face_ops_t face_nixie = {
    .name = "Nixie",
    .create = create,
    .set_time = set_time,
    .set_battery = set_battery,
    .set_sync = set_sync,
    .show_low_battery = show_low_battery,
    .skip_animation = skip_animation,
};
