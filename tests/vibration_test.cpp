// Shakes a made-up helicopter with vibration.h.
#include <cstdio>
#include "systems/vibration.h"

static int bad = 0;
static void check(bool ok, const char* what, double v) {
    std::printf("%s  %-78s %9.3f\n", ok ? "ok  " : "FAIL", what, v);
    if (!ok) ++bad;
}
static Vibration::In cruise() {
    Vibration::In in;
    in.dt = 1 / 60.;
    in.flying = true;
    in.airspeed = 50;
    in.agl = 100;
    in.r.over = 0.7;
    return in;
}
template <class F>
static double after(double seconds, F change) {
    Vibration v;
    Vibration::In in = cruise();
    v.tick(in);
    change(in, v);
    for (double t = 0; t < seconds; t += in.dt) v.tick(in);
    return v.level;
}

int main() {
    using In = Vibration::In;
    using V = Vibration;
    double x = after(3, [](In&, V&) {});
    check(x == 0, "a calm cruise is still", x);
    x = after(3, [](In& in, V&) { in.airspeed = 0; });
    check(x == 0, "so is a hover", x);
    x = after(3, [](In& in, V&) { in.r.thrustG = 1.4; });
    check(x == 0, "and a gentle turn", x);
    x = after(3, [](In& in, V&) { in.r.vrs = 1; });
    check(x > 0.6, "a vortex ring shakes hard", x);
    const double light = after(3, [](In& in, V&) { in.shake = 0.2; }),
                 heavy = after(3, [](In& in, V&) { in.shake = 0.8; });
    check(light > 0.1 && heavy > 2 * light, "a worse blade shakes more", heavy);
    x = after(3, [](In& in, V&) { in.r.thrustG = 2.5; });
    check(x > 0.15 && x < 0.5, "a hard turn can be felt", x);
    x = after(3, [](In& in, V&) { in.r.over = 1.1; });
    check(x > 0.3, "too fast", x);
    x = after(3, [](In& in, V&) { in.airspeed = 9; });
    check(x > 0.05 && x < 0.15, "a light shudder when it leaves its own wash", x);
    x = after(3, [](In& in, V&) {
        in.airspeed = 9;
        in.agl = 0;
    });
    check(x == 0, "not on the ground", x);
    x = after(3, [](In& in, V&) { in.r.rpm = 0.6; });
    check(x > 0.2, "a slow rotor", x);
    x = after(3, [](In& in, V&) { in.rotor = false; });
    check(x > 0.4, "no rotor", x);
    x = after(3, [](In& in, V&) {
        in.r.vrs = in.shake = in.r.slip = 5;
        in.r.thrustG = in.r.over = 9;
    });
    check(x <= 1 && x > 0.9, "everything at once stays within 1", x);
    x = after(0.05, [](In& in, V&) {
        ++in.touches;
        in.jolt = 6;
    });
    check(x > 0.4, "a hard touch is a knock", x);
    x = after(1, [](In& in, V&) {
        ++in.touches;
        in.jolt = 6;
    });
    check(x == 0, "that is soon over", x);
    x = after(0.02, [](In&, V& v) { v.knock(0.5); });
    check(x > 0.4, "so is a bullet", x);
    x = after(1, [](In& in, V&) {
        in.flying = false;
        in.starting = 0.5;
    });
    check(x > 0.08 && x < 0.15, "it rocks while the rotor gets going", x);
    x = after(1, [](In& in, V&) {
        in.flying = false;
        in.starting = 1;
    });
    check(x == 0, "and is still once it turns", x);
    x = after(2, [](In& in, V&) { in.r.vrs = in.r.thrustG = NAN; });
    check(x == 0, "what isn't a number shakes nothing", x);
    {
        Vibration v;
        In in = cruise();
        in.touches = 7;
        in.jolt = 9;
        v.tick(in);
        check(v.level == 0, "touches from before you got in don't count", v.level);
    }
    std::printf(bad ? "\n%d FAILED\n" : "\nall ok\n", bad);
    return bad;
}
