#pragma once

#include <stdbool.h>
#include <stdint.h>

typedef struct {
    bool solo;
    uint32_t god_mode;
    int god_writes;
    bool ammo;
    float time_scale;
    uint32_t money, xp, skill_points, medkits;
    int32_t armor;
    float position[3];
    int teleports;
    uint32_t hour, minute;
    int time_sets;
    int safe_houses, shop;
    float gravity, player_speed;
    bool fall_damage, collision_immune, skill_lock_off;
    uint32_t weapon_slots;
    int gravity_writes;
    bool reliability, all_weapons, ignore_player, all_skills, free_crafting;
    int skills_bought, weapons_bought, upgrades_bought, everything, maps_bought, items_bought;
    int money_maxed, xp_maxed, karma_maxed, everything_maxed;
} FakeGame;

extern FakeGame fake;
void fake_reset(void);
