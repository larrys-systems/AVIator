// Flies encounters against traffic.h: the pilot reacts late and only to "climb" and "descend".
#pragma once
#include <functional>
#include <random>
#include "advisors/traffic.h"

inline void trafficTests(void (*check)(bool, const char*, double)) {
    using namespace traffic;
    using fl::V3;
    struct Result {
        double miss = 1e9;
        int red = 0, amber = 0, reversals = 0;
        std::string said;
        double minAgl = 1e9;
    };
    struct Other {
        V3 pos, vel;
        double size = 8;
        std::function<void(Other&, double, V3)> fly;
    };
    const auto run = [&](Own o, std::vector<Other> others, double T, bool obey, bool jitter = false, double turn = 0) {
        Tcas t;
        Result r;
        std::mt19937 rng(7);
        std::uniform_real_distribution<double> u(0.6, 1.8);
        double react = 0;
        int follow = 0, last = 0;
        const double ground = o.pos.z - o.agl;
        for (double s = 0; s < T;) {
            const double dt = jitter ? u(rng) / 40 : 1 / 40.;
            s += dt;
            std::vector<Seen> now;
            int id = 1;
            for (Other& e : others) {
                if (e.fly) e.fly(e, dt, o.pos);
                e.pos = e.pos + e.vel * dt;
                now.push_back({id++, e.pos, e.size});
                r.miss = std::min(r.miss, fl::len(e.pos - o.pos) - e.size);
            }
            t.see(now, dt);
            const Say y = t.tick(o, dt);
            if (!y.clip.empty()) {
                r.said += (r.said.empty() ? "" : " ") + y.clip;
                if (y.clip.find("tfc") == 0) ++r.amber;
            }
            if (t.sense && t.sense != last) {
                ++r.red;
                if (last) ++r.reversals;
            }
            last = t.sense;
            react = t.sense != follow ? react + dt : 0;
            if (react > 1.5) follow = t.sense, react = 0;  // a second and a half to react
            const double want = obey ? follow * kRate : 0;
            o.vel.z += fl::clamp(want - o.vel.z, -4 * dt, 4 * dt);
            if (turn) {
                const double c = std::cos(turn * dt), n = std::sin(turn * dt);
                o.vel = {o.vel.x * c + o.vel.y * n, o.vel.y * c - o.vel.x * n, o.vel.z};
                o.heading += turn * dt;
            }
            o.pos = o.pos + o.vel * dt;
            o.agl = o.pos.z - ground;
            r.minAgl = std::min(r.minAgl, o.agl);
        }
        return r;
    };
    const auto own = [](double z, double v, double agl) {
        Own o;
        o.pos = {0, 0, z};
        o.vel = {0, v, 0};
        o.agl = agl;
        o.airborne = true;
        return o;
    };
    std::printf("-- traffic avoidance\n");
    char b[160];
    Result r = run(own(200, 45, 200), {{{0, 3000, 200}, {0, -60, 0}, 8, {}}}, 50, true);
    check(r.red == 1 && r.miss > 30, "head-on helicopter, same height: passes with, m", r.miss);
    std::printf("      says: %s\n", r.said.c_str());
    check(run(own(200, 45, 200), {{{0, 3000, 200}, {0, -60, 0}, 8, {}}}, 50, false).miss < 1,
          "  without the advice: a hit, m", 0);
    r = run(own(200, 45, 200), {{{3000, 1500, 200}, {-90, 0, 0}, 25, {}}}, 50, true);
    check(r.red == 1 && r.miss > 15, "jet crossing from the right, m", r.miss);
    std::printf("      says: %s\n", r.said.c_str());
    r = run(own(60, 45, 60), {{{0, 3000, 60}, {0, -60, 0}, 8, {}}}, 50, true);
    check(r.minAgl > 55 && r.miss > 30, "low down it never sends you into the ground, lowest m", r.minAgl);
    r = run(own(200, 40, 200), {{{0, 2500, 320}, {0, -60, 0}, 8, {}}}, 50, true);
    check(r.red == 0 && r.amber == 0, "one passing 120 m above: quiet", r.amber);
    r = run(own(200, 40, 200), {{{400, 2500, 200}, {0, -60, 0}, 8, {}}}, 50, true);
    check(r.red == 0 && r.amber == 0, "one passing 400 m to the side: quiet", r.amber);
    r = run(own(200, 40, 200), {{{60, -40, 205}, {0, 40, 0}, 8, {}}}, 60, true);
    check(r.red == 0 && r.amber == 0, "one flying along 60 m beside you: quiet", r.amber);
    r = run(own(200, 40, 200), {{{0, 1200, 200}, {0, 0, 0}, 8, {}}}, 40, false);
    check(r.red == 0 && r.amber == 0, "a parked one: quiet", r.amber);
    {
        Own o = own(0, 0, 0);
        o.airborne = false;
        r = run(o, {{{0, 2000, 10}, {0, -60, 0}, 8, {}}}, 50, false);
        check(r.said.empty(), "you on the ground: quiet", double(r.said.size()));
    }
    // A police helicopter that circles you: told about, not nagged about.
    r = run(own(150, 0, 150),
            {{{300, 0, 180},
              {0, 25, 0},
              8,
              [](Other& e, double, V3 me) {
                  const V3 d = e.pos - me;
                  const double l = std::hypot(d.x, d.y);
                  e.vel = V3{-d.y, d.x, 0} * (25 / l) + V3{d.x, d.y, 0} * ((140 - l) * 0.3 / l);
              }}},
            120, true);
    check(r.red <= 1 && r.amber <= 3, "police helicopter circling at 140 m for 2 min: calls", r.red + r.amber);
    std::printf("      says: %s\n", r.said.c_str());
    r = run(own(200, 40, 200), {{{900, 600, 260}, {-20, 5, 0}, 8, {}}, {{-1200, 900, 140}, {25, -10, 0}, 10, {}}}, 90,
            true, true, 0.35);
    check(r.red == 0, "you turning hard with two others about: no false climb or descend", r.red);
    // Told to descend, but you climb over it instead (seen in the game): no more "descend" once you are above
    // it.
    for (int dir : {1, -1}) {
        Tcas t;
        Own o = own(300, 20, 300);
        V3 at{0, 330, 300 + dir * 13.0};
        double wrong = 0, told = 0, after = 0;
        std::string said;
        for (double s = 0; s < 16; s += 1 / 40.) {
            at.y -= 5 / 40.;
            o.pos = o.pos + o.vel * (1 / 40.);
            if (at.y - o.pos.y < 150) o.vel.z = dir * 9.0;
            o.agl = o.pos.z;
            t.see({{1, at, 8}}, 1 / 40.);
            const Say y = t.tick(o, 1 / 40.);
            const double over = (o.pos.z - at.z) * dir;
            if (!y.clip.empty()) said += y.clip + " ";
            if (t.sense == -dir && over < 0) ++told;
            if (over > 6 && t.sense == -dir) ++wrong;
            if (over > 6 && y.clip.find(dir > 0 ? "descend" : "climb") != std::string::npos) ++after;
        }
        check(told > 0 && !wrong && !after,
              dir > 0 ? "told to descend, you went over it: no more descend"
                      : "told to climb, you went under it: no more climb",
              wrong);
        std::printf("      says: %s\n", said.c_str());
    }
    // Seen in the game: told to descend, then a tower came under us. The other one is above and coming down:
    // never "climb" into it.
    {
        Tcas t;
        Own o = own(300, 12, 120);
        V3 at{190, 200, 362};
        int up = 0, level = 0;
        std::string said;
        for (double s = 0; s < 14; s += 1 / 40.) {
            const V3 flat{o.pos.x - at.x, o.pos.y - at.y, 0};
            const double l = fl::len(flat);
            at = at + flat * (std::min(50., l) / std::max(l, 1.) / 40) + V3{0, 0, at.z > 324 ? -7 / 40. : 0};
            o.pos = o.pos + o.vel * (1 / 40.);
            o.agl = s > 1.6 && s < 7 ? 17 : 120;
            t.see({{1, at, 6}}, 1 / 40.);
            const Say y = t.tick(o, 1 / 40.);
            if (!y.clip.empty()) said += y.clip + " ";
            up += t.sense > 0;
            level += y.clip == "tcas_level";
        }
        check(!up && level == 1, "over a roof with one above you: level off, no climb into it", up);
        std::printf("      says: %s\n", said.c_str());
    }
    // Seen in the game: lifting off beside a helicopter that has just landed.
    {
        Tcas t;
        Own o = own(100, 0, 0);
        std::string said;
        for (double s = 0; s < 25; s += 1 / 40.) {
            const double z = s < 5 ? 0 : std::min(12.7, (s - 5) * 4);
            o.pos.z = 100 + z;
            o.agl = z;
            o.airborne = z > 3;
            t.see({{1, {-17, s < 2 ? -20 + 10 * s : 0, 100}, 6}}, 1 / 40.);
            const Say y = t.tick(o, 1 / 40.);
            if (y.clip.find("tcas") == 0) said += y.clip + " ";
        }
        check(said.empty(), "lifting off beside a standing helicopter: no climb or descend", double(said.size()));
    }
    // Any direction, any speed, meeting within 25 m if nobody does anything; uneven frames.
    std::mt19937 g(5);
    std::uniform_real_distribution<double> u(-1, 1);
    const int n = 3000;
    int hitNo = 0, hit = 0, close = 0, turned = 0, low = 0;
    std::vector<double> miss;
    for (int i = 0; i < n; ++i) {
        const double T = 26, agl = 150 + 120 * u(g), z = agl + 50;
        Own o = own(z, 38 + 32 * u(g), agl);
        o.vel.z = 3 * u(g);
        const double q = 3.14159 * u(g), v = 45 + 40 * u(g);
        Other e;
        e.size = i % 5 ? 8 : 25;
        e.vel = {v * std::sin(q), v * std::cos(q), 2.5 * u(g)};
        if (fl::len(e.vel - o.vel) < 12) continue;
        e.pos = V3{25 * u(g), 25 * u(g), z + 12 * u(g)} + V3{0, o.vel.y * T, 0} - e.vel * T;
        e.pos.z += 0;
        o.vel.z = 0;
        const Result no = run(o, {e}, T + 14, false, true), yes = run(o, {e}, T + 14, true, true);
        hitNo += no.miss < 5;
        hit += yes.miss < 5;
        close += yes.miss < 15;
        turned += yes.reversals;
        low += yes.minAgl < 25;
        miss.push_back(yes.miss);
    }
    std::sort(miss.begin(), miss.end());
    const double m = double(miss.size());
    std::snprintf(b, sizeof b, "%d random near misses: collisions without advice %d, with it", int(m), hitNo);
    check(hitNo > m * 0.15 && hit < hitNo * 0.03, b, hit);
    check(close < m * 0.08, "  closer than 15 m, %", 100 * close / m);
    check(miss[size_t(m / 2)] > 25, "  usual distance, m", miss[size_t(m / 2)]);
    check(turned < m * 0.08, "  changed its mind, %", 100 * turned / m);
    check(low == 0, "  ended up below 25 m", low);
    // The same, but the others bank and climb on the way: the forecast is never quite right.
    hitNo = hit = low = 0;
    int meets = 0;
    for (int i = 0; i < 1500; ++i) {
        const double T = 26, agl = 170 + 100 * u(g), z = agl + 50, w = 0.1 * u(g), q = 3.14159 * u(g),
                     v = 45 + 30 * u(g), climb = 2 * u(g);
        Own o = own(z, 38 + 30 * u(g), agl);
        Other e;
        e.size = 8;
        e.pos = V3{15 * u(g), 15 * u(g) + o.vel.y * T, z + 8 * u(g)};
        double a = q;
        const double h = 0.01;
        for (double t = 0; t < T; t += h) {  // back along its curve
            e.pos = e.pos - V3{std::sin(a), std::cos(a), 0} * (v * h) - V3{0, 0, climb * h};
            a -= w * h;
        }
        if (e.pos.z < 60) continue;
        auto turn = [w, v, climb, a](Other& x, double dt, V3) mutable {
            a += w * dt;
            x.vel = V3{std::sin(a), std::cos(a), 0} * v + V3{0, 0, climb};
        };
        e.vel = V3{std::sin(a), std::cos(a), 0} * v + V3{0, 0, climb};
        e.fly = turn;
        ++meets;
        const Result no = run(o, {e}, T + 14, false, true), yes = run(o, {e}, T + 14, true, true);
        hitNo += no.miss < 5;
        hit += yes.miss < 5;
        low += yes.minAgl < 25;
    }
    std::snprintf(b, sizeof b, "%d near misses with others that turn: collisions without advice %d, with it", meets,
                  hitNo);
    check(hitNo > meets * 0.3 && hit < hitNo * 0.05, b, hit);
    check(low == 0, "  ended up below 25 m", low);
}
