/*
 * The menu as a list of rectangles and text lines, laid out in a 1920x1080
 * screen. Pure C, so the layout is unit tested on the build machine.
 *
 * The controller thread builds a list and publishes it; the game's HUD
 * renderer takes the newest one and draws it (render_hud.c). A lock-free
 * triple buffer passes lists between the two threads.
 */
#pragma once

#include "../fc4_features.h"
#include "../menu/menu.h"

#include <stdbool.h>
#include <stdint.h>

#define DRAW_SCREEN_W 1920.0f
#define DRAW_SCREEN_H 1080.0f

#define DRAW_MAX_COMMANDS 320
#define DRAW_TEXT 96

#define DRAW_ROUND_TOP    1u
#define DRAW_ROUND_BOTTOM 2u
#define DRAW_ROUND_ALL    3u

#define DRAW_GRADIENT_NONE       0u
#define DRAW_GRADIENT_VERTICAL   1u /* color at the top, color2 at the bottom */
#define DRAW_GRADIENT_HORIZONTAL 2u /* color on the left, color2 on the right */

typedef enum {
    DRAW_RECT,
    DRAW_TEXT_LINE,
    DRAW_ICON,
} DrawKind;

/* Drawn icons (DRAW_ICON): x, y is the top-left of a square of side w. */
enum {
    ICON_CROSS,       /* PlayStation buttons */
    ICON_CIRCLE,
    ICON_SQUARE,
    ICON_TRIANGLE,
    ICON_LEFT_RIGHT,  /* d-pad left / right */
    ICON_UP_DOWN,
    ICON_CHEVRON,     /* > */
    ICON_CHECK,
    ICON_ARROW_LEFT,  /* filled triangles */
    ICON_ARROW_RIGHT,
};

typedef struct {
    DrawKind kind;
    float x, y, w, h;   /* top-left corner and size; text uses x, y only */
    float color[4];     /* r, g, b, a in 0..1 */
    float radius;       /* rects: rounded corner radius, 0 for square */
    float line;         /* rects: outline thickness, 0 for filled */
    uint8_t corners;    /* rects: which corners the radius rounds, DRAW_ROUND_* */
    uint8_t gradient;   /* rects: DRAW_GRADIENT_*, from color to color2 */
    float color2[4];
    float skew;         /* rects: the top edge sits this far right of the bottom edge */
    float tracking;     /* text: extra pixels between letters */
    uint8_t icon;       /* icons: ICON_* */
    float size;         /* text: line height in pixels, the top of the line at y */
    uint8_t font;       /* text: FONT_SMALL, FONT_BODY or FONT_TITLE */
    char text[DRAW_TEXT];
} DrawCommand;

typedef struct {
    int count;
    bool visible;
    /* How the HUD backend draws this list (MenuTheme values). */
    uint8_t coords, layer;
    DrawCommand commands[DRAW_MAX_COMMANDS];
} DrawList;

/* Text and row size, in 1920x1080 pixels, before scaling. */
typedef struct {
    float text_scale;     /* 1 draws the fonts at the size they were made */
    float row_height;
    float text_offset_y;  /* moves text down inside its row */
    bool backgrounds;     /* draw the panel rectangles */
} DrawMetrics;

/* Where the animations are. render.c moves these towards the menu's state a
 * little every frame; draw_anim_rest() gives the settled state (no motion). */
typedef struct {
    float open;                     /* 0 hidden .. 1 fully shown */
    float cursor;                   /* selection bar row (fractional); < 0: the selected row */
    float page;                     /* 0 .. 1 since the page changed (rows cascade in) */
    float toggles[MENU_MAX_ROWS];   /* switch knob 0 off .. 1 on; < 0: the row's state */
    float pulse;                    /* 0 .. 1 .. 0, a slow breathing for the selection */
} DrawAnim;

void draw_anim_rest(DrawAnim *anim);

/* Lays out the menu. An empty, invisible list when the view is closed and the
 * closing animation is done. anim may be NULL (settled). */
void draw_layout(const MenuView *view, const MenuTheme *theme, const DrawMetrics *metrics,
                 const DrawAnim *anim, DrawList *out);

/* Text helpers, exposed for tests. */
float draw_text_width(const char *text, int font, float height);
void draw_fit_text(const char *text, int max_chars, char *out, size_t size);

/* ---- Triple buffer between the controller thread and the frame callback -- */

typedef struct {
    DrawList lists[3];
    uint32_t middle;   /* index of the spare list, plus DRAW_FRESH when it is new */
    uint32_t back;     /* writer's list */
    uint32_t front;    /* reader's list */
} DrawExchange;

#define DRAW_FRESH 4u

void draw_exchange_init(DrawExchange *exchange);

/* Writer: fill this list, then publish it. */
DrawList *draw_exchange_back(DrawExchange *exchange);
void draw_exchange_publish(DrawExchange *exchange);

/* Reader: the newest published list (the previous one if nothing new came). */
const DrawList *draw_exchange_front(DrawExchange *exchange);
