/* Menu layout and the triple buffer that hands it to the HUD renderer. */
#include "drawlist.h"

#include "font.h"

#include <stdio.h>
#include <string.h>

/* Sizes in 1920x1080 pixels at scale 1. */
#define PANEL_MIN_W   420.0f
#define PANEL_MAX_W   600.0f
#define MARGIN        10.0f   /* panel edge to the selection bar */
#define PAD           22.0f   /* panel edge to text */
#define RADIUS        12.0f
#define HEADER_H      76.0f
#define CRUMB_H       34.0f
#define FOOTER_H      44.0f
#define VALUE_GAP     28.0f
#define TOGGLE_W      38.0f
#define TOGGLE_H      20.0f
#define SLIDER_W      120.0f
#define SLIDER_H      4.0f
#define KNOB          14.0f
#define BADGE         38.0f
#define DESC_W        300.0f
#define DESC_LINES    6
#define SHADOW_RINGS  6
#define SHADOW_STEP   4.0f
#define SLIDE_IN      28.0f   /* how far the panel slides while opening */
#define ROW_SLIDE     14.0f   /* how far rows slide in on a new page */
#define TITLE_SCALE   0.70f
#define VERSION     "v0.7"

#define DRAW_TITLE  "FC4 Menu"
#define DRAW_CREDIT "by XeX Poiiison"

