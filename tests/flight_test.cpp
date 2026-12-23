// Offline checks: the flight model alone, then the controller against a fake game with stock auto-hover.
#include <cstdio>
#include <cstring>
#include "flight/control.h"
#include "flight/helis.h"
#include "display/hud_glass.h"
#include "advisors/guide.h"
#include "traffic_test.h"
#include "systems/engine_guard.h"
using namespace fl;

static int bad = 0;
static void check(bool ok, const char* what, double v) {
    std::printf("%s  %-66s %8.2f\n", ok ? "ok  " : "FAIL", what, v);
    if (!ok) ++bad;
}
static void turn(M3& m, V3 w, double dt) {
    const double a = len(w) * dt;
    if (a < 1e-12) return;
    const V3 k = w * (1 / len(w));
    const double c = std::cos(a), s = std::sin(a);
    auto rot = [&](V3 v) { return v * c + cross(k, v) * s + k * (dot(k, v) * (1 - c)); };
    m.f = rot(m.f);
    m.u = rot(m.u);
    m.f = m.f * (1 / len(m.f));
    m.r = cross(m.f, m.u);
    m.r = m.r * (1 / len(m.r));
    m.u = cross(m.r, m.f);
}
static M3 pitched(double deg, double heading = 0) {
    M3 m;
    turn(m, {0, 0, heading * kDeg}, 1);
    turn(m, m.r * (deg * kDeg), 1);
    return m;
}
static Tuning calm() {
    Tuning t;
    t.turbulence = 0;
    return t;
}

// Holds an attitude and returns the state after T seconds.
static Model fly(const Heli& h, Controls c, M3 m, V3 v, double T, double height, Tuning t = calm()) {
    Model f;
    f.reset(h, v, {});
    for (double s = 0; s < T; s += 1 / 60.) f.step(c, m, height, t, 1 / 60.);
    return f;
}

struct Game {  // integrates what the plugin wrote, plus the stock helicopter's own ideas
    M3 m;
    V3 pos{0, 0, 50}, vel, ang;
    double ground = 0, dt = 1 / 60.;
    bool bodyFrame = false, stock = true, hit = false, stuckHit = false, noAirFlag = false, dead = false;
    double climb = 0, hurt = 0.2, shove = 0;  // hurt: engine health when dead. shove: m/s2 down on a healthy one   //
                                              // dead: its rotor stands still, as in the game
    void step(const Command& c) {
        if (c.active) {
            vel = c.vel;
            ang = bodyFrame ? m.toWorld(c.ang) : c.ang;
        }
        if (dead)
            vel = vel + V3{0, 0, -9.81 - (vel.z < 0 ? 0.032 : 0.009) * vel.z * std::fabs(vel.z)} * dt;
        else if (stock) {
            vel.z -= shove * dt;  // auto-hover: brakes the climb and the drift; levels the body
            vel = vel + V3{-vel.x * 0.3, -vel.y * 0.3, (climb - vel.z) * 1.5} * dt;  // climb: what W asks of it
            ang = ang + (cross(m.u, {0, 0, 1}) * 3.0 - ang * 1.0) * dt;
        }
        pos = pos + vel * dt;
        turn(m, ang, dt);
        hit = false;
        if (pos.z < ground) {
            pos.z = ground;
            if (vel.z < 0) vel.z = 0;
            hit = true;
        }
    }
    Sense sense() const {
        Sense s;
        s.m = m;
        s.vel = vel;
        s.height = pos.z - ground + 1.2;
        s.inAir = !noAirFlag && pos.z > ground + 0.02;
        s.collided = hit || stuckHit;
        s.dt = dt;
        s.engineHealth = dead ? hurt : 1;
        return s;
    }
};
static double tilt(const M3& m) {
    return std::acos(clamp(m.u.z, -1, 1)) / kDeg;
}

