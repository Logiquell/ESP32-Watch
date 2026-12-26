/*
 * Settings page: brightness, screen timeout and watch face, changed with -/+ buttons, and a
 * raise-to-wake switch. Applied at once and saved to NVS a few seconds after the last change.
 */
#include "page_settings.h"

#include <stdio.h>
#include "screen.h"
#include "raise.h"
#include "face.h"
#include "pages.h"

#define COL_BG      0x000000
#define COL_TEXT    0xD8F8BC  /* pale radium green, as on the flip face */
#define COL_KEY     0x6F8F66
#define COL_BTN     0x13301A
#define COL_BTN_PR  0x2E6B38  /* pressed */

#define BTN_W       84
#define BTN_H       72
#define BTN_X       38        /* from the left / right edge, clear of the rounded corners */

#define BRIGHT_MIN  10
#define BRIGHT_MAX  100
#define BRIGHT_STEP 10

static const uint16_t TIMEOUTS[] = {10, 15, 30, 60, 120, 300};
#define TIMEOUT_COUNT (sizeof(TIMEOUTS) / sizeof(TIMEOUTS[0]))

enum { ROW_BRIGHT, ROW_TIMEOUT, ROW_FACE };

static lv_obj_t *s_scr;
static lv_obj_t *s_val_bright, *s_val_timeout, *s_val_face;
static lv_obj_t *s_raise_sw;
static settings_t s_set;
static int s_timeout_idx;

static void show_values(void)
{
    lv_label_set_text_fmt(s_val_bright, "%u %%", s_set.brightness);
    if (s_set.timeout_s < 60) {
        lv_label_set_text_fmt(s_val_timeout, "%u s", s_set.timeout_s);
    } else {
        lv_label_set_text_fmt(s_val_timeout, "%u min", s_set.timeout_s / 60);
    }
    lv_label_set_text(s_val_face, face_name(s_set.face));
}

static void change_face(int delta)
{
    s_set.face = (uint8_t)((s_set.face + delta + FACE_COUNT) % FACE_COUNT); /* wraps around */
    pages_set_face(face_select(s_set.face));
}

const char *page_settings_next_face(void)
{
    change_face(1);
    show_values();
    settings_save_later(&s_set);
    return face_name(s_set.face);
}

static void on_button(lv_event_t *e)
{
    /* Ignore a tap that only woke the screen (it now shows the face, not this page). */
    if (!screen_is_awake() || lv_screen_active() != s_scr) {
        return;
    }
    intptr_t code = (intptr_t)lv_event_get_user_data(e);
    int row = code / 2;
    int delta = (code % 2) ? 1 : -1;

    if (row == ROW_BRIGHT) {
        int b = s_set.brightness + delta * BRIGHT_STEP;
        if (b < BRIGHT_MIN || b > BRIGHT_MAX) {
            return;
        }
        s_set.brightness = (uint8_t)b;
        screen_set_brightness(b);
    } else if (row == ROW_FACE) {
        change_face(delta);
    } else {
        int i = s_timeout_idx + delta;
        if (i < 0 || i >= (int)TIMEOUT_COUNT) {
            return;
        }
        s_timeout_idx = i;
        s_set.timeout_s = TIMEOUTS[i];
        screen_set_timeout_s(s_set.timeout_s);
    }
    show_values();
    settings_save_later(&s_set);
}

/* Raise-to-wake switch. The switch flips itself on click, so a rejected tap flips it back. */
static void on_raise_switch(lv_event_t *e)
{
    (void)e;
    bool on = lv_obj_has_state(s_raise_sw, LV_STATE_CHECKED);
    if (!screen_is_awake() || lv_screen_active() != s_scr) {
        if (on != s_set.raise_wake) {
            if (s_set.raise_wake) {
                lv_obj_add_state(s_raise_sw, LV_STATE_CHECKED);
            } else {
                lv_obj_remove_state(s_raise_sw, LV_STATE_CHECKED);
            }
        }
        return;
    }
    s_set.raise_wake = on;
    raise_set_enabled(on);
    settings_save_later(&s_set);
}

static lv_obj_t *label(lv_obj_t *parent, const lv_font_t *font, uint32_t color, const char *txt)
{
    lv_obj_t *l = lv_label_create(parent);
    lv_obj_set_style_text_font(l, font, 0);
    lv_obj_set_style_text_color(l, lv_color_hex(color), 0);
    lv_label_set_text(l, txt);
    return l;
}

