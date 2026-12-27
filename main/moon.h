#pragma once

#include <math.h>
#include <stdint.h>

/*
 * Phase and picture of the moon. No ESP-IDF dependencies, so it can be tested on a PC.
 */

#define MOON_RAD 0.017453292519943295

/* Angles that describe where the moon and the sun are in their orbits, in radians. */
typedef struct {
    double days;      /* since 2000-01-01 12:00 UTC */
    double mean_elong_deg;
    double d;         /* mean elongation of the moon from the sun */
    double sun, moon; /* mean anomalies */
    double node;      /* moon's distance from its ascending node */
} moon_args_t;

/* unix_time: seconds since 1970, UTC. Constants: Meeus, Astronomical Algorithms. */
static inline moon_args_t moon_args(double unix_time)
{
    moon_args_t a;
    a.days = unix_time / 86400.0 - 10957.5;
    double t = a.days / 36525.0;
    a.mean_elong_deg = 297.8501921 + 445267.1114034 * t;
    a.d = fmod(a.mean_elong_deg, 360.0) * MOON_RAD;
    a.sun = fmod(357.5291092 + 35999.0502909 * t, 360.0) * MOON_RAD;
    a.moon = fmod(134.9633964 + 477198.8675055 * t, 360.0) * MOON_RAD;
    a.node = fmod(93.2720950 + 483202.0175233 * t, 360.0) * MOON_RAD;
    return a;
}

/* Largest periodic terms of the moon's longitude, in degrees, without the one for the sun. */
static inline double moon_lon_terms(const moon_args_t *a)
{
    return 6.289 * sin(a->moon) + 1.274 * sin(2 * a->d - a->moon) + 0.658 * sin(2 * a->d) + 0.214 * sin(2 * a->moon) -
           0.114 * sin(2 * a->node) + 0.059 * sin(2 * a->d - 2 * a->moon) +
           0.057 * sin(2 * a->d - a->sun - a->moon) + 0.053 * sin(2 * a->d + a->moon);
}

/*
 * How far the moon has moved ahead of the sun, in degrees: 0 = new, 90 = first quarter,
 * 180 = full, 270 = last quarter.
 */
static inline float moon_elongation(double unix_time)
{
    moon_args_t a = moon_args(unix_time);
    double e = fmod(a.mean_elong_deg + moon_lon_terms(&a) - 2.100 * sin(a.sun), 360.0);
    return (float)(e < 0 ? e + 360.0 : e);
}

/*
 * Height of the moon in degrees, measured from where it rises or sets: above 0 = up. Allows for
 * refraction, the moon's size and its distance. lat, lon: degrees, north and east positive.
 */
static inline float moon_height(double unix_time, double lat, double lon)
{
    moon_args_t a = moon_args(unix_time);
    double l = (fmod(218.3164477 + 13.17639647754579 * a.days, 360.0) + moon_lon_terms(&a) - 0.186 * sin(a.sun) +
                0.046 * sin(2 * a.d - a.sun) + 0.041 * sin(a.moon - a.sun) - 0.035 * sin(a.d) -
                0.030 * sin(a.sun + a.moon)) * MOON_RAD;
    double b = (5.128 * sin(a.node) + 0.281 * sin(a.moon + a.node) + 0.278 * sin(a.moon - a.node) +
                0.173 * sin(2 * a.d - a.node) + 0.055 * sin(2 * a.d + a.node - a.moon) +
                0.046 * sin(2 * a.d - a.node - a.moon) + 0.033 * sin(2 * a.d + a.node)) * MOON_RAD;
    double eps = 23.4393 * MOON_RAD;
    double ra = atan2(sin(l) * cos(eps) - tan(b) * sin(eps), cos(l));
    double sin_decl = sin(b) * cos(eps) + cos(b) * sin(eps) * sin(l);
    double hour = fmod(280.46061837 + 360.98564736629 * a.days + lon, 360.0) * MOON_RAD - ra;
    double alt = asin(sin(lat * MOON_RAD) * sin_decl +
                      cos(lat * MOON_RAD) * sqrt(1 - sin_decl * sin_decl) * cos(hour)) / MOON_RAD;
    double parallax = 0.9508 + 0.0518 * cos(a.moon) + 0.0095 * cos(2 * a.d - a.moon) + 0.0078 * cos(2 * a.d);
    return (float)(alt - (0.7275 * parallax - 0.5667));
}

