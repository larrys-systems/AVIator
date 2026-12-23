// The gamepad: sticks and triggers to flight controls, and what LB + RB with a button does. No game code: see
// tests/gamepad_test.cpp.
#pragma once
#include <cmath>
#include <cstdint>
#include "flight/flight.h"

namespace pad {

// As Windows and ViceHook give it. On a PlayStation pad A is cross, B is circle, LB and RB are L1 and R1.
struct State {
    uint16_t buttons = 0;
    uint8_t lt = 0, rt = 0;
    int16_t lx = 0, ly = 0, rx = 0, ry = 0;  // up and right are positive
};
static_assert(sizeof(State) == 12);

enum Button : uint16_t {
    Up = 0x0001,
    Down = 0x0002,
    Left = 0x0004,
    Right = 0x0008,
    LB = 0x0100,
    RB = 0x0200,
    A = 0x1000,
    B = 0x2000,
    X = 0x4000,
    Y = 0x8000,
};
constexpr uint16_t kNav = Up | Down | Left | Right | A | B;  // what ViceHook can keep from the game
constexpr uint16_t kBoth = LB | RB;

struct Axes {  // signs as in fl::Sense
    double up = 0, down = 0, pitch = 0, roll = 0, yaw = 0;
};

// deadzone: on top of the slack every stick has. curve: 0 straight, 1 very fine in the middle. Full stays full.
// stickPedals: the right stick turns the nose, by how far it is pushed, instead of LB and RB.
inline Axes axes(const State& s, double deadzone, double curve, bool stickPedals = false) {
    constexpr double kSlack = 0.08, kFull = 0.96;
    const auto part = [](double v, double from) { return fl::clamp((v - from) / (kFull - from), 0, 1); };
    Axes a;
    // Both directions together, so a stick pushed forward doesn't lose the little it leans to the side.
    const double x = std::max(s.lx / 32767.0, -1.0), y = std::max(s.ly / 32767.0, -1.0), out = std::hypot(x, y);
    const auto travel = [&](double v) {
        const double k = part(v, kSlack + fl::clamp(deadzone, 0, 0.5));
        return k * (1 - curve + curve * k * k);
    };
    const double k = travel(out);
    if (k > 0) {
        a.roll = x / out * k;
        a.pitch = -y / out * k;  // stick forward: nose down
    }
    a.up = part(s.rt / 255.0, 0.05);
    a.down = part(s.lt / 255.0, 0.05);
    if (stickPedals)
        a.yaw = (s.rx < 0 ? 1 : -1) * travel(std::fabs(s.rx / 32767.0));
    else
        a.yaw = ((s.buttons & LB) ? 1 : 0) - ((s.buttons & RB) ? 1 : 0);
    return a;
}

// Which of the two you fly with: what was used last. A stick that rests off its middle isn't used, one that moves is.
class InUse {
public:
    bool pad = false;
    void key() { pad = false; }  // a key on the keyboard
    void tick(const State& s) {
        const auto moved = [](int a, int b, int by) { return std::abs(a - b) > by; };
        if ((s.buttons & ~seen_.buttons) || moved(s.lx, seen_.lx, 5000) || moved(s.ly, seen_.ly, 5000) ||
            moved(s.rx, seen_.rx, 5000) || moved(s.ry, seen_.ry, 5000) || moved(s.lt, seen_.lt, 40) ||
            moved(s.rt, seen_.rt, 40)) {
            pad = pad || known_;
            seen_ = s;
        }
        seen_.buttons = s.buttons;
        known_ = true;
    }
    void lost() { *this = {}; }

private:
    State seen_;
    bool known_ = false;  // where the sticks were when it was first seen says nothing
};

// LB and RB together are no pedal at all, so they are free to give a third button another meaning.
class Combo {
public:
    // What was pressed just now with both held, 0 nothing.
    uint16_t tick(uint16_t buttons, bool allowed) {
        const uint16_t fresh = buttons & ~was_ & kNav;
        const bool both = allowed && (buttons & kBoth) == kBoth;
        was_ = buttons;
        down_ = buttons;
        // A button pressed with them stays ours until it is let go, whichever is let go first.
        if (both)
            hides_ = true;
        else if (!(buttons & kNav))
            hides_ = false;
        return both ? fresh & uint16_t(-fresh) : 0;
    }
    bool hides() const { return hides_; }  // the game must not see A, B and the d-pad now
    bool isDown(uint16_t button) const { return (down_ & button) != 0; }

private:
    uint16_t was_ = 0, down_ = 0;
    bool hides_ = false;
};

// The key the settings menu knows each button by (winuser.h, VK_GAMEPAD_...).
struct Key {
    uint16_t button;
    int vk;
};
constexpr Key kKeys[] = {{A, 0xC3},  {B, 0xC4},    {X, 0xC5},    {RB, 0xC7},   {LB, 0xC8},
                         {Up, 0xCB}, {Down, 0xCC}, {Left, 0xCD}, {Right, 0xCE}};
constexpr bool isPadKey(int vk) {
    return vk >= 0xC3 && vk <= 0xDA;
}

}  // namespace pad