static void button(lv_obj_t *parent, int row, bool plus, int y)
{
    lv_obj_t *b = lv_button_create(parent);
    lv_obj_set_size(b, BTN_W, BTN_H);
    lv_obj_align(b, plus ? LV_ALIGN_TOP_RIGHT : LV_ALIGN_TOP_LEFT, plus ? -BTN_X : BTN_X, y);
    lv_obj_set_style_bg_color(b, lv_color_hex(COL_BTN), 0);
    lv_obj_set_style_bg_color(b, lv_color_hex(COL_BTN_PR), LV_STATE_PRESSED);
    lv_obj_set_style_border_color(b, lv_color_hex(COL_TEXT), 0);
    lv_obj_set_style_border_width(b, 2, 0);
    lv_obj_set_style_radius(b, 18, 0);
    lv_obj_set_style_shadow_width(b, 0, 0);
    lv_obj_add_event_cb(b, on_button, LV_EVENT_CLICKED, (void *)(intptr_t)(row * 2 + plus));
    lv_obj_center(label(b, &lv_font_montserrat_48, COL_TEXT, plus ? "+" : "-"));
}

/* One row: [-]  name over value  [+] */
static lv_obj_t *setting_row(lv_obj_t *scr, int row, const char *name, int y)
{
    button(scr, row, false, y);
    button(scr, row, true, y);
    lv_obj_align(label(scr, &lv_font_montserrat_20, COL_KEY, name), LV_ALIGN_TOP_MID, 0, y + 6);
    lv_obj_t *value = label(scr, &lv_font_montserrat_28, COL_TEXT, "-");
    lv_obj_align(value, LV_ALIGN_TOP_MID, 0, y + 34);
    return value;
}

void page_settings_create(lv_obj_t *scr, const settings_t *initial)
{
    s_scr = scr;
    s_set = *initial;
    s_timeout_idx = 0; /* nearest option at or below the loaded value */
    for (int i = 0; i < (int)TIMEOUT_COUNT; i++) {
        if (TIMEOUTS[i] <= s_set.timeout_s) {
            s_timeout_idx = i;
        }
    }

    lv_obj_set_style_bg_color(scr, lv_color_hex(COL_BG), 0);
    lv_obj_set_style_bg_opa(scr, LV_OPA_COVER, 0);

    lv_obj_t *title = label(scr, &lv_font_montserrat_28, COL_TEXT, "SETTINGS");
    lv_obj_align(title, LV_ALIGN_TOP_MID, 0, 36);

    s_val_bright = setting_row(scr, ROW_BRIGHT, "Brightness", 88);
    s_val_timeout = setting_row(scr, ROW_TIMEOUT, "Screen off", 176);
    s_val_face = setting_row(scr, ROW_FACE, "Face", 264);
    show_values();

    /* Raise to wake: on/off switch */
    lv_obj_align(label(scr, &lv_font_montserrat_20, COL_KEY,
                       raise_available() ? "Raise to wake" : "Raise to wake (no IMU)"),
                 LV_ALIGN_TOP_MID, 0, 352);
    s_raise_sw = lv_switch_create(scr);
    lv_obj_set_size(s_raise_sw, 110, 56);
    lv_obj_align(s_raise_sw, LV_ALIGN_TOP_MID, 0, 384);
    lv_obj_set_style_bg_color(s_raise_sw, lv_color_hex(COL_BTN), LV_PART_MAIN);
    lv_obj_set_style_border_color(s_raise_sw, lv_color_hex(COL_TEXT), LV_PART_MAIN);
    lv_obj_set_style_border_width(s_raise_sw, 2, LV_PART_MAIN);
    lv_obj_set_style_bg_color(s_raise_sw, lv_color_hex(COL_BTN_PR), LV_PART_INDICATOR | LV_STATE_CHECKED);
    lv_obj_set_style_bg_color(s_raise_sw, lv_color_hex(COL_TEXT), LV_PART_KNOB);
    if (s_set.raise_wake && raise_available()) {
        lv_obj_add_state(s_raise_sw, LV_STATE_CHECKED);
    }
    if (!raise_available()) {
        lv_obj_add_state(s_raise_sw, LV_STATE_DISABLED);
    }
    lv_obj_add_event_cb(s_raise_sw, on_raise_switch, LV_EVENT_VALUE_CHANGED, NULL);
}
