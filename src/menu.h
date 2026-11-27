/* Controller-driven menu shown through system notifications. */
#pragma once

#include <stdint.h>

void menu_notify(const char *format, ...);

/*
 * Feed one controller sample. Returns non-zero when the menu consumed the
 * input and the game should not see it.
 */
int menu_update(uint32_t buttons);
