/*
 * Nixie face: four glowing tubes, HH:MM.
 *
 * Each digit is a finished picture of the whole tube, drawn on a PC by tools/nixie_gen.py and
 * embedded in the firmware, so the glow is smooth and showing a digit is a plain image copy.
 * A digit that changes fades out over the new one. On the hour all four tubes run through
 * every digit once, as real Nixie clocks do to keep the unused digits clean.
 */
#include "face.h"

#include <stdio.h>
#include <string.h>
#include "esp_heap_caps.h"
#include "dial.h"

extern const uint8_t nixie_start[] asm("_binary_nixie_bin_start");
extern const uint8_t nixie_end[] asm("_binary_nixie_bin_end");

/* Keep in step with tools/nixie_gen.py. */
#define TUBE_W   96
#define TUBE_H   270
#define COLON_W  18
#define UNLIT    10        /* image index of a tube with no digit lit */
#define IMAGES   11

#define TUBE_Y   116
#define LEFT     4         /* 4 tubes and the colon are 402 px of the 410 px screen */
#define COL_TEXT 0xD07A34  /* dimmer than the digits */
#define FADE_MS  300
#define ROLL_MS  70        /* per digit when all tubes run on the hour */

typedef struct {
    lv_obj_t *now;         /* the current digit */
    lv_obj_t *old;         /* the previous digit on top, fading out */
    int shown;             /* image index, -1 = nothing yet */
} tube_t;

static lv_image_dsc_t s_img[IMAGES], s_colon;
static tube_t s_tube[4];
static lv_obj_t *s_date, *s_batt;
static lv_timer_t *s_roll;     /* running while the tubes run through all digits */
static int s_roll_step;
static int s_hour = -1;
static bool s_skip_anim = true;

static void image_init(lv_image_dsc_t *d, const uint8_t *data, int w)
{
    d->header.magic = LV_IMAGE_HEADER_MAGIC;
    d->header.cf = LV_COLOR_FORMAT_RGB565;
    d->header.w = w;
    d->header.h = TUBE_H;
    d->header.stride = w * 2;
    d->data_size = w * 2 * TUBE_H;
    d->data = data;
}

static void fade_cb(void *obj, int32_t opa)
{
    lv_obj_set_style_image_opa(obj, (lv_opa_t)opa, 0);
}

static void fade_done_cb(lv_anim_t *a)
{
    lv_obj_add_flag(a->var, LV_OBJ_FLAG_HIDDEN);
}

static void tube_set(tube_t *t, int image, bool fade)
{
    if (t->shown == image) {
        return;
    }
    lv_anim_delete(t->old, fade_cb);
    if (fade && t->shown >= 0) {
        lv_image_set_src(t->old, &s_img[t->shown]);
        lv_obj_set_style_image_opa(t->old, LV_OPA_COVER, 0);
        lv_obj_remove_flag(t->old, LV_OBJ_FLAG_HIDDEN);
        lv_anim_t a;
        lv_anim_init(&a);
        lv_anim_set_var(&a, t->old);
        lv_anim_set_exec_cb(&a, fade_cb);
        lv_anim_set_values(&a, LV_OPA_COVER, LV_OPA_TRANSP);
        lv_anim_set_duration(&a, FADE_MS);
        lv_anim_set_completed_cb(&a, fade_done_cb);
        lv_anim_start(&a);
    } else {
        lv_obj_add_flag(t->old, LV_OBJ_FLAG_HIDDEN);
    }
    t->shown = image;
    lv_image_set_src(t->now, &s_img[image]);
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
    for (int i = 0; i < 4; i++) {
        tube_set(&s_tube[i], (s_roll_step + i * 3) % 10, false);
    }
    s_roll_step++;
}

static void set_text(lv_obj_t *label, const char *txt)
{
    if (strcmp(lv_label_get_text(label), txt) != 0) {
        lv_label_set_text(label, txt);
    }
}

static lv_obj_t *image(lv_obj_t *scr, int x)
{
    lv_obj_t *o = lv_image_create(scr);
    lv_obj_set_pos(o, x, TUBE_Y);
    return o;
}

static void create(lv_obj_t *scr)
{
    const uint8_t *data = nixie_start;
    const size_t size = (IMAGES * TUBE_W + COLON_W) * 2 * TUBE_H;
    LV_ASSERT((size_t)(nixie_end - nixie_start) >= size);
    /* Embedded files have no guaranteed alignment, and 16-bit pixels need one. */
    if ((uintptr_t)data % 4) {
        uint8_t *copy = heap_caps_malloc(size, MALLOC_CAP_SPIRAM);
        LV_ASSERT_MALLOC(copy);
        memcpy(copy, data, size);
        data = copy;
    }
    for (int i = 0; i < IMAGES; i++) {
        image_init(&s_img[i], data + i * TUBE_W * 2 * TUBE_H, TUBE_W);
    }
    image_init(&s_colon, data + IMAGES * TUBE_W * 2 * TUBE_H, COLON_W);

    dial_screen_init(scr);
    for (int i = 0; i < 4; i++) {
        int x = LEFT + i * TUBE_W + (i >= 2 ? COLON_W : 0);
        s_tube[i].now = image(scr, x);
        s_tube[i].old = image(scr, x);
        lv_obj_add_flag(s_tube[i].old, LV_OBJ_FLAG_HIDDEN);
        s_tube[i].shown = -1;
        tube_set(&s_tube[i], UNLIT, false);
    }
    lv_image_set_src(image(scr, LEFT + 2 * TUBE_W), &s_colon);

    lv_font_t *font = dial_font(30);
    s_date = dial_label(scr, font, COL_TEXT);
    lv_obj_align(s_date, LV_ALIGN_TOP_MID, 0, 52);
    s_batt = dial_label(scr, font, COL_TEXT);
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
    if (!s_roll) {
        const int digits[4] = {tm->tm_hour / 10, tm->tm_hour % 10, tm->tm_min / 10, tm->tm_min % 10};
        for (int i = 0; i < 4; i++) {
            tube_set(&s_tube[i], digits[i], !s_skip_anim);
        }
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
    for (int i = 0; i < 4; i++) {
        tube_set(&s_tube[i], UNLIT, false);
    }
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
