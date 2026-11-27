/* GoldHEN plugin entry point for the Far Cry 4 menu. */
#include "fc4_features.h"
#include "game.h"
#include "menu/menu.h"
#include "render/render.h"

#include <stdint.h>
#include <string.h>

#include <Common.h>
#include <orbis/_types/pad.h>

#define attr_public __attribute__((visibility("default")))
#define attr_module_hidden __attribute__((weak)) __attribute__((visibility("hidden")))

#define CONFIG_DIR  "/data/GoldHEN/fc4_menu"
#define CONFIG_PATH CONFIG_DIR "/settings.ini"
#define STICK_CENTER 0x80

attr_public const char *g_pluginName = "fc4_menu";
attr_public const char *g_pluginDesc = "Far Cry 4 1.08 single-player menu";
attr_public const char *g_pluginAuth = "XeX Poiiison";
attr_public uint32_t g_pluginVersion = 0x00000030; /* 0.30 */

int32_t (*scePadReadState)(int32_t handle, OrbisPadData *data);

HOOK_INIT(scePadReadState);

static int g_hooked;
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

int32_t scePadReadState_hook(int32_t handle, OrbisPadData *data)
{
    int32_t result = HOOK_CONTINUE(scePadReadState,
                                   int32_t (*)(int32_t, OrbisPadData *),
                                   handle, data);
    if (result != 0 || !data)
        return result;

    bool consumed = menu_update(&g_menu, to_menu_buttons(data->buttons));
    features_tick(&g_menu);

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
    features_init(&g_menu, CONFIG_PATH);

    if (!render_init(info.base_address))
        klog("[fc4_menu] in-game drawing off: %s\n", render_status());
    features_set_draw_status(render_status());

    int module = 0;
    sys_dynlib_load_prx("libScePad.sprx", &module);
    sys_dynlib_dlsym(module, "scePadReadState", &scePadReadState);
    if (!scePadReadState) {
        render_message("FC4 Menu: could not hook the controller");
        return 0;
    }

    HOOK32(scePadReadState);
    g_hooked = 1;
    render_message("FC4 Menu loaded\nOpen it from a single-player game");
    return 0;
}

int32_t attr_public plugin_unload(int32_t argc, const char *argv[])
{
    if (g_hooked) {
        UNHOOK(scePadReadState);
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
