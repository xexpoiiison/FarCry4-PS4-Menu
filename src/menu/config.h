/* Saves and loads every menu item that has a key, as "key=value" lines. */
#pragma once

#include "menu.h"

/* Returns the number of items written, or -1 if the file could not be opened. */
int config_save(Menu *root, const char *path);

/* Returns the number of items applied, or -1 if the file could not be opened. */
int config_load(Menu *root, const char *path);
