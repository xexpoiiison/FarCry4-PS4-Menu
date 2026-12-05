/* Host tests for the menu engine, the menu tree, config files and text output. */
#include "../src/fc4_features.h"
#include "../src/menu/config.h"
#include "../src/menu/menu.h"
#include "../src/render/anim.h"
#include "../src/render/drawlist.h"
#include "../src/render/font.h"
#include "../src/render/quads.h"
#include "../src/render/render_text.h"
#include "../src/game.h"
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

#define OPEN (MENU_BTN_L3 | MENU_BTN_R3)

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

    frame(MENU_BTN_L3);
    CHECK(!g_state.open);
    hold(OPEN, 40); /* opens, and holding the combo must not toggle it again */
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
    press(MENU_BTN_DOWN);
    press(MENU_BTN_DOWN);
    press(MENU_BTN_RIGHT); /* Movement opens with Right too */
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
    press(MENU_BTN_DOWN);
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
    CHECK(g_state.stack[1].cursor == 8); /* wraps past the warning */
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

static void theme_and_metrics(MenuTheme *theme, DrawMetrics *metrics)
{
    memset(theme, 0, sizeof(*theme));
    features_theme(theme);
    metrics->text_scale = theme->text_scale;
    metrics->row_height = theme->row_height;
    metrics->text_offset_y = theme->text_offset_y;
    metrics->backgrounds = theme->backgrounds;
}

static const DrawCommand *find_text(const DrawList *list, const char *needle)
{
    for (int i = 0; i < list->count; i++) {
        if (list->commands[i].kind == DRAW_TEXT_LINE && strstr(list->commands[i].text, needle))
            return &list->commands[i];
    }
    return NULL;
}

static int count_kind(const DrawList *list, DrawKind kind)
{
    int count = 0;
    for (int i = 0; i < list->count; i++)
        count += list->commands[i].kind == kind;
    return count;
}

static bool inside_screen(const DrawList *list)
{
    for (int i = 0; i < list->count; i++) {
        const DrawCommand *c = &list->commands[i];
        float w = c->kind == DRAW_TEXT_LINE ? draw_text_width(c->text, c->font, c->size) : c->w;
        float h = c->kind == DRAW_TEXT_LINE ? c->size : c->h;
        if (c->x < -0.01f || c->y < -0.01f || c->x + w > DRAW_SCREEN_W + 0.01f ||
            c->y + h > DRAW_SCREEN_H + 0.01f)
            return false;
    }
    return true;
}

static DrawList g_list;

static void test_next_layer(void)
{
    start();
    MenuTheme theme;
    features_theme(&theme);
    int layer = theme.layer;
    const char *message = features_next_layer(&g_state, 3);
    CHECK(strstr(message, "of 3") != NULL);
    features_theme(&theme);
    CHECK(theme.layer == (layer + 1) % 3);
    features_next_layer(&g_state, 3);
    features_next_layer(&g_state, 3);
    features_theme(&theme);
    CHECK(theme.layer == layer);
    features_next_layer(&g_state, 0); /* no layers seen yet: stays on the first */
    features_theme(&theme);
    CHECK(theme.layer == 0);
}

static QuadList g_quads;

/* Box corners of an axis-aligned quad. */
#define QX0(q) ((q)->x[QUAD_TOP_LEFT])
#define QY0(q) ((q)->y[QUAD_TOP_LEFT])
#define QX1(q) ((q)->x[QUAD_BOTTOM_RIGHT])
#define QY1(q) ((q)->y[QUAD_BOTTOM_RIGHT])

