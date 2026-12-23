// Shakes the game's camera and the gamepad.
#pragma once
#include <algorithm>
#include <cmath>
#include <iterator>
#include "game/vicehook.h"

namespace game {

constexpr uint32_t joaat(const char* s) {  // how the game turns a name into a number
    uint32_t h = 0;
    for (; *s; ++s) {
        h += uint8_t(*s >= 'A' && *s <= 'Z' ? *s + 32 : *s);
        h += h << 10;
        h ^= h >> 6;
    }
    h += h << 3;
    h ^= h >> 11;
    return h + (h << 15);
}
static_assert(joaat("INPUT_VEH_FLY_THROTTLE_UP") == FLY_UP);

class Shaker {
public:
    void init() {
        camera_ = nativeExists(SHAKE_GAMEPLAY_CAM) && nativeExists(SET_GAMEPLAY_CAM_SHAKE_AMPLITUDE) &&
                  nativeExists(STOP_GAMEPLAY_CAM_SHAKING) && nativeExists(IS_GAMEPLAY_CAM_SHAKING);
        pad_ = nativeExists(SET_CONTROL_SHAKE) && nativeExists(IS_USING_KEYBOARD_AND_MOUSE);
        if (!camera_ || !pad_)
            log("vibration: this game version can't shake the %s", camera_ ? "gamepad"
                                                                   : pad_  ? "camera"
                                                                           : "camera or the gamepad");
        if (camera_ && yes(IS_GAMEPLAY_CAM_SHAKING))
            call<uint64_t>(STOP_GAMEPLAY_CAM_SHAKING, 1);  // ours, from before a reload
    }
    void enter() {  // the names get another chance
        if (known_) return;
        name_ = 0;
        rounds_ = 0;
    }
    // Once a frame, 0..1 and more.
    void tick(double camera, double pad, DWORD now) {
        shakeCamera(camera * kCamera, now);
        shakePad(pad, now);
    }
    void stop() {
        if (ours_) call<uint64_t>(STOP_GAMEPLAY_CAM_SHAKING, 1);
        ours_ = false;
        if (buzzing_ && nativeExists(STOP_CONTROL_SHAKE)) call<uint64_t>(STOP_CONTROL_SHAKE, 0);
        buzzing_ = false;
    }

private:
    static constexpr double kCamera = 0.2;  // at the game's full strength nothing can be read any more
    // The names GTA V had. Which of them this game knows is found out by asking whether the camera shakes afterwards.
    static constexpr const char* kNames[] = {"ROAD_VIBRATION_SHAKE", "VIBRATE_SHAKE", "SKY_DIVING_SHAKE", "HAND_SHAKE"};
    bool camera_ = false, pad_ = false, ours_ = false, known_ = false, buzzing_ = false, toldPad_ = false;
    int name_ = 0, rounds_ = 0;
    DWORD checkAt_ = 0, nextTry_ = 0, nextBuzz_ = 0, still_ = 0;

    void shakeCamera(double v, DWORD now) {
        if (!camera_ || rounds_ >= 2) return;
        if (v > 0.004) still_ = now;
        if (!ours_) {
            if (v <= 0.004 || !due(now, nextTry_)) return;
            nextTry_ = now + 500;
            if (yes(IS_GAMEPLAY_CAM_SHAKING)) return;  // the game's own, an explosion: not ours to change
            call<uint64_t>(SHAKE_GAMEPLAY_CAM, joaat(kNames[name_]), float(v));
            ours_ = true;
            checkAt_ = now + 200;
            return;
        }
        if (now - still_ > 700) {
            call<uint64_t>(STOP_GAMEPLAY_CAM_SHAKING, 0);
            ours_ = false;
            return;
        }
        call<uint64_t>(SET_GAMEPLAY_CAM_SHAKE_AMPLITUDE, float(std::max(v, 0.0)));
        if (!due(now, checkAt_)) return;
        checkAt_ = now + 500;
        const bool shakes = yes(IS_GAMEPLAY_CAM_SHAKING);
        if (shakes && !known_) {
            known_ = true;
            log("vibration: the camera shakes with %s", kNames[name_]);
        }
        if (shakes) return;
        ours_ = false;  // over, or it never began
        nextTry_ = now;
        if (known_) return;
        log("vibration: the camera doesn't know %s", kNames[name_]);
        if (++name_ < int(std::size(kNames))) return;
        name_ = 0;
        if (++rounds_ >= 2) log("vibration: the camera can't be shaken here");
    }
    void shakePad(double v, DWORD now) {
        if (!pad_ || !due(now, nextBuzz_)) return;
        nextBuzz_ = now + 80;
        const int strength = int(std::lround(255 * std::clamp(v, 0.0, 1.0)));
        if (strength < 8 || yes(IS_USING_KEYBOARD_AND_MOUSE, 0)) return;
        call<uint64_t>(SET_CONTROL_SHAKE, 0, 120, strength);  // a little longer than until the next one
        buzzing_ = true;
        if (!toldPad_) log("vibration: the gamepad, strength %d of 255", strength);
        toldPad_ = true;
    }
};

}  // namespace game
