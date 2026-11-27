/* Menu engine. See menu.h. */
#include "menu.h"

#include <stdio.h>
#include <string.h>

static MenuLevel *current(MenuState *state)
{
    return &state->stack[state->depth - 1];
}

static const MenuLevel *current_const(const MenuState *state)
{
    return &state->stack[state->depth - 1];
}

static bool selectable(const MenuItem *item)
{
    return item->kind != ITEM_INFO;
}

static bool item_available(const MenuItem *item)
{
    return !item->available || item->available();
}

static int first_selectable(const Menu *menu)
{
    for (int i = 0; i < menu->count; i++) {
        if (selectable(&menu->items[i]))
            return i;
    }
    return 0;
}

static void keep_visible(MenuLevel *level, int visible_rows)
{
    if (level->cursor < level->scroll)
        level->scroll = level->cursor;
    if (level->cursor >= level->scroll + visible_rows)
        level->scroll = level->cursor - visible_rows + 1;

    int max_scroll = level->menu->count - visible_rows;
    if (max_scroll < 0)
        max_scroll = 0;
    if (level->scroll > max_scroll)
        level->scroll = max_scroll;
    if (level->scroll < 0)
        level->scroll = 0;
}

static void move_cursor(MenuState *state, int direction)
{
    MenuLevel *level = current(state);
    int count = level->menu->count;
    if (count == 0)
        return;

    int index = level->cursor;
    for (int step = 0; step < count; step++) {
        index = (index + direction + count) % count;
        if (selectable(&level->menu->items[index])) {
            level->cursor = index;
            break;
        }
    }
    keep_visible(level, state->visible_rows);
}

static void move_page(MenuState *state, int direction)
{
    MenuLevel *level = current(state);
    int count = level->menu->count;
    if (count == 0)
        return;

    int target = level->cursor + direction * state->visible_rows;
    if (target < 0)
        target = 0;
    if (target >= count)
        target = count - 1;

    /* Land on the nearest selectable item in the paging direction, else back off. */
    int index = target;
    while (index >= 0 && index < count && !selectable(&level->menu->items[index]))
        index += direction;
    if (index < 0 || index >= count) {
        index = target;
        while (index >= 0 && index < count && !selectable(&level->menu->items[index]))
            index -= direction;
    }
    if (index >= 0 && index < count)
        level->cursor = index;
    keep_visible(level, state->visible_rows);
}

static void push(MenuState *state, Menu *menu)
{
    if (state->depth >= MENU_MAX_DEPTH || !menu)
        return;

    MenuLevel *level = &state->stack[state->depth++];
    level->menu = menu;
    level->cursor = first_selectable(menu);
    level->scroll = 0;
    keep_visible(level, state->visible_rows);
    state->revision++;
}

static void changed(MenuState *state, const MenuItem *item)
{
    state->revision++;
    if (item->key)
        state->dirty = true;
    if (item->on_change)
        item->on_change(item);
}

/* Rounds to the nearest whole number without needing libm. */
static float round_half_away(float value)
{
    return (float)(long long)(value + (value >= 0.0f ? 0.5f : -0.5f));
}

static float snap(const MenuItem *item, float value)
{
    if (item->step > 0.0f)
        value = item->min + round_half_away((value - item->min) / item->step) * item->step;
    if (value < item->min)
        value = item->min;
    if (value > item->max)
        value = item->max;
    return value;
}

void menu_init(MenuState *state, Menu *root, uint32_t open_combo, int visible_rows)
{
    memset(state, 0, sizeof(*state));
    state->root = root;
    state->open_combo = open_combo;
    state->depth = 0;
    menu_set_visible_rows(state, visible_rows);
    push(state, root);
}

void menu_set_visible_rows(MenuState *state, int rows)
{
    if (rows < 3)
        rows = 3;
    if (rows > MENU_MAX_ROWS)
        rows = MENU_MAX_ROWS;
    state->visible_rows = rows;
    for (int i = 0; i < state->depth; i++)
        keep_visible(&state->stack[i], rows);
    state->revision++;
}

