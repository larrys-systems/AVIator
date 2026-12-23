// Autorotation helper: the engine is out, what to do now. It only advises and never touches the controls. No game code:
// tests/autorot_test.cpp lands all nine helicopters on these cues alone, with a pilot who reacts late.
//
// Lever down at once (or the rotor is gone in a second and a half), hold the glide speed, flare, level, and spend the
// rotor on the touch. The glide itself is flown ahead with the same flight model, so it knows weight, ice and settings.
#pragma once
#include <cstdio>
#include <cstring>
#include <string>
#include "flight/flight.h"

namespace autorot {
using fl::clamp;
using fl::kDeg;
using fl::V3;

enum class Phase { Off, Glide, Flare, Touch };
enum class Cue { None, Lower, NoseUp, NoseDown, Good, Flare, Hold, Level, Pull };

struct In {
    double dt = 0;
    bool flying = false, engine = true, rotor = true, boom = true;  // flying: our physics have it
    fl::Effects fx;
    fl::M3 m;
    V3 vel;
    double agl = 0, up = 0, collective = 0.5, rpm = 1;
    bool lever = false;  // up: the W key. lever: the collective stays where it is
};
struct Say {
    const char* clip = nullptr;
    int rank = 0;
};

class Coach {
public:
    static constexpr double kGlide =
        0.40;  // of Vne: close to the least sink, and clear of the speed where the heavy ones lose the rotor
    Phase phase = Phase::Off;
    Cue cue = Cue::None;
    double wantSpeed = 0, fast = 0,
           wantPitch = 0;               // fast: what you have of it; m/s through the air; degrees, nose up +
    double ratio = 3, glideRpm = 0.85;  // metres forward for each metre down; what the rotor settles at
    double reach = 0;
    V3 drift;  // how far the glide goes in still air from here, and where the wind takes all of it

    bool on() const { return phase != Phase::Off; }
    void enter(const fl::Heli& h) {
        *this = Coach();
        h_ = h;
    }

    void tick(const In& in, const fl::Tuning& tune) {
        const bool out = in.flying && in.rotor && in.boom && (!in.engine || in.fx.power * in.fx.drive < 0.25);
        out_ = out ? out_ + in.dt : 0;
        const Cue was = cue;
        cue = Cue::None;
        if (!out) {
            if (on()) phase = Phase::Off;
            pulled_ = lowering_ = hasty_ = false;
            age_ = 0;
            return;
        }
        if (out_ < 0.05) return;  // a single odd frame
        if (!on()) {
            phase = Phase::Glide;
            age_ = 0;
            begin(in);
        }
        age_ += in.dt;
        ahead(in, tune);
        wantSpeed = kGlide * h_.vne;
        const V3 air = in.vel - in.fx.wind;
        const double sink = -in.vel.z, z = in.agl, pitch = std::asin(clamp(in.m.f.z, -1, 1)) / kDeg;
        const double nose = std::max(std::hypot(in.m.f.x, in.m.f.y), 0.05);
        fast = (air.x * in.m.f.x + air.y * in.m.f.y) / nose;
        const double over = (in.vel.x * in.m.f.x + in.vel.y * in.m.f.y) / nose;
        const double down = std::max(-in.vel.z, 4.0);
        reach = z * ratio;
        drift = V3{in.fx.wind.x, in.fx.wind.y, 0} * (z / down);

        // The heavier, the earlier; and half a second for you to hear it and act.
        if (phase == Phase::Glide && z < 5 + sink * (2.2 + 8 * h_.lag)) phase = Phase::Flare;
        if (phase == Phase::Flare && z < 3) phase = Phase::Touch;
        if (phase != Phase::Glide && z > 25 + sink * (3.0 + 8 * h_.lag)) phase = Phase::Glide;  // the ground fell away
        // This fast the blades stall on the way down and the heavy ones lose the rotor within seconds. Slowing down is
        // urgent. (Chasing a slow rotor with the nose was tried and is worse than holding the glide: see
        // tests/autorot_test.cpp.)
        hasty_ = phase == Phase::Glide && fast > wantSpeed * 1.25;
        if (phase == Phase::Glide)
            wantPitch = clamp(-4 + (fast - wantSpeed) * 1.2, -9, 15);
        else if (phase == Phase::Flare)
            wantPitch = clamp((sink - 0.8 - 0.28 * z) * 7, 0, over > 6 ? 18 : 6);
        else
            wantPitch = 4;

        // The last moment for the lever: earlier than physics needs it, by the time a hand and the lever take.
        const double lead = in.lever ? 0.65 : 0.37, left = std::max(0.0, z - sink * lead);
        if (phase != Phase::Glide && z < 12 && sink > 0.8 + std::sqrt(10 * left)) pulled_ = true;
        if (pulled_ && (sink < -0.5 || z > 14)) pulled_ = false;
        lowering_ = in.lever ? in.collective > (lowering_ ? 0.15 : 0.30) : in.up > 0.1;

        const auto past = [&](Cue c, double v, double start, double stop) { return v > (was == c ? stop : start); };
        if (pulled_)
            cue = Cue::Pull;
        else if (lowering_)
            cue = Cue::Lower;
        else if (phase == Phase::Glide)
            cue = past(Cue::NoseUp, fast, wantSpeed * 1.10, wantSpeed * 1.03)        ? Cue::NoseUp
                  : past(Cue::NoseDown, -fast, -wantSpeed * 0.80, -wantSpeed * 0.93) ? Cue::NoseDown
                                                                                     : Cue::Good;
        else if (pitch > wantPitch + (was == Cue::Level ? 2 : 5) && z < 6)
            cue = Cue::Level;
        else
            cue = phase == Phase::Flare && past(Cue::Flare, wantPitch - pitch, 5, 2) ? Cue::Flare : Cue::Hold;
    }

