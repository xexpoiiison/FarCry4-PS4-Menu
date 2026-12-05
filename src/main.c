/* GoldHEN plugin entry point for the Far Cry 4 menu. */
#include "fc4_features.h"
#include "game.h"
#include "menu/menu.h"
#include "render/render.h"

#include <stdint.h>
#include <string.h>

#include <Common.h>
#include <orbis/_types/pad.h>
#include <orbis/libkernel.h>
#include <orbis/_types/pthread.h>

#define attr_public __attribute__((visibility("default")))
#define attr_module_hidden __attribute__((weak)) __attribute__((visibility("hidden")))

#define CONFIG_DIR  "/data/GoldHEN/fc4_menu"
/* Tried in order; the first that can be read (or, failing that, written) is used. */
#define CONFIG_PATHS CONFIG_DIR "/settings.ini;/data/fc4_menu_settings.ini;/user/data/fc4_menu_settings.ini"
#define STICK_CENTER 0x80

/*
 * The eboot's import slot for scePadReadState (IDA address, image base 0x400000).
 * It sits in the game's writable data segment, so the controller is hooked by
 * swapping this one pointer, the way Daybreak does it, instead of patching
 * libScePad's code.
 */
#define IDA_BASE           0x400000ULL
#define GOT_PAD_READ_STATE 0x3671AF0ULL
#define EBOOT_CODE_SIZE    0x304D198ULL
#define PAGE_MASK          0x3FFFULL
#define PROT_RW            (0x1 | 0x2)
#define START_ATTEMPTS     240     /* two minutes */
#define START_WAIT_US      500000

attr_public const char *g_pluginName = "fc4_menu";
attr_public const char *g_pluginDesc = "Far Cry 4 1.08 single-player menu";
attr_public const char *g_pluginAuth = "XeX Poiiison";
attr_public uint32_t g_pluginVersion = 0x00000095; /* 0.9.5 */

typedef int32_t (*PadReadState_t)(int32_t handle, OrbisPadData *data);

static PadReadState_t g_pad_original;
static volatile uint64_t *g_pad_slot;
static int g_hooked;
static uint64_t g_base;
static OrbisPthread g_start_thread;
static volatile int g_stop_start;
static uint32_t g_last_buttons;
static MenuState g_menu;

static const struct {
    uint32_t pad;
    uint32_t menu;
} k_buttons[] = {
    { ORBIS_PAD_BUTTON_UP,        MENU_BTN_UP },
    { ORBIS_PAD_BUTTON_DOWN,      MENU_BTN_DOWN },
    { ORBIS_PAD_BUTTON_LEFT,      MENU_BTN_LEFT },
    { ORBIS_PAD_BUTTON_RIGHT,     MENU_BTN_RIGHT },
    { ORBIS_PAD_BUTTON_CROSS,     MENU_BTN_CROSS },
    { ORBIS_PAD_BUTTON_CIRCLE,    MENU_BTN_CIRCLE },
    { ORBIS_PAD_BUTTON_SQUARE,    MENU_BTN_SQUARE },
    { ORBIS_PAD_BUTTON_TRIANGLE,  MENU_BTN_TRIANGLE },
    { ORBIS_PAD_BUTTON_L1,        MENU_BTN_L1 },
    { ORBIS_PAD_BUTTON_R1,        MENU_BTN_R1 },
    { ORBIS_PAD_BUTTON_L2,        MENU_BTN_L2 },
    { ORBIS_PAD_BUTTON_R2,        MENU_BTN_R2 },
    { ORBIS_PAD_BUTTON_L3,        MENU_BTN_L3 },
    { ORBIS_PAD_BUTTON_R3,        MENU_BTN_R3 },
    { ORBIS_PAD_BUTTON_OPTIONS,   MENU_BTN_OPTIONS },
    { ORBIS_PAD_BUTTON_TOUCH_PAD, MENU_BTN_TOUCHPAD },
};

static uint32_t to_menu_buttons(uint32_t pad)
{
    uint32_t buttons = 0;
    for (unsigned i = 0; i < sizeof(k_buttons) / sizeof(k_buttons[0]); i++) {
        if (pad & k_buttons[i].pad)
            buttons |= k_buttons[i].menu;
    }
    return buttons;
}

