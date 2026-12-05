/* The menu tree, the settings it saves, and what each item does in the game. */
#include "fc4_features.h"
#include "game.h"
#include "menu/config.h"

#include <math.h>
#include <stdio.h>
#include <string.h>

#define COUNT_OF(a) ((int)(sizeof(a) / sizeof((a)[0])))

#define AUTOSAVE_DELAY_TICKS 20
#define MAX_CONFIG_PATHS 4
#define FREEZE_INTERVAL_TICKS 60
#define TELEPORT_SLOTS 5
#define REAPPLY_TICKS 60
/* Nothing touches the game until single-player has been up this long: writing
 * during the loading screen crashes it. About 10 seconds. */
#ifndef SOLO_SETTLE_TICKS
#define SOLO_SETTLE_TICKS 600
#endif
#define MOVE_MIN_STEP 0.002f  /* metres per sample */
#define MOVE_MAX_STEP 0.20f   /* a sprint is about 0.12 */
#define STICK_DEADZONE 0.25f

static MenuState *s_state;
static char s_config_paths[MAX_CONFIG_PATHS][256]; /* where settings may live, in order */
static int  s_config_path_count;
static char s_config_path[256];                    /* the one that worked, or "" */
static char s_notice[MENU_TEXT];                   /* waiting for features_take_notice */
static bool s_save_failed;
static char s_message[MENU_TEXT];

/* ---- Values the menu edits ---------------------------------------------- */

static int   s_god_mode;
static bool  s_unlimited_ammo;
static float s_money = 10000.0f;
static float s_xp = 1000.0f;
static float s_skill_points = 5.0f;
static float s_medkits = 3.0f;
static float s_armor = 3.0f;

static float s_player_speed = 1.0f;
static int   s_gravity;
static bool  s_fly;
static float s_fly_speed = 25.0f;
static bool  s_no_fall_damage;
static bool  s_collision_immune;
static bool  s_skill_lock_off; /* turned on by the unlock buttons */
static bool  s_free_crafting; /* only on when pressed; never saved */
static bool  s_all_weapons;
static bool  s_reliability;
static bool  s_ignore_player;
static uint32_t s_pad;
static float s_stick;
static float s_last[3];
static bool  s_have_last;

static float s_speed = 1.0f;
static float s_time = 12.0f;
static bool  s_freeze_time;

static int   s_slot;
static float s_lift = 25.0f;
static float s_saved[TELEPORT_SLOTS][3];
static bool  s_saved_used[TELEPORT_SLOTS];

static int   s_combo;
static float s_rows = 8.0f;
static bool  s_block_sticks;
static bool  s_autosave = true;

static int   s_accent;
static float s_custom_r = 255.0f, s_custom_g = 255.0f, s_custom_b = 255.0f;
static float s_opacity = 85.0f;
static float s_pos_x = 66.0f, s_pos_y = 10.0f;
static float s_scale = 100.0f;

static int   s_renderer = RENDER_GAME;
static int   s_coords = COORDS_1080P;
static int   s_layer;
static bool  s_backgrounds = true;
static float s_text_size = 100.0f;
static float s_row_height = 36.0f;
static float s_text_offset = 0.0f;
static char  s_draw_status[MENU_TEXT] = "Starting";

/* What has been written to the game, so it can be undone once. */
static bool s_god_applied, s_ammo_applied, s_speed_applied;
static bool s_fall_applied, s_collision_applied, s_skill_lock_applied, s_skills_patched, s_crafting_patched;
static bool s_weapons_applied, s_reliability_applied, s_ignore_applied;
static int  s_gravity_applied; /* index into k_gravity_values last written */
static int  s_reapply_ticks;
static int  s_autosave_ticks;
static int  s_freeze_ticks;
static bool s_was_open;

/* ---- Option lists ------------------------------------------------------- */

static const char *const k_god_options[] = { "Off", "Level 1", "Level 2" };
static const char *const k_gravity_options[] = { "Normal", "Low", "Moon", "Zero" };
static const float k_gravity_values[] = { GAME_GRAVITY, 4.9f, 1.62f, 0.0f };
static const char *const k_slots[TELEPORT_SLOTS] = { "Slot 1", "Slot 2", "Slot 3", "Slot 4", "Slot 5" };

static const char *const k_combo_names[] = { "L3 + R3", "L1 + R3", "R3 + Square", "L1 + Square" };
static const uint32_t k_combo_masks[] = {
    MENU_BTN_L3 | MENU_BTN_R3,
    MENU_BTN_L1 | MENU_BTN_R3,
    MENU_BTN_R3 | MENU_BTN_SQUARE,
    MENU_BTN_L1 | MENU_BTN_SQUARE,
};

#define ACCENT_RAINBOW 8
#define ACCENT_CUSTOM  9
#define RAINBOW_TICKS  360 /* one trip round the colour wheel, about 6 s */
static const char *const k_accent_names[] = {
    "DayBreak", "Cyan", "Red", "Green", "Purple", "Gold", "Pink", "White", "Rainbow", "Custom",
};
static const uint8_t k_accent_rgb[][3] = {
    { 245, 133, 36 }, { 0, 171, 255 }, { 219, 31, 31 }, { 41, 199, 69 },
    { 140, 61, 230 }, { 255, 181, 0 }, { 255, 79, 171 }, { 219, 219, 219 },
};
static int s_rainbow_tick;

/* ---- Helpers ------------------------------------------------------------ */