void menu_set_open(MenuState *state, bool open)
{
    if (state->open == open)
        return;
    state->open = open;
    state->confirm_frames = 0;
    /* Buttons held when the menu changes state must be released before they act. */
    state->suppressed = state->previous;
    state->revision++;
}

void menu_set_status(MenuState *state, const char *text)
{
    snprintf(state->status, sizeof(state->status), "%s", text ? text : "");
    state->status_frames = text && text[0] ? MENU_STATUS_FRAMES : 0;
    state->revision++;
}

bool menu_take_dirty(MenuState *state)
{
    bool dirty = state->dirty;
    state->dirty = false;
    return dirty;
}

static bool repeating(const MenuState *state, uint32_t pressed, uint32_t button)
{
    if (pressed & button)
        return true;

    int bit = 0;
    while (bit < 16 && !(button & (1u << bit)))
        bit++;
    uint32_t held = state->held_frames[bit];
    return held >= MENU_REPEAT_DELAY && (held - MENU_REPEAT_DELAY) % MENU_REPEAT_INTERVAL == 0;
}

static uint32_t held_frames(const MenuState *state, uint32_t button)
{
    for (int bit = 0; bit < 16; bit++) {
        if (button & (1u << bit))
            return state->held_frames[bit];
    }
    return 0;
}

static void run_action(MenuState *state, const MenuItem *item)
{
    const char *result = item->on_activate ? item->on_activate(item) : NULL;
    if (result)
        menu_set_status(state, result);
}

static void reset_item(MenuState *state, const MenuItem *item)
{
    switch (item->kind) {
    case ITEM_TOGGLE:
        if (*item->toggle == item->toggle_default)
            return;
        *item->toggle = item->toggle_default;
        break;
    case ITEM_SLIDER:
        if (*item->value == item->value_default)
            return;
        *item->value = item->value_default;
        break;
    case ITEM_LIST:
        if (*item->index == item->index_default)
            return;
        *item->index = item->index_default;
        break;
    default:
        return;
    }
    changed(state, item);
    menu_set_status(state, "Reset to default");
}

static void handle_item(MenuState *state, const MenuItem *item, uint32_t buttons, uint32_t pressed)
{
    bool available = item_available(item);

    if (!available) {
        if (pressed & MENU_BTN_CROSS)
            menu_set_status(state, "Not available right now");
        return;
    }

    switch (item->kind) {
    case ITEM_SUBMENU:
        if (pressed & (MENU_BTN_CROSS | MENU_BTN_RIGHT))
            push(state, item->submenu);
        break;

    case ITEM_TOGGLE: {
        bool value = *item->toggle;
        if (pressed & MENU_BTN_CROSS)
            value = !value;
        else if (pressed & MENU_BTN_LEFT)
            value = false;
        else if (pressed & MENU_BTN_RIGHT)
            value = true;
        if (value != *item->toggle) {
            *item->toggle = value;
            changed(state, item);
        }
        break;
    }

    case ITEM_SLIDER: {
        int direction = 0;
        uint32_t button = 0;
        if (repeating(state, pressed, MENU_BTN_LEFT) && (buttons & MENU_BTN_LEFT)) {
            direction = -1;
            button = MENU_BTN_LEFT;
        } else if (repeating(state, pressed, MENU_BTN_RIGHT) && (buttons & MENU_BTN_RIGHT)) {
            direction = 1;
            button = MENU_BTN_RIGHT;
        }
        if (direction) {
            float step = item->step;
            if (held_frames(state, button) >= MENU_FAST_AFTER)
                step *= MENU_FAST_FACTOR;
            float value = snap(item, *item->value + direction * step);
            if (value != *item->value) {
                *item->value = value;
                changed(state, item);
            }
        }
        break;
    }

    case ITEM_LIST: {
        if (item->option_count <= 0)
            break;
        int direction = 0;
        if (repeating(state, pressed, MENU_BTN_LEFT) && (buttons & MENU_BTN_LEFT))
            direction = -1;
        else if ((repeating(state, pressed, MENU_BTN_RIGHT) && (buttons & MENU_BTN_RIGHT)) ||
                 (pressed & MENU_BTN_CROSS))
            direction = 1;
        if (direction) {
            *item->index = (*item->index + direction + item->option_count) % item->option_count;
            changed(state, item);
        }
        break;
    }

    case ITEM_ACTION:
        if (!item->hold_to_confirm) {
            if (pressed & MENU_BTN_CROSS)
                run_action(state, item);
            break;
        }
        if (!(buttons & MENU_BTN_CROSS)) {
            if (state->confirm_frames != 0)
                state->revision++;
            state->confirm_frames = 0;
            break;
        }
        if (state->confirm_frames < 0)
            break; /* already ran; wait for release */
        state->confirm_frames++;
        state->revision++;
        if (state->confirm_frames >= MENU_CONFIRM_FRAMES) {
            state->confirm_frames = -1;
            run_action(state, item);
        }
        break;

    case ITEM_INFO:
        break;
    }
}

