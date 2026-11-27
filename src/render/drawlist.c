/* Menu layout and the triple buffer that hands it to the frame callback. */
#include "drawlist.h"

#include "font5x7.h"

#include <stdio.h>
#include <string.h>

#define MIN_PANEL_CHARS 34
#define MAX_PANEL_CHARS 64
#define PADDING_CHARS   1.5f
#define SLIDER_CHARS    10
#define DESC_CHARS      26
#define DESC_LINES      6

#define DRAW_TITLE  "FC4 Menu"
#define DRAW_CREDIT "Created by XeX Poiiison"
#define DRAW_HINTS  "[X] Select  [O] Back  [<>] Change"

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

static DrawCommand *rect(Painter *p, float x, float y, float w, float h, const float color[4])
{
    if (w <= 0.0f || h <= 0.0f || color[3] <= 0.0f)
        return NULL;
    DrawCommand *command = next(p, DRAW_RECT);
    if (!command)
        return NULL;
    command->x = x;
    command->y = y;
    command->w = w;
    command->h = h;
    memcpy(command->color, color, sizeof(command->color));
    return command;
}

static DrawCommand *text(Painter *p, float x, float y, const char *string, const float color[4])
{
    if (!string || !string[0])
        return NULL;
    DrawCommand *command = next(p, DRAW_TEXT_LINE);
    if (!command)
        return NULL;
    command->x = x;
    command->y = y;
    memcpy(command->color, color, sizeof(command->color));
    snprintf(command->text, sizeof(command->text), "%s", string);
    return command;
}

