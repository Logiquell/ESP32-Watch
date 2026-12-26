/*
 * Lazy watch face: the time to the nearest five minutes in words, with a remark.
 * A new remark is picked each time the screen wakes and when the words change.
 * The words themselves are in lazy_text.c.
 */
#include "face.h"

#include "esp_random.h"
#include "esp_timer.h"
#include "daylight.h"
#include "dial.h"
#include "lazy_text.h"

#define COL_BIG    0xF4E9D0  /* warm paper white */
#define COL_SMALL  0x9A8F78
#define COL_REMARK 0xE8A65A
#define TEXT_W     374
#define REMARK_W   346
#define AGAIN_US   (60 * 1000000LL)

static lv_obj_t *s_intro, *s_line1, *s_line2, *s_remark;
static dial_text_t s_text;
static int s_slot = -1;           /* five-minute slot shown */
static bool s_woke = true;        /* pick a new remark at the next set_time() */
static int64_t s_last_wake_us;    /* 0 = not yet */
static int s_battery = -1;
static bool s_charging;

static lv_obj_t *line(lv_obj_t *scr, const lv_font_t *font, uint32_t color, int width, int y)
{
    lv_obj_t *l = dial_label(scr, font, color);
    lv_obj_set_width(l, width);
    lv_obj_set_style_text_align(l, LV_TEXT_ALIGN_CENTER, 0);
    lv_obj_align(l, LV_ALIGN_TOP_MID, 0, y);
    return l;
}

static void create(lv_obj_t *scr)
{
    dial_screen_init(scr);
    lv_font_t *big = dial_font(66), *mid = dial_font(34);
    s_intro = line(scr, mid, COL_SMALL, TEXT_W, 82);
    s_line1 = line(scr, big, COL_BIG, TEXT_W, 124);
    s_line2 = line(scr, big, COL_BIG, TEXT_W, 194);
    s_remark = line(scr, mid, COL_REMARK, REMARK_W, 304); /* wraps, up to three lines */
    dial_text_create(&s_text, scr);
    lv_obj_add_flag(s_text.time, LV_OBJ_FLAG_HIDDEN); /* far too exact */
    lv_obj_set_style_text_color(s_text.date, lv_color_hex(COL_SMALL), 0);
    lv_obj_set_style_text_color(s_text.batt, lv_color_hex(COL_SMALL), 0);
}

static void set_time(const struct tm *tm, int ms, bool blink)
{
    (void)ms;
    (void)blink;
    dial_text_time(&s_text, tm);
    int slot = (tm->tm_hour * 60 + tm->tm_min + 2) / 5;
    bool new_slot = slot != s_slot;
    s_slot = slot;

    lazy_time_t t;
    lazy_time(tm->tm_hour, tm->tm_min, &t);
    if (lv_label_get_text(s_intro) != t.intro) { /* setting it always would redraw it every time */
        lv_label_set_text_static(s_intro, t.intro);
    }
    if (new_slot) {
        lv_label_set_text(s_line1, t.line1);
        lv_label_set_text(s_line2, t.line2);
    }
    if (!new_slot && !s_woke) {
        return;
    }
    int64_t now = esp_timer_get_time();
    lazy_context_t c = {
        .hour = tm->tm_hour, .wday = tm->tm_wday, .mon = tm->tm_mon, .mday = tm->tm_mday,
        .sun_up = daylight_sun_is_up(tm),
        .again = s_woke && !new_slot && s_last_wake_us && now - s_last_wake_us < AGAIN_US,
        .charging = s_charging,
        .battery = s_battery,
    };
    if (s_woke) {
        s_last_wake_us = now;
        s_woke = false;
    }
    char remark[80];
    lazy_remark(&c, &t, esp_random(), remark, sizeof(remark));
    lv_label_set_text(s_remark, remark);
}

static void set_battery(const battery_info_t *b, bool blink)
{
    s_battery = b->valid && b->present ? b->percent : -1;
    s_charging = b->valid && b->usb_power;
    dial_text_battery(&s_text, b, blink);
}

static void set_sync(wifi_time_state_t state, bool blink)
{
    (void)state; /* shown on the STATUS page instead */
    (void)blink;
}

static void show_low_battery(void)
{
    lv_label_set_text_static(s_intro, "Low battery.");
    lv_label_set_text(s_line1, "I need");
    lv_label_set_text(s_line2, "a nap");
    lv_label_set_text(s_remark, "Wake me when there's a charger.");
    s_slot = -1; /* show the time again if the shutdown is cancelled */
}

static void skip_animation(void)
{
    s_woke = true; /* called when the screen wakes or the face is picked */
}

const face_ops_t face_lazy = {
    .name = "Lazy",
    .create = create,
    .set_time = set_time,
    .set_battery = set_battery,
    .set_sync = set_sync,
    .show_low_battery = show_low_battery,
    .skip_animation = skip_animation,
};
