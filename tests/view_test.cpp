// Runs the machine code that first person puts into the game, on a camera of our own.
#include <windows.h>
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
    page[0x400] = 0xC3;  // ret: the rest of the game
    auto& w = *new (page + 0x200) Wanted;
    page[0x7C] = 0xC5, page[0x7D] = 0xF8, page[0x7E] = 0x28, page[0x7F] = 0xC1;  // xmm0 = xmm1, the second argument
    writeShift(page + 0x80, uint64_t(page + 0x200), uint64_t(page + 0x400));
    const auto store = reinterpret_cast<void (*)(Frame*, float)>(page + 0x7C);

    Frame f = camera(0);
    store(&f, 54);
    check(f.fov == 54 && f.place[0] == 10, "off: the game's own field of view and place", f.fov);
    w.on = 1;
    w.fov = Wanted::mark(75);
    w.from = 20;
    w.to = 89;
    w.eye(0.1, 0.2, 0.3);
    store(&f, 54);
    check(std::fabs(f.fov - 75) < 0.02, "on: the field of view you set", f.fov);
    check(
        std::fabs(f.place[0] - 9.8) < 1e-5 && std::fabs(f.place[1] - 20.1) < 1e-5 && std::fabs(f.place[2] - 5.3) < 1e-5,
        "  and the eye moved right, forward and up, as the camera looks", f.place[0]);
    check(bits(f.place[3]) == 0x012C0007, "  in the same tile of the map", 0);
    const Frame once = f;
    store(&f, f.fov);
    check(!std::memcmp(once.place, f.place, sizeof f.place) && f.fov == once.fov, "a copy of it isn't moved again",
          f.place[0]);
    int other = 0;
    for (const float fov : {5.0f, 90.0f, 120.0f}) {
        f = camera(0);
        store(&f, fov);
        other += f.fov != fov || f.place[0] != 10;
    }
    check(!other, "mirrors and other cameras are left alone", other);
    for (int d = 30; d <= 110; ++d) other += Wanted::mark(d) == float(d);
    check(!other, "no field of view is taken for the game's", other);

    page[0x500] = 0xC3;
    writeCatch(page + 0x600, uint64_t(page + 0x500));
    reinterpret_cast<void (*)(void*)>(page + 0x600)(&f);
    check(*reinterpret_cast<void**>(page + 0x600 + kCaught) == &f, "the camera object is noted on its way", 0);
    std::printf(bad ? "%d FAILED\n" : "all good\n", bad);
    return bad ? 1 : 0;
}