bool menu_update(MenuState *state, uint32_t buttons)
{
    uint32_t pressed = buttons & ~state->previous;

    for (int bit = 0; bit < 16; bit++) {
        if (buttons & (1u << bit))
            state->held_frames[bit]++;
        else
            state->held_frames[bit] = 0;
    }

    if (state->status_frames > 0 && --state->status_frames == 0) {
        state->status[0] = '\0';
        state->revision++;
    }

    uint32_t combo = state->open_combo;
    if (combo && (buttons & combo) == combo && (pressed & combo)) {
        state->previous = buttons;
        menu_set_open(state, !state->open);
        return true;
    }

    state->suppressed &= buttons;
    state->previous = buttons;

    if (!state->open)
        return false;

    buttons &= ~state->suppressed;
    pressed &= ~state->suppressed;

    MenuLevel *level = current(state);
    int cursor_before = level->cursor;
    int depth_before = state->depth;

    if (pressed & MENU_BTN_OPTIONS) {
        menu_set_open(state, false);
        return true;
    }
    if (pressed & MENU_BTN_CIRCLE) {
        if (state->depth > 1)
            state->depth--;
        else
            menu_set_open(state, false);
        state->confirm_frames = 0;
        state->revision++;
        return true;
    }
    if (pressed & MENU_BTN_TRIANGLE) {
        state->depth = 1;
        state->confirm_frames = 0;
        state->revision++;
        return true;
    }

    if (repeating(state, pressed, MENU_BTN_UP) && (buttons & MENU_BTN_UP))
        move_cursor(state, -1);
    else if (repeating(state, pressed, MENU_BTN_DOWN) && (buttons & MENU_BTN_DOWN))
        move_cursor(state, 1);
    else if (pressed & MENU_BTN_L2)
        move_page(state, -1);
    else if (pressed & MENU_BTN_R2)
        move_page(state, 1);

    level = current(state);
    if (level->cursor != cursor_before || state->depth != depth_before) {
        state->confirm_frames = 0;
        state->revision++;
        return true;
    }

    if (level->menu->count > 0) {
        const MenuItem *item = &level->menu->items[level->cursor];
        if (pressed & MENU_BTN_SQUARE)
            reset_item(state, item);
        else
            handle_item(state, item, buttons, pressed);
    }

    if (state->depth != depth_before)
        state->revision++;
    return true;
}

void menu_format_value(const MenuItem *item, char *out, size_t size)
{
    if (size == 0)
        return;
    out[0] = '\0';

    if (item->describe) {
        item->describe(item, out, size);
        return;
    }

    switch (item->kind) {
    case ITEM_SUBMENU:
        snprintf(out, size, ">");
        break;
    case ITEM_TOGGLE:
        snprintf(out, size, "%s", *item->toggle ? "On" : "Off");
        break;
    case ITEM_SLIDER:
        snprintf(out, size, item->format ? item->format : "%.2f", (double)*item->value);
        break;
    case ITEM_LIST:
        if (item->option_count > 0 && *item->index >= 0 && *item->index < item->option_count)
            snprintf(out, size, "%s", item->options[*item->index]);
        break;
    case ITEM_ACTION:
        if (item->hold_to_confirm)
            snprintf(out, size, "Hold X");
        break;
    case ITEM_INFO:
        break;
    }
}

