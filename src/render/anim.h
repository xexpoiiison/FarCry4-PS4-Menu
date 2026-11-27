/*
 * Moves the menu's animations (DrawAnim) towards its current state, frame by
 * frame: the panel sliding and fading in and out, the selection bar gliding
 * between rows, rows cascading in on a new page, switches sliding, and a slow
 * pulse on the selection. Pure C, unit tested on the build machine.
 */
#pragma once

#include "drawlist.h"

#include <stdbool.h>

typedef struct {
    DrawAnim now;
    char page[MENU_LONG_TEXT];  /* which page the rows belong to */
    float phase;                /* drives the pulse */
} MenuAnimator;

void animator_reset(MenuAnimator *animator);

/* One step of dt seconds towards view (the last open view while closing).
 * Returns true while something is still moving. */
bool animator_step(MenuAnimator *animator, const MenuView *view, bool open, float dt);
