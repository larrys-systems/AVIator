// Tears parts off a made-up game's helicopter with break_off.h: one that obeys, one that doesn't, and crashes.
#include <cstdio>
#include "systems/break_off.h"

static int bad = 0;
static void check(bool ok, const char* what, double v) {
    std::printf("%s  %-78s %9.3f\n", ok ? "ok  " : "FAIL", what, v);
    if (!ok) ++bad;
}

using B = BreakOff;
struct Game {
    B b;
    B::Parts gone, broken;
    bool obeys = true, mends = true, flying = true, hold = false;
    int torn[B::kParts] = {}, repairs = 0, failed = 0;
    void run(double seconds) {
        for (int i = 0; i < seconds * 50; ++i) {
            const B::Do d = b.tick(0.02, gone, broken, flying, hold);
            if (d.tear >= 0) {
                ++torn[d.tear];
                if (obeys) {
                    broken.on[d.tear] = true;
                    if (d.tear == B::TailBoom) broken.on[B::TailRotor] = true;
                }
            }
            failed += d.failed >= 0;
            if (d.repair) {
                ++repairs;
                if (mends) broken = {};
            }
        }
    }
};

int main() {
    for (int p = 0; p < B::kParts; ++p) {
        Game g;
        g.run(1);
        check(!g.torn[p] && !g.repairs, "nothing gone: the game is left alone", p);
        g.gone.on[p] = true;
        g.run(10);
        check(g.torn[p] == 1 && g.broken.on[p] && !g.repairs && !g.failed, "gone: torn off, once", g.torn[p]);
        check(g.torn[0] + g.torn[1] + g.torn[2] == 1, "  and nothing else", g.torn[0] + g.torn[1] + g.torn[2]);
        g.hold = true;
        g.gone = {};
        g.run(5);
        check(!g.repairs, "  not repaired while the menu is open", g.repairs);
        g.gone.on[p] = true;
        g.hold = false;
        g.run(5);
        check(g.torn[p] == 1 && !g.repairs, "  still off afterwards, not torn off again", g.torn[p]);
        g.gone = {};
        g.run(5);
        check(g.repairs == 1 && !g.broken.on[p], "  repaired, once", g.repairs);
        g.gone.on[p] = true;
        g.run(5);
        check(g.torn[p] == 2 && g.broken.on[p], "  and off again the next time", g.torn[p]);
    }
    {
        Game g;
        g.flying = false;
        g.gone.on[B::TailRotor] = true;
        g.run(5);
        check(!g.torn[B::TailRotor], "on the ground it stays on", g.torn[B::TailRotor]);
        g.flying = true;
        g.run(1);
        check(g.torn[B::TailRotor] == 1, "  until you take off", g.torn[B::TailRotor]);
    }
    {
        Game g;
        g.obeys = false;
        g.gone.on[B::MainRotor] = true;
        g.run(20);
        check(g.torn[0] == 3 && g.failed == 1, "the game doesn't: three tries, told once", g.torn[0]);
        g.gone = {};
        g.run(5);
        check(!g.repairs, "  and nothing to repair", g.repairs);
    }
    {
        Game g;
        g.broken.on[B::TailRotor] = true;
        g.run(5);
        check(!g.repairs, "broken in a crash: not ours to repair", g.repairs);
        g.gone.on[B::TailRotor] = true;
        g.run(5);
        g.gone = {};
        g.run(5);
        check(!g.repairs && !g.torn[B::TailRotor], "  nor after a test of the same", g.repairs);
    }
    {
        Game g;
        g.mends = false;
        g.gone.on[B::TailBoom] = true;
        g.run(5);
        g.gone = {};
        g.run(30);
        check(g.repairs == 3, "a repair that doesn't work is given up", g.repairs);
    }
    {  // invincible from the moment it comes off until a crash
        Game g;
        check(!g.b.shield(4), "whole: no shield", 0);
        g.gone.on[B::TailRotor] = true;
        g.run(0.02);
        check(g.b.shield(4), "torn off: shielded at once", 1);
        g.run(0.3);
        check(g.b.shield(5), "  the jolt of the part doesn't end it", 1);
        g.run(5);
        check(g.b.shield(5), "  still there later", 1);
        check(!g.b.shield(6), "  a crash ends it", 0);
        g.run(5);
        check(!g.b.shield(6), "  for good", 0);
        g.gone = {};
        g.run(5);
        check(!g.b.shield(6), "  repaired: none", 0);
        g.gone.on[B::MainRotor] = true;
        g.run(2);
        check(g.b.shield(6), "  the next part starts anew", 1);
    }
    {  // from one test straight to the next, in the menu
        Game g;
        g.gone.on[B::MainRotor] = true;
        g.run(5);
        g.gone = {};
        g.gone.on[B::TailRotor] = true;
        g.run(5);
        check(!g.broken.on[B::MainRotor] && g.broken.on[B::TailRotor] && !g.failed, "from one test to the next", 0);
    }
    {  // somebody falls into the main rotor
        Game g;
        g.run(5);
        check(!g.b.shield(3), "a sound helicopter: no shield", 0);
        g.broken.on[B::MainRotor] = true;
        g.b.strike(3);
        check(g.b.shield(3), "the rotor hit something: shielded at once", 0);
        g.run(5);
        check(g.b.shield(3) && !g.repairs && !g.torn[0], "  still while it falls, nothing repaired or torn off", 0);
        check(!g.b.shield(4), "  until it crashes", 0);
        g.broken = {};
        g.run(0.1);
        check(!g.b.shield(3), "  or is repaired", 0);
    }
    std::printf(bad ? "\n%d FAILED\n" : "\nall passed\n", bad);
    return bad != 0;
}