static const char *result(bool ok, const char *done)
{
    snprintf(s_message, sizeof(s_message), "%s", ok ? done : "Load a single-player game first");
    return s_message;
}

static int s_solo_ticks;

static bool solo(void)
{
    return game_is_solo_ready() && s_solo_ticks >= SOLO_SETTLE_TICKS;
}

static bool slot_has_position(void)
{
    return solo() && s_saved_used[s_slot];
}

static bool accent_is_custom(void)
{
    return s_accent == ACCENT_CUSTOM;
}

static void time_parts(float hours, uint32_t *hour, uint32_t *minute)
{
    float minutes = hours * 60.0f;
    int total = (int)(minutes + (minutes >= 0.0f ? 0.5f : -0.5f));
    total = ((total % 1440) + 1440) % 1440;
    *hour = (uint32_t)(total / 60);
    *minute = (uint32_t)(total % 60);
}

/* ---- Player ------------------------------------------------------------- */

static const char *give_money(const MenuItem *item)
{
    (void)item;
    return result(game_add_money((uint32_t)s_money), "Money sent");
}

static const char *give_xp(const MenuItem *item)
{
    (void)item;
    return result(game_add_xp((uint32_t)s_xp), "XP sent");
}

static const char *give_skill_points(const MenuItem *item)
{
    (void)item;
    return result(game_add_skill_points((uint32_t)s_skill_points), "Skill points sent");
}

static const char *give_medkits(const MenuItem *item)
{
    (void)item;
    return result(game_give_medkits((uint32_t)s_medkits), "Medkits sent");
}

static const char *give_armor(const MenuItem *item)
{
    (void)item;
    return result(game_add_armor((int32_t)s_armor), "Armor sent");
}

static const char *level_report(int levels, const char *what)
{
    if (levels < 0)
        return result(false, "");
    if (levels == 0)
        snprintf(s_message, sizeof(s_message), "%s: already at the top level", what);
    else
        snprintf(s_message, sizeof(s_message), "%s: %d levels up. Save the game.", what, levels);
    return s_message;
}

static const char *max_money(const MenuItem *item)
{
    (void)item;
    return result(game_max_money() > 0, "Wallet filled to the max");
}

static const char *max_xp(const MenuItem *item)
{
    (void)item;
    return level_report(game_max_xp_level(), "XP");
}

static const char *max_karma(const MenuItem *item)
{
    (void)item;
    return level_report(game_max_karma(), "Karma");
}

static const char *max_everything(const MenuItem *item)
{
    (void)item;
    return level_report(game_max_everything(), "XP, karma and money");
}

static MenuItem k_rewards_items[] = {
    { .kind = ITEM_ACTION, .label = "Max Everything", .hold_to_confirm = true,
      .on_activate = max_everything, .available = solo,
      .help = "Top XP level, top karma level and a full wallet" },
    { .kind = ITEM_ACTION, .label = "Max Money", .on_activate = max_money, .available = solo,
      .help = "Fills the wallet to its limit right away. Bigger wallets: Unlock Craftables" },
    { .kind = ITEM_ACTION, .label = "Max Level (XP)", .hold_to_confirm = true,
      .on_activate = max_xp, .available = solo,
      .help = "Gives the XP for every level up to the last one, skill points included" },
    { .kind = ITEM_ACTION, .label = "Max Karma", .hold_to_confirm = true,
      .on_activate = max_karma, .available = solo,
      .help = "Karma up to the top karma level" },
    { .kind = ITEM_SLIDER, .label = "Money amount", .key = "rewards.money", .value = &s_money,
      .min = 100, .max = 100000, .step = 100, .value_default = 10000, .format = "$%.0f",
      .help = "Hold Left/Right to change faster. The wallet limit still applies." },
    { .kind = ITEM_ACTION, .label = "Give money", .on_activate = give_money, .available = solo },
    { .kind = ITEM_SLIDER, .label = "XP amount", .key = "rewards.xp", .value = &s_xp,
      .min = 100, .max = 50000, .step = 100, .value_default = 1000, .format = "%.0f XP" },
    { .kind = ITEM_ACTION, .label = "Give XP", .on_activate = give_xp, .available = solo },
    { .kind = ITEM_SLIDER, .label = "Skill points amount", .key = "rewards.skill_points",
      .value = &s_skill_points, .min = 1, .max = 50, .step = 1, .value_default = 5, .format = "%.0f" },
    { .kind = ITEM_ACTION, .label = "Give skill points", .on_activate = give_skill_points, .available = solo },
};
static Menu k_rewards = { "Rewards", k_rewards_items, COUNT_OF(k_rewards_items) };

static MenuItem k_supplies_items[] = {
    { .kind = ITEM_SLIDER, .label = "Medkits amount", .key = "supplies.medkits", .value = &s_medkits,
      .min = 1, .max = 10, .step = 1, .value_default = 3, .format = "%.0f" },
    { .kind = ITEM_ACTION, .label = "Give medkits", .on_activate = give_medkits, .available = solo },
    { .kind = ITEM_SLIDER, .label = "Armor amount", .key = "supplies.armor", .value = &s_armor,
      .min = 1, .max = 10, .step = 1, .value_default = 3, .format = "%.0f" },
    { .kind = ITEM_ACTION, .label = "Give armor", .on_activate = give_armor, .available = solo },
};
static Menu k_supplies = { "Supplies", k_supplies_items, COUNT_OF(k_supplies_items) };

static const char *max_weapon_slots(const MenuItem *item)
{
    (void)item;
    return result(game_set_weapon_slots(4), "Four weapon slots");
}

