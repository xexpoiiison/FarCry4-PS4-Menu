/*
 * Draws the menu. Two backends:
 *   - in-game: colored quads (panel and pixel-font text) added to the game's
 *     own HUD renderer at the end of each HUD frame (render_hud.c);
 *   - notifications: PS4 system notifications, as a fallback.
 * Settings > Display > Draw with picks one or both.
 */
#pragma once

#include "../fc4_features.h"
#include "../menu/menu.h"

#include <stdbool.h>
#include <stdint.h>

/* Checks the HUD renderer classes and hooks their end of frame. */
bool render_init(uint64_t base_address);
void render_shutdown(void);

/* Why in-game drawing is or is not available, for the Display menu. */
const char *render_status(void);

/* Call once per controller sample. */
void render_frame(const MenuState *state, const MenuTheme *theme);

/* HUD layers (renderers) seen so far; the touchpad picks one to draw on. */
int render_layer_count(void);

/* How often the game ran the frame hook, and how often it drew the menu. */
void render_counters(uint32_t *frames, uint32_t *drawn);

/* One-off message, independent of the menu. */
void render_message(const char *format, ...);
