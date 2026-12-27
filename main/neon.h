#pragma once

#include <math.h>
#include <stdint.h>
#include <string.h>

/*
 * Paints the glowing digits of the Nixie face. tools/nixie_gen.py stores, for each digit, how
 * far every pixel is from the lit line. The nearest line of all digits decides how bright a
 * pixel is, so their glows join up, and one table turns distance into colour. No ESP-IDF
 * dependencies, so it can be tested on a PC.
 * The colours are also used by the segment faces (segment.h).
 */

/* Keep in step with tools/nixie_gen.py. */
#define NEON_TILE_W 174
#define NEON_TILE_H 260
#define NEON_COLON  10  /* tile index */
#define NEON_TILES  11
#define NEON_UNITS  4   /* distance steps per pixel */
#define NEON_REACH  62  /* px, where the glow ends; also the margin around each digit */

#define NEON_W      410 /* the painted picture: full screen width */
#define NEON_COLORS 8

typedef struct {
    float halo[3], core[3]; /* red, green, blue; linear light, 0-1 */
} neon_color_t;

static const neon_color_t NEON_COLOR[NEON_COLORS] = {
    {{1.00f, 0.20f, 0.015f}, {1.000f, 0.620f, 0.250f}}, /* orange, as a real tube */
    {{1.00f, 0.02f, 0.03f},  {1.000f, 0.311f, 0.267f}}, /* red */
    {{1.00f, 0.03f, 0.32f},  {1.000f, 0.417f, 0.576f}}, /* pink */
    {{0.42f, 0.06f, 1.00f},  {0.631f, 0.413f, 1.000f}}, /* violet */
    {{0.03f, 0.20f, 1.00f},  {0.367f, 0.610f, 1.000f}}, /* blue */
    {{0.00f, 0.62f, 0.75f},  {0.400f, 0.791f, 0.863f}}, /* cyan */
    {{0.03f, 0.80f, 0.10f},  {0.467f, 0.890f, 0.405f}}, /* green */
    {{1.00f, 0.48f, 0.01f},  {1.000f, 0.714f, 0.306f}}, /* yellow */
};

/* Linear light to a screen value, both 0-1. */
static inline float neon_gamma(float v)
{
    return v <= 0 ? 0 : v >= 1 ? 1 : powf(v, 1 / 2.2f);
}

/* 0xRRGGBB of a colour's halo at a brightness, for the frame and the texts. */
static inline uint32_t neon_rgb(int color, float brightness)
{
    uint32_t rgb = 0;
    for (int c = 0; c < 3; c++) {
        rgb = rgb << 8 | (uint32_t)(255 * neon_gamma(NEON_COLOR[color].halo[c] * brightness) + 0.5f);
    }
    return rgb;
}

/* Screen values 0-1 to RGB565. d: 0-15, varied from pixel to pixel by neon_dither(). */
static inline uint16_t neon_565(const float v[3], int d)
{
    static const uint8_t BAYER[16] = {0, 8, 2, 10, 12, 4, 14, 6, 3, 11, 1, 9, 15, 7, 13, 5};
    static const int MAX[3] = {31, 63, 31};
    int q[3];
    for (int c = 0; c < 3; c++) {
        q[c] = (int)(v[c] * MAX[c] + (v[c] > 0.004f ? (BAYER[d] + 0.5f) / 16 : 0));
        q[c] = q[c] > MAX[c] ? MAX[c] : q[c];
    }
    return (uint16_t)(q[0] << 11 | q[1] << 5 | q[2]);
}

static inline int neon_dither(int x, int y)
{
    return (y & 3) << 2 | (x & 3);
}

/* RGB565 for each distance, in 16 versions for dithering: the dim glow would show bands. */
typedef uint16_t neon_table_t[16][256];

static inline void neon_table(neon_table_t table, int color)
{
    const neon_color_t *n = &NEON_COLOR[color];
    for (int i = 0; i < 256; i++) {
        float x = i / (float)NEON_UNITS;
        float core = x < 2 ? 1 : x > 3 ? 0 : 3 - x;
        float fade = x < NEON_REACH ? 1 - x / NEON_REACH : 0;
        float glow = (0.60f * expf(-x / 3.2f) + 0.13f * expf(-x / 11) + 0.03f * expf(-x / 30)) * fade;
        float v[3];
        for (int c = 0; c < 3; c++) {
            v[c] = neon_gamma(core * n->core[c] + glow * n->halo[c] * (1 - 0.55f * core));
        }
        for (int d = 0; d < 16; d++) {
            table[d][i] = neon_565(v, d);
        }
    }
}

/* Add a tile to the distance field, left edge at x (may stick out of the picture). */
static inline void neon_add(uint8_t *field, const uint8_t *tiles, int tile, int x)
{
    const uint8_t *src = tiles + tile * NEON_TILE_W * NEON_TILE_H;
    int from = x < 0 ? -x : 0;
    int to = x + NEON_TILE_W > NEON_W ? NEON_W - x : NEON_TILE_W;
    for (int row = 0; row < NEON_TILE_H; row++) {
        const uint8_t *s = src + row * NEON_TILE_W;
        uint8_t *f = field + row * NEON_W + x;
        for (int i = from; i < to; i++) {
            if (s[i] < f[i]) {
                f[i] = s[i];
            }
        }
    }
}

/* Paint HH:MM. field: NEON_W x NEON_TILE_H bytes to work in. out: as many RGB565 pixels. */
static inline void neon_paint(uint16_t *out, uint8_t *field, const uint8_t *tiles,
                              const neon_table_t table, const int digits[4])
{
    static const int CENTER[4] = {52, 148, 262, 358};
    memset(field, 255, NEON_W * NEON_TILE_H);
    for (int i = 0; i < 4; i++) {
        neon_add(field, tiles, digits[i], CENTER[i] - NEON_TILE_W / 2);
    }
    neon_add(field, tiles, NEON_COLON, (NEON_W - NEON_TILE_W) / 2);
    for (int y = 0; y < NEON_TILE_H; y++) {
        for (int x = 0; x < NEON_W; x++) {
            *out++ = table[neon_dither(x, y)][*field++];
        }
    }
}
