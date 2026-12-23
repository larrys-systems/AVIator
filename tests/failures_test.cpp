// Offline checks for the whole chain as the plugin runs it: menu -> director -> engine, rotor, weather -> flight model
// -> warnings and voice.
#include <cstdio>
#include <set>
#include <string>
#include "systems/failures.h"
#include "advisors/guide.h"
#include "flight/helis.h"
#include "display/hud.h"
using namespace fl;

static int bad = 0;
static void check(bool ok, const std::string& what, double v) {
    std::printf("%s  %-80s %8.2f\n", ok ? "ok  " : "FAIL", what.c_str(), v);
    if (!ok) ++bad;
}

struct Game {
    const Heli& h;
    Pilot p;
    Failures f;
    hud::Radar radar;
    hud::Warner warner;
    guide::Voice voice;
    guide::Guide guide;
    guide::Spot spot;
    M3 m;
    V3 pos{0, 0, 0}, vel, ang;
    double dt, t = 0, worst = 0;
    int picked = 0;
    bool finite = true;
    int passengers = 0;
    double gameWind = 3, rain = 0, tank = -1, gameBurn = 0;  // tank: the game's own, -1 none; gameBurn: a second

    std::set<int> alerts;
    std::set<std::string> said;
    int spoken = 0;
    hud::Data d;
    Sense s;
    Game(const Heli& e, double fps, uint64_t seed = 5) : h(e), f(seed), dt(1 / fps) {
        p.lever = false;
        p.enter(e);
        f.enter(e);
        f.weather.birds = false;
        for (int i = 0; i < 20; ++i) step(0, 0, 0, 0, 0);
    }
    void at(double z, double v) {
        pos = {0, 0, z};
        m = {};
        vel = {0, v, 0};
        ang = {};
        p.release();
    }
    void step(double pitch, double roll, double yaw, double up, double down) {
        s = {};
        s.dt = dt;
        s.m = m;
        s.vel = vel;
        s.height = pos.z + 1.2;
        s.inAir = pos.z > 0.02;
        s.pitch = clamp(pitch, -1, 1);
        s.roll = clamp(roll, -1, 1);
        s.yaw = clamp(yaw, -1, 1);
        s.up = up;
        s.down = down;
        s.engineHealth = 1;
        Failures::In in;
        in.pos = pos;
        in.agl = pos.z;
        in.flying = p.active;
        in.picked = picked;
        in.gameWind = gameWind;
        in.rain = rain;
        in.tank = tank;
        in.passengers = passengers;
        in.burning = f.wantsFire;
        f.tick(s, in, p.model.out, radar);
        if (tank >= 0) {
            if (f.fill >= 0) tank = f.fill;
            if (s.engine) tank = std::max(0.0, tank - gameBurn * dt);
        }
        if (f.engineStopped && !p.active && !s.inAir) s.up = 0;
        const Command c = p.tick(s);
        if (c.active) {
            vel = c.vel;
            ang = c.ang;
        } else if (s.up > 0.5 && s.engine)
            vel.z = 3;
        finite = finite && fl::finite(vel) && fl::finite(ang) && fl::finite(s.fx.wind) &&
                 std::isfinite(s.fx.power * s.fx.drag * s.fx.load);
        pos = pos + vel * dt;
        m.turn(ang * dt);
        t += dt;
        if (pos.z < 0) {
            pos.z = 0;
            if (vel.z < 0) vel = {};
            ang = {};
            const V3 n{m.f.x, m.f.y, 0};
            m = {};
            if (len(n) > 0.1) {
                m.f = n * (1 / len(n));
                m.r = {m.f.y, -m.f.x, 0};
            }
        }
        worst = std::max(worst, std::acos(clamp(m.u.z, -1, 1)) / kDeg);
        d = {};
        d.sys = f.status;
        d.m = m;
        d.pos = pos;
        d.vel = vel;
        d.vne = h.vne;
        d.time = t;
        d.agl = pos.z;
        d.flying = p.active;
        d.standing = !p.active && !s.inAir;
        d.engine = s.engine;
        d.tail = s.tailRotor;
        d.boom = s.boom;
        d.torque = p.model.out.torque;
        d.rpm = p.active ? p.model.out.rpm : 1;
        d.vrs = p.model.out.vrs;
        const hud::Alert a = warner.tick(dt, d, radar);
        alerts.insert(int(a));
        const guide::Say y = voice.tick(dt, a, d.agl, vel.z, p.active, guide, spot, false, false, warner.anew);
        if (y.clip) {
            said.insert(y.clip);
            ++spoken;
        }
    }
    void fly(double wantSpeed, double wantVz) {  // a plain autopilot: speed along the nose, level wings, climb rate
        const V3 b = m.toBody(vel), r = p.model.rates * (1 / kDeg);
        const double pitch = std::asin(clamp(m.f.z, -1, 1)) / kDeg, bank = std::atan2(-m.r.z, m.u.z) / kDeg,
                     up = clamp((wantVz - vel.z) * 0.8, -1, 1);
        const double want = clamp((b.y - wantSpeed) * 1.5, -14, 14), side = clamp(-b.x * 1.5, -12, 12);
        step((want - pitch - 0.35 * r.x) * 0.06, (side - bank - 0.35 * r.y) * 0.06, 0, std::max(up, 0.0),
             std::max(-up, 0.0));
    }
};

