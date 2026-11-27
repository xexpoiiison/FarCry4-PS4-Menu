/*
 * Turns a laid-out DrawList into solid colored quads: rectangles (rounded and
 * outlined ones as strips), and anti-aliased text as the runs of its glyphs. The game's HUD renderer draws these (render_hud.c). Pure C, so
 * it is unit tested on the build machine.
 */
#pragma once

#include "drawlist.h"

#include <stdint.h>

#define QUADS_MAX 24576

typedef struct {
    float x0, y0, x1, y1;
    uint8_t rgba[4];
} Quad;

typedef struct {
    int count;
    Quad quads[QUADS_MAX];
} QuadList;

/* Positions come out multiplied by scale_x and scale_y (1920x1080 layout units in). */
void quads_build(const DrawList *list, float scale_x, float scale_y, QuadList *out);
