#pragma once

#include <stdbool.h>

/*
 * Raise-to-wake: watches the accelerometer while the screen is dark and reports when the
 * watch is turned from "not facing you" to "facing you". All calls from the LVGL task.
 */

/* Find the IMU. Raise-to-wake stays unavailable if it isn't found. */
void raise_init(bool enabled);

void raise_set_enabled(bool on);  /* also switches the accelerometer on/off to save power */
bool raise_enabled(void);
bool raise_available(void);

/* Forget the motion history (call when the screen goes dark). */
void raise_reset(void);

/* Call every ~100 ms while the screen is dark. Returns true when it should wake. */
bool raise_check(void);
