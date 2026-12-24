// AVIator.asi: helicopter physics for GTA 6 (GTA VI), a plugin for ViceHook 0.3.2 and newer.
// No game files are changed. game/memory.h reads two lists of the game, game/tank.h writes the fuel. The game's code is
// changed in memory in two places, only for first person: game/pilot_camera.h.
#include "plugin/plugin.h"

static Plugin g_plugin;

static void onKey(DWORD key, WORD, BYTE, BOOL, BOOL, BOOL wasDown, BOOL isUp) {
    if (isUp || !wasDown) g_plugin.keys.push(int(key), !isUp);
}

BOOL APIENTRY DllMain(HMODULE module, DWORD why, LPVOID) {
    if (why == DLL_PROCESS_ATTACH) {
        DisableThreadLibraryCalls(module);
        keyboardHandlerRegister(onKey);
        scriptRegister(module, [] { g_plugin.run(); });
    } else if (why == DLL_PROCESS_DETACH) {
        keyboardHandlerUnregister(onKey);
        scriptUnregister(module);
        g_plugin.unload();
    }
    return TRUE;
}
