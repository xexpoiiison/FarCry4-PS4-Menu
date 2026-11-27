/* Far Cry 4 (PS4, update 1.08) game interface. See docs/addresses.md. */
#pragma once

#include <stdbool.h>
#include <stdint.h>

/* Returns false if the running eboot is not the build the addresses came from. */
bool game_init(uint64_t base_address);

/* True only when a save is loaded and exactly one player is in the session. */
bool game_is_solo_ready(void);

/* Persistent values. Each returns false if the game object is not available. */
bool game_set_god_mode(uint32_t level);
bool game_set_unlimited_ammo(bool enabled);
bool game_set_time_scale(float scale);

/* One-shot rewards for the local player. */
bool game_add_money(uint32_t amount);
bool game_add_xp(uint32_t amount);
bool game_add_skill_points(uint32_t amount);
