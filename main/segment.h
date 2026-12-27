#pragma once

#include "neon.h"

/*
 * Paints the two segment faces: glowing segments on black, or dark ones on a coloured backlight.
 * tools/segment_gen.py stores, for each digit, how far every pixel is from the edge of the lit
 * segments. Pictures and distance fields cover the whole screen. No ESP-IDF dependencies, so
 * it can be tested on a PC.
 */

#define SEG_W 410
#define SEG_H 502

/* Keep in step with tools/segment_gen.py. */
#define SEG_UNITS 3.5f /* distance steps per pixel */
#define SEG_ZERO  28   /* value at the edge of a segment; smaller = inside */
#define SEG_BIG_W 208
#define SEG_BIG_H 274
#define SEG_CHAR_W 83
#define SEG_CHAR_H 102
#define SEG_BATT_W 122
#define SEG_BATT_H 84
#define SEG_COLON  10  /* large tile after the digits */
#define SEG_CHARS  "0123456789ABCDEFGHIJLMNOPRSTUVWY%^*" /* ^ = lightning bolt, * = every segment */
#define SEG_BARS   5   /* of the battery symbol */
#define SEG_BIG_BYTES  (SEG_BIG_W * SEG_BIG_H)
#define SEG_CHAR_BYTES (SEG_CHAR_W * SEG_CHAR_H)
#define SEG_BATT_BYTES (SEG_BATT_W * SEG_BATT_H)
#define SEG_BYTES (11 * SEG_BIG_BYTES + (sizeof(SEG_CHARS) - 1) * SEG_CHAR_BYTES + (SEG_BARS + 1) * SEG_BATT_BYTES)

/* Where the tiles go. They include the glow: 62 px around large digits, 24 px around the rest. */
#define SEG_DATE_Y  66
#define SEG_BIG_Y   114
#define SEG_LEVEL_Y 336 /* battery */

/* The texts: a space leaves a character dark. */
#define SEG_DATE_LEN  8 /* "SUN27DEC" */
#define SEG_LEVEL_LEN 5 /* " 87%^" */

typedef struct {
    int x, y, w, h;
} seg_rect_t;

static const seg_rect_t SEG_ALL = {0, 0, SEG_W, SEG_H};
static const seg_rect_t SEG_GLOW = {0, SEG_DATE_Y, SEG_W, SEG_LEVEL_Y + SEG_CHAR_H - SEG_DATE_Y}; /* all that glows */
static const seg_rect_t SEG_LEVEL = {46, SEG_LEVEL_Y, 319, SEG_CHAR_H};

/* Lookup tables for one colour. */
typedef struct {
    uint16_t glow[4][16][256];  /* [strength of the unlit segment][dither][distance] */
    uint16_t light[16][256];    /* [dither][brightness] of the backlight */
    uint8_t segment[256];       /* backlight left by a segment, by distance */
    uint8_t shadow[256];        /* and by its shadow */
} seg_table_t;

static inline float seg_clamp(float v)
{
    return v < 0 ? 0 : v > 1 ? 1 : v;
}

static inline float seg_distance(int value)
{
    return (value - SEG_ZERO) / SEG_UNITS;
}

static inline void seg_table(seg_table_t *t, int color)
{
    const neon_color_t *n = &NEON_COLOR[color];
    float v[3];
    for (int i = 0; i < 256; i++) {
        float d = seg_distance(i), x = d > 0 ? d : 0;
        float lit = seg_clamp(0.5f - d);
        float inner = seg_clamp(-d / 5);
        float fade = seg_clamp(1 - x / 62);
        float glow = (0.42f * expf(-x / 3.2f) + 0.11f * expf(-x / 11) + 0.03f * expf(-x / 30)) * fade;
        for (int unlit = 0; unlit < 4; unlit++) {
            for (int c = 0; c < 3; c++) {
                float around = (glow * (1 - lit) + 0.022f * unlit / 3) * n->halo[c];
                float inside = n->halo[c] * (1 - inner) * 0.75f + n->core[c] * (0.35f + 0.65f * inner) * 0.9f;
                v[c] = neon_gamma(around * (1 - lit) + inside * lit);
            }
            for (int k = 0; k < 16; k++) {
                t->glow[unlit][k][i] = neon_565(v, k);
            }
        }
        for (int c = 0; c < 3; c++) {
            v[c] = i / 255.0f * neon_gamma(0.62f * (0.72f * n->halo[c] + 0.28f * n->core[c]));
        }
        for (int k = 0; k < 16; k++) {
            t->light[k][i] = neon_565(v, k);
        }
        t->segment[i] = (uint8_t)(255 * neon_gamma(1 - 0.98f * lit));
        t->shadow[i] = (uint8_t)(255 * neon_gamma(1 - 0.28f * lit));
    }
}