typedef struct {
    DrawList *list;
    float s;        /* layout scale */
    float body_h;   /* line heights */
    float small_h;
    float title_h;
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

static DrawCommand *shape(Painter *p, float x, float y, float w, float h, float radius,
                          uint8_t corners, float line, const float color[4])
{
    if (w <= 0.0f || h <= 0.0f || color[3] * p->fade <= 0.0f)
        return NULL;
    DrawCommand *command = next(p, DRAW_RECT);
    if (!command)
        return NULL;
    command->x = x;
    command->y = y;
    command->w = w;
    command->h = h;
    command->radius = radius;
    command->corners = corners;
    command->line = line;
    memcpy(command->color, color, sizeof(command->color));
    command->color[3] *= p->fade;
    return command;
}

static void gradient(Painter *p, float x, float y, float w, float h, float radius, uint8_t corners,
                     uint8_t direction, const float from[4], const float to[4])
{
    DrawCommand *command = shape(p, x, y, w, h, radius, corners, 0.0f, from);
    if (!command)
        return;
    command->gradient = direction;
    memcpy(command->color2, to, sizeof(command->color2));
    command->color2[3] *= p->fade;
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
    if (!string || !string[0] || color[3] * p->fade <= 0.0f)
        return;
    DrawCommand *command = next(p, DRAW_TEXT_LINE);
    if (!command)
        return;
    command->x = x;
    command->y = y;
    command->size = height;
    command->font = (uint8_t)font;
    memcpy(command->color, color, sizeof(command->color));
    command->color[3] *= p->fade;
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
        return SLIDER_W * s + 14.0f * s + draw_text_width(row->value, FONT_SMALL, p->small_h);
    case ITEM_LIST:
        snprintf(line, sizeof(line), "<   %s   >", row->value);
        return draw_text_width(line, FONT_BODY, p->body_h);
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

/* A key hint in the footer: the button in a little key cap, then what it does. */
static float key_hint(Painter *p, float x, float y, float h, const char *key, const char *label,
                      const float cap[4], const float key_color[4], const float label_color[4])
{
    float s = p->s;
    float key_w = draw_text_width(key, FONT_SMALL, p->small_h);
    float cap_w = key_w + 12.0f * s;
    if (cap_w < h)
        cap_w = h;
    shape(p, x, y, cap_w, h, 5.0f * s, DRAW_ROUND_ALL, 0.0f, cap);
    text(p, FONT_SMALL, p->small_h, x + (cap_w - key_w) * 0.5f, y + (h - p->small_h) * 0.5f, key,
         key_color);
    x += cap_w + 7.0f * s;
    text(p, FONT_SMALL, p->small_h, x, y + (h - p->small_h) * 0.5f, label, label_color);
    return x + draw_text_width(label, FONT_SMALL, p->small_h) + 18.0f * s;
}

void draw_layout(const MenuView *view, const MenuTheme *theme, const DrawMetrics *metrics,
                 const DrawAnim *anim_in, DrawList *out)
{
    DrawAnim rest;
    draw_anim_rest(&rest);
    rest.open = view && view->open ? 1.0f : 0.0f;
    const DrawAnim *anim = anim_in ? anim_in : &rest;

    out->count = 0;
    out->visible = view && (view->open || anim->open > 0.0f) && anim->open > 0.001f;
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
        shown,
    };
    bool bg = metrics->backgrounds;
    float opacity = clamp01(theme->panel_opacity);

    /* Palette. */
    float a[4], a_soft[4], a_clear[4], white[4], text_c[4], dim[4], faint[4], ink[4];
    float top_bg[4], bottom_bg[4], border[4], hair[4], shadow[4], cap[4], track[4], knob[4];
    set_color(a, theme->accent_r / 255.0f, theme->accent_g / 255.0f, theme->accent_b / 255.0f, 1.0f);
    with_alpha(a_soft, a, 0.28f);
    with_alpha(a_clear, a, 0.0f);
    set_color(white, 1.0f, 1.0f, 1.0f, 1.0f);
    set_color(text_c, 0.93f, 0.94f, 0.96f, 0.86f);
    set_color(dim, 0.62f, 0.64f, 0.70f, 1.0f);
    set_color(faint, 0.42f, 0.43f, 0.48f, 1.0f);
    set_color(ink, 0.05f, 0.05f, 0.07f, 1.0f);
    set_color(top_bg, 0.085f, 0.09f, 0.115f, opacity);
    set_color(bottom_bg, 0.045f, 0.048f, 0.062f, opacity);
    set_color(border, 1.0f, 1.0f, 1.0f, 0.07f);
    set_color(hair, 1.0f, 1.0f, 1.0f, 0.06f);
    set_color(shadow, 0.0f, 0.0f, 0.0f, 1.0f);
    set_color(cap, 1.0f, 1.0f, 1.0f, 0.09f);
    set_color(track, 1.0f, 1.0f, 1.0f, 0.12f);
    set_color(knob, 1.0f, 1.0f, 1.0f, 1.0f);
    const float *badge_ink = on_fill(a, ink, white);

    /* Width: the widest label plus its value, within limits. */
    float pad = PAD * s, margin = MARGIN * s;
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
    float header_h = HEADER_H * s;
    float crumb_h = CRUMB_H * s;
    float list_h = view->row_count * rh + 12.0f * s;
    float footer_h = FOOTER_H * s;
    float total_h = header_h + crumb_h + list_h + footer_h;
    float radius = RADIUS * s;
    float outside = SHADOW_RINGS * SHADOW_STEP * s + 4.0f * s; /* rings sit 4 px low */

    /* Position, keeping the shadow on screen; slides in from the right while opening. */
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
    float slide = (1.0f - shown) * SLIDE_IN * s;
    if (x0 + slide + width + outside <= DRAW_SCREEN_W)
        x0 += slide;
    float x1 = x0 + width;
    float right = x1 - pad;

    char line[DRAW_TEXT];

    /* Frame: soft shadow rings, the panel with a subtle top-down gradient, a
     * hairline border and an accent line fading across the top. */
    if (bg) {
        for (int i = SHADOW_RINGS; i >= 1; i--) {
            float o = i * SHADOW_STEP * s;
            float k = (float)(SHADOW_RINGS + 1 - i) / SHADOW_RINGS;
            float c[4];
            with_alpha(c, shadow, 0.11f * k * k * opacity);
            shape(&p, x0 - o, y0 - o + 4.0f * s, width + 2 * o, total_h + 2 * o, radius + o,
                  DRAW_ROUND_ALL, SHADOW_STEP * s, c);
        }
        gradient(&p, x0, y0, width, total_h, radius, DRAW_ROUND_ALL, DRAW_GRADIENT_VERTICAL,
                 top_bg, bottom_bg);
        shape(&p, x0, y0, width, total_h, radius, DRAW_ROUND_ALL, 1.0f * s, border);
        /* Accent glow under the top edge. */
        float glow_top[4];
        with_alpha(glow_top, a, 0.10f);
        gradient(&p, x0 + 1.0f * s, y0 + 1.0f * s, width - 2.0f * s, header_h * 0.9f, radius,
                 DRAW_ROUND_TOP, DRAW_GRADIENT_VERTICAL, glow_top, a_clear);
        gradient(&p, x0 + radius, y0, width - 2.0f * radius, 2.0f * s, 0.0f, DRAW_ROUND_ALL,
                 DRAW_GRADIENT_HORIZONTAL, a, a_soft);
    }

    /* Header: logo badge, title and credit, version tag. */
    float bx = x0 + pad, by = y0 + (header_h - BADGE * s) * 0.5f;
    {
        float a_dark[4];
        set_color(a_dark, a[0] * 0.70f, a[1] * 0.70f, a[2] * 0.70f, 1.0f);
        float glow_c[4];
        with_alpha(glow_c, a, 0.22f);
        shape(&p, bx - 3.0f * s, by - 3.0f * s, BADGE * s + 6.0f * s, BADGE * s + 6.0f * s,
              12.0f * s, DRAW_ROUND_ALL, 0.0f, glow_c);
        gradient(&p, bx, by, BADGE * s, BADGE * s, 9.0f * s, DRAW_ROUND_ALL, DRAW_GRADIENT_VERTICAL,
                 a, a_dark);
        const char *mark = "FC4";
        float mark_w = draw_text_width(mark, FONT_TITLE, p.small_h * 1.05f);
        text(&p, FONT_TITLE, p.small_h * 1.05f, bx + (BADGE * s - mark_w) * 0.5f,
             by + (BADGE * s - p.small_h * 1.05f) * 0.5f, mark, badge_ink);
    }
    float tx = bx + BADGE * s + 14.0f * s;
    float title_top = y0 + header_h * 0.5f - (p.title_h * 0.78f + p.small_h * 0.95f) * 0.5f;
    text(&p, FONT_TITLE, p.title_h, tx, title_top - p.title_h * 0.10f, DRAW_TITLE, white);
    text(&p, FONT_SMALL, p.small_h, tx, title_top + p.title_h * 0.78f, DRAW_CREDIT, dim);
    {
        float vw = draw_text_width(VERSION, FONT_SMALL, p.small_h) + 16.0f * s;
        float vh = p.small_h + 6.0f * s;
        float vy = y0 + (header_h - vh) * 0.5f;
        float v_bg[4];
        with_alpha(v_bg, a, 0.14f);
        pill(&p, right - vw, vy, vw, vh, v_bg);
        text(&p, FONT_SMALL, p.small_h, right - vw + 8.0f * s, vy + 3.0f * s, VERSION, a);
    }
    if (bg)
        box(&p, x0 + 1.0f * s, y0 + header_h, width - 2.0f * s, 1.0f * s, hair);

    /* Breadcrumb: parents dim, the page itself bright; position on the right. */
    float crumb_y = y0 + header_h;
    float crumb_text_y = crumb_y + (crumb_h - p.small_h) * 0.5f + nudge;
    char counter[24];
    snprintf(counter, sizeof(counter), "%d / %d", view->cursor + 1, view->total);
    float counter_w = draw_text_width(counter, FONT_SMALL, p.small_h);
    right_text(&p, FONT_SMALL, p.small_h, right, crumb_text_y, counter, faint);
    {
        float room = content - counter_w - 16.0f * s;
        const char *path = view->path[0] ? view->path : view->title;
        const char *last = path;
        for (const char *c = path; *c; c++)
            if (c[0] == '>' && c[1] == ' ')
                last = c + 2;
        char parents[DRAW_TEXT];
        size_t parent_len = (size_t)(last - path);
        if (parent_len >= sizeof(parents))
            parent_len = sizeof(parents) - 1;
        memcpy(parents, path, parent_len);
        parents[parent_len] = '\0';
        float parents_w = draw_text_width(parents, FONT_SMALL, p.small_h);
        if (parents_w > room * 0.6f) {
            parents[0] = '\0';
            parents_w = 0.0f;
        }
        text(&p, FONT_SMALL, p.small_h, x0 + pad, crumb_text_y, parents, faint);
        fit_width(last, FONT_SMALL, p.small_h, room - parents_w, line, sizeof(line));
        text(&p, FONT_SMALL, p.small_h, x0 + pad + parents_w, crumb_text_y, line, text_c);
    }

    /* Rows. */
    float list_y = crumb_y + crumb_h + 6.0f * s;
    bool scrolls = view->total > view->row_count && view->row_count > 0;
    float row_right = right - (scrolls ? 8.0f * s : 0.0f);

    int selected_row = -1;
    for (int i = 0; i < view->row_count; i++)
        if (view->rows[i].selected)
            selected_row = i;
    float cursor = anim->cursor >= 0.0f ? anim->cursor : (float)selected_row;

    /* Selection: a soft accent wash fading to the right, a glowing bar on the left. */
    if (selected_row >= 0) {
        float sy = list_y + cursor * rh;
        float sel_x = x0 + margin, sel_w = width - 2.0f * margin;
        float wash[4], wash_end[4];
        with_alpha(wash, a, 0.26f);
        with_alpha(wash_end, a, 0.04f);
        gradient(&p, sel_x, sy + 2.0f * s, sel_w, rh - 4.0f * s, 7.0f * s, DRAW_ROUND_ALL,
                 DRAW_GRADIENT_HORIZONTAL, wash, wash_end);
        float bar_h = rh - 16.0f * s;
        float glow_c[4];
        with_alpha(glow_c, a, 0.18f + 0.14f * anim->pulse);
        pill(&p, sel_x + 3.0f * s, sy + 7.0f * s, 9.0f * s, rh - 14.0f * s, glow_c);
        pill(&p, sel_x + 6.0f * s, sy + 8.0f * s, 3.0f * s, bar_h, a);
    }

    float base_fade = p.fade;
    for (int i = 0; i < view->row_count; i++) {
        const MenuRow *row = &view->rows[i];
        /* New page: rows fade and slide in one after another. */
        float rt = ease_out((anim->page * 1.6f - i * 0.07f) / 0.6f);
        p.fade = base_fade * rt;
        float slide_x = (1.0f - rt) * ROW_SLIDE * s;

        float ry = list_y + i * rh;
        float ty = ry + (rh - p.body_h) * 0.5f + nudge;
        float near = clamp01(1.0f - absf(cursor - (float)i));
        bool sel = row->selected;

        float label_c[4];
        if (!row->available)
            memcpy(label_c, faint, sizeof(label_c));
        else if (row->kind == ITEM_INFO)
            memcpy(label_c, dim, sizeof(label_c));
        else
            mix(label_c, text_c, white, near);
        float value_c[4];
        mix(value_c, row->available ? dim : faint, white, row->available ? near * 0.8f : 0.0f);

        float label_x = x0 + pad + slide_x + near * 6.0f * s;
        float label_room = row_right - (x0 + pad) - VALUE_GAP * s - value_width(&p, row);
        fit_width(row->label, FONT_BODY, p.body_h, label_room, line, sizeof(line));
        text(&p, FONT_BODY, p.body_h, label_x, ty, line, label_c);

        float vr = row_right + slide_x;
        switch (row->kind) {
        case ITEM_SUBMENU:
            right_text(&p, FONT_BODY, p.body_h, vr - near * 2.0f * s, ty, ">", value_c);
            break;

        case ITEM_TOGGLE: {
            float t = anim->toggles[i] >= 0.0f ? clamp01(anim->toggles[i]) : (row->checked ? 1.0f : 0.0f);
            float w = TOGGLE_W * s, h = TOGGLE_H * s, k = (TOGGLE_H - 6.0f) * s;
            float tx0 = vr - w, ty0 = ry + (rh - h) * 0.5f;
            float off_c[4], fill[4];
            set_color(off_c, 1.0f, 1.0f, 1.0f, 0.13f);
            mix(fill, off_c, a, ease_out(t));
            if (!row->available)
                fill[3] *= 0.4f;
            pill(&p, tx0, ty0, w, h, fill);
            float kx = tx0 + 3.0f * s + (w - k - 6.0f * s) * ease_out(t);
            float knob_c[4];
            with_alpha(knob_c, row->available ? knob : faint, 1.0f);
            float knob_shadow[4];
            set_color(knob_shadow, 0.0f, 0.0f, 0.0f, 0.25f);
            pill(&p, kx, ty0 + 4.0f * s, k, k, knob_shadow);
            pill(&p, kx, ty0 + 3.0f * s, k, k, knob_c);
            break;
        }

        case ITEM_SLIDER: {
            float value_w = draw_text_width(row->value, FONT_SMALL, p.small_h);
            right_text(&p, FONT_SMALL, p.small_h, vr, ry + (rh - p.small_h) * 0.5f + nudge,
                       row->value, value_c);
            float w = SLIDER_W * s, h = SLIDER_H * s, k = KNOB * s;
            float sx0 = vr - value_w - 14.0f * s - w;
            float sy0 = ry + (rh - h) * 0.5f;
            float f = clamp01(row->fraction);
            pill(&p, sx0, sy0, w, h, track);
            float light[4];
            mix(light, a, white, 0.35f);
            if (row->available)
                gradient(&p, sx0, sy0, w * f, h, h * 0.5f, DRAW_ROUND_ALL, DRAW_GRADIENT_HORIZONTAL,
                         a, light);
            float ring[4];
            with_alpha(ring, a, 0.35f + 0.35f * near);
            float kx = sx0 + w * f - k * 0.5f, ky = ry + (rh - k) * 0.5f;
            pill(&p, kx - 3.0f * s * near, ky - 3.0f * s * near, k + 6.0f * s * near,
                 k + 6.0f * s * near, ring);
            pill(&p, kx, ky, k, k, row->available ? knob : faint);
            break;
        }

        case ITEM_LIST: {
            float arrows[4];
            mix(arrows, faint, a, near);
            float value_w = draw_text_width(row->value, FONT_BODY, p.body_h);
            float gap = draw_text_width("   ", FONT_BODY, p.body_h);
            right_text(&p, FONT_BODY, p.body_h, vr, ty, ">", arrows);
            float vx = vr - draw_text_width(">", FONT_BODY, p.body_h) - gap - value_w;
            float list_c[4];
            mix(list_c, row->available ? text_c : faint, white, row->available ? near : 0.0f);
            text(&p, FONT_BODY, p.body_h, vx, ty, row->value, list_c);
            right_text(&p, FONT_BODY, p.body_h, vx - gap, ty, "<", arrows);
            break;
        }

        case ITEM_ACTION:
            if (row->value[0])
                right_text(&p, FONT_BODY, p.body_h, vr, ty, row->value, value_c);
            if (row->confirm_progress > 0.0f) {
                float h = 3.0f * s;
                gradient(&p, x0 + margin, ry + rh - 3.0f * s - h,
                         (width - 2.0f * margin) * clamp01(row->confirm_progress), h, h * 0.5f,
                         DRAW_ROUND_ALL, DRAW_GRADIENT_HORIZONTAL, a_soft, a);
            }
            break;

        case ITEM_INFO:
            if (row->value[0])
                right_text(&p, FONT_BODY, p.body_h, vr, ty, row->value, value_c);
            break;
        }
        (void)sel;
    }
    p.fade = base_fade;

    /* Scrollbar. */
    if (scrolls) {
        float area = view->row_count * rh - 8.0f * s;
        float thumb = area * view->row_count / view->total;
        float travel = view->total > 1 ? (area - thumb) * view->cursor / (view->total - 1) : 0.0f;
        float sx = x1 - margin - 2.0f * s;
        float track_c[4], thumb_c[4];
        set_color(track_c, 1.0f, 1.0f, 1.0f, 0.05f);
        with_alpha(thumb_c, a, 0.75f);
        pill(&p, sx, list_y + 4.0f * s, 2.5f * s, area, track_c);
        pill(&p, sx, list_y + 4.0f * s + travel, 2.5f * s, thumb, thumb_c);
    }

    /* Footer: key hints, or the result of the last action. */
    float footer_y = y0 + total_h - footer_h;
    if (bg)
        box(&p, x0 + 1.0f * s, footer_y, width - 2.0f * s, 1.0f * s, hair);
    float key_h = p.small_h + 6.0f * s;
    float key_y = footer_y + (footer_h - key_h) * 0.5f;
    if (view->status[0]) {
        float dot = 7.0f * s;
        pill(&p, x0 + pad, footer_y + (footer_h - dot) * 0.5f, dot, dot, a);
        fit_width(view->status, FONT_SMALL, p.small_h, content - 16.0f * s, line, sizeof(line));
        text(&p, FONT_SMALL, p.small_h, x0 + pad + dot + 9.0f * s,
             footer_y + (footer_h - p.small_h) * 0.5f, line, text_c);
    } else {
        float kx = x0 + pad;
        kx = key_hint(&p, kx, key_y, key_h, "X", "Select", cap, white, dim);
        kx = key_hint(&p, kx, key_y, key_h, "O", "Back", cap, white, dim);
        key_hint(&p, kx, key_y, key_h, "< >", "Change", cap, white, dim);
    }

    /* Description card beside the panel: the item's name, then its help. */
    if (bg && view->help[0] && selected_row >= 0) {
        char lines[DESC_LINES][DRAW_TEXT];
        float card_w = DESC_W * s;
        float inner = card_w - 2.0f * 18.0f * s;
        int count = wrap_width(view->help, FONT_SMALL, p.small_h, inner, lines, DESC_LINES);
        float line_h = p.small_h * 1.2f;
        float card_h = 16.0f * s + p.body_h + 6.0f * s + count * line_h + 14.0f * s;
        float gap = 14.0f * s;
        float cx = x0 - gap - card_w;
        if (cx < outside)
            cx = x1 + gap;
        float cy = list_y + cursor * rh + rh * 0.5f - card_h * 0.5f;
        if (cy < y0)
            cy = y0;
        if (cy + card_h > y0 + total_h)
            cy = y0 + total_h - card_h;
        if (count > 0 && cx + card_w <= DRAW_SCREEN_W) {
            for (int i = 3; i >= 1; i--) {
                float o = i * 4.0f * s;
                float c[4];
                with_alpha(c, shadow, 0.06f * (4 - i) / 3.0f * opacity);
                shape(&p, cx - o, cy - o + 3.0f * s, card_w + 2 * o, card_h + 2 * o, 10.0f * s + o,
                      DRAW_ROUND_ALL, 4.0f * s, c);
            }
            gradient(&p, cx, cy, card_w, card_h, 10.0f * s, DRAW_ROUND_ALL, DRAW_GRADIENT_VERTICAL,
                     top_bg, bottom_bg);
            shape(&p, cx, cy, card_w, card_h, 10.0f * s, DRAW_ROUND_ALL, 1.0f * s, border);
            pill(&p, cx + 8.0f * s, cy + 14.0f * s, 3.0f * s, card_h - 28.0f * s, a);
            const MenuRow *row = &view->rows[selected_row];
            fit_width(row->label, FONT_BODY, p.body_h, inner, line, sizeof(line));
            text(&p, FONT_BODY, p.body_h, cx + 18.0f * s, cy + 14.0f * s, line, white);
            for (int i = 0; i < count; i++)
                text(&p, FONT_SMALL, p.small_h, cx + 18.0f * s,
                     cy + 14.0f * s + p.body_h + 6.0f * s + i * line_h, lines[i], dim);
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
