// Asks the game to really tear a part off the helicopter when a failure says it is gone, and to put it back when that is
// repaired. Only believes the game's own word for both. No game code: see tests/break_off_test.cpp.
#pragma once
#include <iterator>

class BreakOff {
public:
    enum Part { MainRotor, TailRotor, TailBoom, kParts };  // in the order the game asks for them
    struct Parts {
        bool on[kParts] = {};
    };
    struct Do {  // what to ask the game for: tear off this part (-1 none), repair. failed: it never came off (-1 none)
        int tear = -1, failed = -1;
        bool repair = false;
    };

    void reset() { *this = {}; }  // another helicopter
    bool ours(Part p) const { return ours_.on[p]; }

    // Once a frame. gone: what the failures say is gone. broken: what the game says is.
    // flying: nothing is torn off a helicopter standing on the ground. hold: no repair now, the menu is open.
    Do tick(double dt, const Parts& gone, const Parts& broken, bool flying, bool hold) {
        Do d;
        wait_ -= dt;
        // The boom takes the tail rotor with it: that is ours as well then, and not torn off a second time.
        const bool wholeTail = gone.on[TailBoom] && !gaveUp_.on[TailBoom];
        bool repair = false;
        for (int p = 0; p < kParts; ++p) {
            const bool with = p == TailRotor && wholeTail;
            if (!gone.on[p] && !with) {
                tries_[p] = 0;
                gaveUp_.on[p] = false;
                if (!broken.on[p]) ours_.on[p] = false;
                repair |= ours_.on[p];
                continue;
            }
            if (broken.on[p]) {
                if (tries_[p] || with) ours_.on[p] = true;
                continue;
            }
            if (with || gaveUp_.on[p] || !flying || wait_ > 0 || d.tear >= 0) continue;
            if (tries_[p] >= kTries) {
                gaveUp_.on[p] = true;
                if (d.failed < 0) d.failed = p;
                continue;
            }
            ++tries_[p];
            d.tear = p;
        }
        if (d.tear >= 0) wait_ = kAgain;
        if (!repair) repairs_ = 0;
        // A repair mends everything, so it goes on asking only for a while, in case the game can't.
        if (repair && !hold && wait_ <= 0 && repairs_ < kTries) {
            ++repairs_;
            d.repair = true;
            wait_ = kAgain;
        }
        return d;
    }

private:
    static constexpr double kAgain = 0.5;  // seconds
    static constexpr int kTries = 3;
    Parts ours_, gaveUp_;  // ours_: broken because a failure wanted it, not in a crash
    int tries_[kParts] = {}, repairs_ = 0;
    double wait_ = 0;
};
