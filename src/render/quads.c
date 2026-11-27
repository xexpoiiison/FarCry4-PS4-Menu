#include "quads.h"

#include "font.h"

#include <string.h>

/* Rounded corners are drawn as horizontal strips, this many per corner. */
#define CORNER_STRIPS 8

/* How a shape is coloured: flat, or a gradient across its box. */
typedef struct {
    float from[4], to[4];
    uint8_t gradient;
    float x0, y0, x1, y1;
    float skew; /* x shift at the top of the box, falling to 0 at the bottom */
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

/* Any convex four-cornered shape (a triangle when two corners meet). */
static void add_points(QuadList *out, const float xs[4], const float ys[4], const Paint *paint,
                       float sx, float sy)
{
    if (out->count >= QUADS_MAX)
        return;
    Quad *quad = &out->quads[out->count++];
    for (int i = 0; i < 4; i++) {
        paint_at(paint, xs[i], ys[i], quad->rgba[i]);
        quad->x[i] = xs[i] * sx;
        quad->y[i] = ys[i] * sy;
    }
}

/* A box, leaning by the paint's skew. */
static void add(QuadList *out, float x0, float y0, float x1, float y1, const Paint *paint,
                float sx, float sy)
{
    if (x1 <= x0 || y1 <= y0)
        return;
    float lean0 = 0.0f, lean1 = 0.0f;
    if (paint->skew != 0.0f && paint->y1 > paint->y0) {
        lean0 = paint->skew * (paint->y1 - y0) / (paint->y1 - paint->y0);
        lean1 = paint->skew * (paint->y1 - y1) / (paint->y1 - paint->y0);
    }
    const float xs[4] = { x0 + lean0, x1 + lean0, x1 + lean1, x0 + lean1 };
    const float ys[4] = { y0, y0, y1, y1 };
    add_points(out, xs, ys, paint, sx, sy);
}

/* A straight stroke of width t from (ax, ay) to (bx, by), with square ends. */
static void add_line(QuadList *out, float ax, float ay, float bx, float by, float t,
                     const Paint *paint, float sx, float sy)
{
    float dx = bx - ax, dy = by - ay;
    float length = root(dx * dx + dy * dy);
    if (length <= 0.0f)
        return;
    float nx = -dy / length * t * 0.5f, ny = dx / length * t * 0.5f;
    float ex = dx / length * t * 0.5f, ey = dy / length * t * 0.5f;
    const float xs[4] = { ax - ex + nx, bx + ex + nx, bx + ex - nx, ax - ex - nx };
    const float ys[4] = { ay - ey + ny, by + ey + ny, by + ey - ny, ay - ey - ny };
    add_points(out, xs, ys, paint, sx, sy);
}

static void add_triangle(QuadList *out, float ax, float ay, float bx, float by, float cx, float cy,
                         const Paint *paint, float sx, float sy)
{
    const float xs[4] = { ax, bx, cx, cx };
    const float ys[4] = { ay, by, cy, cy };
    add_points(out, xs, ys, paint, sx, sy);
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
    paint.skew = 0.0f;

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
        pen += glyph->advance / 16.0f * scale + command->tracking;
    }
}

/* Ring of thickness t around a circle of diameter d at (x, y). */
static void add_ring(QuadList *out, float x, float y, float d, float t, const Paint *paint,
                     float sx, float sy)
{
    DrawCommand ring;
    memset(&ring, 0, sizeof(ring));
    ring.x = x;
    ring.y = y;
    ring.w = ring.h = d;
    ring.radius = d * 0.5f;
    ring.corners = DRAW_ROUND_ALL;
    ring.line = t;
    add_rect(out, &ring, paint, sx, sy);
}

static void add_icon(QuadList *out, const DrawCommand *command, const Paint *paint, float sx,
                     float sy)
{
    float x = command->x, y = command->y, d = command->w;
    float t = d * 0.13f;
    if (t < 1.5f)
        t = 1.5f;
    float m = d * 0.18f; /* inset of strokes from the box */
    switch (command->icon) {
    case ICON_CROSS:
        add_line(out, x + m, y + m, x + d - m, y + d - m, t, paint, sx, sy);
        add_line(out, x + d - m, y + m, x + m, y + d - m, t, paint, sx, sy);
        break;
    case ICON_CIRCLE:
        add_ring(out, x + d * 0.08f, y + d * 0.08f, d * 0.84f, t, paint, sx, sy);
        break;
    case ICON_SQUARE: {
        DrawCommand box;
        memset(&box, 0, sizeof(box));
        box.x = x + d * 0.14f;
        box.y = y + d * 0.14f;
        box.w = box.h = d * 0.72f;
        box.radius = 0.0f;
        box.corners = DRAW_ROUND_ALL;
        box.line = t;
        add_rect(out, &box, paint, sx, sy);
        break;
    }
    case ICON_TRIANGLE: {
        float top = y + d * 0.12f, base = y + d * 0.84f;
        add_line(out, x + d * 0.5f, top, x + d * 0.1f, base, t, paint, sx, sy);
        add_line(out, x + d * 0.1f, base, x + d * 0.9f, base, t, paint, sx, sy);
        add_line(out, x + d * 0.9f, base, x + d * 0.5f, top, t, paint, sx, sy);
        break;
    }
    case ICON_LEFT_RIGHT:
        add_triangle(out, x, y + d * 0.5f, x + d * 0.38f, y + d * 0.2f, x + d * 0.38f, y + d * 0.8f,
                     paint, sx, sy);
        add_triangle(out, x + d, y + d * 0.5f, x + d * 0.62f, y + d * 0.8f, x + d * 0.62f,
                     y + d * 0.2f, paint, sx, sy);
        break;
    case ICON_UP_DOWN:
        add_triangle(out, x + d * 0.5f, y, x + d * 0.8f, y + d * 0.38f, x + d * 0.2f, y + d * 0.38f,
                     paint, sx, sy);
        add_triangle(out, x + d * 0.5f, y + d, x + d * 0.2f, y + d * 0.62f, x + d * 0.8f,
                     y + d * 0.62f, paint, sx, sy);
        break;
    case ICON_CHEVRON:
        add_line(out, x + d * 0.32f, y + d * 0.18f, x + d * 0.68f, y + d * 0.5f, t, paint, sx, sy);
        add_line(out, x + d * 0.68f, y + d * 0.5f, x + d * 0.32f, y + d * 0.82f, t, paint, sx, sy);
        break;
    case ICON_CHECK:
        add_line(out, x + d * 0.16f, y + d * 0.52f, x + d * 0.4f, y + d * 0.76f, t, paint, sx, sy);
        add_line(out, x + d * 0.4f, y + d * 0.76f, x + d * 0.86f, y + d * 0.26f, t, paint, sx, sy);
        break;
    case ICON_ARROW_LEFT:
        add_triangle(out, x + d * 0.2f, y + d * 0.5f, x + d * 0.75f, y + d * 0.15f, x + d * 0.75f,
                     y + d * 0.85f, paint, sx, sy);
        break;
    case ICON_ARROW_RIGHT:
        add_triangle(out, x + d * 0.8f, y + d * 0.5f, x + d * 0.25f, y + d * 0.85f, x + d * 0.25f,
                     y + d * 0.15f, paint, sx, sy);
        break;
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
        paint.skew = command->kind == DRAW_RECT ? command->skew : 0.0f;
        if (command->kind == DRAW_ICON)
            add_icon(out, command, &paint, scale_x, scale_y);
        else
            add_rect(out, command, &paint, scale_x, scale_y);
    }
}
