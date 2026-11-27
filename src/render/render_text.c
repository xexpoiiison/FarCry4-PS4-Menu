/* Turns a MenuView into plain text. */
#include "render_text.h"

#include <stdarg.h>
#include <stdio.h>
#include <string.h>

#define BAR_WIDTH 10

typedef struct {
    char *out;
    size_t size;
    size_t used;
} Writer;

static void put(Writer *w, const char *format, ...)
{
    if (w->used + 1 >= w->size)
        return;

    va_list args;
    va_start(args, format);
    int written = vsnprintf(w->out + w->used, w->size - w->used, format, args);
    va_end(args);

    if (written < 0)
        return;
    w->used += (size_t)written;
    if (w->used >= w->size)
        w->used = w->size - 1;
}

static void bar(char *out, float fraction)
{
    int filled = (int)(fraction * BAR_WIDTH + 0.5f);
    if (filled < 0)
        filled = 0;
    if (filled > BAR_WIDTH)
        filled = BAR_WIDTH;

    out[0] = '[';
    for (int i = 0; i < BAR_WIDTH; i++)
        out[1 + i] = i < filled ? '#' : '-';
    out[1 + BAR_WIDTH] = ']';
    out[2 + BAR_WIDTH] = '\0';
}

static void row_text(Writer *w, const MenuRow *row)
{
    const char *marker = row->selected ? "> " : "  ";

    if (row->kind == ITEM_INFO) {
        if (row->value[0])
            put(w, "  %s: %s\n", row->label, row->value);
        else
            put(w, "  %s\n", row->label);
        return;
    }

    char extra[BAR_WIDTH + 3] = "";
    if (row->kind == ITEM_SLIDER)
        bar(extra, row->fraction);
    else if (row->confirm_progress > 0.0f)
        bar(extra, row->confirm_progress);

    const char *unavailable = row->available ? "" : " (locked)";

    switch (row->kind) {
    case ITEM_SUBMENU:
        put(w, "%s%s >%s\n", marker, row->label, unavailable);
        break;
    case ITEM_TOGGLE:
        put(w, "%s%s [%s]%s\n", marker, row->label, row->checked ? "X" : " ", unavailable);
        break;
    case ITEM_SLIDER:
        put(w, "%s%s %s %s%s\n", marker, row->label, extra, row->value, unavailable);
        break;
    case ITEM_LIST:
        put(w, "%s%s < %s >%s\n", marker, row->label, row->value, unavailable);
        break;
    case ITEM_ACTION:
        if (extra[0])
            put(w, "%s%s %s%s\n", marker, row->label, extra, unavailable);
        else if (row->value[0])
            put(w, "%s%s (%s)%s\n", marker, row->label, row->value, unavailable);
        else
            put(w, "%s%s%s\n", marker, row->label, unavailable);
        break;
    case ITEM_INFO:
        break;
    }
}

void render_view_text(const MenuView *view, char *out, size_t size)
{
    if (!out || size == 0)
        return;
    out[0] = '\0';

    Writer w = { out, size, 0 };
    put(&w, "%s  (%d/%d)\n", view->path, view->cursor + 1, view->total);
    if (view->more_above)
        put(&w, "  ...\n");
    for (int i = 0; i < view->row_count; i++)
        row_text(&w, &view->rows[i]);
    if (view->more_below)
        put(&w, "  ...\n");
    if (view->status[0])
        put(&w, "%s\n", view->status);
    else if (view->help[0])
        put(&w, "%s\n", view->help);

    /* Drop the final newline. */
    if (w.used > 0 && out[w.used - 1] == '\n')
        out[w.used - 1] = '\0';
}
