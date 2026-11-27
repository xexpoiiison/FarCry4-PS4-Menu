/* Menu layout and the triple buffer that hands it to the HUD renderer. */
#include "drawlist.h"

#include "font.h"

#include <stdio.h>
#include <string.h>

/*
 * The look: a hard-edged field kit. Flat near-black panel with a hard offset
 * shadow, a solid accent header with a condensed title, a strip of Kyrat
 * prayer-flag colours, numbered rows, a slanted selection bar, square check
 * boxes, notched sliders, PlayStation button glyphs and an info strip under
 * the panel. Sizes are 1920x1080 pixels at scale 1.
 */
#define PANEL_MIN_W   440.0f
#define PANEL_MAX_W   620.0f
#define PAD           20.0f
#define NUMBER_W      30.0f   /* row number column */
#define HEADER_H      68.0f
#define FLAGS_H       5.0f
#define SECTION_H     36.0f
#define FOOTER_H      40.0f
#define VALUE_GAP     28.0f
#define CHECK_BOX     16.0f
#define SLIDER_W      120.0f
#define ICON          13.0f
#define SKEW          10.0f   /* lean of the selection bar */
#define SHADOW_OFFSET 6.0f
#define INFO_GAP      6.0f
#define INFO_LINES    5
#define SLIDE_IN      28.0f
#define ROW_SLIDE     14.0f
#define TITLE_SCALE   0.80f
#define CAPS_TRACKING 1.4f

#define DRAW_TITLE  "FC4 MENU"
#define DRAW_CREDIT "XEX POIIISON"

typedef struct {
    DrawList *list;
    float s;        /* layout scale */
    float body_h;   /* line heights */
    float small_h;
    float title_h;
    float caps_h;
    float fade;     /* multiplies every alpha (open animation, row cascade) */
} Painter;

static float clamp01(float value)
{
    if (value < 0.0f)
        return 0.0f;
    if (value > 1.0f)
        return 1.0f;
    return value;
}

static float ease_out(float t)
{
    t = 1.0f - clamp01(t);
    return 1.0f - t * t * t;
}