int main() {
    char b[128];
    for (const Heli& h : kHelis) {
        Controls c;
        Model f = fly(h, c, {}, {}, 10, 200);
        std::snprintf(b, sizeof b, "%s: mid collective hovers (vertical speed)", h.name);
        check(std::fabs(f.vel.z) < 0.4, b, f.vel.z);
        c.collective = 0.8;
        f = fly(h, c, {}, {}, 12, 200);
        std::snprintf(b, sizeof b, "%s: climb at 80%% collective, m/s", h.name);
        check(f.vel.z > 3 && f.vel.z < 22, b, f.vel.z);
        // Top speed: best level speed over attitude and collective.
        double best = 0;
        for (double p = -4; p >= -24; p -= 2)
            for (double k = 0.4; k <= 1; k += 0.05) {
                c.collective = k;
                f = fly(h, c, pitched(p), {0, 40, 0}, 40, 200);
                if (f.vel.z > -0.5 && f.out.rpm > 0.95) best = std::max(best, f.vel.y);
            }
        std::snprintf(b, sizeof b, "%s: level top speed / Vne", h.name);
        check(best > 0.75 * h.vne && best < 1.3 * h.vne, b, best / h.vne);
    }
    const Heli& h = kHelis[2];
    Controls c;
    {
        Model f = fly(h, c, pitched(-20), {}, 5, 200);
        check(f.vel.z < -1, "nose down 20, same collective: it sinks (no auto-hover), m/s", f.vel.z);
    }
    {
        Model f = fly(h, c, pitched(0), {0, 20, 0}, 4, 200);
        check(f.vel.y > 14, "level again: it coasts instead of braking, m/s after 4 s", f.vel.y);
    }
    {
        double a = fly(h, c, {}, {0, 18, 0}, 1.5, 200).vel.z;
        check(a > 1, "translational lift at 18 m/s, m/s climb", a);
    }
    {
        Controls g;
        g.collective = 0.47;
        double in = fly(h, g, {}, {}, 4, 1).vel.z, o = fly(h, g, {}, {}, 4, 200).vel.z;
        check(in > o + 0.4, "ground effect at 1 m against 200 m, m/s", in - o);
    }
    {
        Controls g;
        g.collective = 0.38;
        Tuning t = calm();
        t.vortexRing = 1;
        double on = fly(h, g, {}, {0, 0, -7}, 6, 200, t).vel.z;
        t.vortexRing = 0;
        double off = fly(h, g, {}, {0, 0, -7}, 6, 200, t).vel.z;
        check(on < off - 0.5, "vortex ring makes a vertical descent worse, m/s", on - off);
    }
    {
        Controls g;
        g.engine = false;
        g.collective = 0.22;
        Model f = fly(h, g, pitched(2), {0, 28, 0}, 12, 300);
        check(f.out.rpm > 0.75 && f.vel.z > -22, "engine out, lever down: autorotation keeps rpm", f.out.rpm);
        check(f.vel.z < -5, "  and it comes down at, m/s", f.vel.z);
        g.collective = 0.6;
        f = fly(h, g, pitched(2), {0, 28, 0}, 6, 300);
        check(f.out.rpm < 0.6, "engine out, lever up: rpm is lost", f.out.rpm);
    }
    {
        Controls g;
        g.rotor = false;
        g.collective = 1;
        Model f = fly(h, g, {}, {}, 3, 200);
        check(f.vel.z < -20 && f.out.thrustG == 0, "main rotor gone: it drops, full lever or not, m/s after 3 s",
              f.vel.z);
    }
    {
        Controls g;
        g.tailRotor = false;
        Model f = fly(h, g, {}, {}, 5, 200);
        check(std::fabs(f.rates.z) > 0.8, "tail rotor gone: it spins, rad/s", f.rates.z);
    }

    for (int body = 0; body < 2; ++body)
        for (int fps = 30; fps <= 120; fps *= 2) {
            std::printf("-- controller, setter in %s axes, %d fps, stock auto-hover on\n", body ? "body" : "world",
                        fps);
            Pilot p;
            p.frame = Frame::Unknown;
            p.tune = calm();
            p.enter(h);
            Game g;
            g.dt = 1. / fps;
            g.bodyFrame = body;
            g.m = pitched(0, 70);
            g.pos.z = 0;
            for (int i = 0; i < fps; ++i) g.step(p.tick(g.sense()));
            check(!p.active, "stays out of it on the ground", p.active);
            for (int i = 0; i < 3 * fps; ++i) {
                if (!p.active) g.vel.z = 2;
                g.step(p.tick(g.sense()));
            }
            check(p.active, "takes over after lift-off", g.pos.z);
            g.pos.z = 300;
            auto run = [&](double T, double pitch, double roll, double up, double down) {
                for (int i = 0; i < T * fps; ++i) {
                    Sense s = g.sense();
                    s.pitch = pitch;
                    s.roll = roll;
                    s.up = up;
                    s.down = down;
                    g.step(p.tick(s));
                }
            };
            run(0.6, -1, 0, 0, 0);
            run(1.5, 0, 0, 0, 0);
            check(p.frame == (body ? Frame::Body : Frame::World), "found the setter's axes", double(int(p.frame)));
            const double t0 = tilt(g.m);
            check(t0 > 8 && t0 < 35, "nose went down, deg", t0);
            check(g.m.f.z < 0, "  the right way", g.m.f.z);
            run(5, 0, 0, 0, 0);
            const double t1 = tilt(g.m);
            check(std::fabs(t1 - t0) < 6, "attitude stays put hands off (no auto-level), change", t1 - t0);
            const double v = std::hypot(g.vel.x, g.vel.y);
            check(v > 8, "and it picks up speed, m/s", v);
            V3 before = p.model.vel;
            g.vel = {0, 0, 0};
            g.hit = true;
            p.tick(g.sense());
            check(len(p.model.vel) < 2, "a crash into a wall stops it, m/s", len(p.model.vel));
            (void)before;
            // Land: level, then ease the lever down onto the ground.
            g.m = pitched(0, 70);
            g.pos.z = 3;
            g.vel = {};
            g.ang = {};
            p.collective = 0.5;
            p.model.reset(h, {}, {});
            run(0.5, 0, 0, 0, 1);
            run(12, 0, 0, 0, 0);
            check(!p.active && g.pos.z < 0.05, "lands and hands the ground back", g.pos.z);
        }
    for (int k = 0; k < 2; ++k) {
        std::printf("-- controller, %s\n", k ? "the in-air flag never set" : "the collision flag stuck on");
        Pilot p;
        p.tune = calm();
        p.enter(h);
        Game g;
        g.m = pitched(0, 70);
        g.pos.z = 0;
        (k ? g.noAirFlag : g.stuckHit) = true;
        for (int i = 0; i < 180; ++i) {
            if (!p.active && i > 30) g.vel.z = 3;
            g.step(p.tick(g.sense()));
        }
        check(p.active, "still takes over", g.pos.z);
        g.pos.z = 300;
        const auto run = [&](double T, double pitch) {
            for (int i = 0; i < T * 60; ++i) {
                Sense s = g.sense();
                s.pitch = pitch;
                g.step(p.tick(s));
            }
        };
        run(0.8, -1);
        run(1, 0);
        const double t0 = tilt(g.m);
        run(5, 0);
        check(t0 > 8 && std::fabs(tilt(g.m) - t0) < 6, "attitude still stays put, change", tilt(g.m) - t0);
    }
    {  // Hands off in a tilt while script frames go missing, frame times jump and the collision flag flickers.
        std::printf("-- controller, rough frame pacing\n");
        Heli e = h;
        e.vne = 1000;
        Pilot p;
        p.tune = calm();
        p.tune.vortexRing = 0;
        p.enter(e);
        Game g;
        g.m = pitched(0, 70);
        g.pos.z = 0;
        g.dt = 1 / 40.;
        uint32_t r = 7;
        const auto rnd = [&] {
            r = r * 1664525u + 1013904223u;
            return (r >> 8) / 16777216.0;
        };
        for (int i = 0; i < 80; ++i) {
            if (!p.active && i > 20) g.vel.z = 3;
            g.step(p.tick(g.sense()));
        }
        g.pos.z = 5000;
        double since = 0, worst = 0, start = 0;
        for (int i = 0; i < 40 * 12; ++i) {
            g.dt = 1 / 40. * (rnd() < 0.3 ? 0.4 + 1.2 * rnd() : 1);
            Command c;
            if (rnd() > 0.05) {
                Sense s = g.sense();
                s.dt = since > 0 ? since : g.dt;
                s.pitch = i > 40 && i < 80 ? -1 : 0;
                s.collided = rnd() < 0.02;
                since = 0;
                c = p.tick(s);
            }
            const V3 was = g.m.u;
            const bool ours = c.active;
            if (!ours) {
                c.active = true;
                c.vel = g.vel;
                c.ang = g.ang;
            }
            g.step(c);
            since += g.dt;
            if (i == 120) start = tilt(g.m);
            if (i > 120) worst = std::max(worst, len(g.m.u - was) / kDeg / g.dt);
        }
        check(worst < 15, "worst twitch hands off, deg/s", worst);
        check(start > 15 && std::fabs(tilt(g.m) - start) < 5, "tilt kept over 9 s, change", tilt(g.m) - start);
    }
    for (const Heli& e : kHelis) {  // Banked near 90 degrees the stock hover pushes sideways with several g: none of it
                                    // may reach the speed.
        Pilot p;
        p.tune = calm();
        p.enter(e);
        Game g;
        g.stock = false;
        g.dt = 1 / 42.;
        g.pos.z = 400;
        g.vel = {0, 30, 0};
        {
            Sense s = g.sense();
            s.inAir = false;
            s.height = 1.7;
            s.vel = {};
            for (int i = 0; i < 40; ++i) p.tick(s);
        }
        uint32_t r = 7;
        const auto rnd = [&] {
            r = r * 1664525u + 1013904223u;
            return (r >> 8) / 16777216.0;
        };
        double gained = 0, e0 = 0.5 * 30 * 30 + kG * 400;
        for (int i = 0; i < 42 * 8; ++i) {
            Sense s = g.sense();
            const double t = i * g.dt, bank = std::atan2(-g.m.r.z, g.m.u.z) / kDeg;
            if (t > 1) s.roll = bank < 82 ? 1 : bank > 95 ? -1 : 0;
            s.pitch = t > 3;
            s.down = t > 2.5 && t < 3.5;
            s.collided = rnd() < 0.3;
            g.step(p.tick(s));
            if (std::fmod(t, 1.3) > 0.5)
                g.vel =
                    g.vel + (g.m.u * std::min(60.0, kG / std::max(std::fabs(g.m.u.z), 0.05)) + V3{0, 0, -kG}) * g.dt;
            gained = std::max(gained, 0.5 * dot(g.vel, g.vel) + kG * g.pos.z - e0);
        }
        std::snprintf(b, sizeof b, "%s: banked 90, no speed out of nowhere, energy gained", e.name);
        check(gained < 300, b, gained);
    }
    for (const Heli& e :
         kHelis) {  // The turn from the user's log, then a combat landing, flown with keys (all or nothing).
        std::printf("-- %s: hard turn, then a combat landing\n", e.name);
        Pilot p;
        p.tune = calm();
        p.enter(e);
        Game g;
        g.dt = 1 / 45.;
        g.pos.z = 0;
        for (int i = 0; i < 60; ++i) {
            if (!p.active) g.vel.z = 3;
            g.step(p.tick(g.sense()));
        }
        const double v0 = 0.75 * e.vne;
        g.pos.z = 400;
        g.m = {};
        g.vel = {0, v0, 0};
        g.ang = {};
        p.release();
        g.stock = true;
        double bank = 0, pit = 0, low = 1;
        const auto fly = [&](double wantBank, double wantPitch, double wantVz, bool lever = true) {
            bank = std::atan2(-g.m.r.z, g.m.u.z) / kDeg;
            pit = std::asin(clamp(g.m.f.z, -1, 1)) / kDeg;
            Sense s = g.sense();
            const V3 r = g.m.toBody(g.ang) * (1 / kDeg);
            const double eb = wantBank - bank - 0.25 * r.y, ep = wantPitch - pit - 0.25 * r.x;
            s.roll = eb > 3 ? 1 : eb < -3 ? -1 : 0;
            s.pitch = ep > 2 ? 1 : ep < -2 ? -1 : 0;
            const double ez = wantVz - g.vel.z;
            if (lever) {
                s.up = ez > 0.7;
                s.down = ez < -0.7;
            } else
                s.up = 1;
            g.step(p.tick(s));
            low = std::min(low, p.model.out.rpm);
        };
        for (int i = 0; i < 45; ++i) fly(0, 0, 0);
        double fresh = 0;  // how far it rolls in 0.6 s from level flight: the yardstick for after the hard turn
        {
            Game g2 = g;
            Pilot p2 = p;
            for (int i = 0; i < 27; ++i) {
                Sense s = g2.sense();
                s.roll = -1;
                g2.step(p2.tick(s));
            }
            fresh = std::fabs(std::atan2(-g2.m.r.z, g2.m.u.z)) / kDeg;
        }
        double head = 0;
        V3 was = g.m.f;
        for (int i = 0; i < 45 * 6; ++i) {
            fly(60, 15, 0, false);
            head += std::asin(clamp(was.x * g.m.f.y - was.y * g.m.f.x, -1, 1)) / kDeg;
            was = g.m.f;
        }
        check(low > 0.9, "rotor speed never collapses in 6 s at 60 deg bank, full lever", low);
        check(std::fabs(head) > 90, "  heading turned, deg", head);
        const double b0 = bank;
        for (int i = 0; i < 27; ++i) {
            Sense s = g.sense();
            s.roll = -1;
            g.step(p.tick(s));
        }
        bank = std::atan2(-g.m.r.z, g.m.u.z) / kDeg;
        check(b0 - bank > 0.75 * fresh && fresh > 0.15 * e.rollRate,
              "  controls still answer: rolls out as fast as when fresh, ratio", (b0 - bank) / fresh);
        // Combat landing: 0.7 Vne at 40 m, nose up hard, bleed the speed, set it down.
        g.m = {};
        g.pos.z = 40;
        const double v1 = 0.7 * e.vne;
        g.vel = {0, v1, 0};
        g.ang = {};
        p.collective = 0.45;
        p.model.reset(e, g.vel, {});
        p.release();
        double t = 0, high = 0, touch = 0, start = g.pos.y;
        bool down = false;
        for (; t < 40 && !down; t += g.dt) {
            const double v = g.vel.y, h = g.pos.z;
            high = std::max(high, h);
            touch = -g.vel.z;
            fly(0, clamp(v * 2.2, -8, h < 4 ? 12 : 38), h > 5 ? clamp((3 - h) * 0.6, -9, 1) : v > 7 ? 0 : -1.6);
            down = g.pos.z < 0.02;
        }
        check(down && t < 18, "  combat landing: seconds from full speed to the ground", t);
        check(high < 50, "    highest point (started at 40 m)", high);
        check(touch < 3.5, "    touchdown, m/s down", touch);
        check(std::fabs(g.vel.y) < 8, "    speed left, m/s", g.vel.y);
        std::printf("      distance used %.0f m from %.0f km/h\n", g.pos.y - start, v1 * 3.6);
    }
    for (const Heli& e : kHelis) {
        std::printf("-- %s: easy collective\n", e.name);
        Pilot p;
        p.lever = false;
        p.tune = calm();
        p.enter(e);
        Game g;
        g.dt = 1 / 45.;
        g.pos.z = 0;
        const auto run = [&](double T, double up, double down, double wantPitch, double wantBank = 0) {
            double top = -1e9;
            for (int i = 0; i < T * 45; ++i) {
                Sense s = g.sense();
                s.up = up;
                s.down = down;
                const V3 r = g.m.toBody(g.ang) * (1 / kDeg);
                const double ep = wantPitch - std::asin(clamp(g.m.f.z, -1, 1)) / kDeg - 0.25 * r.x,
                             eb = wantBank - std::atan2(-g.m.r.z, g.m.u.z) / kDeg - 0.25 * r.y;
                s.pitch = ep > 2 ? 1 : ep < -2 ? -1 : 0;
                s.roll = eb > 3 ? 1 : eb < -3 ? -1 : 0;
                g.step(p.tick(s));
                top = std::max(top, g.pos.z);
            }
            return top;
        };
        for (int i = 0; i < 45; ++i) {
            if (!p.active) g.vel.z = 3;
            Sense s = g.sense();
            s.up = 1;
            g.step(p.tick(s));
        }
        g.pos.z = 200;
        run(3, 1, 0, 0);
        check(g.vel.z > 6, "W climbs, m/s", g.vel.z);
        run(3, 0, 0, 0);
        check(std::fabs(g.vel.z) < 1.2, "let go: vertical speed after 3 s", g.vel.z);
        run(6, 0, 0, -20);
        check(std::fabs(g.vel.z) < 2, "nose down 20 hands off the lever, m/s", g.vel.z);
        const double v = std::hypot(g.vel.x, g.vel.y);
        check(v > 15, "  picks up speed, m/s", v);
        run(3, 0, 0, 0);
        check(std::hypot(g.vel.x, g.vel.y) > 0.7 * v, "level: still coasts, no auto-hover, m/s",
              std::hypot(g.vel.x, g.vel.y));
        run(5, 0, 0, 10, 50);
        check(std::fabs(g.vel.z) < 4, "50 deg turn holds up, m/s", g.vel.z);
        // Combat landing with S only: flare, let it sink, touch down.
        g.m = {};
        g.pos.z = 40;
        g.vel = {0, 0.7 * e.vne, 0};
        g.ang = {};
        p.model.reset(e, g.vel, {});
        p.release();
        run(0.3, 0, 0, 0);
        double t = 0, top = 0, touch = 0, alarm = 0;
        bool low = false;
        for (; t < 30 && g.pos.z > 0.02; t += g.dt) {
            touch = -g.vel.z;
            alarm = std::max(alarm, hud::braking(-g.vel.z, g.pos.z));
            low = g.vel.y < 8;
            top = std::max(top, run(g.dt * 0.99, 0, (g.pos.z > 12 || low) ? 1 : 0,
                                    clamp(g.vel.y * 2.2, -8, g.pos.z < 4 ? 12 : 35)));
        }
        check(t < 18 && top < 46, "combat landing with W/S only, s", t);
        check(touch < 3.2, "  touchdown, m/s down", touch);
        check(alarm < 8, "  no false PULL UP on the way, m/s2", alarm);
        check(std::fabs(g.vel.y) < 10, "  speed left, m/s", g.vel.y);
        run(2, 0, 0, 0);
        check(!p.active, "  hands the ground back", g.pos.z);
    }
    std::printf("-- auto hover, on request\n");
    for (const Heli& e : kHelis) {
        const auto hoverTest = [&](Tuning t, double fps, bool lever, double bank0, double& brake, double& drift,
                                   double& dz, double& over, double& turnOff, Game& g, Pilot& p) {
            p.lever = lever;
            p.tune = t;
            p.enter(e);
            g.dt = 1 / fps;
            g.pos.z = 150;
            g.vel = {0, 0.7 * e.vne, 0};
            g.m = {};
            g.m.turn(g.m.f * (bank0 * kDeg));
            for (int i = 0; i < fps * 0.5; ++i) g.step(p.tick(g.sense()));
            p.hold(true);
            double t0 = 0;
            brake = -1;
            V3 spot, face;
            drift = dz = over = turnOff = 0;
            for (double s = 0; s < 75; s += g.dt) {
                g.step(p.tick(g.sense()));
                if (s > 3) over = std::max(over, tilt(g.m));
                if (brake < 0 && p.anchored()) brake = s;
                if (brake >= 0 && s > brake + 12 && t0 == 0) {
                    t0 = s;
                    spot = g.pos;
                    face = g.m.f;
                }
                if (t0 > 0) {
                    drift = std::max(drift, std::hypot(g.pos.x - spot.x, g.pos.y - spot.y));
                    dz = std::max(dz, std::fabs(g.pos.z - spot.z));
                    turnOff = std::max(turnOff, std::fabs(std::asin(clamp(cross(face, g.m.f).z, -1, 1))) / kDeg);
                }
            }
            if (t0 == 0) drift = 999;
        };
        Pilot p;
        Game g;
        double br, dr, dz, ov, he;
        Tuning gusty;
        gusty.turbulence = 0.3;
        hoverTest(gusty, 42, false, 0, br, dr, dz, ov, he, g, p);
        std::snprintf(b, sizeof b, "%s: from 0.7 Vne to a stop, s", e.name);
        check(br > 0 && br < 22, b, br);
        check(dr < 3 && dz < 1.5 && he < 5, "  stays put for a minute in gusts, m", dr);
        check(ov < 32, "  steepest tilt while braking, deg", ov);
        const V3 from = g.pos;
        const auto run = [&](double T, double pitch, double roll, double yaw, double up, double down) {
            for (double s = 0; s < T; s += g.dt) {
                Sense q = g.sense();
                q.pitch = pitch;
                q.roll = roll;
                q.yaw = yaw;
                q.up = up;
                q.down = down;
                g.step(p.tick(q));
            }
        };
        run(5, -1, 0, 0, 0, 0);
        const double go = dot(g.vel, g.m.f);
        check(go > 4 && go < 10, "  stick forward: moves slowly, m/s", go);
        run(9, 0, 0, 0, 0, 0);
        check(std::hypot(g.vel.x, g.vel.y) < 0.6, "  let go: stops again, m/s", std::hypot(g.vel.x, g.vel.y));
        (void)from;
        run(2, 0, 0, 1, 0, 0);
        run(1, 0, 0, 0, 0, 0);
        const V3 f0 = g.m.f;
        run(5, 0, 0, 0, 0, 0);
        check(std::fabs(cross(f0, g.m.f).z) < 0.12, "  keeps the new heading after the pedals, sin",
              cross(f0, g.m.f).z);
        g.pos.z = 80;
        double ring = 0, touch = 0;
        const V3 spot = g.pos;
        for (double s = 0; s < 60 && p.active; s += g.dt) {
            if (g.pos.z > 0.02) touch = -g.vel.z;
            ring = std::max(ring, p.model.out.vrs);
            Sense q = g.sense();
            q.down = 1;
            g.step(p.tick(q));
        }
        check(ring < 0.35, "  S from 80 m stays out of its own wash", ring);
        check(!p.active && !p.holding && touch < 2.5, "  S sets it down and switches it off, m/s down", touch);
        check(std::hypot(g.pos.x - spot.x, g.pos.y - spot.y) < 3, "    how far off the spot, m",
              std::hypot(g.pos.x - spot.x, g.pos.y - spot.y));
        double worst = 0, slowest = 0;
        int bad2 = 0;  // the settings people change, frame rates, a steep turn, the realistic lever
        for (double w : {0.0, 1.0, 2.0})
            for (double ag : {0.5, 1.0, 1.5})
                for (double as : {0.0, 0.8})
                    for (double fps : {22., 60.}) {
                        Tuning t = calm();
                        t.weight = w;
                        t.agility = ag;
                        t.assist = as;
                        Pilot q;
                        Game k;
                        hoverTest(t, fps, w == 1, 60, br, dr, dz, ov, he, k, q);
                        worst = std::max(worst, dr);
                        slowest = std::max(slowest, br < 0 ? 99 : br);
                        if (dr > 3 || dz > 2 || br < 0) {
                            ++bad2;
                            std::printf(
                                "      weight %.0f agility %.1f assist %.1f fps %.0f: stop %.1f s, drift %.2f, height "
                                "%.2f, tilt %.0f\n",
                                w, ag, as, fps, br, dr, dz, ov);
                        }
                    }
        check(!bad2, "  36 combinations of settings all hold, worst drift m", worst);
        check(slowest < 35, "    slowest stop, s", slowest);
    }
    {
        Pilot p;
        p.tune = calm();
        p.lever = false;
        p.enter(h);
        Game g;
        g.dt = 1 / 42.;
        g.vel = {0, 30, 0};
        const auto run = [&](double T) {
            for (double s = 0; s < T; s += g.dt) g.step(p.tick(g.sense()));
        };
        run(0.5);
        p.hold(true);
        run(2);
        p.hold(false);
        const double v = len(g.vel), t = tilt(g.m);
        run(1.5);
        check(!p.holding && std::fabs(tilt(g.m) - t) < 9 && t > 5,
              "switched off half way: the tilt stays yours, change deg", tilt(g.m) - t);
        (void)v;
        p.hold(true);
        check(p.holding, "on again", 1);
        Sense s = g.sense();
        s.engine = false;
        g.step(p.tick(s));
        check(!p.holding, "engine failure switches it off", 0);
        p.hold(true);
        check(!p.holding, "  and it can't be switched on", 0);
    }
    std::printf("-- vortex ring: straight down on S, then W, or the nose forward\n");
    for (const Heli& e : kHelis) {
        const auto drop = [&](double strength, double wait, bool forward, double& lost, double& worst, bool& warned) {
            Pilot p;
            p.lever = false;
            p.tune = calm();
            p.tune.turbulence = 0.3;
            p.tune.vortexRing = strength;
            p.enter(e);
            Game g;
            g.dt = 1 / 45.;
            g.pos.z = 900;
            double t = 0, at = -1, z = 0;
            lost = 999;
            worst = 0;
            warned = false;
            bool out = false;
            for (; t < 30 && g.pos.z > 0; t += g.dt) {
                Sense s = g.sense();
                if (at < 0 && (p.model.out.vrs > 0.25 || t > 8)) {
                    warned = p.model.out.vrs > 0.25;
                    at = t;
                    z = g.pos.z;
                }
                if (at < 0 || t < at + wait)
                    s.down = 1;
                else {
                    s.up = 1;
                    out |= p.model.out.vrs < 0.05;
                    if (forward) {
                        const double nose = std::asin(clamp(g.m.f.z, -1, 1)) / kDeg;
                        s.pitch = clamp(((out ? 0 : -25) - nose - 0.3 * p.model.rates.x / kDeg) / 12, -1, 1);
                    }
                    if (g.vel.z > -1) {
                        lost = z - g.pos.z;
                        break;
                    }
                }
                worst = std::max(worst, -g.vel.z);
                g.step(p.tick(s));
            }
        };
        double lw, lf, sw, sf;
        bool warn, w2;
        drop(1, 0.3, false, lw, sw, warn);
        drop(1, 0.3, true, lf, sf, w2);
        std::snprintf(b, sizeof b, "%s: warned, W alone doesn't stop it, height lost m", e.name);
        check(warn && lw > 90, b, lw);
        check(sw > 15 && sw < 30, "  the sink runs away to, m/s", sw);
        check(lf < 60, "  nose forward at the warning: height lost, m", lf);
        drop(1, 1.5, true, lf, sf, w2);
        check(lf < 110, "  a second later, m", lf);
        drop(0.2, 0.3, false, lw, sw, w2);
        check(lw < 60, "  Casual (20 %): W alone gets out, m", lw);
        drop(0, 0.3, false, lw, sw, w2);
        check(!w2 && lw < 40, "  0 %: no ring at all, m", lw);
        // S held all the way down with no forward speed: fine from low down, deadly from high up. And the same at every
        // frame rate.
        const auto sink = [&](double from, double fps) {
            Pilot p;
            p.lever = false;
            p.tune = calm();
            p.enter(e);
            Game g;
            g.dt = 1 / fps;
            g.pos.z = from;
            double v = 0, most = 0;
            for (double t = 0; t < 60 && g.pos.z > 0; t += g.dt) {
                Sense s = g.sense();
                s.down = 1;
                v = -g.vel.z;
                most = std::max(most, v);
                g.step(p.tick(s));
            }
            return from > 50 ? most : v;
        };
        check(sink(30, 45) < 3, "  S all the way down from 30 m, touchdown m/s", sink(30, 45));
        check(sink(120, 45) > 10, "    from 120 m, fastest m/s", sink(120, 45));
        check(std::fabs(sink(120, 22) - sink(120, 120)) < 5, "    22 against 120 fps, m/s",
              sink(120, 22) - sink(120, 120));
        double ring = 0;  // hard turns with the stick pulled, high up, both ways, slowing right down
        for (double bank : {50., 70., 80., -75.})
            for (double v : {0.4, 0.7}) {
                Pilot p;
                p.lever = false;
                p.tune = calm();
                p.enter(e);
                Game g;
                g.dt = 1 / 45.;
                g.pos.z = 300;
                g.vel = {0, v * e.vne, 0};
                g.m.turn(g.m.f * (bank * kDeg));
                for (double t = 0; t < 6; t += g.dt) {
                    Sense s = g.sense();
                    s.pitch = t < 4 ? 1 : 0;
                    g.step(p.tick(s));
                    ring = std::max(ring, p.model.out.vrs);
                }
            }
        check(ring < 0.25, "  hard turns stay clear of it, most", ring);
        {
            Pilot p;
            p.lever = false;
            p.tune = calm();
            p.enter(e);
            Game g;
            g.dt = 1 / 45.;
            g.pos.z = 600;
            for (int i = 0; i < 20; ++i) g.step(p.tick(g.sense()));
            p.hold(true);
            const bool was = p.holding;
            p.hold(false);
            for (double t = 0; t < 7; t += g.dt) {
                Sense s = g.sense();
                s.down = 1;
                g.step(p.tick(s));
            }
            p.hold(true);
            check(was && !p.holding, "  auto hover won't hold you in it", p.model.out.vrs);
        }
    }
    std::printf("-- the tail rotor loses its grip: slow, at high power, wind from the left\n");
    for (const Heli& e : kHelis) {
        enum Act { Nothing, Pedal, LessPower, Nose, Wrong };
        struct Run {
            double slip = 0, spin = 0, over = -1, turned = 0;  // over: seconds until the spin has stopped
            double half = -1;                                  // seconds from W to a slip of 0.5
        };
        // Hands off the pedals until the nose swings round, then one way out of it. from: the wind, 0 ahead, -90 left.
        const auto climb = [&](double from, double wind, double up, Act act, double strength = 1, double fps = 45,
                               bool hold = false, double assist = 0.8, double T = 14) {
            Pilot p;
            p.lever = false;
            p.tune = calm();
            p.tune.tailSpin = strength;
            p.tune.assist = assist;
            p.enter(e);
            Game g;
            g.dt = 1 / fps;
            g.pos.z = 200;
            Run r;
            double at = -1;
            const V3 blow = V3{-std::sin(from * kDeg), -std::cos(from * kDeg), 0} * wind;
            for (double t = 0; t < T; t += g.dt) {
                Sense s = g.sense();
                s.fx.wind = blow;
                s.up = t > 1 ? up : 0;
                if (hold && t > 0.5 && !p.holding) p.hold(true);
                const double rate = -g.ang.z / kDeg, slip = p.model.out.slip;
                r.slip = std::max(r.slip, slip);
                r.spin = std::max(r.spin, rate);
                if (t > 1) r.turned += rate * g.dt;
                if (r.half < 0 && slip > 0.5) r.half = t - 1;
                if (act == Wrong && slip > 0.02) s.yaw = -1;
                if (at < 0 && (act == Pedal ? slip > 0.3 : rate > 45)) at = t;
                if (act != Nothing && at >= 0) {
                    if (act == Pedal) s.yaw = clamp(rate / 10, 0, 1);
                    if (act == LessPower) s.up = 0;
                    if (act == Nose)
                        s.pitch = clamp(
                            (-20 - std::asin(clamp(g.m.f.z, -1, 1)) / kDeg - 0.3 * p.model.rates.x / kDeg) / 12, -1, 1);
                    if (r.over < 0 && t > at + 0.3 && rate < 10) r.over = t - at;
                }
                g.step(p.tick(s));
            }
            return r;
        };
        Run r = climb(-90, 10, 1, Nothing);
        std::snprintf(b, sizeof b, "%s: W in 10 m/s from the left, no pedal: spins right, deg/s", e.name);
        // The slow Sea Sparrow drifts out of it before the tail lets go. With right pedal it doesn't, see below.
        const bool drifts = !std::strcmp(e.name, "seasparrow");
        check(r.spin > (drifts ? 0 : 60) && r.spin < 200, b, r.spin);
        const double slow = climb(-90, 10, 1, Nothing, 1, 22).spin, fast = climb(-90, 10, 1, Nothing, 1, 120).spin;
        check(std::fabs(slow - fast) < 15, "  22 against 120 fps, deg/s", slow - fast);
        r = climb(-90, 10, 1, Pedal);
        check(r.spin < 45, "  left pedal at the warning: fastest turn, deg/s", r.spin);
        const double alone = climb(-90, 10, 1, Nothing).half;
        r = climb(-90, 10, 1, Wrong);
        const double wrong = r.half;
        check(r.spin > 60 && r.spin < 250, "  right pedal: spins, deg/s", r.spin);
        check(wrong > 0 && (alone > 1.4 * wrong || (drifts && alone < 0)),
              "  half gone, later without right pedal than with it, s", alone - wrong);
        r = climb(-90, 10, 1, LessPower);
        check(drifts || (r.over > 0 && r.over < 4), "  spinning, W let go: over after, s", r.over);
        r = climb(-90, 10, 1, Nose);
        check(drifts || (r.over > 0 && r.over < 9), "  spinning, nose forward: over after, s", r.over);
        r = climb(-90, 10, 1, Nothing, 0.3);
        check(r.spin < 40, "  Casual (30 %): fastest turn, deg/s", r.spin);
        r = climb(-90, 10, 1, Nothing, 0);
        check(r.slip == 0 && r.spin < 20, "  0 %: none, deg/s", r.spin);
        r = climb(-90, 10, 1, Nothing, 1, 45, true);
        check(std::fabs(r.turned) < 30, "  auto hover, W held: turned, deg", r.turned);
        Run still, breeze, storm;
        for (int from = -180; from < 180; from += 30) {
            still.slip = std::max(still.slip, climb(from, 0, 1, Nothing).slip);
            breeze.slip = std::max(breeze.slip, climb(from, 5, 1, Nothing).slip);
            for (double assist : {0.15, 0.8})
                storm.slip = std::max(storm.slip, climb(from, 13, 0, Nothing, 1, 45, false, assist).slip);
        }
        check(still.slip < 0.01, "  W in still air: never", still.slip);
        check(breeze.slip < 0.2, "  W in a breeze of 5 m/s from anywhere: never", breeze.slip);
        check(storm.slip < 0.2, "  hovering in 13 m/s from anywhere: never", storm.slip);
        double hard = 0;  // turns with the stick pulled, both ways, and stopping hard with the nose up
        for (double bank : {50., 70., -50., -75., 0.})
            for (double v : {0.4, 0.7, 1.0}) {
                Pilot p;
                p.lever = false;
                p.tune = calm();
                p.enter(e);
                Game g;
                g.dt = 1 / 45.;
                g.pos.z = 300;
                g.vel = {0, v * e.vne, 0};
                g.m.turn(g.m.f * (bank * kDeg));
                for (double t = 0; t < 8; t += g.dt) {
                    Sense s = g.sense();
                    if (bank != 0)
                        s.pitch = t < 4 ? 1 : 0;
                    else
                        s.pitch = clamp((clamp(g.vel.y * 2.2, -8, 35) - std::asin(clamp(g.m.f.z, -1, 1)) / kDeg -
                                         0.3 * p.model.rates.x / kDeg) /
                                            12,
                                        -1, 1);
                    g.step(p.tick(s));
                    hard = std::max(hard, p.model.out.slip);
                }
            }
        check(hard < 0.25, "  hard turns and hard stops: most", hard);
    }
    std::printf("-- the game's rotor stops without a word\n");
    for (double fps : {22., 42., 120.})
        for (int up = 0; up < 2; ++up) {
            Pilot p;
            p.tune = calm();
            p.lever = false;
            p.enter(h);
            Game g;
            g.dt = 1 / fps;
            g.pos.z = 400;
            double t = 0, found = -1;
            bool early = false;
            const auto tick = [&](double u, double pitch, double roll, double down) {
                Sense q = g.sense();
                q.up = u;
                q.pitch = pitch;
                q.roll = roll;
                q.down = down;
                g.climb = 9 * u - 9 * down;
                g.step(p.tick(q));
                t += g.dt;
            };
            const auto fly = [&](double T, double u, double pitch, double roll, double down) {
                for (double e = t + T; t < e;) {
                    tick(u, pitch, roll, down);
                    early |= p.gameRotorDead;
                }
            };
            fly(4, 0, 0, 0, 0);
            fly(4, 1, 0, 0, 0);
            fly(3, 0, 0, 0, 0);
            fly(1, 0, -1, 0, 0);
            fly(4, 0, 0, 0, 0);
            fly(1, 0, 1, 0, 0);
            fly(3, 0, 0, 0, 1);
            fly(3, 0, 0, 0, 0);
            fly(1, 0, 0, 1, 0);
            fly(3, 1, 0, 0, 0);
            fly(1, 0, 0, -1, 0);
            p.hold(true);
            fly(12, 0, 0, 0, 0);
            p.hold(false);
            std::snprintf(b, sizeof b, "%.0f fps: healthy, never mistaken for dead in %.0f s", fps, t);
            check(!early, b, early);
            g.pos.z = 400;
            g.dead = true;
            const double t0 = t;
            while (t < t0 + 9) {
                tick(up, 0, 0, 0);
                if (found < 0 && p.gameRotorDead) found = t - t0;
            }
            check(found > 0.5 && found < 2.5,
                  up ? "  rotor dead, W held: noticed after, s" : "  rotor dead, hands off: noticed after, s", found);
            check(g.vel.z < -4 && !p.canHold(), "    and it comes down, m/s", g.vel.z);
            if (up) continue;  // fallen too fast by now to feel it: then the health going up tells (plugin/plugin.cpp)
            g.dead = false;
            g.pos.z = 400;
            const double t1 = t;
            while (t < t1 + 8 && p.gameRotorDead) tick(0, 0, 0, 0);
            check(!p.gameRotorDead, "    repaired in the air: flies again after, s", t - t1);
        }
    {
        Pilot p;
        p.tune = calm();
        p.lever = false;
        p.enter(h);
        Game g;
        g.pos.z = 400;
        for (int i = 0; i < 180; ++i) g.step(p.tick(g.sense()));
        for (int i = 0; i < 180; ++i) {
            Sense q = g.sense();
            q.rotor = false;
            q.up = 1;
            g.step(p.tick(q));
        }
        check(g.vel.z < -18 && !p.engineOk(), "main rotor reported broken: it drops with W held, m/s", g.vel.z);
    }
    for (int fixed = 0; fixed < 2;
         ++fixed) {  // seen in the game: down with a dead rotor, W held, and the game bounces it off the ground
        Pilot p;
        p.tune = calm();
        p.lever = false;
        p.enter(h);
        Game g;
        g.dt = 1 / 42.;
        g.pos.z = 60;
        double top = 0, took = -1;
        const auto tick = [&](double u) {
            Sense q = g.sense();
            q.up = u;
            g.climb = 13 * u;
            g.step(p.tick(q));
        };
        for (int i = 0; i < 84; ++i) tick(0);
        g.dead = true;
        for (int i = 0; i < 42 * 25; ++i) tick(1);
        check(!p.active && p.gameRotorDead && g.pos.z < 0.1, "dead rotor, W held: it's down and stays known as dead",
              g.pos.z);
        if (!fixed) {
            for (int k = 0; k < 5; ++k) {
                g.vel.z = 5.5;
                for (int i = 0; i < 42 * 4; ++i) {
                    tick(1);
                    top = std::max(top, g.pos.z);
                }
            }
            check(p.gameRotorDead && top < 2.5, "  five bounces with W held: no take-off, highest m", top);
        } else {
            g.dead = false;
            for (int i = 0; i < 42 * 8 && took < 0; ++i) {
                tick(1);
                if (p.active) took = i * g.dt;
            }
            check(took > 0 && took < 4 && p.engineOk(), "  repaired: takes off again, ours after, s", took);
        }
    }
    {
        Pilot p;
        p.tune = calm();
        p.lever = false;
        p.enter(h);
        Game g;
        g.dt = 1 / 42.;
        g.pos.z = 100;
        double found = -1;
        const auto tick = [&] {
            Sense q = g.sense();
            q.up = 1;
            g.climb = 13;
            g.step(p.tick(q));
        };
        for (int i = 0; i < 42 * 6; ++i) tick();
        const double v = g.vel.z;
        g.dead = true;
        for (int i = 0; i < 42 * 5 && found < 0; ++i) {
            tick();
            if (p.gameRotorDead) found = i * g.dt;
        }
        check(v > 6 && found > 0 && found < 2.5, "rotor dies in a fast climb: noticed after, s", found);
    }
    for (int dies = 0; dies < 2; ++dies) {  // nose down and hands off, as seen in the game
        Pilot p;
        p.tune = calm();
        p.lever = false;
        p.enter(h);
        Game g;
        g.dt = 1 / 42.;
        g.pos.z = 300;
        double found = -1;
        const auto tick = [&](double pitch) {
            Sense q = g.sense();
            q.pitch = pitch;
            g.climb = 0;
            g.step(p.tick(q));
        };
        for (int i = 0; i < 42 * 2; ++i) tick(0);
        for (int i = 0; i < 200 && tilt(g.m) < 10; ++i) tick(-1);
        for (int i = 0; i < 42; ++i) tick(0);
        const double lean = tilt(g.m);
        g.dead = dies;
        for (int i = 0; i < 42 * (dies ? 5 : 20) && found < 0; ++i) {
            tick(0);
            if (p.gameRotorDead) found = i * g.dt;
        }
        if (dies)
            check(lean > 20 && lean < 36 && found > 0 && found < 3, "rotor dies nose down, hands off: noticed after, s",
                  found);
        else
            check(lean > 20 && lean < 36 && found < 0, "nose down and healthy for 20 s: no false alarm, tilt deg",
                  lean);
    }
    std::printf("-- the tail: rotor broken (1), all of it missing (2)\n");
    for (const Heli& e : kHelis) {
        struct Seen {
            double yaw = 0, slip = 0, tilt = 0;
            int upsets = 0;
        };
        // Flies for T s and looks at the last quarter. hold: a pilot on the stick keeps it level, and with only the
        // tail rotor broken at its speed. pedal: and stands on a pedal.
        const auto spin = [&](int fail, double v, double fps, bool hold, double pedal, double T) {
            Pilot p;
            p.tune = calm();
            p.lever = false;
            p.enter(e);
            Game g;
            g.dt = 1 / fps;
            g.pos.z = 400;
            g.vel = {0, v, 0};
            Seen r;
            int n = 0;
            V3 lean;
            for (double t = -2; t < T; t += g.dt) {
                Sense q = g.sense();
                const bool on = t >= 0;
                q.tailRotor = !on || !fail;
                q.boom = !on || fail < 2;
                if (hold) {
                    V3 up{0, 0, 1};
                    if (v > 0 && fail == 1) up = up + g.m.f * clamp((v - g.m.toBody(g.vel).y) * 0.04, -0.12, 0.35);
                    const V3 x = g.m.toBody(cross(g.m.u, up));
                    lean = limit(lean + x * (3 * g.dt), 1);
                    q.pitch = clamp(x.x * 4 + lean.x - p.model.rates.x, -1, 1);
                    q.roll = clamp(x.y * 4 + lean.y - p.model.rates.y, -1, 1);
                }
                q.yaw = on ? pedal : 0;
                const V3 f = g.m.f;
                g.step(p.tick(q));
                if (on) r.tilt = std::max(r.tilt, tilt(g.m));
                if (t > T * 0.75) {
                    const V3 a = g.m.toBody(g.vel);
                    r.yaw += std::asin(clamp(cross(f, g.m.f).z, -1, 1)) / kDeg / g.dt;
                    r.slip += std::atan2(a.x, std::max(a.y, 0.1)) / kDeg;
                    ++n;
                }
            }
            r.yaw /= n;
            r.slip /= n;
            r.upsets = p.upsets;
            return r;
        };
        // Down to the ground with S, on the stick only. Tail rotor broken: from a fast approach, so the fin keeps it
        // straight.
        const auto land = [&](int fail, double& down, double& turning, double& lean, double& speed) {
            Pilot p;
            p.tune = calm();
            p.lever = false;
            p.enter(e);
            Game g;
            g.dt = 1 / 42.;
            g.pos.z = fail == 1 ? 60 : 5;
            g.vel = {0, fail == 1 ? 0.5 * e.vne : 0.0, 0};
            V3 sum;
            double t = 0;
            for (; t < 60 && g.pos.z > 0; t += g.dt) {
                Sense q = g.sense();
                const bool on = t > 1;
                q.tailRotor = !on;
                q.boom = !on || fail < 2;
                q.down = on && (fail == 1 || g.vel.z > -5); /* straight down: slowly, or it ends in the vortex ring */
                const double fast = g.m.toBody(g.vel).y;
                V3 up{0, 0, 1};
                if (fail == 1) up = up + g.m.f * clamp((0.42 * e.vne - fast) * 0.03, -0.12, 0.20);
                const V3 x = g.m.toBody(cross(g.m.u, up));
                sum = limit(sum + x * (3 * g.dt), 1);
                q.pitch = clamp(x.x * 4 + sum.x - p.model.rates.x, -1, 1);
                q.roll = clamp(x.y * 4 + sum.y - p.model.rates.y, -1, 1);
                down = -g.vel.z;
                turning = std::fabs(p.model.rates.z) / kDeg;
                lean = tilt(g.m);
                speed = std::hypot(g.vel.x, g.vel.y);
                g.step(p.tick(q));
            }
            return g.pos.z <= 0;
        };
        const Seen h1 = spin(1, 0, 42, true, 0, 8), h1p = spin(1, 0, 42, true, 1, 8), slow = spin(1, 0, 22, true, 0, 8),
                   quick = spin(1, 0, 120, true, 0, 8), c1 = spin(1, 0.6 * e.vne, 42, true, 0, 10),
                   h2 = spin(2, 0, 42, true, 0, 3), c2 = spin(2, 0.6 * e.vne, 42, true, 0, 6),
                   off2 = spin(2, 0, 42, false, 0, 6);
        std::snprintf(b, sizeof b, "%s 1: hovering it spins, deg/s", e.name);
        check(h1.yaw < -45 && h1.yaw > -110, b, h1.yaw);
        check(std::fabs(h1p.yaw - h1.yaw) < 1, "  the pedals do nothing, difference deg/s", h1p.yaw - h1.yaw);
        check(std::fabs(slow.yaw - quick.yaw) < 5 && !slow.upsets && !quick.upsets,
              "  the same at 22 and 120 fps, difference deg/s", slow.yaw - quick.yaw);
        const bool draggy =
            !std::strcmp(e.name, "seasparrow");  // slow and working hard: it slips a lot and still turns a little
        check(std::fabs(c1.yaw) < (draggy ? 12 : 6), "  at speed the fin all but stops the spin, deg/s", c1.yaw);
        check(std::fabs(c1.slip) < (draggy ? 40 : 20), "    flying sideways by, deg", c1.slip);
        double down = 0, turning = 0, lean = 0, speed = 0;
        bool there = land(1, down, turning, lean, speed);
        std::snprintf(b, sizeof b, "  run-on landing at %.0f m/s: %.1f m/s down, tilt %.0f, turning deg/s", speed, down,
                      lean);
        check(there && down < 3 && turning < 20 && lean < 15, b, turning);
        check(h2.yaw < h1.yaw - 20, "  2: hovering it spins faster, deg/s", h2.yaw);
        check(c2.yaw < -30, "  2: at speed nothing holds it, deg/s", c2.yaw);
        check(off2.tilt > 60, "  2: hands off it falls over, tilt deg", off2.tilt);
        check(h2.tilt < 15, "  2: a pilot can still hold it up, tilt deg", h2.tilt);
        there = land(2, down, turning, lean, speed);
        std::snprintf(b, sizeof b, "  2: down with S, spinning %.0f deg/s, tilt %.0f, m/s down", turning, lean);
        check(there && down < 3 && lean < 20, b, down);
    }
    {  // auto hover gives up, and after the repair everything is back
        Pilot p;
        p.tune = calm();
        p.lever = false;
        p.enter(h);
        Game g;
        g.dt = 1 / 42.;
        g.pos.z = 300;
        bool boom = true, rotor = true;
        const auto run = [&](double T) {
            for (double t = 0; t < T; t += g.dt) {
                Sense q = g.sense();
                q.tailRotor = rotor;
                q.boom = boom;
                g.step(p.tick(q));
            }
        };
        for (int all = 0; all < 2; ++all) {
            run(2);
            p.hold(true);
            check(p.holding, all ? "whole tail: auto hover on" : "tail rotor: auto hover on", 1);
            rotor = false;
            boom = !all;
            run(3);
            check(!p.holding && !p.canHold(), "  the failure ends it", p.holding);
            rotor = boom = true;
            run(3);
            check(std::fabs(p.model.rates.z) < 0.5 && p.canHold(),
                  "  repaired: after 3 s the spin is gone, only the fin still turns it into the wind, rad/s",
                  p.model.rates.z);
            p.hold(true);
            run(20);
            check(p.holding && tilt(g.m) < 3 && len(g.vel) < 0.6 && std::fabs(p.model.rates.z) < 0.02,
                  "  and auto hover catches it, m/s", len(g.vel));
            p.hold(false);
        }
        hud::Data d;
        hud::Radar r;
        d.flying = true;
        d.agl = 100;
        d.tail = false;
        const auto shown = [&](const char* s) {
            hud::Glass k;
            k.draw(d, r, 1920, 1080, 1, true);
            for (const hud::Op& o : k.ops)
                if (o.str == s) return true;
            return false;
        };
        check(shown("TAIL ROTOR") && !shown("TAIL LOST"), "warning: TAIL ROTOR", 1);
        d.boom = false;
        check(shown("TAIL LOST") && !shown("TAIL ROTOR"), "warning: TAIL LOST", 1);
    }
    for (int up = 0; up < 2;
         ++up) {  // seen in the game: sound engine, 150 km/h, and the game pushes it down at 13 m/s2 for seconds
        Pilot p;
        p.tune = calm();
        p.lever = false;
        p.enter(h);
        Game g;
        g.dt = 1 / 42.;
        g.pos.z = 400;
        g.vel = {0, 41, 0};
        g.climb = 13 * up;
        bool alarm = false;
        for (int i = 0; i < 42 * 30; ++i) {
            g.shove = i > 84 ? 10 + 3 * std::sin(i * 0.01) : 0;
            Sense q = g.sense();
            q.up = up;
            g.step(p.tick(q));
            alarm |= p.gameRotorDead || !p.engineOk();
        }
        check(!alarm,
              up ? "  the same in a climb with W: no engine failure"
                 : "sound engine, pushed down hard by the game for 28 s: no engine failure",
              alarm);
    }
    {
        Pilot p;
        p.tune = calm();
        p.lever = false;
        p.enter(h);
        Game g;
        g.dt = 1 / 42.;
        g.pos.z = 80;
        g.hurt = 0;
        double top = 0;
        const auto tick = [&](double pitch) {
            Sense q = g.sense();
            q.up = 1;
            q.pitch = pitch;
            g.climb = 13;
            g.step(p.tick(q));
        };
        for (int i = 0; i < 84; ++i) tick(0);
        g.dead = true;
        tick(1);
        check(p.gameRotorDead && !p.canHold(), "engine health 0: known at once, stick moving or not", p.gameRotorDead);
        for (int i = 0; i < 42 * 25; ++i) tick(i / 20 % 2 ? 0.3 : -0.3);
        for (int k = 0; k < 5; ++k) {
            g.vel.z = 5.5;
            for (int i = 0; i < 168; ++i) {
                tick(0);
                top = std::max(top, g.pos.z);
            }
        }
        check(top < 2.5 && p.gameRotorDead, "  and no second take-off, highest m", top);
        g.dead = false;
        for (int i = 0; i < 84; ++i) tick(0);
        check(p.active && p.engineOk(), "  repaired: flies again", g.pos.z);
    }
    std::printf("-- weight\n");
    for (const Heli& e : kHelis) {
        double carry[3], peak[3], stop[3];
        int n = 0;
        for (double w : {0.0, 1.0, 2.0}) {
            const auto fly = [&](double bankTo, double pull, double T, double& g, double& after) {
                Pilot p;
                p.lever = false;
                p.tune = calm();
                p.tune.weight = w;
                p.enter(e);
                M3 m;
                V3 v{0, 0.6 * e.vne, 0};
                g = 0;
                double at = -1, let = 0;
                for (int i = 0; i < T * 45; ++i) {
                    Sense s;
                    s.m = m;
                    s.vel = v;
                    s.height = 300;
                    s.inAir = true;
                    s.dt = 1 / 45.;
                    const double b = std::atan2(-m.r.z, m.u.z) / kDeg;
                    if (at < 0 && b > bankTo) at = i, let = b;
                    if (pull > 0) {
                        s.roll = clamp((bankTo - b - 0.3 * p.model.rates.y / kDeg) / 10, -1, 1);
                        s.pitch = i > 90 ? pull : 0;
                        s.up = i > 90;
                    } else
                        s.roll = at < 0 ? 1 : 0;
                    const Command c = p.tick(s);
                    if (c.active) {
                        v = c.vel;
                        m.turn(c.ang * s.dt);
                    }
                    g = std::max(g, p.model.out.thrustG);
                }
                after = pull > 0 ? len(v) : std::atan2(-m.r.z, m.u.z) / kDeg - let;
            };
            double g, x;
            fly(25, 0, 3, g, x);
            carry[n] = x;
            fly(60, 1, 4, peak[n], stop[n]);
            ++n;
        }
        check(carry[1] > 1.2 * carry[0] && carry[2] > 1.1 * carry[1],
              (std::string(e.name) + ": keeps rolling after you let go, deg").c_str(), carry[1]);
        check(peak[1] < 2.2 && peak[1] < peak[0] - 0.3 && peak[2] < peak[1], "  hardest pull, g", peak[1]);
    }
    std::printf("-- HUD warnings (amber from 4.5-5 m/s2, PULL UP from 8-9)\n");
    {
        hud::Radar r;
        r.works = true;
        const auto path = [&](V3 vel, double dist, V3 n) {
            r.pathHit = dist;
            r.pathNormal = n;
            return hud::brakingAhead(r, vel);
        };
        check(path({0, 40, 0}, 150, {0, -1, 0}) > 5, "wall 150 m ahead at 144 km/h: OBSTACLE AHEAD",
              path({0, 40, 0}, 150, {0, -1, 0}));
        check(path({0, 40, 0}, 80, {0, -1, 0}) > 9, "wall 80 m ahead: PULL UP", path({0, 40, 0}, 80, {0, -1, 0}));
        check(path({0, 40, 0}, 80, {}) > 9, "same without a surface direction", path({0, 40, 0}, 80, {}));
        check(path({0, 50, -5}, 250, {0, 0, 1}) < 5, "shallow approach over flat ground: quiet",
              path({0, 50, -5}, 250, {0, 0, 1}));
        check(path({0, 45, -20}, 60, {0, 0, 1}) > 5, "dive at the ground: warned", path({0, 45, -20}, 60, {0, 0, 1}));
        check(hud::braking(20, 20) > 8, "falling 20 m/s at 20 m: PULL UP", hud::braking(20, 20));
        r.works = false;
        check(path({0, 40, 0}, 50, {0, -1, 0}) == 0, "radar off: no obstacle warning", 0);
        // The drawing itself: any attitude, nothing broken or outside sane bounds.
        hud::Glass h;
        hud::Data d;
        r.works = true;
        bool fine = true;
        size_t most = 0;
        for (int i = 0; i < 4000; ++i) {
            d.m = {};
            d.m.turn({i * 0.7, i * 0.31, i * 0.13});
            d.pos = {i * 3.0 - 6000, 2500 - i * 1.7, i % 700 - 20.0};
            d.vel = {i % 97 - 48.0, i % 61 - 30.0, i % 41 - 20.0};
            d.agl = i % 300;
            d.flying = i % 5;
            d.wpt = i % 3;
            d.wptAt = {double(i % 900), double(-i), 0};
            d.time = i * 0.03;
            d.rpm = (i % 12) / 10.0;
            d.vrs = (i % 10) / 10.0;
            d.standing = i % 4 == 0;
            d.guided = i % 3 == 1;
            d.spotKnown = i % 2;
            d.wantAlt = d.pos.z + i % 90 - 45;
            d.wantSpeed = i % 50;
            d.cue = i % 7 ? "FORWARD 12 m" : "";
            d.note = "12.0 m to the spot";
            d.avoid = i % 5 == 0 ? 1 : i % 5 == 1 ? -1 : 0;
            d.trafficText = i % 9 ? "" : "2 O'CLOCK HIGH";
            d.traffic.clear();
            for (int k = 0; k < i % 6; ++k)
                d.traffic.push_back(
                    {d.pos + V3{std::sin(i + k) * 90 * k * k, std::cos(i * k) * 400, double(i % 200 - 100)},
                     i % 9 - 4.0, k % 4});
            if (i % 11 == 0) d.result = "GOOD LANDING  80", d.resultNote = "1.2 m/s down";
            for (int k = 0; k < hud::Radar::kSlots; ++k)
                r.slot[k] = {
                    d.pos + V3{std::sin(k * 5 * kDeg), std::cos(k * 5 * kDeg), 0} * (1.0 + (i * 7 + k * k) % 299),
                    (i + k) % 4 != 0, (k % 20) / 10.0};
            h.draw(d, r, i % 2 ? 2560 : 3440, 1440, 1, i % 7);
            most = std::max(most, h.ops.size());
            for (const hud::Op& o : h.ops)
                fine = fine && std::isfinite(o.x + o.y + o.w + o.h) && o.x > -0.1f && o.y > -0.1f && o.x + o.w < 1.1f &&
                       o.y + o.h < 1.1f && (o.text ? !o.str.empty() : o.w > 0 && o.h > 0);
        }
        // Sky and ground on the right side of the horizon, checked against the helicopter's own axes. Level first.
        int wrong = 0, looked = 0, skies = 0;
        for (int i = 0; i < 3000; ++i) {
            d.m = {};
            if (i) d.m.turn({std::sin(i * 1.3) * 1.2, std::cos(i * 0.7) * 1.4, i * 0.4});
            const double cosp = std::sqrt(1 - d.m.f.z * d.m.f.z), nose = std::asin(clamp(d.m.f.z, -1, 1)) / kDeg;
            if (cosp < 0.2) continue;
            h.draw(d, r, 2560, 1440, 1, true);
            const double S = 1440 / 1080.0, ox = (hud::Glass::kEdge + hud::Glass::kFrame + hud::Glass::kX) * S,
                         oy = (hud::Glass::kBottom - hud::Glass::kLeftH + hud::Glass::kFrame + hud::Glass::kY) * S;
            for (double x : {-140., -50., 50., 140.})
                for (double y : {-92., -35., 35., 92.}) {
                    const double up = nose + (x * d.m.r.z - y * d.m.u.z) / cosp / hud::Glass::kDegree;
                    if (std::fabs(up) < 1) continue;
                    const float u = float((ox + x * S) / 2560), w = float((oy + y * S) / 1440);
                    int seen = 0;  // 1 sky, -1 ground
                    for (const hud::Op& o : h.ops)
                        if (!o.text && u >= o.x && u < o.x + o.w && w >= o.y && w < o.y + o.h)
                            for (int b = 0; b < int(std::size(hud::Glass::kBands)); ++b)
                                if (o.rgba == hud::Glass::kBands[b]) seen = b < hud::Glass::kGround ? -1 : 1;
                    ++looked;
                    skies += up > 0;
                    if (seen != (up > 0 ? 1 : -1)) ++wrong;
                }
        }
        check(wrong == 0 && looked > 20000 && skies > 5000 && skies < looked - 5000,
              "horizon: sky above, ground below, wrong points", wrong);
        check(fine, "4000 random attitudes: every shape sane", double(most));
        check(most < 6000, "  most shapes in one picture", double(most));
    }
    std::printf("-- landing blind: this pilot sees only the cue, the horizon, the speed and the drift arrow\n");
    for (const Heli& e : kHelis)
        for (int start = 0; start < 3; ++start) {
            Pilot p;
            p.lever = false;
            p.tune = calm();
            p.tune.turbulence = 0.3;
            p.enter(e);
            Game g;
            g.dt = 1 / 45.;
            const V3 from[3] = {{0, -900, 80}, {-500, -400, 45}, {250, 300, 130}};
            g.pos = from[start];
            int kinds[hud::kAlerts] = {};
            g.vel = start == 2 ? V3{0, 0, 0} : V3{0, 30, 0};  // ahead, off to the side, behind and high
            guide::Spot sp;
            guide::Guide gd;
            guide::Judge jd;
            guide::Voice vo;
            double t = 0, talk = 0, worst = 0;
            std::string said;
            int clips = 0, alerts = 0;
            bool landed = false;
            g.ground = 0;
            while (t < 240 && !landed) {
                Sense s = g.sense();
                const double off = std::hypot(g.pos.x, g.pos.y);
                sp.follow(off > 12 || !sp.on, {0, 0, 0}, g.pos);  // the game drops the waypoint close by
                if (off < 400) {
                    const double z[5] = {0, 0, 0.1, 0, 0};
                    sp.ground(z, 5);
                }
                gd.update(sp, g.pos, g.pos.z, g.vel, g.m, g.pos.z, e.vne, true);
                hud::Data d;
                hud::Radar r;
                d.m = g.m;
                d.pos = g.pos;
                d.vel = g.vel;
                d.agl = g.pos.z;
                d.vne = e.vne;
                d.flying = p.active;
                d.vrs = p.model.out.vrs;
                const hud::Alert a = hud::alert(d, r);
                alerts += a != hud::Alert::None;
                ++kinds[int(a)];
                worst = std::max(worst, hud::braking(-g.vel.z, g.pos.z));
                const guide::Say sy = vo.tick(g.dt, a, d.agl, g.vel.z, s.inAir, gd, sp, true, t < talk);
                if (sy.clip) {
                    talk = t + 0.6;
                    said += std::string(" ") + sy.clip;
                    ++clips;
                }
                // the pilot
                const V3 b = g.m.toBody(g.vel);
                const double nose = std::asin(clamp(g.m.f.z, -1, 1)) / kDeg,
                             bank = std::atan2(-g.m.r.z, g.m.u.z) / kDeg;
                double wantNose = 0, wantBank = 0;
                using C = guide::Cue;
                const C c = gd.cue;
                s.down = s.up = 0;
                const double pace = std::min(4.0, 0.7 + 0.22 * (std::fabs(gd.fwd) + std::fabs(gd.right)));
                double vf = std::min(gd.wantSpeed, 40.0), vr = 0;
                if (gd.over) {
                    vf = c == C::Forward ? pace : c == C::Back ? -pace : 0;
                    vr = c == C::Right ? pace : c == C::Left ? -pace : 0;
                } else if (c == C::Turn) {
                    s.yaw = clamp(-gd.turn / 25, -0.6, 0.6);
                    if (std::fabs(gd.turn) > 40) vf = std::min(vf, 15.0);
                }
                if (c == C::Descend || c == C::Land || c == C::Ease) s.down = c == C::Ease ? 0.6 : 1;
                if (c == C::Climb) s.up = 1;
                wantNose = clamp((b.y - vf) * 2.2, gd.over ? -8 : -12, gd.over ? 10 : 18);
                wantBank = clamp((vr - b.x) * 2.5, -10, 10);
                s.pitch = clamp((wantNose - nose - 0.3 * p.model.rates.x / kDeg) / 12, -1, 1);
                s.roll = clamp((wantBank - bank - 0.3 * p.model.rates.y / kDeg) / 12, -1, 1);
                g.step(p.tick(s));
                t += g.dt;
                landed = jd.tick(g.dt, g.pos.z < 0.05, g.pos.z, g.vel, off);
            }
            std::snprintf(b, sizeof b, "%s from %s: metres off the spot", e.name,
                          start == 0   ? "900 m out"
                          : start == 1 ? "the side"
                                       : "above");
            check(landed && jd.last.off < 6, b, landed ? jd.last.off : 999);
            std::snprintf(b, sizeof b, "  %.0f s, %.1f m/s down, drift %.1f, %d clips, %s: points", t, jd.last.sink,
                          jd.last.drift, clips, jd.last.word);
            check(jd.last.sink < 2.6 && jd.last.drift < 2.2 && jd.last.points >= 60, b, jd.last.points);
            check(worst < 8 && clips < t / 1.5, "  no false PULL UP, not chatty (clips a second)", clips / t);
            check(alerts == 0, "  no warnings at all on the way, frames", alerts);
            if (alerts)
                std::printf("      vortex %d sink %d obstacle %d bank %d speed %d\n", kinds[int(hud::Alert::Vortex)],
                            kinds[int(hud::Alert::Sink)], kinds[int(hud::Alert::Obstacle)],
                            kinds[int(hud::Alert::Bank)], kinds[int(hud::Alert::Overspeed)]);
            if (&e == &kHelis[2]) std::printf("      says:%s\n", said.c_str());
        }
    std::printf("-- half an S (a gamepad trigger) also gets down\n");
    for (const Heli& e : kHelis)
        for (double part : {0.3, 0.6})
            for (bool stood : {true, false}) {
                Pilot p;
                p.lever = false;
                p.tune = calm();
                p.enter(e);
                Game g;
                g.dt = 1 / 30.;
                double t = 0, touch = 0;
                if (stood) {
                    g.pos.z = 0;
                    for (int i = 0; i < 60; ++i) g.step(p.tick(g.sense()));
                    for (; t < 20 && g.pos.z < 15; t += g.dt) {
                        Sense s = g.sense();
                        s.up = 1;
                        if (!p.active) g.vel.z = 2;
                        g.step(p.tick(s));
                    }
                } else
                    g.pos.z = 15;
                for (t = 0; t < 90 && g.pos.z > 0; t += g.dt) {
                    Sense s = g.sense();
                    s.down = part;
                    touch = -g.vel.z;
                    g.step(p.tick(s));
                }
                if (t > 60 || touch > 2.2 || &e == &kHelis[2]) {
                    std::snprintf(b, sizeof b, "%s: %.0f %% S from 15 m%s, touchdown %.1f m/s, s", e.name, part * 100,
                                  stood ? "" : " (never stood)", touch);
                    check(t < 60 && touch < 2.2, b, t);
                }
            }
    std::printf("-- voice, landing score, remembered spot, rotor on the ground\n");
    {
        const auto listen = [&](auto height, double T, bool parked = false) {
            guide::Voice v;
            guide::Guide g0;
            guide::Spot s0;
            std::string out;
            double talk = 0;
            for (double t = 0; t < T; t += 1 / 30.) {
                const double h0 = height(t), rate = (height(t + 0.01) - h0) / 0.01,
                             vz = std::fabs(rate) > 100 ? 0 : rate;
                hud::Data d;
                hud::Radar r;
                d.agl = h0;
                d.vel = {0, 0, vz};
                d.flying = !parked;
                d.standing = parked;
                const guide::Say s = v.tick(1 / 30., hud::alert(d, r), h0, vz, !parked, g0, s0, true, t < talk);
                if (s.clip && (t >= talk || s.rank > 1)) {
                    talk = t + 0.45;
                    out += std::string(out.empty() ? "" : " ") + s.clip;
                }
            }
            return out;
        };
        const auto same = [&](const std::string& got, const char* want, const char* what) {
            if (got != want) std::printf("      said: %s\n", got.c_str());
            check(got == want, what, double(got.size()));
        };
        same(listen([](double t) { return std::max(0.0, 80 - 2.0 * t); }, 42), "h50 h30 h20 h10 h5 h3 h2 h1",
             "steady descent: every height once");
        same(listen([](double t) { return 2.0 * t; }, 40), "", "climbing: says nothing");
        same(listen([](double t) { return 60 + (std::fmod(t, 4) < 2 ? 0.0 : -35.0); }, 20), "",
             "level over rooftops: says nothing");
        same(listen([](double) { return 0.0; }, 20, true), "", "parked: says nothing");
        const std::string fall = listen([](double t) { return std::max(0.0, 120 - 22 * t); }, 5.4);
        check(fall.find("pull_up") != std::string::npos, "falling at 22 m/s: says pull up", double(fall.size()));
        const auto land = [&](double sink, double drift, double off) {
            guide::Judge j;
            for (int i = 0; i < 400; ++i) j.tick(0.03, false, 12.6 - i * 0.03, {drift, 0, -sink}, off);
            int n = 0;
            for (int i = 0; i < 100; ++i) n += j.tick(0.03, true, 0, {i < 10 ? drift * (10 - i) / 10 : 0, 0, 0}, off);
            return n == 1 ? j.last.points : -1;
        };
        check(land(0.6, 0.2, 1) == 100, "soft landing on the spot, points", land(0.6, 0.2, 1));
        check(land(1.7, 0.4, -1) >= 75, "holding S down, points", land(1.7, 0.4, -1));
        check(land(5, 1, -1) < 20, "slamming it in at 5 m/s, points", land(5, 1, -1));
        check(land(0.6, 0.2, 14) == 65, "soft but 14 m off, points", land(0.6, 0.2, 14));
        guide::Judge j;
        int n = 0;
        for (int i = 0; i < 300; ++i) n += j.tick(0.03, true, 0, {}, -1);
        for (int i = 0; i < 40; ++i) n += j.tick(0.03, false, 1.5, {}, -1);
        for (int i = 0; i < 100; ++i) n += j.tick(0.03, true, 0, {}, -1);
        check(n == 0, "parked, or a short hop: no score", n);
        guide::Spot s;
        s.follow(true, {100, 100, 0}, {});
        s.follow(false, {}, {90, 95, 0});
        check(s.on && s.at.x == 100, "the game drops the waypoint on arrival: spot stays", s.at.x);
        s.finish();
        s.follow(true, {100, 100, 0}, {100, 100, 0});
        check(!s.on, "landed there: the same waypoint doesn't call back", 0);
        s.follow(true, {150, 100, 0}, {100, 100, 0});
        check(s.on, "  a new one does", 0);
        s.follow(false, {}, {500, 100, 0});
        check(!s.on, "  taken off the map while far away: gone", 0);
        guide::Spool r;
        r.enter(false);
        double t = 0;
        for (; t < 20 && r.rpm < 0.95; t += 0.03) r.tick(0.03, true, false, false, 0);
        check(t > 4 && t < 7.5, "cold start: rotor up to speed after, s", t);
        r.tick(0.03, true, true, true, 0.97);
        r.tick(0.03, true, false, false, 0);
        check(r.rpm > 0.96 && r.rpm < 1.001, "after landing the rotor keeps turning", r.rpm);
        for (t = 0; t < 60 && r.rpm > 0.05; t += 0.03) r.tick(0.03, false, false, false, 0);
        check(t > 5 && t < 30, "engine dead on the ground: runs down in, s", t);
    }
    std::printf("-- S on the ground and the engine\n");
    {
        EngineGuard e;
        float hp = 1000;
        e.tick(false, false, 0, 0, hp);
        auto d = e.tick(false, false, 0, 1, hp);
        check(d.block && d.heal < 0, "standing: the game doesn't see S", d.block);
        hp = 880;
        d = e.tick(false, false, 0, 1, hp);
        check(d.heal == 1000, "engine hurt all the same: health put back", d.heal);
        d = e.tick(false, false, 0, 1, 700);
        check(d.heal == 1000, "  and again, without creeping down", d.heal);
        d = e.tick(false, false, 0, 1, -200);
        check(d.heal == 1000, "  also from below zero", d.heal);
        e.reset();
        e.tick(false, false, 0, 0, 1000);
        d = e.tick(false, false, 0, 0, 700);
        check(d.heal < 0 && d.lost == 300, "shot at while standing, no S: damage counts", d.lost);
        d = e.tick(false, false, 0, 1, 700);
        check(d.heal < 0, "  S afterwards doesn't repair it", d.heal);
        d = e.tick(true, true, 20, 1, 700);
        check(!d.block, "flying: S works", d.block);
        d = e.tick(true, false, 1, 1, 500);
        check(!d.block && d.heal < 0, "touching down with S: still ours, hard landings count", d.lost);
        d = e.tick(false, true, 5, 1, 400);
        check(!d.block && d.heal < 0, "in the air on the game's physics: S works", d.block);
        e.reset();
        d = e.tick(false, false, 0, 1, 300);
        check(d.heal < 0, "another helicopter, already damaged: left as it is", d.heal);
    }
    trafficTests(check);
    {
        hud::Data d;
        hud::Radar r;
        d.flying = d.guided = true;
        d.cue = "DESCEND";
        d.avoid = 1;
        d.trafficText = "12 O'CLOCK";
        hud::Glass h;
        h.draw(d, r, 2560, 1440, 1, true);
        int up = 0, down = 0;
        for (const hud::Op& o : h.ops) {
            up += o.str.find("CLIMB") != std::string::npos;
            down += o.str.find("DESCEND") != std::string::npos;
        }
        check(up >= 1 && !down, "told to climb for traffic: the way to the spot doesn't say descend", down);
    }
    std::printf(bad ? "%d FAILED\n" : "all passed\n", bad);
    return bad != 0;
}
