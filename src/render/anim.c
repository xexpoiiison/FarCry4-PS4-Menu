#include "anim.h"

#include <stdio.h>
#include <string.h>

#define OPEN_SECONDS   0.22f  /* panel fades and slides in */
#define CLOSE_SECONDS  0.15f
#define PAGE_SECONDS   0.45f  /* rows cascade in */
#define TOGGLE_SECONDS 0.18f  /* switch knob travel */
#define CURSOR_RATE    20.0f  /* selection bar follows at this rate per second */
#define PULSE_SECONDS  1.8f   /* one breath of the selection glow */
#define SETTLED        0.002f

static float approach(float value, float target, float step)
{
    if (value < target)
        return value + step < target ? value + step : target;
    return value - step > target ? value - step : target;
}

static float absf(float value)
{
    return value < 0.0f ? -value : value;
}

void animator_reset(MenuAnimator *animator)
{
    memset(animator, 0, sizeof(*animator));
    draw_anim_rest(&animator->now);
    animator->now.open = 0.0f;
    animator->now.cursor = 0.0f;
    animator->now.page = 1.0f;
    for (int i = 0; i < MENU_MAX_ROWS; i++)
        animator->now.toggles[i] = 0.0f;
}

static int selected_row(const MenuView *view)
{
    for (int i = 0; i < view->row_count; i++)
        if (view->rows[i].selected)
            return i;
    return 0;
}

static float toggle_target(const MenuView *view, int i)
{
    return i < view->row_count && view->rows[i].checked ? 1.0f : 0.0f;
}

bool animator_step(MenuAnimator *animator, const MenuView *view, bool open, float dt)
{
    DrawAnim *now = &animator->now;
    if (dt < 0.0f)
        dt = 0.0f;
    if (dt > 0.1f)
        dt = 0.1f;
    int selected = selected_row(view);

    /* A new page (or opening from nothing): rows cascade in, the bar and
     * switches start where they belong. */
    char page[MENU_LONG_TEXT];
    snprintf(page, sizeof(page), "%s", view->path);
    bool new_page = strcmp(page, animator->page) != 0 || (open && now->open <= 0.0f);
    if (new_page && open) {
        snprintf(animator->page, sizeof(animator->page), "%s", page);
        now->page = 0.0f;
        now->cursor = (float)selected;
        for (int i = 0; i < MENU_MAX_ROWS; i++)
            now->toggles[i] = toggle_target(view, i);
    }

    float open_target = open ? 1.0f : 0.0f;
    now->open = approach(now->open, open_target, dt / (open ? OPEN_SECONDS : CLOSE_SECONDS));
    now->page = approach(now->page, 1.0f, dt / PAGE_SECONDS);

    /* Exponential follow, steady at any frame rate. */
    float k = dt * CURSOR_RATE;
    float follow = 1.0f - 1.0f / (1.0f + k + 0.5f * k * k);
    now->cursor += ((float)selected - now->cursor) * follow;
    if (absf(now->cursor - selected) < SETTLED)
        now->cursor = (float)selected;

    bool moving = now->open != open_target || now->page < 1.0f || now->cursor != (float)selected;
    for (int i = 0; i < MENU_MAX_ROWS; i++) {
        float target = toggle_target(view, i);
        now->toggles[i] = approach(now->toggles[i], target, dt / TOGGLE_SECONDS);
        if (now->toggles[i] != target)
            moving = true;
    }

    animator->phase += dt / PULSE_SECONDS;
    if (animator->phase >= 1.0f)
        animator->phase -= (float)(int)animator->phase;
    float tri = animator->phase < 0.5f ? animator->phase * 2.0f : 2.0f - animator->phase * 2.0f;
    now->pulse = tri * tri * (3.0f - 2.0f * tri); /* smoothstep, so it breathes */

    return moving;
}
