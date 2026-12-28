#pragma once

#include <math.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>
#include "screen_shape.h"

/*
 * Paints the two Pac-Man faces into a 410 x 502 RGB565 picture. No ESP-IDF dependencies, so
 * it can be tested on a PC.
 *
 * A track is a closed loop of steps, walked once a minute. Every other step has a dot, where
 * Pac-Man's mouth is closed; on the empty steps between them it's open.
 *   Edge: 60 steps along the edge of the glass, one a second, 30 dots.
 *   Maze: 120 steps along a winding path, two a second, 60 dots.
 */
#define PAC_W         SCREEN_W
#define PAC_H         SCREEN_H
#define PAC_MAX_STEPS 120
#define PAC_POWER     4       /* power pellets */
#define PAC_GHOSTS    2
#define PAC_SPRITES   (1 + PAC_GHOSTS)

#define PAC_ERASE_R   14.7f   /* just inside the walls; everything that moves fits in it */
#define PAC_WALL_R    16.3f   /* from the path to the middle of the wall */
#define PAC_SCARED    10      /* steps that the ghosts stay blue after a power pellet */

#define PAC_BLACK     0x000000
#define PAC_YELLOW    0xFFE600
#define PAC_DOT       0xFFB897
#define PAC_WALL      0x283CFF
#define PAC_WHITE     0xFFFFFF
#define PAC_CYAN      0x00DEDE
#define PAC_PINK      0xFFB8FF
#define PAC_RED       0xFF0000
#define PAC_BLUE      0x2121FF
#define PAC_PUPIL     0x1414C8

typedef struct { float x, y; } pac_point_t;
typedef struct { int x, y, w, h; } pac_rect_t;

typedef struct {
    int steps;               /* per minute: 60 or 120 */
    int first_dot;           /* 0 = dots on even steps, 1 = on odd steps */
    int ghosts;
    float radius;            /* Pac-Man's */
    int power[PAC_POWER];    /* steps with a power pellet */
    pac_point_t at[PAC_MAX_STEPS];
} pac_track_t;

static inline uint16_t pac_565(int r, int g, int b)
{
    return (uint16_t)((r >> 3) << 11 | (g >> 2) << 5 | b >> 3);
}

static inline uint16_t pac_color(uint32_t c)
{
    return pac_565(c >> 16 & 0xFF, c >> 8 & 0xFF, c & 0xFF);
}

/* ---- Tracks ------------------------------------------------------------------------- */

static inline void pac_track_edge(pac_track_t *t)
{
    *t = (pac_track_t){.steps = 60, .first_dot = 1, .radius = 13, .power = {7, 23, 37, 53}}; /* nearest the corners */
    for (int i = 0; i < t->steps; i++) {
        screen_edge_point(i / 60.0f, 19, &t->at[i].x, &t->at[i].y);
    }
}

/*
 * The maze is a grid of 10 x 12 cells. The path visits 60 of them, leaving out the corners,
 * which are behind the glass, and the middle, where the time is. It's the same in all four
 * quarters, so only the way from the top middle to the right side is stored.
 */
static inline void pac_track_maze(pac_track_t *t)
{
    static const uint8_t PART[15][2] = { /* column, row */
        {5, 1}, {5, 0}, {6, 0}, {6, 1}, {6, 2}, {7, 2}, {7, 1}, {7, 0}, {8, 0}, {8, 1}, {9, 1},
        {9, 2}, {9, 3}, {9, 4}, {9, 5},
    };
    *t = (pac_track_t){.steps = 120, .first_dot = 0, .ghosts = PAC_GHOSTS, .radius = 12.5f, .power = {16, 42, 76, 102}};
    for (int i = 0; i < 60; i++) {
        int quarter = i / 15, k = i % 15;
        const uint8_t *cell = PART[quarter % 2 ? 14 - k : k]; /* mirrored quarters run backwards */
        int col = quarter < 2 ? cell[0] : 9 - cell[0];
        int row = quarter == 0 || quarter == 3 ? cell[1] : 11 - cell[1];
        t->at[2 * i] = (pac_point_t){34 + 38 * col, 31 + 40 * row};
    }
    for (int i = 1; i < 120; i += 2) { /* halfway between two dots */
        pac_point_t a = t->at[i - 1], b = t->at[(i + 1) % 120];
        t->at[i] = (pac_point_t){(a.x + b.x) / 2, (a.y + b.y) / 2};
    }
}