static MenuItem k_movement_items[] = {
    { .kind = ITEM_SLIDER, .label = "Player speed", .key = "movement.speed", .value = &s_player_speed,
      .min = 1.0f, .max = 5.0f, .step = 0.25f, .value_default = 1.0f, .format = "%.2fx",
      .help = "How fast you move on foot. Square resets." },
    { .kind = ITEM_LIST, .label = "Gravity", .key = "movement.gravity", .index = &s_gravity,
      .options = k_gravity_options, .option_count = COUNT_OF(k_gravity_options),
      .help = "Jump higher and fall slower. Only affects you." },
    { .kind = ITEM_TOGGLE, .label = "Fly", .key = "movement.fly", .toggle = &s_fly,
      .help = "Push the stick to fly the way you face. Cross rises, Circle sinks." },
    { .kind = ITEM_SLIDER, .label = "Fly speed", .key = "movement.fly_speed", .value = &s_fly_speed,
      .min = 5.0f, .max = 80.0f, .step = 1.0f, .value_default = 25.0f, .format = "%.0f m/s" },
    { .kind = ITEM_TOGGLE, .label = "No fall damage", .key = "movement.no_fall", .toggle = &s_no_fall_damage },
    { .kind = ITEM_TOGGLE, .label = "Immune to collisions", .key = "movement.collisions",
      .toggle = &s_collision_immune, .help = "The game's own collision immunity flag" },
};
static Menu k_movement = { "Movement", k_movement_items, COUNT_OF(k_movement_items) };

static MenuItem k_player_items[] = {
    { .kind = ITEM_LIST, .label = "God mode", .key = "player.god_mode", .index = &s_god_mode,
      .options = k_god_options, .option_count = COUNT_OF(k_god_options),
      .help = "Uses the game's own cheat levels. Off in co-op." },
    { .kind = ITEM_TOGGLE, .label = "Unlimited ammo", .key = "player.unlimited_ammo",
      .toggle = &s_unlimited_ammo },
    { .kind = ITEM_TOGGLE, .label = "Guns never jam", .key = "player.reliability",
      .toggle = &s_reliability },
    { .kind = ITEM_TOGGLE, .label = "Enemies ignore you", .key = "player.ignore",
      .toggle = &s_ignore_player, .help = "The game's own developer switch" },
    { .kind = ITEM_SUBMENU, .label = "Movement", .submenu = &k_movement,
      .help = "Speed, gravity and flying" },
    { .kind = ITEM_SUBMENU, .label = "Rewards", .submenu = &k_rewards,
      .help = "Money, XP and skill points. These are saved with your game." },
    { .kind = ITEM_SUBMENU, .label = "Supplies", .submenu = &k_supplies },
};
static Menu k_player = { "Player", k_player_items, COUNT_OF(k_player_items) };

/* ---- World -------------------------------------------------------------- */

static void apply_time(const MenuItem *item)
{
    (void)item;
    uint32_t hour, minute;
    time_parts(s_time, &hour, &minute);
    game_set_time_of_day(hour, minute, 0);
}

static void describe_time(const MenuItem *item, char *out, size_t size)
{
    (void)item;
    uint32_t hour, minute;
    time_parts(s_time, &hour, &minute);
    snprintf(out, size, "%02u:%02u", (unsigned)hour, (unsigned)minute);
}

static bool read_game_time(void)
{
    uint32_t hour, minute, second;
    if (!game_get_time_of_day(&hour, &minute, &second))
        return false;
    s_time = (float)hour + (float)minute / 60.0f;
    return true;
}

static const char *use_game_time(const MenuItem *item)
{
    (void)item;
    return result(read_game_time(), "Read the current time");
}

static const char *set_preset(float hours, const char *done)
{
    s_time = hours;
    uint32_t hour, minute;
    time_parts(s_time, &hour, &minute);
    return result(game_set_time_of_day(hour, minute, 0), done);
}

static const char *set_dawn(const MenuItem *item)     { (void)item; return set_preset(6.0f, "Dawn"); }
static const char *set_noon(const MenuItem *item)     { (void)item; return set_preset(12.0f, "Noon"); }
static const char *set_dusk(const MenuItem *item)     { (void)item; return set_preset(18.5f, "Dusk"); }
static const char *set_midnight(const MenuItem *item) { (void)item; return set_preset(0.0f, "Midnight"); }

static MenuItem k_world_items[] = {
    { .kind = ITEM_SLIDER, .label = "Game speed", .key = "world.speed", .value = &s_speed,
      .min = 0.1f, .max = 3.0f, .step = 0.05f, .value_default = 1.0f, .format = "%.2fx",
      .help = "Square resets to 1x. Returns to 1x outside single-player." },
    { .kind = ITEM_SLIDER, .label = "Time of day", .value = &s_time, .min = 0.0f, .max = 23.75f,
      .step = 0.25f, .value_default = 12.0f, .on_change = apply_time, .describe = describe_time,
      .available = solo, .help = "Changes the clock right away" },
    { .kind = ITEM_TOGGLE, .label = "Freeze time", .key = "world.freeze_time", .toggle = &s_freeze_time,
      .help = "Holds the clock at the time above" },
    { .kind = ITEM_ACTION, .label = "Use current game time", .on_activate = use_game_time, .available = solo },
    { .kind = ITEM_ACTION, .label = "Dawn (06:00)", .on_activate = set_dawn, .available = solo },
    { .kind = ITEM_ACTION, .label = "Noon (12:00)", .on_activate = set_noon, .available = solo },
    { .kind = ITEM_ACTION, .label = "Dusk (18:30)", .on_activate = set_dusk, .available = solo },
    { .kind = ITEM_ACTION, .label = "Midnight (00:00)", .on_activate = set_midnight, .available = solo },
};
static Menu k_world = { "World", k_world_items, COUNT_OF(k_world_items) };

