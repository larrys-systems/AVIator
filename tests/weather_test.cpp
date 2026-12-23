// Flies through hours of weather.h: how hard it blows, what buildings, rain, ice and birds do.
#include <chrono>
#include <cstdio>
#include <functional>
#include <limits>
#include <random>
#include <vector>
#include "flight/helis.h"
#include "systems/bird_strike.h"
#include "systems/weather.h"
using namespace fl;
using wx::Weather;

static int bad = 0;
static void check(bool ok, const char* what, double v) {
    std::printf("%s  %-78s %8.3f\n", ok ? "ok  " : "FAIL", what, v);
    if (!ok) ++bad;
}
static const hud::Radar kNoRadar;
static const sys::Active kFine;

struct Many {  // average, spread, largest
    double n = 0, sum = 0, sq = 0, top = 0;
    void add(double v) {
        ++n;
        sum += v;
        sq += v * v;
        top = std::max(top, std::fabs(v));
    }
    double mean() const { return sum / n; }
    double rms() const { return std::sqrt(sq / n); }
    double dev() const { return std::sqrt(std::max(0.0, sq / n - mean() * mean())); }
};
static wx::In flying(double agl, double speed, double dt = 1 / 60.) {
    wx::In in;
    in.dt = dt;
    in.agl = agl;
    in.pos = {0, 0, agl};
    in.airspeed = speed;
    in.vel = {0, speed, 0};
    return in;
}
static double flat(V3 v) {
    return std::hypot(v.x, v.y);
}

struct Blow {  // turn: degrees the wind has changed direction in a minute, usually
    Many steady, gust, up, jerk;
    double turn = 0;
};
static Blow blow(uint64_t seed, wx::In in, double T, wx::Settings set = {}) {
    Weather w(seed);
    Blow b;
    V3 last;
    double from = 0, next = 60;
    Many turn;
    for (double t = 0; t < 40; t += in.dt) {
        const wx::Out o = w.tick(in, kFine, kNoRadar, set);
        last = o.fx.wind;
        from = std::atan2(o.part.wind.x, o.part.wind.y);
    }
    for (double t = 0; t < T; t += in.dt) {
        const wx::Out o = w.tick(in, kFine, kNoRadar, set);
        const V3 g = o.fx.wind - o.part.wind;
        b.steady.add(flat(o.part.wind));
        b.gust.add(g.x);
        b.gust.add(g.y);
        b.up.add(g.z);
        b.jerk.add(len(o.fx.wind - last) / in.dt);
        last = o.fx.wind;
        if ((next -= in.dt) < 0) {
            next = 60;
            const double a = std::atan2(o.part.wind.x, o.part.wind.y);
            turn.add(std::remainder(a - from, 2 * kPi) / kDeg);
            from = a;
        }
    }
    b.turn = turn.n ? turn.rms() : 0;
    return b;
}

// A wall 30 m high somewhere, seen the way the plugin's radar sees it: a few rays a frame, going round.
struct Wall {
    V3 at, along;
    double half, top = 1e9;
};
struct Eyes {
    hud::Radar radar;
    int round = 0;
    void look(const Wall& w, V3 pos, double dt, int rays = 4) {
        radar.works = true;
        radar.tick(dt);
        for (int i = 0; i < rays; ++i) {
            round = (round + 13) % hud::Radar::kSlots;
            const double q = round * 5 * kDeg;
            const V3 d{std::sin(q), std::cos(q), 0}, r = w.at - pos;
            const double det = d.x * w.along.y - d.y * w.along.x;
            hud::Radar::Echo e;
            e.age = 0;
            if (std::fabs(det) > 1e-6 && pos.z < w.top) {
                const double far = (r.x * w.along.y - r.y * w.along.x) / det, s = (r.x * d.y - r.y * d.x) / det;
                if (far > 0 && far < 300 && std::fabs(s) < w.half) {
                    e.hit = true;
                    e.at = pos + d * far;
                }
            }
            radar.slot[round] = e;
        }
    }
};

