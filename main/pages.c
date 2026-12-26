#include "pages.h"

#include <stdlib.h>
#include "esp_log.h"
#include "lvgl.h"
#include "screen.h"
#include "page_info.h"
#include "page_settings.h"

static const char *TAG = "pages";

#define SLIDE_MS        160  /* LVGL ignores touches while a page slides, so keep it short */
#define SWIPE_PX        30   /* sideways distance from the first touch that counts as a swipe */
#define INFO_REFRESH_MS 1000

typedef struct {
    lv_obj_t *scr;
    void (*refresh)(void); /* called every second while the page is shown, may be NULL */
} page_t;

enum { PAGE_FACE, PAGE_INFO, PAGE_SETTINGS, PAGE_COUNT };

static page_t s_pages[PAGE_COUNT];
static int s_current = PAGE_FACE;

static void show(int index, lv_screen_load_anim_t anim)
{
    if (index < 0 || index >= PAGE_COUNT || index == s_current) {
        return;
    }
    s_current = index;
    if (s_pages[index].refresh) {
        s_pages[index].refresh(); /* fresh values before it slides in */
    }
    if (anim == LV_SCREEN_LOAD_ANIM_NONE) {
        lv_screen_load(s_pages[index].scr);
    } else {
        lv_screen_load_anim(s_pages[index].scr, anim, SLIDE_MS, 0, false);
    }
}

/*
 * Swipe left = next page (content moves left), swipe right = previous page.
 *
 * Measured here from where the finger landed, not with LVGL's own gesture event: that one
 * starts over whenever a single touch reading moves less than 3 px, so slow or uneven swipes
 * were lost, and a swipe that began slightly up or down was taken as vertical for good.
 */
static lv_point_t s_touch_start;
static bool s_swipe_armed;

static void on_touch(lv_event_t *e)
{
    lv_indev_t *indev = lv_indev_active();
    if (!indev) {
        return;
    }
    lv_point_t p;
    lv_indev_get_point(indev, &p);
    if (lv_event_get_code(e) == LV_EVENT_PRESSED) {
        s_touch_start = p;
        s_swipe_armed = screen_is_awake(); /* a touch on the dark screen only wakes it */
        return;
    }
    /* LV_EVENT_PRESSING: sent for every reading while the finger is down */
    int dx = p.x - s_touch_start.x, dy = p.y - s_touch_start.y;
    if (!s_swipe_armed || abs(dx) < SWIPE_PX || abs(dx) <= abs(dy)) {
        return;
    }
    s_swipe_armed = false;        /* one page per swipe */
    lv_indev_wait_release(indev); /* a swipe that started on a button must not also tap it */
    if (dx < 0) {
        show(s_current + 1, LV_SCREEN_LOAD_ANIM_MOVE_LEFT);
    } else {
        show(s_current - 1, LV_SCREEN_LOAD_ANIM_MOVE_RIGHT);
    }
}

/* Listen for swipes anywhere on a page, including those that start on a button. */
static void watch_swipes(lv_obj_t *scr)
{
    lv_obj_remove_event_cb(scr, on_touch); /* a face picked before already has it (removes both) */
    lv_obj_add_event_cb(scr, on_touch, LV_EVENT_PRESSED, NULL);
    lv_obj_add_event_cb(scr, on_touch, LV_EVENT_PRESSING, NULL);
    for (uint32_t i = 0; i < lv_obj_get_child_count(scr); i++) {
        lv_obj_add_flag(lv_obj_get_child(scr, i), LV_OBJ_FLAG_EVENT_BUBBLE);
    }
}

static void refresh_tick(lv_timer_t *t)
{
    (void)t;
    if (screen_is_awake() && s_pages[s_current].refresh) {
        s_pages[s_current].refresh();
    }
}

static lv_obj_t *new_page_screen(void)
{
    lv_obj_t *scr = lv_obj_create(NULL);
    lv_obj_remove_flag(scr, LV_OBJ_FLAG_SCROLLABLE); /* a drag must become a swipe, not a scroll */
    return scr;
}

void pages_init(const settings_t *settings)
{
    s_pages[PAGE_FACE].scr = lv_screen_active(); /* the face built itself here */
    lv_obj_remove_flag(s_pages[PAGE_FACE].scr, LV_OBJ_FLAG_SCROLLABLE);

    s_pages[PAGE_INFO].scr = new_page_screen();
    s_pages[PAGE_INFO].refresh = page_info_refresh;
    page_info_create(s_pages[PAGE_INFO].scr);

    s_pages[PAGE_SETTINGS].scr = new_page_screen();
    page_settings_create(s_pages[PAGE_SETTINGS].scr, settings);

    for (int i = 0; i < PAGE_COUNT; i++) {
        watch_swipes(s_pages[i].scr);
    }
    lv_timer_create(refresh_tick, INFO_REFRESH_MS, NULL);
    ESP_LOGI(TAG, "%d pages, swipe left/right to switch", PAGE_COUNT);
}

void pages_show_face(void)
{
    show(PAGE_FACE, LV_SCREEN_LOAD_ANIM_NONE);
}

void pages_set_face(lv_obj_t *scr)
{
    if (scr == s_pages[PAGE_FACE].scr) {
        return;
    }
    s_pages[PAGE_FACE].scr = scr;
    watch_swipes(scr);
    if (s_current == PAGE_FACE) {
        lv_screen_load(scr);
    }
}
