#pragma once

#include <stdbool.h>
#include <stdint.h>

/*
 * User settings changed on the watch, kept in NVS (survive reboots and reflashing).
 * Defaults come from menuconfig (Watch menu) until something is changed on the watch.
 */
typedef struct {
    uint8_t  brightness;  /* % */
    uint16_t timeout_s;   /* screen off after this many seconds without touch */
    bool     raise_wake;  /* raise-to-wake on */
    uint8_t  face;        /* face_id_t */
} settings_t;

/* Initialise NVS and read the saved settings (defaults if none). Call early in boot. */
void settings_load(settings_t *out);

/* Save a few seconds after the last call, so tapping +/- repeatedly writes flash once.
   Call with the LVGL lock held. */
void settings_save_later(const settings_t *s);

/*
 * Note in NVS about low-battery shutdowns, so it can be checked later whether one ran (the
 * statistics in RTC memory are lost when the power goes off).
 * retry: false when a shutdown starts, true once if the first power-off request didn't work.
 */
void shutdown_note_save(int percent, unsigned millivolts, bool retry);
void shutdown_note_log(void);