static void windTests() {
    std::printf("-- wind\n");
    Many calm, calmGust, storm, stormGust, stormUp, low, high, windy, turn, calmJerk, stormJerk;
    double top = 0;
    for (uint64_t s = 1; s <= 30; ++s) {
        wx::In in = flying(60, 30, 1 / 30.);
        Blow b = blow(s, in, 300);
        calm.add(b.steady.mean());
        calmGust.add(b.gust.rms());
        turn.add(b.turn);
        calmJerk.add(b.jerk.rms());
        in.gameWind = 0;
        b = blow(s, in, 60);
        calm.add(b.steady.mean());
        in.gameWind = 9;
        b = blow(s, in, 60);
        windy.add(b.steady.mean());
        in.gameWind = 3;
        in.agl = 200;
        b = blow(s, in, 60);
        high.add(b.steady.mean());
        in.agl = 2;
        b = blow(s, in, 60);
        low.add(b.steady.mean());
        in.agl = 200;
        in.rainLevel = 1;
        b = blow(s, in, 300);
        storm.add(b.steady.mean());
        stormGust.add(b.gust.rms());
        stormUp.add(b.up.rms());
        top = std::max(top, b.steady.top);
        stormJerk.add(b.jerk.rms());
    }
    check(calm.mean() > 2 && calm.mean() < 4 && calm.top < 5, "a calm clear day, 60 m up: breeze, m/s", calm.mean());
    check(calmGust.mean() > 0.15 && calmGust.mean() < 0.5, "  its gusts, usual size m/s", calmGust.mean());
    check(windy.mean() > 8 && windy.mean() < 11, "the game says 9 m/s", windy.mean());
    check(high.mean() > 1.5 * low.mean() && low.mean() > 1, "2 m over the ground less than at 200 m, times",
          low.mean() / high.mean());
    check(storm.mean() > 11 && storm.mean() < 14, "a storm (rain level 1), 200 m up, m/s", storm.mean());
    check(top < 15.001, "  the most it ever blows steadily", top);
    check(stormGust.mean() > 3 * calmGust.mean() && stormGust.mean() < 2.5, "  its gusts, usual size m/s",
          stormGust.mean());
    check(stormUp.mean() > 0.4 && stormUp.mean() < 1.2, "  up and down, m/s", stormUp.mean());
    check(turn.mean() > 5 && turn.mean() < 40, "the wind turns in a minute by, degrees", turn.mean());
    check(stormJerk.mean() < 3, "no jerks: the air speeds up in a storm by, m/s2", stormJerk.mean());
    check(calmJerk.mean() < 0.7, "  on a calm day", calmJerk.mean());
    {  // How long a gust lasts: until the wind has forgotten what it was.
        Weather w(3);
        wx::In in = flying(200, 30, 1 / 20.);
        in.rainLevel = 1;
        std::vector<double> g;
        for (int i = 0; i < 40000; ++i) {
            const wx::Out o = w.tick(in, kFine, kNoRadar, {});
            if (i > 1000) g.push_back(o.fx.wind.x - o.part.wind.x);
        }
        const auto same = [&](int by) {
            double a = 0, b = 0;
            for (size_t i = 0; i + by < g.size(); ++i) a += g[i] * g[i + by], b += g[i] * g[i];
            return a / b;
        };
        check(same(20) > 0.6 && same(120) < 0.2, "a gust lasts a few seconds: how alike the wind is 1 s later",
              same(20));
        check(std::fabs(same(140)) < 0.2, "  and 7 s later", same(140));
        double most = 0;
        for (size_t i = 2; i < g.size(); ++i) most = std::max(most, std::fabs(g[i] - 2 * g[i - 1] + g[i - 2]) * 400);
        check(most < 40, "  and has no corners, m/s3 at worst", most);
    }
    {  // The same weather at every frame rate.
        std::vector<V3> at[4];
        const double fps[4] = {22, 45, 120, 0};
        std::mt19937 rng(4);
        std::uniform_real_distribution<double> u(1 / 120., 1 / 20.);
        for (int k = 0; k < 4; ++k) {
            Weather w(11);
            wx::In in = flying(120, 40);
            in.rainLevel = 0.8;
            double t = 0;
            for (int s = 1; s <= 120; ++s) {
                wx::Out o;
                while (t < s - 1e-9) {
                    in.dt = std::min(s - t, fps[k] ? 1 / fps[k] : u(rng));
                    t += in.dt;
                    o = w.tick(in, kFine, kNoRadar, {});
                }
                at[k].push_back(o.fx.wind);
            }
        }
        double off = 0;
        for (int k = 0; k < 3; ++k)
            for (size_t i = 0; i < at[3].size(); ++i) off = std::max(off, len(at[k][i] - at[3][i]));
        check(off < 0.12, "22, 45, 120 and uneven frames: the same gusts, differ by m/s at most", off);
    }
    {
        Weather w(5);
        wx::In in = flying(200, 30);
        in.rainLevel = 1;
        in.gameWind = 12;
        wx::Settings none;
        none.wind = 0;
        Eyes e;
        double most = 0;
        for (int i = 0; i < 3000; ++i) {
            e.look({{0, 30, 0}, {1, 0, 0}, 20}, in.pos, in.dt);
            const wx::Out o = w.tick(in, kFine, e.radar, none);
            most = std::max({most, len(o.fx.wind), len(o.part.wind)});
        }
        check(most == 0, "wind 0 in the settings: none at all", most);
        const V3 a = w.tick(in, kFine, kNoRadar, {}).fx.wind;
        check(len(a) < 0.5, "  switched on again it doesn't come at once", len(a));
        const Blow one = blow(9, in, 60), two = [&] {
            wx::Settings s;
            s.wind = 2;
            return blow(9, in, 60, s);
        }();
        check(std::fabs(two.steady.mean() / one.steady.mean() - 2) < 0.01, "  at 2 twice as much",
              two.steady.mean() / one.steady.mean());
    }
    for (double g : {-1., 1e9, -50., std::nan("")}) {
        wx::In in = flying(60, 30, 1 / 30.);
        in.gameWind = g;
        const double m = blow(2, in, 60).steady.mean();
        check(m > 1.5 && m < 5, "the game's wind makes no sense: a breeze of its own", m);
    }
}

