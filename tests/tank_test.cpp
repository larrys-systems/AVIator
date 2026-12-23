// Offline checks for tank.h against a made-up piece of game memory with the layout it expects.
#include <cstdio>
#include "game/tank.h"
static int bad = 0;
static void check(bool ok, const char* what, double v) {
    std::printf("%s  %-70s %8.3f\n", ok ? "ok  " : "FAIL", what, v);
    if (!ok) ++bad;
}
template <class T>
static void put(uint8_t* at, T v) {
    std::memcpy(at, &v, sizeof v);
}

int main() {
    constexpr uint32_t kBuild = 1794606036u, kCap = 40, kColumns = 51;
    constexpr uint64_t kKey = 0x82DB2B6C2C21A79Aull, kOther = 0x964E35F77D2E6F77ull;
    uint8_t* base = static_cast<uint8_t*>(VirtualAlloc(nullptr, 0xAC00000, MEM_RESERVE | MEM_COMMIT, PAGE_READWRITE));
    if (!base) return 1;  // only touched pages cost anything
    alignas(16) static uint8_t head[64], all[kCap * 256], swift[128], buzzard[128], pools[kColumns * 16],
        recs[kCap * 0x218];
    static uint32_t flags[kCap];
    static uint16_t table[kCap * kColumns];
    std::memset(table, 0xFF, sizeof table);
    put(swift + 0x60, kKey);
    put(buzzard + 0x60, kOther);
    put(head, all);
    put(head + 8, 256u);
    put(head + 12, kCap);
    put(head + 16, 3u);
    put(head + 40, flags);
    put(head + 48, 0x80000000u);
    put(base + 0xABBE8C8, head);
    put(base + 0xABBDFE4, kColumns);
    put(base + 0xABBDFF0, table);
    put(base + 0xABBE000, pools);
    put(pools + 18 * 16, recs);
    put(pools + 18 * 16 + 8, uint64_t(0x218));
    const auto vehicle = [&](int slot, uint8_t* type, fl::V3 at, int row, int rec, float holds, float level) {
        uint8_t* e = all + slot * 256;
        flags[slot] = 0x80000000u;
        e[0x30] = 2;
        put(e + 0x20, type);
        const int tx = int(std::floor(at.x / 32)), ty = int(std::floor(at.y / 32));
        put(e + 0x70, float(at.x - tx * 32));
        put(e + 0x74, float(at.y - ty * 32));
        put(e + 0x78, float(at.z));
        put(e + 0x7C, int16_t(tx));
        put(e + 0x7E, int16_t(ty));
        put(e + 0x9C, uint32_t(0x19400000 | 0x40000 | row));
        table[row * kColumns + 18] = uint16_t(rec);
        uint8_t* r = recs + rec * 0x218;
        put(r, base + 0x6544600);
        put(r + 8, e);
        put(r + 0xD0, holds);
        put(r + 0xD4, level);
        return e;
    };
    uint8_t* me = vehicle(5, swift, {-412, -173, 279}, 7, 3, 60, 15);
    vehicle(6, swift, {-399, -511, 152}, 8, 4, 60, 50);
    vehicle(9, buzzard, {-411, -172, 279}, 9, 5, 60, 40);
    const auto level = [&](int rec) {
        float f;
        std::memcpy(&f, recs + rec * 0x218 + 0xD4, 4);
        return double(f);
    };

    GameTank t;
    check(t.read({-412, -173, 279}, kKey, 1000) == -1, "without init: nothing", 0);
    t.init(123, base);
    check(t.read({-412, -173, 279}, kKey, 1000) == -1, "another build of the game: nothing", 0);
    t.init(kBuild, base);
    check(std::fabs(t.read({-411, -173, 280}, kKey, 1000) - 0.25) < 1e-6, "15 of 60, not the neighbours'",
          t.read({-411, -173, 280}, kKey, 1000));
    check(t.holds == 60, "it holds", t.holds);
    check(t.write(0.5) && level(3) == 30 && level(4) == 50 && level(5) == 40, "written to ours and no other", level(3));
    check(t.write(7) && level(3) == 60, "never more than it holds", level(3));
    check(t.write(-1) && level(3) == 0, "never less than nothing", level(3));
    check(!t.write(NAN) && level(3) == 0, "no nonsense", level(3));
    put(recs + 3 * 0x218 + 8, all);
    check(t.read({-412, -173, 279}, kKey, 2000) == -1 && !t.write(0.5) && level(3) == 0,
          "the record belongs to somebody else: hands off", level(3));
    put(recs + 3 * 0x218 + 8, me);
    put(recs + 3 * 0x218, base);
    check(t.read({-412, -173, 279}, kKey, 3000) == -1 && !t.write(0.5) && level(3) == 0,
          "the record is something else: hands off", level(3));
    put(recs + 3 * 0x218, base + 0x6544600);
    put(recs + 3 * 0x218 + 0xD0, -5.f);
    check(t.read({-412, -173, 279}, kKey, 4000) == -1 && !t.write(0.5), "a size that makes no sense: hands off", 0);
    put(recs + 3 * 0x218 + 0xD0, 60.f);
    table[7 * kColumns + 18] = 0xFFFF;
    check(t.read({-412, -173, 279}, kKey, 5000) == -1, "no tank at all", 0);
    table[7 * kColumns + 18] = 3;
    check(t.read({-412, -173, 279}, kKey, 6000) == 0, "empty is 0, not unknown", 0);
    t.reset();
    check(std::fabs(t.read({-399, -511, 152}, kKey, 7000) - 50 / 60.0) < 1e-6, "another helicopter: its own tank",
          t.read({-399, -511, 152}, kKey, 7000));
    t.reset();
    check(t.read({1000, 1000, 50}, kKey, 8000) == -1, "nobody there: nothing", 0);
    put(base + 0xABBE8C8, uint64_t(0x1234567800));
    t.reset();
    check(t.read({-412, -173, 279}, kKey, 9000) == -1, "a bad address: nothing, and no crash", 0);
    std::printf("\n%s\n", bad ? "SOMETHING FAILED" : "all passed");
    return bad ? 1 : 0;
}
