// Offline checks for thin air at height: airAt in flight.h, and what the helicopters and the easy collective make of it.
#include <cstdio>
#include <string>
#include "flight/control.h"
#include "flight/helis.h"
#include "systems/engine.h"
using namespace fl;

static int bad = 0;
static void check(bool ok, const std::string& what, double v) {
    std::printf("%s  %-84s %8.3f\n", ok ? "ok  " : "FAIL", what.c_str(), v);
    if (!ok) ++bad;
}

struct State {
    double climb, lever, torque, rpm, moved;
    bool hovers;
};
// On W (up 1) or with the keys let go, for half a minute at this height above the sea. Auto hover if asked for.
static State fly(const Heli& h, double sea, double up, bool hover = false) {
    Pilot p;
    p.lever = false;
    p.tune.turbulence = 0;
    p.enter(h);
    Sense s;
    s.height = 1.2;
    for (int i = 0; i < 10; ++i) p.tick(s);
    s.height = 300;
    s.inAir = true;
    s.fx.air = airAt(sea, 1);
    V3 went;
    for (double t = 0; t < 30; t += s.dt) {
        s.up = t > 4 ? up : 0;
        if (hover && !p.holding && t > 2 && t < 2.1) p.hold(true);
        const Command c = p.tick(s);
        if (c.active) s.vel = c.vel;
        s.m.turn(c.ang * s.dt);
        went = went + s.vel * s.dt;
    }
    const Readout& o = p.model.out;
    return {s.vel.z, p.collective, o.torque, o.rpm, len(went), p.holding};
}

int main() {
    check(airAt(0, 1) == 1 && airAt(-50, 1) == 1 && airAt(3000, 0) == 1, "sea level, under it, or switched off: 1",
          airAt(0, 1));
    check(std::fabs(airAt(1000, 1) - 0.9075) < 0.001, "standard atmosphere at 1000 m", airAt(1000, 1));
    check(std::fabs(airAt(2000, 1) - 0.8217) < 0.001, "  at 2000 m", airAt(2000, 1));
    check(airAt(400, 5) == airAt(2000, 1), "strength 5 at 400 m is 2000 m", airAt(400, 5));
    check(airAt(1e9, 5) > 0.3 && airAt(NAN, 1) == 1, "nonsense heights are harmless", airAt(1e9, 5));

    for (const Heli& h : kHelis) {
        const std::string n = std::string(h.name) + ": ";
        const State sea = fly(h, 0, 0), low = fly(h, 100, 0), up = fly(h, 1000, 0), w0 = fly(h, 0, 1),
                    w100 = fly(h, 100, 1), w1 = fly(h, 1000, 1), w2 = fly(h, 2000, 1), top = fly(h, 5000, 1);
        check(std::fabs(low.lever - sea.lever) < 0.01 && std::fabs(low.torque - sea.torque) < 0.005,
              n + "100 m feels like the sea, lever more", low.lever - sea.lever);
        check(std::fabs(w100.climb / w0.climb - 1) < 0.06, "  climb on W, share of it", w100.climb / w0.climb);
        check(std::fabs(up.climb) < 0.05, "  1000 m, keys let go: carries its weight, m/s", up.climb);
        check(up.lever > sea.lever + 0.03 && up.torque > sea.torque, "  with more lever", up.lever - sea.lever);
        check(w1.climb < w0.climb - 1 && w1.climb > 3, "  1000 m, W: climbs slower, m/s", w1.climb);
        check(w2.climb < w1.climb && w2.climb > 0.5, "  2000 m: slower still, m/s", w2.climb);
        check(top.climb < 0.5 && top.rpm > 0.9, "  5000 m: over its ceiling, and the rotor keeps turning, m/s",
              top.climb);
        const State held = fly(h, 1000, 0, true), high = fly(h, 5000, 0, true);
        check(held.hovers && held.moved < 1, "  auto hover at 1000 m stays, m", held.moved);
        check(!high.hovers, "  and says no at 5000 m", high.hovers);
    }
    {  // the engine has less to give, so the same torque heats it more
        const auto heat = [](double density) {
            eng::Engine e;
            e.enter(kHelis[2]);
            eng::In in;
            in.dt = 0.1;
            in.torque = 0.85;
            in.density = density;
            eng::Out o;
            for (int i = 0; i < 1200; ++i) o = e.tick(in, {}, kHelis[2], {});
            return o.part.temp;
        };
        const double sea = heat(1), high = heat(airAt(1500, 1));
        check(high > sea + 0.05, "85 % torque at 1500 m: hotter than at the sea by", high - sea);
    }
    std::printf(bad ? "%d FAILED\n" : "all passed\n", bad);
    return bad != 0;
}
