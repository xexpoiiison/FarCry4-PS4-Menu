/* Host tests for the menu engine, the menu tree, config files and text output. */
#include "../src/fc4_features.h"
#include "../src/menu/config.h"
#include "../src/menu/menu.h"
#include "../src/render/render_text.h"
#include "game_fake.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static int g_failures;
static int g_checks;

#define CHECK(cond) do { \
    g_checks++; \
    if (!(cond)) { \
        g_failures++; \
        fprintf(stderr, "%s:%d: CHECK failed: %s\n", __FILE__, __LINE__, #cond); \
    } \
} while (0)

#define OPEN (MENU_BTN_L1 | MENU_BTN_R1 | MENU_BTN_UP)

static MenuState g_state;

static void frame(uint32_t buttons)
{
    menu_update(&g_state, buttons);
    features_tick(&g_state);
}

static void press(uint32_t buttons)
{
    frame(buttons);
    frame(0);
}

static void hold(uint32_t buttons, int frames)
{
    for (int i = 0; i < frames; i++)
        frame(buttons);
}

static const MenuItem *selected(void)
{
    const MenuLevel *level = &g_state.stack[g_state.depth - 1];
    return &level->menu->items[level->cursor];
}

static void value_of_selected(char *out, size_t size)
{
    menu_format_value(selected(), out, size);
}

static void start(void)
{
    fake_reset();
    menu_reset_defaults(features_root());
    features_init(&g_state, NULL);
    press(OPEN);
    CHECK(g_state.open);
}

static void test_open_and_suppression(void)
{
    fake_reset();
    menu_reset_defaults(features_root());
    features_init(&g_state, NULL);

    frame(MENU_BTN_L1 | MENU_BTN_R1);
    CHECK(!g_state.open);
    hold(OPEN, 40); /* opens, then the held Up must not scroll */
    CHECK(g_state.open);
    CHECK(g_state.stack[0].cursor == 0);
    frame(0);
    press(MENU_BTN_DOWN);
    CHECK(g_state.stack[0].cursor == 1);

    press(OPEN);
    CHECK(!g_state.open);
    /* Closed: input passes through and does nothing. */
    CHECK(!menu_update(&g_state, MENU_BTN_CROSS));
    frame(0);
}

static void test_navigation(void)
{
    start();
    press(MENU_BTN_UP);
    CHECK(g_state.stack[0].cursor == 5); /* wraps to About */
    press(MENU_BTN_DOWN);
    CHECK(g_state.stack[0].cursor == 0);

    press(MENU_BTN_CROSS); /* Player */
    CHECK(g_state.depth == 2);

    MenuView view;
    menu_build_view(&g_state, &view);
    CHECK(strcmp(view.path, "FC4 Menu > Player") == 0);
    CHECK(view.rows[0].selected);

    press(MENU_BTN_DOWN);
    press(MENU_BTN_DOWN);
    press(MENU_BTN_RIGHT); /* Rewards opens with Right too */
    CHECK(g_state.depth == 3);
    press(MENU_BTN_CIRCLE);
    CHECK(g_state.depth == 2);
    press(MENU_BTN_CROSS);
    press(MENU_BTN_TRIANGLE);
    CHECK(g_state.depth == 1);
    press(MENU_BTN_CIRCLE);
    CHECK(!g_state.open);
}

static void test_list_and_toggle(void)
{
    start();
    press(MENU_BTN_CROSS); /* Player */

    press(MENU_BTN_RIGHT); /* God mode -> Level 1 */
    CHECK(fake.god_mode == 1);
    press(MENU_BTN_LEFT);
    press(MENU_BTN_LEFT); /* wraps to Level 2 */
    CHECK(fake.god_mode == 2);

    fake.solo = false;
    frame(0);
    CHECK(fake.god_mode == 0); /* undone outside single-player */
    int writes = fake.god_writes;
    frame(0);
    CHECK(fake.god_writes == writes); /* and not written again */
    fake.solo = true;
    frame(0);
    CHECK(fake.god_mode == 2);

    press(MENU_BTN_DOWN); /* Unlimited ammo */
    press(MENU_BTN_CROSS);
    CHECK(fake.ammo);
    press(MENU_BTN_RIGHT);
    CHECK(fake.ammo);
    press(MENU_BTN_LEFT);
    CHECK(!fake.ammo);

    press(MENU_BTN_UP);
    press(MENU_BTN_SQUARE); /* God mode back to Off */
    CHECK(fake.god_mode == 0);
}

