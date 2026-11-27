/* GoldHEN plugin entry point for the Far Cry 4 menu. */
#include "game.h"
#include "menu.h"

#include <stdint.h>

#include <Common.h>
#include <orbis/_types/pad.h>

#define attr_public __attribute__((visibility("default")))
#define attr_module_hidden __attribute__((weak)) __attribute__((visibility("hidden")))

attr_public const char *g_pluginName = "fc4_menu";
attr_public const char *g_pluginDesc = "Far Cry 4 1.08 single-player menu";
attr_public const char *g_pluginAuth = "XeX Poiiison";
attr_public uint32_t g_pluginVersion = 0x00000010; /* 0.10 */

int32_t (*scePadReadState)(int32_t handle, OrbisPadData *data);

HOOK_INIT(scePadReadState);

static int g_hooked;

int32_t scePadReadState_hook(int32_t handle, OrbisPadData *data)
{
    int32_t result = HOOK_CONTINUE(scePadReadState,
                                   int32_t (*)(int32_t, OrbisPadData *),
                                   handle, data);

    if (result == 0 && data && menu_update(data->buttons))
        data->buttons = 0;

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
        menu_notify("FC4 Menu: this game build is not supported (needs 1.08)");
        return 0;
    }

    int module = 0;
    sys_dynlib_load_prx("libScePad.sprx", &module);
    sys_dynlib_dlsym(module, "scePadReadState", &scePadReadState);
    if (!scePadReadState) {
        menu_notify("FC4 Menu: could not hook the controller");
        return 0;
    }

    HOOK32(scePadReadState);
    g_hooked = 1;
    menu_notify("FC4 Menu loaded\nL1 + R1 + D-pad Up to open");
    return 0;
}

int32_t attr_public plugin_unload(int32_t argc, const char *argv[])
{
    if (g_hooked) {
        UNHOOK(scePadReadState);
        g_hooked = 0;
    }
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