static void wallTests() {
    std::printf("-- buildings\n");
    Many lee, rough, back, up, slow, corner, quiet;
    double jump = 0;
    int wrong = 0;
    for (uint64_t s = 1; s <= 20; ++s) {
        // Two of the same weather, one with a wall in it: the difference is the wall. "to": where the wind goes.
        Weather with(s), open(s);
        wx::In in = flying(20, 5);
        in.gameWind = 8;
        Eyes e;
        V3 to, last;
        wx::Out o, n;
        const auto fly = [&](const Wall* w, double T, const std::function<void(double)>& each) {
            for (double t = 0; t < T; t += in.dt) {
                if (w) e.look(*w, in.pos, in.dt);
                last = o.part.wind;
                o = with.tick(in, kFine, w ? e.radar : kNoRadar, {});
                n = open.tick(in, kFine, kNoRadar, {});
                to = n.part.wind * (1 / flat(n.part.wind));
                jump = std::max(jump, len(o.part.wind - last) / in.dt);
                each(t);
            }
        };
        fly(nullptr, 40, [](double) {});
        const auto place = [&](double by, double side, double half) {
            const V3 c{to.y, -to.x, 0};
            return Wall{in.pos + to * by + c * side, c, half};
        };
        Wall w = place(-30, 0, 80);
        fly(&w, 5, [](double) {});
        Many g, h;
        fly(&w, 40, [&](double) {
            lee.add(flat(o.part.wind) / flat(n.part.wind));
            g.add(len(o.fx.wind - o.part.wind));
            h.add(len(n.fx.wind - n.part.wind));
        });
        rough.add(g.rms() / h.rms());
        w.half = 0;
        double when = 0;
        fly(&w, 6, [&](double t) {
            if (flat(o.part.wind) < 0.9 * flat(n.part.wind)) when = t;
        });
        back.add(when);
        // A wall that ends straight upwind of us: on its right side the wind curls to the left, in behind it.
        w = place(-30, -60, 60);
        fly(&w, 4, [](double) {});
        const V3 c{to.y, -to.x, 0};
        const double push = -dot(o.part.wind, c) / flat(n.part.wind);
        corner.add(push);
        wrong += push < 0.05;
        w = place(12, 0, 40);
        fly(&w, 4, [](double) {});
        fly(&w, 20, [&](double) {
            up.add(o.fx.wind.z - n.fx.wind.z);
            slow.add(flat(o.part.wind) / flat(n.part.wind));
        });
        w = place(-30, 0, 80);
        w.top = in.pos.z - 10;
        fly(&w, 6, [](double) {});
        quiet.add(flat(o.part.wind) - flat(n.part.wind));
    }
    check(lee.mean() < 0.45, "30 m behind a wall: steady wind left", lee.mean());
    check(rough.mean() > 1.2 && rough.mean() < 2.5, "  but rougher, times", rough.mean());
    check(back.mean() > 0.9 && back.mean() < 3, "  out of it the wind is back after, s", back.mean());
    check(wrong == 0 && corner.mean() > 0.1, "at the edge of a wall the wind curls in behind it, share of its speed",
          corner.mean());
    check(up.mean() > 0.4 && up.mean() < 2, "in front of a wall the air goes up, m/s", up.mean());
    check(slow.mean() > 0.65 && slow.mean() < 0.95, "  and slower", slow.mean());
    check(quiet.top < 0.1, "above the roof none of that", quiet.top);
    check(jump < 12, "the steady wind never jumps, m/s2 at most", jump);
    {  // Garbage from a radar that doesn't work, and nonsense from one that says it does.
        Weather a(6), b(6), c(6);
        wx::In in = flying(40, 10);
        hud::Radar r, q;
        double off = 0;
        bool fine = true;
        const double nan = std::nan("");
        for (int i = 0; i < hud::Radar::kSlots; ++i) {
            r.slot[i] = {{5, 5, 40}, true, 0};
            q.slot[i] = {i % 3 ? V3{nan, 1e300, 0} : in.pos, true, i % 2 ? nan : -5};
        }
        q.works = true;
        for (int i = 0; i < 2000; ++i) {
            const wx::Out x = a.tick(in, kFine, r, {}), y = b.tick(in, kFine, kNoRadar, {}),
                          z = c.tick(in, kFine, q, {});
            off = std::max(off, len(x.fx.wind - y.fx.wind));
            fine = fine && finite(z.fx.wind);
        }
        check(off == 0, "radar doesn't work: just the open wind", off);
        check(fine, "radar full of nonsense: still finite", fine);
    }
}

