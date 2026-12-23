// The people on board besides the pilot, who is part of the weight in flight/helis.h. No game code.
#pragma once
#include <algorithm>
#include <cmath>
#include "flight/flight.h"

class Cabin {
public:
    static constexpr double kPerson = 90;  // kg, with what they carry
    static constexpr int kMost = 16;       // more than any of the helicopters holds: not believed

    void reset() { kg_ = -1; }

    // total: how many the game says are on board, perhaps with the pilot. seated: how many passenger seats are taken.
    static int count(int total, int seated) { return total < 0 || total > kMost ? 0 : std::clamp(seated, 0, total); }

    // What they add to the load, as a share of the helicopter's own mass. Getting in or out in flight, each takes a
    // second and a half to count, so the lever can follow.
    double tick(double dt, int people, const fl::Heli& h) {
        const double to = kPerson * std::clamp(people, 0, kMost), step = std::isfinite(dt) ? std::max(dt, 0.0) * 60 : 0;
        kg_ = kg_ < 0 ? to : kg_ + std::clamp(to - kg_, -step, step);
        return h.mass > 0 ? kg_ / h.mass : 0;
    }

private:
    double kg_ = -1;  // -1: you have just got in, they are all there already
};
