// Which bones of the helicopter's skeleton carry the rotors and the tail boom, so that they can be torn off. No native
// tells.
//
// For the build memory.h knows, read from the running game on 2026-12-23: record number 39 of an entity is its rotors:
// +0x08 the entity (the low 4 bits are flags), +0x2C4 how many, +0x2C8 where they are, 0x540 bytes each, the main rotor
// first, then the tail rotor. In a rotor +0x38 is its bone. The tail boom's bone is in the model: archetype +0xF8,
// there the first pointer, there +0x380 (0xFFFF: it can't come off).
#pragma once
#include "game/memory.h"
#include "systems/break_off.h"

namespace game {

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
    const uint64_t at = memory::record(image, entity, 39, 0x2F8);
    uint64_t head[2], rotors = 0, kind = 0;  // head: its type and its owner
    uint32_t count = 0, bone = 0;
    if (!at || !memory::read(at, head, sizeof head) || head[0] != image + 0x6545940 || (head[1] & ~15ull) != entity ||
        !memory::read(at + 0x2C4, &count, sizeof count) || count < 2 || count > 8 || part < 0 || part > 1 ||
        !memory::read(at + 0x2C8, &rotors, sizeof rotors))
        return 0;
    rotors += uint64_t(part) * 0x540;
    if (!memory::read(rotors, &kind, sizeof kind) || kind != image + 0x65468B0 ||
        !memory::read(rotors + 0x38, &bone, sizeof bone))
        return 0;
    return bone < kMost ? int(bone) : 0;
}

}  // namespace game
