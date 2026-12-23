// Which bones of the helicopter's skeleton carry the rotors and the tail boom, so that they can be torn off, and how
// fast the rotors turn. No native tells.
//
// For the build memory.h knows, read from the running game on 2026-12-23: record number 39 of an entity is its rotors:
// +0x08 the entity (the low 4 bits are flags), +0x2C4 how many, +0x2C8 where they are, 0x540 bytes each, the main rotor
// first, then the tail rotor. In a rotor +0x08 is its full speed, +0x0C its speed now, both in radians a second, +0x10
// where its blades are, +0x38 its bone. The tail boom's bone is in the model: archetype +0xF8,
// there the first pointer, there +0x380 (0xFFFF: it can't come off).
#pragma once
#include <cmath>
#include "game/memory.h"
#include "systems/break_off.h"

namespace game {

// The address of the main (0) or tail (1) rotor, 0 if it isn't known.
inline uint64_t rotorOf(uint64_t image, uint64_t entity, int part) {
    const uint64_t at = memory::record(image, entity, 39, 0x2F8);
    uint64_t head[2], rotors = 0, kind = 0;  // head: its type and its owner
    uint32_t count = 0;
    if (!at || !memory::read(at, head, sizeof head) || head[0] != image + 0x6545940 || (head[1] & ~15ull) != entity ||
        !memory::read(at + 0x2C4, &count, sizeof count) || count < 2 || count > 8 || part < 0 || part > 1 ||
        !memory::read(at + 0x2C8, &rotors, sizeof rotors))
        return 0;
    rotors += uint64_t(part) * 0x540;
    return memory::read(rotors, &kind, sizeof kind) && kind == image + 0x65468B0 ? rotors : 0;
}

// How fast it turns, 1 = full speed, -1 not known.
inline double rotorSpeed(uint64_t image, uint64_t entity, int part) {
    float v[2];
    const uint64_t at = rotorOf(image, entity, part);
    if (!at || !memory::read(at + 8, v, sizeof v) || !(v[0] >= 5 && v[0] <= 1000) || !(std::fabs(v[1]) <= 2 * v[0]))
        return -1;
    return std::fabs(v[1]) / v[0];
}
// Turns the rotors at a share of full speed. The game works their speed out anew every frame, from the engine: that is in
// the fuel's record (tank: its address, see tank.h), +0xEC how many engines, +0xF0 where they are. In an engine +0x34 is
// its speed and +0x70 the most it has, for a helicopter the same numbers as the main rotor's. Found on 2026-12-23 in the
// game's code and checked against all helicopters around.
inline bool turnRotors(uint64_t image, uint64_t entity, uint64_t tank, double share) {
    const uint64_t rotor = rotorOf(image, entity, 0);
    uint64_t engine = 0;
    uint32_t count = 0;
    float full = 0, most = 0, now = 0;
    if (!rotor || !tank || !std::isfinite(share) || !memory::read(rotor + 8, &full, sizeof full) ||
        !memory::read(tank + 0xEC, &count, sizeof count) || count != 1 ||
        !memory::read(tank + 0xF0, &engine, sizeof engine) || !memory::read(engine + 0x70, &most, sizeof most) ||
        !memory::read(engine + 0x34, &now, sizeof now))
        return false;
    if (!(full >= 5 && full <= 1000) || !(std::fabs(most - full) < 0.01f) || !(now >= -1 && now <= 2 * most))
        return false;
    const float speed = float(fl::clamp(share, 0, 1) * most);
    return memory::write(engine + 0x34, &speed, sizeof speed);
}

// The bone of a part, 0 if it isn't known. entity: its address, see tank.h.
inline int boneOf(uint64_t image, uint64_t entity, int part) {
    constexpr uint32_t kMost = 4096;
    if (!image || !entity) return 0;
    if (part == BreakOff::TailBoom) {
        uint64_t type = 0, info = 0, model = 0;
        uint16_t bone = 0xFFFF;
        if (!memory::read(entity + 0x20, &type, sizeof type) || !memory::read(type + 0xF8, &info, sizeof info) ||
            !memory::read(info, &model, sizeof model) || !memory::read(model + 0x380, &bone, sizeof bone))
            return 0;
        return bone < kMost ? bone : 0;
    }
    const uint64_t at = rotorOf(image, entity, part);
    uint32_t bone = 0;
    if (!at || !memory::read(at + 0x38, &bone, sizeof bone)) return 0;
    return bone < kMost ? int(bone) : 0;
}

}  // namespace game