/* ---- Teleport ----------------------------------------------------------- */

static void describe_position(const MenuItem *item, char *out, size_t size)
{
    (void)item;
    float p[3];
    if (game_get_position(p))
        snprintf(out, size, "%.0f, %.0f, %.0f", (double)p[0], (double)p[1], (double)p[2]);
    else
        snprintf(out, size, "-");
}

static void describe_slot(const MenuItem *item, char *out, size_t size)
{
    (void)item;
    if (s_saved_used[s_slot])
        snprintf(out, size, "%s (%.0f, %.0f, %.0f)", k_slots[s_slot],
                 (double)s_saved[s_slot][0], (double)s_saved[s_slot][1], (double)s_saved[s_slot][2]);
    else
        snprintf(out, size, "%s (empty)", k_slots[s_slot]);
}

static const char *save_position(const MenuItem *item)
{
    (void)item;
    float p[3];
    if (!game_get_position(p))
        return result(false, "");
    memcpy(s_saved[s_slot], p, sizeof(p));
    s_saved_used[s_slot] = true;
    snprintf(s_message, sizeof(s_message), "Saved to %s", k_slots[s_slot]);
    return s_message;
}

static const char *load_position(const MenuItem *item)
{
    (void)item;
    return result(game_set_position(s_saved[s_slot]), "Teleported");
}

static const char *lift(const MenuItem *item)
{
    (void)item;
    float p[3];
    if (!game_get_position(p))
        return result(false, "");
    p[2] += s_lift;
    return result(game_set_position(p), "Moved");
}

static MenuItem k_teleport_items[] = {
    { .kind = ITEM_INFO, .label = "Position", .describe = describe_position },
    { .kind = ITEM_LIST, .label = "Slot", .index = &s_slot, .options = k_slots,
      .option_count = TELEPORT_SLOTS, .describe = describe_slot,
      .help = "Slots last until the game closes" },
    { .kind = ITEM_ACTION, .label = "Save position to slot", .on_activate = save_position, .available = solo },
    { .kind = ITEM_ACTION, .label = "Teleport to slot", .on_activate = load_position,
      .available = slot_has_position },
    { .kind = ITEM_SLIDER, .label = "Height change", .key = "teleport.lift", .value = &s_lift,
      .min = -100.0f, .max = 500.0f, .step = 5.0f, .value_default = 25.0f, .format = "%+.0f m" },
    { .kind = ITEM_ACTION, .label = "Move up or down", .on_activate = lift, .available = solo,
      .help = "Moves you by the height change above" },
};
static Menu k_teleport = { "Teleport", k_teleport_items, COUNT_OF(k_teleport_items) };

/* ---- Unlocks ------------------------------------------------------------ */

static const char *unlock_safe_houses(const MenuItem *item)
{
    (void)item;
    return result(game_unlock_all_safe_houses(), "Safe houses unlocked");
}


/* The one-shot unlocks buy through the game itself, so they are saved with the game. */
static const char *unlock_report(int count, const char *what)
{
    if (count < 0)
        return result(false, "");
    if (count == 0)
        snprintf(s_message, sizeof(s_message), "%s: already had everything", what);
    else
        snprintf(s_message, sizeof(s_message), "%s: %d unlocked. Save the game.", what, count);
    return s_message;
}

static const char *unlock_skills(const MenuItem *item)
{
    (void)item;
    s_skill_lock_off = true; /* the tree reads as open too */
    return unlock_report(game_unlock_all_skills_now(), "Skills");
}

static const char *unlock_weapons(const MenuItem *item)
{
    (void)item;
    return unlock_report(game_purchase_all_weapons(), "Weapons");
}

static const char *buy_maps(const MenuItem *item)
{
    (void)item;
    return unlock_report(game_buy_all_maps(), "Maps");
}

static const char *buy_items(const MenuItem *item)
{
    (void)item;
    return unlock_report(game_buy_all_items(), "Items");
}

static const char *unlock_craftables(const MenuItem *item)
{
    (void)item;
    return unlock_report(game_max_all_upgrades(), "Upgrades");
}

static const char *unlock_everything(const MenuItem *item)
{
    (void)item;
    s_skill_lock_off = true;
    game_set_weapon_slots(4);
    return unlock_report(game_unlock_everything(), "Everything");
}