static void test_quads(void)
{
    /* Every printable character has a glyph that moves the pen; unknown ones show '?'. */
    const FontFace *body = font_face(FONT_BODY);
    for (int c = FONT_FIRST; c <= FONT_LAST; c++) {
        const FontGlyph *glyph = font_glyph_of(body, (char)c);
        CHECK(glyph->advance > 0);
        CHECK(c == ' ' || glyph->run_count > 0);
    }
    CHECK(font_glyph_of(body, (char)1) == font_glyph_of(body, '?'));
    CHECK(font_text_width(FONT_BODY, "MMMM", 21.0f) > font_text_width(FONT_BODY, "iiii", 21.0f));
    CHECK(font_text_width(FONT_BODY, "ab", 42.0f) > 1.9f * font_text_width(FONT_BODY, "ab", 21.0f));

    DrawList list;
    memset(&list, 0, sizeof(list));
    list.visible = true;
    list.count = 2;
    list.commands[0].kind = DRAW_TEXT_LINE;
    list.commands[0].x = 100.0f;
    list.commands[0].y = 50.0f;
    list.commands[0].font = FONT_BODY;
    snprintf(list.commands[0].text, sizeof(list.commands[0].text), "Hi");
    list.commands[0].color[0] = 1.0f;
    list.commands[0].color[3] = 1.0f;
    list.commands[1].kind = DRAW_RECT;
    list.commands[1].x = 10.0f;
    list.commands[1].y = 20.0f;
    list.commands[1].w = 30.0f;
    list.commands[1].h = 40.0f;
    list.commands[1].color[0] = 1.0f;
    list.commands[1].color[3] = 0.5f;

    quads_build(&list, 1.0f, 1.0f, &g_quads);
    /* Text first (list order), inside its line, with edge pixels partly transparent. */
    int text_quads = g_quads.count - 1;
    CHECK(text_quads > 2);
    bool soft = false;
    for (int i = 0; i < text_quads; i++) {
        const Quad *q = &g_quads.quads[i];
        CHECK(QX0(q) >= 99.0f && QY0(q) >= 50.0f && QY1(q) <= 50.0f + body->line_height + 0.01f);
        CHECK(q->rgba[QUAD_TOP_LEFT][0] == 255);
        if (q->rgba[QUAD_TOP_LEFT][3] < 255)
            soft = true;
    }
    CHECK(soft);
    const Quad *r = &g_quads.quads[text_quads];
    CHECK(QX0(r) == 10.0f && QX1(r) == 40.0f && r->rgba[QUAD_BOTTOM_RIGHT][3] == 128);

    quads_build(&list, 20.0f, 20.0f, &g_quads);
    CHECK(QX0(&g_quads.quads[text_quads]) == 200.0f && QY1(&g_quads.quads[text_quads]) == 1200.0f);

    /* A rounded rect stays inside its box and narrows at the corners. */
    list.count = 1;
    list.commands[0] = list.commands[1];
    list.commands[0].radius = 10.0f;
    quads_build(&list, 1.0f, 1.0f, &g_quads);
    CHECK(g_quads.count > 1);
    bool narrowed = false;
    for (int i = 0; i < g_quads.count; i++) {
        const Quad *q = &g_quads.quads[i];
        CHECK(QX0(q) >= 10.0f - 0.01f && QX1(q) <= 40.0f + 0.01f);
        CHECK(QY0(q) >= 20.0f - 0.01f && QY1(q) <= 60.0f + 0.01f);
        if (QX0(q) > 10.5f)
            narrowed = true;
    }
    CHECK(narrowed);

    /* An outline leaves the middle empty. */
    list.commands[0].radius = 0.0f;
    list.commands[0].line = 2.0f;
    quads_build(&list, 1.0f, 1.0f, &g_quads);
    for (int i = 0; i < g_quads.count; i++) {
        const Quad *q = &g_quads.quads[i];
        bool covers_centre = QX0(q) < 25.0f && QX1(q) > 25.0f && QY0(q) < 40.0f && QY1(q) > 40.0f;
        CHECK(!covers_centre);
    }

    /* A slanted box leans right at the top. */
    list.commands[0].line = 0.0f;
    list.commands[0].skew = 8.0f;
    quads_build(&list, 1.0f, 1.0f, &g_quads);
    CHECK(g_quads.count == 1);
    CHECK(g_quads.quads[0].x[QUAD_TOP_LEFT] == 18.0f && g_quads.quads[0].x[QUAD_BOTTOM_LEFT] == 10.0f);

    /* Icons are strokes inside their square. */
    for (int icon = ICON_CROSS; icon <= ICON_ARROW_RIGHT; icon++) {
        memset(&list.commands[0], 0, sizeof(list.commands[0]));
        list.commands[0].kind = DRAW_ICON;
        list.commands[0].icon = (uint8_t)icon;
        list.commands[0].x = 100.0f;
        list.commands[0].y = 100.0f;
        list.commands[0].w = list.commands[0].h = 20.0f;
        list.commands[0].color[3] = 1.0f;
        quads_build(&list, 1.0f, 1.0f, &g_quads);
        CHECK(g_quads.count > 0);
        for (int i = 0; i < g_quads.count; i++)
            for (int k = 0; k < 4; k++)
                CHECK(g_quads.quads[i].x[k] > 98.0f && g_quads.quads[i].x[k] < 122.0f &&
                      g_quads.quads[i].y[k] > 98.0f && g_quads.quads[i].y[k] < 122.0f);
    }

    list.visible = false;
    quads_build(&list, 1.0f, 1.0f, &g_quads);
    CHECK(g_quads.count == 0);
}

