/* Shared between the render backends. Not part of the public render API. */
#pragma once

#include "../menu/menu.h"
#include "drawlist.h"

#include <stdbool.h>
#include <stdint.h>

/* Notification backend. enabled=false stops it without a "closed" message. */
void notify_frame(const MenuState *state, bool enabled);
void notify_send(const char *text);

/* In-game backend: the game's HUD (FireUI) renderer, render_hud.c. */
bool hud_init(uint64_t base_address, DrawExchange *exchange, const char **status);
void hud_shutdown(void);
int hud_layer_count(void);
void hud_counters(uint32_t *frames, uint32_t *drawn);