static MenuItem k_unlocks_items[] = {
    { .kind = ITEM_INFO, .label = "These change your save. Back it up first." },
    { .kind = ITEM_ACTION, .label = "Unlock Everything", .hold_to_confirm = true,
      .on_activate = unlock_everything, .available = solo,
      .help = "Skills, weapons, maps, items, upgrades and safe houses in one go" },
    { .kind = ITEM_ACTION, .label = "Unlock Skills", .hold_to_confirm = true,
      .on_activate = unlock_skills, .available = solo,
      .help = "Learns every skill for free" },
    { .kind = ITEM_ACTION, .label = "Unlock & Purchase Weapons", .hold_to_confirm = true,
      .on_activate = unlock_weapons, .available = solo,
      .help = "Buys every weapon, attachment and paint; other shop items stay buyable" },
    { .kind = ITEM_ACTION, .label = "Buy All Maps", .hold_to_confirm = true,
      .on_activate = buy_maps, .available = solo,
      .help = "Buys every map in the shop for free, so the map is revealed" },
    { .kind = ITEM_ACTION, .label = "Buy All Items", .hold_to_confirm = true,
      .on_activate = buy_items, .available = solo,
      .help = "Every other one-time shop item. Leaves syringes and ammo alone" },
    { .kind = ITEM_ACTION, .label = "Unlock Craftables", .hold_to_confirm = true,
      .on_activate = unlock_craftables, .available = solo,
      .help = "Every pouch, holster and wallet at its top level" },
    { .kind = ITEM_ACTION, .label = "Unlock all safe houses", .hold_to_confirm = true,
      .on_activate = unlock_safe_houses, .available = solo },
    { .kind = ITEM_ACTION, .label = "Four weapon slots", .hold_to_confirm = true,
      .on_activate = max_weapon_slots, .available = solo,
      .help = "Opens every weapon holster without crafting it" },
    { .kind = ITEM_TOGGLE, .label = "Free crafting",
      .toggle = &s_free_crafting, .available = solo,
      .help = "Craft any pouch, holster or syringe with no skins or plants" },
};
static Menu k_unlocks = { "Unlocks", k_unlocks_items, COUNT_OF(k_unlocks_items) };

/* ---- Settings ----------------------------------------------------------- */

static void apply_combo(const MenuItem *item)
{
    (void)item;
    if (s_state && s_combo >= 0 && s_combo < COUNT_OF(k_combo_masks))
        s_state->open_combo = k_combo_masks[s_combo];
}

static void apply_rows(const MenuItem *item)
{
    (void)item;
    if (s_state)
        menu_set_visible_rows(s_state, (int)s_rows);
}

/* Loads from the first settings file that exists; that file is then the one saved to. */
static int load_settings(void)
{
    for (int i = 0; i < s_config_path_count; i++) {
        int count = config_load(features_root(), s_config_paths[i]);
        if (count >= 0) {
            snprintf(s_config_path, sizeof(s_config_path), "%s", s_config_paths[i]);
            return count;
        }
    }
    return -1;
}

/* Saves to the file in use, or else the first place that can be written. */
static int save_settings(void)
{
    if (s_config_path[0]) {
        int count = config_save(features_root(), s_config_path);
        if (count >= 0)
            return count;
    }
    for (int i = 0; i < s_config_path_count; i++) {
        int count = config_save(features_root(), s_config_paths[i]);
        if (count >= 0) {
            snprintf(s_config_path, sizeof(s_config_path), "%s", s_config_paths[i]);
            return count;
        }
    }
    s_config_path[0] = '\0';
    return -1;
}

static void autosave(void)
{
    s_autosave_ticks = 0;
    bool ok = save_settings() >= 0;
    if (!ok && !s_save_failed)
        snprintf(s_notice, sizeof(s_notice), "FC4 Menu: could not save settings");
    s_save_failed = !ok;
}

static const char *reset_all(const MenuItem *item)
{
    (void)item;
    menu_reset_defaults(features_root());
    if (s_state)
        s_state->dirty = true;
    return "Everything reset to defaults";
}

static MenuItem k_theme_items[] = {
    { .kind = ITEM_LIST, .label = "Accent color", .key = "theme.accent", .index = &s_accent,
      .options = k_accent_names, .option_count = COUNT_OF(k_accent_names) },
    { .kind = ITEM_SLIDER, .label = "Custom red", .key = "theme.red", .value = &s_custom_r,
      .min = 0, .max = 255, .step = 5, .value_default = 255, .format = "%.0f", .available = accent_is_custom },
    { .kind = ITEM_SLIDER, .label = "Custom green", .key = "theme.green", .value = &s_custom_g,
      .min = 0, .max = 255, .step = 5, .value_default = 255, .format = "%.0f", .available = accent_is_custom },
    { .kind = ITEM_SLIDER, .label = "Custom blue", .key = "theme.blue", .value = &s_custom_b,
      .min = 0, .max = 255, .step = 5, .value_default = 255, .format = "%.0f", .available = accent_is_custom },
    { .kind = ITEM_SLIDER, .label = "Panel opacity", .key = "theme.opacity", .value = &s_opacity,
      .min = 20, .max = 100, .step = 5, .value_default = 85, .format = "%.0f%%" },
    { .kind = ITEM_SLIDER, .label = "Position X", .key = "theme.x", .value = &s_pos_x,
      .min = 0, .max = 100, .step = 1, .value_default = 66, .format = "%.0f%%" },
    { .kind = ITEM_SLIDER, .label = "Position Y", .key = "theme.y", .value = &s_pos_y,
      .min = 0, .max = 100, .step = 1, .value_default = 10, .format = "%.0f%%" },
    { .kind = ITEM_SLIDER, .label = "Scale", .key = "theme.scale", .value = &s_scale,
      .min = 50, .max = 150, .step = 5, .value_default = 100, .format = "%.0f%%" },
};
static Menu k_theme = { "Appearance", k_theme_items, COUNT_OF(k_theme_items) };

