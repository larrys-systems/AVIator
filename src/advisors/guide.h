// The way down to a landing spot, and what to say about it. No game code: tests/flight_test.cpp lands blind on these cues.
#pragma once
#include <cstring>
#include "display/hud.h"

namespace guide {
using fl::clamp;
using fl::kDeg;
using fl::V3;

// ---- the spot: the map waypoint, remembered, because the game deletes a waypoint once you get there ----
struct Spot {
    bool on = false, known = false;  // known: the ground there has been found
    bool uneven = false, water = false;
    V3 at;  // z: the surface, once known
    void follow(bool active, V3 wp, V3 pos) {
        const double away = std::hypot(at.x - pos.x, at.y - pos.y);
        if (landed_ && std::hypot(done_.x - pos.x, done_.y - pos.y) > 300) landed_ = false;
        if (active && landed_ && std::hypot(wp.x - done_.x, wp.y - done_.y) < 1) return;  // been there
        if (active) {
            if (!on || std::hypot(wp.x - at.x, wp.y - at.y) > 1) {
                clear();
                landed_ = false;
                on = true;
                at = {wp.x, wp.y, 0};
            }
        } else if (on && away > 150)
            clear();  // taken off the map by hand, or flown away from
    }
    // Heights of the surface at the spot itself and around it.
    void ground(const double* z, int n) {
        double lo = z[0], hi = z[0];
        for (int i = 1; i < n; ++i) lo = std::min(lo, z[i]), hi = std::max(hi, z[i]);
        known = true;
        water = z[0] < -0.3;
        at.z = std::max(z[0], 0.0);
        uneven = !water && hi - lo > 1.2;
    }
    void finish() {  // landed there: the same waypoint doesn't call you back
        done_ = at;
        clear();
        landed_ = true;
    }

private:
    bool landed_ = false;
    V3 done_;
    void clear() {
        on = known = uneven = water = false;
        at = {};
    }
};

enum class Cue { None, Turn, Slow, Descend, Hold, Climb, OnPath, Forward, Back, Left, Right, StopDrift, Land, Ease };

class Guide {
public:
    static constexpr double kSlope = 8, kGate = 8;  // degrees; metres over the spot where the way down turns vertical
    Cue cue = Cue::None;
    double dist = 0, height = 0, wantHeight = 0, wantSpeed = 0;  // height: skids above the spot
    double fwd = 0, right = 0, turn = 0;              // the spot seen from the helicopter, metres and degrees
    bool active = false, over = false, fast = false;  // fast: going straight down too quickly

    static double pathHeight(double d) { return kGate + std::max(0.0, d - 15) * std::tan(kSlope * kDeg); }
    static double pathSpeed(double d) { return std::max(1.5, std::sqrt(2 * 1.3 * std::max(0.0, d - 4))); }

