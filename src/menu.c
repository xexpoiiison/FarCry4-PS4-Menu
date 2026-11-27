/* Controller-driven menu shown through system notifications. */
#include "menu.h"
#include "game.h"

#include <stdarg.h>
#include <stdbool.h>
#include <stdio.h>
#include <string.h>

#include <orbis/libkernel.h>
#include <orbis/_types/pad.h>

#define OPEN_COMBO (ORBIS_PAD_BUTTON_L1 | ORBIS_PAD_BUTTON_R1 | ORBIS_PAD_BUTTON_UP)

typedef enum {
    ITEM_GOD_MODE,
    ITEM_AMMO,
    ITEM_TIME_SCALE,
    ITEM_MONEY,
    ITEM_XP,
    ITEM_SKILL_POINTS,
    ITEM_COUNT
} Item;

static const char *const k_names[ITEM_COUNT] = {
    "God mode", "Unlimited ammo", "Game speed",
    "Add money", "Add XP", "Add skill points",
};

static const float k_speeds[] = { 0.25f, 0.5f, 1.0f, 1.5f, 2.0f };
static const uint32_t k_money[] = { 1000, 10000, 100000 };
static const uint32_t k_xp[] = { 500, 2500, 10000 };
static const uint32_t k_points[] = { 1, 5, 10 };

#define COUNT_OF(a) ((int)(sizeof(a) / sizeof((a)[0])))
#define NORMAL_SPEED 2

static bool g_open;
static int g_cursor;
static uint32_t g_previous;

/* Selected option for each item. */
static int g_value[ITEM_COUNT] = { [ITEM_TIME_SCALE] = NORMAL_SPEED };

/* What has actually been written to the game, so it can be undone once. */
static bool g_god_applied;
static bool g_ammo_applied;
static bool g_speed_applied;

void menu_notify(const char *format, ...)
{
    OrbisNotificationRequest request;
    memset(&request, 0, sizeof(request));
    request.type = NotificationRequest;
    request.targetId = -1;

    va_list args;
    va_start(args, format);
    vsnprintf(request.message, sizeof(request.message), format, args);
    va_end(args);

    sceKernelSendNotificationRequest(0, &request, sizeof(request), 0);
}

static int option_count(Item item)
{
    switch (item) {
    case ITEM_GOD_MODE:     return 3;
    case ITEM_AMMO:         return 2;
    case ITEM_TIME_SCALE:   return COUNT_OF(k_speeds);
    case ITEM_MONEY:        return COUNT_OF(k_money);
    case ITEM_XP:           return COUNT_OF(k_xp);
    case ITEM_SKILL_POINTS: return COUNT_OF(k_points);
    default:                return 1;
    }
}

static void describe(Item item, char *out, size_t size)
{
    int v = g_value[item];

    switch (item) {
    case ITEM_GOD_MODE:
        if (v == 0) snprintf(out, size, "Off");
        else        snprintf(out, size, "Level %d", v);
        break;
    case ITEM_AMMO:         snprintf(out, size, "%s", v ? "On" : "Off"); break;
    case ITEM_TIME_SCALE:   snprintf(out, size, "%.2fx", k_speeds[v]); break;
    case ITEM_MONEY:        snprintf(out, size, "%u  (X to give)", k_money[v]); break;
    case ITEM_XP:           snprintf(out, size, "%u  (X to give)", k_xp[v]); break;
    case ITEM_SKILL_POINTS: snprintf(out, size, "%u  (X to give)", k_points[v]); break;
    default:                out[0] = '\0'; break;
    }
}

static void show_current(void)
{
    char value[48];
    describe((Item)g_cursor, value, sizeof(value));
    menu_notify("FC4 Menu %d/%d\n%s: %s", g_cursor + 1, ITEM_COUNT, k_names[g_cursor], value);
}

static void apply_persistent(void)
{
    bool solo = game_is_solo_ready();

    int god = solo ? g_value[ITEM_GOD_MODE] : 0;
    if (god || g_god_applied) {
        if (game_set_god_mode((uint32_t)god))
            g_god_applied = god != 0;
    }

    bool ammo = solo && g_value[ITEM_AMMO];
    if (ammo || g_ammo_applied) {
        if (game_set_unlimited_ammo(ammo))
            g_ammo_applied = ammo;
    }

    int speed = solo ? g_value[ITEM_TIME_SCALE] : NORMAL_SPEED;
    if (speed != NORMAL_SPEED || g_speed_applied) {
        if (game_set_time_scale(k_speeds[speed]))
            g_speed_applied = speed != NORMAL_SPEED;
    }
}

static void activate(void)
{
    Item item = (Item)g_cursor;
    int v = g_value[item];
    bool ok;

    switch (item) {
    case ITEM_MONEY:        ok = game_add_money(k_money[v]); break;
    case ITEM_XP:           ok = game_add_xp(k_xp[v]); break;
    case ITEM_SKILL_POINTS: ok = game_add_skill_points(k_points[v]); break;
    default:
        g_value[item] = (v + 1) % option_count(item);
        show_current();
        return;
    }

    menu_notify("%s: %s", k_names[item], ok ? "sent" : "failed (load a solo game)");
}

static void change_option(int step)
{
    Item item = (Item)g_cursor;
    int count = option_count(item);
    g_value[item] = (g_value[item] + step + count) % count;
    show_current();
}

int menu_update(uint32_t buttons)
{
    uint32_t pressed = buttons & ~g_previous;
    g_previous = buttons;

    if ((buttons & OPEN_COMBO) == OPEN_COMBO && (pressed & OPEN_COMBO)) {
        if (!g_open && !game_is_solo_ready()) {
            menu_notify("FC4 Menu: load a single-player game first");
            return 1;
        }
        g_open = !g_open;
        if (g_open)
            show_current();
        else
            menu_notify("FC4 Menu closed");
        apply_persistent();
        return 1;
    }

    if (g_open) {
        if (pressed & ORBIS_PAD_BUTTON_UP) {
            g_cursor = (g_cursor + ITEM_COUNT - 1) % ITEM_COUNT;
            show_current();
        } else if (pressed & ORBIS_PAD_BUTTON_DOWN) {
            g_cursor = (g_cursor + 1) % ITEM_COUNT;
            show_current();
        } else if (pressed & ORBIS_PAD_BUTTON_LEFT) {
            change_option(-1);
        } else if (pressed & ORBIS_PAD_BUTTON_RIGHT) {
            change_option(1);
        } else if (pressed & ORBIS_PAD_BUTTON_CROSS) {
            activate();
        } else if (pressed & ORBIS_PAD_BUTTON_CIRCLE) {
            g_open = false;
            menu_notify("FC4 Menu closed");
        }
    }

    apply_persistent();
    return g_open;
}
