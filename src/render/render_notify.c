/* Fallback backend: the menu as PS4 system notifications. */
#include "render.h"
#include "render_internal.h"
#include "render_text.h"

#include <stdarg.h>
#include <stdbool.h>
#include <stdio.h>
#include <string.h>

#include <orbis/libkernel.h>

/*
 * Notifications queue up, so a new one is only sent once the view has stopped
 * changing for this many samples (about a quarter of a second). Scrolling fast
 * therefore produces one notification, not dozens.
 */
#define SETTLE_TICKS 15

/* Rows with live values (position, session) refresh this often while open. */
#define REFRESH_TICKS 600

static uint32_t g_drawn_revision = UINT32_MAX;
static uint32_t g_seen_revision = UINT32_MAX;
static int g_settle;
static int g_refresh;
static bool g_was_open;

void notify_send(const char *text)
{
    OrbisNotificationRequest request;
    memset(&request, 0, sizeof(request));
    request.type = NotificationRequest;
    request.targetId = -1;
    snprintf(request.message, sizeof(request.message), "%s", text);
    sceKernelSendNotificationRequest(0, &request, sizeof(request), 0);
}

void render_message(const char *format, ...)
{
    char text[256];
    va_list args;
    va_start(args, format);
    vsnprintf(text, sizeof(text), format, args);
    va_end(args);
    notify_send(text);
}

void notify_frame(const MenuState *state, bool enabled)
{
    if (!enabled || !state->open) {
        if (g_was_open && enabled)
            notify_send("FC4 Menu closed");
        g_was_open = false;
        g_drawn_revision = UINT32_MAX;
        g_seen_revision = UINT32_MAX;
        return;
    }

    if (!g_was_open) {
        g_was_open = true;
        g_settle = 0; /* draw on the first frame it opens */
        g_refresh = REFRESH_TICKS;
        g_seen_revision = state->revision;
    } else if (state->revision != g_seen_revision) {
        g_seen_revision = state->revision;
        g_settle = SETTLE_TICKS;
    } else if (g_settle > 0) {
        g_settle--;
    }

    if (--g_refresh <= 0) {
        g_refresh = REFRESH_TICKS;
        g_drawn_revision = UINT32_MAX;
    }

    if (g_settle > 0 || g_drawn_revision == state->revision)
        return;

    MenuView view;
    menu_build_view(state, &view);

    char text[1024];
    render_view_text(&view, text, sizeof(text));
    notify_send(text);
    g_drawn_revision = state->revision;
}
