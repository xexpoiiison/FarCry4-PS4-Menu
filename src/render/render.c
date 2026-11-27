/* Picks the backends and feeds the in-game one with fresh layouts. */
#include "render.h"
#include "render_internal.h"

#include "anim.h"

#include <orbis/libkernel.h>

#include <string.h>

static bool g_engine_ready;
static DrawExchange g_exchange;
static const char *g_status = "Not started";

static MenuAnimator g_animator;
static MenuView g_last_view;   /* kept so the menu can animate out after closing */
static bool g_laid_visible;
static uint64_t g_last_time;

bool render_init(uint64_t base_address)
{
    draw_exchange_init(&g_exchange);
    animator_reset(&g_animator);
    g_engine_ready = hud_init(base_address, &g_exchange, &g_status);
    return g_engine_ready;
}

void render_shutdown(void)
{
    if (g_engine_ready)
        hud_shutdown();
    g_engine_ready = false;
}

void render_counters(uint32_t *frames, uint32_t *drawn)
{
    *frames = *drawn = 0;
    if (g_engine_ready)
        hud_counters(frames, drawn);
}

int render_layer_count(void)
{
    return g_engine_ready ? hud_layer_count() : 0;
}

const char *render_status(void)
{
    return g_status;
}

static void publish(const MenuView *view, const MenuTheme *theme, bool visible)
{
    DrawList *list = draw_exchange_back(&g_exchange);
    if (visible) {
        DrawMetrics metrics = {
            .text_scale = theme->text_scale,
            .row_height = theme->row_height,
            .text_offset_y = theme->text_offset_y,
            .backgrounds = theme->backgrounds,
        };
        draw_layout(view, theme, &metrics, &g_animator.now, list);
    } else {
        list->count = 0;
        list->visible = false;
    }
    list->coords = (uint8_t)theme->coords;
    list->layer = (uint8_t)theme->layer;
    draw_exchange_publish(&g_exchange);
    g_laid_visible = visible && list->visible;
}

void render_frame(const MenuState *state, const MenuTheme *theme)
{
    bool game = g_engine_ready && theme->renderer != RENDER_NOTIFY;
    bool notify = !g_engine_ready || theme->renderer != RENDER_GAME;

    notify_frame(state, notify);

    if (!g_engine_ready)
        return;

    /* Seconds since the last call, for frame-rate independent animation. */
    uint64_t time = sceKernelGetProcessTime();
    float dt = g_last_time ? (float)(time - g_last_time) / 1000000.0f : 0.0f;
    g_last_time = time;

    bool open = game && state->open;
    if (open)
        menu_build_view(state, &g_last_view);
    animator_step(&g_animator, &g_last_view, open, dt);

    /* Re-laid out every frame while shown: the selection breathes and rows move. */
    bool visible = game && (open || g_animator.now.open > 0.0f);
    if (visible || g_laid_visible)
        publish(&g_last_view, theme, visible);
}
