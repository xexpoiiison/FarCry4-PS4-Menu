/*
 * Draws the menu. The current backend shows it as PS4 system notifications.
 * The game-UI backend (the game's own Flash menus) will replace it; see
 * docs/game-ui.md.
 */
#pragma once

#include "../fc4_features.h"
#include "../menu/menu.h"

/* Call once per controller sample. Redraws only when the view changes. */
void render_frame(const MenuState *state, const MenuTheme *theme);

/* One-off message, independent of the menu. */
void render_message(const char *format, ...);