static MenuItem k_controls_items[] = {
    { .kind = ITEM_LIST, .label = "Open with", .key = "controls.open_with", .index = &s_combo,
      .options = k_combo_names, .option_count = COUNT_OF(k_combo_names), .on_change = apply_combo },
    { .kind = ITEM_TOGGLE, .label = "Hold player still while open", .key = "controls.block_sticks",
      .toggle = &s_block_sticks, .help = "Stops the sticks reaching the game while the menu is open" },
    { .kind = ITEM_SLIDER, .label = "Visible rows", .key = "controls.rows", .value = &s_rows,
      .min = 5, .max = 12, .step = 1, .value_default = 8, .format = "%.0f", .on_change = apply_rows },
};
static Menu k_controls = { "Controls", k_controls_items, COUNT_OF(k_controls_items) };

static const char *const k_renderer_names[] = { "Game + notifications", "Game only", "Notifications only" };

static const char *const k_coords_names[] = { "1920 x 1080", "1280 x 720", "0 to 1", "Twips" };
static const char *const k_layer_names[HUD_LAYERS] = { "1", "2", "3", "4", "5", "6", "7", "8" };

static void describe_draw_status(const MenuItem *item, char *out, size_t size)
{
    (void)item;
    snprintf(out, size, "%s", s_draw_status);
}

void features_set_draw_status(const char *status)
{
    snprintf(s_draw_status, sizeof(s_draw_status), "%s", status ? status : "");
    if (s_state)
        s_state->revision++;
}

static MenuItem k_display_items[] = {
    { .kind = ITEM_INFO, .label = "In-game drawing", .describe = describe_draw_status },
    { .kind = ITEM_LIST, .label = "Draw with", .key = "display.draw_with", .index = &s_renderer,
      .options = k_renderer_names, .option_count = COUNT_OF(k_renderer_names),
      .index_default = RENDER_GAME,
      .help = "Notifications only if the panel never shows" },
    { .kind = ITEM_LIST, .label = "HUD layer", .key = "display.layer", .index = &s_layer,
      .options = k_layer_names, .option_count = COUNT_OF(k_layer_names),
      .help = "Touchpad also steps through the layers" },
    { .kind = ITEM_LIST, .label = "Coordinates", .key = "display.coords", .index = &s_coords,
      .options = k_coords_names, .option_count = COUNT_OF(k_coords_names),
      .help = "Pick the one that puts the menu where it should be" },
    { .kind = ITEM_TOGGLE, .label = "Panel background", .key = "display.backgrounds",
      .toggle = &s_backgrounds, .toggle_default = true },
    { .kind = ITEM_SLIDER, .label = "Text size", .key = "display.text_size", .value = &s_text_size,
      .min = 70, .max = 150, .step = 5, .value_default = 100, .format = "%.0f%%",
      .help = "Size of the menu's text" },
    { .kind = ITEM_SLIDER, .label = "Row height", .key = "display.row_h", .value = &s_row_height,
      .min = 20, .max = 56, .step = 1, .value_default = 36, .format = "%.0f px" },
    { .kind = ITEM_SLIDER, .label = "Text offset", .key = "display.text_offset", .value = &s_text_offset,
      .min = -20, .max = 20, .step = 1, .value_default = 0, .format = "%+.0f px",
      .help = "Moves text up or down inside each row" },
};
static Menu k_display = { "Display", k_display_items, COUNT_OF(k_display_items) };

static MenuItem k_settings_items[] = {
    { .kind = ITEM_SUBMENU, .label = "Appearance", .submenu = &k_theme },
    { .kind = ITEM_SUBMENU, .label = "Display", .submenu = &k_display },
    { .kind = ITEM_SUBMENU, .label = "Controls", .submenu = &k_controls },
    { .kind = ITEM_ACTION, .label = "Reset everything", .hold_to_confirm = true, .on_activate = reset_all },
};
static Menu k_settings = { "Settings", k_settings_items, COUNT_OF(k_settings_items) };

/* ---- About and root ----------------------------------------------------- */

static void describe_session(const MenuItem *item, char *out, size_t size)
{
    (void)item;
    snprintf(out, size, "%s", solo() ? "Single-player" : "Not in a solo game");
}

static MenuItem k_about_items[] = {
    { .kind = ITEM_INFO, .label = "FC4 Menu 1.1.0" },
    { .kind = ITEM_INFO, .label = "Game build: 1.08 (checked at start)" },
    { .kind = ITEM_INFO, .label = "Session", .describe = describe_session },
    { .kind = ITEM_INFO, .label = "Circle: back   Triangle: main menu" },
    { .kind = ITEM_INFO, .label = "Square: reset item   L2/R2: page" },
};
static Menu k_about = { "About", k_about_items, COUNT_OF(k_about_items) };

static MenuItem k_root_items[] = {
    { .kind = ITEM_SUBMENU, .label = "Player", .submenu = &k_player },
    { .kind = ITEM_SUBMENU, .label = "World", .submenu = &k_world },
    { .kind = ITEM_SUBMENU, .label = "Teleport", .submenu = &k_teleport },
    { .kind = ITEM_SUBMENU, .label = "Unlocks", .submenu = &k_unlocks },
    { .kind = ITEM_SUBMENU, .label = "Settings", .submenu = &k_settings },
    { .kind = ITEM_SUBMENU, .label = "About", .submenu = &k_about },
};
static Menu k_root = { "FC4 Menu", k_root_items, COUNT_OF(k_root_items) };

Menu *features_root(void)
{
    return &k_root;
}

/* ---- Lifetime ----------------------------------------------------------- */

const char *features_next_layer(MenuState *state, int layers)
{
    static char message[64];
    if (layers < 1)
        layers = 1;
    if (layers > HUD_LAYERS)
        layers = HUD_LAYERS;
    s_layer = (s_layer + 1) % layers;
    state->revision++;
    state->dirty = true;
    snprintf(message, sizeof(message), "FC4 Menu: HUD layer %d of %d", s_layer + 1, layers);
    return message;
}