static void test_layout(void)
{
    start();
    MenuTheme theme;
    DrawMetrics metrics;
    theme_and_metrics(&theme, &metrics);
    CHECK(theme.renderer == RENDER_GAME);
    CHECK(theme.backgrounds);

    MenuView view;
    menu_build_view(&g_state, &view);
    draw_layout(&view, &theme, &metrics, NULL, &g_list);
    CHECK(g_list.visible);
    CHECK(g_list.count > 10 && g_list.count <= DRAW_MAX_COMMANDS);
    CHECK(find_text(&g_list, "FC4 MENU") != NULL);
    CHECK(find_text(&g_list, "01 / 06") != NULL);
    CHECK(find_text(&g_list, "Player") != NULL);
    CHECK(find_text(&g_list, "About") != NULL);
    CHECK(inside_screen(&g_list));

    /* The selected row gets a rounded accent bar, a little shorter than the row. */
    bool highlight = false;
    for (int i = 0; i < g_list.count; i++) {
        const DrawCommand *c = &g_list.commands[i];
        if (c->kind == DRAW_RECT && c->skew > 0.0f && c->h > metrics.row_height - 4.01f &&
            c->h < metrics.row_height)
            highlight = true;
    }
    CHECK(highlight);
    CHECK(find_text(&g_list, "XEX POIIISON") != NULL);
    CHECK(find_text(&g_list, "SELECT") != NULL);

    /* Labels sit left of their values, all on one row. */
    const DrawCommand *player = find_text(&g_list, "Player");
    const DrawCommand *arrow = NULL;
    for (int i = 0; i < g_list.count && !arrow; i++)
        if (g_list.commands[i].kind == DRAW_ICON && g_list.commands[i].icon == ICON_CHEVRON)
            arrow = &g_list.commands[i];
    CHECK(player && arrow && arrow->x > player->x);

    /* Sliders draw a track and a fill. */
    int rects_root = count_kind(&g_list, DRAW_RECT);
    press(MENU_BTN_DOWN);
    press(MENU_BTN_CROSS); /* World */
    menu_build_view(&g_state, &view);
    draw_layout(&view, &theme, &metrics, NULL, &g_list);
    CHECK(find_text(&g_list, "Game speed") != NULL);
    CHECK(find_text(&g_list, "1.00x") != NULL);
    CHECK(count_kind(&g_list, DRAW_RECT) >= rects_root + 2);
    CHECK(inside_screen(&g_list));

    /* Without backgrounds only the highlight and value shapes are left. */
    int rects_world = count_kind(&g_list, DRAW_RECT);
    metrics.backgrounds = false;
    draw_layout(&view, &theme, &metrics, NULL, &g_list);
    CHECK(count_kind(&g_list, DRAW_RECT) <= rects_world - 6);
    CHECK(find_text(&g_list, "Game speed") != NULL);

    /* Pushed into the corner at full scale, it still fits on screen. */
    metrics.backgrounds = true;
    theme.x = 1.0f;
    theme.y = 1.0f;
    theme.scale = 1.5f;
    draw_layout(&view, &theme, &metrics, NULL, &g_list);
    CHECK(inside_screen(&g_list));

    /* Closed: nothing to draw. */
    view.open = false;
    draw_layout(&view, &theme, &metrics, NULL, &g_list);
    CHECK(!g_list.visible);
    CHECK(g_list.count == 0);
    menu_reset_defaults(features_root());
}

