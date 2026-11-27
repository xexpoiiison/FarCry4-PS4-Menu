/* Picks the backends and feeds the in-game one with fresh layouts. */
#include "render.h"
#include "render_internal.h"

#include <string.h>

/* Live rows (position, session) are re-laid out this often while open. */
#define RELAYOUT_TICKS 10

static bool g_engine_ready;
static DrawExchange g_exchange;
static const char *g_status = "Not started";

static uint32_t g_laid_revision = UINT32_MAX;
static MenuTheme g_laid_theme;
static bool g_laid_visible;
static int g_relayout;

bool render_init(uint64_t base_address)
{
    draw_exchange_init(&g_exchange);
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

static void publish_layout(const MenuState *state, const MenuTheme *theme, bool visible)
{
    DrawExchange *exchange = &g_exchange;
    DrawList *list = draw_exchange_back(exchange);

    if (visible) {
        MenuView view;
        menu_build_view(state, &view);
        DrawMetrics metrics = {
            .text_scale = theme->text_scale,
            .row_height = theme->row_height,
            .text_offset_y = theme->text_offset_y,
            .backgrounds = theme->backgrounds,
        };
        draw_layout(&view, theme, &metrics, list);
    } else {
        list->count = 0;
        list->visible = false;
    }
    list->coords = (uint8_t)theme->coords;
    list->layer = (uint8_t)theme->layer;
    draw_exchange_publish(exchange);

    g_laid_revision = state->revision;
    memcpy(&g_laid_theme, theme, sizeof(g_laid_theme)); /* callers zero the padding */
    g_laid_visible = visible;
    g_relayout = RELAYOUT_TICKS;
}

void render_frame(const MenuState *state, const MenuTheme *theme)
{
    bool game = g_engine_ready && theme->renderer != RENDER_NOTIFY;
    bool notify = !g_engine_ready || theme->renderer != RENDER_GAME;

    notify_frame(state, notify);

    if (!g_engine_ready)
        return;

    bool visible = game && state->open;
    bool changed = visible != g_laid_visible ||
                   state->revision != g_laid_revision ||
                   memcmp(theme, &g_laid_theme, sizeof(*theme)) != 0;

    if (changed || (visible && --g_relayout <= 0))
        publish_layout(state, theme, visible);
}