static inline bool pac_has_dot(const pac_track_t *t, int step)
{
    return step % 2 == t->first_dot;
}

static inline bool pac_is_power(const pac_track_t *t, int step)
{
    for (int i = 0; i < PAC_POWER; i++) {
        if (t->power[i] == step) {
            return true;
        }
    }
    return false;
}

static inline bool pac_ghosts_scared(const pac_track_t *t, int step)
{
    for (int i = 0; i < PAC_POWER; i++) {
        if (step >= t->power[i] && step < t->power[i] + PAC_SCARED) {
            return true;
        }
    }
    return false;
}

/* ---- Shapes ------------------------------------------------------------------------- */

typedef enum { PAC_SHAPE_DISC, PAC_SHAPE_MOUTH, PAC_SHAPE_GHOST, PAC_SHAPE_SCARED } pac_shape_t;

typedef struct {
    pac_shape_t shape;
    float r;
    float ux, uy;            /* direction it moves in, length 1 */
    uint32_t color;
} pac_sprite_t;

static inline bool pac_in_disc(float x, float y, float r)
{
    return x * x + y * y <= r * r;
}

/* Colour of a sprite at a point measured from its centre, or -1 outside it. */
static inline int32_t pac_sprite_at(const pac_sprite_t *s, float x, float y)
{
    if (s->shape == PAC_SHAPE_DISC) {
        return pac_in_disc(x, y, s->r) ? (int32_t)s->color : -1;
    }
    if (s->shape == PAC_SHAPE_MOUTH) {
        float ahead = x * s->ux + y * s->uy, side = fabsf(x * s->uy - y * s->ux);
        bool mouth = side < ahead * 0.9f; /* 42 degrees to each side */
        return pac_in_disc(x, y, s->r) && !mouth ? (int32_t)s->color : -1;
    }
    /* Ghost: round top, straight sides, three pointed feet. In units of its radius: */
    x /= s->r;
    y /= s->r;
    if (y < 0 ? !pac_in_disc(x, y, 1) : fabsf(x) > 1) {
        return -1;
    }
    float foot = fmodf(x + 1, 2 / 3.0f) * 3; /* 0..2 across a foot */
    if (y > 1 - 0.4f * fabsf(foot - 1)) {
        return -1;
    }
    float eye = fabsf(x) - 0.42f;
    if (s->shape == PAC_SHAPE_SCARED) {
        return pac_in_disc(eye, y + 0.15f, 0.16f) ? PAC_DOT : PAC_BLUE;
    }
    if (pac_in_disc(x - (x < 0 ? -0.42f : 0.42f) - s->ux * 0.14f, y + 0.2f - s->uy * 0.14f, 0.17f)) {
        return PAC_PUPIL; /* looks where it's going */
    }
    return pac_in_disc(eye, y + 0.2f, 0.3f) ? PAC_WHITE : (int32_t)s->color;
}

/* Paint a sprite on black, with 4 x 4 samples per pixel. */
static inline void pac_paint(uint16_t *px, pac_point_t c, const pac_sprite_t *s)
{
    int x0 = (int)(c.x - s->r) - 1, y0 = (int)(c.y - s->r) - 1, n = (int)(2 * s->r) + 4;
    for (int y = y0; y < y0 + n; y++) {
        for (int x = x0; x < x0 + n; x++) {
            int hits = 0, r = 0, g = 0, b = 0;
            for (int i = 0; i < 16; i++) {
                int32_t col = pac_sprite_at(s, x + 0.125f + (i % 4) * 0.25f - c.x, y + 0.125f + (i / 4) * 0.25f - c.y);
                if (col >= 0) {
                    hits++;
                    r += col >> 16 & 0xFF;
                    g += col >> 8 & 0xFF;
                    b += col & 0xFF;
                }
            }
            if (hits) {
                px[y * PAC_W + x] = pac_565(r / 16, g / 16, b / 16);
            }
        }
    }
}

