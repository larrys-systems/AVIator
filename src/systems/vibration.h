// What you would feel in the seat, as one strength from 0 to 1 for the camera and the gamepad. No game code: see
// tests/vibration_test.cpp.
#pragma once
#include <algorithm>
#include <cmath>
#include "flight/flight.h"

class Vibration {
public:
    struct In {
        double dt = 0;
        bool flying = false;  // our physics have it, so r means something
        bool rotor = true;    // false: the main rotor is gone
        fl::Readout r;
        double shake = 0;     // Effects::shake: blades, gearbox, ice, weather
        double airspeed = 0;  // level, m/s
        double agl = 0;
        double starting = 0;  // rotor speed while it is started by hand, 0 it isn't
        int touches = 0;      // counts up; jolt: how hard the last one was, m/s
        double jolt = 0;
    };
    double level = 0;

    void reset() { *this = Vibration(); }
    void knock(double strength) {
        knock_ = std::max(knock_, fl::clamp(strength, 0, 1));
    }  // a hit, gone in half a second

    double tick(const In& in) {
        const double dt = std::isfinite(in.dt) ? fl::clamp(in.dt, 0, 0.1) : 0;
        if (touches_ >= 0 && in.touches != touches_) knock(in.jolt / 8);
        touches_ = in.touches;
        const double to = steady(in);
        smooth_ += (to - smooth_) * std::min(1.0, dt / (to > smooth_ ? 0.12 : 0.35));
        knock_ = std::max(0.0, knock_ - dt * 2);
        level = 1 - (1 - smooth_) * (1 - knock_);
        if (!(level > 0.005)) level = 0;  // also when something wasn't a number
        return level;
    }

private:
    double smooth_ = 0, knock_ = 0;
    int touches_ = -1;  // not known yet

    static double part(double v, double from, double to) { return fl::clamp((v - from) / (to - from), 0, 1); }
    static double steady(const In& in) {
        if (!in.flying) return 0.12 * part(in.starting, 0.15, 0.4) * (1 - part(in.starting, 0.55, 0.8));  // it rocks
        const double causes[] = {
            0.70 * part(in.r.vrs, 0.1, 1),
            0.70 * fl::clamp(in.shake, 0, 1),
            0.40 * part(in.r.thrustG, 1.6, 3),
            0.55 * part(in.r.over, 0.95, 1.15),  // the blade that goes back stalls
            0.30 * part(in.r.slip, 0.2, 1),
            in.rotor ? 0.35 * part(-in.r.rpm, -0.9, -0.6) : 0.5,
            // Getting out of your own wash, taking off or slowing down: the shudder every pilot knows.
            in.agl > 0.5 ? 0.10 * part(in.airspeed, 5, 8) * (1 - part(in.airspeed, 11, 15)) : 0,
        };
        double calm = 1;
        for (const double c : causes) calm *= 1 - (std::isfinite(c) ? c : 0);
        return 1 - calm;
    }
};
