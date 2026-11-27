/* Shared between the render backends. Not part of the public render API. */
#pragma once

#include "../menu/menu.h"
#include "drawlist.h"

#include <stdbool.h>
#include <stdint.h>

/* Notification backend. enabled=false stops it without a "closed" message. */
void notify_frame(const MenuState *state, bool enabled);
void notify_send(const char *text);

/* Engine backend. */
bool engine_init(uint64_t base_address, const char **status);
void engine_shutdown(void);
DrawExchange *engine_exchange(void);
void engine_counters(uint32_t *frames, uint32_t *drawn);
