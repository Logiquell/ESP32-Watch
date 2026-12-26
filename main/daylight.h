#pragma once

#include <stdbool.h>
#include <time.h>

/* Daylight at the place set in menuconfig (used by the 24-hour and lazy faces). */
#define DAYLIGHT_LAT (CONFIG_WATCH_LATITUDE_X100 / 100.0f)
#define DAYLIGHT_LON (CONFIG_WATCH_LONGITUDE_X100 / 100.0f)

/* Solar noon in local minutes after midnight, and the sun's declination in degrees. */
void daylight_today(const struct tm *local, int *noon, float *decl);

/* Is the sun above the horizon? */
bool daylight_sun_is_up(const struct tm *local);
