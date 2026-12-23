// What the game says about being shot at: the helicopter's health, and whether somebody has damaged it.
#pragma once
#include <algorithm>
#include <cmath>
#include "game/vicehook.h"
#include "systems/hits.h"

namespace game {

class Shots {
public:
    void init() {
        have_ = nativeExists(DAMAGED_BY_ANY_PED) && nativeExists(CLEAR_LAST_DAMAGE);
        if (!have_) log("hit: this game version doesn't tell who damages the helicopter, only explosions count");
        vehicles_ = nativeExists(DAMAGED_BY_ANY_VEHICLE);
        explosions_ = nativeExists(IS_EXPLOSION_IN_SPHERE);
        share_[0] = nativeExists(GET_VEHICLE_ENGINE_HEALTH);
        share_[1] = nativeExists(GET_VEHICLE_PETROL_TANK_HEALTH);
        share_[2] = nativeExists(GET_VEHICLE_BODY_HEALTH);
        share_[3] = nativeExists(GET_ENTITY_HEALTH) && nativeExists(GET_ENTITY_MAX_HEALTH);
    }
    bool ped = false, vehicle = false;  // who, for the log

    // Once a frame. flying: a car that rams it on the ground isn't a shot.
    void read(Ent v, fl::V3 pos, bool flying, hits::In& in) {
        ped = have_ && yes(DAMAGED_BY_ANY_PED, v);
        vehicle = have_ && vehicles_ && yes(DAMAGED_BY_ANY_VEHICLE, v);
        if (ped || vehicle) call<uint64_t>(CLEAR_LAST_DAMAGE, v);  // it stays set otherwise
        in.shot = ped || (vehicle && flying);
        in.explosion = explosions_ && yes(IS_EXPLOSION_IN_SPHERE, -1, vec(pos), 15.0f);  // -1: of any kind
        using H = hits::Health;
        if (share_[0]) in.health.of[H::Engine] = share(call<float>(GET_VEHICLE_ENGINE_HEALTH, v));
        if (share_[1]) in.health.of[H::Tank] = share(call<float>(GET_VEHICLE_PETROL_TANK_HEALTH, v));
        if (share_[2]) in.health.of[H::Body] = share(call<float>(GET_VEHICLE_BODY_HEALTH, v));
        if (share_[3])
            if (const int most = call<int>(GET_ENTITY_MAX_HEALTH, v, 0); most > 0)
                in.health.of[H::Whole] = fl::clamp(double(call<int>(GET_ENTITY_HEALTH, v)) / most, 0, 1);
    }

private:
    bool have_ = false, vehicles_ = false, explosions_ = false, share_[4] = {};
    static double share(float h) {  // 0 to 1 in 1.0.2.1
        return !std::isfinite(h) ? -1 : fl::clamp(h > 2 ? h / 1000 : h, 0, 1);
    }
};

}  // namespace game
