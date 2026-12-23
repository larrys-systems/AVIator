// The helicopter you got out of with the engine on: it keeps running until somebody gets in, it is gone or its tank is
// empty.
#pragma once
#include "flight/helis.h"
#include "game/rotors.h"
#include "game/tank.h"
#include "game/vicehook.h"

class LeftRunning {
public:
    void init(uint32_t build, void* base) { tank_.init(build, base); }
    bool is(game::Ent v) const { return on_ && v == vehicle_; }
    // rotor: how fast it turned when you got out
    void keep(game::Ent v, const fl::Heli& h, double rotor, DWORD now) {
        on_ = true;
        vehicle_ = v;
        key_ = h.key;
        share_ = fl::clamp(rotor, 0, 1);
        since_ = last_ = nextOn_ = now;
        told_ = 0;
        tank_.reset();
        game::log("left running: the engine stays on");
    }
    void forget() { on_ = false; }
    void tick(DWORD now) {
        using namespace game;
        if (!on_) return;
        const double age = (now - since_) * 0.001, dt = std::min(0.1, (now - last_) * 0.001);
        last_ = now;
        if (!yes(DOES_ENTITY_EXIST, vehicle_) || yes(IS_ENTITY_DEAD, vehicle_)) return stop("it is gone");
        if (age > 5 && call<Ent>(GET_PED_IN_VEHICLE_SEAT, vehicle_, -1).ok()) return stop("somebody else flies it");
        const double fuel = tank_.read(v3(call<Vec>(GET_OFFSET_IN_WORLD, vehicle_, Vec{})), key_, now);
        if (fuel == 0) return stop("the tank is empty");
        const float health = call<float>(GET_VEHICLE_ENGINE_HEALTH, vehicle_);
        if (health >= -5000 && health <= 0.05f) return stop("the engine is ruined");
        if (due(now, nextOn_)) {  // getting out switches it off, now and perhaps a moment later
            nextOn_ = now + (age < 5 ? 100 : 1000);
            call<uint64_t>(SET_VEHICLE_ENGINE_ON, vehicle_, 1, 1, 0);
        }
        const double real = rotorSpeed(tank_.image(), tank_.entity(), 0);
        share_ = std::min(1.0, share_ + 0.08 * dt);
        for (int part = 0; part < 2 && real >= 0 && real < share_ - 0.005; ++part)
            turnRotor(tank_.image(), tank_.entity(), part, share_);
        static constexpr double kTell[] = {1, 4, 10, 30};
        if (told_ < 4 && age >= kTell[told_]) {
            ++told_;
            log("left running: %.0f s, the game's rotor at %.0f %%, fuel %.0f %%", age, real * 100, fuel * 100);
        }
    }

private:
    bool on_ = false;
    game::Ent vehicle_;
    uint64_t key_ = 0;
    double share_ = 1;
    int told_ = 0;
    DWORD since_ = 0, last_ = 0, nextOn_ = 0;
    GameTank tank_;

    void stop(const char* why) {
        on_ = false;
        game::log("left running: over, %s", why);
    }
};
