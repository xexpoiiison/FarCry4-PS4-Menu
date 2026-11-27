#include "quads.h"

#include "font5x7.h"

static uint8_t to_byte(float value)
{
    if (value <= 0.0f)
        return 0;
    if (value >= 1.0f)
        return 255;
    return (uint8_t)(value * 255.0f + 0.5f);
}

static void add(QuadList *out, float x0, float y0, float x1, float y1, const uint8_t rgba[4],
                float sx, float sy)
{
    if (out->count >= QUADS_MAX || x1 <= x0 || y1 <= y0)
        return;
    Quad *quad = &out->quads[out->count++];
    quad->x0 = x0 * sx;
    quad->y0 = y0 * sy;
    quad->x1 = x1 * sx;
    quad->y1 = y1 * sy;
    for (int i = 0; i < 4; i++)
        quad->rgba[i] = rgba[i];
}

/* Text starts at (x, y), the top of its row, and is centred in a row of row_h. */
static void add_text(QuadList *out, const DrawCommand *command, float char_w, float row_h,
                     const uint8_t rgba[4], float sx, float sy)
{
    float pixel = char_w / FONT_ADVANCE;
    float top = command->y + (row_h - FONT_ROWS * pixel) * 0.5f;
    float left = command->x;

    for (const char *c = command->text; *c; c++, left += char_w) {
        if (*c == ' ')
            continue;
        const uint8_t *glyph = font_glyph(*c);
        for (int column = 0; column < FONT_COLUMNS; column++) {
            uint8_t bits = glyph[column];
            int row = 0;
            while (row < FONT_ROWS) {
                if (!(bits & (1u << row))) {
                    row++;
                    continue;
                }
                int start = row;
                while (row < FONT_ROWS && (bits & (1u << row)))
                    row++;
                float x0 = left + column * pixel;
                add(out, x0, top + start * pixel, x0 + pixel, top + row * pixel, rgba, sx, sy);
            }
        }
    }
}

void quads_build(const DrawList *list, float scale_x, float scale_y, QuadList *out)
{
    out->count = 0;
    if (!list->visible)
        return;

    /* Rectangles first so the text lands on top. */
    for (int pass = 0; pass < 2; pass++) {
        for (int i = 0; i < list->count; i++) {
            const DrawCommand *command = &list->commands[i];
            uint8_t rgba[4] = { to_byte(command->color[0]), to_byte(command->color[1]),
                                to_byte(command->color[2]), to_byte(command->color[3]) };
            if (pass == 0 && command->kind == DRAW_RECT)
                add(out, command->x, command->y, command->x + command->w, command->y + command->h,
                    rgba, scale_x, scale_y);
            else if (pass == 1 && command->kind == DRAW_TEXT_LINE)
                add_text(out, command, list->char_w, list->row_h, rgba, scale_x, scale_y);
        }
    }
}
