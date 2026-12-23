// Gunfire and explosions: tells them apart from everything else that costs the helicopter health, and picks what they
// break. No game code: game/shots.h says what the game reports, tests/hits_test.cpp makes it up.
#pragma once
#include <algorithm>
#include <cmath>
#include <cstdint>
#include "systems/systems.h"

namespace hits {

struct Health {
    enum Part { Engine, Tank, Body, Whole, kParts };
    double of[kParts] = {-1, -1, -1, -1};  // 0 gone .. 1 new, -1 the game doesn't say
};

struct In {
    double dt = 0;
    Health health;
    bool shot = false;       // since the last frame somebody has damaged it
    bool explosion = false;  // one is going off close by
    bool bird = false;       // one has just gone through the rotor: to the game that is somebody, too
    int touches = 0;         // how many jolts there were so far: crashes, scrapes, hard landings
    bool immune = false;     // we made it invincible: what it loses now doesn't come from a hit
    bool burning = false;    // nor does what the flames take, but the hit that lit them does
};

struct Out {
    enum What { Nothing, Hit, Other };  // Other: it lost health, but nobody shot at it
    What what = Nothing;
    sys::Fault broke = sys::None;
    double level = 0;      // how bad that is from now on
    double loss = 0;       // the worst of lost[]
    Health lost = none();  // since the hit began
    static Health none() {
        Health h;
        for (double& l : h.of) l = 0;
        return h;
    }
};

class Hits {
public:
    explicit Hits(uint64_t seed = 1) : seed_(seed) {}
    // Another helicopter, or nobody was watching for a while: what it has lost until now is old.
    void reset() {
        known_ = false;
        clear();
        burst_ = 0;
    }

    // Once a frame. can(fault): whether that may fail, active: what is broken already.
    template <class Can>
    Out tick(const In& in, const sys::Active& active, Can can) {
        Out o;
        const double dt = in.dt > 0 && std::isfinite(in.dt) ? in.dt : 0;
        burst_ *= std::exp(-dt / 1.5);
        shot_ = in.shot ? 0 : shot_ + dt;
        bang_ = in.explosion ? 0 : bang_ + dt;
        bird_ = in.bird ? 0 : bird_ + dt;
        jolt_ = in.touches != touches_ ? 0 : jolt_ + dt;
        touches_ = in.touches;
        for (int p = 0; p < Health::kParts; ++p) {  // repairs only move the mark
            const double now = in.health.of[p], before = last_.of[p];
            const bool ok = std::isfinite(now) && now >= 0;
            if (known_ && !in.immune && ok && before >= 0 && before - now > 1e-5) lost_.of[p] += before - now;
            last_.of[p] = ok ? now : -1;
        }
        known_ = !in.immune && !in.burning;  // what it had lost before that still counts

        const double loss = *std::max_element(std::begin(lost_.of), std::end(lost_.of));
        if (!(loss > 0)) return o;
        // The jolt of a crash and the game's word on who did it can come a frame or two after the loss.
        if ((open_ += dt) < kVerdict) return o;
        o.lost = lost_;
        o.loss = loss;
        // A badly hurt engine wears down by itself, about 0.001 at a time (seen on 2026-12-23). A bullet takes 0.011.
        if (loss < kWear && bang_ >= kNear) {
            clear();
            return o;
        }
        // An explosion throws the helicopter about, so there a jolt proves nothing.
        const bool hit = bang_ < kNear || (shot_ < kNear && jolt_ > kCrash && bird_ > kNear);
        o.what = hit ? Out::Hit : Out::Other;
        clear();
        if (!hit) return o;
        burst_ += loss;
        // The same for one big hit and many small ones, and at any frame rate.
        if (roll() < 1 - std::exp(-kBreaks * loss)) pick(o, active, can);
        return o;
    }

private:
    static constexpr double kVerdict = 0.15, kNear = 0.4,
                            kCrash = 1;  // seconds. kCrash: a wreck sliding along the ground goes on losing health
    static constexpr double kWear = 0.0025;
    static constexpr double kBreaks = 7;  // things broken per whole health lost: a bullet of 2 % breaks one in 7 times
    static constexpr double kHeavy = 0.15;  // lost within a second or two: enough for the tail rotor to come off
    Health last_, lost_ = Out::none();
    bool known_ = false;
    double open_ = 0, burst_ = 0, shot_ = 99, bang_ = 99, bird_ = 99, jolt_ = 99;
    int touches_ = 0;
    uint64_t seed_;

    void clear() {
        lost_ = Out::none();
        open_ = 0;
    }
    template <class Can>
    void pick(Out& o, const sys::Active& active, Can can) {
        // What was hit goes first. The game doesn't tell where on the body, so there it is chance.
        const double e = o.lost.of[Health::Engine], t = o.lost.of[Health::Tank],
                     b = std::max(o.lost.of[Health::Body], o.lost.of[Health::Whole]);
        const struct {
            sys::Fault fault;
            double weight;
        } all[] = {{sys::PartialPower, 6 * e + 0.5 * b},
                   {sys::Gearbox, 1.5 * e + 0.6 * b},
                   {sys::FuelLeak, 8 * t + 0.6 * b},
                   {sys::Hydraulics, 0.5 * e + b},
                   {sys::BladeDamage, b},
                   {sys::Displays, 0.5 * b},
                   {sys::RadarOut, 0.5 * b},
                   {sys::TailRotor, burst_ > kHeavy ? 0.8 * b : 0}};
        // What can't get any worse isn't hit again.
        const auto weight = [&](const auto& x) { return can(x.fault) && active.of(x.fault) < 1 ? x.weight : 0; };
        double sum = 0;
        for (const auto& x : all) sum += weight(x);
        double r = roll() * sum;
        for (const auto& x : all)
            if (weight(x) > 0 && (o.broke = x.fault, r -= weight(x)) < 0) break;
        if (o.broke == sys::None) return;
        const bool whole = o.broke == sys::RadarOut || o.broke == sys::TailRotor;  // works or doesn't
        o.level = whole ? 1 : std::min(1.0, active.of(o.broke) + 0.2 + 2 * o.loss);
    }
    double roll() {  // 0..1, splitmix64
        uint64_t z = seed_ += 0x9E3779B97F4A7C15;
        z = (z ^ (z >> 30)) * 0xBF58476D1CE4E5B9;
        z = (z ^ (z >> 27)) * 0x94D049BB133111EB;
        return double((z ^ (z >> 31)) >> 11) * 0x1p-53;
    }
};
}  // namespace hits
