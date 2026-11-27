/*
 * Menu engine. Pure C with no console dependencies, so it is unit tested on
 * the build machine (tests/test_menu.c).
 *
 * The engine owns navigation and values. A renderer only reads a MenuView.
 */
#pragma once

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

/* Engine buttons. main.c maps controller buttons onto these. */
enum {
    MENU_BTN_UP       = 1u << 0,
    MENU_BTN_DOWN     = 1u << 1,
    MENU_BTN_LEFT     = 1u << 2,
    MENU_BTN_RIGHT    = 1u << 3,
    MENU_BTN_CROSS    = 1u << 4,
    MENU_BTN_CIRCLE   = 1u << 5,
    MENU_BTN_SQUARE   = 1u << 6,
    MENU_BTN_TRIANGLE = 1u << 7,
    MENU_BTN_L1       = 1u << 8,
    MENU_BTN_R1       = 1u << 9,
    MENU_BTN_L2       = 1u << 10,
    MENU_BTN_R2       = 1u << 11,
    MENU_BTN_L3       = 1u << 12,
    MENU_BTN_R3       = 1u << 13,
    MENU_BTN_OPTIONS  = 1u << 14,
    MENU_BTN_TOUCHPAD = 1u << 15,
};

typedef enum {
    ITEM_SUBMENU, /* Cross or Right opens it */
    ITEM_TOGGLE,  /* Cross flips; Left sets off, Right sets on */
    ITEM_SLIDER,  /* Left/Right step, hold to speed up, L1/R1 jump to ends */
    ITEM_LIST,    /* Left/Right cycle through named options */
    ITEM_ACTION,  /* Cross runs it, optionally after holding to confirm */
    ITEM_INFO,    /* Read-only line, skipped by the cursor */
} MenuItemKind;

typedef struct MenuItem MenuItem;
typedef struct Menu Menu;

struct MenuItem {
    MenuItemKind kind;
    const char *label;
    const char *help;      /* shown in the footer while selected */
    const char *key;       /* config key; NULL means not saved */

    Menu *submenu;         /* ITEM_SUBMENU */

    bool *toggle;          /* ITEM_TOGGLE */
    bool toggle_default;

    float *value;          /* ITEM_SLIDER */
    float min, max, step, value_default;
    const char *format;    /* printf format for the value, e.g. "%.0f m" */

    int *index;            /* ITEM_LIST */
    const char *const *options;
    int option_count;
    int index_default;

    bool hold_to_confirm;  /* ITEM_ACTION: Cross must be held */

    /* Called after the value changes (toggle, slider, list). */
    void (*on_change)(const MenuItem *item);
    /* Called when an action runs. Returns the status line to show, or NULL. */
    const char *(*on_activate)(const MenuItem *item);
    /* Fills the value text for ITEM_INFO and overrides it for others. */
    void (*describe)(const MenuItem *item, char *out, size_t size);
    /* Returns false when the item cannot be used right now. NULL means always. */
    bool (*available)(void);
};

struct Menu {
    const char *title;
    MenuItem *items;
    int count;
};

#define MENU_MAX_DEPTH  8
#define MENU_MAX_ROWS   16
#define MENU_TEXT       64
#define MENU_LONG_TEXT  160

/* Frames at ~60 Hz pad polling. */
#define MENU_REPEAT_DELAY     14
#define MENU_REPEAT_INTERVAL  3
#define MENU_FAST_AFTER       45
#define MENU_FAST_FACTOR      10
#define MENU_CONFIRM_FRAMES   45
#define MENU_STATUS_FRAMES    150

typedef struct {
    char label[MENU_TEXT];
    char value[MENU_TEXT];
    MenuItemKind kind;
    float fraction;          /* slider position 0..1 */
    float confirm_progress;  /* hold-to-confirm progress 0..1 */
    bool checked;            /* toggle state */
    bool selected;
    bool available;
} MenuRow;

typedef struct {
    bool open;
    char title[MENU_TEXT];
    char path[MENU_LONG_TEXT];   /* "Main > Player > Rewards" */
    char help[MENU_LONG_TEXT];
    char status[MENU_TEXT];
    MenuRow rows[MENU_MAX_ROWS];
    int row_count;
    int cursor;                  /* index of the selected item in the menu */
    int total;                   /* items in the menu */
    bool more_above;
    bool more_below;
} MenuView;

typedef struct {
    Menu *menu;
    int cursor;
    int scroll;
} MenuLevel;

typedef struct {
    Menu *root;
    MenuLevel stack[MENU_MAX_DEPTH];
    int depth;
    bool open;

    uint32_t open_combo;   /* buttons that open/close the menu together */
    int visible_rows;      /* 3..MENU_MAX_ROWS */

    uint32_t previous;
    uint32_t suppressed;   /* held across an open/close; ignored until released */
    uint32_t held_frames[16];
    int confirm_frames;
    int status_frames;
    char status[MENU_TEXT];

    /* Bumped whenever the view could look different. */
    uint32_t revision;
    /* Set when any saved value changed since the last menu_take_dirty(). */
    bool dirty;
} MenuState;

void menu_init(MenuState *state, Menu *root, uint32_t open_combo, int visible_rows);

/* Feed one controller sample. Returns true when the game must not see it. */
bool menu_update(MenuState *state, uint32_t buttons);

void menu_set_open(MenuState *state, bool open);
void menu_set_status(MenuState *state, const char *text);
void menu_set_visible_rows(MenuState *state, int rows);
void menu_build_view(const MenuState *state, MenuView *view);

/* Returns and clears the "saved values changed" flag. */
bool menu_take_dirty(MenuState *state);

/* Formats an item's current value the way the menu shows it. */
void menu_format_value(const MenuItem *item, char *out, size_t size);

/* Puts every saved item under root back to its default. */
void menu_reset_defaults(Menu *root);

/* Visits every item reachable from root (each menu once). */
typedef void (*MenuVisitor)(MenuItem *item, void *context);
void menu_visit(Menu *root, MenuVisitor visitor, void *context);