static int32_t pad_read_state_hook(int32_t handle, OrbisPadData *data)
{
    int32_t result = g_pad_original(handle, data);
    if (result != 0 || !data)
        return result;

    uint32_t buttons = to_menu_buttons(data->buttons);
    bool was_open = g_menu.open;
    bool consumed = menu_update(&g_menu, buttons);

    uint32_t pressed = buttons & ~g_last_buttons;
    g_last_buttons = buttons;
    if (was_open && g_menu.open && pressed == MENU_BTN_TOUCHPAD && buttons == MENU_BTN_TOUCHPAD) {
        uint32_t frames, drawn;
        const char *layer = features_next_layer(&g_menu, render_layer_count());
        render_counters(&frames, &drawn);
        render_message("%s\nframe hook %u, drawn %u", layer, (unsigned)frames, (unsigned)drawn);
    }
    if (g_menu.open != was_open) {
        /* Says the combo worked even when the panel is not drawing yet. */
        uint32_t frames, drawn;
        render_counters(&frames, &drawn);
        render_message("FC4 Menu %s\n%s, HUD layers %d, frame hook %u",
                       g_menu.open ? "opened" : "closed", render_status(), render_layer_count(),
                       (unsigned)frames);
    }
    features_input(buttons, ((float)data->leftStick.x - STICK_CENTER) / 127.0f,
                   ((float)data->leftStick.y - STICK_CENTER) / 127.0f);
    features_tick(&g_menu);
    if (g_hooked) {
        const char *notice = features_take_notice();
        if (notice)
            render_message("%s", notice);
    }

    MenuTheme theme;
    memset(&theme, 0, sizeof(theme)); /* render.c compares themes byte for byte */
    features_theme(&theme);
    render_frame(&g_menu, &theme);

    if (consumed) {
        data->buttons = 0;
        data->analogButtons.l2 = 0;
        data->analogButtons.r2 = 0;
        if (features_block_sticks()) {
            data->leftStick.x = data->leftStick.y = STICK_CENTER;
            data->rightStick.x = data->rightStick.y = STICK_CENTER;
        }
    }
    return result;
}

static bool write_slot(volatile uint64_t *slot, uint64_t value)
{
    void *page = (void *)((uintptr_t)slot & ~(uintptr_t)PAGE_MASK);
    if (sceKernelMprotect(page, PAGE_MASK + 1, PROT_RW) != 0)
        return false;
    *slot = value;
    return *slot == value;
}

static bool hook_pad(uint64_t base)
{
    volatile uint64_t *slot = (volatile uint64_t *)(base + (GOT_PAD_READ_STATE - IDA_BASE));
    uint64_t current = *slot;

    /* GoldHEN starts plugins before the game is linked. Until the loader has
     * filled this slot, anything written here would be overwritten, so wait. */
    bool in_eboot = current >= base && current < base + EBOOT_CODE_SIZE;
    if (!current || in_eboot)
        return false;
    g_pad_original = (PadReadState_t)(uintptr_t)current;

    g_pad_slot = slot;
    if (!write_slot(slot, (uint64_t)(uintptr_t)&pad_read_state_hook)) {
        g_pad_slot = NULL;
        return false;
    }
    return true;
}

/*
 * GoldHEN starts plugins before the game is linked, so the hooks go in from a
 * thread once the loader has filled the import slot and the vtables. Daybreak
 * waits the same way.
 */
static void *start_thread(void *unused)
{
    (void)unused;
    for (int attempt = 0; attempt < START_ATTEMPTS && !g_stop_start; attempt++) {
        if (hook_pad(g_base)) {
            g_hooked = 1;
            if (!render_init(g_base))
                klog("[fc4_menu] in-game drawing off: %s\n", render_status());
            features_set_draw_status(render_status());
            const char *notice = features_take_notice();
            render_message("FC4 Menu loaded\nPress L3 + R3 to open%s%s", notice ? "\n" : "", notice ? notice : "");
            return NULL;
        }
        sceKernelUsleep(START_WAIT_US);
    }
    if (!g_stop_start)
        render_message("FC4 Menu: could not hook the controller");
    return NULL;
}

int32_t attr_public plugin_load(int32_t argc, const char *argv[])
{
    struct proc_info info;
    if (sys_sdk_proc_info(&info) != 0) {
        klog("[fc4_menu] could not read process info\n");
        return 0;
    }

    if (!game_init(info.base_address)) {
        klog("[fc4_menu] unsupported eboot: title %s version %s\n", info.titleid, info.version);
        render_message("FC4 Menu: this game build is not supported (needs 1.08)");
        return 0;
    }

    sceKernelMkdir(CONFIG_DIR, 0777);
    features_init(&g_menu, CONFIG_PATHS);

    g_base = info.base_address;
    g_stop_start = 0;
    if (scePthreadCreate(&g_start_thread, NULL, start_thread, NULL, "fc4_menu_start") != 0)
        render_message("FC4 Menu: could not start");
    return 0;
}

int32_t attr_public plugin_unload(int32_t argc, const char *argv[])
{
    g_stop_start = 1;
    if (g_start_thread)
        scePthreadJoin(g_start_thread, NULL);
    if (g_hooked) {
        write_slot(g_pad_slot, (uint64_t)(uintptr_t)g_pad_original);
        g_hooked = 0;
    }
    render_shutdown();
    return 0;
}

int32_t attr_module_hidden module_start(int64_t argc, const void *args)
{
    return 0;
}

int32_t attr_module_hidden module_stop(int64_t argc, const void *args)
{
    return 0;
}
