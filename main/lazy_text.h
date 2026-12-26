#pragma once

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

/*
 * The words of the lazy watch face: the time in rough everyday English, and remarks about it.
 * No ESP-IDF dependencies, so it can be tested on a PC.
 */

typedef struct {
    const char *intro;  /* "It's about" / "It's nearly" */
    char line1[16];     /* "twenty" */
    char line2[16];     /* "to eleven", empty for noon and midnight */
} lazy_time_t;

/* The time to the nearest five minutes. */
void lazy_time(int hour, int min, lazy_time_t *out);

typedef struct {
    int hour, wday, mon, mday; /* as in struct tm */
    bool sun_up;
    bool again;                /* asked again within a minute */
    bool charging;
    int battery;               /* %, -1 = unknown */
} lazy_context_t;

/* Pick a remark that suits the situation, different from the last one where possible.
   t: the time being shown. random: any random number. */
void lazy_remark(const lazy_context_t *c, const lazy_time_t *t, uint32_t random, char *out, size_t size);
