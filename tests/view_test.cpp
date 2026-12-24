// Offline checks of the view from the pilot's seat.
#include <cstdio>
#include "display/pilot_view.h"
using namespace fl;
using namespace view;
static int bad = 0;
static void check(bool ok, const char* what, double v) {
    std::printf("%s  %-72s %8.3f\n", ok ? "ok  " : "FAIL", what, v);
    if (!ok) ++bad;
}
static M3 camera(V3 a) {  // what the game makes of the angles: roll, then pitch, then heading
    M3 m;
    m.turn({0, 0, a.z});
    m.turn(m.r * a.x);
    m.turn(m.f * a.y);
    return m;
}
static double apart(const M3& a, const M3& b) {
    return std::max({len(a.r - b.r), len(a.f - b.f), len(a.u - b.u)});
}

int main() {
    double worst = 0;
    for (int z = -180; z <= 180; z += 30)
        for (int x = -85; x <= 85; x += 17)
            for (int y = -180; y <= 180; y += 30) {
                const M3 m = camera(V3{double(x), double(y), double(z)} * kDeg);
                worst = std::max(worst, apart(m, camera(angles(m))));
            }
    check(worst < 1e-6, "the angles give the camera back, in every attitude", worst);
    for (int x : {-90, 90}) {
        const M3 m = camera(V3{double(x), 0, 40} * kDeg);
        check(finite(angles(m)) && apart(m, camera(angles(m))) < 1e-4, "  straight up and down, too", x);
    }

    M3 heli = camera(V3{10, 35, 120} * kDeg);
    Look look;
    Shot s = shot(heli, {-0.4, 1.5, 0.6}, {}, look, 0, 0);
    check(apart(s.m, heli) < 1e-9, "looking ahead: it leans and turns with the helicopter", apart(s.m, heli));
    check(len(s.eye - V3{-0.4, 1.62, 0.6}) < 1e-9, "  from just in front of the head", s.eye.y);
    s = shot(heli, {}, {0.1, 0.2, 0.3, 0}, look, 0, 0);
    check(len(s.eye - V3{0.2, 0.22, 0.3}) < 1e-9, "the seat moves it right, forward and up", s.eye.x);
    s = shot({}, {}, {0, 0, 0, -10}, look, 0, 0);
    check(std::fabs(angles(s.m).x / kDeg + 10) < 1e-9, "tilted down", angles(s.m).x / kDeg);

    look.tick(90, 0, 0, 0.02);
    s = shot({}, {}, {}, look, 0, 0);
    check(s.m.f.x < -0.99 && s.eye.x < -0.11, "looking left: left it is, and the eyes go with the head", s.m.f.x);
    look.tick(500, 500, 0, 0.02);
    check(look.yaw == Look::kSide && look.pitch == Look::kUp, "a neck has its limits", look.yaw);
    for (int i = 0; i < 600; ++i) look.tick(0, 0, 0, 0.02);
    check(look.yaw == Look::kSide, "0 s: it stays where you look", look.yaw);
    look.reset();
    look.tick(60, 0, 2, 0.02);
    for (int i = 0; i < 95; ++i) look.tick(0, 0, 2, 0.02);
    check(look.yaw == 60, "2 s: not yet", look.yaw);
    for (int i = 0; i < 100; ++i) look.tick(0, 0, 2, 0.02);
    check(std::fabs(look.yaw) < 0.1, "  then it looks ahead again", look.yaw);
    look.tick(NAN, 1, 2, 0.02);
    look.tick(1, 1, 2, NAN);
    check(std::isfinite(look.yaw) && std::isfinite(look.pitch), "nonsense from the game does no harm", look.yaw);

    MouseGain g;
    int told = 0;
    for (int i = 0; i < 400; ++i) told += g.tick(i % 50 < 25 ? 0.02 : -0.02, i % 50 < 25 ? -1.6 : 1.6);
    check(told == 1 && std::fabs(g.value - 80) < 0.1, "the mouse: as far as the game's own camera", g.value);
    g = {};
    for (int i = 0; i < 400; ++i) g.tick(0, 1);
    check(g.value == MouseGain::kGuess, "  a camera that turns by itself says nothing", g.value);
    for (int i = 0; i < 400; ++i) g.tick(0.1, 0);
    check(g.value == MouseGain::kGuess, "  nor one that stands still", g.value);

    M3 next = heli;
    const V3 w{0.01, -0.02, 0.015};
    next.turn(w);
    check(len(turned(heli, next) - w) < 1e-5, "how far it turned in a frame", len(turned(heli, next)));

    double most = 0;
    for (int i = 0; i < 1000; ++i) most = std::max(most, len(turned({}, shot({}, {}, {}, look = {}, 1, i * 0.007).m)));
    check(most > 0.1 * kDeg && most < 0.7 * kDeg, "the strongest shaking stays readable, degrees", most / kDeg);
    std::printf(bad ? "%d FAILED\n" : "all good\n", bad);
    return bad ? 1 : 0;
}
