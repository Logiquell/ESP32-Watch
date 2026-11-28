#include "settings.h"

#include "esp_log.h"
#include "nvs.h"
#include "nvs_flash.h"
#include "lvgl.h"

static const char *TAG = "settings";

#define NVS_NAMESPACE   "watch"
#define KEY_BRIGHTNESS  "bright"
#define KEY_TIMEOUT     "timeout"
#define KEY_RAISE       "raise"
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
    nvs_close(h);
    ESP_LOGI(TAG, "loaded: brightness %u%%, screen timeout %u s, raise to wake %s", out->brightness,
             out->timeout_s, out->raise_wake ? "on" : "off");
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
            err = nvs_commit(h);
        }
        nvs_close(h);
    }
    if (err == ESP_OK) {
        ESP_LOGI(TAG, "saved: brightness %u%%, screen timeout %u s, raise to wake %s",
                 s_pending.brightness, s_pending.timeout_s, s_pending.raise_wake ? "on" : "off");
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