static void rainIceTests() {
    std::printf("-- rain and ice\n");
    const auto after = [](Weather& w, wx::In in, const sys::Active& a, double T, wx::Settings s = {}) {
        wx::Out o;
        for (double t = 0; t < T; t += in.dt) o = w.tick(in, a, kNoRadar, s);
        return o;
    };
    {
        Weather w(1);
        wx::In in = flying(60, 30);
        wx::Out o = after(w, in, kFine, 60);
        check(o.fx.lift == 1 && o.fx.drag == 1 && o.fx.shake == 0 && o.part.rain == 0 && o.part.ice == 0 &&
                  o.fx.power == 1 && o.fx.load == 1,
              "a dry day: nothing but wind", o.fx.lift);
        in.rainLevel = 0.4;
        o = after(w, in, kFine, 20);
        check(o.fx.lift == 1 && std::fabs(o.part.rain - 0.4) < 0.01, "light rain costs nothing, shown as", o.part.rain);
        in.rainLevel = 1;
        o = after(w, in, kFine, 20);
        check(o.fx.lift > 0.955 && o.fx.lift < 0.965, "heavy rain: lift", o.fx.lift);
        check(o.fx.drag > 1.09 && o.fx.drag <= 1.1001, "  drag", o.fx.drag);
        wx::Settings s;
        s.rain = false;
        in.snowLevel = 1;
        o = after(w, in, kFine, 60, s);
        check(o.fx.lift == 1 && o.fx.drag == 1 && o.part.rain == 0 && o.part.ice == 0, "  rain switched off: nothing",
              o.fx.lift);
        in.rainLevel = in.snowLevel = 0;
        o = after(w, in, kFine, 20);
        check(o.fx.lift == 1 && o.fx.drag == 1 && o.part.rain == 0, "  over: all gone", o.fx.drag);
    }
    sys::Active ice;
    ice.level[sys::Icing] = 1;
    for (double fps : {22., 60., 120.}) {
        Weather w(2);
        wx::In in = flying(60, 30, 1 / fps);
        double t = 0, shake = 0, early = 0;
        wx::Out o;
        while (o.part.ice < 0.97 && t < 400) {
            o = w.tick(in, ice, kNoRadar, {});
            t += in.dt;
            if (o.part.ice < 0.38) early = std::max(early, o.fx.shake);
            shake = std::max(shake, o.fx.shake);
        }
        char b[96];
        std::snprintf(b, sizeof b, "icing at %.0f fps: as thick as it gets after, s", fps);
        check(t > 100 && t < 150, b, t);
        check(early == 0 && shake > 0.15 && shake < 0.5, "  shakes only when it is thick, at most", shake);
        check(o.fx.lift > 0.74 && o.fx.lift < 0.77 && o.fx.drag > 1.38 && o.fx.drag <= 1.4, "  lift left", o.fx.lift);
        t = 0;
        while (o.part.ice > 0 && t < 100) {
            o = w.tick(in, kFine, kNoRadar, {});
            t += in.dt;
        }
        check(t > 4 && t < 11, "  repaired: gone after, s", t);
        o = after(w, in, kFine, 30);
        check(o.fx.lift == 1 && o.fx.drag == 1 && o.fx.shake == 0, "  and all is well", o.fx.lift);
    }
    {
        sys::Active half;
        half.level[sys::Icing] = 0.5;
        Weather w(2);
        const wx::Out o = after(w, flying(60, 30), half, 300);
        check(o.part.ice > 0.38 && o.part.ice <= 0.5, "half as bad: gets half as thick, less the pieces that fly off",
              o.part.ice);
    }
    {
        Weather w(3);
        wx::In in = flying(60, 30);
        in.snowLevel = 1;
        double t = 0;
        wx::Out o;
        while (o.part.ice < 0.5 && t < 900) {
            o = w.tick(in, kFine, kNoRadar, {});
            t += in.dt;
        }
        check(t > 120 && t < 250, "snow: half as thick after, s", t);
        in.standing = true;
        t = 0;
        while (o.part.ice > 0.2 && t < 900) {
            o = w.tick(in, kFine, kNoRadar, {});
            t += in.dt;
        }
        check(t > 25 && t < 90, "  standing it comes off slowly: down to 0.2 after, s", t);
        w.reset();
        o = w.tick(flying(60, 30), kFine, kNoRadar, {});
        check(o.part.ice == 0 && o.fx.lift == 1, "  a new helicopter has none", o.part.ice);
    }
}

