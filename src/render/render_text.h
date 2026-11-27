/* Turns a MenuView into plain text. Pure C, unit tested on the build machine. */
#pragma once

#include "../menu/menu.h"

#include <stddef.h>

/* Writes the whole view as lines of text. Always NUL-terminates. */
void render_view_text(const MenuView *view, char *out, size_t size);
