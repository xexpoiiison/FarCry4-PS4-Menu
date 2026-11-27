/*
 * Anti-aliased text from plain coloured quads. Each glyph is a list of runs:
 * rectangles of pixels with the same coverage, drawn with that much alpha.
 * The data comes from tools/make_font.py (Roboto, Apache License 2.0).
 */
#pragma once

#include <stdint.h>

#define FONT_FIRST  32
#define FONT_LAST   126
#define FONT_GLYPHS (FONT_LAST - FONT_FIRST + 1)

enum { FONT_SMALL, FONT_BODY, FONT_TITLE, FONT_CAPS, FONT_FACES };

typedef struct {
    int8_t x;          /* from the pen position */
    uint8_t y;         /* from the top of the line */
    uint8_t w, h;
    uint8_t level;     /* coverage, 1..levels */
} FontRun;

typedef struct {
    uint16_t first_run;
    uint16_t run_count;
    uint16_t advance;  /* 1/16 pixel */
} FontGlyph;

typedef struct {
    int line_height;   /* pixels, at the size it was made */
    int baseline;
    int levels;
    const FontGlyph *glyphs;
    const FontRun *runs;
} FontFace;

extern const FontFace k_font_faces[FONT_FACES];

const FontFace *font_face(int face);

/* Glyph for c; anything outside printable ASCII shows as '?'. */
const FontGlyph *font_glyph_of(const FontFace *face, char c);

/* Width of text drawn with lines `height` pixels tall. */
float font_text_width(int face, const char *text, float height);

/* Same, with `tracking` extra pixels between letters. */
float font_text_width_tracked(int face, const char *text, float height, float tracking);