static inline void pac_erase(uint16_t *px, pac_point_t c)
{
    for (int y = (int)(c.y - PAC_ERASE_R); y <= (int)(c.y + PAC_ERASE_R); y++) {
        for (int x = (int)(c.x - PAC_ERASE_R); x <= (int)(c.x + PAC_ERASE_R); x++) {
            if (pac_in_disc(x + 0.5f - c.x, y + 0.5f - c.y, PAC_ERASE_R)) {
                px[y * PAC_W + x] = 0;
            }
        }
    }
}

/* ---- Picture ------------------------------------------------------------------------ */

/* Walls on both sides of the path. field: PAC_W * PAC_H bytes to work in. */
static inline void pac_walls(uint16_t *px, uint8_t *field, const pac_track_t *t)
{
    memset(field, 0xFF, PAC_W * PAC_H); /* distance to the path in 1/8 px */
    for (int i = 0; i < t->steps; i++) {
        pac_point_t a = t->at[i], b = t->at[(i + 1) % t->steps];
        float x0 = fminf(a.x, b.x), x1 = fmaxf(a.x, b.x), y0 = fminf(a.y, b.y), y1 = fmaxf(a.y, b.y);
        for (int y = (int)y0 - 19; y < (int)y1 + 19; y++) {
            for (int x = (int)x0 - 19; x < (int)x1 + 19; x++) {
                float cx = x + 0.5f, cy = y + 0.5f; /* the pieces are horizontal or vertical */
                float dx = cx < x0 ? x0 - cx : cx > x1 ? cx - x1 : 0;
                float dy = cy < y0 ? y0 - cy : cy > y1 ? cy - y1 : 0;
                int d = (int)(sqrtf(dx * dx + dy * dy) * 8 + 0.5f);
                uint8_t *f = &field[y * PAC_W + x];
                if (d < *f) {
                    *f = (uint8_t)d;
                }
            }
        }
    }
    for (int i = 0; i < PAC_W * PAC_H; i++) {
        float cover = 1.5f - fabsf(field[i] / 8.0f - PAC_WALL_R); /* 2 px wide */
        if (cover > 0) {
            int k = cover < 1 ? (int)(cover * 256) : 256;
            px[i] = pac_565((PAC_WALL >> 16) * k >> 8, (PAC_WALL >> 8 & 0xFF) * k >> 8, (PAC_WALL & 0xFF) * k >> 8);
        }
    }
}

static inline int pac_ghost_step(const pac_track_t *t, int step, int ghost)
{
    static const uint8_t BEHIND[PAC_GHOSTS] = {8, 14};
    return (step - BEHIND[ghost] + t->steps) % t->steps;
}

static inline void pac_direction(const pac_track_t *t, int step, pac_sprite_t *s)
{
    pac_point_t a = t->at[(step + t->steps - 1) % t->steps], b = t->at[step], c = t->at[(step + 1) % t->steps];
    bool bend = t->ghosts == 0; /* on the edge track: along the curve; in the maze: straight ahead */
    float dx = c.x - (bend ? a.x : b.x), dy = c.y - (bend ? a.y : b.y), len = sqrtf(dx * dx + dy * dy);
    s->ux = dx / len;
    s->uy = dy / len;
}

static inline void pac_paint_dot(uint16_t *px, const pac_track_t *t, int step)
{
    pac_sprite_t s = {.shape = PAC_SHAPE_DISC, .r = pac_is_power(t, step) ? 7 : 3.2f, .color = PAC_DOT};
    pac_paint(px, t->at[step], &s);
}

/* Place of the sprites at a step: Pac-Man first, then the ghosts. Returns how many. */
static inline int pac_places(const pac_track_t *t, int step, pac_point_t out[PAC_SPRITES])
{
    out[0] = t->at[step];
    for (int i = 0; i < t->ghosts; i++) {
        out[1 + i] = t->at[pac_ghost_step(t, step, i)];
    }
    return 1 + t->ghosts;
}

static inline void pac_paint_sprites(uint16_t *px, const pac_track_t *t, int step)
{
    static const uint32_t COLORS[PAC_GHOSTS] = {PAC_RED, PAC_PINK};
    pac_sprite_t s;
    for (int i = t->ghosts - 1; i >= 0; i--) {
        int at = pac_ghost_step(t, step, i);
        s = (pac_sprite_t){.shape = pac_ghosts_scared(t, step) ? PAC_SHAPE_SCARED : PAC_SHAPE_GHOST, .r = 11.5f, .color = COLORS[i]};
        pac_direction(t, at, &s);
        pac_paint(px, t->at[at], &s);
    }
    s = (pac_sprite_t){.shape = pac_has_dot(t, step) ? PAC_SHAPE_DISC : PAC_SHAPE_MOUTH, .r = t->radius, .color = PAC_YELLOW};
    pac_direction(t, step, &s);
    pac_paint(px, t->at[step], &s);
}

