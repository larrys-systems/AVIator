// Flies engine.h: every helicopter with the real flight model, every fault, every repair, and nonsense for input.
#include <cstdio>
#include <functional>
#include <limits>
#include <random>
#include "systems/engine.h"
#include "systems/engine_fire.h"
#include "flight/helis.h"
using namespace fl;
using eng::Engine;
using eng::In;
using eng::Out;
using eng::Settings;

static int bad = 0;
static void check(bool ok, const char* what, double v) {
    std::printf("%s  %-78s %9.3f\n", ok ? "ok  " : "FAIL", what, v);
    if (!ok) ++bad;
}
static char b[200];
template <class... A>
static const char* say(const char* f, A... a) {
    std::snprintf(b, sizeof b, f, a...);
    return b;
}
static M3 pitched(double deg) {
    M3 m;
    m.turn({deg * kDeg, 0, 0});
    return m;
}
static sys::Active with(sys::Fault f, double level = 1) {
    sys::Active a;
    a.level[f] = level;
    return a;
}
static Tuning calm() {
    Tuning t;
    t.turbulence = 0;
    return t;
}
static double hover(const Heli& h) {
    return 1 / h.power;
}
static const Heli& heli(const char* n) {
    for (const Heli& h : kHelis)
        if (std::string_view(h.name) == n) return h;
    return kHelis[0];
}

// The engine alone, fed a fixed state for T seconds or until `stop` says so. Gives back the seconds it took.
struct Bench {
    Engine e;
    const Heli* h;
    Settings s;
    sys::Active a;
    In in;
    Out o;
    double fps = 60, t = 0;
    bool flames = true;  // the game lights the fire when asked
    explicit Bench(const Heli& heli_, double fuel = 1) : h(&heli_) {
        e.enter(heli_, fuel);
        in.torque = hover(heli_);
        in.agl = 100;
        in.health = 1;
    }
    double run(double T, const std::function<bool(const Out&)>& stop = {}) {
        double s0 = 0;
        for (; s0 < T; s0 += in.dt, t += in.dt) {
            in.dt = 1 / fps;
            in.burning = flames && o.wantsFire;
            o = e.tick(in, a, *h, s);
            if (stop && stop(o)) break;
        }
        return s0;
    }
};

// Engine and flight model together, as the plugin has them.
struct Flight {
    Engine e;
    Model f;
    const Heli* h;
    Settings s;
    sys::Active a;
    Out o;
    double fps = 60, lever = 0.5, pitch = 0;
    bool full = false;
    explicit Flight(const Heli& heli_, double v = 0) : h(&heli_) {
        e.enter(heli_);
        f.reset(heli_, {0, v, 0}, {});
        f.out.torque = hover(heli_);
    }
    void step() {
        In in;
        in.dt = 1 / fps;
        in.torque = f.out.torque;
        in.rpm = f.out.rpm;
        in.airspeed = f.out.airspeed;
        in.agl = 300;
        in.health = 1;
        o = e.tick(in, a, *h, s);
        if (full)
            lever = 1;
        else {  // holds its height
            lever = clamp(lever + (-f.vel.z * 0.15 - (f.vel.z - was) * fps * 0.15) * in.dt, 0, 1);
        }
        was = f.vel.z;
        Controls c;
        c.collective = lever;
        c.engine = o.engine;
        c.fx = o.fx;
        f.step(c, pitched(pitch), 300, calm(), in.dt);
    }
    double run(double T, const std::function<bool()>& stop = {}) {
        double t = 0;
        for (; t < T; t += 1 / fps) {
            step();
            if (stop && stop()) break;
        }
        return t;
    }

private:
    double was = 0;
};

