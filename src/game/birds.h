// The game's own birds near you, and whether one goes through the rotor.
//
// GET_PED_NEARBY_PEDS doesn't fill a buffer: it writes a pointer to the game's own array into it. The array has the
// count in its third 8-byte cell and the 16-byte handles from the sixth on (as Kerosene found out, MIT).
#pragma once
#include <vector>
#include "game/memory.h"
#include "game/vicehook.h"
#include "systems/bird_strike.h"

namespace game {

class BirdWatch {
public:
    void init() {
        have_ = nativeExists(GET_PED_NEARBY_PEDS) && nativeExists(GET_IS_BIRD) && nativeExists(DOES_ENTITY_EXIST);
        if (!have_) log("birds: this game version doesn't tell where they are, there are no bird strikes");
    }
    void reset() {
        near_.clear();
        next_ = 0;
    }

    // Once a frame. True: one has just hit the main rotor. hub: height of the rotor above pos.
    bool tick(Ent me, fl::V3 pos, const fl::M3& m, double radius, double hub, DWORD now) {
        if (!have_) return false;
        if (!next_ || due(now, next_)) {
            next_ = (now + 100) | 1;
            look(me);
        }
        bool hit = false;
        for (size_t i = 0; i < near_.size();) {
            Bird& b = near_[i];
            const bool there = yes(DOES_ENTITY_EXIST, b.ent);
            const fl::V3 at = there ? v3(call<Vec>(GET_OFFSET_IN_WORLD, b.ent, Vec{})) : fl::V3{};
            const double away = fl::len(at - pos);
            if (!there || !fl::finite(at) || away > 400) {
                near_[i] = near_.back();
                near_.pop_back();
                continue;
            }
            if (!told_) {
                told_ = true;
                log("birds: the game shows them, the first is %.0f m away", away);
            }
            const fl::V3 seen = birds::fromHub(at, pos, m, hub);
            // After a gap or a jump the way in between means nothing.
            const bool follows = b.seen && now - b.seen < 300 && fl::len(seen - b.at) < 30;
            if (!b.hit && birds::throughDisc(follows ? b.at : seen, seen, radius)) {
                b.hit = hit = true;  // each bird only once
                log("birds: one hit the rotor, %.1f m from the mast, %.1f m above the disc", std::hypot(seen.x, seen.y),
                    seen.z);
            }
            b.at = seen;
            b.seen = now | 1;
            ++i;
        }
        return hit;
    }

private:
    struct Bird {
        Ent ent;
        fl::V3 at;       // from the hub, last frame
        DWORD seen = 0;  // when that was, 0 never
        bool hit = false;
    };
    std::vector<Bird> near_;  // stay in here after the game's short list has dropped them
    DWORD next_ = 0;
    bool have_ = false, told_ = false;

    void look(Ent me) {
        alignas(16) uint64_t out[8] = {};
        call<uint64_t>(GET_PED_NEARBY_PEDS, me, (uint64_t)out, -1);
        uint64_t count = 0;
        if (!memory::read(out[0] + 0x10, &count, sizeof count) || !count || count > 512) return;
        std::vector<Ent> all(count);
        if (!memory::read(out[0] + 0x28, all.data(), count * sizeof(Ent))) return;
        for (const Ent& e : all) {
            if (!e.ok() || e == me || known(e) || near_.size() >= 64) continue;
            if (yes(DOES_ENTITY_EXIST, e) && yes(GET_IS_BIRD, e) && !yes(IS_ENTITY_DEAD, e)) near_.push_back({e, {}});
        }
    }
    bool known(const Ent& e) const {
        for (const Bird& b : near_)
            if (b.ent == e) return true;
        return false;
    }
};

}  // namespace game
