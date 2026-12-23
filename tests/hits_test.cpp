// Shoots at a made-up helicopter with hits.h, crashes it, burns it and repairs it.
#include <cstdio>
#include "systems/faults.h"
#include "systems/hits.h"

static int bad = 0;
static void check(bool ok, const char* what, double v) {
    std::printf("%s  %-78s %9.3f\n", ok ? "ok  " : "FAIL", what, v);
    if (!ok) ++bad;
}

using H = hits::Health;
struct Fight {
    hits::Hits h;
    sys::Active active;
    hits::In in;
    int yes = 0, other = 0, broke[sys::kFaults] = {};
    bool barred = false;  // the radar and the fuel are switched off
    explicit Fight(uint64_t seed = 1, double dt = 0.02) : h(seed) {
        in.dt = dt;
        in.health = {{1, 1, 1, 1}};
        run(1);
    }
    void frame() {
        const hits::Out o =
            h.tick(in, active, [&](sys::Fault f) { return !barred || (f != sys::RadarOut && f != sys::FuelLeak); });
        in.shot = in.explosion = in.bird = false;
        yes += o.what == hits::Out::Hit;
        other += o.what == hits::Out::Other;
        if (!o.broke) return;
        ++broke[o.broke];
        active.level[o.broke] = o.level;
    }
    void run(double seconds) {
        for (int i = 0; i < seconds / in.dt; ++i) frame();
    }
    void lose(H::Part p, double loss) { in.health.of[p] = std::max(0.0, in.health.of[p] - loss); }
    void bullet(H::Part p, double loss) {
        lose(p, loss);
        in.shot = true;
        run(0.3);
    }
    int all() const {
        int n = 0;
        for (int b : broke) n += b;
        return n;
    }
};