static void fuelTests() {
    std::printf("-- fuel\n");
    for (const Heli& h : kHelis) {
        Bench c(h);
        c.in.torque = 0.6;
        const double real = c.run(4 * 3600, [](const Out& o) { return !o.engine; }) / 60;
        Bench w(h);
        w.s.heat = false;
        w.in.torque = 1.05;
        const double full = w.run(4 * 3600, [](const Out& o) { return !o.engine; }) / 60;
        Bench g(h);
        g.in.torque = 0;
        const double idle = g.run(4 * 3600, [](const Out& o) { return !o.engine; }) / 60;
        check(real > 12 && real < 24.5, say("%s: minutes at 60 %% (full power %.1f, idle %.1f)", h.name, full, idle),
              real);
        check(idle / full > 2 && idle / full < 3.1, "  idle against full power, times as long", idle / full);
        Bench n(h);
        n.run(1);
        const double say0 = n.o.part.fuelMinutes, took = n.run(9999, [](const Out& o) { return !o.engine; }) / 60;
        check(std::fabs(say0 - took) < 0.15 * took, "  said at the start of a hover, minutes; off by", say0 - took);
        check(n.o.part.flameout && n.o.part.fuel == 0 && n.o.part.fuelMinutes == 0 && n.o.fx.power == 0,
              "  then it flames out; what is left of the weight", n.o.fx.load);
        check(n.o.fx.load >= 0.85 && n.o.fx.load <= 0.9, "    in range", n.o.fx.load);
    }
    const Heli& h = heli("maverick");
    {
        Bench x(h), y(h);
        x.s.burn = 1;
        y.s.burn = 10;
        x.run(120);
        y.run(120);
        check(std::fabs((1 - x.e.fuel()) * 10 / (1 - y.e.fuel()) - 1) < 1e-6, "burn 10 is ten times burn 1",
              (1 - y.e.fuel()) / (1 - x.e.fuel()));
        check(x.o.part.fuelMinutes / y.o.part.fuelMinutes > 10 && x.o.part.fuelMinutes / y.o.part.fuelMinutes < 12,
              "  and the minutes say so", x.o.part.fuelMinutes);
    }
    {
        Bench x(h);
        check(std::fabs(x.e.fuel() - 1) < 1e-9, "a new one is full", x.e.fuel());
        x.run(1);
        check(x.o.fx.load > 0.999, "  full tank: the weight in the table", x.o.fx.load);
        x.s.burn = 0;
        x.run(1);
        check(x.o.part.fuelMinutes == -1 || x.o.part.fuelMinutes == 999, "burn 0: minutes unknown, not infinite",
              x.o.part.fuelMinutes);
    }
    {
        Bench x(h, 0.4);
        check(std::fabs(x.e.fuel() - 0.4) < 1e-9, "one you get back into has what you left in it", x.e.fuel());
    }
    {
        Bench x(h, 0.5);
        x.in.running = false;
        x.run(60);
        check(x.e.fuel() == 0.5 && x.o.engine, "switched off it burns nothing", x.e.fuel());
    }
    {
        Bench x(h, 0.5);
        x.in.torque = 1.0;
        x.run(3);
        const double m0 = x.o.part.fuelMinutes;
        x.in.torque = 0.3;
        x.in.dt = 1 / 60.;
        const double m1 = x.e.tick(x.in, x.a, h, x.s).part.fuelMinutes;
        check(std::fabs(m1 - m0) < 0.05, "minutes left don't jump with the lever", m1 - m0);
        x.run(30);
        check(x.o.part.fuelMinutes > m0 * 1.3, "  they follow within half a minute", x.o.part.fuelMinutes - m0);
    }
    {
        Bench x(h, 0.002);
        x.run(60);
        check(!x.o.engine, "out of fuel in the air: it stops", x.o.part.fuelMinutes);
        x.run(120);
        check(!x.o.engine, "  and stays stopped", 0);
        x.in.standing = true;
        x.run(2.5);
        check(!x.o.part.refuelling && !x.o.engine, "  on the ground: nothing for the first seconds", x.e.fuel());
        const double on = 2.5 + x.run(60, [](const Out& o) { return o.engine; });
        check(on < 6, "  then fuel comes and it starts, s", on);
        check(x.o.part.refuelling, "  and it says it is refuelling", x.e.fuel());
        const double full = on + x.run(60, [](const Out& o) { return !o.part.refuelling; });
        check(full > 17 && full < 24 && x.e.fuel() == 1, "  full after, s", full);
        int flips = 0;
        bool was = false;
        for (int i = 0; i < 60 * 600; ++i) {
            x.run(1 / 61.);
            flips += x.o.part.refuelling != was;
            was = x.o.part.refuelling;
        }
        check(flips == 0 && x.e.fuel() == 1, "  stays full for ten minutes without starting over", flips);
        x.in.standing = false;
        x.run(60);
        check(x.e.fuel() < 1 && !x.o.part.refuelling, "  off again: it burns", x.e.fuel());
    }
    {
        Bench x(h, 0.5);
        for (int i = 0; i < 40; ++i) {
            x.in.standing = true;
            x.run(1);
            x.in.standing = false;
            x.run(1);
        }
        check(x.e.fuel() < 0.5, "skids touching now and then is not refuelling", x.e.fuel());
    }
    {
        Bench x(h, 0.5);
        x.in.standing = true;
        for (int i = 0; i < 300; ++i) {
            x.run(1);
            x.in.standing = false;
            x.run(1 / 60.);
            x.in.standing = true;
        }
        check(x.e.fuel() > 0.99, "a skid that lifts for one frame doesn't stop it", x.e.fuel());
    }
    {
        Bench x(h, 0.001);
        x.s.fuel = false;
        x.run(300);
        check(x.o.engine && x.o.part.fuel == -1 && x.o.part.fuelMinutes == -1 && x.o.fx.load == 1,
              "fuel off: never runs dry, not shown, full weight", x.o.part.fuel);
    }
    {
        Bench x(h, 0.001);
        x.run(60);
        x.s.fuel = false;
        x.run(1);
        check(x.o.engine && !x.o.part.flameout, "fuel switched off after a flameout: it runs again", 1);
        x.s.fuel = true;
        x.run(1);
        check(x.o.engine, "  and back on: some in the tank", x.e.fuel());
    }
    {
        Heli odd = kHelis[0];
        odd.name = "somethingelse";
        for (double m : {900., 6000., 40000.}) {
            odd.mass = m;
            const eng::Tank t = eng::tankOf(odd);
            check(t.hours >= 2 && t.hours <= 4 && t.share > 0.09 && t.share < 0.16,
                  say("one it doesn't know, %.0f kg: hours", m), t.hours);
        }
        odd.name = nullptr;
        odd.mass = NAN;
        check(std::isfinite(eng::tankOf(odd).hours), "  no name, no mass", eng::tankOf(odd).hours);
    }
    {
        Bench x(kHelis[0], 0.3);
        x.run(5);
        x.h = &kHelis[1];
        x.run(0.1);
        check(x.e.fuel() > 0.99, "another helicopter without enter(): starts new", x.e.fuel());
    }
}

