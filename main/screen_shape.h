#pragma once

#include <math.h>

/*
 * The visible part of the 410 x 502 screen, measured on the watch: the glass hides 1 px at
 * each edge and rounds the corners with a radius of 114 px. No ESP-IDF dependencies, so it
 * can be tested on a PC.
 */
#define SCREEN_W      410
#define SCREEN_H      502
#define SCREEN_HIDDEN 1
#define SCREEN_R      114

/*
 * Point on a track that follows the edge of the glass clockwise. part: 0 = top middle, 1 = once
 * round, measured along the edge, so equal steps are equally far apart. inset: px in from the edge.
 */
static inline void screen_edge_point(float part, float inset, float *x, float *y)
{
    const float half_pi = 1.57079633f, r = SCREEN_R;
    const float a = SCREEN_W / 2.0f - SCREEN_HIDDEN - r; /* middle to the start of a corner */
    const float b = SCREEN_H / 2.0f - SCREEN_HIDDEN - r;
    const float corner = half_pi * r;
    /* Clockwise from the top middle: straight, corner, straight, ... */
    const float length[9] = {a, corner, 2 * b, corner, 2 * a, corner, 2 * b, corner, a};
    /* Centres of the corner circles, from the middle of the screen. */
    const float cx[4] = {a, a, -a, -a}, cy[4] = {-b, b, b, -b};

    float d = (part - floorf(part)) * (4 * a + 4 * b + 4 * corner);
    int i = 0;
    while (i < 8 && d > length[i]) {
        d -= length[i++];
    }
    /* Direction straight out of the glass, clockwise from up. On a straight piece it's fixed. */
    float angle = (i / 2) * half_pi + (i % 2 ? d / r : 0);
    float out_x = sinf(angle), out_y = -cosf(angle);
    float px, py; /* point on the lines through the corner circles' centres */
    if (i % 2) {
        px = cx[i / 2];
        py = cy[i / 2];
    } else {
        int from = (i / 2 + 3) % 4; /* the corner before this straight piece */
        float along = i == 0 ? a + d : d; /* the first piece starts halfway */
        px = cx[from] - out_y * along;
        py = cy[from] + out_x * along;
    }
    *x = SCREEN_W / 2.0f + px + out_x * (r - inset);
    *y = SCREEN_H / 2.0f + py + out_y * (r - inset);
}
