// Offline checks for autorot.h: engine failures in all nine helicopters, flown by a pilot who does only what it says,
// and late.
#include <cstdio>
#include <deque>
#include <string>
#include "flight/control.h"
#include "flight/helis.h"
#include "advisors/autorot.h"
using namespace fl;
using autorot::Cue;

static int bad = 0;
static void check(bool ok, const std::string& what, double v) {
    std::printf("%s  %-84s %8.2f\n", ok ? "ok  " : "FAIL", what.c_str(), v);
    if (!ok) ++bad;
}

struct Seen {
    double pitch, bank, want;
    V3 rates;
    double side;
    Cue cue;
};
struct Flight {
    double down = 99, speed = 0, tilt = 0, low = 1, start = 0, reach = 0, went = 0, z15 = 0;
    bool there = false, lowered = false;
    int says[6] = {};
};
struct How {  // listens: hears the cues and never looks at the display. smooth: a stick instead of keys. holdsS: until
              // the pull
    double z = 300, v = 0.6, react = 0.45, fps = 45;
    bool listens = false, lever = false, holdsW = true, coached = true, smooth = false, holdsS = false;
    Effects fx;
    Tuning tune;
    double sea = 0, thin = 0;  // how high the ground is; strength of the thin air, see airAt
};

static Flight fly(const Heli& h, const How& w) {
    Pilot p;
    p.tune = w.tune;
    p.tune.turbulence = 0;
    p.lever = w.lever;
    p.enter(h);
    autorot::Coach coach;
    coach.enter(h);
    M3 m;
    V3 pos{0, 0, w.z}, vel{0, w.v * h.vne, 0}, ang;
    const double dt = 1 / w.fps;
    Flight r;
    std::deque<Seen> eyes;
    bool hit = false;
    double up = 0, t = 0, mark = -1, markY = 0;
    {
        Sense s;
        s.height = 1.2;
        s.dt = dt;
        for (int i = 0; i < 10; ++i) p.tick(s);
    }
    for (; t < 200 && pos.z > 0; t += dt) {
        const bool out = t > 1;
        const double pitch = std::asin(clamp(m.f.z, -1, 1)) / kDeg, bank = std::atan2(-m.r.z, m.u.z) / kDeg;
        autorot::In in;
        in.dt = dt;
        in.flying = p.active;
        in.engine = !out;
        in.fx = w.fx;
        in.fx.air = airAt(pos.z + w.sea, w.thin);
        in.m = m;
        in.vel = vel;
        in.agl = pos.z;
        in.up = up;
        in.collective = p.collective;
        in.rpm = p.model.out.rpm;
        in.lever = w.lever;
        coach.tick(in, p.tune);
        if (const autorot::Say s = coach.say(dt); s.clip)
            for (int i = 0; i < 6; ++i)
                if (!std::strcmp(s.clip, autorot::kClips[i])) ++r.says[i];
        eyes.push_back({pitch, bank, coach.wantPitch, p.model.rates * (1 / kDeg), m.toBody(vel).x, coach.cue});
        if (eyes.size() > size_t(w.react * w.fps)) eyes.pop_front();
        const Seen& e = eyes.front();
        Sense s;
        s.fx = in.fx;
        s.m = m;
        s.vel = vel;
        s.height = pos.z + 1.2;
        s.inAir = true;
        s.collided = hit;
        s.dt = dt;
        s.engine = !out;
        // Keys: down or up, nothing in between.
        double want = e.want;
        if (w.listens)
            want = e.cue == Cue::NoseUp                        ? 6
                   : e.cue == Cue::NoseDown                    ? -9
                   : e.cue == Cue::Flare                       ? 14
                   : e.cue == Cue::Hold                        ? 9
                   : e.cue == Cue::Level || e.cue == Cue::Pull ? 3
                                                               : -4;
        const double ep = (out ? want : -4) - e.pitch - 0.45 * e.rates.x,
                     eb = clamp(-e.side * 2, -10, 10) - e.bank - 0.45 * e.rates.y;
        s.pitch = ep > 3 ? 1 : ep < -3 ? -1 : 0;
        s.roll = eb > 4 ? 1 : eb < -4 ? -1 : 0;
        if (w.smooth) {
            s.pitch = clamp(ep * 0.06, -1, 1);
            s.roll = clamp(eb * 0.06, -1, 1);
        }
        if (!w.coached)
            up = out ? 1 : 0;
        else if (!out)
            up = 0;
        else if (e.cue == Cue::Lower) {
            up = 0;
            if (w.lever) s.down = 1;
            r.lowered = true;
        } else
            up = e.cue == Cue::Pull || (w.holdsW && !r.lowered && t < 1 + 3)
                     ? 1
                     : 0;  // W still down from before, until told otherwise
        s.up = up;
        if (w.holdsS && out && up == 0) s.down = 1;
        const Command c = p.tick(s);
        if (c.active) {
            vel = c.vel;
            ang = c.ang;
        }
        vel = vel + V3{-vel.x * 0.3, -vel.y * 0.3, -vel.z * 1.5} * dt;
        ang = ang + (cross(m.u, {0, 0, 1}) * 3.0 - ang * 1.0) * dt;
        r.down = -vel.z;
        r.speed = std::hypot(vel.x, vel.y);
        r.tilt = std::acos(clamp(m.u.z, -1, 1)) / kDeg;
        if (out && coach.phase == autorot::Phase::Glide) r.low = std::min(r.low, p.model.out.rpm);
        if (mark < 0 && t > 18) {
            mark = coach.reach;
            markY = pos.y;
        }
        pos = pos + vel * dt;
        m.turn(ang * dt);
    }
    r.there = pos.z <= 0;
    r.reach = mark;
    r.went = pos.y - markY;
    return r;
}