    // Here and in note(): {up} and {down} are keys or buttons, cfg::named knows which.
    const char* text() const {
        switch (cue) {
            case Cue::Lower: return "LOWER COLLECTIVE";
            case Cue::NoseUp: return "NOSE UP";
            case Cue::NoseDown: return "NOSE DOWN";
            case Cue::Good: return "GLIDE: GOOD";
            case Cue::Flare: return "FLARE: NOSE UP";
            case Cue::Hold: return phase == Phase::Touch ? "WAIT FOR PULL" : "FLARE: HOLD IT";
            case Cue::Level: return "LEVEL";
            case Cue::Pull: return "PULL: HOLD {up}";
            default: return "";
        }
    }
    bool slow(double rpm) const {  // slower than a glide should have it
        return on() && phase == Phase::Glide && rpm < glideRpm - 0.08;
    }
    std::string note(bool lever) const {
        char b[40];
        const int kmh = int(std::lround(wantSpeed * 3.6 / 5)) * 5;
        switch (cue) {
            case Cue::Lower: return lever ? "HOLD {down}" : "LET GO OF {up}";
            case Cue::NoseUp: std::snprintf(b, sizeof b, "SLOW TO %d", kmh); return b;
            case Cue::NoseDown: std::snprintf(b, sizeof b, "SPEED UP TO %d", kmh); return b;
            case Cue::Good: std::snprintf(b, sizeof b, "HOLD %d KM/H", kmh); return b;
            case Cue::Flare: return "NOSE TO THE AMBER MARKS";
            default: return "";
        }
    }
    bool good() const { return cue == Cue::Good || cue == Cue::Hold; }
    // What to say now, if anything. All of it is urgent: rank 3 cuts in on the heights and the other warnings.
    Say say(double dt) {
        since_ += dt;
        if (cue != heard_) {
            heard_ = cue;
            held_ = 0;
        }
        held_ += dt;
        if (!on()) {
            said_ = Cue::None;
            since_ = 9;
            return {};
        }
        const char* c = nullptr;
        double again = 99, wait = 0;
        int rank = 3;
        switch (cue) {
            case Cue::Lower:
                c = "ar_lower";
                again = 2.0;
                wait = 0.10;
                break;
            case Cue::NoseUp:
                c = "ar_nose_up";
                again = 5;
                wait = 0.6;
                rank = 2;
                break;
            case Cue::NoseDown:
                c = "ar_nose_down";
                again = 5;
                wait = 0.6;
                rank = 2;
                break;
            case Cue::Flare:
                c = "ar_flare";
                again = 2.5;
                break;
            case Cue::Level:
                c = "ar_level";
                again = 2.5;
                break;
            case Cue::Pull:
                c = "ar_pull";
                rank = 4;
                break;  // cuts in on its own kind, too
            default: return {};
        }
        if (hasty_ && cue == Cue::NoseUp) {
            rank = 3;
            wait = 0.15;
            again = 3;
        }
        if (rank < 3 && (age_ < 2.5 || since_ < 2)) return {};  // first "engine failure", and no nagging
        if (held_ < wait || (cue == said_ && since_ < again)) return {};
        said_ = cue;
        since_ = 0;
        return {c, rank};
    }

private:
    fl::Heli h_{};
    double out_ = 0, age_ = 0;
    bool pulled_ = false, lowering_ = false, hasty_ = false;
    Cue heard_ = Cue::None, said_ = Cue::None;
    double held_ = 0, since_ = 9;
    // The glide flown ahead, a second of it each frame, so no frame has to wait for it.
    fl::Model sim_;
    double flown_ = 0, far_ = 0, low_ = 0, turns_ = 0, rest_ = 0;
    int n_ = 0;
    void begin(const In& in) {
        sim_.reset(h_, {0, kGlide * h_.vne, -9}, {});
        sim_.spin(std::max(0.8, std::min(in.rpm, 1.0)));
        flown_ = far_ = low_ = turns_ = rest_ = 0;
        n_ = 0;
    }
    void ahead(const In& in, fl::Tuning tune) {
        if (rest_ > 0) {
            rest_ -= in.dt;
            if (rest_ <= 0) begin(in);
            return;
        }
        tune.turbulence = 0;
        fl::Controls c;
        c.fx = in.fx;
        c.fx.wind = {};
        c.fx.shake = 0;
        c.engine = false;
        c.collective = 0.12;
        const double v = kGlide * h_.vne;
        for (int i = 0; i < 30; ++i) {
            fl::M3 a;
            a.turn({clamp(-4 + (sim_.vel.y - v) * 2, -15, 15) * kDeg, 0, 0});
            sim_.step(c, a, 500, tune, 1 / 30.);
            if (flown_ >= 9) {
                far_ += sim_.vel.y;
                low_ -= sim_.vel.z;
                turns_ += sim_.out.rpm;
                ++n_;
            }
        }
        if ((flown_ += 1) < 12) return;
        const double r = low_ > 1 ? far_ / low_ : 0;
        if (std::isfinite(r)) {
            ratio = clamp(r, 0.3, 8);
            glideRpm = turns_ / n_;
        }
        rest_ = 4;
    }
};
constexpr const char* kClips[] = {"ar_lower", "ar_nose_up", "ar_nose_down", "ar_flare", "ar_level", "ar_pull"};
}  // namespace autorot