static void test_slider_and_action(void)
{
    start();
    press(MENU_BTN_CROSS);
    press(MENU_BTN_DOWN);
    press(MENU_BTN_DOWN);
    press(MENU_BTN_CROSS); /* Rewards, cursor on Money amount */

    char value[MENU_TEXT];
    value_of_selected(value, sizeof(value));
    CHECK(strcmp(value, "$10000") == 0);

    press(MENU_BTN_RIGHT);
    value_of_selected(value, sizeof(value));
    CHECK(strcmp(value, "$10100") == 0);

    hold(MENU_BTN_RIGHT, 3000);
    frame(0);
    value_of_selected(value, sizeof(value));
    CHECK(strcmp(value, "$100000") == 0); /* clamped at the maximum */

    hold(MENU_BTN_LEFT, 60);
    frame(0);
    float money = *selected()->value;
    CHECK(money < 100000.0f);
    CHECK((int)money % 100 == 0); /* stays on the step grid */

    press(MENU_BTN_SQUARE);
    value_of_selected(value, sizeof(value));
    CHECK(strcmp(value, "$10000") == 0);

    press(MENU_BTN_DOWN);
    press(MENU_BTN_CROSS); /* Give money */
    CHECK(fake.money == 10000);
    CHECK(strcmp(g_state.status, "Money sent") == 0);

    fake.solo = false;
    press(MENU_BTN_CROSS);
    CHECK(fake.money == 10000);
    CHECK(strcmp(g_state.status, "Not available right now") == 0);
}

static void test_hold_to_confirm(void)
{
    start();
    press(MENU_BTN_DOWN);
    press(MENU_BTN_DOWN);
    press(MENU_BTN_DOWN);
    press(MENU_BTN_CROSS); /* Unlocks */
    CHECK(g_state.stack[1].cursor == 1); /* the warning line is skipped */

    press(MENU_BTN_UP);
    CHECK(g_state.stack[1].cursor == 2); /* wraps past the warning */
    press(MENU_BTN_DOWN);
    CHECK(g_state.stack[1].cursor == 1);

    hold(MENU_BTN_CROSS, MENU_CONFIRM_FRAMES - 1);
    CHECK(fake.safe_houses == 0);
    frame(0); /* letting go early cancels */
    hold(MENU_BTN_CROSS, MENU_CONFIRM_FRAMES - 1);
    CHECK(fake.safe_houses == 0);
    hold(MENU_BTN_CROSS, 1);
    CHECK(fake.safe_houses == 1);
    hold(MENU_BTN_CROSS, 200);
    CHECK(fake.safe_houses == 1); /* runs once per hold */
    frame(0);
    press(MENU_BTN_CROSS);
    CHECK(fake.safe_houses == 1);
}

static void test_time_of_day(void)
{
    fake_reset();
    menu_reset_defaults(features_root());
    features_init(&g_state, NULL);
    fake.hour = 9;
    fake.minute = 30;
    press(OPEN); /* opening reads the game clock */

    press(MENU_BTN_DOWN);
    press(MENU_BTN_CROSS); /* World */
    press(MENU_BTN_DOWN);  /* Time of day */

    char value[MENU_TEXT];
    value_of_selected(value, sizeof(value));
    CHECK(strcmp(value, "09:30") == 0);
    press(MENU_BTN_RIGHT);
    CHECK(fake.hour == 9 && fake.minute == 45);

    press(MENU_BTN_DOWN); /* Freeze time */
    press(MENU_BTN_CROSS);
    fake.hour = 14;
    hold(0, 61);
    CHECK(fake.hour == 9 && fake.minute == 45); /* held in place */
    press(MENU_BTN_CROSS);

    press(MENU_BTN_UP);
    press(MENU_BTN_UP); /* Game speed */
    press(MENU_BTN_LEFT);
    CHECK(fake.time_scale > 0.94f && fake.time_scale < 0.96f);
    fake.solo = false;
    frame(0);
    CHECK(fake.time_scale == 1.0f);
    fake.solo = true;
    press(MENU_BTN_SQUARE);
    CHECK(fake.time_scale == 1.0f);
}

static void test_teleport(void)
{
    start();
    fake.position[0] = 100.0f;
    fake.position[1] = 200.0f;
    fake.position[2] = 30.0f;

    press(MENU_BTN_DOWN);
    press(MENU_BTN_DOWN);
    press(MENU_BTN_CROSS); /* Teleport, cursor on Slot (Position is read-only) */
    CHECK(g_state.stack[1].cursor == 1);

    press(MENU_BTN_DOWN);
    press(MENU_BTN_DOWN);
    press(MENU_BTN_CROSS);
    CHECK(fake.teleports == 0); /* slot is empty, so teleporting is unavailable */

    press(MENU_BTN_UP);
    press(MENU_BTN_CROSS); /* save */
    fake.position[0] = 0.0f;
    press(MENU_BTN_DOWN);
    press(MENU_BTN_CROSS); /* teleport back */
    CHECK(fake.teleports == 1);
    CHECK(fake.position[0] == 100.0f);

    press(MENU_BTN_DOWN);
    press(MENU_BTN_DOWN);
    press(MENU_BTN_CROSS); /* move up by the default 25 m */
    CHECK(fake.position[2] == 55.0f);
}

