/* A 5x7 pixel font, so the menu's text can be drawn with plain colored quads. */
#pragma once

#include <stdint.h>

#define FONT_COLUMNS 5
#define FONT_ROWS    7
#define FONT_ADVANCE 6 /* columns per character, including the gap */

/* Five column bytes for c (bit 0 is the top row). Unknown characters show as '?'. */
const uint8_t *font_glyph(char c);
