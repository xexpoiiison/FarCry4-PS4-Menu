/* Saves and loads every menu item that has a key. See config.h. */
#include "config.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

typedef struct {
    FILE *file;
    int count;
} SaveContext;

static void save_item(MenuItem *item, void *context)
{
    SaveContext *save = context;
    if (!item->key)
        return;

    switch (item->kind) {
    case ITEM_TOGGLE:
        fprintf(save->file, "%s=%d\n", item->key, *item->toggle ? 1 : 0);
        break;
    case ITEM_SLIDER:
        fprintf(save->file, "%s=%.4f\n", item->key, (double)*item->value);
        break;
    case ITEM_LIST:
        if (*item->index >= 0 && *item->index < item->option_count)
            fprintf(save->file, "%s=%s\n", item->key, item->options[*item->index]);
        break;
    default:
        return;
    }
    save->count++;
}

int config_save(Menu *root, const char *path)
{
    FILE *file = fopen(path, "w");
    if (!file)
        return -1;

    SaveContext save = { file, 0 };
    fprintf(file, "# FC4 Menu settings\n");
    menu_visit(root, save_item, &save);
    fclose(file);
    return save.count;
}

typedef struct {
    const char *key;
    const char *value;
    bool applied;
} LoadContext;

static void load_item(MenuItem *item, void *context)
{
    LoadContext *load = context;
    if (load->applied || !item->key || strcmp(item->key, load->key) != 0)
        return;

    char *end = NULL;
    switch (item->kind) {
    case ITEM_TOGGLE: {
        long value = strtol(load->value, &end, 10);
        if (end == load->value || (value != 0 && value != 1))
            return;
        *item->toggle = value == 1;
        break;
    }
    case ITEM_SLIDER: {
        float value = strtof(load->value, &end);
        if (end == load->value || value != value)
            return;
        if (value < item->min)
            value = item->min;
        if (value > item->max)
            value = item->max;
        *item->value = value;
        break;
    }
    case ITEM_LIST: {
        int found = -1;
        for (int i = 0; i < item->option_count; i++) {
            if (strcmp(item->options[i], load->value) == 0) {
                found = i;
                break;
            }
        }
        if (found < 0)
            return;
        *item->index = found;
        break;
    }
    default:
        return;
    }

    load->applied = true;
    if (item->on_change)
        item->on_change(item);
}

static char *trim(char *text)
{
    while (*text == ' ' || *text == '\t')
        text++;
    size_t length = strlen(text);
    while (length > 0 && (text[length - 1] == '\n' || text[length - 1] == '\r' ||
                          text[length - 1] == ' ' || text[length - 1] == '\t'))
        text[--length] = '\0';
    return text;
}

int config_load(Menu *root, const char *path)
{
    FILE *file = fopen(path, "r");
    if (!file)
        return -1;

    char line[256];
    int count = 0;
    while (fgets(line, sizeof(line), file)) {
        char *text = trim(line);
        if (text[0] == '\0' || text[0] == '#')
            continue;

        char *equals = strchr(text, '=');
        if (!equals)
            continue;
        *equals = '\0';

        LoadContext load = { trim(text), trim(equals + 1), false };
        menu_visit(root, load_item, &load);
        if (load.applied)
            count++;
    }

    fclose(file);
    return count;
}
