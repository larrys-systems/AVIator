// Reads the gamepad through ViceHook: Xbox pads, and every other pad VODKA itself reads.
#pragma once
#include "flight/gamepad.h"
#include "game/vicehook.h"
#include "game/window.h"

namespace game {

class PadReader {
public:
    bool there = false;  // a pad is connected and can be read
    pad::State now;

    void init() {  // looked up: older versions of ViceHook don't have it, and the plugin still has to load
        if (HMODULE hook = GetModuleHandleW(L"ViceHook.dll"))
            read_ = reinterpret_cast<Read>(reinterpret_cast<void*>(GetProcAddress(hook, "getPadState")));
        if (HMODULE hook = GetModuleHandleW(L"ViceHook.dll"))
            hold_ = reinterpret_cast<Hold>(reinterpret_cast<void*>(GetProcAddress(hook, "holdGamePad")));
        GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT,
                           reinterpret_cast<LPCWSTR>(&kSelf), &self_);
        if (!read_) log("gamepad: this ViceHook can't read it, the sticks come through the game");
    }
    void tick() {
        const bool was = there;
        now = {};
        there = read_ && read_(&now);
        if (there != was) log("gamepad: %s", there ? "connected" : "gone");
        if (!there || GetForegroundWindow() != gameWindow()) now = {};  // you are in another program
    }

    // Keeps the right stick from the game's camera for this frame. ViceHook can do that since 0.31.
    void holdRightStick() {
        if (hold_ && self_) hold_(self_, "AVIator", 0x80000);
    }

private:
    using Hold = BOOL (*)(HMODULE, const char*, uint32_t);
    static inline const char kSelf = 0;  // an address in this plugin
    Hold hold_ = nullptr;
    HMODULE self_ = nullptr;
    using Read = BOOL (*)(pad::State*);
    Read read_ = nullptr;
};

}  // namespace game
