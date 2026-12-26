/* Drawing helpers shared by the analog faces. */
#include "dial.h"

#include <math.h>
#include <stdio.h>
#include <string.h>
#include <time.h>

extern const uint8_t ttf_start[] asm("_binary_Ubuntu_Medium_ttf_start");
extern const uint8_t ttf_end[] asm("_binary_Ubuntu_Medium_ttf_end");

lv_point_t dial_polar(int r, int angle)
{
    float a = angle * (float)M_PI / 1800.0f;
    return (lv_point_t){DIAL_CX + lroundf(r * sinf(a)), DIAL_CY - lroundf(r * cosf(a))};
}

lv_area_t dial_line_area(lv_point_t a, lv_point_t b, int width)
{
    int m = width / 2 + 2; /* round ends and antialiasing */
    return (lv_area_t){LV_MIN(a.x, b.x) - m, LV_MIN(a.y, b.y) - m,
                       LV_MAX(a.x, b.x) + m, LV_MAX(a.y, b.y) + m};
}

lv_point_t dial_origin(const lv_obj_t *obj)
{
    lv_area_t c;
    lv_obj_get_coords(obj, &c);
    return (lv_point_t){c.x1, c.y1};
}

/* The screen is drawn in 20-line strips; skip lines that don't touch the current one. */
void dial_draw_line(lv_layer_t *layer, lv_point_t o, lv_point_t a, lv_point_t b, int width, uint32_t color)
{
    a.x += o.x;
    a.y += o.y;
    b.x += o.x;
    b.y += o.y;
    lv_area_t area = dial_line_area(a, b, width);
    const lv_area_t *clip = &layer->_clip_area;
    if (area.x2 < clip->x1 || area.x1 > clip->x2 || area.y2 < clip->y1 || area.y1 > clip->y2) {
        return;
    }
    lv_draw_line_dsc_t d;
    lv_draw_line_dsc_init(&d);
    d.p1.x = a.x;
    d.p1.y = a.y;
    d.p2.x = b.x;
    d.p2.y = b.y;
    d.width = width;
    d.color = lv_color_hex(color);
    d.round_start = 1;
    d.round_end = 1;
    lv_draw_line(layer, &d);
}

void dial_draw_disc(lv_layer_t *layer, lv_point_t o, int radius, uint32_t color)
{
    lv_draw_rect_dsc_t d;
    lv_draw_rect_dsc_init(&d);
    d.radius = LV_RADIUS_CIRCLE;
    d.bg_color = lv_color_hex(color);
    int x = o.x + DIAL_CX, y = o.y + DIAL_CY;
    lv_draw_rect(layer, &d, &(lv_area_t){x - radius, y - radius, x + radius, y + radius});
}

void dial_screen_init(lv_obj_t *scr)
{
    lv_obj_set_style_bg_color(scr, lv_color_black(), 0);
    lv_obj_set_style_bg_opa(scr, LV_OPA_COVER, 0);
    lv_obj_remove_flag(scr, LV_OBJ_FLAG_SCROLLABLE);
}

lv_obj_t *dial_layer(lv_obj_t *scr, lv_event_cb_t draw)
{
    lv_obj_t *o = lv_obj_create(scr);
    lv_obj_remove_style_all(o);
    lv_obj_set_size(o, lv_pct(100), lv_pct(100));
    lv_obj_remove_flag(o, LV_OBJ_FLAG_SCROLLABLE | LV_OBJ_FLAG_CLICKABLE);
    lv_obj_add_event_cb(o, draw, LV_EVENT_DRAW_MAIN, NULL);
    return o;
}

lv_font_t *dial_font(int size)
{
    static struct {
        int size;
        lv_font_t *font;
    } made[12];
    size_t i = 0;
    while (i < sizeof(made) / sizeof(made[0]) && made[i].font) {
        if (made[i].size == size) {
            return made[i].font;
        }
        i++;
    }
    lv_font_t *font = lv_tiny_ttf_create_data(ttf_start, ttf_end - ttf_start, size);
    if (i < sizeof(made) / sizeof(made[0])) {
        made[i].size = size;
        made[i].font = font;
    }
    return font;
}

lv_obj_t *dial_label(lv_obj_t *parent, const lv_font_t *font, uint32_t color)
{
    lv_obj_t *l = lv_label_create(parent);
    lv_label_set_text(l, "");
    lv_obj_set_style_text_font(l, font, 0);
    lv_obj_set_style_text_color(l, lv_color_hex(color), 0);
    return l;
}

static void set_text(lv_obj_t *label, const char *txt)
{
    if (strcmp(lv_label_get_text(label), txt) != 0) {
        lv_label_set_text(label, txt);
    }
}

void dial_text_create(dial_text_t *t, lv_obj_t *scr)
{
    lv_font_t *small = dial_font(28);
    t->time = dial_label(scr, small, DIAL_COL_TICK);
    lv_obj_align(t->time, LV_ALIGN_TOP_MID, 0, 12);
    t->date = dial_label(scr, small, DIAL_COL_TICK); /* side by side, clear of the rounded corners */
    lv_obj_align(t->date, LV_ALIGN_BOTTOM_MID, -62, -12);
    t->batt = dial_label(scr, small, DIAL_COL_TICK);
    lv_obj_align(t->batt, LV_ALIGN_BOTTOM_MID, 62, -12);
}

void dial_text_time(dial_text_t *t, const struct tm *tm)
{
    char txt[12];
    strftime(txt, sizeof(txt), "%H:%M", tm);
    set_text(t->time, txt);
    strftime(txt, sizeof(txt), "%d %b", tm);
    set_text(t->date, txt);
}

void dial_text_battery(dial_text_t *t, const battery_info_t *b, bool blink)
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
    set_text(t->batt, txt);
}

void dial_text_low_battery(dial_text_t *t)
{
    set_text(t->date, "LOW");
    set_text(t->batt, "BATT");
}