    // skids: world height of the skids.
    void update(const Spot& s, V3 pos, double skids, V3 vel, const fl::M3& m, double agl, double vne, bool flying) {
        const Cue was = cue;
        const bool wasOver = over;
        active = over = false;
        cue = Cue::None;
        if (!s.on || !flying) return;
        const double e = s.at.x - pos.x, n = s.at.y - pos.y, head = std::atan2(m.f.x, m.f.y);
        dist = std::hypot(e, n);
        if (dist > 1500) return;
        active = true;
        right = e * std::cos(head) - n * std::sin(head);
        fwd = e * std::sin(head) + n * std::cos(head);
        turn = std::atan2(right, fwd) / kDeg;
        height = s.known ? skids - s.at.z : agl;  // until the ground there is seen: as high as here
        wantHeight = pathHeight(dist);
        wantSpeed = std::min(pathSpeed(dist), 0.75 * vne);
        const double ground = std::hypot(vel.x, vel.y);
        // Each cue ends later than it starts, so it doesn't flicker.
        const auto past = [&](Cue c, double v, double start, double stop) { return v > (was == c ? stop : start); };
        if ((over = dist < (wasOver ? 32 : 25) && ground < (wasOver ? 14 : 11))) {
            const bool side = std::fabs(right) > std::fabs(fwd);
            const double off = side ? right : fwd;
            const Cue go = side ? (right > 0 ? Cue::Right : Cue::Left) : (fwd > 0 ? Cue::Forward : Cue::Back);
            const bool landing = was == Cue::Land || was == Cue::Ease || (was == Cue::StopDrift && dist < 4);
            const double closing = dist > 0.1 ? (vel.x * e + vel.y * n) / dist : 0;
            fast =
                agl >= 3 && -vel.z > (fast ? 2.5 : 3.6);  // straight down faster than this ends in the own rotor wash
            if (dist < (landing ? 5.0 : 3.0))
                cue = past(Cue::StopDrift, ground, 2.0, 1.2) ? Cue::StopDrift : fast || agl < 3 ? Cue::Ease : Cue::Land;
            else if (past(Cue::StopDrift, ground, std::max(2.5, std::fabs(off) * 0.45),
                          std::max(1.2, std::fabs(off) * 0.25)) ||
                     (ground > 2.5 && closing < 0))
                cue = Cue::StopDrift;
            else
                cue = go;
            return;
        }
        if (dist > 32 && past(Cue::Turn, std::fabs(turn), dist > 120 ? 10 : 18, dist > 120 ? 2 : 5))
            cue = Cue::Turn;
        else if (past(Cue::Slow, ground, wantSpeed * 1.2 + 3, wantSpeed))
            cue = Cue::Slow;
        else if (past(Cue::Descend, height - wantHeight, std::max(6.0, wantHeight * 0.15), 1.5))
            cue = Cue::Descend;
        else if (dist > 40 && agl < (was == Cue::Climb ? 7 : 4))
            cue = Cue::Climb;
        else if (past(Cue::Hold, wantHeight - height, std::max(5.0, wantHeight * 0.12), 0))
            cue = Cue::Hold;
        else
            cue = Cue::OnPath;
    }
    std::string text() const {
        char b[40];
        const auto f = [&](const char* s, double v) {
            std::snprintf(b, sizeof b, s, v);
            return std::string(b);
        };
        switch (cue) {
            case Cue::Turn: return f(turn > 0 ? "TURN RIGHT %.0f\xC2\xB0" : "TURN LEFT %.0f\xC2\xB0", std::fabs(turn));
            case Cue::Slow: return f("SLOW TO %.0f", wantSpeed * 3.6);
            case Cue::Descend: return "DESCEND";
            case Cue::Hold: return "HOLD HEIGHT";
            case Cue::Climb: return "CLIMB";
            case Cue::OnPath: return "ON PATH";
            case Cue::Forward: return f("FORWARD %.0f m", std::fabs(fwd));
            case Cue::Back: return f("BACK %.0f m", std::fabs(fwd));
            case Cue::Left: return f("LEFT %.0f m", std::fabs(right));
            case Cue::Right: return f("RIGHT %.0f m", std::fabs(right));
            case Cue::StopDrift: return "STOP DRIFT";
            case Cue::Land: return "OVER SPOT: DESCEND";
            case Cue::Ease: return "EASE DOWN";
            default: return "";
        }
    }
    const char* clip() const {
        switch (cue) {
            case Cue::Turn: return turn > 0 ? "turn_right" : "turn_left";
            case Cue::Slow: return "slow_down";
            case Cue::Descend: return "descend";
            case Cue::Hold: return "hold_height";
            case Cue::Climb: return "climb";
            case Cue::OnPath: return "on_path";
            case Cue::Forward: return "forward";
            case Cue::Back: return "back";
            case Cue::Left: return "left";
            case Cue::Right: return "right";
            case Cue::StopDrift: return "stop_drift";
            case Cue::Land: return "over_spot";
            case Cue::Ease: return fast ? "ease_down" : nullptr;
            default: return nullptr;
        }
    }
};

// ---- how the landing went ----
struct Score {
    bool engineOut = false, done = false;
    int points = 0;
    double sink = 0, drift = 0, off = -1;
    const char *word = "", *clip = "";
};
class Judge {
public:
    Score last;
    double shown = 99;  // seconds since it was given
    // offSpot: metres to the spot, -1 none near. running: rolling on forward is the right way to land now (broken tail
    // rotor, stuck pedals, no hydraulics), so only what goes sideways or backwards, seen from the nose, is drift.
    // engineOut: 3 m/s down is a good touch then. True once per landing.
    bool tick(double dt, bool contact, double agl, V3 vel, double offSpot, bool running = false, V3 nose = {0, 1, 0},
              bool engineOut = false) {
        shown += dt;
        const double v = fl::len(vel);
        if (!contact && agl > 0.5) {
            air_ += dt;
            top_ = std::max(top_, agl);
            still_ = 0;
            if (agl > 3) down_ = false;
        } else if (air_ > 4 && top_ > 4) {
            if (!down_ && contact) {  // before the skids stopped it
                down_ = true;
                s_ = {};
                s_.engineOut = engineOut;
                s_.sink = std::max(sink_, -before_.z);
                s_.drift = running ? slip(before_, nose_) : std::hypot(before_.x, before_.y);
            }
            if (down_) {
                still_ = v < 0.5 ? still_ + dt : 0;
                if (contact) s_.sink = std::max(s_.sink, -before_.z);
            }
            if (down_ && still_ > 0.6) {
                s_.off = offSpot;
                give();
                air_ = top_ = 0;
                down_ = false;
                before_ = vel;
                nose_ = nose;
                return true;
            }
        } else if (contact && v < 0.5)
            air_ = top_ = 0;
        sink_ = std::max(-before_.z, -vel.z);
        before_ = vel;
        nose_ = nose;
        return false;
    }
    void reset() {
        air_ = top_ = still_ = sink_ = 0;
        down_ = false;
        before_ = {};
        shown = 99;
    }

private:
    double air_ = 0, top_ = 0, still_ = 0, sink_ = 0;
    bool down_ = false;
    V3 before_, nose_{0, 1, 0};
    Score s_;
    static double slip(V3 v, V3 nose) {
        const double l = std::max(std::hypot(nose.x, nose.y), 1e-6), x = nose.x / l, y = nose.y / l;
        return std::hypot(v.x * y - v.y * x, std::min(0.0, v.x * x + v.y * y));
    }
    void give() {
        const double soft = s_.engineOut ? 2.2 : 0;
        double p = 100 - std::max(0.0, s_.sink - 0.8 - soft) * 22 - std::max(0.0, s_.drift - 0.4) * 10;
        if (s_.off >= 0) p -= std::min(35.0, std::max(0.0, s_.off - 2) * 3);
        s_.points = int(clamp(p + 0.5, 0, 100));
        s_.done = true;
        const bool hard = s_.sink > 3.2 + 1.3 * soft;
        s_.word = hard              ? "HARD LANDING"
                  : s_.points >= 92 ? "PERFECT LANDING"
                  : s_.points >= 70 ? "GOOD LANDING"
                                    : "ROUGH LANDING";
        s_.clip = hard              ? "hard_landing"
                  : s_.points >= 92 ? "perfect_landing"
                  : s_.points >= 70 ? "good_landing"
                                    : "rough_landing";
        last = s_;
        shown = 0;
    }
};

// ---- the voice: which clip to play now. Warnings first, then heights, then the way to the spot ----
struct Say {  // rank 3 cuts in on anything lower, the others wait their turn
    const char* clip = nullptr;
    int rank = 0;
    const char* chime = nullptr;  // played right before it
};
class Voice {
public:
    double checkAt = 0;                    // metres: "check height" when you sink through it, 0 = never
    bool checkMute = false;                // something else is talking you down
    static constexpr double kRemind = 60;  // a lasting condition: once when it begins, then not more often than this
    // busy: a clip is still playing. airborne: off the ground. anew: Warner::anew, this lasting condition has just
    // begun (again).
    Say tick(double dt, hud::Alert a, double agl, double vz, bool airborne, const Guide& g, const Spot& s, bool cues,
             bool busy, bool anew = false) {
        if (anew) next_[int(a)] = 0;
        if (a == hud::Alert::Lower || a == hud::Alert::Climb || a == hud::Alert::Descend || a == hud::Alert::Traffic)
            a = hud::Alert::None;  // traffic.h and autorot.h speak for themselves
        t_ += dt;
        sinceCue_ += dt;
        quiet_ = busy ? 0 : quiet_ + dt;
        if (a != alert_) {
            alert_ = a;
            held_ = 0;
        }
        held_ += dt;
        if (a != hud::Alert::None && a != hud::Alert::PullUp && held_ < 0.2)
            a = hud::Alert::None;  // a single odd frame
        if (a != hud::Alert::None) {
            double& next = next_[int(a)];
            if (t_ >= next && !(busy && hud::lasting(a))) {
                next = t_ + (hud::lasting(a)           ? kRemind
                             : a == hud::Alert::PullUp ? 1.3
                             : a == hud::Alert::Sink || a == hud::Alert::Obstacle || a == hud::Alert::Bank ||
                                     a == hud::Alert::TailSpin
                                 ? 3.5
                                 : 8);
                waiting_ = -1;
                // The chime only announces it. Repeats leave it out, so that they don't talk over the glide.
                const bool first = t_ >= chimeNext_[int(a)];
                chimeNext_[int(a)] = t_ + 20;
                return {clip(a), a == hud::Alert::PullUp ? 3 : 2, first ? chime(a) : nullptr};
            }
        }
        // Heights, only while really going down. Passing several at once says the lowest.
        static constexpr double at[] = {1, 2, 3, 5, 10, 20, 30, 50, 100, 200};
        static constexpr const char* name[] = {"h1", "h2", "h3", "h5", "h10", "h20", "h30", "h50", "h100", "h200"};
        int hit = -1;
        for (int i = 9; i >= 0; --i) {
            if (agl > at[i] * 1.25 + 1)
                armed_[i] = airborne;
            else if (agl <= at[i] && armed_[i]) {
                armed_[i] = false;
                hit = i;
            }
        }
        if (hit >= 0 && airborne && vz < -0.4 && a != hud::Alert::PullUp) {
            waiting_ = -1;
            if (!busy) return {name[hit], 1};
            waiting_ = hit;
            waited_ = 0;
        }
        if (waiting_ >= 0) {
            waited_ += dt;
            if (waited_ > 0.5 || !airborne)
                waiting_ = -1;
            else if (!busy) {
                const int i = waiting_;
                waiting_ = -1;
                return {name[i], 1};
            }
        }
        if (checkHeight(agl, vz, airborne, busy,
                        (g.active && g.dist < 400) || (a != hud::Alert::None && !hud::lasting(a))))
            return {"check_height", 1, "chime_height"};
        if (!cues || !g.active || !airborne || a != hud::Alert::None) {
            if (!g.active) said_ = nullptr, warned_ = false;
            return {};
        }
        // What the spot is like, once, as soon as it is known.
        if (s.known && !warned_ && g.dist < 400 && !busy && quiet_ > 0.6) {
            warned_ = true;
            if (s.water || s.uneven) return {s.water ? "spot_water" : "spot_uneven", 0};
        }
        const char* c = g.clip();
        if (c != cue_) {
            cue_ = c;
            cueHeld_ = 0;
        }
        cueHeld_ += dt;
        const bool move = g.cue == Cue::Forward || g.cue == Cue::Back || g.cue == Cue::Left || g.cue == Cue::Right ||
                          g.cue == Cue::StopDrift;
        const bool news = c && (!said_ || std::strcmp(c, said_));
        if (c && !busy && quiet_ > 0.35 && cueHeld_ > 0.5 &&
            (news ? sinceCue_ > (g.over ? 1.4 : 3) : move && sinceCue_ > 5)) {
            said_ = c;
            sinceCue_ = 0;
            return {c, 0};
        }
        return {};
    }
    void reset() { *this = Voice(); }

private:
    double t_ = 0, held_ = 0, quiet_ = 9, sinceCue_ = 9, cueHeld_ = 0, waited_ = 0, next_[hud::kAlerts] = {};
    hud::Alert alert_ = hud::Alert::None;
    bool armed_[10] = {}, warned_ = false, checkArmed_ = false;
    int waiting_ = -1, checks_ = 0;
    double chimeNext_[hud::kAlerts] = {}, checkNext_ = 0;
    const char *cue_ = nullptr, *said_ = nullptr;
    // Once when you sink through the height, and once more if you keep sinking.
    bool checkHeight(double agl, double vz, bool airborne, bool busy, bool mute) {
        const bool sinking = airborne && vz < -0.4;
        if (checkAt <= 0 || agl > checkAt * 1.25 + 1) {
            checkArmed_ = airborne && checkAt > 0;
            checks_ = 0;
        } else if (agl <= checkAt && checkArmed_) {
            checkArmed_ = false;
            checks_ = sinking ? 2 : 0;
            checkNext_ = t_;
        }
        if (!sinking || mute || checkMute || t_ > checkNext_ + 1.5) checks_ = 0;  // or too late to be news
        if (!checks_ || busy || t_ < checkNext_) return false;
        --checks_;
        checkNext_ = t_ + 2.03;  // as in the AW101
        return true;
    }
    // Red ones and amber ones. What you have to react to at once comes without, like in a real ground warning system,
    // and the low rotor has its tone.
    static const char* chime(hud::Alert a) {
        using A = hud::Alert;
        switch (a) {
            case A::MainRotor:
            case A::EngineOut:
            case A::EngineFire:
            case A::FuelOut:
            case A::TailRotor: return "chime_warning";
            case A::BirdStrike: return "chime_caution";
            default: return hud::lasting(a) ? "chime_caution" : nullptr;
        }
    }
    static const char* clip(hud::Alert a) {
        using A = hud::Alert;
        switch (a) {
            case A::PullUp: return "pull_up";
            case A::EngineOut: return "engine_failure";
            case A::MainRotor: return "main_rotor";
            case A::TailRotor: return "tail_rotor";
            case A::LowRotor: return "low_rotor";
            case A::Vortex: return "vortex_ring";
            case A::Obstacle: return "obstacle";
            case A::Sink: return "sink_rate";
            case A::Bank: return "bank_angle";
            case A::TailSpin: return "left_pedal";
            case A::Overspeed: return "overspeed";
            case A::EngineFire: return "engine_fire";
            case A::FuelOut: return "fuel_out";
            case A::BirdStrike: return "bird_strike";
            case A::Gearbox: return "gearbox";
            case A::RotorDamage: return "rotor_damage";
            case A::Hydraulics: return "hydraulics";
            case A::EngineHot: return "engine_hot";
            case A::LowPower: return "low_power";
            case A::FuelLeak: return "fuel_leak";
            case A::LowFuel: return "fuel_low";
            case A::Pedals: return "pedals_stuck";
            case A::Ice: return "ice";
            default: return nullptr;
        }
    }
};
constexpr const char* kClips[] = {"pull_up",
                                  "engine_failure",
                                  "tail_rotor",
                                  "main_rotor",
                                  "low_rotor",
                                  "vortex_ring",
                                  "obstacle",
                                  "sink_rate",
                                  "bank_angle",
                                  "left_pedal",
                                  "overspeed",
                                  "h1",
                                  "h2",
                                  "h3",
                                  "h5",
                                  "h10",
                                  "h20",
                                  "h30",
                                  "h50",
                                  "h100",
                                  "h200",
                                  "turn_left",
                                  "turn_right",
                                  "slow_down",
                                  "descend",
                                  "hold_height",
                                  "climb",
                                  "on_path",
                                  "forward",
                                  "back",
                                  "left",
                                  "right",
                                  "stop_drift",
                                  "over_spot",
                                  "ease_down",
                                  "spot_water",
                                  "spot_uneven",
                                  "perfect_landing",
                                  "good_landing",
                                  "rough_landing",
                                  "hard_landing",
                                  "auto_hover",
                                  "hover_off",
                                  "rotor_horn",
                                  "engine_fire",
                                  "fuel_out",
                                  "bird_strike",
                                  "gearbox",
                                  "rotor_damage",
                                  "hydraulics",
                                  "engine_hot",
                                  "low_power",
                                  "fuel_leak",
                                  "fuel_low",
                                  "pedals_stuck",
                                  "ice",
                                  "check_height",
                                  "chime_height",
                                  "chime_warning",
                                  "chime_caution",
                                  "rotor_high"};

// ---- the tone for a rotor that turns too slowly or too fast, null when it is fine ----
class RotorTone {
public:
    const char* tick(bool flying, double rpm) {
        high_ = flying && rpm > (high_ ? 1.06 : 1.075);
        return !flying ? nullptr : rpm < 0.9 ? "rotor_horn" : high_ ? "rotor_high" : nullptr;
    }

private:
    bool high_ = false;
};

// ---- rotor speed while the game has the helicopter: it can't be read, so it's worked out. In the log the game needs 4
// to 7 s ----
class Spool {
public:
    double rpm = 0;
    void enter(bool inAir) { rpm = inAir ? 1 : 0; }
    void tick(double dt, bool engine, bool inAir, bool ours, double modelRpm) {
        if (ours) {
            rpm = modelRpm;
            return;
        }
        if (inAir && engine) {  // it flies, so it turns
            rpm = std::max(rpm, 1.0);
        } else if (engine)
            rpm = std::min(1.0, rpm + dt * (rpm < 0.25 ? 0.10 : 0.22));  // slow start, then quick
        else
            rpm = std::max(0.0, rpm - dt * (0.05 + 0.10 * rpm));
        if (rpm > 1) rpm += (1 - rpm) * std::min(1.0, dt);
    }
};
}  // namespace guide