void features_init(MenuState *state, const char *config_path)
{
    s_state = state;
    s_skill_lock_off = false;
    s_all_weapons = false;
    s_free_crafting = false;
    s_solo_ticks = 0;
    s_config_path[0] = '\0';
    s_config_path_count = 0;
    s_notice[0] = '\0';
    s_save_failed = false;
    /* config_path may list several files separated by ';', tried in order. */
    for (const char *p = config_path; p && *p && s_config_path_count < MAX_CONFIG_PATHS;) {
        const char *end = strchr(p, ';');
        size_t length = end ? (size_t)(end - p) : strlen(p);
        if (length > 0 && length < sizeof(s_config_paths[0])) {
            memcpy(s_config_paths[s_config_path_count], p, length);
            s_config_paths[s_config_path_count++][length] = '\0';
        }
        p += length + (end ? 1 : 0);
    }

    menu_init(state, &k_root, k_combo_masks[0], (int)s_rows);
    if (s_config_path_count > 0) {
        int count = load_settings();
        if (count >= 0) {
            snprintf(s_notice, sizeof(s_notice), "Settings loaded (%d)", count);
        } else {
            /* Nothing is written at startup; the file is made on the first save. */
            snprintf(s_notice, sizeof(s_notice), "No saved settings");
        }
    }

    apply_combo(NULL);
    apply_rows(NULL);
    state->dirty = false;
}

/* Speed and flying work on the position directly. The game gives no camera
 * direction, so the direction comes from the step the game itself just moved the
 * player: that step is stretched on foot, and replaced by a fly-speed step in the
 * air. Steps longer than a sprint (vehicles, teleports, respawns) are left alone. */
static void apply_movement(bool in_solo)
{
    float p[3];
    bool active = in_solo && (s_fly || s_player_speed > 1.001f);
    if (!active || !game_get_position(p)) {
        s_have_last = false;
        return;
    }

    float step[3] = { 0.0f, 0.0f, 0.0f };
    if (s_have_last) {
        float dx = p[0] - s_last[0], dy = p[1] - s_last[1];
        float length = sqrtf(dx * dx + dy * dy);
        if (length > MOVE_MIN_STEP && length < MOVE_MAX_STEP) {
            if (s_fly) {
                float push = s_stick > STICK_DEADZONE ? s_fly_speed / 60.0f * s_stick : 0.0f;
                if (push > length) {
                    step[0] = dx / length * (push - length);
                    step[1] = dy / length * (push - length);
                }
            } else {
                /* Climbs are stretched too (a little extra), or the longer step
                 * lands inside the slope or the next stair. Descents are left to
                 * the game, so the push never goes into the ground. */
                float dz = p[2] - s_last[2];
                step[0] = dx * (s_player_speed - 1.0f);
                step[1] = dy * (s_player_speed - 1.0f);
                if (dz > 0.0f)
                    step[2] = dz * s_player_speed;
            }
        }
    }

    bool menu_closed = s_state && !s_state->open;
    if (s_fly && menu_closed) {
        int climb = ((s_pad & MENU_BTN_CROSS) ? 1 : 0) - ((s_pad & MENU_BTN_CIRCLE) ? 1 : 0);
        step[2] = (float)climb * s_fly_speed / 60.0f;
    }

    if (step[0] != 0.0f || step[1] != 0.0f || step[2] != 0.0f) {
        p[0] += step[0];
        p[1] += step[1];
        p[2] += step[2];
        game_set_position(p);
    }
    memcpy(s_last, p, sizeof(p));
    s_have_last = true;
}

/* Writes a switch when it changes, and again every second while it is on. */
static void apply_cheat(bool (*set)(bool), bool on, bool reapply, bool in_solo, bool *applied)
{
    if ((on && (reapply || !*applied)) || (!on && *applied)) {
        if (set(on) || !in_solo)
            *applied = on;
    }
}

