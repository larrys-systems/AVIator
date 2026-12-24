// The view from the pilot's seat: where the eye is and where it looks. No game code: see tests/view_test.cpp.
#pragma once
#include <algorithm>
#include <cmath>
#include "flight/flight.h"

namespace view {
using fl::M3;
using fl::V3;

// What the game wants for a camera (its rotation order 2): x nose up, y right side down, z left. Radians.
inline V3 angles(const M3& m) {
    const double level = std::hypot(m.f.x, m.f.y);
    if (level < 1e-6)  // straight up or down: all of the turn goes into the heading
        return {std::copysign(fl::kPi / 2, m.f.z), 0, std::atan2(m.r.y, m.r.x)};
    return {std::atan2(m.f.z, level), std::atan2(-m.r.z, m.u.z), std::atan2(-m.f.x, m.f.y)};
}

// How far something turned from one frame to the next, as a rotation vector. For small turns.
inline V3 turned(const M3& from, const M3& to) {
    return (cross(from.r, to.r) + cross(from.f, to.f) + cross(from.u, to.u)) * 0.5;
}

// Where you look, seen from the helicopter. Degrees; left and up are positive.
class Look {
public:
    static constexpr double kSide = 150, kUp = 75, kDown = -80;
    double yaw = 0, pitch = 0;

    void reset() { *this = {}; }
    // left, up: how far you turned your head this frame. back: seconds until it looks ahead again, 0 never.
    void tick(double left, double up, double back, double dt) {
        if (!std::isfinite(left) || !std::isfinite(up)) return;
        dt = std::isfinite(dt) ? fl::clamp(dt, 0, 0.1) : 0;
        yaw = fl::clamp(yaw + left, -kSide, kSide);
        pitch = fl::clamp(pitch + up, kDown, kUp);
        still_ = std::fabs(left) + std::fabs(up) > 0.01 ? 0 : still_ + dt;
        if (back <= 0 || still_ < back) return;
        const double keep = std::exp(-dt * 5);
        yaw *= keep;
        pitch *= keep;
    }

private:
    double still_ = 0;  // seconds since you last moved it
};

// How far the mouse turns your head. The game's number for it has no known unit, but its own camera, out of sight now,
// still turns with the mouse: that shows how much is meant.
class MouseGain {
public:
    static constexpr double kGuess = 30, kLeast = 10, kMost = 400;
    double value = kGuess;  // degrees for 1
    // control: the game's number this frame. turned: degrees its camera turned sideways. True: value is new.
    bool tick(double control, double turned) {
        if (done_ || !std::isfinite(control) || !std::isfinite(turned)) return false;
        rest_ = std::fabs(control) > 0.002 ? 0 : rest_ + 1;
        if (rest_ > 10) return false;  // it trails a little, but what it does later it does by itself
        moved_ += std::fabs(control);
        turned_ += std::fabs(turned);
        if (++frames_ < 90) return false;
        done_ = true;
        if (moved_ > 1e-4 && turned_ > 5) value = fl::clamp(turned_ / moved_, kLeast, kMost);
        return true;
    }

private:
    double moved_ = 0, turned_ = 0;
    int frames_ = 0, rest_ = 100;
    bool done_ = false;
};

struct Seat {                              // where the pilot's eye is, as you set it
    double forward = 0, side = 0, up = 0;  // metres from where the head is; side: right is positive
    double tilt = 0;                       // degrees; down is negative
};
struct Shot {
    V3 eye;  // from the helicopter's origin, along its axes
    M3 m;    // where the camera points, in the world
};

// head: the middle of the head, along the helicopter's axes. shake: 0..1
inline Shot shot(const M3& heli, V3 head, const Seat& seat, const Look& look, double shake, double time) {
    const double yaw = look.yaw * fl::kDeg, pitch = fl::clamp(look.pitch + seat.tilt, -85, 85) * fl::kDeg;
    M3 h;  // the head, along the helicopter's axes
    h.r = {std::cos(yaw), std::sin(yaw), 0};
    h.f = {-std::sin(yaw) * std::cos(pitch), std::cos(yaw) * std::cos(pitch), std::sin(pitch)};
    h.u = cross(h.r, h.f);
    constexpr double kEyes = 0.12;  // they sit in front of the middle of the head, and go round with it
    Shot s;
    s.eye = head + V3{seat.side, seat.forward, seat.up} + h.f * kEyes;
    s.m.r = heli.toWorld(h.r);
    s.m.f = heli.toWorld(h.f);
    s.m.u = heli.toWorld(h.u);
    const double k = 0.4 * fl::kDeg * (std::isfinite(shake) ? fl::clamp(shake, 0, 2) : 0);
    if (k > 0)
        s.m.turn(s.m.r * (k * std::sin(time * 71)) + s.m.f * (k * 0.6 * std::sin(time * 53 + 1)) +
                 s.m.u * (k * 0.5 * std::sin(time * 61 + 2)));
    return s;
}

}  // namespace view