static void test_animation(void)
{
    start();
    MenuView view;
    menu_build_view(&g_state, &view);
    static MenuAnimator animator;
    animator_reset(&animator);

    /* Opening: fades in over a few frames, then settles. */
    CHECK(animator_step(&animator, &view, true, 1.0f / 60));
    CHECK(animator.now.open > 0.0f && animator.now.open < 1.0f);
    CHECK(animator.now.page < 1.0f);
    for (int i = 0; i < 60; i++)
        animator_step(&animator, &view, true, 1.0f / 60);
    CHECK(animator.now.open == 1.0f && animator.now.page == 1.0f);
    CHECK(animator.now.cursor == 0.0f);
    CHECK(!animator_step(&animator, &view, true, 1.0f / 60));

    /* Moving down: the bar glides from row 0 to row 1. */
    press(MENU_BTN_DOWN);
    menu_build_view(&g_state, &view);
    CHECK(animator_step(&animator, &view, true, 1.0f / 60));
    CHECK(animator.now.cursor > 0.0f && animator.now.cursor < 1.0f);
    for (int i = 0; i < 60; i++)
        animator_step(&animator, &view, true, 1.0f / 60);
    CHECK(animator.now.cursor == 1.0f);

    /* A layout mid-animation is still on screen and drawn. */
    animator.now.open = 0.4f;
    animator.now.cursor = 0.5f;
    MenuTheme theme;
    DrawMetrics metrics;
    theme_and_metrics(&theme, &metrics);
    draw_layout(&view, &theme, &metrics, &animator.now, &g_list);
    CHECK(g_list.visible && g_list.count > 10);
    CHECK(inside_screen(&g_list));

    /* Closing: still drawn while it fades out, then gone. */
    animator.now.open = 1.0f;
    view.open = false;
    animator_step(&animator, &view, false, 1.0f / 60);
    draw_layout(&view, &theme, &metrics, &animator.now, &g_list);
    CHECK(g_list.visible);
    for (int i = 0; i < 60; i++)
        animator_step(&animator, &view, false, 1.0f / 60);
    CHECK(animator.now.open == 0.0f);
    draw_layout(&view, &theme, &metrics, &animator.now, &g_list);
    CHECK(!g_list.visible);
    menu_reset_defaults(features_root());
}

static void test_fit_text(void)
{
    char out[16];
    draw_fit_text("abcdefghij", 6, out, sizeof(out));
    CHECK(strcmp(out, "abc...") == 0);
    draw_fit_text("abc", 6, out, sizeof(out));
    CHECK(strcmp(out, "abc") == 0);
    draw_fit_text("abcdef", 2, out, sizeof(out));
    CHECK(strcmp(out, "ab") == 0);
    draw_fit_text("abcdefghijklmnopqrstuvwxyz", 99, out, sizeof(out));
    CHECK(strlen(out) == sizeof(out) - 1);
    draw_fit_text(NULL, 5, out, sizeof(out));
    CHECK(out[0] == '\0');
    CHECK(draw_text_width("abcd", FONT_BODY, 21.0f) > draw_text_width("ab", FONT_BODY, 21.0f));
}

static DrawExchange g_exchange;

static void test_exchange(void)
{
    draw_exchange_init(&g_exchange);
    const DrawList *front = draw_exchange_front(&g_exchange);
    CHECK(!front->visible && front->count == 0);

    DrawList *back = draw_exchange_back(&g_exchange);
    back->count = 5;
    back->visible = true;
    draw_exchange_publish(&g_exchange);
    front = draw_exchange_front(&g_exchange);
    CHECK(front->count == 5 && front->visible);
    CHECK(draw_exchange_front(&g_exchange) == front); /* nothing new: same list */

    /* Two publishes before a read: the reader gets the newest. */
    draw_exchange_back(&g_exchange)->count = 7;
    draw_exchange_publish(&g_exchange);
    draw_exchange_back(&g_exchange)->count = 9;
    draw_exchange_publish(&g_exchange);
    front = draw_exchange_front(&g_exchange);
    CHECK(front->count == 9);

    /* The writer never holds the list the reader is drawing. */
    for (int i = 0; i < 20; i++) {
        draw_exchange_back(&g_exchange)->count = 100 + i;
        draw_exchange_publish(&g_exchange);
        if (i % 3 == 0)
            front = draw_exchange_front(&g_exchange);
        CHECK(draw_exchange_back(&g_exchange) != front);
    }
    front = draw_exchange_front(&g_exchange);
    CHECK(front->count == 119);
}