/* Add a tile to a distance field, top left corner at x, y (x may stick out of the screen). */
static inline void seg_add(uint8_t *field, const uint8_t *tile, int w, int h, int x, int y)
{
    int from = x < 0 ? -x : 0;
    int to = x + w > SEG_W ? SEG_W - x : w;
    for (int row = 0; row < h; row++) {
        const uint8_t *s = tile + row * w;
        uint8_t *f = field + (y + row) * SEG_W + x;
        for (int i = from; i < to; i++) {
            if (s[i] < f[i]) {
                f[i] = s[i];
            }
        }
    }
}

static inline void seg_char(uint8_t *field, const uint8_t *tiles, char c, int x, int y)
{
    static const char CHARS[] = SEG_CHARS;
    const char *at = c && c != ' ' ? strchr(CHARS, c) : NULL;
    if (at) {
        seg_add(field, tiles + 11 * SEG_BIG_BYTES + (at - CHARS) * SEG_CHAR_BYTES, SEG_CHAR_W, SEG_CHAR_H, x, y);
    }
}

/* Fill a field with HH:MM (digits = NULL: none lit) and a date of SEG_DATE_LEN characters. */
static inline void seg_time(uint8_t *field, const uint8_t *tiles, const int digits[4], const char *date)
{
    static const int X[4] = {-47, 41, 154, 242};
    static const int DATE_X[SEG_DATE_LEN] = {10, 48, 86, 144, 182, 240, 278, 316};
    memset(field, 255, SEG_W * SEG_H);
    if (digits) {
        for (int i = 0; i < 4; i++) {
            seg_add(field, tiles + digits[i] * SEG_BIG_BYTES, SEG_BIG_W, SEG_BIG_H, X[i], SEG_BIG_Y);
        }
        seg_add(field, tiles + SEG_COLON * SEG_BIG_BYTES, SEG_BIG_W, SEG_BIG_H, 97, SEG_BIG_Y);
    }
    for (int i = 0; i < SEG_DATE_LEN && date[i]; i++) {
        seg_char(field, tiles, date[i], DATE_X[i], SEG_DATE_Y);
    }
}

/* Add the battery: a symbol with 0-5 bars (-1 = no symbol) and SEG_LEVEL_LEN characters. */
static inline void seg_level(uint8_t *field, const uint8_t *tiles, int bars, const char *text)
{
    const uint8_t *symbols = tiles + SEG_BYTES - (SEG_BARS + 1) * SEG_BATT_BYTES;
    if (bars >= 0) {
        seg_add(field, symbols + bars * SEG_BATT_BYTES, SEG_BATT_W, SEG_BATT_H, 46, SEG_LEVEL_Y + 9);
    }
    for (int i = 0; i < SEG_LEVEL_LEN && text[i]; i++) {
        seg_char(field, tiles, text[i], 130 + i * 38, SEG_LEVEL_Y);
    }
}

/*
 * What never changes, from a field with every segment lit. unlit: 0-3, how much of a pixel is
 * covered by a segment. light: brightness of the backlight, dimmer towards the edge.
 */
static inline void seg_background(uint8_t *unlit, uint8_t *light, const uint8_t *all_lit)
{
    for (int y = 0; y < SEG_H; y++) {
        float dy = (y + 0.5f - SEG_H / 2) / (SEG_H / 2);
        for (int x = 0; x < SEG_W; x++) {
            float dx = (x + 0.5f - SEG_W / 2) / (SEG_W / 2);
            float r2 = dx * dx + dy * dy;
            float covered = seg_clamp(0.5f - seg_distance(*all_lit++));
            *unlit++ = (uint8_t)(3 * covered + 0.5f);
            *light++ = (uint8_t)(255 * neon_gamma((1 - 0.48f * (r2 > 1.96f ? 1.96f : r2)) * (1 - 0.10f * covered)));
        }
    }
}

static inline void seg_paint_glow(uint16_t *out, const uint8_t *field, const uint8_t *unlit,
                                  const seg_table_t *t, seg_rect_t r)
{
    for (int y = r.y; y < r.y + r.h; y++) {
        for (int x = r.x, i = y * SEG_W + r.x; x < r.x + r.w; x++, i++) {
            out[i] = t->glow[unlit[i]][neon_dither(x, y)][field[i]];
        }
    }
}

static inline void seg_paint_backlight(uint16_t *out, const uint8_t *field, const uint8_t *light,
                                       const seg_table_t *t, seg_rect_t r)
{
    const int shift = 3 * SEG_W + 2; /* the shadow falls 2 px right and 3 px down */
    for (int y = r.y; y < r.y + r.h; y++) {
        for (int x = r.x, i = y * SEG_W + r.x; x < r.x + r.w; x++, i++) {
            int shadow = i >= shift ? t->shadow[field[i - shift]] : 255;
            out[i] = t->light[neon_dither(x, y)][light[i] * t->segment[field[i]] / 255 * shadow / 255];
        }
    }
}