static void leakTests() {
    std::printf("-- fuel leak\n");
    const Heli& h = heli("polmav");
    {
        Bench x(h);
        x.a = with(sys::FuelLeak);
        const double t = x.run(9999, [](const Out& o) { return !o.engine; });
        check(t > 150 && t < 200, "full tank gone at level 1 (burning at 10 too), s", t);
        check(x.o.part.flameout, "  flameout", 1);
        x.a = {};
        x.run(0.1);
        check(x.o.engine && x.e.fuel() > 0.24, "  taken back in the air: it runs, with", x.e.fuel());
    }
    {
        Bench x(h);
        x.a = with(sys::FuelLeak, 0.5);
        x.run(5);
        check(x.o.part.leak, "it says it leaks", x.o.part.fuelMinutes);
        const double m = x.o.part.fuelMinutes, t = x.run(9999, [](const Out& o) { return !o.engine; }) / 60;
        check(std::fabs(m - t) < 0.4, "  half a leak, minutes; what it said was off by", m - t);
        check(t > 4 && t < 6, "  minutes", t);
    }
    {
        Bench x(h);
        x.a = with(sys::FuelLeak);
        x.run(60);
        const double f = x.e.fuel();
        x.a = {};
        x.run(0.1);
        check(std::fabs(x.e.fuel() - f) < 0.01 && !x.o.part.leak, "mended: what ran out stays lost", x.e.fuel());
    }
    {
        Bench x(h, 0.1);
        x.a = with(sys::FuelLeak);
        x.in.standing = true;
        x.run(60);
        check(x.e.fuel() > 0.95 && x.o.engine, "standing it fills faster than it leaks", x.e.fuel());
    }
    {
        Bench x(h, 0.5);
        x.s.fuel = false;
        x.a = with(sys::FuelLeak);
        x.run(300);
        check(x.o.engine && !x.o.part.leak, "fuel off: no leak", 0);
    }
}

