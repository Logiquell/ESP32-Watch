/*
 * Raise-to-wake detection from the accelerometer's gravity vector.
 *
 * FACE_AXIS is the acceleration along the axis out of the screen: about +1000 mg with the
 * watch lying face up, about 0 with the arm hanging down (screen vertical), negative face
 * down. A raise is: the screen was clearly NOT facing up within the last LOOKBACK_SAMPLES,
 * and now it clearly IS, for UP_SAMPLES in a row. Requiring that transition keeps it from
 * waking while the watch lies still on a table, or after the screen timed out mid-view.
 */
#include "raise.h"

#include <stdlib.h>
#include "esp_log.h"
#include "imu.h"

static const char *TAG = "raise";

/* Set to 1 to log the accelerometer once a second while the screen is dark (tuning). */
#define RAISE_DEBUG_LOG   0

#define FACE_SIGN         (-1)   /* measured: z = -1026 mg lying face up, so the screen faces -z */
#define UP_MG             600    /* facing you: face axis above this (about 53 deg from vertical) */
#define DOWN_MG           300    /* not facing you: face axis below this */
#define UP_SAMPLES        2      /* ~200 ms facing you */
#define LOOKBACK_SAMPLES  15     /* "not facing" must be within the last ~1.5 s */

static bool s_available;
static bool s_enabled;
static int s_since_down = LOOKBACK_SAMPLES + 1; /* samples since last "not facing" */
static int s_up_count;

bool raise_available(void) { return s_available; }
bool raise_enabled(void) { return s_available && s_enabled; }

void raise_reset(void)
{
    s_since_down = LOOKBACK_SAMPLES + 1;
    s_up_count = 0;
}

void raise_set_enabled(bool on)
{
    s_enabled = on;
    if (s_available) {
        imu_accel_enable(on);
    }
    raise_reset();
}

void raise_init(bool enabled)
{
    s_available = imu_init() == ESP_OK;
    if (!s_available) {
        ESP_LOGW(TAG, "IMU not available: raise-to-wake disabled");
    }
    raise_set_enabled(enabled);
}

bool raise_check(void)
{
    if (!raise_enabled()) {
        return false;
    }
    int16_t x, y, z;
    if (imu_read_mg(&x, &y, &z) != ESP_OK) {
        return false;
    }
    int face = FACE_SIGN * z;

#if RAISE_DEBUG_LOG
    static int n;
    if (++n % 10 == 0) {
        ESP_LOGI(TAG, "accel mg x=%d y=%d z=%d", x, y, z);
    }
#endif

    if (face < DOWN_MG) {
        s_since_down = 0;
        s_up_count = 0;
        return false;
    }
    if (s_since_down <= LOOKBACK_SAMPLES) {
        s_since_down++;
    }
    if (face > UP_MG && s_since_down <= LOOKBACK_SAMPLES) {
        if (++s_up_count >= UP_SAMPLES) {
            ESP_LOGI(TAG, "raise detected (x=%d y=%d z=%d)", x, y, z);
            raise_reset();
            return true;
        }
    } else {
        s_up_count = 0;
    }
    return false;
}