typedef struct {
    const char *keys[128];
    int count;
    int problems;
} TreeCheck;

static void check_item(MenuItem *item, void *context)
{
    TreeCheck *tree = context;

    if (!item->label || !item->label[0])
        tree->problems++;
    if (item->kind == ITEM_SUBMENU && !item->submenu)
        tree->problems++;
    if (item->kind == ITEM_TOGGLE && !item->toggle)
        tree->problems++;
    if (item->kind == ITEM_SLIDER) {
        if (!item->value || !(item->min < item->max) || !(item->step > 0.0f) ||
            item->value_default < item->min || item->value_default > item->max)
            tree->problems++;
    }
    if (item->kind == ITEM_LIST) {
        if (!item->index || item->option_count <= 0 ||
            item->index_default < 0 || item->index_default >= item->option_count)
            tree->problems++;
    }
    if (item->kind == ITEM_ACTION && !item->on_activate)
        tree->problems++;

    if (item->key) {
        for (int i = 0; i < tree->count; i++) {
            if (strcmp(tree->keys[i], item->key) == 0)
                tree->problems++;
        }
        if (tree->count < 128)
            tree->keys[tree->count++] = item->key;
    }
}

static void test_tree_is_well_formed(void)
{
    TreeCheck tree;
    memset(&tree, 0, sizeof(tree));
    menu_visit(features_root(), check_item, &tree);
    CHECK(tree.problems == 0);
    CHECK(tree.count >= 15);
}

static void test_config_round_trip(void)
{
    start();
    press(MENU_BTN_CROSS);
    press(MENU_BTN_LEFT); /* God mode -> Level 2 */
    press(MENU_BTN_DOWN);
    press(MENU_BTN_CROSS); /* Unlimited ammo on */
    press(MENU_BTN_TRIANGLE);

    const char *path = "test_settings.ini";
    int saved = config_save(features_root(), path);
    CHECK(saved >= 15);

    menu_reset_defaults(features_root());
    MenuItem *god = &features_root()->items[0].submenu->items[0];
    MenuItem *ammo = &features_root()->items[0].submenu->items[1];
    CHECK(*god->index == 0);
    CHECK(!*ammo->toggle);

    int loaded = config_load(features_root(), path);
    CHECK(loaded == saved);
    CHECK(*god->index == 2);
    CHECK(*ammo->toggle);

    /* Junk lines and bad values are ignored, never applied. */
    FILE *file = fopen(path, "w");
    fprintf(file, "garbage\nplayer.god_mode=Level 9\nplayer.unlimited_ammo=7\nworld.speed=999\n\n# c\n");
    fclose(file);
    CHECK(config_load(features_root(), path) == 1); /* only the clamped speed */
    CHECK(*god->index == 2);
    MenuItem *speed = &features_root()->items[1].submenu->items[0];
    CHECK(*speed->value == speed->max);

    remove(path);
    CHECK(config_load(features_root(), path) == -1);
    menu_reset_defaults(features_root());
}

static void test_text_output(void)
{
    start();
    MenuView view;
    menu_build_view(&g_state, &view);

    char text[1024];
    render_view_text(&view, text, sizeof(text));
    CHECK(strstr(text, "FC4 Menu  (1/6)") != NULL);
    CHECK(strstr(text, "> Player >") != NULL);
    CHECK(strstr(text, "  World >") != NULL);

    char tiny[8];
    render_view_text(&view, tiny, sizeof(tiny));
    CHECK(strlen(tiny) < sizeof(tiny));

    press(MENU_BTN_DOWN);
    press(MENU_BTN_CROSS); /* World */
    menu_build_view(&g_state, &view);
    render_view_text(&view, text, sizeof(text));
    CHECK(strstr(text, "> Game speed [#") != NULL);
    CHECK(strstr(text, "1.00x") != NULL);
}

static void test_visible_rows(void)
{
    start();
    menu_set_visible_rows(&g_state, 1);
    CHECK(g_state.visible_rows == 3);
    menu_set_visible_rows(&g_state, 100);
    CHECK(g_state.visible_rows == MENU_MAX_ROWS);

    menu_set_visible_rows(&g_state, 3);
    press(MENU_BTN_UP); /* to the last item */
    MenuView view;
    menu_build_view(&g_state, &view);
    CHECK(view.row_count == 3);
    CHECK(view.more_above);
    CHECK(!view.more_below);
    CHECK(view.rows[2].selected);
    menu_reset_defaults(features_root());
}

int main(void)
{
    test_open_and_suppression();
    test_navigation();
    test_list_and_toggle();
    test_slider_and_action();
    test_hold_to_confirm();
    test_time_of_day();
    test_teleport();
    test_tree_is_well_formed();
    test_config_round_trip();
    test_text_output();
    test_visible_rows();

    printf("%d checks, %d failed\n", g_checks, g_failures);
    return g_failures ? EXIT_FAILURE : EXIT_SUCCESS;
}
