/*
 * Info page: live status values, refreshed every second while shown.
 */
#include "page_info.h"

#include <stdio.h>
#include <string.h>
#include <time.h>
#include "esp_timer.h"
#include "battery.h"
#include "wifi_time.h"

#define COL_BG    0x000000
#define COL_TITLE 0xD8F8BC  /* same pale radium green as the flip face */
#define COL_KEY   0x6F8F66
#define COL_VALUE 0xD8F8BC

#define KEY_X     44        /* clear of the rounded screen corners */
#define VALUE_X   170
#define ROW0_Y    130
#define ROW_H     52

enum { ROW_BATTERY, ROW_POWER, ROW_SYNC, ROW_SYNC_STATE, ROW_UPTIME, ROW_COUNT };
static const char *const KEYS[ROW_COUNT] = {"Battery", "Power", "Last sync", "Wi-Fi", "Uptime"};

static lv_obj_t *s_value[ROW_COUNT];

static lv_obj_t *text(lv_obj_t *parent, const lv_font_t *font, uint32_t color, int x, int y)
{
    lv_obj_t *l = lv_label_create(parent);
    lv_obj_set_style_text_font(l, font, 0);
    lv_obj_set_style_text_color(l, lv_color_hex(color), 0);
    lv_obj_set_pos(l, x, y);
    return l;
}

void page_info_create(lv_obj_t *scr)
{
    lv_obj_set_style_bg_color(scr, lv_color_hex(COL_BG), 0);
    lv_obj_set_style_bg_opa(scr, LV_OPA_COVER, 0);

    lv_obj_t *title = text(scr, &lv_font_montserrat_28, COL_TITLE, 0, 56);
    lv_label_set_text(title, "STATUS");
    lv_obj_set_width(title, lv_pct(100));
    lv_obj_set_style_text_align(title, LV_TEXT_ALIGN_CENTER, 0);

    for (int i = 0; i < ROW_COUNT; i++) {
        int y = ROW0_Y + i * ROW_H;
        lv_label_set_text(text(scr, &lv_font_montserrat_20, COL_KEY, KEY_X, y), KEYS[i]);
        s_value[i] = text(scr, &lv_font_montserrat_20, COL_VALUE, VALUE_X, y);
        lv_label_set_text(s_value[i], "-");
    }
}

static const char *sync_state_name(wifi_time_state_t s)
{
    switch (s) {
    case WIFI_TIME_NO_CONFIG:  return "not set up";
    case WIFI_TIME_IDLE:       return "off";
    case WIFI_TIME_CONNECTING: return "connecting";
    case WIFI_TIME_SYNCING:    return "syncing";
    case WIFI_TIME_SYNCED:     return "synced, off";
    case WIFI_TIME_FAILED:     return "last sync failed";
    }
    return "?";
}

/* Only touch a label when its text changes, so a steady page causes no redraw. */
static void set_value(int row, const char *txt)
{
    if (strcmp(lv_label_get_text(s_value[row]), txt) != 0) {
        lv_label_set_text(s_value[row], txt);
    }
}

void page_info_refresh(void)
{
    char buf[40];

    battery_info_t b = battery_read();
    if (b.valid && b.present && b.percent >= 0) {
        snprintf(buf, sizeof(buf), "%d %%   %u.%02u V", b.percent, b.millivolts / 1000,
                 (b.millivolts % 1000) / 10);
    } else {
        snprintf(buf, sizeof(buf), b.valid ? "no battery" : "unavailable");
    }
    set_value(ROW_BATTERY, buf);

    const char *power = !b.valid      ? "-"
                        : !b.usb_power ? "battery"
                        : b.full       ? "USB, full"
                        : b.charging   ? "USB, charging"
                                       : "USB";
    set_value(ROW_POWER, power);

    time_t last = wifi_time_last_sync();
    if (last) {
        struct tm tm;
        localtime_r(&last, &tm);
        strftime(buf, sizeof(buf), "%d %b  %H:%M", &tm);
    } else {
        snprintf(buf, sizeof(buf), "not since boot");
    }
    set_value(ROW_SYNC, buf);
    set_value(ROW_SYNC_STATE, sync_state_name(wifi_time_state()));

    unsigned s = (unsigned)(esp_timer_get_time() / 1000000);
    if (s >= 86400) {
        snprintf(buf, sizeof(buf), "%u d %02u:%02u", s / 86400, s / 3600 % 24, s / 60 % 60);
    } else {
        snprintf(buf, sizeof(buf), "%02u:%02u:%02u", s / 3600, s / 60 % 60, s % 60);
    }
    set_value(ROW_UPTIME, buf);
}
