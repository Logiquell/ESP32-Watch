/* Keeps the current watch face and forwards the face_* calls to it. */
#include "face.h"

static const face_ops_t *const FACES[FACE_COUNT] = {
    [FACE_FLIP]    = &face_flip,
    [FACE_LCD]     = &face_lcd,
    [FACE_DECIMAL] = &face_decimal,
    [FACE_24H]     = &face_24h,
    [FACE_NIXIE]   = &face_nixie,
    [FACE_WANDER]  = &face_wander,
};

static lv_obj_t *s_scr[FACE_COUNT];
static int s_id = FACE_FLIP;

lv_obj_t *face_select(int id)
{
    s_id = (id >= 0 && id < FACE_COUNT) ? id : FACE_FLIP;
    if (!s_scr[s_id]) {
        s_scr[s_id] = lv_obj_create(NULL);
        FACES[s_id]->create(s_scr[s_id]);
    }
    FACES[s_id]->skip_animation(); /* a face kept from earlier shows an old time: jump, don't animate */
    return s_scr[s_id];
}

const char *face_name(int id)
{
    return (id >= 0 && id < FACE_COUNT) ? FACES[id]->name : "?";
}

void face_set_time(const struct tm *tm, int ms, bool blink) { FACES[s_id]->set_time(tm, ms, blink); }
void face_set_battery(const battery_info_t *b, bool blink)  { FACES[s_id]->set_battery(b, blink); }
void face_set_sync(wifi_time_state_t state, bool blink)     { FACES[s_id]->set_sync(state, blink); }
void face_show_low_battery(void)                            { FACES[s_id]->show_low_battery(); }
void face_skip_animation(void)                              { FACES[s_id]->skip_animation(); }