/* Paint everything on the track from scratch; walls and texts stay as they are. */
static inline void pac_all(uint16_t *px, const pac_track_t *t, int step)
{
    for (int i = 0; i < t->steps; i++) {
        pac_erase(px, t->at[i]);
    }
    for (int i = step + 1; i < t->steps; i++) {
        if (pac_has_dot(t, i)) {
            pac_paint_dot(px, t, i);
        }
    }
    pac_paint_sprites(px, t, step);
}

/* Go one step ahead within the minute. changed: an area for each sprite. Returns how many. */
static inline int pac_next(uint16_t *px, const pac_track_t *t, int step, pac_rect_t changed[PAC_SPRITES])
{
    pac_point_t from[PAC_SPRITES], to[PAC_SPRITES];
    int n = pac_places(t, step - 1, from);
    pac_places(t, step, to);
    for (int i = 0; i < n; i++) {
        pac_erase(px, from[i]);
        pac_erase(px, to[i]);
    }
    /* Put back the dots that were under a ghost or partly erased. */
    for (int k = step + 1; k < t->steps; k++) {
        if (!pac_has_dot(t, k)) {
            continue;
        }
        for (int i = 0; i < n; i++) {
            pac_point_t p = t->at[k];
            if (pac_in_disc(p.x - from[i].x, p.y - from[i].y, 24) || pac_in_disc(p.x - to[i].x, p.y - to[i].y, 24)) {
                pac_erase(px, p);
                pac_paint_dot(px, t, k);
                break;
            }
        }
    }
    pac_paint_sprites(px, t, step);
    for (int i = 0; i < n; i++) {
        int x0 = (int)fminf(from[i].x, to[i].x) - 16, x1 = (int)fmaxf(from[i].x, to[i].x) + 17;
        int y0 = (int)fminf(from[i].y, to[i].y) - 16, y1 = (int)fmaxf(from[i].y, to[i].y) + 17;
        changed[i] = (pac_rect_t){x0, y0, x1 - x0, y1 - y0};
    }
    return n;
}

/* ---- Lettering: 8 x 8 cells with 7 x 7 characters, as in old arcade games ----------- */