static void birdTests() {
    std::printf("-- birds\n");
    {  // The way through the disc, 5 m across, seen from the hub.
        using birds::throughDisc;
        check(throughDisc({0, 20, 0}, {0, -20, 0}, 5), "straight through between two frames: hit", 1);
        check(throughDisc({3, 0, 4}, {3, 0, -4}, 5), "  from above", 1);
        check(throughDisc({5.2, 0, 0}, {5.2, 0, 0}, 5), "  a wing tip, hanging still", 1);
        check(!throughDisc({0, 20, 0}, {0, 6, 0}, 5), "stops short: none", 0);
        check(!throughDisc({0, 20, 1}, {0, -20, 1}, 5) && !throughDisc({0, 20, -1}, {0, -20, -1}, 5),
              "over or under it: none", 0);
        check(!throughDisc({6, 20, 0}, {6, -20, 0}, 5), "past the tips: none", 0);
        check(!throughDisc({0, 20, 10}, {0, 6, -10}, 5), "through its plane, but outside: none", 0);
        check(!throughDisc({std::nan(""), 0, 0}, {0, 0, 0}, 5), "no position: none", 0);
        M3 m;  // banked 90 degrees to the right: the mast points right
        m.r = {0, 0, -1};
        m.u = {1, 0, 0};
        const V3 p = birds::fromHub({103, 50, 20}, {100, 50, 20}, m, 2);
        check(std::fabs(p.z - 1) < 1e-9 && std::hypot(p.x, p.y) < 1e-9, "the disc tilts with the helicopter", p.z);
    }
    {  // Never by itself, however long, low and fast.
        Weather w(1);
        int n = 0;
        for (double t = 0; t < 100 * 3600.; t += 1 / 22.)
            n += w.tick(flying(80, 60, 1 / 22.), kFine, kNoRadar, {}).part.birdHit < 99;
        check(n == 0, "no bird in 100 hours: no strike", n);
    }
    const auto strikes = [](double speed, uint64_t seed, int& told, int& worse) {
        Weather w(seed);
        int broke = 0;
        for (int i = 0; i < 4000; ++i) {
            wx::In in = flying(400, speed);
            in.bird = true;
            const wx::Out o = w.tick(in, kFine, kNoRadar, {});
            told += o.part.birdHit == 0 && o.fx.shake > 0.5;
            broke += o.broke != sys::None;
            worse += o.broke == sys::BladeDamage || o.broke == sys::PartialPower;
            in.bird = false;
            if (w.tick(in, kFine, kNoRadar, {}).broke) told = -1000000;
        }
        return broke;
    };
    int told = 0, w1 = 0, w2 = 0;
    const double b1 = strikes(15, 1, told, w1), b2 = strikes(60, 2, told, w2);
    check(told == 8000, "a bird in the rotor: told and felt in the same tick, every time", told);
    check(b1 / 4000 > 0.21 && b1 / 4000 < 0.29, "  breaks something, slow, share", b1 / 4000);
    check(b2 / 4000 > 0.51 && b2 / 4000 < 0.59, "  fast", b2 / 4000);
    check(w2 / b2 > w1 / b1 + 0.05, "  and worse when fast: blades or engine", w2 / b2);
    {
        Weather w(3);
        wx::In in = flying(80, 40);
        in.bird = true;
        wx::Settings off;
        off.birds = false;
        check(w.tick(in, kFine, kNoRadar, off).part.birdHit == 99, "none when switched off", 0);
    }
    int wrong = 0, kinds[sys::kFaults] = {};
    for (uint64_t s = 1; s <= 300; ++s)
        for (double fps : {22., 45., 120.}) {
            Weather w(s);
            sys::Active a;
            wx::In q = flying(400, s % 3 * 30., 1 / fps);
            wx::Settings no;
            no.birds = false;
            int ticks = 0;
            double shaking = 0;
            bool first = false;
            for (double t = 0; t < 1; t += q.dt)
                if (w.tick(q, a, kNoRadar, no).broke) ++wrong;
            a.level[sys::BirdStrike] = 1;
            for (double t = 0; t < 10; t += q.dt) {
                const wx::Out o = w.tick(q, a, kNoRadar, no);
                if (t == 0) first = o.broke != sys::None && o.part.birdHit == 0 && o.fx.shake > 0.5;
                if (o.broke) ++ticks, ++kinds[o.broke];
                if (o.fx.shake > 0) shaking += q.dt;
                if (std::fabs(o.part.birdHit - t) > 1e-6) ++wrong;
            }
            if (ticks != 1 || !first || std::fabs(shaking - 0.4) > 0.05) ++wrong;
            a = {};
            w.tick(q, a, kNoRadar, no);
            a.level[sys::BirdStrike] = 0.3;
            if (!w.tick(q, a, kNoRadar, no).broke) ++wrong;  // the next one
        }
    check(wrong == 0, "forced: at once, once, always breaks something, shakes for 0.4 s", wrong);
    check(kinds[sys::BladeDamage] > 150 && kinds[sys::PartialPower] > 120 && kinds[sys::RadarOut] > 60 &&
              kinds[sys::Displays] > 60,
          "  a bit of everything, blades times", kinds[sys::BladeDamage]);
    check(kinds[sys::BladeDamage] + kinds[sys::PartialPower] + kinds[sys::RadarOut] + kinds[sys::Displays] == 900,
          "  and nothing else, all", 900);
}

