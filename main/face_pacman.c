/*
 * Two faces on which Pac-Man eats the seconds, with the time in arcade lettering:
 *   Pac-Man: along the edge of the glass, a dot every other second
 *   Maze:    through a maze around the time, a dot every second, followed by two ghosts
 *
 * pacman.h paints a face into one picture. At each step only the places that Pac-Man and the
 * ghosts leave and enter are painted and sent to the screen. The dots return at the full minute.
 */
#include "face.h"

#include <ctype.h>
#include <stdio.h>
#include <string.h>
#include "esp_heap_caps.h"
#include "esp_log.h"
#include "esp_timer.h"
#include "dial.h"
#include "pacman.h"

static const char *TAG = "pacman";

#define DATE_ROOM  11   /* "LOW BATTERY" */
#define LEVEL_ROOM 5    /* "100%^" */
#define SMALL      3    /* size of the date and battery texts */

typedef struct {
    bool maze;
    int time_y, date_y, level_y, time_scale;
    pac_track_t *track;
    uint16_t *px;
    lv_image_dsc_t dsc;
    lv_obj_t *img;
    int step, minute, day;       /* shown, -1 = none */
    char level[16];
} pacman_t;

static pacman_t s_edge = {.time_y = 235, .date_y = 135, .level_y = 335, .time_scale = 8};
static pacman_t s_maze = {.maze = true, .time_y = 251, .date_y = 190, .level_y = 312, .time_scale = 7};

static void changed(const pacman_t *f, pac_rect_t r)
{
    lv_area_t c;
    lv_obj_get_coords(f->img, &c);
    lv_obj_invalidate_area(f->img, &(lv_area_t){c.x1 + r.x, c.y1 + r.y, c.x1 + r.x + r.w - 1, c.y1 + r.y + r.h - 1});
}

static void *psram(size_t size)
{
    void *p = heap_caps_calloc(1, size, MALLOC_CAP_SPIRAM);
    LV_ASSERT_MALLOC(p);
    return p;
}

static void create(pacman_t *f, lv_obj_t *scr)
{
    int64_t start = esp_timer_get_time();
    f->step = f->minute = f->day = -1;
    f->track = psram(sizeof(*f->track));
    f->px = psram(PAC_W * PAC_H * 2);
    if (f->maze) {
        pac_track_maze(f->track);
        uint8_t *field = psram(PAC_W * PAC_H);
        pac_walls(f->px, field, f->track);
        heap_caps_free(field);
    } else {
        pac_track_edge(f->track);
    }
    f->dsc.header.magic = LV_IMAGE_HEADER_MAGIC;
    f->dsc.header.cf = LV_COLOR_FORMAT_RGB565;
    f->dsc.header.w = PAC_W;
    f->dsc.header.h = PAC_H;
    f->dsc.header.stride = PAC_W * 2;
    f->dsc.data_size = PAC_W * PAC_H * 2;
    f->dsc.data = (const uint8_t *)f->px;

    dial_screen_init(scr);
    f->img = lv_image_create(scr);
    lv_image_set_src(f->img, &f->dsc);
    ESP_LOGI(TAG, "created in %d ms", (int)((esp_timer_get_time() - start) / 1000));
}

static void set_time(pacman_t *f, const struct tm *tm, int ms)
{
    int sec = LV_CLAMP(0, tm->tm_sec, 59); /* a leap second would be 60 */
    int step = f->track->steps == 60 ? sec : 2 * sec + (ms >= 500);
    if (step != f->step) {
        if (f->step >= 0 && step == f->step + 1) {
            pac_rect_t r[PAC_SPRITES];
            int n = pac_next(f->px, f->track, step, r);
            for (int i = 0; i < n; i++) {
                changed(f, r[i]);
            }
        } else { /* a new minute, a missed step or the screen has just come on */
            int64_t start = esp_timer_get_time();
            pac_all(f->px, f->track, step);
            lv_obj_invalidate(f->img);
            ESP_LOGI(TAG, "painted in %d ms", (int)((esp_timer_get_time() - start) / 1000));
        }
        f->step = step;
    }
    char text[16];
    int minute = tm->tm_hour * 60 + tm->tm_min;
    if (minute != f->minute) {
        f->minute = minute;
        strftime(text, sizeof(text), "%H:%M", tm);
        changed(f, pac_text(f->px, text, 5, f->time_y, f->time_scale, PAC_WHITE));
    }
    if (tm->tm_yday != f->day) {
        f->day = tm->tm_yday;
        strftime(text, sizeof(text), "%a %d %b", tm);
        for (char *c = text; *c; c++) {
            *c = (char)toupper((unsigned char)*c);
        }
        changed(f, pac_text(f->px, text, DATE_ROOM, f->date_y, SMALL, PAC_CYAN));
    }
}

static void set_battery(pacman_t *f, const battery_info_t *b, bool blink)
{
    char text[16] = "";
    if (b->valid && b->present && b->percent >= 0) {
        int percent = LV_MIN(b->percent, 100);
        if (percent > 15 || b->charging || blink) { /* low battery: blink */
            snprintf(text, sizeof(text), "%d%%%s", percent, b->charging ? "^" : "");
        }
    } else if (b->valid && b->usb_power) {
        strcpy(text, "USB");
    }
    if (strcmp(text, f->level) != 0) {
        strcpy(f->level, text);
        changed(f, pac_text(f->px, text, LEVEL_ROOM, f->level_y, SMALL, PAC_PINK));
    }
}

static void show_low_battery(pacman_t *f)
{
    changed(f, pac_text(f->px, "LOW BATTERY", DATE_ROOM, f->date_y, SMALL, PAC_RED));
    f->day = -1; /* show the date again if the shutdown is cancelled */
}

static void set_sync(wifi_time_state_t state, bool blink)
{
    (void)state; /* shown on the STATUS page instead */
    (void)blink;
}

static void skip_animation(void)
{
}

/* The face interface has no context argument, so each face gets its own small functions. */
#define PACMAN_FACE(id, label, state)                                                          \
    static void id##_create(lv_obj_t *scr) { create(&state, scr); }                            \
    static void id##_time(const struct tm *tm, int ms, bool blink)                             \
    {                                                                                          \
        (void)blink;                                                                           \
        set_time(&state, tm, ms);                                                              \
    }                                                                                          \
    static void id##_battery(const battery_info_t *b, bool blink) { set_battery(&state, b, blink); } \
    static void id##_low(void) { show_low_battery(&state); }                                   \
    const face_ops_t face_##id = {                                                             \
        .name = label,                                                                         \
        .create = id##_create,                                                                 \
        .set_time = id##_time,                                                                 \
        .set_battery = id##_battery,                                                           \
        .set_sync = set_sync,                                                                  \
        .show_low_battery = id##_low,                                                          \
        .skip_animation = skip_animation,                                                      \
    }

PACMAN_FACE(pacman, "Pac-Man", s_edge);
PACMAN_FACE(maze, "Maze", s_maze);
