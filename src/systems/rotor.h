// What breaks between the engine and the air: stuck pedals, a damaged blade, no hydraulics, a failing gearbox.
// No game code. faults.h says which of them is on and how bad; this works out what it does to the flying right now.
#pragma once
#include "systems/systems.h"

namespace rotor {
using fl::clamp;

class Faults {
public:
    struct Out {  // part: only the rotor.h fields. rotor: false when the blades have come off
        fl::Effects fx;
        sys::Status part;
        bool rotor = true;
    };

    void reset() { *this = {}; }

    // r: what the flight model said last tick. airspeed: m/s through the air. standing: on the ground, not flying.
    Out tick(double dt, const sys::Active& a, const fl::Readout& r, double airspeed, bool standing) {
        Out o;
        dt = clamp(dt, 0, 0.1);
        const double thrust = standing ? 0.2 : clamp(r.thrustG, 0, 2.5);

        // The pedals jam where they are, so the tail rotor keeps the push it had. On the ground: about that of a hover.
        if (a.on(sys::StuckPedals)) {
            if (!stuck_) stuckAt_ = standing ? 1 : clamp(r.tail, 0.3, 1.3);
            stuck_ = o.fx.pedalsStuck = o.part.pedalsStuck = true;
            o.fx.stuckAt = stuckAt_;
        } else
            stuck_ = false;

        // A damaged blade is out of balance: the faster it goes through the air and the more it carries, the harder it
        // shakes. Up to 20 m/s that can be lived with. Beyond 35 it tears further, and a rotor that is flown like that
        // for minutes comes off. Flown gently it holds.
        if (const double level = a.of(sys::BladeDamage); level > 0) {
            const double fast = clamp((airspeed - 35) / 10, 0, 1.5), pull = clamp((thrust - 1.7) / 0.8, 0, 1);
            if (!standing) torn_ += dt * (fast + pull) * (0.4 + 0.6 * level) / 80;
            const double bad = std::min(1.0, level + torn_), v = clamp((airspeed - 12) / 30, 0, 1.2);
            o.fx.shake = clamp(bad * (0.22 + 0.80 * v * std::sqrt(v)) * (0.5 + 0.5 * thrust), 0, 1);
            o.fx.lift = 1 - 0.12 * bad;
            o.fx.drag = 1 + 0.30 * bad;
            o.part.blade = bad;
            if (level + torn_ > 2) off_ = true;
        } else {
            torn_ = 0;
            off_ = false;
        }
        o.rotor = !off_ && !a.on(sys::MainRotor);

        o.fx.heavy = o.part.hydraulics = clamp(a.of(sys::Hydraulics), 0, 1);

        // The gearbox grinds itself to pieces: chips in the oil first, then less and less of the engine gets through.
        // What it has to carry decides how long: about 90 s at the power of a hover, half of that flat out, minutes
        // when flown gently.
        if (const double level = a.of(sys::Gearbox); level > 0) {
            const double carried =
                standing ? 0.2 : clamp(r.torque / std::max(drive_, 0.25), 0, 1.3);  // of what the engine can give
            worn_ = std::min(1.0, std::max(worn_, 0.05) +
                                      dt * std::min(level, 1.0) / 90 * std::max(0.15, std::pow(carried / 0.7, 1.6)));
            const double x = clamp((worn_ - 0.15) / 0.85, 0, 1);
            drive_ = 1 - 0.98 * x * x * (3 - 2 * x);
            fl::Effects g;
            g.drive = drive_;
            g.shake = 0.06 + 0.30 * worn_ * (standing ? 0.4 : 1);
            fl::mix(o.fx, g);
            o.part.gearbox = worn_;
        } else {
            worn_ = 0;
            drive_ = 1;
        }
        return o;
    }

private:
    bool stuck_ = false, off_ = false;
    double stuckAt_ = 1, torn_ = 0, worn_ = 0, drive_ = 1;
};

}  // namespace rotor