static void nonsenseTests() {
    std::printf("-- nonsense\n");
    const double odd[] = {std::nan(""),
                          std::numeric_limits<double>::infinity(),
                          -std::numeric_limits<double>::infinity(),
                          1e308,
                          -1e308,
                          0,
                          -1,
                          1,
                          0.02,
                          500};
    std::mt19937 g(1);
    const auto pick = [&](double fine) { return g() % 3 ? fine : odd[g() % std::size(odd)]; };
    Weather w(8);
    int wrong = 0;
    for (int i = 0; i < 400000; ++i) {
        wx::In in;
        in.dt = pick(0.02);
        in.pos = {pick(0), pick(0), pick(50)};
        in.vel = {pick(0), pick(20), pick(0)};
        in.agl = pick(50);
        in.airspeed = pick(20);
        in.standing = g() % 2;
        in.gameWind = pick(5);
        in.rainLevel = pick(1);
        in.snowLevel = pick(0.5);
        in.bird = g() % 2;
        sys::Active a;
        a.level[sys::Icing] = pick(0);
        a.level[sys::BirdStrike] = pick(0);
        wx::Settings s;
        s.wind = pick(1);
        hud::Radar r;
        r.works = g() % 2;
        r.slot[g() % 72] = {{pick(10), pick(10), pick(50)}, true, pick(1)};
        const wx::Out o = w.tick(in, a, r, s);
        const Effects& f = o.fx;
        if (!finite(f.wind) || !finite(o.part.wind) || len(f.wind) > 36 || !(f.lift >= 0.71 && f.lift <= 1) ||
            !(f.drag >= 1 && f.drag <= 1.55) || !(f.shake >= 0 && f.shake <= 1) ||
            !(o.part.ice >= 0 && o.part.ice <= 1) || !(o.part.rain >= 0 && o.part.rain <= 1) ||
            !(o.part.birdHit >= 0 && o.part.birdHit <= 99))
            ++wrong;
    }
    check(wrong == 0, "any numbers in, sensible ones out: wrong", wrong);
    wx::In in = flying(60, 30, 1 / 30.);
    wx::Out o;
    for (int i = 0; i < 9000; ++i) o = w.tick(in, kFine, kNoRadar, {});
    check(o.fx.lift == 1 && len(o.fx.wind) < 8, "  and it recovers", len(o.fx.wind));
    Eyes e;
    for (int i = 0; i < 30; ++i) e.look({{0, 30, 0}, {1, 0, 0}, 1e4}, in.pos, in.dt);
    in.rainLevel = 1;
    double sum = 0;
    const auto t0 = std::chrono::steady_clock::now();
    for (int i = 0; i < 300000; ++i) sum += w.tick(in, kFine, e.radar, {}).fx.wind.x;
    const double us = std::chrono::duration<double, std::micro>(std::chrono::steady_clock::now() - t0).count() / 300000;
    check(us < 20 && std::isfinite(sum), "cheap: microseconds a frame", us);
}

