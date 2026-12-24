// Runs the machine code that first person puts into the game, on a camera of our own.
#include <windows.h>
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <initializer_list>
#include "game/view_code.h"
using namespace view;
static int bad = 0;
static void check(bool ok, const char* what, double v) {
    std::printf("%s  %-72s %8.3f\n", ok ? "ok  " : "FAIL", what, v);
    if (!ok) ++bad;
}
static Frame camera(float fov) {  // looks along -x, 5 m up in tile 7, 300
    Frame f = {{0, 1, 0, 0}, {-1, 0, 0, 0}, {0, 0, 1, 0}, {10, 20, 5, 0}, {}, fov};
    const uint32_t tile = 0x012C0007, nan = 0x7FC00000;
    std::memcpy(&f.place[3], &tile, 4);
    std::memcpy(&f.right[3], &nan, 4);  // the game leaves anything in there
    return f;
}
static uint32_t bits(float f) {
    uint32_t b;
    std::memcpy(&b, &f, 4);
    return b;
}

int main() {
    auto* page = static_cast<uint8_t*>(VirtualAlloc(nullptr, 0x1000, MEM_COMMIT | MEM_RESERVE, PAGE_EXECUTE_READWRITE));
    if (!page) return 1;
    page[0x700] = 0xC3;  // ret: the rest of the game
    auto& w = *new (page + 0x200) Wanted;
    page[0x7C] = 0xC5, page[0x7D] = 0xF8, page[0x7E] = 0x28, page[0x7F] = 0xC1;  // xmm0 = xmm1, the second argument
    writeShift(page + 0x80, uint64_t(page + 0x200), uint64_t(page + 0x700));
    const auto store = reinterpret_cast<void (*)(Frame*, float)>(page + 0x7C);

    struct alignas(16) Heli {  // as the game keeps it: nose to -x like the camera, one tile further west
        uint8_t head[0x40] = {};
        float axes[3][4] = {{0, 1, 0, NAN}, {-1, 0, 0, NAN}, {0, 0, 1, NAN}}, place[4] = {41, 19, 4, 0};
    } heli;
    const uint32_t west = 0x012C0006;
    std::memcpy(&heli.place[3], &west, 4);
    // So the eye is 1 m to the right of its middle, 1 m behind it and 1 m up.

    Frame f = camera(0);
    store(&f, 54);
    check(f.fov == 54 && f.place[0] == 10, "off: the game's own field of view and place", f.fov);
    w.on = 1;
    w.fov = Wanted::mark(75);
    w.from = 20;
    w.to = 89;
    store(&f, 54);
    check(f.fov == 54 && f.place[0] == 10, "no helicopter: the same", f.fov);
    w.heli = uint64_t(&heli);
    const auto isAt = [&](double x, double y, double z) {
        return std::fabs(f.place[0] - x) < 1e-5 && std::fabs(f.place[1] - y) < 1e-5 && std::fabs(f.place[2] - z) < 1e-5;
    };
    float eye[3] = {};
    w.set(eye, 0.1, 0.2, 0.3, 0);
    store(&f, 54);
    check(std::fabs(f.fov - 75) < 0.02, "on: the field of view you set", f.fov);
    check(isAt(9.8, 20.1, 5.3), "  and the eye moved right, forward and up in the helicopter", f.place[0]);
    check(bits(f.place[3]) == 0x012C0007, "  in the same tile of the map", 0);
    check(std::fabs(w.seen[0] - 1) < 1e-5 && std::fabs(w.seen[1] + 1) < 1e-5 && std::fabs(w.seen[2] - 1) < 1e-5 &&
              w.count == 1,
          "  where the game had it is noted, across the edge of a tile", w.seen[1]);
    const Frame once = f;
    store(&f, f.fov);
    check(!std::memcmp(once.place, f.place, sizeof f.place) && f.fov == once.fov, "a copy of it isn't moved again",
          f.place[0]);

    Eye average;
    double sway = 0;
    for (int i = 0; i < 400; ++i) {  // a head that goes up and down by 5 cm, in a helicopter that flies along
        heli.place[1] += 0.02f;
        f = camera(0);
        f.place[1] = heli.place[1] + 1;
        f.place[2] += float(0.05 * std::sin(i * 0.11));
        w.set(average.at, 0, 0, 0, average.known() ? 1 : 0);
        store(&f, 54);
        average.tick(w.seen, 0.025);
        if (average.done()) sway = std::max(sway, std::fabs(f.place[2] - 5.0));
        if (average.done() && std::fabs(f.place[1] - heli.place[1] - 1) > 1e-3) sway = 9;
    }
    check(average.done() && sway < 0.01, "a swaying head: the eye stays where it is on average, m", sway);
    sway = 0;
    for (int i = 0; i < 400; ++i) {  // as recorded in the game: later pictures come with the field of view we set
        heli.place[1] += 0.02f;
        f = camera(0);
        f.place[1] = heli.place[1] + 1;
        f.place[2] += float(0.05 * std::sin(i * 0.11));
        w.set(average.at, 0, 0, 0, 1);
        store(&f, i % 50 < 40 ? 54 : w.fov);
        const float z = f.place[2];
        store(&f, f.fov);
        sway = std::max({sway, std::fabs(f.place[2] - 5.0), std::fabs(double(f.place[2] - z)) * 1000});
    }
    check(sway < 0.01, "  also in pictures that come with our own field of view, m", sway);
    int twice = 0;
    for (int i = 0; i < 40; ++i) {  // half of the sway: a copy that is moved again would go further
        f = camera(0);
        f.place[1] = heli.place[1] + 1;
        f.place[2] += float(0.001 * i);
        w.set(average.at, 0, 0, 0, 0.5);
        w.fov = Wanted::mark(105);  // more than the game's own cameras may have
        store(&f, i % 2 ? 54 : w.fov);
        const Frame first = f;
        store(&f, i % 3 ? f.fov : 54);
        twice += std::memcmp(first.place, f.place, sizeof f.place) != 0 || f.fov != w.fov;
        twice +=
            std::fabs(f.place[2] - (5 + average.at[2] - 1 + 0.001 * i) + (0.001 * i + average.at[2] - 1) / 2) > 1e-4;
    }
    check(!twice, "  and each of them only once, with a wide field of view too", twice);
    w.fov = Wanted::mark(75);
    f = camera(0);
    f.place[1] = heli.place[1] + 1;
    f.place[2] = 5.05f;
    w.set(average.at, 0, 0, 0, 0.5);
    store(&f, 54);
    check(std::fabs(f.place[2] - 5.025) < 0.01, "  or goes half the way with it, if you like", f.place[2]);
    f = camera(0);
    f.place[2] = 40;
    store(&f, 54);
    check(f.fov == 54 && f.place[2] == 40, "a camera far from the helicopter is left alone", f.place[2]);
    f = camera(0);
    f.place[1] = heli.place[1] + 6;
    w.set(eye, 0, 0, 0, 0);
    store(&f, 43);
    check(f.fov == 43, "so is a cockpit 6 m ahead while the pilot is thought to sit in the middle", f.fov);
    w.reach = reachFor(5.7);
    store(&f, 43);
    check(std::fabs(f.fov - 75) < 0.02, "but not in a big helicopter, whose pilot sits there", f.fov);
    f = camera(0);
    f.place[1] = heli.place[1] + 12;
    store(&f, 43);
    check(f.fov == 43, "  and what is further away still is", f.fov);
    w.reach = reachFor(0.5);
    check(w.reach == 9 && reachFor(NAN) == 9 && reachFor(500) == 9, "small ones, or an unknown seat: 3 m as before",
          w.reach);
    average.tick(eye, NAN);
    heli.place[1] = 19;
    w.set(eye, 0, 0, 0, 0);

    int other = 0;
    const uint32_t before = w.count;
    for (const float fov : {5.0f, 90.0f, 120.0f}) {
        f = camera(0);
        store(&f, fov);
        other += f.fov != fov || f.place[0] != 10 || w.count != before;
    }
    check(!other, "mirrors and other cameras are left alone", other);
    for (int d = 30; d <= 110; ++d) other += Wanted::mark(d) == float(d);
    check(!other, "no field of view is taken for the game's", other);

    page[0x500] = 0xC3;
    writeCatch(page + 0x600, uint64_t(page + 0x500));
    reinterpret_cast<void (*)(void*)>(page + 0x600)(&f);
    check(*reinterpret_cast<void**>(page + 0x600 + kCaught) == &f, "the camera object is noted on its way", 0);
    check(afterwards(kOutside) == kNone && afterwards(kNone) == kNone && afterwards(kFirst) == kFirst,
          "the game is never left held outside, or the phone has no view", afterwards(kOutside));
    std::printf(bad ? "%d FAILED\n" : "all good\n", bad);
    return bad ? 1 : 0;
}
