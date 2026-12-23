// The game's own fuel tank of the helicopter you fly. The game burns it down itself, shows it beside the map and stops
// the engine when it is empty, so there is only this one tank and ours follows it. No native reads or fills it.
//
// For the build memory.h knows, read from the running game on 2026-12-23: record number 18 of an entity is its fuel:
// +0x08 the entity it belongs to, +0xD0 what the tank holds (60 in helicopters, 50 in most cars), +0xD4 what is in it.
// Type, owner and range are checked every time, before reading and again before writing. On any other build: no tank.
#pragma once
#include <cmath>
#include "game/memory.h"

class GameTank {
public:
    double holds = 0;  // litres or whatever the game means by it

    void init(uint32_t build, void* base) { image_ = memory::imageOf(build, base); }
    void reset() {
        entity_ = 0;
        next_ = 0;
    }

    // 0..1, -1 not known. me, key: where you are and what you fly, to find it among all vehicles.
    double read(fl::V3 me, uint64_t key, DWORD now) {
        if (!image_) return -1;
        if (!mine(me, key)) {
            entity_ = 0;
            if (next_ && int(now - next_) < 0) return -1;
            next_ = (now + 500) | 1;
            find(me, key);
        }
        Fuel f;
        return record(f) ? f.level / f.holds : -1;
    }
    uint64_t image() const { return image_; }
    uint64_t entity() const { return entity_; }  // its address, right after a read. 0 not found
    uint64_t address() {                         // of the record, 0 not found
        Fuel f;
        return record(f);
    }
    bool write(double share) {  // only right after a read that worked
        Fuel f;
        const uint64_t at = record(f);
        if (!at || !std::isfinite(share)) return false;
        const float level = float(fl::clamp(share, 0, 1) * f.holds);
        return memory::write(at + kFuel + sizeof f.holds, &level, sizeof level);
    }

private:
    struct Fuel {
        float holds = 0, level = 0;
    };
    static constexpr uint32_t kColumn = 18;  // the fuel's place among an entity's records
    static constexpr uint64_t kFuel = 0xD0, kRecordSize = 0x218;
    uint64_t image_ = 0, entity_ = 0;
    DWORD next_ = 0;

    static double away(const uint8_t* e, fl::V3 me) {
        const fl::V3 p = memory::place(e + memory::kPlace);
        return fl::finite(p) ? fl::len(p - me) : 1e9;
    }
    static bool isModel(const uint8_t* e, uint64_t key) {
        uint64_t k = 0;
        return memory::modelKey(memory::archetype(e), k) && k == key;
    }
    bool mine(fl::V3 me, uint64_t key) const {  // still the same one?
        uint8_t e[memory::kEntityHead];
        return entity_ && memory::read(entity_, e, sizeof e) && memory::isVehicle(e) && away(e, me) <= 15 &&
               isModel(e, key);
    }
    void find(fl::V3 me, uint64_t key) {  // the nearest of its model
        memory::Entities all;
        if (!all.load(image_)) return;
        double best = 5;
        for (uint32_t i = 0; i < all.size(); ++i) {
            const uint8_t* e = all.vehicle(i);
            if (!e) continue;
            const double d = away(e, me);
            if (d >= best || !isModel(e, key)) continue;
            best = d;
            entity_ = all.address(i);
        }
    }
    uint64_t record(Fuel& f) {  // its address, or 0
        const uint64_t at = memory::record(image_, entity_, kColumn, kRecordSize);
        uint64_t head[2];  // its type and its owner
        if (!at || !memory::read(at, head, sizeof head) || head[0] != image_ + 0x6544600 || head[1] != entity_ ||
            !memory::read(at + kFuel, &f, sizeof f))
            return 0;
        if (!std::isfinite(f.holds) || !std::isfinite(f.level) || f.holds < 1 || f.holds > 1e6f || f.level < 0 ||
            f.level > f.holds * 1.01f)
            return 0;
        holds = f.holds;
        return at;
    }
};