static float absf(float value)
{
    return value < 0.0f ? -value : value;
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

static void with_alpha(float out[4], const float color[4], float alpha)
{
    set_color(out, color[0], color[1], color[2], alpha);
}

static void mix(float out[4], const float a[4], const float b[4], float t)
{
    for (int i = 0; i < 4; i++)
        out[i] = a[i] + (b[i] - a[i]) * t;
}

static DrawCommand *put(Painter *p, DrawKind kind, float x, float y, float w, float h,
                        const float color[4])
{
    if (w <= 0.0f || h <= 0.0f || color[3] * p->fade <= 0.0f)
        return NULL;
    DrawCommand *command = next(p, kind);
    if (!command)
        return NULL;
    command->x = x;
    command->y = y;
    command->w = w;
    command->h = h;
    command->corners = DRAW_ROUND_ALL;
    memcpy(command->color, color, sizeof(command->color));
    command->color[3] *= p->fade;
    return command;
}

static void box(Painter *p, float x, float y, float w, float h, const float color[4])
{
    put(p, DRAW_RECT, x, y, w, h, color);
}

static void slanted(Painter *p, float x, float y, float w, float h, float skew,
                    const float color[4])
{
    DrawCommand *command = put(p, DRAW_RECT, x, y, w, h, color);
    if (command)
        command->skew = skew;
}

static void outline(Painter *p, float x, float y, float w, float h, float line,
                    const float color[4])
{
    DrawCommand *command = put(p, DRAW_RECT, x, y, w, h, color);
    if (command)
        command->line = line;
}

static void vertical(Painter *p, float x, float y, float w, float h, const float top[4],
                     const float bottom[4])
{
    DrawCommand *command = put(p, DRAW_RECT, x, y, w, h, top);
    if (!command)
        return;
    command->gradient = DRAW_GRADIENT_VERTICAL;
    memcpy(command->color2, bottom, sizeof(command->color2));
    command->color2[3] *= p->fade;
}

static void icon(Painter *p, int which, float x, float y, float size, const float color[4])
{
    DrawCommand *command = put(p, DRAW_ICON, x, y, size, size, color);
    if (command)
        command->icon = (uint8_t)which;
}

float draw_text_width(const char *string, int font, float height)
{
    return font_text_width(font, string, height);
}

static void text_tracked(Painter *p, int font, float height, float tracking, float x, float y,
                         const char *string, const float color[4])
{
    if (!string || !string[0] || color[3] * p->fade <= 0.0f)
        return;
    DrawCommand *command = next(p, DRAW_TEXT_LINE);
    if (!command)
        return;
    command->x = x;
    command->y = y;
    command->size = height;
    command->font = (uint8_t)font;
    command->tracking = tracking;
    memcpy(command->color, color, sizeof(command->color));
    command->color[3] *= p->fade;
    snprintf(command->text, sizeof(command->text), "%s", string);
}

static void text(Painter *p, int font, float height, float x, float y, const char *string,
                 const float color[4])
{
    text_tracked(p, font, height, 0.0f, x, y, string, color);
}

static void right_text(Painter *p, int font, float height, float right, float y,
                       const char *string, const float color[4])
{
    text(p, font, height, right - draw_text_width(string, font, height), y, string, color);
}

/* Condensed capitals with letter spacing, for labels and headings. */
static float caps_width(const Painter *p, const char *string)
{
    return font_text_width_tracked(FONT_CAPS, string, p->caps_h, CAPS_TRACKING * p->s);
}

static void upper(const char *in, char *out, size_t size)
{
    size_t i = 0;
    for (; in && in[i] && i + 1 < size; i++)
        out[i] = (in[i] >= 'a' && in[i] <= 'z') ? (char)(in[i] - 32) : in[i];
    out[i] = '\0';
}

static void caps(Painter *p, float x, float y, const char *string, const float color[4])
{
    char line[DRAW_TEXT];
    upper(string, line, sizeof(line));
    text_tracked(p, FONT_CAPS, p->caps_h, CAPS_TRACKING * p->s, x, y, line, color);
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
    return luma > 0.55f ? dark : light;
}

/* Width the value column needs for a row. */
static float value_width(const Painter *p, const MenuRow *row)
{
    float s = p->s;
    switch (row->kind) {
    case ITEM_SUBMENU:
        return ICON * s;
    case ITEM_TOGGLE:
        return CHECK_BOX * s;
    case ITEM_SLIDER:
        return SLIDER_W * s + 12.0f * s + draw_text_width(row->value, FONT_SMALL, p->small_h);
    case ITEM_LIST:
        return draw_text_width(row->value, FONT_BODY, p->body_h) + 2.0f * (ICON + 8.0f) * s;
    case ITEM_ACTION:
    case ITEM_INFO:
        return draw_text_width(row->value, FONT_BODY, p->body_h);
    }
    return 0.0f;
}

void draw_anim_rest(DrawAnim *anim)
{
    memset(anim, 0, sizeof(*anim));
    anim->open = 1.0f;
    anim->cursor = -1.0f;
    anim->page = 1.0f;
    anim->pulse = 0.5f;
    for (int i = 0; i < MENU_MAX_ROWS; i++)
        anim->toggles[i] = -1.0f;
}

/* A footer hint: a PlayStation button glyph, then what it does. */
static float hint(Painter *p, float x, float y, int glyph, const float glyph_color[4],
                  const char *label, const float label_color[4])
{
    float s = p->s, size = 15.0f * s;
    icon(p, glyph, x, y + (p->caps_h - size) * 0.5f, size, glyph_color);
    x += size + 7.0f * s;
    caps(p, x, y, label, label_color);
    return x + caps_width(p, label) + 20.0f * s;
}

void draw_layout(const MenuView *view, const MenuTheme *theme, const DrawMetrics *metrics,
                 const DrawAnim *anim_in, DrawList *out)
{
    DrawAnim rest;
    draw_anim_rest(&rest);
    rest.open = view && view->open ? 1.0f : 0.0f;
    const DrawAnim *anim = anim_in ? anim_in : &rest;

    out->count = 0;
    out->visible = view && anim->open > 0.001f;
    if (!out->visible)
        return;

    float s = theme->scale > 0.1f ? theme->scale : 1.0f;
    float ts = metrics->text_scale > 0.1f ? metrics->text_scale : 1.0f;
    float rh = metrics->row_height * s;
    if (rh < 8.0f)
        rh = 8.0f;
    float nudge = metrics->text_offset_y * s;
    float shown = ease_out(anim->open);

    Painter p = {
        out, s,
        font_face(FONT_BODY)->line_height * s * ts,
        font_face(FONT_SMALL)->line_height * s * ts,
        font_face(FONT_TITLE)->line_height * s * ts * TITLE_SCALE,
        font_face(FONT_CAPS)->line_height * s * ts,
        shown,
    };
    bool bg = metrics->backgrounds;
    float opacity = clamp01(theme->panel_opacity);

    /* Palette. */
    float a[4], white[4], text_c[4], dim[4], faint[4], ink[4], panel_top[4], panel_bottom[4];
    float edge[4], hair[4], shadow[4], footer_bg[4];
    set_color(a, theme->accent_r / 255.0f, theme->accent_g / 255.0f, theme->accent_b / 255.0f, 1.0f);
    set_color(white, 1.0f, 1.0f, 1.0f, 1.0f);
    set_color(text_c, 0.92f, 0.91f, 0.88f, 0.92f);
    set_color(dim, 0.60f, 0.59f, 0.56f, 1.0f);
    set_color(faint, 0.38f, 0.38f, 0.36f, 1.0f);
    set_color(ink, 0.07f, 0.06f, 0.05f, 1.0f);
    set_color(panel_top, 0.075f, 0.072f, 0.068f, opacity);
    set_color(panel_bottom, 0.048f, 0.046f, 0.044f, opacity);
    set_color(edge, 1.0f, 1.0f, 1.0f, 0.09f);
    set_color(hair, 1.0f, 1.0f, 1.0f, 0.07f);
    set_color(shadow, 0.0f, 0.0f, 0.0f, 0.42f * opacity);
    set_color(footer_bg, 0.0f, 0.0f, 0.0f, 0.30f * opacity);
    const float *header_ink = on_fill(a, ink, white);
    const float *bar_ink = header_ink;

    /* Width: the widest label plus its value, within limits. */
    float pad = PAD * s, number_w = NUMBER_W * s;
    float content = PANEL_MIN_W * s - 2.0f * pad;
    for (int i = 0; i < view->row_count; i++) {
        float w = number_w + draw_text_width(view->rows[i].label, FONT_BODY, p.body_h) +
                  VALUE_GAP * s + value_width(&p, &view->rows[i]);
        if (w > content)
            content = w;
    }
    float width = content + 2.0f * pad;
    if (width > PANEL_MAX_W * s)
        width = PANEL_MAX_W * s;
    content = width - 2.0f * pad;

    /* Selected row and its help, for the info strip under the panel. */
    int selected_row = -1;
    for (int i = 0; i < view->row_count; i++)
        if (view->rows[i].selected)
            selected_row = i;
    char info[INFO_LINES][DRAW_TEXT];
    int info_lines = 0;
    if (bg && view->help[0] && selected_row >= 0)
        info_lines = wrap_width(view->help, FONT_SMALL, p.small_h, content, info, INFO_LINES);
    float info_h = info_lines ? 12.0f * s + p.caps_h + 4.0f * s + info_lines * p.small_h * 1.15f +
                                    10.0f * s
                              : 0.0f;

    /* Heights. */
    float header_h = HEADER_H * s;
    float flags_h = FLAGS_H * s;
    float section_h = SECTION_H * s;
    float list_h = view->row_count * rh + 10.0f * s;
    float footer_h = FOOTER_H * s;
    float panel_h = header_h + flags_h + section_h + list_h + footer_h;
    float total_h = panel_h + (info_lines ? INFO_GAP * s + info_h : 0.0f);
    float shadow_o = SHADOW_OFFSET * s;

    /* Position, keeping everything on screen; slides in from the right while opening. */
    float x0 = clamp01(theme->x) * DRAW_SCREEN_W;
    float y0 = clamp01(theme->y) * DRAW_SCREEN_H;
    if (x0 + width + shadow_o > DRAW_SCREEN_W)
        x0 = DRAW_SCREEN_W - width - shadow_o;
    if (y0 + total_h + shadow_o > DRAW_SCREEN_H)
        y0 = DRAW_SCREEN_H - total_h - shadow_o;
    if (x0 < 0.0f)
        x0 = 0.0f;
    if (y0 < 0.0f)
        y0 = 0.0f;
    float slide = (1.0f - shown) * SLIDE_IN * s;
    if (x0 + slide + width + shadow_o <= DRAW_SCREEN_W)
        x0 += slide;
    float x1 = x0 + width;
    float right = x1 - pad;

    char line[DRAW_TEXT];

    /* Panel: hard offset shadow, flat dark body, hairline edge. */
    if (bg) {
        box(&p, x0 + shadow_o, y0 + shadow_o, width, panel_h, shadow);
        vertical(&p, x0, y0, width, panel_h, panel_top, panel_bottom);
        outline(&p, x0, y0, width, panel_h, 1.0f * s, edge);
    }

    /* Header: solid accent, condensed title, hatching and the credit. */
    if (bg)
        box(&p, x0, y0, width, header_h, a);
    const float *title_c = bg ? header_ink : a;
    text_tracked(&p, FONT_TITLE, p.title_h, 1.0f * s, x0 + pad,
                 y0 + (header_h - p.title_h) * 0.5f + p.title_h * 0.04f, DRAW_TITLE, title_c);
    {
        float credit_c[4], hatch[4];
        with_alpha(credit_c, title_c, 0.72f);
        with_alpha(hatch, title_c, 0.16f);
        float cw = caps_width(&p, DRAW_CREDIT);
        caps(&p, right - cw, y0 + (header_h - p.caps_h) * 0.5f, DRAW_CREDIT, credit_c);
        if (bg) {
            float hx = right - cw - 18.0f * s;
            for (int i = 0; i < 5; i++)
                slanted(&p, hx - i * 11.0f * s - 5.0f * s, y0 + 16.0f * s, 5.0f * s,
                        header_h - 32.0f * s, 9.0f * s, hatch);
        }
    }

    /* Prayer flags: blue, white, red, green, yellow, twice across. */
    float flags_y = y0 + header_h;
    if (bg) {
        static const float k_flags[5][3] = {
            { 0.18f, 0.42f, 0.87f }, { 0.93f, 0.93f, 0.91f }, { 0.85f, 0.20f, 0.17f },
            { 0.18f, 0.62f, 0.31f }, { 0.95f, 0.76f, 0.19f },
        };
        float seg = width / 10.0f;
        for (int i = 0; i < 10; i++) {
            float c[4];
            set_color(c, k_flags[i % 5][0], k_flags[i % 5][1], k_flags[i % 5][2], 0.95f);
            box(&p, x0 + i * seg, flags_y, seg + 0.5f * s, flags_h, c);
        }
    }

    /* Section bar: where you are, and the position in it. */
    float section_y = flags_y + flags_h;
    float section_text_y = section_y + (section_h - p.caps_h) * 0.5f + nudge;
    {
        char counter[24];
        snprintf(counter, sizeof(counter), "%02d / %02d", view->cursor + 1, view->total);
        float counter_w = caps_width(&p, counter);
        caps(&p, right - counter_w, section_text_y, counter, faint);

        const char *path = view->path[0] ? view->path : view->title;
        const char *last = path;
        for (const char *c = path; *c; c++)
            if (c[0] == '>' && c[1] == ' ')
                last = c + 2;
        float sx = x0 + pad;
        box(&p, sx, section_y + (section_h - 8.0f * s) * 0.5f, 3.0f * s, 8.0f * s, a);
        sx += 11.0f * s;
        if (last != path) {
            char parents[DRAW_TEXT];
            size_t n = (size_t)(last - path);
            if (n >= sizeof(parents))
                n = sizeof(parents) - 1;
            memcpy(parents, path, n);
            parents[n] = '\0';
            for (char *c = parents; *c; c++)
                if (*c == '>')
                    *c = '/';
            char up[DRAW_TEXT];
            upper(parents, up, sizeof(up));
            if (caps_width(&p, up) < content * 0.5f) {
                caps(&p, sx, section_text_y, up, faint);
                sx += caps_width(&p, up);
            }
        }
        char up[DRAW_TEXT];
        upper(last, up, sizeof(up));
        caps(&p, sx, section_text_y, up, white);
        if (bg)
            box(&p, x0 + pad, section_y + section_h - 1.0f * s, content, 1.0f * s, hair);
    }

    /* Rows. */
    float list_y = section_y + section_h + 5.0f * s;
    bool scrolls = view->total > view->row_count && view->row_count > 0;
    float row_right = right - (scrolls ? 8.0f * s : 0.0f);
    float cursor = anim->cursor >= 0.0f ? anim->cursor : (float)selected_row;

    /* Selection: a slanted accent bar that glides between rows. */
    if (selected_row >= 0) {
        float by = list_y + cursor * rh + 2.0f * s;
        float bh = rh - 4.0f * s;
        slanted(&p, x0 + 8.0f * s, by, width - 16.0f * s - SKEW * s, bh, SKEW * s, a);
        float sheen[4];
        with_alpha(sheen, white, 0.05f + 0.07f * anim->pulse);
        slanted(&p, x0 + 8.0f * s + SKEW * s * 0.5f, by, width - 16.0f * s - SKEW * s, bh * 0.45f,
                SKEW * s * 0.45f, sheen);
    }

    float base_fade = p.fade;
    for (int i = 0; i < view->row_count; i++) {
        const MenuRow *row = &view->rows[i];
        float rt = ease_out((anim->page * 1.6f - i * 0.07f) / 0.6f);
        p.fade = base_fade * rt;
        float slide_x = (1.0f - rt) * ROW_SLIDE * s;

        float ry = list_y + i * rh;
        float ty = ry + (rh - p.body_h) * 0.5f + nudge;
        float on_bar = clamp01(1.0f - absf(cursor - (float)i) * 1.5f);

        /* Colours blend to the bar's ink as the bar passes under the row. */
        float label_c[4], value_c[4], number_c[4], ink_c[4];
        with_alpha(ink_c, bar_ink, 1.0f);
        const float *base_label = !row->available ? faint : row->kind == ITEM_INFO ? dim : text_c;
        mix(label_c, base_label, ink_c, on_bar);
        mix(value_c, row->available ? dim : faint, ink_c, on_bar);
        float number_base[4], number_on[4];
        with_alpha(number_base, white, 0.22f);
        with_alpha(number_on, bar_ink, 0.55f);
        mix(number_c, number_base, number_on, on_bar);

        char number[8];
        snprintf(number, sizeof(number), "%02d", view->cursor - selected_row + i + 1);
        text_tracked(&p, FONT_CAPS, p.caps_h, 0.5f * s, x0 + pad + slide_x,
                     ry + (rh - p.caps_h) * 0.5f + nudge, number, number_c);

        float label_x = x0 + pad + number_w + slide_x;
        float label_room = row_right - label_x - VALUE_GAP * s - value_width(&p, row);
        fit_width(row->label, FONT_BODY, p.body_h, label_room, line, sizeof(line));
        text(&p, FONT_BODY, p.body_h, label_x, ty, line, label_c);

        float vr = row_right + slide_x;
        float iy = ry + (rh - ICON * s) * 0.5f;
        switch (row->kind) {
        case ITEM_SUBMENU:
            icon(&p, ICON_CHEVRON, vr - ICON * s, iy, ICON * s, value_c);
            break;

        case ITEM_TOGGLE: {
            float t = anim->toggles[i] >= 0.0f ? clamp01(anim->toggles[i]) : (row->checked ? 1.0f : 0.0f);
            float b = CHECK_BOX * s;
            float bx = vr - b, by = ry + (rh - b) * 0.5f;
            float frame_c[4], fill_c[4], mark_c[4];
            float frame_off[4];
            with_alpha(frame_off, white, row->available ? 0.40f : 0.18f);
            mix(frame_c, frame_off, ink_c, on_bar);
            /* On: filled with the accent (ink on the bar), check mark cut out. */
            float fill_base[4];
            mix(fill_base, a, ink_c, on_bar);
            with_alpha(fill_c, fill_base, ease_out(t) * (row->available ? 1.0f : 0.4f));
            float mark_base[4];
            mix(mark_base, header_ink, a, on_bar);
            with_alpha(mark_c, mark_base, ease_out(t));
            outline(&p, bx, by, b, b, 1.5f * s, frame_c);
            float inset = (1.0f - ease_out(t)) * b * 0.5f;
            box(&p, bx + inset, by + inset, b - 2.0f * inset, b - 2.0f * inset, fill_c);
            icon(&p, ICON_CHECK, bx + 2.0f * s, by + 2.0f * s, b - 4.0f * s, mark_c);
            break;
        }

        case ITEM_SLIDER: {
            float value_w = draw_text_width(row->value, FONT_SMALL, p.small_h);
            right_text(&p, FONT_SMALL, p.small_h, vr, ry + (rh - p.small_h) * 0.5f + nudge,
                       row->value, value_c);
            float w = SLIDER_W * s, h = 2.0f * s;
            float sx0 = vr - value_w - 12.0f * s - w;
            float sy0 = ry + (rh - h) * 0.5f;
            float f = clamp01(row->fraction);
            float track_c[4], fill_c[4], notch_c[4];
            float track_base[4];
            with_alpha(track_base, white, 0.18f);
            float track_on[4];
            with_alpha(track_on, bar_ink, 0.30f);
            mix(track_c, track_base, track_on, on_bar);
            mix(fill_c, row->available ? a : faint, ink_c, on_bar);
            mix(notch_c, row->available ? white : faint, ink_c, on_bar);
            box(&p, sx0, sy0, w, h, track_c);
            box(&p, sx0, sy0 - 1.0f * s, w * f, h + 2.0f * s, fill_c);
            /* Tick marks at the quarters. */
            for (int q = 1; q < 4; q++)
                box(&p, sx0 + w * q / 4.0f, sy0 + h + 3.0f * s, 1.0f * s, 3.0f * s, track_c);
            box(&p, sx0 + w * f - 2.0f * s, ry + (rh - 16.0f * s) * 0.5f, 4.0f * s, 16.0f * s,
                notch_c);
            break;
        }

        case ITEM_LIST: {
            float arrow_c[4];
            mix(arrow_c, row->available ? a : faint, ink_c, on_bar);
            float value_w = draw_text_width(row->value, FONT_BODY, p.body_h);
            float isz = ICON * s * 0.8f;
            float ay = ry + (rh - isz) * 0.5f;
            icon(&p, ICON_ARROW_RIGHT, vr - isz, ay, isz, arrow_c);
            float vx = vr - isz - 8.0f * s - value_w;
            float list_c[4];
            mix(list_c, row->available ? white : faint, ink_c, on_bar);
            text(&p, FONT_BODY, p.body_h, vx, ty, row->value, list_c);
            icon(&p, ICON_ARROW_LEFT, vx - 8.0f * s - isz, ay, isz, arrow_c);
            break;
        }

        case ITEM_ACTION:
            if (row->value[0])
                right_text(&p, FONT_BODY, p.body_h, vr, ty, row->value, value_c);
            if (row->confirm_progress > 0.0f)
                box(&p, x0 + 8.0f * s, ry + rh - 4.0f * s,
                    (width - 16.0f * s) * clamp01(row->confirm_progress), 2.0f * s, ink_c);
            break;

        case ITEM_INFO:
            if (row->value[0])
                right_text(&p, FONT_BODY, p.body_h, vr, ty, row->value, value_c);
            break;
        }
    }
    p.fade = base_fade;

    /* Scrollbar: a thin square track at the right edge. */
    if (scrolls) {
        float area = view->row_count * rh;
        float thumb = area * view->row_count / view->total;
        float travel = view->total > 1 ? (area - thumb) * view->cursor / (view->total - 1) : 0.0f;
        float sx = x1 - 5.0f * s;
        float track_c[4];
        with_alpha(track_c, white, 0.06f);
        box(&p, sx, list_y, 2.0f * s, area, track_c);
        box(&p, sx, list_y + travel, 2.0f * s, thumb, a);
    }

    /* Footer: button glyphs, or the result of the last action. */
    float footer_y = y0 + panel_h - footer_h;
    if (bg) {
        box(&p, x0 + 1.0f * s, footer_y, width - 2.0f * s, footer_h - 1.0f * s, footer_bg);
        box(&p, x0 + 1.0f * s, footer_y, width - 2.0f * s, 1.0f * s, hair);
    }
    float hint_y = footer_y + (footer_h - p.caps_h) * 0.5f;
    if (view->status[0]) {
        box(&p, x0 + pad, footer_y + (footer_h - 8.0f * s) * 0.5f, 8.0f * s, 8.0f * s, a);
        char up[DRAW_TEXT];
        upper(view->status, up, sizeof(up));
        caps(&p, x0 + pad + 16.0f * s, hint_y, up, white);
    } else {
        float cross[4], circle[4], pad_c[4];
        set_color(cross, 0.55f, 0.70f, 0.95f, 1.0f);
        set_color(circle, 0.92f, 0.42f, 0.44f, 1.0f);
        with_alpha(pad_c, white, 0.75f);
        float hx = x0 + pad;
        hx = hint(&p, hx, hint_y, ICON_CROSS, cross, "Select", dim);
        hx = hint(&p, hx, hint_y, ICON_CIRCLE, circle, "Back", dim);
        hint(&p, hx, hint_y, ICON_LEFT_RIGHT, pad_c, "Adjust", dim);
    }

    /* Info strip under the panel: the selected item and what it does. */
    if (info_lines) {
        float iy = y0 + panel_h + INFO_GAP * s;
        box(&p, x0 + shadow_o, iy + shadow_o, width, info_h, shadow);
        vertical(&p, x0, iy, width, info_h, panel_top, panel_bottom);
        outline(&p, x0, iy, width, info_h, 1.0f * s, edge);
        box(&p, x0, iy, 3.0f * s, info_h, a);
        caps(&p, x0 + pad, iy + 12.0f * s, view->rows[selected_row].label, white);
        for (int i = 0; i < info_lines; i++)
            text(&p, FONT_SMALL, p.small_h, x0 + pad,
                 iy + 12.0f * s + p.caps_h + 4.0f * s + i * p.small_h * 1.15f, info[i], dim);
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