int main() {
    // Every failure in every helicopter: it arrives, it is shown and said, nothing explodes, and picking "off" ends all
    // of it.
    const hud::Alert shows[sys::kFaults] = {hud::Alert::None,       hud::Alert::TailRotor,   hud::Alert::TailRotor,
                                            hud::Alert::LowRotor,   hud::Alert::Pedals,      hud::Alert::EngineOut,
                                            hud::Alert::LowPower,   hud::Alert::EngineHot,   hud::Alert::FuelLeak,
                                            hud::Alert::EngineFire, hud::Alert::RotorDamage, hud::Alert::Hydraulics,
                                            hud::Alert::Gearbox,    hud::Alert::Ice,         hud::Alert::BirdStrike,
                                            hud::Alert::None,       hud::Alert::None};
    for (int fault = 1; fault < sys::kFaults; ++fault) {
        int shown = 0, spoke = 0, sound = 0, clean = 0, n = 0;
        for (const Heli& h : kHelis)
            for (const double fps : {22.0, 60.0}) {
                Game g(h, fps);
                g.at(600, 30);
                for (int i = 0; i < 3 * fps; ++i) g.fly(30, 0);
                g.alerts.clear();
                g.said.clear();
                g.picked = fault;
                const bool hot = fault == sys::Overheat;  // it needs work to get hot
                for (int i = 0; i < (hot ? 120 : 80) * fps; ++i) g.fly(hot ? 3 : 30, hot ? 2 : 1);
                ++n;
                shown += shows[fault] == hud::Alert::None || g.alerts.count(int(shows[fault]));
                spoke += shows[fault] == hud::Alert::None || !g.said.empty();
                sound += g.finite;
                if (fault == sys::Displays) shown += g.d.sys.displays < 0.95 ? -1 : 0;
                if (fault == sys::RadarOut) shown += !g.d.sys.radarOut ? -1 : 0;
                g.picked = 0;
                g.step(0, 0, 0, 0, 0);
                g.at(600, 30);
                for (int i = 0; i < 15 * fps; ++i) g.fly(30, 0);
                const Effects& x = g.s.fx;
                const sys::Status& y = g.d.sys;
                const bool ok = g.s.engine && g.s.tailRotor && g.s.boom && g.s.rotor && !x.pedalsStuck &&
                                x.heavy == 0 && x.drive == 1 && x.lift > 0.999 && x.drag < 1.001 && x.power > 0.999 &&
                                !y.fire && !y.leak && !y.radarOut && y.displays == 0 && g.p.model.out.rpm > 0.97;
                if (!ok)
                    std::printf(
                        "      not repaired: %s %.0f fps: engine %d power %.2f lift %.3f drag %.3f drive %.2f rpm %.2f "
                        "temp %.2f\n",
                        h.name, fps, g.s.engine, x.power, x.lift, x.drag, x.drive, g.p.model.out.rpm, y.temp);
                clean += ok;
            }
        const std::string name = sys::kFaultNames[fault];
        check(shown == n, name + ": shown", shown);
        check(spoke == n, name + ": said", spoke);
        check(sound == n, name + ": finite", sound);
        check(clean == n, name + ": repaired in the air", clean);
    }

    // Nothing wrong and a calm day: no warnings, no talking, for ten minutes of cruising and hovering.
    for (const Heli& h : kHelis) {
        Game g(h, 45);
        g.at(80, 0);
        g.alerts.clear();
        g.said.clear();
        g.spoken = 0;
        double most = 0, off = 0;
        for (int i = 0; i < 45 * 300; ++i) {
            const bool hover = i / 45 % 60 < 25;
            g.fly(hover ? 0 : 35, 0);
            if (hover && i / 45 % 60 > 15) {
                most = std::max(most, std::fabs(g.vel.z));
                off = std::max(off, g.d.sys.temp);
            }
        }
        g.alerts.erase(0);
        check(g.alerts.empty() && g.spoken == 0, std::string(h.name) + ": five calm minutes, warnings",
              double(g.alerts.size()));
        check(off < 0.9 && most < 1.5, std::string(h.name) + ": and it stays cool, temperature", off);
    }

    // Out of fuel for real: the warning comes first, then it glides, and standing on the ground fills it up again.
    {
        Game g(kHelis[6], 45);
        g.f.engine.burn = 30;
        g.at(300, 35);
        double low = 0, out = 0;
        while (g.t < 1500 && !out) {
            g.fly(35, 0);
            if (!low && g.alerts.count(int(hud::Alert::LowFuel))) low = g.t;
            if (g.d.sys.flameout) out = g.t;
        }
        check(low > 0 && out - low > 25, "fuel: seconds from the warning to the end of it", out - low);
        double hit = 0, z = g.pos.z;
        while (g.pos.z > 0 && g.t < 2500) {
            hit = -g.vel.z;
            g.fly(g.pos.z < 15 ? 12 : 30, g.pos.z < 12 ? -1 : -12);
        }
        check(z > 100 && hit < 14, "fuel: gliding down without it, sink at the ground", hit);
        for (int i = 0; i < 45 * 25; ++i) g.step(0, 0, 0, 0, 0);
        check(g.f.fuel() > 0.99 && g.s.engine, "fuel: full again on the ground", g.f.fuel());
        g.f.engine.fuel = false;
        g.step(0, 0, 0, 0, 0);
        g.step(0, 0, 0, 0, 0);
        check(g.d.sys.fuel < 0 && g.s.fx.load == 1, "fuel: switched off", g.d.sys.fuel);
    }

    // The game's own tank: the panel shows exactly that, the game's burn isn't added to ours, and what we change is
    // handed back.
    for (const double fps : {22.0, 60.0}) {
        Game g(kHelis[6], fps);
        g.tank = 0.05;
        g.gameBurn = 0.0012;
        g.f.engine.burn = 30;
        g.at(400, 30);
        double apart = 0, out = 0;
        int fills = 0;
        while (g.t < 90 && !out) {
            const double was = g.tank;
            g.fly(30, 0);
            apart = std::max(apart, std::fabs(g.d.sys.fuel - was));
            fills += g.f.fill >= 0;
            if (g.d.sys.flameout) out = g.t;
        }
        const std::string at = " (" + std::to_string(int(fps)) + " fps)";
        check(apart < 1e-6, "game tank: the panel shows the same" + at, apart);
        check(!fills, "game tank: left alone in flight" + at, fills);
        check(out > 38 && out < 46, "game tank: the engine stops when it is empty, s" + at, out);
        check(g.d.sys.fuel == 0 && !g.s.engine, "game tank: empty is empty" + at, g.d.sys.fuel);
        g.at(0, 0);
        g.vel = {};
        for (int i = 0; i < 25 * fps; ++i) g.step(0, 0, 0, 0, 0);
        check(g.tank > 0.96 && g.s.engine, "game tank: filled on the ground, and it runs" + at, g.tank);
        g.at(300, 30);
        g.gameBurn = 0.001;
        for (int i = 0; i < 40 * fps; ++i) g.fly(30, 0);
        check(std::fabs(g.d.sys.fuelMinutes - g.tank / 0.001 / 60) < 2,
              "game tank: minutes left follow what the game burns" + at, g.d.sys.fuelMinutes);
        const double before = g.tank;
        g.picked = sys::FuelLeak;
        for (int i = 0; i < 30 * fps; ++i) g.fly(30, 0);
        check(before - g.tank > 0.12 && std::fabs(g.d.sys.fuel - g.tank) < 1e-3,
              "game tank: a leak empties the real one" + at, before - g.tank);
        g.picked = 0;
        g.tank = 0.02;
        g.f.engine.fuel = false;
        for (int i = 0; i < 60 * fps; ++i) g.fly(30, 0);
        check(g.tank > 0.2 && g.s.engine && g.d.sys.fuel < 0, "game tank: fuel switched off, it never runs dry" + at,
              g.tank);
    }

    // People on board: each weighs the same, a full cabin still flies, and nobody getting in or out makes it jump.
    check(Cabin::count(4, 3) == 3 && Cabin::count(3, 3) == 3, "cabin: the pilot isn't a passenger", Cabin::count(4, 3));
    check(Cabin::count(-1, 5) == 0 && Cabin::count(9999, 5) == 0 && Cabin::count(0, 5) == 0 && Cabin::count(5, 0) == 0,
          "cabin: nonsense from the game counts as nobody", 0);
    constexpr int kCabin[] = {3, 10, 3, 3, 1, 7, 6, 8, 8};  // more than the game's seats rather than fewer
    static_assert(std::size(kCabin) == std::size(kHelis));
    for (size_t k = 0; k < std::size(kHelis); ++k) {
        const Heli& h = kHelis[k];
        const std::string who = std::string("cabin: ") + h.name + ", ";
        const auto aboard = [](Game& g, int people) {  // until they all count
            g.passengers = people;
            g.at(100, 0);
            for (int i = 0; i < 45 * 18; ++i) g.step(0, 0, 0, 0, 0);
        };
        const auto climb = [&](int people) {
            Game g(h, 45);
            aboard(g, people);
            for (int i = 0; i < 45 * 8; ++i) g.step(0, 0, 0, 1, 0);
            return g.vel.z;
        };
        const double alone = climb(0), one = climb(1), full = climb(kCabin[k]);
        check(full > 2 && full <= one && one < alone, who + "climbs with a full one, m/s", full);
        check(alone - one < 1.5 * (alone - full) / kCabin[k], who + "the first costs no more than their share",
              alone - one);

        Game g(h, 45);
        aboard(g, kCabin[k]);
        const double z0 = g.pos.z;
        check(g.s.fx.load > 1 + kCabin[k] * 90 / h.mass - 0.01, who + "full: load", g.s.fx.load);
        g.p.hold(true);
        for (int i = 0; i < 45 * 120; ++i) g.step(0, 0, 0, 0, 0);
        check(g.p.holding && std::fabs(g.pos.z - z0) < 1 && std::hypot(g.vel.x, g.vel.y) < 0.5,
              who + "full: auto hover for two minutes, height off by, m", g.pos.z - z0);
        check(g.alerts.size() == 1 && g.d.sys.powerLost == 0, who + "full: no warning, temperature", g.d.sys.temp);
        g.p.hold(false);
        double most = 0, was = g.vel.z;
        for (const int people : {0, kCabin[k]}) {
            g.passengers = people;
            const double z = g.pos.z;
            for (int i = 0; i < 45 * 18; ++i) {
                g.step(0, 0, 0, 0, 0);
                most = std::max(most, std::fabs(g.vel.z - was));
                was = g.vel.z;
            }
            check(std::fabs(g.pos.z - z) < 1.5, who + (people ? "all back in" : "all out") + " at once: height, m",
                  g.pos.z - z);
        }
        check(most < 0.1, who + "no jolt from it, m/s in a frame", most);
    }

    // Switched off, all of it does nothing at all; and with the physics off nothing is left over.
    {
        Game g(kHelis[2], 60);
        g.f.engine.fuel = g.f.engine.heat = false;
        g.f.weather = {0, false, false};
        g.rain = 1;
        g.at(100, 20);
        bool plain = true;
        for (int i = 0; i < 60 * 60; ++i) {
            g.fly(20, 0);
            const Effects& x = g.s.fx;
            plain = plain && x.power == 1 && x.drive == 1 && x.lift == 1 && x.drag == 1 && x.load == 1 &&
                    x.shake == 0 && len(x.wind) == 0;
        }
        check(plain, "everything off: the flying is untouched", plain);
        g.picked = sys::EngineFire;
        g.fly(20, 0);
        g.f.off();
        check(!g.f.status.fire && g.f.status.fuel < 0, "physics off: nothing shown", g.f.status.fuel);
    }

    // Often: over many flights every one of them is survivable long enough to be noticed, and it is repaired on the
    // ground.
    {
        Game g(kHelis[2], 30, 77);
        g.f.randomness = 3;
        int began = 0, fixed = 0;
        std::set<std::string> kinds;
        for (int flight = 0; flight < 40; ++flight) {
            g.at(250, 30);
            for (int i = 0; i < 30 * 300; ++i) {
                g.fly(30, 0.2);
                if (g.pos.z <= 0 || g.pos.z > 900) g.at(250, 30);
                while (const char* n = g.f.director.news()) {
                    if (std::string(n) == "Repaired")
                        ++fixed;
                    else {
                        ++began;
                        kinds.insert(n);
                    }
                }
            }
            g.at(0, 0);
            g.vel = {};
            for (int i = 0; i < 30 * 12; ++i) {
                g.step(0, 0, 0, 0, 0);
                while (const char* n = g.f.director.news())
                    if (std::string(n) == "Repaired") ++fixed;
            }
            if (g.f.active.on(g.f.director.random()) && g.f.director.random())
                check(false, "still broken after standing", flight);
        }
        check(began >= 15 && began <= 40, "random failures: 40 flights of 5 minutes on 'often'", began);
        check(fixed == began, "random failures: all repaired on the ground", fixed);
        check(kinds.size() >= 6 && g.finite, "random failures: different ones", double(kinds.size()));
    }

    std::printf("\n%s\n", bad ? "SOMETHING FAILED" : "all passed");
    return bad ? 1 : 0;
}
