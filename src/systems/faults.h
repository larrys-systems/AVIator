// Which failures are on: the one you test, the ones that come by themselves, and what a bird broke. No game code.
#pragma once
#include <cmath>
#include <cstdint>
#include "systems/systems.h"

namespace faults {
using sys::Fault;

// How often each comes by itself, against the others. 0: never. Partial: it can also be only half as bad.
struct Kind {
    double weight;
    bool partial;
};
constexpr Kind kKinds[] = {
    {0, false},                                      // None
    {1, false}, {0, false}, {0, false},              // TailRotor, WholeTail, MainRotor (these two only ever a test)
    {1, false}, {1, false},                          // StuckPedals, EngineOut
    {3, true},  {3, true},  {3, true},  {1, false},  // PartialPower, Overheat, FuelLeak, EngineFire
    {1, true},  {3, true},  {3, true},               // BladeDamage, Hydraulics, Gearbox
    {0, false}, {0, false},                          // Icing, BirdStrike: the weather's
    {3, true},  {3, false}};                         // Displays, RadarOut
static_assert(std::size(kKinds) == sys::kFaults);

constexpr double kMinutes[] = {0, 30, 12, 4};  // of flying between failures: off, rare, sometimes, often
constexpr double kCalm = 60, kRepair = 8,
                 kDim = 10;  // seconds: none after a take-off, repaired on the ground, until the displays are dark

class Director {
public:
    explicit Director(uint64_t seed = 1) : seed_(seed) { left_ = wait(); }

    // Things that are switched off can't fail by themselves (fuel, the radar ...). A test still can.
    void allow(Fault f, bool can) {
        if (valid(f)) barred_[f] = !can;
    }
    bool allowed(Fault f) const { return valid(f) && !barred_[f]; }

    // Once a frame. flying: in the air. standing: at rest on the ground. picked: the failure to test, 0 none.
    sys::Active tick(double dt, bool flying, bool standing, int picked, int randomness) {
        if (!(dt > 0) || !std::isfinite(dt)) dt = 0;
        if (picked < 0 || picked >= sys::kFaults) picked = 0;
        randomness = std::clamp(randomness, 0, 3);
        for (Set* s : {&test_, &own_})
            for (int f = 1; f < sys::kFaults; ++f)
                if (s->on(Fault(f))) s->age[f] += dt;

        if (picked != picked_) {  // with everything the last test led to
            picked_ = picked;
            test_ = {};
            if (picked) test_.level[picked] = 1;
        }

        if (!randomness && random_) {  // switched off: that goes for the one you have, too
            own_.level[random_] = own_.age[random_] = 0;
            random_ = 0;
            tell("Repaired");
        }
        ground_ = !broken()  ? 0
                  : standing ? ground_ + dt
                             : std::max(0.0, ground_ - 10 * dt);  // a skid that lifts for a frame doesn't start it over
        if (ground_ >= kRepair) {
            own_ = {};
            random_ = 0;
            ground_ = 0;
            left_ = wait();
            tell("Repaired");
        }

        // The wait is drawn once, in mean waits, and runs down: so the frame rate doesn't matter, and nor does changing
        // how often. The calm first minute counts as part of the mean.
        const double before = air_;
        air_ = flying ? air_ + dt : 0;
        if (flying && randomness && !picked && !broken() && air_ > kCalm) {
            left_ -= (air_ - std::max(before, kCalm)) / (kMinutes[randomness] * 60 - kCalm);
            if (left_ <= 0) {
                left_ = wait();
                breakOne();
            }
        }

        sys::Active a;
        for (int f = 1; f < sys::kFaults; ++f) {
            a.level[f] = std::max(level(test_, f), level(own_, f));
            a.age[f] = std::max(test_.age[f], own_.age[f]);
        }
        return a;
    }
    // Something broke because of something else. During a test it belongs to the test and goes with it, otherwise it
    // stays until repaired.
    void start(Fault f, double level = 1) {
        if (!valid(f) || f == sys::BirdStrike || !(level > 0))
            return;  // the strike itself is the weather's: told back to it, it would never end
        Set& s = picked_ ? test_ : own_;
        const bool news = !s.on(f);
        s.level[f] = std::max(s.level[f], std::min(level, 1.0));
        if (news) tell(sys::kFaultNames[f]);
    }
    // All is well again. A test that is still picked begins anew.
    void repairAll() {
        test_ = own_ = {};
        picked_ = random_ = 0;
        ground_ = 0;
        told_ = 0;
    }
    void reset() {  // another helicopter
        repairAll();
        air_ = 0;
        left_ = wait();
    }
    // What began or ended by itself since you last asked, oldest first, else null. Tests aren't news: you started them.
    const char* news() {
        if (!told_) return nullptr;
        const char* n = news_[0];
        --told_;
        for (int i = 0; i < told_; ++i) news_[i] = news_[i + 1];
        return n;
    }
    Fault random() const { return Fault(random_); }  // the one that came by itself, None if there is none

private:
    using Set = sys::Active;
    Set test_, own_;  // from the test, and everything else
    int picked_ = 0, random_ = 0;
    bool barred_[sys::kFaults] = {};
    double air_ = 0, ground_ = 0,
           left_ = 1;  // seconds in the air, seconds on the ground with something broken, waits until the next failure
    uint64_t seed_;
    const char* news_[4] = {};
    int told_ = 0;

    static bool valid(int f) { return f > 0 && f < sys::kFaults; }
    static double level(const Set& s, int f) {  // screen after screen
        return f == sys::Displays ? s.level[f] * std::clamp(s.age[f] / kDim, 0.02, 1.0) : s.level[f];
    }
    bool broken() const {
        for (double l : own_.level)
            if (l > 0) return true;
        return false;
    }
    void tell(const char* s) {
        if (told_ < int(std::size(news_))) news_[told_++] = s;
    }
    double roll() {  // 0..1, splitmix64
        uint64_t z = seed_ += 0x9E3779B97F4A7C15;
        z = (z ^ (z >> 30)) * 0xBF58476D1CE4E5B9;
        z = (z ^ (z >> 27)) * 0x94D049BB133111EB;
        return double((z ^ (z >> 31)) >> 11) * 0x1p-53;
    }
    double wait() { return -std::log(1 - roll()); }
    void breakOne() {
        const auto weight = [&](int f) { return barred_[f] ? 0.0 : kKinds[f].weight; };
        double sum = 0;
        for (int f = 1; f < sys::kFaults; ++f) sum += weight(f);
        double x = roll() * sum;
        const double bad = 0.5 + 0.5 * roll();
        for (int f = 1; f < sys::kFaults; ++f)
            if (weight(f) > 0 && (random_ = f, x -= weight(f)) < 0) break;
        if (random_) {
            own_.level[random_] = kKinds[random_].partial ? bad : 1;
            own_.age[random_] = 0;
            tell(sys::kFaultNames[random_]);
        }
    }
};

// The test key: repairs what is being tested, otherwise tests the next one in the list. picked: what is tested now;
// returns what to test.
struct TestKey {
    int last = 0;
    int press(int picked) {
        if (picked > 0) {
            last = picked;
            return 0;
        }
        return last = last % (sys::kFaults - 1) + 1;
    }
};
}  // namespace faults
