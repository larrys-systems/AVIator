// Offline checks for what breaks: the flight model with Effects, rotor.h, and landings with each failure in all nine
// helicopters.
#include <cstdio>
#include <cstring>
#include <functional>
#include <string>
#include "flight/control.h"
#include "flight/helis.h"
#include "systems/rotor.h"
using namespace fl;

static int bad = 0, passed = 0;
static void check(bool ok, const std::string& what, double v) {
    std::printf("%s  %-74s %8.2f\n", ok ? "ok  " : "FAIL", what.c_str(), v);
    if (ok)
        ++passed;
    else
        ++bad;
}
static double tilt(const M3& m) {
    return std::acos(clamp(m.u.z, -1, 1)) / kDeg;
}
static double pitchOf(const M3& m) {
    return std::asin(clamp(m.f.z, -1, 1)) / kDeg;
}
static double bankOf(const M3& m) {
    return std::atan2(-m.r.z, m.u.z) / kDeg;
}
static Tuning calm() {
    Tuning t;
    t.turbulence = 0;
    return t;
}
struct Rnd {
    uint32_t r = 7;
    double operator()() {
        r = r * 1664525u + 1013904223u;
        return (r >> 8) / 16777216.0;
    }
};
static double drive0 = 1;  // what the gearbox let through last tick, for lasts()
constexpr double kFps[] = {22, 45, 120};

// The helicopter in the game: what the plugin wrote, moved on by one frame, plus the stock code's own ideas.
struct Sim {
    const Heli& h;
    Pilot p;
    M3 m;
    V3 pos{0, 0, 0}, vel, ang;
    double dt, t = 0;
    bool hit = false;
    Effects fx;
    bool engine = true, tailRotor = true, boom = true, rotor = true;
    rotor::Faults faults;
    sys::Active on;
    sys::Status part;  // with useFaults, fx comes from there
    bool useFaults = false;