static void heatTests() {
    std::printf("-- temperature\n");
    for (const Heli& h : kHelis) {
        Flight f(h);
        f.run(120);
        const double hov = f.o.part.temp, q = f.f.out.torque;
        check(hov > 0.5 && hov < 0.75, say("%s: hover settles at (torque %.2f)", h.name, q), hov);
        f.full = true;
        const double red = f.run(600, [&] { return f.o.part.temp >= 1; }), q1 = f.f.out.torque;
        check(red > 55 && red < 80, say("  W held from the hover (torque %.2f): red line after, s", q1), red);
        const double dead = f.run(600, [&] { return !f.o.engine; });
        check(dead > 35 && dead < 65, say("  W still held (power down to %.2f): it goes after another, s", 1 - 0.18),
              dead);
        Flight c(h, 35);
        c.pitch = -5;
        c.run(180);
        check(c.o.part.temp > 0.45 && c.o.part.temp < 0.75 && std::fabs(c.f.vel.z) < 0.5,
              say("  cruise at %.0f m/s (torque %.2f) settles at", c.f.vel.y, c.f.out.torque), c.o.part.temp);
        c.full = true;
        const double fast = c.run(600, [&] { return c.o.part.temp >= 1; });
        check(fast > red * 0.98 && fast < 130, "  W held from the cruise: red line after, s", fast);
        Flight r(h);
        r.run(60);
        r.full = true;
        r.run(600, [&] { return r.o.part.temp >= 1.12; });
        check(r.o.engine && r.o.fx.power < 0.96 && r.o.fx.power > 0.85, "  past the red line it fades, power",
              r.o.fx.power);
        r.full = false;
        r.lever = 0.5;
        const double under = r.run(300, [&] { return r.o.part.temp < 1; }),
                     cool = under + r.run(300, [&] { return r.o.part.temp < hov + 0.08; });
        check(r.o.engine && under < 20 && cool > 25 && cool < 65,
              say("  let go at 1.12: below red after %.0f s, normal after, s", under), cool);
    }
    const Heli& h = heli("maverick");
    {
        Bench x(h);
        x.s.burn = 1;
        x.in.torque = 0.9;
        x.run(900);
        check(x.o.part.temp < 1 && x.o.part.temp > 0.8, "90 % for a quarter of an hour stays below", x.o.part.temp);
        x.in.torque = 0.96;
        x.run(900, [](const Out& o) { return o.part.temp > 1; });
        check(x.o.part.temp > 1, "  96 % does not", x.o.part.temp);
    }
    {
        Bench x(h), y(h);
        x.in.torque = y.in.torque = 1.05;
        y.in.rain = 1;
        const auto red = [](const Out& o) { return o.part.temp >= 1; };
        const double dry = x.run(300, red), wet = y.run(300, red);
        check(wet > dry + 3 && wet < dry * 1.3, "rain gives a little more time, s", wet - dry);
    }
    {
        Bench x(h);
        x.in.torque = 1.05;
        double prev = 1, jump = 0;
        x.run(300, [&](const Out& o) {
            if (o.engine) {
                jump = std::max(jump, std::fabs(o.fx.power - prev));
                prev = o.fx.power;
            }
            return !o.engine;
        });
        check(jump < 0.001, "power fades without a step, biggest per frame", jump);
        check(prev > 0.78 && prev < 0.88, "  down to", prev);
        x.run(300);
        check(!x.o.engine && x.o.part.powerLost == 1 && !x.o.part.flameout,
              "overheated to death: it stays dead in the air", x.o.part.temp);
        x.in.standing = true;
        const double t = x.run(300, [](const Out& o) { return o.engine; });
        check(t < 15, "  after standing a while it starts, s", t);
    }
    {
        Bench x(h);
        x.in.torque = 1.05;
        x.run(300, [](const Out& o) { return !o.engine; });
        x.in.standing = true;
        const double t = x.run(300, [](const Out& o) { return o.engine; });
        check(t > 5 && t < 30, "  straight from the red to the ground, s", t);
        x.run(5);
        check(x.o.engine, "  and it keeps running", 1);
    }
    {
        Bench x(h);
        x.s.heat = false;
        x.in.torque = 1.05;
        x.a = with(sys::Overheat);
        x.run(600);
        check(x.o.engine && x.o.part.temp == -1 && x.o.fx.power == 1, "heat off: full power for ever", x.o.part.temp);
    }
    {
        Bench x(h);
        x.in.standing = true;
        x.in.torque = 1.05;
        x.run(600);
        check(x.o.engine && x.o.part.temp < 0.6, "standing with an old full-power reading: no harm", x.o.part.temp);
    }
    {
        Bench x(h);
        x.in.running = false;
        x.run(300);
        check(x.o.part.temp < 0.05 && x.o.engine, "switched off it gets cold", x.o.part.temp);
        Bench y = x;
        y.e.setTemp(0.4);
        y.in.running = true;
        y.run(1);
        check(std::fabs(y.o.part.temp - 0.4) < 0.02, "  started by hand: it goes on from the start's temperature",
              y.o.part.temp);
        x.in.running = true;
        const double t = x.run(300, [](const Out& o) { return o.part.temp > 0.5; });
        check(t < 60, "  and warm again after, s", t);
    }

    std::printf("-- cooling damaged\n");
    for (const Heli& k : kHelis) {
        Flight f(k);
        f.run(60);
        f.a = with(sys::Overheat);
        const double red = f.run(900, [&] { return f.o.part.temp >= 1; });
        check(red > 50 && red < 125, say("%s: hovering, red line after, s", k.name), red);
        const double dead = f.run(1800, [&] { return !f.o.engine; });
        std::printf("        and hovering on it %s %.0f s\n", f.o.engine ? "still runs after" : "dies after another",
                    dead);
        check(dead > 35, "  time to land after the red line, s", dead);
        Bench l(k);
        l.s.burn = 1;
        l.a = with(sys::Overheat);
        l.in.torque = 0.42;
        l.in.airspeed = 30;
        l.run(1200);
        check(l.o.engine && l.o.part.temp < 1, "  20 minutes at 42 % power, moving: alive at", l.o.part.temp);
        Bench w(k);
        w.a = with(sys::Overheat);
        w.in.torque = 1.05;
        const double fast = w.run(300, [](const Out& o) { return !o.engine; });
        check(fast > 40 && fast < 90, "  W held: gone after, s", fast);
        w.a = {};
        w.in.torque = hover(k);
        w.run(0.1);
        check(w.o.engine, "  taken back in the air: it runs", w.o.part.temp);
        w.run(60);
        check(w.o.engine && w.o.part.temp < 0.75, "    and cools down", w.o.part.temp);
    }
    {
        Bench x(h);
        x.a = with(sys::Overheat, 0.5);
        x.run(900);
        check(x.o.part.temp > 0.75 && x.o.part.temp < 1, "half of it: a hover runs warm, not red", x.o.part.temp);
    }
    {
        Bench x(h);
        x.a = with(sys::Overheat);
        x.in.torque = 1.05;
        x.run(300, [](const Out& o) { return !o.engine; });
        x.in.standing = true;
        x.run(60);
        check(!x.o.engine, "cooked by it, on the ground, not mended: stays dead", 0);
        x.a = {};
        x.run(0.1);
        check(x.o.engine, "  mended: starts", 1);
    }
}