static void apply_persistent(void)
{
    if (!game_is_solo_ready())
        s_solo_ticks = 0;
    else if (s_solo_ticks < SOLO_SETTLE_TICKS)
        s_solo_ticks++;
    bool in_solo = solo();

    int god = in_solo ? s_god_mode : 0;
    if (god || s_god_applied) {
        if (game_set_god_mode((uint32_t)god))
            s_god_applied = god != 0;
    }

    bool ammo = in_solo && s_unlimited_ammo;
    if (ammo || s_ammo_applied) {
        if (game_set_unlimited_ammo(ammo))
            s_ammo_applied = ammo;
    }

    float speed = in_solo ? s_speed : 1.0f;
    float difference = speed - 1.0f;
    bool normal = difference < 0.001f && difference > -0.001f;
    if (!normal || s_speed_applied) {
        if (game_set_time_scale(speed))
            s_speed_applied = !normal;
    }

    /* The game resets these on deaths, cutscenes and loads, so they are written again
     * every second while they are on. */
    bool reapply = ++s_reapply_ticks >= REAPPLY_TICKS;
    if (reapply)
        s_reapply_ticks = 0;

    int gravity = in_solo ? (s_fly ? COUNT_OF(k_gravity_values) - 1 : s_gravity) : 0;
    if (gravity < 0 || gravity >= COUNT_OF(k_gravity_values))
        gravity = 0;
    if (gravity != s_gravity_applied || (gravity && reapply)) {
        if (game_set_gravity(-k_gravity_values[gravity]) || !in_solo)
            s_gravity_applied = gravity;
    }

    bool no_fall = in_solo && (s_no_fall_damage || s_fly);
    if ((no_fall && (reapply || !s_fall_applied)) || (!no_fall && s_fall_applied)) {
        if (game_set_fall_damage(!no_fall) || !in_solo)
            s_fall_applied = no_fall;
    }

    bool immune = in_solo && s_collision_immune;
    if ((immune && (reapply || !s_collision_applied)) || (!immune && s_collision_applied)) {
        if (game_set_collision_immunity(immune) || !in_solo)
            s_collision_applied = immune;
    }

    bool skill_lock_off = in_solo && s_skill_lock_off;
    if ((skill_lock_off && (reapply || !s_skill_lock_applied)) || (!skill_lock_off && s_skill_lock_applied)) {
        if (game_set_ignore_skill_lock(skill_lock_off) || !in_solo)
            s_skill_lock_applied = skill_lock_off;
    }

    /* Code patches: put in or taken out on a change, and checked again every second
     * while on (only bytes that differ are written). */
    bool skills = in_solo && s_skill_lock_off;
    if (skills != s_skills_patched || (skills && reapply)) {
        if (game_set_unlock_all_skills(skills))
            s_skills_patched = skills;
    }

    bool crafting = in_solo && s_free_crafting;
    if (crafting != s_crafting_patched || (crafting && reapply)) {
        if (game_set_free_crafting(crafting))
            s_crafting_patched = crafting;
    }

    apply_cheat(game_set_all_weapons, in_solo && s_all_weapons, reapply, in_solo, &s_weapons_applied);
    apply_cheat(game_set_unlimited_reliability, in_solo && s_reliability, reapply, in_solo, &s_reliability_applied);
    apply_cheat(game_set_ignore_player, in_solo && s_ignore_player, reapply, in_solo, &s_ignore_applied);

    apply_movement(in_solo);

    if (in_solo && s_freeze_time) {
        if (++s_freeze_ticks >= FREEZE_INTERVAL_TICKS) {
            s_freeze_ticks = 0;
            apply_time(NULL);
        }
    } else {
        s_freeze_ticks = 0;
    }
}

void features_input(uint32_t buttons, float stick_x, float stick_y)
{
    s_pad = buttons;
    s_stick = stick_x * stick_x + stick_y * stick_y > 0.0f
        ? sqrtf(stick_x * stick_x + stick_y * stick_y) : 0.0f;
    if (s_stick > 1.0f)
        s_stick = 1.0f;
}

void features_tick(MenuState *state)
{
    s_rainbow_tick = (s_rainbow_tick + 1) % RAINBOW_TICKS;
    /* Show the real clock each time the menu opens, unless the user froze it. */
    if (state->open && !s_was_open && !s_freeze_time)
        read_game_time();
    bool just_closed = s_was_open && !state->open;
    s_was_open = state->open;

    apply_persistent();

    if (menu_take_dirty(state) && s_autosave && s_config_path_count > 0)
        s_autosave_ticks = AUTOSAVE_DELAY_TICKS;
    /* Save shortly after a change, and at once when the menu closes. */
    if (s_autosave_ticks > 0 && (just_closed || --s_autosave_ticks == 0))
        autosave();
}

const char *features_take_notice(void)
{
    if (!s_notice[0])
        return NULL;
    static char taken[MENU_TEXT];
    snprintf(taken, sizeof(taken), "%s", s_notice);
    s_notice[0] = '\0';
    return taken;
}

bool features_block_sticks(void)
{
    return s_block_sticks;
}

void features_theme(MenuTheme *theme)
{
    if (s_accent == ACCENT_RAINBOW) {
        /* Hue wheel: six segments, each ramping one channel. */
        int segment = s_rainbow_tick * 6 / RAINBOW_TICKS;
        int ramp = (s_rainbow_tick * 6 % RAINBOW_TICKS) * 255 / RAINBOW_TICKS;
        uint8_t up = (uint8_t)ramp, down = (uint8_t)(255 - ramp);
        static const uint8_t k_full = 255, k_none = 0;
        uint8_t rgb[6][3] = {
            { k_full, up, k_none }, { down, k_full, k_none }, { k_none, k_full, up },
            { k_none, down, k_full }, { up, k_none, k_full }, { k_full, k_none, down },
        };
        theme->accent_r = rgb[segment % 6][0];
        theme->accent_g = rgb[segment % 6][1];
        theme->accent_b = rgb[segment % 6][2];
    } else if (s_accent >= 0 && s_accent < ACCENT_RAINBOW) {
        theme->accent_r = k_accent_rgb[s_accent][0];
        theme->accent_g = k_accent_rgb[s_accent][1];
        theme->accent_b = k_accent_rgb[s_accent][2];
    } else {
        theme->accent_r = (uint8_t)s_custom_r;
        theme->accent_g = (uint8_t)s_custom_g;
        theme->accent_b = (uint8_t)s_custom_b;
    }
    theme->panel_opacity = s_opacity / 100.0f;
    theme->x = s_pos_x / 100.0f;
    theme->y = s_pos_y / 100.0f;
    theme->scale = s_scale / 100.0f;

    theme->renderer = s_renderer;
    theme->coords = s_coords;
    theme->layer = s_layer;
    theme->backgrounds = s_backgrounds;
    theme->text_scale = s_text_size / 100.0f;
    theme->row_height = s_row_height;
    theme->text_offset_y = s_text_offset;
}
