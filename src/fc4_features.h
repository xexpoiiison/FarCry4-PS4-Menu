/* The menu tree, the settings it saves, and what each item does in the game. */
#pragma once

#include "menu/menu.h"

#include <stdbool.h>
#include <stdint.h>

/* Where the menu is drawn (Settings > Display > Draw with). */
enum { RENDER_BOTH, RENDER_GAME, RENDER_NOTIFY };

/* How text reaches the engine's debug text (Settings > Display > Text mode). */
enum { TEXT_SCREEN, TEXT_SCREEN_HUD, TEXT_WORLD };

/* Units the engine expects for positions (Settings > Display > Coordinates). */
enum { COORDS_1080P, COORDS_720P, COORDS_UNIT };

typedef struct {
    uint8_t accent_r, accent_g, accent_b;
    float panel_opacity; /* 0..1 */
    float x, y;          /* panel position, fraction of the screen 0..1 */
    float scale;         /* 0.5..1.5 */

    int renderer;        /* RENDER_* */
    int text_mode;       /* TEXT_* */
    int coords;          /* COORDS_* */
    int shape_mode;      /* 0 or 1, passed to the engine's triangle call */
    bool backgrounds;
    float char_width;    /* 1920x1080 pixels at scale 1 */
    float row_height;
    float text_offset_y;
} MenuTheme;

/* Shown under Settings > Display, e.g. "Ready" or why in-game drawing is off. */
void features_set_draw_status(const char *status);

/* Touchpad while the menu is open: steps Text mode and Coordinates together, so
 * the panel can be found without seeing the menu. Returns a short status line. */
const char *features_cycle_draw_setup(MenuState *state);

/* Builds the tree, loads saved settings from config_path (if any) and initialises state. */
void features_init(MenuState *state, const char *config_path);

/* Call once per controller sample, after menu_update(). */
void features_tick(MenuState *state);

bool features_block_sticks(void);
void features_theme(MenuTheme *theme);

Menu *features_root(void);