static void append(char *out, size_t size, const char *text)
{
    size_t used = strlen(out);
    if (used + 1 < size)
        snprintf(out + used, size - used, "%s", text);
}

void menu_build_view(const MenuState *state, MenuView *view)
{
    memset(view, 0, sizeof(*view));
    view->open = state->open;

    const MenuLevel *level = current_const(state);
    const Menu *menu = level->menu;

    snprintf(view->title, sizeof(view->title), "%s", menu->title);
    for (int i = 0; i < state->depth; i++) {
        if (i)
            append(view->path, sizeof(view->path), " > ");
        append(view->path, sizeof(view->path), state->stack[i].menu->title);
    }
    snprintf(view->status, sizeof(view->status), "%s", state->status);

    view->cursor = level->cursor;
    view->total = menu->count;
    view->more_above = level->scroll > 0;

    int end = level->scroll + state->visible_rows;
    if (end > menu->count)
        end = menu->count;
    view->more_below = end < menu->count;

    for (int i = level->scroll; i < end; i++) {
        const MenuItem *item = &menu->items[i];
        MenuRow *row = &view->rows[view->row_count++];

        snprintf(row->label, sizeof(row->label), "%s", item->label);
        menu_format_value(item, row->value, sizeof(row->value));
        row->kind = item->kind;
        row->selected = i == level->cursor;
        row->available = item_available(item);

        if (item->kind == ITEM_TOGGLE)
            row->checked = *item->toggle;
        if (item->kind == ITEM_SLIDER && item->max > item->min) {
            float f = (*item->value - item->min) / (item->max - item->min);
            row->fraction = f < 0.0f ? 0.0f : (f > 1.0f ? 1.0f : f);
        }
        if (row->selected && item->kind == ITEM_ACTION && item->hold_to_confirm &&
            state->confirm_frames > 0)
            row->confirm_progress = (float)state->confirm_frames / MENU_CONFIRM_FRAMES;

        if (row->selected) {
            if (!row->available)
                snprintf(view->help, sizeof(view->help), "Not available right now");
            else if (item->help)
                snprintf(view->help, sizeof(view->help), "%s", item->help);
        }
    }
}

typedef struct {
    Menu *seen[64];
    int count;
} Visited;

static void visit(Menu *menu, MenuVisitor visitor, void *context, Visited *visited)
{
    if (!menu)
        return;
    for (int i = 0; i < visited->count; i++) {
        if (visited->seen[i] == menu)
            return;
    }
    if (visited->count < (int)(sizeof(visited->seen) / sizeof(visited->seen[0])))
        visited->seen[visited->count++] = menu;

    for (int i = 0; i < menu->count; i++) {
        MenuItem *item = &menu->items[i];
        visitor(item, context);
        if (item->kind == ITEM_SUBMENU)
            visit(item->submenu, visitor, context, visited);
    }
}

void menu_visit(Menu *root, MenuVisitor visitor, void *context)
{
    Visited visited;
    visited.count = 0;
    visit(root, visitor, context, &visited);
}

static void reset_visitor(MenuItem *item, void *context)
{
    (void)context;
    if (!item->key)
        return;

    switch (item->kind) {
    case ITEM_TOGGLE: *item->toggle = item->toggle_default; break;
    case ITEM_SLIDER: *item->value = item->value_default; break;
    case ITEM_LIST:   *item->index = item->index_default; break;
    default: return;
    }
    if (item->on_change)
        item->on_change(item);
}

void menu_reset_defaults(Menu *root)
{
    menu_visit(root, reset_visitor, NULL);
}