static void powerTests() {
    std::printf("-- loses power\n");
    for (const Heli& h : kHelis) {
        Engine e;
        e.enter(h);
        In in;
        in.dt = 1 / 60.;
        in.torque = 0.6;
        double lo = 9, hi = 0, sum = 0;
        const int n = 60 * 120;
        for (int i = 0; i < n; ++i) {
            const double p = e.tick(in, with(sys::PartialPower), h, {}).fx.power;
            lo = std::min(lo, p);
            hi = std::max(hi, p);
            sum += p;
        }
        check(hi <= 0.615 && lo > 0.5 && std::fabs(sum / n - 0.595) < 0.015,
              say("%s: power %.2f to %.2f, on average", h.name, lo, hi), sum / n);
        Flight f(h);
        f.a = with(sys::PartialPower);
        f.full = true;
        double up = -99;
        f.run(20, [&] {
            up = std::max(up, f.f.vel.z);
            return false;
        });
        check(f.f.vel.z < -0.8 && up < 4,
              say("  W held in a hover (%.1f up at first, on the rotor's momentum): sinks, m/s", up), f.f.vel.z);
        for (double k = 0.4; k < 1; k += 0.1) {
            Model m;
            m.reset(h, {}, {});
            Controls c;
            c.collective = k;
            c.fx.power = hi;
            for (int i = 0; i < 60 * 20; ++i) m.step(c, {}, 300, calm(), 1 / 60.);
            if (m.vel.z > -0.5) check(false, "  holds a hover all the same, lever at", k);
        }
        double from = 0, to = 0;  // the speeds at which it holds its height, best over nose angle and lever
        for (double p = -1; p >= -14; p -= 0.5)
            for (double k = 0.3; k <= 1; k += 0.05) {
                Model m;
                m.reset(h, {0, 32, 0}, {});
                Controls c;
                c.collective = k;
                c.fx.power = sum / n;
                for (int i = 0; i < 60 * 40; ++i) m.step(c, pitched(p), 300, calm(), 1 / 60.);
                if (m.vel.z > -0.3 && m.vel.z < 1.5) {
                    if (!from || m.vel.y < from) from = m.vel.y;
                    to = std::max(to, m.vel.y);
                }
            }
        check(from > 0 && from <= 25 && to > std::min(33.0, 0.65 * h.vne),
              say("  flies level from %.0f m/s, up to", from), to);
        Flight g(h, 32);
        g.a = with(sys::PartialPower);
        g.pitch = -4;
        g.run(240);
        check(g.o.engine && std::fabs(g.f.vel.z) < 0.6 && g.o.part.temp < 0.95,
              say("  4 minutes level at %.0f m/s, temperature", g.f.vel.y), g.o.part.temp);
    }
    const Heli& h = heli("maverick");
    const auto at = [&](double l, double health = 1) {
        Bench x(h);
        x.a = with(sys::PartialPower, l);
        x.in.health = health;
        x.run(1);
        return x.o.part.powerLost;
    };
    check(at(0.5) > 0.08 && at(0.5) < 0.2, "half of it: noticeable, mild; lost", at(0.5));
    check(at(0.1) < 0.03, "a tenth: hardly", at(0.1));
    {
        double p = -1;
        bool up = true;
        for (double l = 0; l <= 1; l += 0.05) {
            up &= at(l) > p;
            p = at(l);
        }
        check(up, "always more with the level, up to", p);
    }
    {
        Bench x(h);
        x.a = with(sys::PartialPower);
        x.run(5);
        check(x.o.fx.shake > 0.03 && x.o.fx.shake < 0.4, "it shakes a little", x.o.fx.shake);
        x.a = {};
        x.run(0.1);
        check(x.o.fx.power == 1 && x.o.fx.shake == 0, "taken back: all there", x.o.fx.power);
    }
    std::printf("-- damage\n");
    check(at(0, 1) == 0 && at(0, 0.998) == 0 && at(0, 0.6) == 0 && at(0, -1) == 0 && at(0, NAN) == 0,
          "health 1, 0.998, 0.6, unknown: nothing lost", at(0, 0.6));
    {
        double p = 0;
        bool up = true;
        for (double v = 0.58; v > 0.05; v -= 0.02) {
            up &= at(0, v) > p;
            p = at(0, v);
        }
        check(up && p > 0.4 && p < 0.55, "less and less below 0.6; lost at 0.05", p);
        check(at(0, 0.4) > 0.05 && at(0, 0.4) < 0.2, "  at 0.4", at(0, 0.4));
        check(at(0, 0) < 0.55, "  at 0", at(0, 0));
    }
}

