// Reads the gamepad through ViceHook: Xbox pads, and every other pad VODKA itself reads.
#pragma once
#include <iterator>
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

    // LB opens the game's weapon wheel, in a helicopter too. Every frame that LB is ours, so it never sees the press.
    void hideWheel() {
        static constexpr struct {
            const char* name;
            bool wheel;  // false: only looked at, for the log
        } kActions[] = {{"INPUT_OPEN_WHEEL_MENU", true},
                        {"INPUT_WEAPON_WHEEL", true},
                        {"INPUT_NEXT_WEAPON", false},
                        {"INPUT_PREV_WEAPON", false},
                        {"INPUT_VEH_FLY_SELECT_PREV_WEAPON", false},
                        {"INPUT_VEH_OPEN_VEHICLE_MENU", false},
                        {"INPUT_SCRIPT_LB", false}};
        const bool down = (now.buttons & pad::LB) != 0;
        if (down && nativeExists(IS_CONTROL_PRESSED))
            for (size_t i = 0; i < std::size(kActions); ++i)
                if (!(told_ >> i & 1) && yes(IS_CONTROL_PRESSED, 0, joaat(kActions[i].name))) {
                    told_ |= 1u << i;
                    log("gamepad: with LB the game has %s", kActions[i].name);
                }
        if (!nativeExists(DISABLE_CONTROL_ACTION)) return;
        for (const auto& a : kActions)
            if (a.wheel)
                for (int pad = 0; pad < 3; ++pad) call<uint64_t>(DISABLE_CONTROL_ACTION, pad, joaat(a.name), 1);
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
    uint32_t told_ = 0;
    using Read = BOOL (*)(pad::State*);
    Read read_ = nullptr;
};

}  // namespace game
