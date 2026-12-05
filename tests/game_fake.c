/* Fake game layer for host tests. Records calls instead of touching a game. */
#include "../src/game.h"
#include "game_fake.h"

#include <string.h>

FakeGame fake;

void fake_reset(void)
{
    memset(&fake, 0, sizeof(fake));
    fake.solo = true;
    fake.time_scale = 1.0f;
    fake.hour = 9;
    fake.minute = 30;
    fake.gravity = -GAME_GRAVITY;
    fake.player_speed = 1.0f;
    fake.fall_damage = true;
}

bool game_init(uint64_t base_address) { (void)base_address; return true; }
bool game_is_solo_ready(void) { return fake.solo; }

bool game_set_god_mode(uint32_t level) { fake.god_mode = level; fake.god_writes++; return true; }
bool game_set_unlimited_ammo(bool enabled) { fake.ammo = enabled; return true; }
bool game_set_time_scale(float scale) { fake.time_scale = scale; return true; }

bool game_add_money(uint32_t amount) { if (!fake.solo) return false; fake.money += amount; return true; }
bool game_add_xp(uint32_t amount) { if (!fake.solo) return false; fake.xp += amount; return true; }
bool game_add_skill_points(uint32_t amount) { if (!fake.solo) return false; fake.skill_points += amount; return true; }
bool game_give_medkits(uint32_t amount) { if (!fake.solo) return false; fake.medkits += amount; return true; }
bool game_add_armor(int32_t amount) { if (!fake.solo) return false; fake.armor += amount; return true; }

bool game_get_position(float position[3])
{
    if (!fake.solo)
        return false;
    memcpy(position, fake.position, sizeof(fake.position));
    return true;
}

bool game_set_position(const float position[3])
{
    if (!fake.solo)
        return false;
    memcpy(fake.position, position, sizeof(fake.position));
    fake.teleports++;
    return true;
}

bool game_get_time_of_day(uint32_t *hour, uint32_t *minute, uint32_t *second)
{
    if (!fake.solo)
        return false;
    *hour = fake.hour;
    *minute = fake.minute;
    *second = 0;
    return true;
}

bool game_set_time_of_day(uint32_t hour, uint32_t minute, uint32_t second)
{
    (void)second;
    if (!fake.solo || hour > 23 || minute > 59)
        return false;
    fake.hour = hour;
    fake.minute = minute;
    fake.time_sets++;
    return true;
}

bool game_unlock_all_safe_houses(void) { if (!fake.solo) return false; fake.safe_houses++; return true; }
bool game_unlock_all_shop_items(void) { if (!fake.solo) return false; fake.shop++; return true; }

bool game_set_gravity(float z) { if (!fake.solo) return false; fake.gravity = z; fake.gravity_writes++; return true; }
bool game_set_player_speed(float scale) { if (!fake.solo) return false; fake.player_speed = scale; return true; }
bool game_set_fall_damage(bool enabled) { if (!fake.solo) return false; fake.fall_damage = enabled; return true; }
bool game_set_collision_immunity(bool enabled) { if (!fake.solo) return false; fake.collision_immune = enabled; return true; }
bool game_set_ignore_skill_lock(bool enabled) { if (!fake.solo) return false; fake.skill_lock_off = enabled; return true; }
bool game_set_weapon_slots(uint32_t count) { if (!fake.solo) return false; fake.weapon_slots = count; return true; }
bool game_set_unlimited_reliability(bool enabled) { if (!fake.solo) return false; fake.reliability = enabled; return true; }
bool game_set_all_weapons(bool enabled) { if (!fake.solo) return false; fake.all_weapons = enabled; return true; }
bool game_set_ignore_player(bool enabled) { if (!fake.solo) return false; fake.ignore_player = enabled; return true; }
bool game_set_unlock_all_skills(bool enabled) { fake.all_skills = enabled; return true; }
bool game_set_free_crafting(bool enabled) { fake.free_crafting = enabled; return true; }
int game_unlock_all_skills_now(void) { if (!fake.solo) return -1; return ++fake.skills_bought == 1 ? 40 : 0; }
int game_purchase_all_weapons(void) { if (!fake.solo) return -1; fake.weapons_bought++; return 12; }
int game_buy_all_maps(void) { if (!fake.solo) return -1; fake.maps_bought++; return 24; }
int game_buy_all_items(void) { if (!fake.solo) return -1; fake.items_bought++; return 9; }
int game_max_money(void) { if (!fake.solo) return -1; fake.money_maxed++; return 1; }
int game_max_xp_level(void) { if (!fake.solo) return -1; fake.xp_maxed++; return 30; }
int game_max_karma(void) { if (!fake.solo) return -1; fake.karma_maxed++; return 6; }
int game_max_everything(void) { if (!fake.solo) return -1; fake.everything_maxed++; return 36; }
int game_max_all_upgrades(void) { if (!fake.solo) return -1; fake.upgrades_bought++; return 7; }
int game_buy_whole_catalog(void) { return fake.solo ? 0 : -1; }
int game_unlock_everything(void) { if (!fake.solo) return -1; fake.everything++; fake.safe_houses++; fake.shop++; return 59; }