int main() {
    std::printf("-- what is a hit\n");
    {
        Fight f;
        f.run(600);
        check(!f.yes && !f.other, "ten quiet minutes: nothing", f.yes);
        f.bullet(H::Body, 0.02);
        check(f.yes == 1 && !f.other, "a bullet: one hit", f.yes);
        f.lose(H::Body, 0.02);
        f.run(0.06);
        f.in.shot = true;  // the game says so only later
        f.run(1);
        check(f.yes == 2, "the game names the shooter three frames later: a hit", f.yes);
        f.in.shot = true;
        f.run(1);
        check(f.yes == 2 && !f.other, "shot at without a loss: nothing", f.yes);
    }
    {
        Fight f;
        for (int i = 0; i < 60; ++i) {  // shot at all the time, but only the engine wears down
            f.lose(H::Engine, 0.001);
            f.in.shot = true;
            f.run(0.15);
        }
        check(!f.yes && !f.all(), "a hurt engine wearing down under fire: no hits", f.yes);
        f.bullet(H::Engine, 0.011);
        check(f.yes == 1, "  a bullet in between: one", f.yes);
        f.run(1);
        ++f.in.touches;
        f.run(0.5);
        f.lose(H::Body, 0.07);  // sliding along the ground, as in the log of 2026-12-23
        f.in.shot = true;
        f.run(0.5);
        check(f.yes == 1 && f.other == 1, "half a second after a crash: no hit", f.yes);
    }
    for (int late = 0; late < 6; ++late) {
        Fight f;
        f.lose(H::Body, 0.4);
        f.lose(H::Engine, 0.3);
        f.in.shot = true;  // the game may blame the pilot
        for (int i = 0; i < late; ++i) f.frame();
        ++f.in.touches;
        f.run(1);
        check(!f.yes && f.other == 1 && !f.all(), "a crash, its jolt so many frames late: no hit", late);
    }
    {
        Fight f;
        f.lose(H::Body, 0.3);
        f.run(1);
        check(!f.yes && f.other == 1, "a loss nobody caused: no hit", f.yes);
        f.lose(H::Body, 0.05);
        f.in.shot = f.in.bird = true;
        f.run(1);
        check(!f.yes, "a bird in the rotor: no hit", f.yes);
        f.lose(H::Body, 0.3);
        f.in.explosion = true;
        ++f.in.touches;
        f.run(1);
        check(f.yes == 1, "an explosion counts, though it throws the helicopter about", f.yes);
    }
    {
        Fight f;
        f.in.immune = true;
        for (int i = 0; i < 200; ++i) {
            f.lose(H::Engine, 0.003);
            f.in.shot = true;
            f.frame();
        }
        f.in.immune = false;
        f.run(1);
        check(!f.yes && !f.other, "invincible: nothing, and nothing made up for afterwards", f.yes);
        f.bullet(H::Engine, 0.02);
        check(f.yes == 1, "  then hits count again", f.yes);
        f.lose(H::Tank, 0.3);
        f.in.shot = f.in.burning = true;
        for (int i = 0; i < 100; ++i) {
            f.frame();
            f.lose(H::Engine, 0.003);  // the flames
        }
        check(f.yes == 2 && !f.other, "a hit that sets it on fire still counts", f.yes);
        f.in.burning = false;
        f.run(1);
        f.in.health = {{1, 1, 1, 1}};
        f.in.shot = true;
        f.run(1);
        check(f.yes == 2, "a repair is no hit", f.yes);
        f.h.reset();
        f.in.health = {{0.4, 0.4, 0.4, 0.4}};
        f.in.shot = true;
        f.run(1);
        check(f.yes == 2, "another helicopter that is damaged already: no hit", f.yes);
        f.in.health = {{-1, -1, NAN, -1}};
        f.in.shot = true;
        f.run(1);
        f.in.health = {{0.2, 0.2, 0.2, 0.2}};
        f.in.shot = true;
        f.run(1);
        check(f.yes == 2, "health the game doesn't give: no hit", f.yes);
    }

    std::printf("-- what it breaks\n");
    constexpr int kRuns = 4000;
    const auto share = [&](auto shoot) {
        double n = 0;
        for (int i = 0; i < kRuns; ++i) {
            Fight f(i * 7919 + 1);
            shoot(f);
            n += f.all() > 0;
        }
        return n / kRuns;
    };
    const double one = share([](Fight& f) { f.bullet(H::Body, 0.02); });
    check(one > 0.08 && one < 0.18, "one bullet of 2 % breaks something, share", one);
    const double burst = share([](Fight& f) {
        for (int i = 0; i < 15; ++i) f.bullet(H::Body, 0.02);
    });
    const double rocket = share([](Fight& f) { f.bullet(H::Body, 0.3); });
    check(burst > 0.8 && std::fabs(burst - rocket) < 0.05, "15 of them do as often as one hit of 30 %", burst - rocket);
    double sum[2] = {};
    for (int fps = 0; fps < 2; ++fps)
        for (int i = 0; i < kRuns; ++i) {
            Fight f(i * 7919 + 1, fps ? 1 / 144. : 1 / 25.);
            for (int k = 0; k < 5; ++k) f.bullet(H::Body, 0.02);
            sum[fps] += f.all();
        }
    check(std::fabs(sum[0] / sum[1] - 1) < 0.1, "as much at 25 as at 144 frames a second", sum[0] / sum[1]);

    int seen[H::kParts][sys::kFaults] = {}, tailBySmall = 0, wrong = 0, barred = 0;
    double worst = 0;
    for (int p = 0; p < H::kParts; ++p)
        for (int i = 0; i < kRuns; ++i) {
            Fight f(i * 104729 + p);
            f.bullet(H::Part(p), 0.02);
            tailBySmall += f.broke[sys::TailRotor];
            for (int k = 1; k < sys::kFaults; ++k)
                if (k != sys::RadarOut) worst = std::max(worst, f.active.level[k]);
            Fight g(i * 104729 + p);
            g.barred = true;
            g.bullet(H::Part(p), 0.5);
            barred += g.broke[sys::RadarOut] + g.broke[sys::FuelLeak];
            Fight big(i * 104729 + p);
            big.bullet(H::Part(p), 0.5);
            for (int k = 0; k < sys::kFaults; ++k) seen[p][k] += big.broke[k];
        }
    for (sys::Fault f : {sys::WholeTail, sys::MainRotor, sys::StuckPedals, sys::EngineOut, sys::Overheat,
                         sys::EngineFire, sys::Icing, sys::BirdStrike})
        for (auto& s : seen) wrong += s[f];
    check(!tailBySmall, "one bullet never takes the tail rotor", tailBySmall);
    check(worst > 0 && worst < 0.3, "one bullet: at worst so bad", worst);
    check(!barred, "what is switched off doesn't break", barred);
    check(!wrong, "nothing that isn't meant to", wrong);
    int missing = 0;
    for (sys::Fault f : {sys::PartialPower, sys::Gearbox, sys::FuelLeak, sys::Hydraulics, sys::BladeDamage,
                         sys::Displays, sys::RadarOut, sys::TailRotor})
        missing += !seen[H::Body][f];
    check(!missing, "a hit on the body can break any of the eight", missing);
    check(seen[H::Engine][sys::PartialPower] > kRuns / 2, "the engine hit: mostly power",
          seen[H::Engine][sys::PartialPower]);
    check(seen[H::Tank][sys::FuelLeak] > kRuns / 2, "the fuel tank hit: a leak", seen[H::Tank][sys::FuelLeak]);

    std::printf("-- with the rest of the failures\n");
    {
        faults::Director d;
        d.start(sys::FuelLeak, 0.24);
        sys::Active a = d.tick(0.02, true, false, 0, 0);
        check(a.of(sys::FuelLeak) == 0.24, "is on", a.of(sys::FuelLeak));
        for (int i = 0; i < 50 * 9; ++i) a = d.tick(0.02, false, true, 0, 0);
        check(!a.on(sys::FuelLeak), "repaired by standing on the ground", a.of(sys::FuelLeak));
        d.allow(sys::RadarOut, false);
        check(!d.allowed(sys::RadarOut) && d.allowed(sys::FuelLeak), "knows what is switched off", 0);
    }
    std::printf(bad ? "%d FAILED\n" : "all ok\n", bad);
    return bad != 0;
}
