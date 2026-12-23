// Asks the game for a real fire on the helicopter, and only believes in it while the game says it burns. If it never
// catches, this game version can't do it, and there is no engine fire at all. No game code: see tests/engine_test.cpp.
#pragma once

// The game's fire ruins a sound engine in 7 s. How long it lasts is up to engine.h, so what the flames take is put back.
// One of these for each kind of health.
class FireProof {
public:
    // Gives the health to set, -1 leave it. A big loss at once is a crash or gunfire and counts.
    float tick(bool flames, float health) {
        if (!flames || !(health > 0)) {
            held_ = full_ = -1;
            return -1;
        }
        if (full_ < 0) full_ = health;
        if (held_ < 0 || health >= held_ || held_ - health > 0.05f * full_) {
            held_ = health;
            return -1;
        }
        return held_;
    }

private:
    float held_ = -1, full_ = -1;  // full_: when the fire began
};

// 7.7 s after it was lit the game blows the helicopter up, however healthy it is, and lighting it anew doesn't help. So
// it can't be damaged while it burns, until you crash: from then on the game does what it likes.
class FireShield {
public:
    bool up = false;
    // crashes: how many there were so far, in any flight.
    void tick(bool flames, int crashes) {
        if (!flames) seen_ = crashes;
        up = flames && crashes == seen_;
    }

private:
    int seen_ = 0;
};

class EngineFire {
public:
    struct Do {  // what to ask the game for. failed: it never caught, given up for good
        bool light = false, douse = false, failed = false;
    };
    bool possible = true;
    bool burning = false;

    void reset() {  // another helicopter. What was found out about the game stays
        burning = caught_ = ours_ = false;
        tries_ = 0;
        wait_ = gone_ = 0;
    }
    // Once a frame. want: the failure is on and hasn't burnt out. game: the game says the helicopter is on fire.
    Do tick(double dt, bool want, bool game) {
        Do d;
        wait_ -= dt;
        gone_ = game ? 0 : gone_ + dt;
        want = want && possible;
        if (want != wanted_) {
            wanted_ = want;
            wait_ = 0;
            tries_ = 0;
            caught_ = false;
        }
        if (!want) {
            burning = false;
            if (!game && gone_ > kFlicker) ours_ = false;
            if (ours_ && wait_ <= 0) {  // only a fire that belongs to the failure, and until it is really out
                d.douse = true;
                wait_ = kAgain;
            }
            return d;
        }
        if (game) caught_ = ours_ = true;
        burning = caught_ && gone_ < kFlicker;
        if (burning || wait_ > 0) return d;
        if (!caught_ && tries_ >= kTries) {
            possible = wanted_ = false;
            d.failed = d.douse = true;
            return d;
        }
        d.light = ours_ = true;  // also when it went out by itself, in rain or water
        ++tries_;
        wait_ = kAgain;
        return d;
    }

private:
    static constexpr double kAgain = 1, kFlicker = 0.5;  // seconds
    static constexpr int kTries = 4;
    bool wanted_ = false, caught_ = false, ours_ = false;  // ours_: belongs to the failure, and maybe still burns
    int tries_ = 0;
    double wait_ = 0, gone_ = 0;
};
