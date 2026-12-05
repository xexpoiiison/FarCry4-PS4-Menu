/* The menu tree, the settings it saves, and what each item does in the game. */
#pragma once

#include "menu/menu.h"

#include <stdbool.h>
#include <stdint.h>

/* Where the menu is drawn (Settings > Display > Draw with). */
enum { RENDER_BOTH, RENDER_GAME, RENDER_NOTIFY };

/* Units of the HUD layer the menu draws into (Settings > Display > Coordinates). */
enum { COORDS_1080P, COORDS_720P, COORDS_UNIT, COORDS_TWIPS };

/* How many of the game's HUD layers the menu can pick from. */
#define HUD_LAYERS 8

typedef struct {
    uint8_t accent_r, accent_g, accent_b;
    float panel_opacity; /* 0..1 */
    float x, y;          /* panel position, fraction of the screen 0..1 */
    float scale;         /* 0.5..1.5 */

    int renderer;        /* RENDER_* */
    int coords;          /* COORDS_* */
    int layer;           /* which HUD layer draws the menu, 0 .. HUD_LAYERS-1 */
    bool backgrounds;
    float text_scale;    /* 1 is the font at its made size */
    float row_height;
    float text_offset_y;
} MenuTheme;

/* Shown under Settings > Display, e.g. "Ready" or why in-game drawing is off. */
void features_set_draw_status(const char *status);

/* Touchpad while the menu is open: moves the menu to the next of the HUD layers
 * the game has drawn so far (layers > 0), so the right one can be found without
 * seeing the menu. Returns a short status line. */
const char *features_next_layer(MenuState *state, int layers);

/* Builds the tree, loads saved settings and initialises state. config_path lists the
 * settings files to try, separated by ';' (NULL for none). */
void features_init(MenuState *state, const char *config_path);

/* The buttons held this sample (MENU_BTN_*) and the left stick (-1..1),
 * before the menu takes them. */
void features_input(uint32_t buttons, float stick_x, float stick_y);

/* A one-off line for a notification (settings loaded, saving failed), or NULL. */
const char *features_take_notice(void);

/* Call once per controller sample, after menu_update(). */
void features_tick(MenuState *state);

bool features_block_sticks(void);
void features_theme(MenuTheme *theme);

Menu *features_root(void);