    Sim(const Heli& e, double fps, Tuning tune = calm()) : h(e), dt(1 / fps) {
        p.tune = tune;
        p.lever = false;
        p.enter(e);
        Sense s;
        s.height = 1.2;
        s.dt = dt;
        for (int i = 0; i < 10; ++i) p.tick(s);
    }
    void at(double z, double v) {
        pos = {0, 0, z};
        vel = m.f * v;
        ang = {};
        p.release();
    }
    V3 body() const { return m.toBody(vel); }
    double yawRate() const { return p.model.rates.z / kDeg; }
    void step(double pitch, double roll, double yaw, double up, double down) {
        if (useFaults) {
            const auto o = faults.tick(dt, on, p.model.out, p.model.out.airspeed, !p.active);
            fx = o.fx;
            part = o.part;
            rotor = o.rotor;
        }
        Sense s;
        s.fx = fx;
        s.m = m;
        s.vel = vel;
        s.height = pos.z + 1.2;
        s.inAir = pos.z > 0.02;
        s.collided = hit;
        s.dt = dt;
        s.pitch = clamp(pitch, -1, 1);
        s.roll = clamp(roll, -1, 1);
        s.yaw = clamp(yaw, -1, 1);
        s.up = up;
        s.down = down;
        s.engine = engine;
        s.tailRotor = tailRotor;
        s.boom = boom;
        s.rotor = rotor;
        const Command c = p.tick(s);
        if (c.active) {
            vel = c.vel;
            ang = c.ang;
        }
        vel = vel + V3{-vel.x * 0.3, -vel.y * 0.3, -vel.z * 1.5} * dt;
        ang = ang + (cross(m.u, {0, 0, 1}) * 3.0 - ang * 1.0) * dt;
        pos = pos + vel * dt;
        m.turn(ang * dt);
        hit = false;
        t += dt;
        if (pos.z < 0) {
            pos.z = 0;
            if (vel.z < 0) vel.z = 0;
            hit = true;
        }
    }
    // A pilot who flies attitudes (deg) and a climb rate (m/s). turnTo: heading to hold with the pedals, or none.
    V3 sum;
    void fly(double wantPitch, double wantBank, double wantVz, bool pedals = true, double k = 1) {
        const V3 r = p.model.rates * (1 / kDeg);
        const double lead = 0.35 + 0.35 * fx.heavy;
        const double ep = wantPitch - pitchOf(m) - lead * r.x, eb = wantBank - bankOf(m) - lead * r.y,
                     ev = wantVz - vel.z;
        sum = V3{clamp(sum.x + ep * dt * 0.02, -0.5, 0.5), clamp(sum.y + eb * dt * 0.02, -0.5, 0.5), 0};
        const double lift = clamp(ev * 1.2, -1, 1) * k;
        step(ep * 0.06 + sum.x, eb * 0.06 + sum.y,
             pedals ? clamp(std::asin(clamp(m.f.x, -1, 1)) * 2 - r.z * 0.01, -1, 1) : 0, std::max(lift, 0.0),
             std::max(-lift, 0.0));
    }
    // The same, with a speed along +y to fly (over the ground) and no drift to the side.
    void cruise(double speed, double vz, bool pedals = true) {
        const V3 f{m.f.x, m.f.y, 0}, r{m.f.y, -m.f.x, 0}, e = V3{0, speed, 0} - V3{vel.x, vel.y, 0};
        lean = lean + e * (0.12 * dt);
        lean = limit(lean, 6);
        fly(clamp(-(dot(e, f) * 2.0 + dot(lean, f)), -16, 16), clamp(dot(e, r) * 2.0 + dot(lean, r), -20, 20), vz,
            pedals);
    }
    V3 lean;
};
struct Touch {
    bool there = false;
    double down = 0, speed = 0, tilt = 0, turning = 0, slip = 0, t = 0, side = 0;
};
// Down from where it is: approach at speed v, touch at speed v1. pedals: whether they do anything.
static Touch land(Sim& s, double v, double v1, bool pedals = true, double sink = 4) {
    Touch r;
    const double t0 = s.t;
    while (s.t - t0 < 150 && s.pos.z > 0) {
        const double z = s.pos.z, k = clamp((z - 2) / 30, 0, 1);
        const V3 b = s.body();
        r.down = -s.vel.z;
        r.speed = std::hypot(s.vel.x, s.vel.y);
        r.tilt = tilt(s.m);
        r.turning = std::fabs(s.yawRate());
        r.slip = std::atan2(b.x, std::max(b.y, 1.0)) / kDeg;
        r.side = b.x;
        s.cruise(v1 + (v - v1) * k, z > 25 ? -sink : -std::min(sink, 0.8 + 0.13 * z), pedals);
    }
    r.t = s.t - t0;
    r.there = s.pos.z <= 0;
    return r;
}
// Without an engine to speak of: hold the speed for the glide, flare, level it, spend the rotor on the touch.
static Touch glide(Sim& s, double v) {
    Touch r;
    const double t0 = s.t;
    bool flare = false;
    while (s.t - t0 < 150 && s.pos.z > 0) {
        const double z = s.pos.z, sink = -s.vel.z, fast = s.body().y;
        const V3 b = s.body();
        r.down = sink;
        r.speed = std::hypot(s.vel.x, s.vel.y);
        r.tilt = tilt(s.m);
        r.turning = std::fabs(s.yawRate());
        r.slip = std::atan2(b.x, std::max(b.y, 1.0)) / kDeg;
        r.side = b.x;
        if (z < 5 + sink * (1.8 + 8 * s.h.lag)) flare = true;  // the heavier, the earlier
        // Nose up as far as it takes to bring the sink down with the height; near the ground level it and pull.
        const double p = !flare    ? clamp((fast - v) * 1.5, -12, 12)
                         : z > 2.5 ? clamp((sink - 0.8 - 0.28 * z) * 7, 0, fast > 6 ? 18 : 6)
                                   : 5;
        const bool pull = flare && z < 8 && sink > 0.8 + std::sqrt(10 * z);
        s.fly(p, clamp(-s.vel.x * 2, -15, 15), pull ? 9 : -99, true);
    }
    r.t = s.t - t0;
    r.there = s.pos.z <= 0;
    return r;
}
static std::string f(const char* fmt, double a = 0, double b = 0, double c = 0) {
    char x[160];
    std::snprintf(x, sizeof x, fmt, a, b, c);
    return x;
}