// The flight model through this weather. Controls::fx is left alone here; wind, lift and drag are put on from outside,
// so this says the same whether or not the model already understands them.
static void flightTests() {
    std::printf("-- flying in it\n");
    struct Result {
        Many drift, height;
        double lever = 0, climb = 0;
    };
    const auto fly = [](const Heli& h, double rain, bool iced, double speed = 0) {
        Weather w(21);
        Model f;
        f.reset(h, {0, speed, 0}, {});
        V3 pos{0, 0, 60};
        Result r;
        double lever = 0.5;
        int n = 0;
        sys::Active a;
        a.level[sys::Icing] = iced;
        wx::In in = flying(60, 0);
        in.rainLevel = rain;
        for (double t = 0; t < (iced ? 200 : 20); t += in.dt) w.tick(in, a, kNoRadar, {});
        for (double t = 0; t < 90; t += in.dt) {
            in.pos = pos;
            in.vel = f.vel;
            in.agl = pos.z;
            const wx::Out o = w.tick(in, a, kNoRadar, {});
            const bool up = t > 70;
            // A plain pilot: leans against the drift, holds the height with the lever; after 70 s pulls it up to climb.
            const V3 want =
                limit({-0.25 * pos.x - 0.9 * f.vel.x, 0.25 * (speed * t - pos.y) + 0.9 * (speed - f.vel.y), 0}, 2.5);
            M3 m;
            m.turn(V3{-want.y, want.x, 0} * (1 / kG));
            lever = clamp(lever + clamp(0.05 * (60 - pos.z) - 0.12 * f.vel.z, -0.3, 0.3) * in.dt, 0, 1);
            Controls c;
            c.collective = up ? 0.9 : clamp(lever + 0.03 * (60 - pos.z) - 0.05 * f.vel.z, 0, 1);
            Tuning tune;
            tune.drag = o.fx.drag;
            f.vel = f.vel - o.fx.wind;
            f.step(c, m, pos.z, tune, in.dt);
            f.vel = f.vel + o.fx.wind - m.u * ((1 - o.fx.lift) * f.out.thrustG * kG * in.dt);
            pos = pos + f.vel * in.dt;
            if (t > 20 && !up) {
                r.drift.add(flat(pos - V3{0, speed * t, 0}));
                r.height.add(pos.z - 60);
                r.lever += c.collective;
                ++n;
            }
            r.climb = f.vel.z;
        }
        r.lever /= n;
        return r;
    };
    for (const Heli& h : kHelis) {
        const Result dry = fly(h, 0, false), r = fly(h, 1, false), ice = fly(h, 0, true);
        char b[128];
        std::snprintf(b, sizeof b, "%s in a storm: holds its height within, m (calm %.2f)", h.name, dry.height.rms());
        check(r.height.rms() < 3 && r.height.top < 9, b, r.height.rms());
        std::snprintf(b, sizeof b, "  drifts, m (calm %.2f)", dry.drift.rms());
        check(r.drift.rms() < 12 && dry.drift.rms() < 4, b, r.drift.rms());
        std::snprintf(b, sizeof b, "  lever needed (calm %.2f, full ice %.2f)", dry.lever, ice.lever);
        check(r.lever < 0.75, b, r.lever);
        std::snprintf(b, sizeof b, "  climbs with the lever at 0.9, m/s (calm %.1f, full ice %.1f)", dry.climb,
                      ice.climb);
        check(r.climb > 3, b, r.climb);
        // Thick ice can be too much for a hover. On the move it needs less power, so there is always a way home.
        const Result home = fly(h, 0, true, 25);
        check(home.height.top < 6 && home.lever < 0.85, "  full ice, 25 m/s: still level, lever", home.lever);
    }
}

int main() {
    windTests();
    wallTests();
    rainIceTests();
    birdTests();
    nonsenseTests();
    flightTests();
    std::printf(bad ? "%d FAILED\n" : "all ok\n", bad);
    return bad != 0;
}