/* The game moving the player by `step` metres along x each sample. */
static void walk(float step, uint32_t buttons, float stick, int frames)
{
    features_input(buttons, 0.0f, -stick);
    for (int i = 0; i < frames; i++) {
        fake.position[0] += step;
        frame(buttons);
    }
    features_input(0, 0.0f, 0.0f);
}

static void test_movement(void)
{
    start();
    press(MENU_BTN_CROSS); /* Player */
    press(MENU_BTN_DOWN);
    press(MENU_BTN_DOWN);
    press(MENU_BTN_DOWN);
    press(MENU_BTN_DOWN);
    CHECK(strcmp(selected()->label, "Movement") == 0);
    press(MENU_BTN_CROSS);

    /* Player speed 2x doubles each step the game takes. */
    press(MENU_BTN_RIGHT);
    press(MENU_BTN_RIGHT);
    press(MENU_BTN_RIGHT);
    press(MENU_BTN_RIGHT);
    fake.position[0] = 0.0f;
    walk(0.1f, 0, 1.0f, 10);
    CHECK(fake.position[0] > 1.99f && fake.position[0] < 2.01f);
    fake.teleports = 0;
    walk(5.0f, 0, 1.0f, 1); /* a teleport-sized jump is left alone */
    CHECK(fake.teleports == 0);
    press(MENU_BTN_SQUARE);
    fake.teleports = 0;
    walk(0.1f, 0, 1.0f, 10);
    CHECK(fake.teleports == 0); /* 1x writes nothing */

    press(MENU_BTN_DOWN); /* Gravity */
    press(MENU_BTN_RIGHT);
    CHECK(fake.gravity > -4.91f && fake.gravity < -4.89f);

    press(MENU_BTN_DOWN); /* Fly */
    press(MENU_BTN_CROSS);
    frame(0);
    CHECK(fake.gravity == 0.0f);
    CHECK(!fake.fall_damage);

    press(OPEN); /* closed: Cross climbs at fly speed */
    CHECK(!g_state.open);
    fake.position[2] = 10.0f;
    walk(0.0f, MENU_BTN_CROSS, 0.0f, 60);
    CHECK(fake.position[2] > 34.9f && fake.position[2] < 35.1f); /* 25 m/s for one second */

    /* A slow drift in the air with the stick pushed becomes fly speed that way. */
    fake.position[0] = 0.0f;
    frame(0); /* settle after moving the fake player */
    walk(0.01f, 0, 1.0f, 60);
    CHECK(fake.position[0] > 24.9f && fake.position[0] < 25.1f);
    float x = fake.position[0];
    walk(0.01f, 0, 0.0f, 10); /* stick released: no push */
    CHECK(fake.position[0] > x + 0.09f && fake.position[0] < x + 0.11f);

    press(OPEN);
    press(MENU_BTN_CROSS); /* Fly off */
    frame(0);
    CHECK(fake.fall_damage);
    CHECK(fake.gravity > -4.91f && fake.gravity < -4.89f); /* back to the list's choice */

    press(MENU_BTN_UP);
    press(MENU_BTN_LEFT); /* Gravity: Normal */
    CHECK(fake.gravity == -GAME_GRAVITY);

    /* Leaving single-player stops writing. */
    fake.solo = false;
    fake.teleports = 0;
    press(MENU_BTN_UP);
    press(MENU_BTN_RIGHT);
    walk(0.1f, 0, 1.0f, 10);
    CHECK(fake.teleports == 0);
    fake.solo = true;
    press(MENU_BTN_SQUARE);
}