/* Text with its own letter width, its top at y. */
static void sized_text(Painter *p, float x, float y, float size, const char *string,
                       const float color[4])
{
    DrawCommand *command = text(p, x, y, string, color);
    if (command)
        command->size = size;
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
        return 4;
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

/* Wraps text into lines of at most `width` characters, breaking at spaces. */
static int wrap_text(const char *string, int width, char lines[][DRAW_TEXT], int max_lines)
{
    int count = 0;
    const char *c = string;
    if (width >= DRAW_TEXT)
        width = DRAW_TEXT - 1;
    while (c && *c && count < max_lines) {
        while (*c == ' ')
            c++;
        int length = (int)strlen(c);
        int take = length <= width ? length : width;
        if (take < length) {
            int space = take;
            while (space > 0 && c[space] != ' ')
                space--;
            if (space > 0)
                take = space;
        }
        memcpy(lines[count], c, (size_t)take);
        lines[count][take] = '\0';
        count++;
        c += take;
    }
    return count;
}

static void shape(Painter *p, float x, float y, float w, float h, float radius, uint8_t corners,
                  float line, const float color[4])
{
    DrawCommand *command = rect(p, x, y, w, h, color);
    if (command) {
        command->radius = radius;
        command->corners = corners;
        command->line = line;
    }
}

void draw_layout(const MenuView *view, const MenuTheme *theme, const DrawMetrics *metrics,
                 DrawList *out)
{
    out->count = 0;
    out->visible = view && view->open;
    if (!out->visible)
        return;

    float s = theme->scale > 0.1f ? theme->scale : 1.0f;
    float cw = metrics->char_width * s;
    float rh = metrics->row_height * s;
    float nudge = metrics->text_offset_y * s;
    if (cw < 1.0f)
        cw = 1.0f;
    if (rh < 4.0f)
        rh = 4.0f;
    out->char_w = cw;
    out->row_h = rh;

    Painter p = { out, clamp01(theme->panel_opacity), { 0 } };
    set_color(p.accent, theme->accent_r / 255.0f, theme->accent_g / 255.0f,
              theme->accent_b / 255.0f, 1.0f);
    const float *a = p.accent;
    bool bg = metrics->backgrounds;

    float white[4], dim[4], faint[4], ink[4], body[4], bar[4], track[4], knob[4], on[4];
    float glow_in[4], glow_out[4], edge[4], highlight[4], divider[4];
    set_color(white, 1.0f, 1.0f, 1.0f, 1.0f);
    set_color(dim, 0.70f, 0.70f, 0.75f, 1.0f);
    set_color(faint, 0.40f, 0.40f, 0.44f, 1.0f);
    set_color(ink, 0.05f, 0.05f, 0.07f, 1.0f);
    set_color(body, 0.05f, 0.05f, 0.07f, p.opacity);
    set_color(bar, 1.0f, 1.0f, 1.0f, 0.06f);
    set_color(track, 0.24f, 0.24f, 0.28f, 1.0f);
    set_color(knob, 0.96f, 0.96f, 0.98f, 1.0f);
    set_color(on, 0.30f, 0.85f, 0.45f, 1.0f);
    set_color(glow_in, a[0], a[1], a[2], 0.30f);
    set_color(glow_out, a[0], a[1], a[2], 0.10f);
    set_color(edge, a[0], a[1], a[2], 0.95f);
    set_color(highlight, a[0], a[1], a[2], 0.90f);
    set_color(divider, a[0], a[1], a[2], 0.55f);

    /* Sizes. */
    int chars = panel_chars(view);
    float pad = 1.2f * cw;
    float width = chars * cw + 2.0f * pad;
    float title_size = 2.4f * cw;
    float credit_size = 0.85f * cw;
    float title_h = title_size * FONT_ROWS / FONT_ADVANCE;
    float credit_h = credit_size * FONT_ROWS / FONT_ADVANCE;
    float header_h = 0.5f * rh + title_h + 0.35f * rh + credit_h + 0.5f * rh;
    float sub_h = rh;
    float list_h = view->row_count * rh + 0.4f * rh;
    float footer_h = 1.1f * rh;
    float total_h = header_h + sub_h + list_h + footer_h;
    float radius = 10.0f * s;
    float border = 2.5f * s;
    float glow = 4.0f * s;
    float outside = border + 2.0f * glow;

    /* Position, keeping the glow on screen. */
    float x0 = clamp01(theme->x) * DRAW_SCREEN_W;
    float y0 = clamp01(theme->y) * DRAW_SCREEN_H;
    if (x0 + width + outside > DRAW_SCREEN_W)
        x0 = DRAW_SCREEN_W - width - outside;
    if (y0 + total_h + outside > DRAW_SCREEN_H)
        y0 = DRAW_SCREEN_H - total_h - outside;
    if (x0 < outside)
        x0 = outside;
    if (y0 < outside)
        y0 = outside;
    float x1 = x0 + width;
    float right = x1 - pad;

    char line[DRAW_TEXT];

    /* Frame: soft accent glow, a bright accent edge, then the panel. */
    if (bg) {
        float o = border + 2.0f * glow;
        shape(&p, x0 - o, y0 - o, width + 2 * o, total_h + 2 * o, radius + o, DRAW_ROUND_ALL, glow,
              glow_out);
        o = border + glow;
        shape(&p, x0 - o, y0 - o, width + 2 * o, total_h + 2 * o, radius + o, DRAW_ROUND_ALL, glow,
              glow_in);
        shape(&p, x0 - border, y0 - border, width + 2 * border, total_h + 2 * border,
              radius + border, DRAW_ROUND_ALL, border, edge);
        shape(&p, x0, y0, width, header_h, radius, DRAW_ROUND_TOP, 0.0f, a);
        shape(&p, x0, y0 + header_h, width, total_h - header_h, radius, DRAW_ROUND_BOTTOM, 0.0f,
              body);
    }

    /* Header: big centred title and the credit under it. */
    const float *header_ink = bg ? ink : a;
    float ty = y0 + 0.5f * rh;
    sized_text(&p, x0 + (width - draw_text_width(DRAW_TITLE, title_size)) * 0.5f, ty, title_size,
               DRAW_TITLE, header_ink);
    ty += title_h + 0.35f * rh;
    sized_text(&p, x0 + (width - draw_text_width(DRAW_CREDIT, credit_size)) * 0.5f, ty,
               credit_size, DRAW_CREDIT, header_ink);

    /* Page bar: where you are and the position in the list. */
    float sub_y = y0 + header_h;
    if (bg)
        rect(&p, x0, sub_y, width, sub_h, bar);
    char counter[24];
    snprintf(counter, sizeof(counter), "%d/%d", view->cursor + 1, view->total);
    draw_fit_text(view->title, chars - (int)strlen(counter) - 2, line, sizeof(line));
    text(&p, x0 + pad, sub_y + nudge, line, dim);
    right_text(&p, right, sub_y + nudge, counter, cw, dim);

    /* Rows. */
    float list_y = sub_y + sub_h + 0.2f * rh;
    bool scrolls = view->total > view->row_count && view->row_count > 0;
    float scroll_w = scrolls ? 3.0f * s : 0.0f;
    float row_right = right - (scrolls ? 6.0f * s : 0.0f);

    for (int i = 0; i < view->row_count; i++) {
        const MenuRow *row = &view->rows[i];
        float ry = list_y + i * rh;
        float ty_row = ry + nudge;
        bool sel = row->selected;

        if (sel)
            shape(&p, x0 + 5.0f * s, ry + 2.0f * s, width - 10.0f * s - (scrolls ? 6.0f * s : 0.0f),
                  rh - 4.0f * s, 5.0f * s, DRAW_ROUND_ALL, 0.0f, highlight);

        const float *label_color = sel ? ink
                                   : !row->available ? faint
                                   : row->kind == ITEM_INFO ? dim
                                   : white;
        int label_chars = chars - value_chars(row) - 2;
        draw_fit_text(row->label, label_chars < 4 ? 4 : label_chars, line, sizeof(line));
        text(&p, x0 + pad, ty_row, line, label_color);

        const float *value_color = sel ? ink : row->available ? dim : faint;

        switch (row->kind) {
        case ITEM_SUBMENU:
            right_text(&p, row_right, ty_row, ">", cw, value_color);
            break;

        case ITEM_TOGGLE: {
            /* A pill switch: green with the knob right when on. */
            float h = rh * 0.52f;
            float w = h * 1.9f;
            float bx = row_right - w;
            float by = ry + (rh - h) * 0.5f;
            const float *fill = row->checked ? on : (sel ? ink : track);
            shape(&p, bx, by, w, h, h * 0.5f, DRAW_ROUND_ALL, 0.0f, fill);
            float k = h - 4.0f * s;
            float kx = row->checked ? bx + w - k - 2.0f * s : bx + 2.0f * s;
            shape(&p, kx, by + 2.0f * s, k, k, k * 0.5f, DRAW_ROUND_ALL, 0.0f,
                  row->available ? knob : faint);
            break;
        }

        case ITEM_SLIDER: {
            right_text(&p, row_right, ty_row, row->value, cw, value_color);
            float bar_w = SLIDER_CHARS * cw;
            float bar_h = rh * 0.2f;
            float bar_x = row_right - draw_text_width(row->value, cw) - cw - bar_w;
            float bar_y = ry + (rh - bar_h) * 0.5f;
            float f = clamp01(row->fraction);
            shape(&p, bar_x, bar_y, bar_w, bar_h, bar_h * 0.5f, DRAW_ROUND_ALL, 0.0f,
                  sel ? ink : track);
            shape(&p, bar_x, bar_y, bar_w * f, bar_h, bar_h * 0.5f, DRAW_ROUND_ALL, 0.0f,
                  !row->available ? faint : sel ? white : a);
            float k = rh * 0.46f;
            shape(&p, bar_x + bar_w * f - k * 0.5f, ry + (rh - k) * 0.5f, k, k, k * 0.5f,
                  DRAW_ROUND_ALL, 0.0f, row->available ? knob : faint);
            break;
        }

        case ITEM_LIST:
            snprintf(line, sizeof(line), "< %s >", row->value);
            right_text(&p, row_right, ty_row, line, cw, sel ? ink : row->available ? white : faint);
            break;

        case ITEM_ACTION:
            if (row->value[0])
                right_text(&p, row_right, ty_row, row->value, cw, value_color);
            if (row->confirm_progress > 0.0f) {
                float bar_h = rh * 0.12f;
                rect(&p, x0 + 5.0f * s, ry + rh - 2.0f * s - bar_h,
                     (width - 10.0f * s) * clamp01(row->confirm_progress), bar_h,
                     sel ? ink : a);
            }
            break;

        case ITEM_INFO:
            if (row->value[0])
                right_text(&p, row_right, ty_row, row->value, cw, sel ? ink : dim);
            break;
        }
    }

    /* Scrollbar. */
    if (scrolls) {
        float area = view->row_count * rh;
        float thumb = area * view->row_count / view->total;
        float travel = view->total > 1 ? (area - thumb) * view->cursor / (view->total - 1) : 0.0f;
        float sx = x1 - 6.0f * s;
        shape(&p, sx, list_y, scroll_w, area, scroll_w * 0.5f, DRAW_ROUND_ALL, 0.0f, track);
        shape(&p, sx, list_y + travel, scroll_w, thumb, scroll_w * 0.5f, DRAW_ROUND_ALL, 0.0f, a);
    }

    /* Footer: a thin accent line, then the action status or the button hints. */
    float footer_y = sub_y + sub_h + list_h;
    if (bg)
        rect(&p, x0 + pad, footer_y, width - 2.0f * pad, 1.5f * s, divider);
    const char *footer = view->status[0] ? view->status : DRAW_HINTS;
    draw_fit_text(footer, chars, line, sizeof(line));
    text(&p, x0 + pad, footer_y + (footer_h - rh) * 0.5f + nudge, line,
         view->status[0] ? a : dim);

    /* Description of the selected item, in a box beside the panel. */
    if (bg && view->help[0]) {
        char lines[DESC_LINES][DRAW_TEXT];
        float size = 0.9f * cw;
        int count = wrap_text(view->help, DESC_CHARS, lines, DESC_LINES);
        float glyph_h = size * FONT_ROWS / FONT_ADVANCE;
        float line_h = glyph_h * 1.9f;
        float box_w = DESC_CHARS * size + 2.0f * pad;
        float box_h = 0.8f * rh + count * line_h + 0.3f * rh;
        float gap = outside + 10.0f * s;
        float bx = x0 - gap - box_w;
        if (bx < 0.0f)
            bx = x1 + gap;
        float by = y0 + header_h;
        if (count > 0 && bx + box_w <= DRAW_SCREEN_W && by + box_h <= DRAW_SCREEN_H) {
            float strip = 4.0f * s;
            shape(&p, bx, by, box_w, strip, strip, DRAW_ROUND_TOP, 0.0f, a);
            shape(&p, bx, by + strip, box_w, box_h - strip, 6.0f * s, DRAW_ROUND_BOTTOM, 0.0f, body);
            for (int i = 0; i < count; i++)
                sized_text(&p, bx + pad, by + 0.6f * rh + i * line_h, size, lines[i], white);
        }
    }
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
