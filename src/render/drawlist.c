/* Menu layout and the triple buffer that hands it to the frame callback. */
#include "drawlist.h"

#include <stdio.h>
#include <string.h>

#define MIN_PANEL_CHARS 30
#define MAX_PANEL_CHARS 64
#define PADDING_CHARS   1.5f
#define SLIDER_CHARS    10

typedef struct {
    DrawList *list;
    float opacity;
    float accent[4];
} Painter;

static float clamp01(float value)
{
    if (value < 0.0f)
        return 0.0f;
    if (value > 1.0f)
        return 1.0f;
    return value;
}

static DrawCommand *next(Painter *p, DrawKind kind)
{
    if (p->list->count >= DRAW_MAX_COMMANDS)
        return NULL;
    DrawCommand *command = &p->list->commands[p->list->count++];
    memset(command, 0, sizeof(*command));
    command->kind = kind;
    return command;
}

static void set_color(float out[4], float r, float g, float b, float a)
{
    out[0] = r;
    out[1] = g;
    out[2] = b;
    out[3] = clamp01(a);
}

static void rect(Painter *p, float x, float y, float w, float h, const float color[4])
{
    if (w <= 0.0f || h <= 0.0f || color[3] <= 0.0f)
        return;
    DrawCommand *command = next(p, DRAW_RECT);
    if (!command)
        return;
    command->x = x;
    command->y = y;
    command->w = w;
    command->h = h;
    memcpy(command->color, color, sizeof(command->color));
}

static void text(Painter *p, float x, float y, const char *string, const float color[4])
{
    if (!string || !string[0])
        return;
    DrawCommand *command = next(p, DRAW_TEXT_LINE);
    if (!command)
        return;
    command->x = x;
    command->y = y;
    memcpy(command->color, color, sizeof(command->color));
    snprintf(command->text, sizeof(command->text), "%s", string);
}

float draw_text_width(const char *string, float char_width)
{
    return string ? (float)strlen(string) * char_width : 0.0f;
}

void draw_fit_text(const char *string, int max_chars, char *out, size_t size)
{
    if (!out || size == 0)
        return;
    out[0] = '\0';
    if (!string || max_chars <= 0)
        return;

    size_t length = strlen(string);
    size_t limit = (size_t)max_chars;
    if (limit >= size)
        limit = size - 1;

    if (length <= limit) {
        memcpy(out, string, length + 1);
        return;
    }
    if (limit <= 3) {
        memcpy(out, string, limit);
        out[limit] = '\0';
        return;
    }
    memcpy(out, string, limit - 3);
    memcpy(out + limit - 3, "...", 4);
}

/* Characters the right-hand value column needs for a row. */
static int value_chars(const MenuRow *row)
{
    int length = (int)strlen(row->value);
    switch (row->kind) {
    case ITEM_SUBMENU:
        return 2;
    case ITEM_TOGGLE:
        return 6;
    case ITEM_SLIDER:
        return SLIDER_CHARS + 1 + length;
    case ITEM_LIST:
        return length + 4;
    case ITEM_ACTION:
    case ITEM_INFO:
        return length;
    }
    return length;
}

static int panel_chars(const MenuView *view)
{
    int chars = MIN_PANEL_CHARS;
    for (int i = 0; i < view->row_count; i++) {
        int needed = (int)strlen(view->rows[i].label) + 3 + value_chars(&view->rows[i]);
        if (needed > chars)
            chars = needed;
    }
    if (chars > MAX_PANEL_CHARS)
        chars = MAX_PANEL_CHARS;
    return chars;
}

static void right_text(Painter *p, float right, float y, const char *string, float cw,
                       const float color[4])
{
    text(p, right - draw_text_width(string, cw), y, string, color);
}