// The game's side of the fire: it catches after `delay` seconds, or never (-1).
static void realFireTests() {
    std::printf("-- the game's own fire\n");
    const double dt = 1 / 60.;
    struct Fake {
        EngineFire f;
        double delay = 0.1, lit = -1, t = 0;
        bool on = false;
        int lights = 0, douses = 0, failed = 0;
        void run(double T, double dt, bool want) {
            for (double x = 0; x < T; x += dt, t += dt) {
                if (lit >= 0 && delay >= 0 && t - lit >= delay) on = true, lit = -1;
                const auto d = f.tick(dt, want, on);
                if (d.light) ++lights, lit = t;
                if (d.douse) ++douses, on = false, lit = -1;
                failed += d.failed;
            }
        }
    };
    {
        Fake g;
        g.run(5, dt, false);
        check(!g.lights && !g.douses, "no failure: the game is left alone", g.lights + g.douses);
        g.on = true;
        g.run(5, dt, false);
        check(!g.douses && !g.f.burning, "  a fire that isn't ours isn't put out", g.douses);
    }
    {
        Fake g;
        g.run(0.05, dt, true);
        check(g.lights == 1 && !g.f.burning, "asked for, not burning yet: no warning", g.lights);
        g.run(20, dt, true);
        check(g.lights == 1 && g.f.burning, "it burns, asked for once", g.lights);
        g.on = false;
        g.run(0.2, dt, true);
        check(g.f.burning, "  a flicker doesn't count", g.f.burning);
        g.run(0.35, dt, true);
        check(g.lights == 2, "  gone out by itself: lit again", g.lights);
        g.run(2, dt, true);
        check(g.f.burning && g.f.possible, "  and burns", g.lights);
        g.run(5, dt, false);
        check(g.douses == 1 && !g.on && !g.f.burning, "repaired: put out", g.douses);
    }
    {
        Fake g;
        g.on = true;
        g.run(2, dt, true);
        check(!g.lights && g.f.burning, "burning already when the failure comes: not lit again", g.lights);
        g.run(5, dt, false);
        check(g.douses == 1 && !g.on, "  and put out with it", g.douses);
    }
    {
        Fake g;
        g.delay = -1;
        g.run(20, dt, true);
        check(g.failed == 1 && !g.f.possible && !g.f.burning, "never catches: given up", g.lights);
        const int n = g.lights;
        g.f.reset();
        g.run(20, dt, true);
        check(g.lights == n && !g.f.burning, "  for good, in the next helicopter too", g.lights);
    }
    for (const double fps : {10., 60.}) {  // as measured in the game: 0.15 of its health a second
        FireProof f;
        float health = 0.98f;
        const auto burn = [&](double T) {
            for (double t = 0; t < T; t += 1 / fps) {
                health = std::max(0.f, health - float(0.15 / fps));
                if (const float k = f.tick(true, health); k >= 0) health = k;
            }
        };
        burn(60);
        check(health > 0.95f, "the game's flames don't ruin the engine before its time", health);
        health -= 0.4f;
        burn(10);
        check(health > 0.5f && health < 0.6f, "  a crash meanwhile counts", health);
        check(f.tick(false, 0.3f) < 0, "  no flames: left alone", 0);
        float whole = 1000;  // on a big scale, in whole numbers
        FireProof w;
        for (int i = 0; i < 600; ++i)
            if (const float k = w.tick(true, --whole); k >= 0) whole = k;
        check(whole >= 998, "  the same for health up to 1000", whole);
    }
    {
        FireShield f;
        f.tick(false, 2);
        check(!f.up, "no fire: it can be damaged", f.up);
        f.tick(true, 2);
        check(f.up, "  it burns: the game can't blow it up", f.up);
        f.tick(true, 3);
        f.tick(true, 3);
        check(!f.up, "  crashed: it can again, for this fire", f.up);
        f.tick(false, 3);
        f.tick(true, 3);
        check(f.up, "  the next fire starts anew", f.up);
    }
    {
        Bench x(heli("swift"));
        x.flames = false;
        x.a = with(sys::EngineFire);
        x.run(200);
        check(x.o.wantsFire && x.o.engine && !x.o.part.fire && x.o.fx.power == 1, "no flames: no fire, no damage",
              x.o.fx.power);
    }
}

