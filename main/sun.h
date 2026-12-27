#pragma once

#include <math.h>

/*
 * Position of the sun for a date and place, for shading a 24-hour dial. Low-precision formulas
 * from the Astronomical Almanac; good to a few minutes at high latitudes, less elsewhere.
 * No ESP-IDF dependencies, so it can be tested on a PC.
 */
#define SUN_RAD 0.01745329252f

/* Sun altitudes, in degrees, where one kind of light turns into the next. */
#define SUN_ALT_DAY      (-0.833f) /* sunrise and sunset, including refraction */
#define SUN_ALT_CIVIL    (-6.0f)
#define SUN_ALT_NAUTICAL (-12.0f)
#define SUN_ALT_ASTRO    (-18.0f)

typedef struct {
    float decl;     /* declination, degrees */
    float noon_utc; /* when the sun is highest, minutes after 00:00 UTC (can be <0 or >1440) */
} sun_day_t;

/* yday: 0 = 1 January, as in struct tm. lon: degrees, east positive. Valid 2000-2099. */
static inline sun_day_t sun_day(int year, int yday, float lon)
{
    int y = year - 2000;
    float n = (float)(y * 365 + (y + 3) / 4 + yday); /* days since 2000-01-01 12:00 UTC */
    float mean = fmodf(280.460f + 0.9856474f * n, 360.0f);
    float g = fmodf(357.528f + 0.9856003f * n, 360.0f) * SUN_RAD;
    float lambda = (mean + 1.915f * sinf(g) + 0.020f * sinf(2 * g)) * SUN_RAD;
    float eps = 23.439f * SUN_RAD;
    float ra = atan2f(cosf(eps) * sinf(lambda), cosf(lambda)) / SUN_RAD;
    float eot = fmodf(mean - ra + 540.0f, 360.0f) - 180.0f; /* equation of time, degrees */
    return (sun_day_t){
        .decl = asinf(sinf(eps) * sinf(lambda)) / SUN_RAD,
        .noon_utc = 720.0f - 4.0f * (lon + eot),
    };
}

/* Minutes before and after solar noon that the sun is above `alt`: 0 = never, 720 = all day. */
static inline float sun_half_span(float decl, float lat, float alt)
{
    float c = (sinf(alt * SUN_RAD) - sinf(lat * SUN_RAD) * sinf(decl * SUN_RAD)) /
              (cosf(lat * SUN_RAD) * cosf(decl * SUN_RAD));
    return c >= 1.0f ? 0.0f : c <= -1.0f ? 720.0f : acosf(c) / SUN_RAD * 4.0f;
}

/* Minutes of daylight on a day; yday can be -1 for the last day of the year before. */
static inline float sun_day_length(int year, int yday, float lat, float lon)
{
    return 2 * sun_half_span(sun_day(year, yday, lon).decl, lat, SUN_ALT_DAY);
}
