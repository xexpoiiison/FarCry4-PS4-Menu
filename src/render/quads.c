#include "quads.h"

#include "font.h"

/* Rounded corners are drawn as horizontal strips, this many per corner. */
#define CORNER_STRIPS 8

/* How a shape is coloured: flat, or a gradient across its box. */
typedef struct {
    float from[4], to[4];
    uint8_t gradient;
    float x0, y0, x1, y1;
} Paint;

/* sqrt without libm: a few Newton steps are plenty for pixel positions. */
static float root(float value)
{
    if (value <= 0.0f)
        return 0.0f;
    float guess = value > 1.0f ? value : 1.0f;
    for (int i = 0; i < 12; i++)
        guess = 0.5f * (guess + value / guess);
    return guess;
}

/* How far a corner of radius r pulls in at distance d above its centre line. */
static float corner_inset(float r, float d)
{
    if (r <= 0.0f || d <= 0.0f)
        return 0.0f;
    if (d >= r)
        return r;
    return r - root(r * r - d * d);
}

static uint8_t to_byte(float value)
{
    if (value <= 0.0f)
        return 0;
    if (value >= 1.0f)
        return 255;
    return (uint8_t)(value * 255.0f + 0.5f);
}

static void paint_at(const Paint *paint, float x, float y, uint8_t out[4])
{
    float t = 0.0f;
    if (paint->gradient == DRAW_GRADIENT_VERTICAL && paint->y1 > paint->y0)
        t = (y - paint->y0) / (paint->y1 - paint->y0);
    else if (paint->gradient == DRAW_GRADIENT_HORIZONTAL && paint->x1 > paint->x0)
        t = (x - paint->x0) / (paint->x1 - paint->x0);
    if (t < 0.0f)
        t = 0.0f;
    if (t > 1.0f)
        t = 1.0f;
    for (int i = 0; i < 4; i++)
        out[i] = to_byte(paint->from[i] + (paint->to[i] - paint->from[i]) * t);
}

static void add(QuadList *out, float x0, float y0, float x1, float y1, const Paint *paint,
                float sx, float sy)
{
    if (out->count >= QUADS_MAX || x1 <= x0 || y1 <= y0)
        return;
    Quad *quad = &out->quads[out->count++];
    quad->x0 = x0 * sx;
    quad->y0 = y0 * sy;
    quad->x1 = x1 * sx;
    quad->y1 = y1 * sy;
    paint_at(paint, x0, y0, quad->rgba[QUAD_TOP_LEFT]);
    paint_at(paint, x1, y0, quad->rgba[QUAD_TOP_RIGHT]);
    paint_at(paint, x1, y1, quad->rgba[QUAD_BOTTOM_RIGHT]);
    paint_at(paint, x0, y1, quad->rgba[QUAD_BOTTOM_LEFT]);
}

typedef struct {
    float x0, y0, x1, y1;
    float top, bottom; /* corner radius along the top and bottom edges */
} Box;

/* Left and right inset of box b at height y (0 inside the straight part). */
static float box_inset(const Box *b, float y)
{
    if (y < b->y0 + b->top)
        return corner_inset(b->top, b->y0 + b->top - y);
    if (y > b->y1 - b->bottom)
        return corner_inset(b->bottom, y - (b->y1 - b->bottom));
    return 0.0f;
}

/* One horizontal strip of the shape: the outer span minus the inner one, if any. */
static void add_strip(QuadList *out, const Box *outer, const Box *inner, float y0, float y1,
                      const Paint *paint, float sx, float sy)
{
    float y = 0.5f * (y0 + y1);
    float oi = box_inset(outer, y);
    float left = outer->x0 + oi, right = outer->x1 - oi;
    if (!inner || y <= inner->y0 || y >= inner->y1) {
        add(out, left, y0, right, y1, paint, sx, sy);
        return;
    }
    float ii = box_inset(inner, y);
    add(out, left, y0, inner->x0 + ii, y1, paint, sx, sy);
    add(out, inner->x1 - ii, y0, right, y1, paint, sx, sy);
}