static void fireTests() {
    std::printf("-- fire, engine out\n");
    const Heli& h = heli("swift");
    {
        Bench x(h);
        x.a = with(sys::EngineFire);
        x.run(1);
        check(x.o.part.fire && x.o.part.fireLeft > 58 && x.o.part.fireLeft < 60, "it burns; s left", x.o.part.fireLeft);
        check(x.o.fx.power == 1, "  full power at first", x.o.fx.power);
        x.run(49);
        check(x.o.fx.power < 0.9 && x.o.fx.power > 0.6, "  10 s before the end", x.o.fx.power);
        const double t = 50 + x.run(100, [](const Out& o) { return !o.engine; });
        check(std::fabs(t - 60) < 0.2, "  the engine goes after, s", t);
        check(!x.o.part.fire && x.o.part.fireLeft == -1, "  and the fire is out", x.o.part.fireLeft);
        x.run(100);
        check(!x.o.engine && !x.o.part.fire, "  it doesn't start again", 0);
        x.in.standing = true;
        x.run(30);
        check(!x.o.engine, "  on the ground, not mended: dead", 0);
        x.a = {};
        x.run(0.1);
        check(x.o.engine && x.o.fx.power == 1, "  mended: runs", x.o.fx.power);
    }
    {
        Bench x(h);
        x.a = with(sys::EngineFire);
        x.run(70);
        x.a = {};
        x.run(0.1);
        check(x.o.engine && x.o.part.powerLost == 0, "taken back in the air: runs", 1);
        x.a = with(sys::EngineFire);
        x.run(1);
        check(x.o.part.fire && x.o.part.fireLeft > 58, "  a new one has its own minute", x.o.part.fireLeft);
    }
    {
        Bench x(h);
        x.a = with(sys::EngineFire, 0.5);
        const double t = x.run(300, [](const Out& o) { return !o.engine; });
        check(std::fabs(t - 120) < 1, "half a fire takes, s", t);
    }
    {
        Bench x(h);
        double worst = 0;
        for (int i = 0; i < 100; ++i) {
            x.a = with(sys::EngineFire, std::min(1.0, 0.1 + i * 0.02));
            const double l = x.o.part.fireLeft;
            x.run(0.5);
            if (i > 1 && x.o.part.fire) worst = std::max(worst, x.o.part.fireLeft - l);
        }
        check(worst < 0.01, "a growing fire: the time left never grows", worst);
    }
    {
        Bench x(h);
        x.a = with(sys::EngineFire);
        x.run(20);
        x.in.standing = true;
        const double t = x.run(60, [](const Out& o) { return !o.part.fire; });
        check(t > 3 && t < 10 && x.o.engine, "landed: put out after, s", t);
        x.run(20);
        x.in.standing = false;
        x.run(120);
        check(x.o.engine && !x.o.part.fire, "  and it stays out after take-off", 0);
    }
    {
        Bench x(h);
        x.a = with(sys::EngineFire);
        x.in.torque = 1.05;
        const double t = x.run(300, [](const Out& o) { return !o.engine; });
        check(t > 55, "fire and W held: still the full minute, s", t);
    }
    {
        Bench x(h);
        x.a = with(sys::EngineOut, 0.3);
        x.run(1);
        check(!x.o.engine && x.o.part.powerLost == 1 && !x.o.part.flameout, "engine out", 1);
        const double f = x.e.fuel();
        x.run(30);
        check(x.e.fuel() == f, "  burns nothing", f);
        x.a = {};
        x.run(0.1);
        check(x.o.engine && x.o.fx.power == 1, "  taken back: runs", 1);
    }
    {
        Bench x(h);
        for (int f = 1; f < sys::kFaults; ++f)
            if (f < sys::EngineOut || f > sys::EngineFire) x.a.level[f] = 1;
        x.run(30);
        const Effects& e = x.o.fx;
        check(x.o.engine && e.power == 1 && e.shake == 0 && e.lift == 1 && e.drive == 1 && e.drag == 1 &&
                  e.heavy == 0 && !e.pedalsStuck,
              "other people's faults do nothing here", e.power);
    }
    {
        Bench x(h);
        x.run(30);
        const sys::Status d;
        const sys::Status& p = x.o.part;
        check(p.blade == d.blade && p.hydraulics == 0 && p.gearbox == 0 && !p.pedalsStuck && p.rain == 0 &&
                  p.ice == 0 && p.birdHit == 99 && p.displays == 0 && !p.radarOut,
              "fills in only its own part", p.birdHit);
    }
}

// The same flight, faults and all, at any frame rate.
static void frames() {
    std::printf("-- frame rates\n");
    struct End {
        double fuel, temp, power, red, dead, fire;
    };
    const auto fly = [](double fps, bool uneven) {
        const Heli& h = heli("valkyrie");
        End r{};
        std::mt19937 g(3);
        std::uniform_real_distribution<double> u(0.5, 1.5);
        const auto run = [&](Bench& x, double T, const std::function<bool(const Out&)>& stop = {}) {
            double t = 0;
            while (t < T) {
                if (uneven) x.fps = fps / u(g);
                t += x.run(1 / x.fps * 0.99) + 0;
                if (stop && stop(x.o)) break;
            }
            return t;
        };
        Bench x(h);
        x.fps = fps;
        run(x, 120);
        x.in.torque = 1.05;
        r.red = run(x, 300, [](const Out& o) { return o.part.temp >= 1; });
        x.in.torque = 0.7;
        run(x, 20);
        r.temp = x.o.part.temp;
        x.a = with(sys::FuelLeak, 0.5);
        run(x, 60);
        x.a = with(sys::PartialPower, 0.6);
        run(x, 60);
        r.power = 1 - x.o.part.powerLost;
        r.fuel = x.e.fuel();
        Bench y(h);
        y.fps = fps;
        y.in.torque = 1.05;
        r.dead = run(y, 300, [](const Out& o) { return !o.engine; });
        Bench z(h);
        z.fps = fps;
        z.a = with(sys::EngineFire);
        r.fire = run(z, 300, [](const Out& o) { return !o.engine; });
        return r;
    };
    const End a = fly(120, false);
    for (double fps : {22., 30., 45., 60., 240.})
        for (int un = 0; un < 2; ++un) {
            const End e = fly(fps, un);
            const double d = std::max({std::fabs(e.fuel - a.fuel) / 0.005, std::fabs(e.temp - a.temp) / 0.01,
                                       std::fabs(e.power - a.power) / 0.002, std::fabs(e.red - a.red) / 0.7,
                                       std::fabs(e.dead - a.dead) / 1.0, std::fabs(e.fire - a.fire) / 0.3});
            check(d < 1, say("%.0f fps%s against 120: share of what is allowed", fps, un ? ", uneven" : ""), d);
        }
}

