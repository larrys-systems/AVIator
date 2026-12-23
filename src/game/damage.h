// What the game says about the helicopter's parts, and a log line whenever something changes.
#pragma once
#include <algorithm>
#include "game/vicehook.h"

namespace game {

class Damage {
public:
    bool rotor = true, tail = true, boom = true, drive = true;  // fine? tail: the tail rotor, boom: what carries it
    void enter(Ent v) {  // a report is only believed if it said "fine" when you got in. A rotor that was dead already
                         // is felt instead
        for (int i = 0; i < 3; ++i) trust_[i] = !broken(v, i);
        trustDrive_ = yes(IS_VEHICLE_DRIVEABLE, v, 0, 0);
        canBody_ = nativeExists(GET_VEHICLE_BODY_HEALTH);
        canEngine_ = nativeExists(GET_VEHICLE_ENGINE_HEALTH);
        rotor = tail = boom = drive = true;
        seen_ = 0;
        engine_ = body_ = -1;
        next_ = 0;
    }
    void read(Ent v) {
        rotor = !(trust_[0] && broken(v, 0));
        boom = !(trust_[2] && broken(v, 2));
        tail = boom && !(trust_[1] && broken(v, 1));
        drive = !trustDrive_ || yes(IS_VEHICLE_DRIVEABLE, v, 0, 0);
    }
    double engineHealth(Ent v) const {  // 0 to 1 in 1.0.2.1
        if (!canEngine_) return -1;
        const float e = call<float>(GET_VEHICLE_ENGINE_HEALTH, v);
        return !std::isfinite(e) ? -1 : fl::clamp(e > 2 ? e / 1000 : e, 0, 1);
    }
    bool report(Ent v, bool felt, DWORD now) {  // true: it was repaired
        const float e = canEngine_ ? call<float>(GET_VEHICLE_ENGINE_HEALTH, v) : 0,
                    b = canBody_ ? call<float>(GET_VEHICLE_BODY_HEALTH, v) : 0;
        const int state = (rotor ? 0 : 1) + (tail ? 0 : 2) + (drive ? 0 : 4) + (felt ? 8 : 0) + (boom ? 0 : 16);
        const bool first = engine_ == -1 && body_ == -1;
        const float full = std::max({e, b, engine_, body_}) > 2 ? 1000.f : 1.f;  // the scale isn't known for sure
        const bool fixed = !first && (e > engine_ + 0.25f * full || b > body_ + 0.25f * full);
        if (first || fixed || state != seen_ ||
            ((std::fabs(e - engine_) > 0.03f * full || std::fabs(b - body_) > 0.03f * full) && int(now - next_) >= 0)) {
            log("damage: main rotor %s, tail %s, engine %s, felt %s | health: engine %.3f, body %.3f%s",
                !trust_[0] ? "reported broken from the start"
                : rotor    ? "ok"
                           : "BROKEN",
                !boom  ? "GONE"
                : tail ? "ok"
                       : "BROKEN",
                drive ? "ok" : "DEAD", felt ? "NO LIFT" : "ok", e, b, fixed ? ", repaired" : "");
            seen_ = state;
            engine_ = e;
            body_ = b;
            next_ = now + 500;
        }
        return fixed;
    }

private:
    static bool broken(Ent v, int part) {  // main rotor, tail rotor, tail boom
        return yes(IS_HELI_PART_BROKEN, v, part == 0, part == 1, part == 2);
    }
    bool trust_[3] = {}, trustDrive_ = false, canBody_ = false, canEngine_ = false;
    int seen_ = 0;
    float engine_ = -1, body_ = -1;
    DWORD next_ = 0;
};

}  // namespace game
