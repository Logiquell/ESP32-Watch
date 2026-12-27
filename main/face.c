/* Keeps the current watch face and forwards the face_* calls to it. */
#include "face.h"

#include "esp_heap_caps.h"
#include "esp_log.h"

static const char *TAG = "face";

static const face_ops_t *const FACES[FACE_COUNT] = {
    [FACE_FLIP]    = &face_flip,
    [FACE_SEGMENT] = &face_segment,
    [FACE_DECIMAL] = &face_decimal,
    [FACE_24H]     = &face_24h,
    [FACE_NIXIE]   = &face_nixie,
    [FACE_WANDER]  = &face_wander,
    [FACE_LAZY]    = &face_lazy,
    [FACE_EDGE]    = &face_edge,
    [FACE_BACKLIGHT] = &face_backlight,
};

static lv_obj_t *s_scr[FACE_COUNT];
static int s_id = FACE_FLIP;

/* The latest values, so that a face shows them as soon as it's picked. */
static struct tm s_tm;
static int s_ms;
static battery_info_t s_batt;
static wifi_time_state_t s_sync;
static bool s_have_values, s_low_battery;

lv_obj_t *face_select(int id)
{
    s_id = (id >= 0 && id < FACE_COUNT) ? id : FACE_FLIP;
    if (!s_scr[s_id]) {
        s_scr[s_id] = lv_obj_create(NULL);
        FACES[s_id]->create(s_scr[s_id]);
    }
    const face_ops_t *f = FACES[s_id];
    f->skip_animation(); /* a face kept from earlier shows an old time: jump, don't animate */
    if (s_have_values) {
        f->set_time(&s_tm, s_ms, true);
        f->set_sync(s_sync, true);
        f->set_battery(&s_batt, true);
    }
    if (s_low_battery) {
        f->show_low_battery();
    }
    /* Faces and their fonts stay in memory; screen transfers need a 16 KB internal block. */
    ESP_LOGI(TAG, "%s: heap %s, internal DMA RAM %u free, largest block %u", f->name,
             heap_caps_check_integrity_all(true) ? "ok" : "CORRUPT",
             (unsigned)heap_caps_get_free_size(MALLOC_CAP_DMA | MALLOC_CAP_INTERNAL),
             (unsigned)heap_caps_get_largest_free_block(MALLOC_CAP_DMA | MALLOC_CAP_INTERNAL));
    return s_scr[s_id];
}

const char *face_name(int id)
{
    return (id >= 0 && id < FACE_COUNT) ? FACES[id]->name : "?";
}

void face_set_time(const struct tm *tm, int ms, bool blink)
{
    s_tm = *tm;
    s_ms = ms;
    s_have_values = true;
    s_low_battery = false; /* the time is only shown again if the shutdown was cancelled */
    FACES[s_id]->set_time(tm, ms, blink);
}

void face_set_battery(const battery_info_t *b, bool blink)
{
    s_batt = *b;
    FACES[s_id]->set_battery(b, blink);
}

void face_set_sync(wifi_time_state_t state, bool blink)
{
    s_sync = state;
    FACES[s_id]->set_sync(state, blink);
}

void face_show_low_battery(void)
{
    s_low_battery = true;
    FACES[s_id]->show_low_battery();
}

void face_skip_animation(void)
{
    FACES[s_id]->skip_animation();
}
