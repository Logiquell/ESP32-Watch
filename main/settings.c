#include "settings.h"

#include "esp_log.h"
#include "nvs.h"
#include "nvs_flash.h"
#include "lvgl.h"
#include "face.h"

static const char *TAG = "settings";

#define NVS_NAMESPACE   "watch"
#define KEY_BRIGHTNESS  "bright"
#define KEY_TIMEOUT     "timeout"
#define KEY_RAISE       "raise"
#define KEY_FACE        "face"
#define SAVE_DELAY_MS   3000

static settings_t s_pending;
static lv_timer_t *s_save_timer;

void settings_load(settings_t *out)
{
    out->brightness = CONFIG_WATCH_BRIGHTNESS;
    out->timeout_s = CONFIG_WATCH_SCREEN_TIMEOUT_S;
#if CONFIG_WATCH_RAISE_TO_WAKE
    out->raise_wake = true;
#else
    out->raise_wake = false;
#endif
#if CONFIG_WATCH_FACE_DECIMAL
    out->face = FACE_DECIMAL;
#elif CONFIG_WATCH_FACE_24H
    out->face = FACE_24H;
#elif CONFIG_WATCH_FACE_NIXIE
    out->face = FACE_NIXIE;
#elif CONFIG_WATCH_FACE_WANDER
    out->face = FACE_WANDER;
#elif CONFIG_WATCH_FACE_LAZY
    out->face = FACE_LAZY;
#elif CONFIG_WATCH_FACE_EDGE
    out->face = FACE_EDGE;
#elif CONFIG_WATCH_FACE_SEGMENT
    out->face = FACE_SEGMENT;
#elif CONFIG_WATCH_FACE_BACKLIGHT
    out->face = FACE_BACKLIGHT;
#else
    out->face = FACE_FLIP;
#endif

    esp_err_t err = nvs_flash_init(); /* also needed by Wi-Fi; a second init is a no-op */
    if (err == ESP_ERR_NVS_NO_FREE_PAGES || err == ESP_ERR_NVS_NEW_VERSION_FOUND) {
        nvs_flash_erase();
        err = nvs_flash_init();
    }
    nvs_handle_t h;
    if (err != ESP_OK || nvs_open(NVS_NAMESPACE, NVS_READONLY, &h) != ESP_OK) {
        ESP_LOGI(TAG, "no saved settings, using defaults");
        return; /* namespace doesn't exist until the first save */
    }
    uint8_t b;
    uint16_t t;
    if (nvs_get_u8(h, KEY_BRIGHTNESS, &b) == ESP_OK) {
        out->brightness = b;
    }
    if (nvs_get_u16(h, KEY_TIMEOUT, &t) == ESP_OK) {
        out->timeout_s = t;
    }
    if (nvs_get_u8(h, KEY_RAISE, &b) == ESP_OK) {
        out->raise_wake = b != 0;
    }
    if (nvs_get_u8(h, KEY_FACE, &b) == ESP_OK && b < FACE_COUNT) {
        out->face = b;
    }
    nvs_close(h);
    ESP_LOGI(TAG, "loaded: brightness %u%%, screen timeout %u s, raise to wake %s, face %s",
             out->brightness, out->timeout_s, out->raise_wake ? "on" : "off", face_name(out->face));
}

static void save_now(lv_timer_t *t)
{
    (void)t;
    s_save_timer = NULL; /* one-shot timer deletes itself */
    nvs_handle_t h;
    esp_err_t err = nvs_open(NVS_NAMESPACE, NVS_READWRITE, &h);
    if (err == ESP_OK) {
        err = nvs_set_u8(h, KEY_BRIGHTNESS, s_pending.brightness);
        if (err == ESP_OK) {
            err = nvs_set_u16(h, KEY_TIMEOUT, s_pending.timeout_s);
        }
        if (err == ESP_OK) {
            err = nvs_set_u8(h, KEY_RAISE, s_pending.raise_wake);
        }
        if (err == ESP_OK) {
            err = nvs_set_u8(h, KEY_FACE, s_pending.face);
        }
        if (err == ESP_OK) {
            err = nvs_commit(h);
        }
        nvs_close(h);
    }
    if (err == ESP_OK) {
        ESP_LOGI(TAG, "saved: brightness %u%%, screen timeout %u s, raise to wake %s, face %s",
                 s_pending.brightness, s_pending.timeout_s, s_pending.raise_wake ? "on" : "off",
                 face_name(s_pending.face));
    } else {
        ESP_LOGW(TAG, "could not save settings (%s)", esp_err_to_name(err));
    }
}

void settings_save_later(const settings_t *s)
{
    s_pending = *s;
    if (s_save_timer) {
        lv_timer_reset(s_save_timer); /* restart the countdown */
        return;
    }
    s_save_timer = lv_timer_create(save_now, SAVE_DELAY_MS, NULL);
    lv_timer_set_repeat_count(s_save_timer, 1);
}

/* ---- Low-battery shutdown note ------------------------------------------------------ */
#define KEY_LO_COUNT "lo_count"
#define KEY_LO_PCT   "lo_pct"
#define KEY_LO_MV    "lo_mv"
#define KEY_LO_RETRY "lo_retry"

void shutdown_note_save(int percent, unsigned millivolts, bool retry)
{
    nvs_handle_t h;
    if (nvs_open(NVS_NAMESPACE, NVS_READWRITE, &h) != ESP_OK) {
        return; /* the shutdown matters more than the note */
    }
    if (!retry) {
        uint16_t count = 0;
        nvs_get_u16(h, KEY_LO_COUNT, &count);
        nvs_set_u16(h, KEY_LO_COUNT, count + 1);
        nvs_set_i8(h, KEY_LO_PCT, (int8_t)percent);
        nvs_set_u16(h, KEY_LO_MV, (uint16_t)millivolts);
    }
    nvs_set_u8(h, KEY_LO_RETRY, retry);
    nvs_commit(h);
    nvs_close(h);
}

void shutdown_note_log(void)
{
    nvs_handle_t h;
    uint16_t count = 0, mv = 0;
    int8_t pct = -1;
    uint8_t retry = 0;
    if (nvs_open(NVS_NAMESPACE, NVS_READONLY, &h) == ESP_OK) {
        nvs_get_u16(h, KEY_LO_COUNT, &count);
        nvs_get_i8(h, KEY_LO_PCT, &pct);
        nvs_get_u16(h, KEY_LO_MV, &mv);
        nvs_get_u8(h, KEY_LO_RETRY, &retry);
        nvs_close(h);
    }
    if (count == 0) {
        ESP_LOGI(TAG, "low-battery shutdowns: none recorded");
    } else {
        ESP_LOGI(TAG, "low-battery shutdowns: %u, last at %d%% %u mV%s", count, pct, mv,
                 retry ? ", first power-off request FAILED" : "");
    }
}