int main() {
    const auto name = [](const Heli& h, const char* s, const Flight& f) {
        char b[160];
        std::snprintf(b, sizeof b, "%s, %s: %.0f km/h, tilt %.0f, rotor at least %.0f %%; m/s down", h.name, s,
                      f.speed * 3.6, f.tilt, f.low * 100);
        return std::string(b);
    };
    // The physics decide what can be survived, and that is not everything: the two heavy ones need smooth hands, flat
    // out the rotor is gone before the speed is, and from a hover below about 150 m there is no time. Those are only
    // counted.
    const auto good = [](const Flight& f) { return f.there && f.down < 6.5 && f.tilt < 23; };
    int landed[4] = {};
    for (const Heli& h : kHelis) {
        const bool heavy = h.mass > 5000;
        How w;
        const auto must = [&](const char* s) {
            w.smooth = heavy;
            const Flight f = fly(h, w);
            check(good(f), name(h, s, f), f.down);
            return f;
        };
        w.holdsW = false;
        {
            const Flight f = must("cruise, W not held");
            check(f.says[0] == 0 && f.says[3] >= 1 && f.says[5] == 1, "  says flare and pull, nothing about the lever",
                  f.says[5]);
        }
        w = {};
        w.holdsW = false;
        w.v = 0.4;
        {
            const Flight f = must("slow cruise, 25 fps");
            if (f.reach > 0)
                check(f.went > 0.75 * f.reach && f.went < 1.4 * f.reach, "  got as far as the ring said, share",
                      f.went / f.reach);
        }
        w = {};
        w.holdsW = false;
        w.v = 0.4;
        w.fx.wind = {0, -7, 0};
        {
            const Flight f = must("into the wind");
            (void)f;
        }
        w = {};
        if (!heavy) {
            w.react = 0.25;
            {
                const Flight f = must("W held, a quick pilot");
                check(f.says[0] == 1, "  told once to lower the lever", f.says[0]);
            }
            w = {};
            w.v = 0.3;
            must("W held at 0.3 Vne, 0.45 s late");
            w = {};
            w.holdsW = false;
            w.v = 0.4;
            w.listens = true;
            must("by ear alone");
            w = {};
            w.holdsW = false;
            w.v = 0.4;
            w.lever = true;
            must("power lever");
            w = {};
        }
        w.coached = false;
        {
            const Flight f = fly(h, w);
            check(f.down > 12, name(h, "W held to the ground, to compare", f), f.down);
        }
        w = {};
        for (int held = 0; held < 4; ++held)
            for (double v : {0.0, 0.3, 0.45, 0.6, 0.85})
                for (double z : {120., 200., 300.}) {
                    w.v = v;
                    w.z = z;
                    w.holdsW = held == 1 || held == 2;
                    w.holdsS = held == 3;
                    w.react = held == 1 ? 0.25 : 0.45;
                    landed[held] += good(fly(h, w));
                }
    }
    check(landed[0] >= 100, "of 135 failures on the keyboard, landed: W not held", landed[0]);
    check(landed[1] >= 92, "  W held, let go within 0.25 s", landed[1]);
    check(landed[2] >= 80, "  W held, let go within 0.45 s", landed[2]);
    check(landed[3] >= 103, "  S held until the pull", landed[3]);
    // The easy collective without an engine, W held for half a second first and the stick left alone. The two heavy ones,
    // supervolito and swift don't get the rotor back like that: they need the glide flown.
    int back = 0;
    for (const Heli& h : kHelis) {
        double rpm[2] = {}, lever[2] = {};
        for (int down = 0; down < 2; ++down) {
            Pilot p;
            p.lever = false;
            p.tune.turbulence = 0;
            p.enter(h);
            Sense s;
            s.height = 1.2;
            s.dt = 1 / 45.;
            for (int i = 0; i < 10; ++i) p.tick(s);
            s.height = 600;
            s.inAir = true;
            s.vel = {0, 0.4 * h.vne, 0};
            for (double t = 0; t < 12; t += s.dt) {
                s.engine = t < 1;
                s.up = t > 1 && t < 1.5;
                s.down = down && t >= 1.5;
                const Command c = p.tick(s);
                s.vel = c.vel;
                s.height += c.vel.z * s.dt;
                s.m.turn(c.ang * s.dt);
            }
            rpm[down] = p.model.out.rpm;
            lever[down] = p.collective;
        }
        const std::string n = h.name;
        back += rpm[0] > 0.75;
        check(lever[1] < 0.01, n + ", W for 0.5 s, then S: the lever is all the way down", lever[1]);
        check(rpm[1] > rpm[0] - 0.01, "  and the rotor at least as fast as without S", rpm[1]);
    }
    check(back >= 5, "W for 0.5 s, then nothing: of 9 helicopters, the rotor comes back in", back);
    // Thin air changes a single landing by luck, so many are counted: over the sea, and where the ground is at 1000 m.
    int in[3] = {};
    for (int k = 0; k < 3; ++k)
        for (const Heli& h : kHelis)
            for (double v = 0.34; v < 0.62 && h.mass < 5000; v += 0.09)
                for (double z = 200; z <= 320; z += 20) {
                    How w;
                    w.holdsW = false;
                    w.v = v;
                    w.z = z;
                    w.sea = k == 2 ? 1000 : 0;
                    w.thin = k > 0;
                    in[k] += good(fly(h, w));
                }
    check(in[1] >= in[0] * 0.95, "thin air over the sea: landings, share of those without", in[1] / double(in[0]));
    check(in[2] >= in[0] * 0.95, "  ground at 1000 m", in[2] / double(in[0]));
    {  // quiet when there is nothing to do
        autorot::Coach c;
        c.enter(kHelis[6]);
        autorot::In in;
        in.dt = 0.02;
        in.flying = true;
        in.agl = 100;
        bool any = false;
        const auto run = [&](int n) {
            any = false;
            for (int i = 0; i < n; ++i) {
                c.tick(in, Tuning{});
                any |= c.on() || c.say(0.02).clip;
            }
        };
        run(100);
        check(!any, "engine runs: silent", any);
        in.engine = false;
        run(1);
        check(!any, "one odd frame: silent", any);
        in.engine = true;
        run(5);
        in.engine = false;
        in.rotor = false;
        run(100);
        check(!any, "no blades left: silent, there is nothing to advise", any);
        in.rotor = true;
        in.flying = false;
        run(100);
        check(!any, "on the ground: silent", any);
        in.flying = true;
        run(100);
        check(any, "engine out: speaks", any);
        in.engine = true;
        run(5);
        run(5);
        check(!any, "runs again: silent", any);
        in.fx.power = 0.6;
        run(100);
        check(!any, "60 % power is no autorotation", any);
    }
    std::printf(bad ? "%d FAILED\n" : "all passed\n", bad);
    return bad != 0;
}