static void test_unlocks(void)
{
    start();
    for (int i = 0; i < 60; i++) /* within a second */
        frame(0);
    /* Nothing is applied until a button is pressed. */
    CHECK(!fake.free_crafting && !fake.all_weapons && !fake.all_skills && !fake.skill_lock_off);

    press(MENU_BTN_DOWN);
    press(MENU_BTN_DOWN);
    press(MENU_BTN_DOWN);
    press(MENU_BTN_CROSS); /* Unlocks */
    CHECK(strcmp(selected()->label, "Unlock Everything") == 0);
    hold(MENU_BTN_CROSS, MENU_CONFIRM_FRAMES);
    frame(0);
    CHECK(fake.everything == 1 && fake.weapon_slots == 4);
    CHECK(strcmp(g_state.status, "Everything: 59 unlocked. Save the game.") == 0);

    press(MENU_BTN_DOWN);
    CHECK(strcmp(selected()->label, "Unlock Skills") == 0);
    hold(MENU_BTN_CROSS, MENU_CONFIRM_FRAMES);
    frame(0);
    CHECK(fake.skills_bought == 1);
    CHECK(strcmp(g_state.status, "Skills: 40 unlocked. Save the game.") == 0);
    frame(0);
    CHECK(fake.skill_lock_off && fake.all_skills);
    hold(MENU_BTN_CROSS, MENU_CONFIRM_FRAMES);
    frame(0);
    CHECK(strcmp(g_state.status, "Skills: already had everything") == 0);

    press(MENU_BTN_DOWN);
    CHECK(strcmp(selected()->label, "Unlock & Purchase Weapons") == 0);
    hold(MENU_BTN_CROSS, MENU_CONFIRM_FRAMES);
    frame(0);
    CHECK(fake.weapons_bought == 1);

    press(MENU_BTN_DOWN);
    CHECK(strcmp(selected()->label, "Unlock Craftables") == 0);
    hold(MENU_BTN_CROSS, MENU_CONFIRM_FRAMES);
    frame(0);
    CHECK(fake.upgrades_bought == 1);

    /* Outside single-player the buttons are greyed out and buy nothing. */
    fake.solo = false;
    hold(MENU_BTN_CROSS, MENU_CONFIRM_FRAMES);
    frame(0);
    CHECK(fake.upgrades_bought == 1);
    fake.solo = true;
    frame(0);

    press(MENU_BTN_DOWN);
    press(MENU_BTN_DOWN);
    press(MENU_BTN_DOWN);
    press(MENU_BTN_DOWN);
    CHECK(strcmp(selected()->label, "Free crafting") == 0);
    press(MENU_BTN_CROSS);
    frame(0);
    CHECK(fake.free_crafting);
    fake.solo = false; /* the patch comes out outside single-player */
    frame(0);
    CHECK(!fake.free_crafting);
    fake.solo = true;
    frame(0);
    CHECK(fake.free_crafting);
}

static void test_settings_file(void)
{
    const char *path = "fc4_test_settings.ini";
    remove(path);
    fake_reset();
    menu_reset_defaults(features_root());
    /* The first path cannot be written; the second is used instead. */
    features_init(&g_state, "no_such_dir/x/settings.ini;fc4_test_settings.ini");
    const char *notice = features_take_notice();
    CHECK(notice && strcmp(notice, "No saved settings") == 0);
    CHECK(features_take_notice() == NULL);

    press(OPEN);
    press(MENU_BTN_DOWN);
    press(MENU_BTN_DOWN);
    press(MENU_BTN_DOWN);
    press(MENU_BTN_CROSS); /* Unlocks */
    press(MENU_BTN_UP);
    press(MENU_BTN_CROSS); /* Free crafting on */
    press(MENU_BTN_CIRCLE);
    press(MENU_BTN_DOWN);
    press(MENU_BTN_CROSS); /* Settings */
    for (int i = 0; i < 4; i++)
        press(MENU_BTN_DOWN);
    CHECK(strcmp(selected()->label, "Save settings now") == 0);
    press(MENU_BTN_CROSS);
    press(OPEN);
    CHECK(!g_state.open);

    /* A restart reads it back. */
    menu_reset_defaults(features_root());
    features_init(&g_state, "no_such_dir/x/settings.ini;fc4_test_settings.ini");
    notice = features_take_notice();
    CHECK(notice && strncmp(notice, "Settings loaded", 15) == 0);
    frame(0);
    CHECK(!fake.free_crafting); /* not saved: it only comes on when pressed */
    remove(path);

    menu_reset_defaults(features_root());
    features_init(&g_state, NULL);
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
    test_movement();
    test_unlocks();
    test_settings_file();
    test_tree_is_well_formed();
    test_config_round_trip();
    test_text_output();
    test_visible_rows();
    test_layout();
    test_next_layer();
    test_quads();
    test_animation();
    test_fit_text();
    test_exchange();

    printf("%d checks, %d failed\n", g_checks, g_failures);
    return g_failures ? EXIT_FAILURE : EXIT_SUCCESS;
}
