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
        if (!read_) log("gamepad: this ViceHook can't read it, the sticks come through the game");
    }
    void tick() {
        const bool was = there;
        now = {};
        there = read_ && read_(&now);
        if (there != was) log("gamepad: %s", there ? "connected" : "gone");
        if (!there || GetForegroundWindow() != gameWindow()) now = {};  // you are in another program
    }

private:
    using Read = BOOL (*)(pad::State*);
    Read read_ = nullptr;
};

}  // namespace game
