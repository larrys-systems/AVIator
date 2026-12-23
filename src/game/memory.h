// Reading the running game's memory, for what no native tells: airspace.h, birds.h, tank.h and rotors.h.
//
// Layout for build 1.0.2.1 (PE timestamp 1794606036), as ViceHook 0.14+ reads it (MIT, Ethan Aldrich; first seen in
// VISE): a global points at a header (entities, stride, capacity, a word of flags per slot, mask of a used slot). In an
// entity: +0x20 its archetype, whose +0x60 is the model key; +0x30 its type, 2 = vehicle; +0x70 the position in a 32 m
// tile, z in the world; +0x7C the tile as two 16-bit numbers. Checked against the running game on 2026-12-22.
#pragma once
#include <windows.h>
#include <cstdint>
#include <cstring>
#include <vector>
#include "flight/flight.h"

namespace memory {

constexpr uint32_t kBuild = 1794606036u;

// Where the game's image is loaded, 0 if it isn't the build this layout is for.
inline uint64_t imageOf(uint32_t build, void* base) {
    return build == kBuild ? reinterpret_cast<uint64_t>(base) : 0;
}

// Both fail politely on a bad address.
inline bool read(uint64_t at, void* to, size_t n) {
    SIZE_T got = 0;
    return at > 0xFFFF && ReadProcessMemory(GetCurrentProcess(), reinterpret_cast<const void*>(at), to, n, &got) &&
           got == n;
}
inline bool write(uint64_t at, const void* from, size_t n) {
    SIZE_T put = 0;
    return at > 0xFFFF && WriteProcessMemory(GetCurrentProcess(), reinterpret_cast<void*>(at), from, n, &put) &&
           put == n;
}

// ---- one entity, as a copy of its bytes ----
constexpr size_t kPlace = 0x70, kPlaceSize = 16, kRecords = 0x9C, kEntityHead = 0xA0;

inline bool isVehicle(const uint8_t* entity) {
    return entity[0x30] == 2;
}
inline uint64_t archetype(const uint8_t* entity) {
    uint64_t type = 0;
    std::memcpy(&type, entity + 0x20, sizeof type);
    return type;
}
inline bool modelKey(uint64_t archetype, uint64_t& key) {
    return read(archetype + 0x60, &key, sizeof key);
}
inline fl::V3 place(const uint8_t* b) {  // b: the kPlaceSize bytes at kPlace
    float f[3];
    int16_t tile[2];
    std::memcpy(f, b, sizeof f);
    std::memcpy(tile, b + sizeof f, sizeof tile);
    return {tile[0] * 32.0 + f[0], tile[1] * 32.0 + f[1], f[2]};
}

// Where one of an entity's records is, 0 if it has none. An entity's +0x9C says which records belong to it (bits 17..21:
// 2 = vehicle, below: its row in a table of 16-bit numbers, 0xFFFF none). number: the column. size: what one has to have.
inline uint64_t record(uint64_t image, uint64_t entity, uint32_t number, uint64_t size) {
    uint32_t id = 0, columns = 0;
    uint64_t table = 0, pools = 0, pool[2];  // pool: where the records are, and the size of one
    uint16_t row = 0xFFFF;
    if (!image || !entity || !read(entity + kRecords, &id, sizeof id) || (id & 0x3E0000) != 0x40000) return 0;
    if (!read(image + 0xABBDFE4, &columns, sizeof columns) || columns <= number || columns > 512 ||
        !read(image + 0xABBDFF0, &table, sizeof table) || !read(image + 0xABBE000, &pools, sizeof pools))
        return 0;
    if (!read(table + 2 * (uint64_t(id & 0x1FFFF) * columns + number), &row, sizeof row) || row == 0xFFFF ||
        !read(pools + number * sizeof pool, pool, sizeof pool) || pool[1] != size)
        return 0;
    return pool[0] + row * pool[1];
}

// ---- a copy of the game's list of entities ----
class Entities {
public:
    bool load(uint64_t image) {
        head_ = {};
        uint64_t at = 0;
        Header h{};
        if (!read(image + 0xABBE8C8, &at, sizeof at) || !read(at, &h, sizeof h) || h.stride != 256 || !h.capacity ||
            h.capacity > 4096 || !h.mask || h.used > h.capacity)
            return false;
        flags_.resize(h.capacity);
        all_.resize(size_t(h.capacity) * h.stride);
        if (!read(h.slots, flags_.data(), flags_.size() * sizeof(uint32_t)) ||
            !read(h.storage, all_.data(), all_.size()))
            return false;
        head_ = h;
        return true;
    }
    uint32_t size() const { return head_.capacity; }
    const uint8_t* vehicle(uint32_t i) const {  // null: an empty slot, or something else
        const uint8_t* e = &all_[size_t(i) * head_.stride];
        return (flags_[i] & head_.mask) == head_.mask && isVehicle(e) ? e : nullptr;
    }
    uint64_t address(uint32_t i) const { return head_.storage + uint64_t(i) * head_.stride; }
    int id(uint32_t i) const {  // the slot, and how often it has been used again
        return int(i) + 1 + int((flags_[i] & ~head_.mask) >> 17 & 0x7FFF) * 4096;
    }

private:
    struct Header {
        uint64_t storage;
        uint32_t stride, capacity, used, reserved;
        uint64_t pages, freeHead, slots;
        uint32_t mask, pad;
    };
    Header head_{};
    std::vector<uint32_t> flags_;
    std::vector<uint8_t> all_;
};

}  // namespace memory