/* Rows of a character, leftmost pixel in the highest bit. NULL = blank. '^' is a bolt. */
static inline const uint8_t *pac_glyph(char c)
{
    static const struct { char c; uint8_t rows[7]; } FONT[] = {
        {'0', {0x38, 0x4C, 0xC6, 0xC6, 0xC6, 0x64, 0x38}}, {'1', {0x30, 0x70, 0x30, 0x30, 0x30, 0x30, 0xFC}},
        {'2', {0x7C, 0xC6, 0x0E, 0x3C, 0x78, 0xE0, 0xFE}}, {'3', {0x7E, 0x0C, 0x18, 0x3C, 0x06, 0xC6, 0x7C}},
        {'4', {0x1C, 0x3C, 0x6C, 0xCC, 0xFE, 0x0C, 0x0C}}, {'5', {0xFC, 0xC0, 0xFC, 0x06, 0x06, 0xC6, 0x7C}},
        {'6', {0x3C, 0x60, 0xC0, 0xFC, 0xC6, 0xC6, 0x7C}}, {'7', {0xFE, 0xC6, 0x0C, 0x18, 0x30, 0x30, 0x30}},
        {'8', {0x7C, 0xC6, 0xC6, 0x7C, 0xC6, 0xC6, 0x7C}}, {'9', {0x7C, 0xC6, 0xC6, 0x7E, 0x06, 0x0C, 0x78}},
        {'A', {0x38, 0x6C, 0xC6, 0xC6, 0xFE, 0xC6, 0xC6}}, {'B', {0xFC, 0xC6, 0xC6, 0xFC, 0xC6, 0xC6, 0xFC}},
        {'C', {0x3C, 0x66, 0xC0, 0xC0, 0xC0, 0x66, 0x3C}}, {'D', {0xF8, 0xCC, 0xC6, 0xC6, 0xC6, 0xCC, 0xF8}},
        {'E', {0xFE, 0xC0, 0xC0, 0xFC, 0xC0, 0xC0, 0xFE}}, {'F', {0xFE, 0xC0, 0xC0, 0xFC, 0xC0, 0xC0, 0xC0}},
        {'G', {0x3E, 0x60, 0xC0, 0xCE, 0xC6, 0x66, 0x3E}}, {'H', {0xC6, 0xC6, 0xC6, 0xFE, 0xC6, 0xC6, 0xC6}},
        {'I', {0xFC, 0x30, 0x30, 0x30, 0x30, 0x30, 0xFC}}, {'J', {0x1E, 0x06, 0x06, 0x06, 0xC6, 0xC6, 0x7C}},
        {'L', {0xC0, 0xC0, 0xC0, 0xC0, 0xC0, 0xC0, 0xFE}}, {'M', {0xC6, 0xEE, 0xFE, 0xFE, 0xD6, 0xC6, 0xC6}},
        {'N', {0xC6, 0xE6, 0xF6, 0xFE, 0xDE, 0xCE, 0xC6}}, {'O', {0x7C, 0xC6, 0xC6, 0xC6, 0xC6, 0xC6, 0x7C}},
        {'P', {0xFC, 0xC6, 0xC6, 0xC6, 0xFC, 0xC0, 0xC0}}, {'R', {0xFC, 0xC6, 0xC6, 0xCE, 0xF8, 0xDC, 0xCE}},
        {'S', {0x78, 0xCC, 0xC0, 0x7C, 0x06, 0xC6, 0x7C}}, {'T', {0xFC, 0x30, 0x30, 0x30, 0x30, 0x30, 0x30}},
        {'U', {0xC6, 0xC6, 0xC6, 0xC6, 0xC6, 0xC6, 0x7C}}, {'V', {0xC6, 0xC6, 0xC6, 0xEE, 0x7C, 0x38, 0x10}},
        {'W', {0xC6, 0xC6, 0xD6, 0xFE, 0xFE, 0xEE, 0xC6}}, {'Y', {0xCC, 0xCC, 0xCC, 0x78, 0x30, 0x30, 0x30}},
        {':', {0x00, 0x30, 0x30, 0x00, 0x30, 0x30, 0x00}}, {'%', {0xC6, 0xCC, 0x18, 0x30, 0x60, 0xCC, 0x8C}},
        {'^', {0x18, 0x30, 0x60, 0xFC, 0x18, 0x30, 0x60}},
    };
    for (size_t i = 0; i < sizeof(FONT) / sizeof(FONT[0]); i++) {
        if (FONT[i].c == c) {
            return FONT[i].rows;
        }
    }
    return NULL;
}

static inline void pac_fill(uint16_t *px, pac_rect_t r, uint16_t color)
{
    for (int y = r.y; y < r.y + r.h; y++) {
        for (int x = r.x; x < r.x + r.w; x++) {
            px[y * PAC_W + x] = color;
        }
    }
}

/* Area of a text of so many characters, centred on the screen at height y. */
static inline pac_rect_t pac_text_area(int chars, int y, int scale)
{
    int w = (chars * 8 - 1) * scale, h = 7 * scale;
    return (pac_rect_t){(PAC_W - w) / 2, y - h / 2, w, h};
}

/* Paint a text over the previous one. room: most characters it can have. Returns the area. */
static inline pac_rect_t pac_text(uint16_t *px, const char *text, int room, int y, int scale, uint32_t color)
{
    pac_rect_t box = pac_text_area(room, y, scale), r = pac_text_area((int)strlen(text), y, scale);
    pac_fill(px, box, 0);
    for (int i = 0; text[i]; i++) {
        const uint8_t *rows = pac_glyph(text[i]);
        for (int k = 0; rows && k < 49; k++) {
            if (rows[k / 7] << (k % 7) & 0x80) {
                pac_fill(px, (pac_rect_t){r.x + (i * 8 + k % 7) * scale, r.y + k / 7 * scale, scale, scale}, pac_color(color));
            }
        }
    }
    return box;
}
