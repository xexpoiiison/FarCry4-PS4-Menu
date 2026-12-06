/*
 * Draws the menu. Two backends:
 *   - in-game: colored quads (panel and pixel-font text) added to the game's
 *     own HUD renderer at the end of each HUD frame (render_hud.c);
 *   - notifications: PS4 system notifications, as a fallback.
 * The in-game panel is used, with notifications as the fallback.
 */
#pragma once

#include "../fc4_features.h"
#include "../menu/menu.h"

#include <stdbool.h>
#include <stdint.h>

/* Checks the HUD renderer classes and hooks their end of frame. */
bool render_init(uint64_t base_address);
void render_shutdown(void);

/* Why in-game drawing is or is not available. */
const char *render_status(void);

/* Call once per controller sample. */
void render_frame(const MenuState *state, const MenuTheme *theme);

/* One-off message, independent of the menu. */
void render_message(const char *format, ...);
