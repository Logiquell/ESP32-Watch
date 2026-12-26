#pragma once

#include <stdint.h>

/*
 * French Revolutionary (decimal) time: a day has 10 hours of 100 minutes of 100 seconds,
 * counted from local midnight. One decimal second is 864 ms.
 * Plain integer maths with no ESP-IDF dependencies, so it can be tested on a PC.
 */
#define DAY_MS         86400000
#define DEC_HOUR_MS    8640000
#define DEC_MINUTE_MS  86400
#define DEC_SECOND_MS  864

/* Milliseconds since local midnight. A leap second (sec = 60) is held at the last ms. */
static inline int32_t day_ms(int hour, int min, int sec, int ms)
{
    if (sec > 59) {
        sec = 59;
        ms = 999;
    }
    return ((hour * 60 + min) * 60 + sec) * 1000 + ms;
}

/* Hand angles in tenths of a degree, clockwise from the top (0-3599). */
static inline int dec_hour_angle(int32_t t)   { return t / (DAY_MS / 3600); }                       /* once a day */
static inline int dec_minute_angle(int32_t t) { return (t % DEC_HOUR_MS) / (DEC_HOUR_MS / 3600); }  /* once per decimal hour */
static inline int dec_second_angle(int32_t t) { return (t % DEC_MINUTE_MS) / (DEC_MINUTE_MS / 3600); }