static void add_rect(QuadList *out, const DrawCommand *command, const Paint *paint, float sx,
                     float sy)
{
    float w = command->w, h = command->h;
    float r = command->radius;
    if (r > w * 0.5f)
        r = w * 0.5f;
    if (r > h * 0.5f)
        r = h * 0.5f;
    if (r < 1.0f)
        r = 0.0f;
    uint8_t corners = command->corners ? command->corners : DRAW_ROUND_ALL;

    Box outer = { command->x, command->y, command->x + w, command->y + h,
                  (corners & DRAW_ROUND_TOP) ? r : 0.0f, (corners & DRAW_ROUND_BOTTOM) ? r : 0.0f };

    Box inner_box, *inner = NULL;
    float t = command->line;
    if (t > 0.0f && 2.0f * t < w && 2.0f * t < h) {
        float ir = r - t > 0.0f ? r - t : 0.0f;
        inner_box.x0 = outer.x0 + t;
        inner_box.y0 = outer.y0 + t;
        inner_box.x1 = outer.x1 - t;
        inner_box.y1 = outer.y1 - t;
        inner_box.top = outer.top > 0.0f ? ir : 0.0f;
        inner_box.bottom = outer.bottom > 0.0f ? ir : 0.0f;
        inner = &inner_box;
    }

    if (r <= 0.0f && !inner) {
        add(out, outer.x0, outer.y0, outer.x1, outer.y1, paint, sx, sy);
        return;
    }

    float top_band = outer.top;
    if (inner && inner->y0 - outer.y0 > top_band)
        top_band = inner->y0 - outer.y0;
    float bottom_band = outer.bottom;
    if (inner && outer.y1 - inner->y1 > bottom_band)
        bottom_band = outer.y1 - inner->y1;

    if (top_band > 0.0f) {
        if (outer.top > 0.0f) {
            float step = top_band / CORNER_STRIPS;
            for (int i = 0; i < CORNER_STRIPS; i++)
                add_strip(out, &outer, inner, outer.y0 + i * step, outer.y0 + (i + 1) * step,
                          paint, sx, sy);
        } else {
            add_strip(out, &outer, inner, outer.y0, outer.y0 + top_band, paint, sx, sy);
        }
    }
    float mid0 = outer.y0 + top_band, mid1 = outer.y1 - bottom_band;
    if (mid1 > mid0)
        add_strip(out, &outer, inner, mid0, mid1, paint, sx, sy);
    if (bottom_band > 0.0f) {
        if (outer.bottom > 0.0f) {
            float step = bottom_band / CORNER_STRIPS;
            for (int i = 0; i < CORNER_STRIPS; i++)
                add_strip(out, &outer, inner, mid1 + i * step, mid1 + (i + 1) * step, paint, sx,
                          sy);
        } else {
            add_strip(out, &outer, inner, mid1, outer.y1, paint, sx, sy);
        }
    }
}

/* Each glyph run is a rectangle with alpha for its coverage. Positions snap to
 * whole pixels so text stays sharp at its made size. */
static float snap(float value)
{
    return (float)(int)(value + 0.5f);
}

static void add_text(QuadList *out, const DrawCommand *command, float sx, float sy)
{
    const FontFace *face = font_face(command->font);
    float height = command->size > 0.0f ? command->size : (float)face->line_height;
    float scale = height / (float)face->line_height;
    float top = snap(command->y);
    float pen = command->x;

    Paint paint;
    for (int i = 0; i < 4; i++)
        paint.from[i] = paint.to[i] = command->color[i];
    paint.gradient = DRAW_GRADIENT_NONE;

    float alpha = command->color[3];
    for (const char *c = command->text; *c; c++) {
        const FontGlyph *glyph = font_glyph_of(face, *c);
        float origin = snap(pen);
        for (int i = 0; i < glyph->run_count; i++) {
            const FontRun *run = &face->runs[glyph->first_run + i];
            paint.from[3] = paint.to[3] = alpha * run->level / (float)face->levels;
            float x0 = origin + run->x * scale;
            float y0 = top + run->y * scale;
            add(out, x0, y0, x0 + run->w * scale, y0 + run->h * scale, &paint, sx, sy);
        }
        pen += glyph->advance / 16.0f * scale;
    }
}

void quads_build(const DrawList *list, float scale_x, float scale_y, QuadList *out)
{
    out->count = 0;
    if (!list->visible)
        return;

    /* In list order, so later shapes and text land on top of earlier ones. */
    for (int i = 0; i < list->count; i++) {
        const DrawCommand *command = &list->commands[i];
        if (command->kind == DRAW_TEXT_LINE) {
            add_text(out, command, scale_x, scale_y);
            continue;
        }
        Paint paint;
        for (int c = 0; c < 4; c++) {
            paint.from[c] = command->color[c];
            paint.to[c] = command->gradient ? command->color2[c] : command->color[c];
        }
        paint.gradient = command->gradient;
        paint.x0 = command->x;
        paint.y0 = command->y;
        paint.x1 = command->x + command->w;
        paint.y1 = command->y + command->h;
        add_rect(out, command, &paint, scale_x, scale_y);
    }
}