/* When the moon is up during a day. */
#define MOON_SPANS 3
typedef struct {
    int count;
    struct {
        int from, to; /* minutes after the start of the day; 0 or 1440 = already or still up */
    } up[MOON_SPANS];
} moon_day_t;

static inline moon_day_t moon_day(double day_start, double lat, double lon)
{
    enum { STEP = 10 };
    moon_day_t day = {0};
    float prev = moon_height(day_start, lat, lon);
    if (prev > 0) {
        day.up[day.count++].from = 0;
    }
    for (int m = STEP; m <= 1440; m += STEP) {
        float h = moon_height(day_start + m * 60.0, lat, lon);
        int cross = m - STEP + (int)(STEP * prev / (prev - h) + 0.5f);
        if (h > 0 && prev <= 0) {
            if (day.count == MOON_SPANS) {
                break;
            }
            day.up[day.count++].from = cross;
        } else if (h <= 0 && prev > 0) {
            day.up[day.count - 1].to = cross;
        }
        prev = h;
    }
    if (prev > 0 && day.count > 0 && day.up[day.count - 1].to == 0) {
        day.up[day.count - 1].to = 1440;
    }
    return day;
}

/* Colour (0xRRGGBB) at x, y on a disc of radius 1: x to the right, y up, north at the top. */
static inline uint32_t moon_color(float x, float y, float elongation)
{
    /* The larger dark "seas" and two bright craters, as soft circles: x, y, radius, brightness. */
    static const float SPOT[][4] = {
        {-0.24f, 0.52f, 0.42f, -0.40f},  /* Imbrium */
        {0.27f, 0.44f, 0.28f, -0.42f},   /* Serenitatis */
        {0.46f, 0.14f, 0.32f, -0.44f},   /* Tranquillitatis */
        {0.80f, 0.29f, 0.15f, -0.42f},   /* Crisium */
        {0.76f, -0.12f, 0.22f, -0.34f},  /* Fecunditatis */
        {0.52f, -0.26f, 0.16f, -0.30f},  /* Nectaris */
        {0.02f, 0.24f, 0.16f, -0.24f},   /* Vaporum */
        {-0.68f, 0.24f, 0.38f, -0.36f},  /* Procellarum */
        {-0.56f, -0.10f, 0.34f, -0.32f},
        {-0.56f, -0.41f, 0.17f, -0.34f}, /* Humorum */
        {-0.24f, -0.32f, 0.30f, -0.32f}, /* Nubium */
        {-0.14f, -0.68f, 0.10f, 0.22f},  /* Tycho */
        {-0.33f, 0.16f, 0.09f, 0.28f},   /* Copernicus */
    };
    float r2 = x * x + y * y;
    if (r2 >= 1.0f) {
        return 0;
    }
    float e = elongation * 0.01745329f;
    float light = x * sinf(e) - sqrtf(1.0f - r2) * cosf(e); /* angle of the sun on the sphere */
    light = light < 0 ? 0 : light > 0.3f ? 1.0f : light / 0.3f;

    float wx = x + 0.030f * sinf(9 * y + 1) + 0.012f * sinf(23 * y + 17 * x); /* uneven shores */
    float wy = y + 0.030f * sinf(8 * x + 2) + 0.012f * sinf(21 * x - 19 * y);
    float plain = 1, bright = 0;
    for (unsigned i = 0; i < sizeof(SPOT) / sizeof(SPOT[0]); i++) {
        float dx = wx - SPOT[i][0], dy = wy - SPOT[i][1], r = SPOT[i][2];
        float s = 1.0f - (dx * dx + dy * dy) / (r * r);
        if (s <= 0) {
            continue;
        }
        s = s > 0.7f ? 1.0f : s / 0.7f;
        s = s * s * (3 - 2 * s); /* soft edge */
        if (SPOT[i][3] < 0) {
            plain *= 1 + SPOT[i][3] * s; /* neighbouring seas run together */
        } else {
            bright += SPOT[i][3] * s;
        }
    }
    plain = plain < 0.5f ? 0.5f : plain;
    float v = (0.84f * plain + bright) * (0.06f + 0.94f * light); /* a little earthshine */
    float edge = (1.0f - r2) * 60; /* smooth outline, about a pixel */
    v *= edge < 1 ? edge : 1;
    v = v > 1 ? 1 : v;
    return (uint32_t)(196 * v) << 16 | (uint32_t)(196 * v) << 8 | (uint32_t)(186 * v);
}
