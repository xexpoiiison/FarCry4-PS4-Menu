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
bool game_give_medkits(uint32_t amount);
bool game_add_armor(int32_t amount);

/* Local player position in world units (metres). */
bool game_get_position(float position[3]);
bool game_set_position(const float position[3]);

/* Time of day, 24-hour clock. */
bool game_get_time_of_day(uint32_t *hour, uint32_t *minute, uint32_t *second);
bool game_set_time_of_day(uint32_t hour, uint32_t minute, uint32_t second);

/* Unlocks through the game's own script functions. These change the save. */
bool game_unlock_all_safe_houses(void);
bool game_unlock_all_shop_items(void);

/* Local player movement and abilities, through the game's script functions. */
#define GAME_GRAVITY 9.81f
bool game_set_gravity(float z);               /* -GAME_GRAVITY is normal */
bool game_set_player_speed(float scale);      /* animation speed, 1 is normal */
bool game_set_fall_damage(bool enabled);
bool game_set_collision_immunity(bool enabled);
bool game_set_ignore_skill_lock(bool enabled);/* skills without their prerequisites */
bool game_set_weapon_slots(uint32_t count);   /* 1..4, changes the save */

/* Developer cheat switches (single-player only). */
bool game_set_unlimited_reliability(bool enabled); /* guns never jam */
bool game_set_all_weapons(bool enabled);           /* the AllWeaponsUnlock cheat */
bool game_set_ignore_player(bool enabled);         /* enemies do not react to you */

/* Patches the skills screen so every skill reads as unlocked. Undone with false. */
bool game_set_unlock_all_skills(bool enabled);
/* Patches the crafting checks so every recipe is affordable and crafting takes nothing. */
bool game_set_free_crafting(bool enabled);

/* Permanent unlocks through the game's own purchase path (saved with the game).
 * Each returns how many things it bought or levelled, or -1 outside single-player. */
int game_unlock_all_skills_now(void);  /* every skill, free */
int game_purchase_all_weapons(void);   /* every shop weapon, unlocked and owned */
int game_buy_all_maps(void);           /* every shop map bought (revealed) */
int game_buy_all_items(void);          /* every other one-time shop item; no syringes or ammo */
int game_max_all_upgrades(void);       /* every crafted upgrade at its top level */
int game_buy_whole_catalog(void);      /* everything the purchase catalog holds */
int game_unlock_everything(void);

/* Max out (saved with the game). Levels gained, or -1 outside single-player. */
int game_max_money(void);              /* fills the wallet to its limit, at once; 1 or -1 */
int game_max_xp_level(void);           /* XP to the top level, every level-up given */
int game_max_karma(void);              /* karma to the top karma level */
int game_max_everything(void);         /* XP, karma and money */      /* all of the above plus safe houses and the shop */