static bool fine(const Out& o) {
    const sys::Status& p = o.part;
    const Effects& f = o.fx;
    for (double v : {f.power, f.drive, f.lift, f.drag, f.load, f.shake, f.heavy, p.fuel, p.fuelMinutes, p.temp,
                     p.powerLost, p.fireLeft})
        if (!std::isfinite(v)) return false;
    return f.power >= 0 && f.power <= 1 && f.load >= 0.85 && f.load <= 1 && f.shake >= 0 && f.shake <= 1 &&
           p.powerLost >= 0 && p.powerLost <= 1 && p.fuel <= 1 && p.temp <= 1.31 && p.fuelMinutes <= 999 &&
           (o.engine || f.power == 0);
}
static void nonsense() {
    std::printf("-- nonsense for input\n");
    const double inf = std::numeric_limits<double>::infinity(),
                 odd[] = {NAN, inf, -inf, 1e300, -1e300, 0, -1, 1, 0.7, 1e-300, 50};
    std::mt19937 g(11);
    const auto any = [&] { return odd[g() % std::size(odd)]; };
    int wrong = 0;
    Engine e;
    for (int i = 0; i < 2000000; ++i) {
        const Heli& h = kHelis[(i / 5000) % 9];
        In in{any(), g() % 4 != 0, g() % 3 == 0, any(), any(), any(), any(), any(), any()};
        sys::Active a;
        for (int f = 0; f < 3; ++f) a.level[g() % sys::kFaults] = any();
        Settings s;
        s.fuel = g() % 8;
        s.heat = g() % 8;
        s.burn = any();
        if (g() % 20000 == 0) e.enter(h, any());
        const Out o = e.tick(in, a, h, s);
        wrong += !fine(o) || !(e.fuel() >= 0 && e.fuel() <= 1);
    }
    check(wrong == 0, "two million random frames, results out of range", wrong);
    {
        Bench x(kHelis[2]);
        In in;
        in.dt = 1 / 60.;
        in.torque = in.rpm = in.airspeed = in.agl = in.rain = in.health = NAN;
        Out o;
        for (int i = 0; i < 6000; ++i) o = x.e.tick(in, {}, kHelis[2], {});
        check(o.engine && o.fx.power == 1 && o.part.temp < 0.75, "all NaN for 100 s: a healthy engine in a hover",
              o.part.temp);
    }
    {
        Bench x(kHelis[2]);
        x.run(1);
        const double f = x.e.fuel();
        In in = x.in;
        in.dt = 0;
        Out o;
        for (int i = 0; i < 1000; ++i) o = x.e.tick(in, {}, kHelis[2], {});
        check(x.e.fuel() == f && o.engine, "paused (dt 0): nothing moves", f);
        in.dt = 60;
        x.e.tick(in, {}, kHelis[2], {});
        check(f - x.e.fuel() < 0.001, "a frame of a minute is not a minute's fuel", f - x.e.fuel());
    }
}

// An hour in each: hovering, cruising, W held for a while, landing when the tank gets low.
static void hours() {
    std::printf("-- an hour in every helicopter\n");
    for (const Heli& h : kHelis) {
        Flight f(h);
        double hot = 0, low = 1, t = 0;
        int stops = 0;
        bool ok = true;
        std::mt19937 g(2);
        while (t < 3600) {
            const int what = g() % 4;
            f.full = what == 0;
            f.pitch = what == 1 ? 0 : -5;
            if (!f.full) f.lever = 0.5;  // W held for up to 70 s, then something else
            t += f.run(f.full ? 20 + g() % 50 : 40 + g() % 60, [&] {
                hot = std::max(hot, f.o.part.temp);
                low = std::min(low, f.e.fuel());
                ok &= fine(f.o) && f.o.engine;
                return false;
            });
            if (f.e.fuel() < 0.15) {
                In in;
                in.dt = 1 / 60.;
                in.standing = true;
                in.torque = 1;
                in.health = 1;
                for (int i = 0; i < 60 * 25; ++i) ok &= f.e.tick(in, {}, h, {}).engine;
                ++stops;
                t += 25;
                f.f.reset(h, {}, {});
            }
        }
        check(ok && hot < 1.25 && low > 0, say("%s: engine never stopped, %d fuel stops, hottest", h.name, stops), hot);
        check(stops >= 2 && stops <= 6, "  fuel stops", stops);
    }
}

int main() {
    fuelTests();
    leakTests();
    heatTests();
    powerTests();
    realFireTests();
    fireTests();
    frames();
    nonsense();
    hours();
    std::printf("%s (%d failed)\n", bad ? "FAILED" : "all good", bad);
    return bad ? 1 : 0;
}