void draw_layout(const MenuView *view, const MenuTheme *theme, const DrawMetrics *metrics,
                 DrawList *out)
{
    out->count = 0;
    out->visible = view && view->open;
    if (!out->visible)
        return;

    float scale = theme->scale > 0.1f ? theme->scale : 1.0f;
    float cw = metrics->char_width * scale;
    float rh = metrics->row_height * scale;
    float nudge = metrics->text_offset_y * scale;
    if (cw < 1.0f)
        cw = 1.0f;
    if (rh < 4.0f)
        rh = 4.0f;
    out->char_w = cw;
    out->row_h = rh;

    Painter p = { out, clamp01(theme->panel_opacity), { 0 } };
    set_color(p.accent, theme->accent_r / 255.0f, theme->accent_g / 255.0f,
              theme->accent_b / 255.0f, 1.0f);

    float white[4], dim[4], faint[4], dark[4], darker[4], track[4], highlight[4], accent_text[4];
    set_color(white, 0.96f, 0.95f, 0.92f, 1.0f);
    set_color(dim, 0.62f, 0.62f, 0.60f, 1.0f);
    set_color(faint, 0.42f, 0.42f, 0.41f, 1.0f);
    set_color(dark, 0.04f, 0.045f, 0.05f, p.opacity);
    set_color(darker, 0.0f, 0.0f, 0.0f, p.opacity);
    set_color(track, 0.25f, 0.25f, 0.25f, 1.0f);
    set_color(highlight, p.accent[0], p.accent[1], p.accent[2], 0.30f);
    set_color(accent_text, p.accent[0], p.accent[1], p.accent[2], 1.0f);

    int chars = panel_chars(view);
    float pad = PADDING_CHARS * cw;
    float width = chars * cw + 2.0f * pad;
    float header_h = rh * 1.5f;
    float footer_h = rh * 1.25f;
    float body_h = view->row_count * rh + rh * 0.5f;

    float x0 = clamp01(theme->x) * DRAW_SCREEN_W;
    float y0 = clamp01(theme->y) * DRAW_SCREEN_H;
    if (x0 + width > DRAW_SCREEN_W)
        x0 = DRAW_SCREEN_W - width;
    if (y0 + header_h + body_h + footer_h > DRAW_SCREEN_H)
        y0 = DRAW_SCREEN_H - (header_h + body_h + footer_h);
    if (x0 < 0.0f)
        x0 = 0.0f;
    if (y0 < 0.0f)
        y0 = 0.0f;
    float right = x0 + width - pad;

    char line[DRAW_TEXT];

    /* Header: accent bar with the path on the left and the position on the right. */
    if (metrics->backgrounds) {
        rect(&p, x0, y0, width, header_h, p.accent);
        rect(&p, x0, y0 + header_h - 2.0f * scale, width, 2.0f * scale, darker);
    }
    char counter[24];
    snprintf(counter, sizeof(counter), "%d/%d", view->cursor + 1, view->total);
    int path_chars = chars - (int)strlen(counter) - 2;
    draw_fit_text(view->path, path_chars, line, sizeof(line));
    float header_text_y = y0 + (header_h - rh) * 0.5f + nudge;
    text(&p, x0 + pad, header_text_y, line, metrics->backgrounds ? white : accent_text);
    right_text(&p, right, header_text_y, counter, cw, metrics->backgrounds ? white : dim);

    /* Body. */
    float body_y = y0 + header_h;
    if (metrics->backgrounds)
        rect(&p, x0, body_y, width, body_h, dark);
    if (view->more_above)
        right_text(&p, right, body_y - rh * 0.25f + nudge, "^", cw, dim);

    for (int i = 0; i < view->row_count; i++) {
        const MenuRow *row = &view->rows[i];
        float ry = body_y + rh * 0.25f + i * rh;
        float ty = ry + nudge;

        if (row->selected) {
            rect(&p, x0, ry, width, rh, highlight);
            rect(&p, x0, ry, 4.0f * scale, rh, p.accent);
        }

        const float *label_color = !row->available ? faint
                                   : row->kind == ITEM_INFO ? dim
                                   : white;
        int label_chars = chars - value_chars(row) - 2;
        draw_fit_text(row->label, label_chars < 4 ? 4 : label_chars, line, sizeof(line));
        text(&p, x0 + pad, ty, line, label_color);

        const float *value_color = row->available ? (row->selected ? accent_text : dim) : faint;

        switch (row->kind) {
        case ITEM_SUBMENU:
            right_text(&p, right, ty, ">", cw, value_color);
            break;

        case ITEM_TOGGLE: {
            float box = rh * 0.55f;
            float bx = right - box;
            float by = ry + (rh - box) * 0.5f;
            rect(&p, bx, by, box, box, track);
            if (row->checked)
                rect(&p, bx + box * 0.2f, by + box * 0.2f, box * 0.6f, box * 0.6f, p.accent);
            right_text(&p, bx - cw, ty, row->checked ? "ON" : "OFF",
                       cw, row->checked ? accent_text : value_color);
            break;
        }

        case ITEM_SLIDER: {
            right_text(&p, right, ty, row->value, cw, value_color);
            float bar_w = SLIDER_CHARS * cw;
            float bar_h = rh * 0.22f;
            float bar_x = right - draw_text_width(row->value, cw) - cw - bar_w;
            float bar_y = ry + (rh - bar_h) * 0.5f;
            rect(&p, bar_x, bar_y, bar_w, bar_h, track);
            rect(&p, bar_x, bar_y, bar_w * clamp01(row->fraction), bar_h,
                 row->available ? p.accent : faint);
            break;
        }

        case ITEM_LIST:
            snprintf(line, sizeof(line), "< %s >", row->value);
            right_text(&p, right, ty, line, cw, value_color);
            break;

        case ITEM_ACTION:
            if (row->value[0])
                right_text(&p, right, ty, row->value, cw, value_color);
            if (row->confirm_progress > 0.0f) {
                float bar_h = rh * 0.12f;
                rect(&p, x0, ry + rh - bar_h, width * clamp01(row->confirm_progress), bar_h,
                     p.accent);
            }
            break;

        case ITEM_INFO:
            if (row->value[0])
                right_text(&p, right, ty, row->value, cw, dim);
            break;
        }
    }

    float footer_y = body_y + body_h;
    if (view->more_below)
        right_text(&p, right, footer_y - rh * 0.75f + nudge, "v", cw, dim);

    /* Footer: status after an action, otherwise the selected item's help. */
    const char *footer = view->status[0] ? view->status : view->help;
    if (metrics->backgrounds) {
        rect(&p, x0, footer_y, width, footer_h, darker);
        rect(&p, x0, footer_y, width, 2.0f * scale, p.accent);
    }
    draw_fit_text(footer, chars, line, sizeof(line));
    text(&p, x0 + pad, footer_y + (footer_h - rh) * 0.5f + nudge, line,
         view->status[0] ? accent_text : dim);
}

/* ---- Triple buffer ------------------------------------------------------ */

void draw_exchange_init(DrawExchange *exchange)
{
    memset(exchange, 0, sizeof(*exchange));
    exchange->back = 0;
    exchange->middle = 1;
    exchange->front = 2;
}

DrawList *draw_exchange_back(DrawExchange *exchange)
{
    return &exchange->lists[exchange->back];
}

void draw_exchange_publish(DrawExchange *exchange)
{
    uint32_t previous = __atomic_exchange_n(&exchange->middle, exchange->back | DRAW_FRESH,
                                            __ATOMIC_ACQ_REL);
    exchange->back = previous & 3u;
}

const DrawList *draw_exchange_front(DrawExchange *exchange)
{
    if (__atomic_load_n(&exchange->middle, __ATOMIC_ACQUIRE) & DRAW_FRESH) {
        uint32_t previous = __atomic_exchange_n(&exchange->middle, exchange->front,
                                                __ATOMIC_ACQ_REL);
        exchange->front = previous & 3u;
    }
    return &exchange->lists[exchange->front];
}
