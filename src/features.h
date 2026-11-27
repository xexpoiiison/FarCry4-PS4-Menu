/* The menu tree, the settings it saves, and what each item does in the game. */
#pragma once

#include "menu/menu.h"

#include <stdbool.h>
#include <stdint.h>

typedef struct {
    uint8_t accent_r, accent_g, accent_b;
    float panel_opacity; /* 0..1 */
    float x, y;          /* panel position, fraction of the screen 0..1 */
    float scale;         /* 0.5..1.5 */
} MenuTheme;

/* Builds the tree, loads saved settings from config_path (if any) and initialises state. */
void features_init(MenuState *state, const char *config_path);

/* Call once per controller sample, after menu_update(). */
void features_tick(MenuState *state);

bool features_block_sticks(void);
void features_theme(MenuTheme *theme);

Menu *features_root(void);
