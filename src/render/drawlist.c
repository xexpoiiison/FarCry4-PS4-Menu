/* Menu layout and the triple buffer that hands it to the HUD renderer. */
#include "drawlist.h"

#include "font.h"

#include <stdio.h>
#include <string.h>

/* Sizes in 1920x1080 pixels at scale 1. */
#define PANEL_MIN_W   380.0f
#define PANEL_MAX_W   560.0f
#define PAD           16.0f
#define RADIUS        8.0f
#define EDGE          1.5f
#define GLOW          3.0f
#define VALUE_GAP     24.0f
#define TOGGLE_W      30.0f
#define TOGGLE_H      16.0f
#define SLIDER_W      110.0f
#define SLIDER_H      4.0f
#define KNOB          12.0f
#define SCROLL_W      3.0f
#define DESC_W        270.0f
#define DESC_LINES    6
#define TITLE_SCALE   0.8f  /* the title face is made large; draw it a little smaller */

#define DRAW_TITLE  "FC4 Menu"
#define DRAW_CREDIT "Created by XeX Poiiison"
#define DRAW_HINTS  "[X] Select   [O] Back   [<>] Change"

typedef struct {
    DrawList *list;
    float s;        /* layout scale */
    float body_h;   /* line heights */
    float small_h;
    float title_h;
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

static void shape(Painter *p, float x, float y, float w, float h, float radius, uint8_t corners,
                  float line, const float color[4])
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
    command->radius = radius;
    command->corners = corners;
    command->line = line;
    memcpy(command->color, color, sizeof(command->color));
}

static void box(Painter *p, float x, float y, float w, float h, const float color[4])
{
    shape(p, x, y, w, h, 0.0f, DRAW_ROUND_ALL, 0.0f, color);
}

static void pill(Painter *p, float x, float y, float w, float h, const float color[4])
{
    shape(p, x, y, w, h, (w < h ? w : h) * 0.5f, DRAW_ROUND_ALL, 0.0f, color);
}

float draw_text_width(const char *string, int font, float height)
{
    return font_text_width(font, string, height);
}

static void text(Painter *p, int font, float height, float x, float y, const char *string,
                 const float color[4])
{
    if (!string || !string[0])
        return;
    DrawCommand *command = next(p, DRAW_TEXT_LINE);
    if (!command)
        return;
    command->x = x;
    command->y = y;
    command->size = height;
    command->font = (uint8_t)font;
    memcpy(command->color, color, sizeof(command->color));
    snprintf(command->text, sizeof(command->text), "%s", string);
}

