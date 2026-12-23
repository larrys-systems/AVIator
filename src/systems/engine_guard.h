// The stock game can ruin the engine when "descend" is held on the ground. There it does nothing useful, so the game
// doesn't get to see it, and if the engine is hurt all the same, its health is put back. No game code: see
// tests/flight_test.cpp.
#pragma once
#include <cmath>

class EngineGuard {
public:
    struct Do {  // heal: the health to put back, -1 leave it. lost: since the last tick
        bool block = false;
        float heal = -1;
        float lost = 0;
    };
    void reset() { last_ = -1; }
    // ours: our physics have it, landing included, and need the key. health: as the game reports it, its scale isn't
    // known for sure (0 to 1, or to 1000).
    Do tick(bool ours, bool inAir, double speed, double down, float health) {
        Do d;
        const bool standing = !ours && !inAir && speed < 0.5,
                   sane = std::isfinite(health) && health > -5000 && health < 5000;
        d.block = !ours && !inAir;
        if (sane && last_ > -5000 && last_ != -1 && health < last_) {
            d.lost = last_ - health;
            if (standing && down > 0.05) {  // only while the key is held: crashes and gunfire still count
                d.heal = last_;
                return d;
            }
        }
        last_ = sane ? health : -1;
        return d;
    }

private:
    float last_ = -1;
};