int main() {
    for (const Heli& h : kHelis)
        for (double fps : kFps) {
            std::printf("-- %s, %.0f fps\n", h.name, fps);
            // Holds an attitude in the bare model.
            const auto hold = [&](Controls c, double v, double T, double pitch = 0) {
                Model a;
                a.reset(h, {0, v, 0}, {});
                M3 m;
                m.turn({pitch * kDeg, 0, 0});
                for (double t = 0; t < T; t += 1 / fps) a.step(c, m, 300, calm(), 1 / fps);
                return a;
            };
            {
                Controls c;
                const Model n = hold(c, 0, 10);
                c.fx.load = 0.85;
                const Model l = hold(c, 0, 10);
                check(l.vel.z > n.vel.z + 1, "15% lighter: climbs on the lever that hovers, m/s", l.vel.z);
                c.fx = {};
                c.fx.lift = 0.8;
                const Model i = hold(c, 0, 10);
                check(i.vel.z < n.vel.z - 1, "a fifth of the lift gone: sinks on it, m/s", i.vel.z);
                c.fx = {};
                c.fx.drag = 1.5;
                const Model d = hold(c, 40, 6), d0 = hold({}, 40, 6);
                check(d.vel.y < d0.vel.y - 1, "half as much drag again: slower after 6 s, m/s", d.vel.y - d0.vel.y);
                c.fx = {};
                c.fx.drive = 0.4;
                c.collective = 0.6;
                const Model g = hold(c, 0, 6);
                check(g.out.rpm < 0.82 && g.vel.z < -5,
                      f("gearbox at 0.4, lever up: the rotor slows to %.2f and it sinks, m/s", g.out.rpm), g.vel.z);
                c.fx = {};
                c.fx.power = 0;
                c.collective = 0.12;
                const Model e = hold(c, 25, 10);
                check(e.out.rpm > 0.75 && e.vel.z < -5, "no power, lever down: autorotation keeps the rotor turning",
                      e.out.rpm);
            }
            {  // Short of power: hands off and W, level and hovering. It sinks, the rotor stays, the lever doesn't
                // swing.
                for (int up = 0; up < 2; ++up) {
                    Tuning dry = calm();
                    dry.vortexRing = 0;  // the lever is what counts here: a vortex ring would hide it
                    Sim s(h, fps, dry);
                    s.at(400, 0);
                    s.fx.power = 0.6;
                    double low = 1, lo = 1, hi = 0;
                    for (double t = 0; t < 20; t += s.dt) {
                        s.fly(0, 0, 0, true, 0);
                        low = std::min(low, s.p.model.out.rpm);
                        if (t > 12) {
                            lo = std::min(lo, s.p.collective);
                            hi = std::max(hi, s.p.collective);
                        }
                        if (up) {
                            s.step(0, 0, 0, 1, 0);
                            t += s.dt;
                        }
                    }
                    check(low > 0.85 && hi - lo < 0.06,
                          up ? "power 0.6, W: rotor speed stays up" : "power 0.6, hands off: rotor speed stays up",
                          low);
                    check(s.vel.z < -0.3 && s.vel.z > -20, "  it can't hover, m/s", s.vel.z);
                }
                Sim s(h, fps);
                s.at(200, 0.45 * h.vne);
                s.fx.power = 0.6;
                for (double t = 0; t < 20; t += s.dt) s.cruise(0.4 * h.vne, 0);
                check(s.vel.z > -1, "power 0.6: still flies level with some speed, m/s", s.vel.z);
            }
            {  // Trembling: felt, no more than that at 0.5; hard at 1.
                double dev[2], rough[2];
                int n = 0;
                for (double k : {0.5, 1.0}) {
                    Sim s(h, fps);
                    s.at(200, 15);
                    s.fx.shake = k;
                    double worst = 0, sum = 0;
                    int c = 0;
                    for (double t = 0; t < 30; t += s.dt) {
                        s.fly(0, 0, 0);
                        worst = std::max(worst, tilt(s.m));
                        sum += len(s.p.model.rates) / kDeg;
                        ++c;
                    }
                    dev[n] = worst;
                    rough[n++] = sum / c;
                }
                check(dev[0] < 12 && rough[0] > 5, "shake 0.5: a pilot keeps it level, worst tilt deg", dev[0]);
                check(rough[1] > 1.6 * rough[0] && dev[1] < 30,
                      f("  shake 1: worst tilt %.0f, shakes at deg/s", dev[1]), rough[1]);
            }
            {  // No hydraulics: half the rate, and later.
                double rate[2], late[2];
                int n = 0;
                for (double k : {0.0, 1.0}) {
                    Sim s(h, fps);
                    s.at(200, 0);
                    s.fx.heavy = k;
                    for (int i = 0; i < fps; ++i) s.step(0, 0, 0, 0, 0);
                    double best = 0, half = 0, a[400] = {};
                    int c = 0;
                    for (double t = 0; t < 1.6; t += s.dt) {
                        s.step(0, 1, 0, 0, 0);
                        a[c++] = s.p.model.rates.y / kDeg;
                        best = std::max(best, a[c - 1]);
                    }
                    for (int i = 0; i < c; ++i)
                        if (a[i] > best / 2) {
                            half = i * s.dt;
                            break;
                        }
                    rate[n] = best;
                    late[n++] = half;
                }
                check(rate[1] / rate[0] > 0.35 && rate[1] / rate[0] < 0.62, "no hydraulics: roll rate against before",
                      rate[1] / rate[0]);
                check(late[1] > late[0] + 0.05, "  and it answers later by, s", late[1] - late[0]);
            }
            {  // Pedals stuck: more power turns it right, less turns it left, the pedals do nothing.
                double turn[3];
                int n = 0;
                for (double at : {0.5, 1.0, 1.35}) {
                    Sim s(h, fps);
                    s.at(300, 0);
                    s.fx.pedalsStuck = true;
                    s.fx.stuckAt = at;
                    for (double t = 0; t < 8; t += s.dt) s.fly(0, 0, 0, false);
                    turn[n++] = s.yawRate();
                }
                check(turn[0] < -15, "pedals stuck at half a hover: hovering it turns right, deg/s", turn[0]);
                check(std::fabs(turn[1]) < 6, "  stuck at a hover: hovers straight", turn[1]);
                check(turn[2] > 10, "  stuck with more: turns left", turn[2]);
                Sim s(h, fps);
                s.at(300, 0);
                s.fx.pedalsStuck = true;
                s.fx.stuckAt = 0.5;
                for (double t = 0; t < 8; t += s.dt) {
                    V3 r = s.p.model.rates * (1 / kDeg);
                    s.step(-pitchOf(s.m) * 0.06 - r.x * 0.02, -bankOf(s.m) * 0.06 - r.y * 0.02, 1, 0, 0);
                }
                check(std::fabs(s.yawRate() - turn[0]) < 3, "  standing on a pedal changes, deg/s",
                      s.yawRate() - turn[0]);
            }
            {  // When auto hover may be had.
                const auto can = [&](const Effects& e) {
                    Sim s(h, fps);
                    s.at(100, 0);
                    s.fx = e;
                    for (int i = 0; i < fps * 0.4; ++i) s.step(0, 0, 0, 0, 0);
                    s.p.hold(true);
                    return s.p.holding;
                };
                Effects e;
                bool good = can(e);
                e.load = 0.8;
                good &= can(e);
                e = {};
                e.shake = 0.5;
                good &= can(e);
                e = {};
                e.heavy = 0.6;
                good &= can(e);
                e = {};
                e.power = 0.95;
                good &= can(e);
                check(good, "auto hover: there when it can work", good);
                bool no = false;
                e = {};
                e.power = 0.6;
                no |= can(e);
                e = {};
                e.drive = 0.5;
                no |= can(e);
                e = {};
                e.heavy = 0.8;
                no |= can(e);
                e = {};
                e.pedalsStuck = true;
                e.stuckAt = 1;
                no |= can(e);
                check(!no, "  and not when it can't", no);
            }
            {  // The realistic lever: pulled to the top it costs lift and a little rotor, lowered again that comes
                // back.
                Sim s(h, fps);
                s.p.lever = true;
                s.at(600, 0.4 * h.vne);
                s.fx.power = 0.6;
                s.p.collective = 0.9;
                for (double t = 0; t < 6; t += s.dt) s.fly(0, 0, 0, true, 0);
                const double low = s.p.model.out.rpm;
                s.p.collective = 0.3;
                for (double t = 0; t < 5; t += s.dt) s.fly(0, 0, 0, true, 0);
                check(low < 0.99 && low > 0.85 && s.p.model.out.rpm > 0.97,
                      f("power 0.6, lever at the top: rotor at %.2f, lowered again", low), s.p.model.out.rpm);
            }
            {  // Nothing drives the rotor, on the ground: W is no way up, even if the game's own physics lifts it.
                Sim s(h, fps);
                s.fx.drive = 0.02;
                double top = 0;
                for (double t = 0; t < 15; t += s.dt) {
                    if (!s.p.active) s.vel.z = std::min(s.vel.z + 6 * s.dt, 3.0);
                    s.step(0, 0, 0, 1, 0);
                    top = std::max(top, s.pos.z);
                }
                check(top < 2, "gearbox gone, on the ground with W: hops no higher than, m", top);
            }
            for (int k = 0; k < 4; ++k) {  // auto hover with something broken that it can live with
                Sim s(h, fps);
                s.at(60, 0.3 * h.vne);
                if (k == 0) s.fx.heavy = 0.6;
                if (k == 1) s.fx.shake = 0.5;
                if (k == 2) s.fx.load = 0.8;
                if (k == 3) s.fx.power = 0.95;
                if (k) s.fx.wind = {6, 6, 0};
                for (int i = 0; i < fps * 0.4; ++i) s.step(0, 0, 0, 0, 0);
                s.p.hold(true);
                double drift = 0;
                V3 spot;
                bool got = false;
                for (double t = 0; t < 60; t += s.dt) {
                    s.step(0, 0, 0, 0, 0);
                    if (!got && t > 25) {
                        got = s.p.anchored();
                        spot = s.pos;
                    }
                    if (got) drift = std::max(drift, len(s.pos - spot));
                }
                constexpr const char* name[] = {"heavy stick 0.6", "shake 0.5 and wind", "a fifth lighter, wind",
                                                "power 0.95, wind"};
                check(got && drift < (k == 1 ? 9 : 6), std::string("auto hover, ") + name[k] + ": drifts, m",
                      got ? drift : 999);
            }
            for (double w : {8., 15.})
                for (double from : {0., 90., 180., 225.}) {  // auto hover holds its spot in the wind
                    Sim s(h, fps);
                    s.at(60, 0.4 * h.vne);
                    s.fx.wind = {w * std::sin(from * kDeg), w * std::cos(from * kDeg), 0};
                    for (int i = 0; i < fps * 0.4; ++i) s.step(0, 0, 0, 0, 0);
                    s.p.hold(true);
                    double got = -1, drift = 0, dz = 0, turn = 0;
                    V3 spot, face;
                    for (double t = 0; t < 60; t += s.dt) {
                        s.step(0, 0, 0, 0, 0);
                        if (got < 0 && s.p.anchored() && t > 18) {
                            got = t;
                            spot = s.pos;
                            face = s.m.f;
                        }
                        if (got >= 0) {
                            drift = std::max(drift, std::hypot(s.pos.x - spot.x, s.pos.y - spot.y));
                            dz = std::max(dz, std::fabs(s.pos.z - spot.z));
                            turn = std::max(turn, std::asin(clamp(len(cross(face, s.m.f)), 0, 1)) / kDeg);
                        }
                    }
                    check(got >= 0 && drift < 3 && dz < 1.5 && turn < 12,
                          f("auto hover in %.0f m/s of wind towards %.0f deg: drifts, m", w, from),
                          got < 0 ? 999 : drift);
                    for (double t = 0; t < 60 && s.p.active; t += s.dt) s.step(0, 0, 0, 0, 1);
                    check(!s.p.active && std::hypot(s.pos.x - spot.x, s.pos.y - spot.y) < 5,
                          "  S sets it down there, off by m", std::hypot(s.pos.x - spot.x, s.pos.y - spot.y));
                }
            {
                Sim s(h, fps);
                s.at(200, 0);
                s.fx.wind = {12, 0, 0};
                for (double t = 0; t < 12; t += s.dt) s.fly(0, 0, 0, false);
                check(s.m.f.x < -0.3, "crosswind, feet off the pedals: the nose turns into the wind", s.m.f.x);
                check(s.vel.x > 1.5, "  and it drifts with it, m/s", s.vel.x);
            }

            // ---- landings ----
            const auto down = [&](const char* what, const Touch& r, double most, double fast, double lean,
                                  double turning = 25) {
                check(
                    r.there && r.down < most && r.speed < fast && r.tilt < lean && r.turning < turning,
                    std::string(what) + f(": %.0f m/s, tilt %.0f, turning %.0f; m/s down", r.speed, r.tilt, r.turning),
                    r.down);
            };
            {
                Sim s(h, fps);
                s.at(120, 0.45 * h.vne);
                s.fx.power = 0.6;
                down("landing, power 0.6", land(s, 0.35 * h.vne, 7), 3.2, 14, 14);
            }
            {
                Sim s(h, fps);
                s.useFaults = true;
                s.at(120, 0.45 * h.vne);
                for (double t = 0; t < 5; t += s.dt) s.cruise(0.45 * h.vne, 0);
                s.on.level[sys::StuckPedals] = 1;
                const Touch r = land(s, 0.4 * h.vne, 0.28 * h.vne, false, 3);
                down("landing, pedals stuck in the cruise", r, 3, 0.4 * h.vne, 14);
                check(std::fabs(r.slip) < 20, f("  stuck at %.2f; sideways at the touch, deg", s.fx.stuckAt), r.slip);
            }
            {
                Sim s(h, fps);
                s.at(100, 0.45 * h.vne);
                s.fx.heavy = 1;
                down("landing, no hydraulics", land(s, 0.35 * h.vne, 7, true, 3), 3, 14, 14);
            }
            {
                Sim s(h, fps);
                s.useFaults = true;
                s.at(100, 18);
                s.on.level[sys::BladeDamage] = 1;
                down("landing, damaged blade", land(s, 18, 4), 3, 9, 14);
                check(s.rotor, "  the rotor holds when flown gently", s.part.blade);
            }
            {
                Sim s(h, fps);
                s.useFaults = true;
                s.at(350, 0.45 * h.vne);
                s.on.level[sys::Gearbox] = 1;
                double t = 0;
                while (t < 400 && s.fx.drive > 0.25) {
                    s.cruise(0.45 * h.vne, clamp((350 - s.pos.z) * 0.1, -2, 2));
                    t += s.dt;
                }
                down("landing, gearbox gone, on the air alone", glide(s, 0.42 * h.vne), 5.6, 21, 21, 30);
                check(t > 45, "  the gearbox lasted, s", t);
            }
            {
                Sim s(h, fps);
                s.at(350, 0.45 * h.vne);
                for (int i = 0; i < 40; ++i) s.cruise(0.45 * h.vne, 0);
                s.engine = false;
                down("landing, engine out (to compare)", glide(s, 0.42 * h.vne), 5.6, 21, 21, 30);
            }
            for (double from : {90., 180., 0.}) {
                Sim s(h, fps);
                s.at(100, 0.4 * h.vne);
                s.fx.wind = {12 * std::sin(from * kDeg), 12 * std::cos(from * kDeg), 0};
                down(f("landing in 12 m/s of wind towards %.0f", from).c_str(), land(s, 0.35 * h.vne, 3), 3, 9, 20);
            }
        }
    std::printf("-- rotor.h\n");
    for (double fps : kFps) {
        const double dt = 1 / fps;
        const auto run = [&](rotor::Faults& r, const sys::Active& a, double T, double torque, double speed,
                             double g = 1) {
            Readout o;
            o.torque = torque;
            o.thrustG = g;
            rotor::Faults::Out x;
            for (double t = 0; t < T; t += dt) x = r.tick(dt, a, o, speed, false);
            return x;
        };
        {
            rotor::Faults r;
            const auto x = run(r, {}, 1, 0.7, 30);
            const Effects e;
            check(x.fx.power == 1 && x.fx.drive == 1 && x.fx.lift == e.lift && x.fx.drag == 1 && x.fx.shake == 0 &&
                      x.fx.heavy == 0 && !x.fx.pedalsStuck && x.rotor && x.part.gearbox == 0,
                  f("%.0f fps: nothing broken, nothing done", fps), 0);
        }
        {
            sys::Active a;
            a.level[sys::BladeDamage] = 1;
            const auto at = [&](double v) {
                rotor::Faults r;
                return run(r, a, 1, 0.7, v).fx.shake;
            };
            check(at(10) < 0.3 && at(20) < 0.45 && at(42) > 0.85, "damaged blade: shake at 20 m/s", at(20));
            check(at(42) > 2 * at(20), "  at 42 m/s", at(42));
            rotor::Faults s;
            const auto x = run(s, a, 1800, 0.6, 25, 1.2);
            check(x.rotor && x.part.blade <= 1, "  half an hour at 25 m/s: the rotor stays on", x.rotor);
            rotor::Faults q;
            a.level[sys::BladeDamage] = 0.4;
            const double b0 = run(q, a, 1, 0.8, 47).part.blade;
            const auto y = run(q, a, 40, 0.8, 47);
            check(y.part.blade > b0 + 0.25 && y.rotor, "  40 s at 47 m/s: worse by", y.part.blade - b0);
            double t = 41;
            while (t < 900 && run(q, a, 1, 0.8, 50).rotor) ++t;
            check(t > 80 && t < 300, "  and it comes off when that goes on, after s", t);
        }
        {
            const auto lasts = [&](double torque, double level) {
                sys::Active a;
                a.level[sys::Gearbox] = level;
                rotor::Faults r;
                Readout o;
                double t = 0;
                for (; t < 2000; t += dt) {
                    o.torque = torque * (t > 0 ? drive0 : 1);
                    const auto x = r.tick(dt, a, o, 20, false);
                    drive0 = x.fx.drive;
                    if (x.fx.drive < 0.1) break;
                }
                drive0 = 1;
                return t;
            };
            const double n = lasts(0.7, 1), hard = lasts(1, 1), easy = lasts(0.4, 1), half = lasts(0.7, 0.5);
            check(n > 60 && n < 100, "gearbox: gone at the power of a hover after, s", n);
            check(hard < 0.7 * n, "  flat out", hard);
            check(easy > 1.8 * n, "  flown gently", easy);
            check(half > 1.7 * n, "  half as bad", half);
            sys::Active a;
            a.level[sys::Gearbox] = 1;
            rotor::Faults r;
            const auto x = run(r, a, 2, 0.7, 20);
            check(x.part.gearbox > 0 && x.part.gearbox < 0.15 && x.fx.drive == 1 && x.fx.shake < 0.15,
                  "  starts as a warning", x.part.gearbox);
        }
        {
            sys::Active a;
            a.level[sys::StuckPedals] = 1;
            rotor::Faults r;
            Readout o;
            o.tail = 0.62;
            auto x = r.tick(dt, a, o, 30, false);
            o.tail = 1.1;
            x = r.tick(dt, a, o, 30, false);
            check(x.fx.pedalsStuck && x.fx.stuckAt == 0.62 && x.part.pedalsStuck, "pedals: stuck where they were",
                  x.fx.stuckAt);
            rotor::Faults g;
            o.tail = 0.1;
            x = g.tick(dt, a, o, 0, true);
            check(x.fx.stuckAt == 1, "  on the ground: about a hover", x.fx.stuckAt);
        }
    }
    std::printf("-- the whole tail gone\n");
    for (const Heli& h : kHelis)
        for (double fps : kFps) {
            struct Lost {
                double over = 99, top = 0, spin = 0, land = 99, down = 0, lean = 0;
            };
            // what: 0 hands off, 1 W, 2 the stick held level by a very good pilot, 3 that and W, 4 that and S
            const auto lose = [&](double v, double z, int what, double T, Tuning tune = calm(), double vz = 0) {
                Sim s(h, fps, tune);
                s.at(z, v);
                while (s.t < 1.5) {
                    s.cruise(v, vz);
                    s.pos.z = z;
                }
                s.tailRotor = s.boom = false;
                Lost r;
                const double t0 = s.t;
                V3 sum;
                while (s.t - t0 < T && s.pos.z > 0) {
                    V3 x;
                    if (what >= 2) {
                        x = s.m.toBody(cross(s.m.u, {0, 0, 1}));
                        sum = limit(sum + x * (3 * s.dt), 1);
                        x = V3{x.x * 4 + sum.x - s.p.model.rates.x, x.y * 4 + sum.y - s.p.model.rates.y, 0};
                    }
                    r.down = -s.vel.z;
                    r.lean = tilt(s.m);
                    s.step(x.x, x.y, 0, what == 1 || what == 3, what == 4);
                    if (r.over > 90) {
                        r.spin = std::max(r.spin, std::fabs(s.yawRate()));
                        if (tilt(s.m) > 60) r.over = s.t - t0;
                    }
                    r.top = std::max(r.top, s.pos.z - z);
                }
                r.land = s.pos.z <= 0 ? s.t - t0 : 99;
                return r;
            };
            const Lost off = lose(0, 300, 0, 12), w = lose(0, 300, 1, 12), ace = lose(0, 300, 2, 20),
                       aceW = lose(0, 300, 3, 20);
            check(off.over > 2.8 && off.over < 5.2,
                  std::string(h.name) + f(" %.0f fps: hands off in a hover, on its side after, s", fps), off.over);
            check(off.spin > 140 && off.spin < 205, "  spinning at, deg/s", off.spin);
            check(w.over > 2.5 && w.over < 5.2, f("  W held: the same (%.0f m gained), s", w.top), w.over);
            check(ace.over < 12, "  a very good pilot loses it too, s", ace.over);
            check(aceW.over < 9, f("  also with W (%.0f m gained), s", aceW.top), aceW.over);
            const Lost crash = lose(0, 3, 1, 40);
            check(crash.land < 40 && crash.down > 8, "  W from 3 m, as the user did: comes down again, m/s",
                  crash.down);
            double slow = 0, slowW = 0;
            for (double v : {0.2, 0.4, 0.6, 0.8}) {
                slow = std::max(slow, lose(v * h.vne, 300, 0, 12).over);
                slowW = std::max(slowW, lose(v * h.vne, 300, 1, 12).over);
            }
            check(slow < 5 && slowW < 5, "  at any speed: at the latest after, s", std::max(slow, slowW));
            double worst = 0;
            for (double wt : {0., 2.})
                for (double as : {0., 0.8})
                    for (double lv : {0., 1.})
                        for (int k : {0, 1}) {
                            Tuning t;
                            t.weight = wt;
                            t.assist = as;
                            t.level = lv;
                            worst = std::max(worst, lose(0, 300, k, 25, t).over);
                        }
            check(worst < 5.5, "  any settings, also with self-levelling, s", worst);
            double hard = 0, lean = 0;
            for (double z : {2., 3., 5.}) {
                const Lost l = lose(0, z, 4, 12);
                hard = std::max(hard, l.land > 11 ? 99 : l.down);
                lean = std::max(lean, l.lean);
            }
            check(hard < 3 && lean < 15, f("  from 2, 3 and 5 m a very good pilot plops it down, tilt %.0f, m/s", lean),
                  hard);
        }
    std::printf(bad ? "%d FAILED, %d ok\n" : "all passed\n", bad, passed);
    return bad != 0;
}