static void right_text(Painter *p, int font, float height, float right, float y,
                       const char *string, const float color[4])
{
    text(p, font, height, right - draw_text_width(string, font, height), y, string, color);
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

/* Shortens text with "..." until it fits in max_w. */
static void fit_width(const char *string, int font, float height, float max_w, char *out,
                      size_t size)
{
    int chars = (int)(string ? strlen(string) : 0);
    draw_fit_text(string, chars, out, size);
    while (chars > 3 && draw_text_width(out, font, height) > max_w)
        draw_fit_text(string, --chars, out, size);
}

/* Greedy word wrap into lines no wider than max_w. */
static int wrap_width(const char *string, int font, float height, float max_w,
                      char lines[][DRAW_TEXT], int max_lines)
{
    int count = 0;
    const char *c = string;
    while (c && *c && count < max_lines) {
        while (*c == ' ')
            c++;
        if (!*c)
            break;
        int take = 0, fit = 0;
        char *line = lines[count];
        while (c[take] && take < DRAW_TEXT - 1) {
            memcpy(line, c, (size_t)take + 1);
            line[take + 1] = '\0';
            if (draw_text_width(line, font, height) > max_w)
                break;
            take++;
            if (c[take] == ' ' || !c[take])
                fit = take;
        }
        if (!c[take])
            fit = take;
        if (fit == 0)
            fit = take > 0 ? take : 1;
        memcpy(line, c, (size_t)fit);
        line[fit] = '\0';
        count++;
        c += fit;
    }
    return count;
}

/* Text colour that reads on a fill of this colour. */
static const float *on_fill(const float fill[4], const float *dark, const float *light)
{
    float luma = 0.299f * fill[0] + 0.587f * fill[1] + 0.114f * fill[2];
    return luma > 0.62f ? dark : light;
}

/* Width the value column needs for a row. */
static float value_width(const Painter *p, const MenuRow *row)
{
    float s = p->s;
    char line[DRAW_TEXT];
    switch (row->kind) {
    case ITEM_SUBMENU:
        return draw_text_width(">", FONT_BODY, p->body_h);
    case ITEM_TOGGLE:
        return TOGGLE_W * s;
    case ITEM_SLIDER:
        return SLIDER_W * s + 10.0f * s + draw_text_width(row->value, FONT_BODY, p->body_h);
    case ITEM_LIST:
        snprintf(line, sizeof(line), "<  %s  >", row->value);
        return draw_text_width(line, FONT_BODY, p->body_h);
    case ITEM_ACTION:
    case ITEM_INFO:
        return draw_text_width(row->value, FONT_BODY, p->body_h);
    }
    return 0.0f;
}

void draw_layout(const MenuView *view, const MenuTheme *theme, const DrawMetrics *metrics,
                 DrawList *out)
{
    out->count = 0;
    out->visible = view && view->open;
    if (!out->visible)
        return;

    float s = theme->scale > 0.1f ? theme->scale : 1.0f;
    float ts = metrics->text_scale > 0.1f ? metrics->text_scale : 1.0f;
    float rh = metrics->row_height * s;
    if (rh < 8.0f)
        rh = 8.0f;
    float nudge = metrics->text_offset_y * s;

    Painter p = {
        out, s,
        font_face(FONT_BODY)->line_height * s * ts,
        font_face(FONT_SMALL)->line_height * s * ts,
        font_face(FONT_TITLE)->line_height * s * ts * TITLE_SCALE,
    };
    bool bg = metrics->backgrounds;
    float opacity = clamp01(theme->panel_opacity);

    float a[4], white[4], dim[4], faint[4], ink[4], panel[4], header_bg[4], bar[4], rule[4];
    float track[4], knob[4], on[4], edge[4], glow[4], highlight[4];
    set_color(a, theme->accent_r / 255.0f, theme->accent_g / 255.0f, theme->accent_b / 255.0f, 1.0f);
    set_color(white, 0.96f, 0.96f, 0.97f, 1.0f);
    set_color(dim, 0.62f, 0.63f, 0.67f, 1.0f);
    set_color(faint, 0.38f, 0.39f, 0.42f, 1.0f);
    set_color(ink, 0.06f, 0.06f, 0.08f, 1.0f);
    set_color(panel, 0.055f, 0.06f, 0.075f, opacity);
    set_color(header_bg, a[0], a[1], a[2], 1.0f);
    set_color(bar, 1.0f, 1.0f, 1.0f, 0.045f);
    set_color(rule, 1.0f, 1.0f, 1.0f, 0.08f);
    set_color(track, 1.0f, 1.0f, 1.0f, 0.16f);
    set_color(knob, 1.0f, 1.0f, 1.0f, 1.0f);
    set_color(on, 0.27f, 0.82f, 0.45f, 1.0f);
    set_color(edge, a[0], a[1], a[2], 0.85f);
    set_color(glow, a[0], a[1], a[2], 0.16f);
    set_color(highlight, a[0], a[1], a[2], 0.92f);
    const float *header_ink = on_fill(header_bg, ink, white);
    const float *selected_ink = on_fill(highlight, ink, white);

    /* Width: the widest label plus its value, within limits. */
    float pad = PAD * s;
    float content = PANEL_MIN_W * s - 2.0f * pad;
    for (int i = 0; i < view->row_count; i++) {
        float w = draw_text_width(view->rows[i].label, FONT_BODY, p.body_h) + VALUE_GAP * s +
                  value_width(&p, &view->rows[i]);
        if (w > content)
            content = w;
    }
    float width = content + 2.0f * pad;
    if (width > PANEL_MAX_W * s)
        width = PANEL_MAX_W * s;
    content = width - 2.0f * pad;

    /* Heights. */
    float header_h = 10.0f * s + p.title_h * 0.82f + p.small_h + 8.0f * s;
    float sub_h = 28.0f * s;
    float list_h = view->row_count * rh + 8.0f * s;
    float footer_h = 28.0f * s;
    float total_h = header_h + sub_h + list_h + footer_h;
    float radius = RADIUS * s;
    float edge_w = EDGE * s;
    float glow_w = GLOW * s;
    float outside = edge_w + glow_w;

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

    /* Frame: a faint glow, a thin accent edge, the header and the panel. */
    if (bg) {
        shape(&p, x0 - outside, y0 - outside, width + 2 * outside, total_h + 2 * outside,
              radius + outside, DRAW_ROUND_ALL, glow_w, glow);
        shape(&p, x0 - edge_w, y0 - edge_w, width + 2 * edge_w, total_h + 2 * edge_w,
              radius + edge_w, DRAW_ROUND_ALL, edge_w, edge);
        shape(&p, x0, y0, width, header_h, radius, DRAW_ROUND_TOP, 0.0f, header_bg);
        shape(&p, x0, y0 + header_h, width, total_h - header_h, radius, DRAW_ROUND_BOTTOM, 0.0f,
              panel);
    }

    /* Header: title and credit, centred. */
    const float *title_color = bg ? header_ink : a;
    float y = y0 + 10.0f * s - p.title_h * 0.12f;
    text(&p, FONT_TITLE, p.title_h,
         x0 + (width - draw_text_width(DRAW_TITLE, FONT_TITLE, p.title_h)) * 0.5f, y, DRAW_TITLE,
         title_color);
    y = y0 + 10.0f * s + p.title_h * 0.82f;
    float credit[4];
    set_color(credit, title_color[0], title_color[1], title_color[2], 0.75f);
    text(&p, FONT_SMALL, p.small_h,
         x0 + (width - draw_text_width(DRAW_CREDIT, FONT_SMALL, p.small_h)) * 0.5f, y,
         DRAW_CREDIT, credit);

    /* Page bar: the page name and the position in it. */
    float sub_y = y0 + header_h;
    float sub_text_y = sub_y + (sub_h - p.small_h) * 0.5f + nudge;
    if (bg)
        box(&p, x0, sub_y, width, sub_h, bar);
    char counter[24];
    snprintf(counter, sizeof(counter), "%d/%d", view->cursor + 1, view->total);
    float counter_w = draw_text_width(counter, FONT_SMALL, p.small_h);
    fit_width(view->title, FONT_SMALL, p.small_h, content - counter_w - 12.0f * s, line,
              sizeof(line));
    text(&p, FONT_SMALL, p.small_h, x0 + pad, sub_text_y, line, dim);
    right_text(&p, FONT_SMALL, p.small_h, right, sub_text_y, counter, dim);

    /* Rows. */
    float list_y = sub_y + sub_h + 4.0f * s;
    bool scrolls = view->total > view->row_count && view->row_count > 0;
    float row_right = right - (scrolls ? 6.0f * s : 0.0f);

    for (int i = 0; i < view->row_count; i++) {
        const MenuRow *row = &view->rows[i];
        float ry = list_y + i * rh;
        float ty = ry + (rh - p.body_h) * 0.5f + nudge;
        bool sel = row->selected;

        if (sel)
            shape(&p, x0 + 6.0f * s, ry + 2.0f * s, width - 12.0f * s, rh - 4.0f * s, 5.0f * s,
                  DRAW_ROUND_ALL, 0.0f, highlight);

        const float *label_color = sel ? selected_ink
                                   : !row->available ? faint
                                   : row->kind == ITEM_INFO ? dim
                                   : white;
        const float *value_color = sel ? selected_ink : row->available ? dim : faint;

        float label_room = row_right - (x0 + pad) - VALUE_GAP * s - value_width(&p, row);
        fit_width(row->label, FONT_BODY, p.body_h, label_room, line, sizeof(line));
        text(&p, FONT_BODY, p.body_h, x0 + pad, ty, line, label_color);

        switch (row->kind) {
        case ITEM_SUBMENU:
            right_text(&p, FONT_BODY, p.body_h, row_right, ty, ">", value_color);
            break;

        case ITEM_TOGGLE: {
            float w = TOGGLE_W * s, h = TOGGLE_H * s, k = KNOB * s;
            float bx = row_right - w, by = ry + (rh - h) * 0.5f;
            const float *fill = row->checked ? on : sel ? ink : track;
            float dimmed[4];
            set_color(dimmed, fill[0], fill[1], fill[2], row->available ? fill[3] : fill[3] * 0.4f);
            pill(&p, bx, by, w, h, dimmed);
            float kx = row->checked ? bx + w - k - 2.0f * s : bx + 2.0f * s;
            pill(&p, kx, by + (h - k) * 0.5f, k, k, row->available ? knob : faint);
            break;
        }

        case ITEM_SLIDER: {
            right_text(&p, FONT_BODY, p.body_h, row_right, ty, row->value, value_color);
            float w = SLIDER_W * s, h = SLIDER_H * s, k = KNOB * s;
            float bx = row_right - draw_text_width(row->value, FONT_BODY, p.body_h) - 10.0f * s - w;
            float by = ry + (rh - h) * 0.5f;
            float f = clamp01(row->fraction);
            float fill_color[4];
            if (sel)
                set_color(fill_color, selected_ink[0], selected_ink[1], selected_ink[2], 1.0f);
            else
                memcpy(fill_color, row->available ? a : faint, sizeof(fill_color));
            float back[4];
            set_color(back, fill_color[0], fill_color[1], fill_color[2], 0.25f);
            pill(&p, bx, by, w, h, back);
            pill(&p, bx, by, w * f, h, fill_color);
            pill(&p, bx + w * f - k * 0.5f, ry + (rh - k) * 0.5f, k, k,
                 row->available ? knob : faint);
            break;
        }

        case ITEM_LIST:
            snprintf(line, sizeof(line), "<  %s  >", row->value);
            right_text(&p, FONT_BODY, p.body_h, row_right, ty, line,
                       sel ? selected_ink : row->available ? white : faint);
            break;

        case ITEM_ACTION:
            if (row->value[0])
                right_text(&p, FONT_BODY, p.body_h, row_right, ty, row->value, value_color);
            if (row->confirm_progress > 0.0f) {
                float h = 3.0f * s;
                box(&p, x0 + 6.0f * s, ry + rh - 2.0f * s - h,
                    (width - 12.0f * s) * clamp01(row->confirm_progress), h,
                    sel ? selected_ink : a);
            }
            break;

        case ITEM_INFO:
            if (row->value[0])
                right_text(&p, FONT_BODY, p.body_h, row_right, ty, row->value,
                           sel ? selected_ink : dim);
            break;
        }
    }

    /* Scrollbar. */
    if (scrolls) {
        float area = view->row_count * rh;
        float thumb = area * view->row_count / view->total;
        float travel = view->total > 1 ? (area - thumb) * view->cursor / (view->total - 1) : 0.0f;
        float sx = x1 - 6.0f * s;
        pill(&p, sx, list_y, SCROLL_W * s, area, track);
        pill(&p, sx, list_y + travel, SCROLL_W * s, thumb, a);
    }

    /* Footer: a hairline, then the action result or the button hints. */
    float footer_y = sub_y + sub_h + list_h;
    if (bg)
        box(&p, x0 + pad, footer_y, content, 1.0f * s, rule);
    const char *footer = view->status[0] ? view->status : DRAW_HINTS;
    fit_width(footer, FONT_SMALL, p.small_h, content, line, sizeof(line));
    text(&p, FONT_SMALL, p.small_h, x0 + pad, footer_y + (footer_h - p.small_h) * 0.5f + nudge,
         line, view->status[0] ? a : dim);

    /* Description of the selected item, in a card beside the panel. */
    if (bg && view->help[0]) {
        char lines[DESC_LINES][DRAW_TEXT];
        float card_w = DESC_W * s;
        int count = wrap_width(view->help, FONT_SMALL, p.small_h, card_w - 2.0f * pad, lines,
                               DESC_LINES);
        float line_h = p.small_h * 1.15f;
        float card_h = 12.0f * s + count * line_h + 12.0f * s;
        float gap = outside + 10.0f * s;
        float cx = x0 - gap - card_w;
        if (cx < 0.0f)
            cx = x1 + gap;
        float cy = y0 + header_h;
        if (count > 0 && cx + card_w <= DRAW_SCREEN_W && cy + card_h <= DRAW_SCREEN_H) {
            shape(&p, cx, cy, card_w, card_h, radius, DRAW_ROUND_ALL, 0.0f, panel);
            shape(&p, cx, cy, 3.0f * s, card_h, 1.5f * s, DRAW_ROUND_ALL, 0.0f, a);
            for (int i = 0; i < count; i++)
                text(&p, FONT_SMALL, p.small_h, cx + pad, cy + 12.0f * s + i * line_h, lines[i],
                     white);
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
