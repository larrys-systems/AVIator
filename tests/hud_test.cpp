// Offline checks of the display and the voice with damage, fuel and weather.
#include <cstdio>
#include <map>
#include <random>
#include <set>
#include <tuple>
#include "advisors/guide.h"
#include "display/hud_glass.h"
using namespace hud;
static int bad = 0;
static void check(bool ok, const char* what, double v) {
    std::printf("%s  %-86s %8.2f\n", ok ? "ok  " : "FAIL", what, v);
    if (!ok) ++bad;
}

struct Box {
    double x0, y0, x1, y1;
    std::string s;
};
static double widthOf(const std::string& s,
                      double px) {  // as the overlay sets it: Segoe UI, semi-bold, at least 6 pixels
    static constexpr int kWidth[] = {
        275, 304, 438, 591, 555, 840, 715, 258, 332, 332, 434, 694, 241, 402, 241, 414, 555, 402, 555, 555,
        576, 555, 558, 536, 555, 558, 241, 241, 694, 694, 694, 444, 955, 671, 604, 621, 717, 518, 502, 697,
        735, 292, 396, 611, 489, 924, 767, 756, 584, 756, 623, 544, 552, 703, 642, 966, 619, 577, 587, 332,
        405, 332, 694, 415, 289, 522, 603, 470, 603, 531, 345, 603, 582, 261, 261, 525, 261, 886, 584, 597,
        603, 603, 370, 431, 361, 584, 507, 756, 501, 508, 464, 332, 278, 332, 694};  // of a character from the space
                                                                                     // on, in 1/1000 of the size
    double w = 0;
    for (const unsigned char c : s)
        if (c < 0x80)
            w += c < 32 || c > 126 ? 0 : kWidth[c - 32];
        else if (c >= 0xC0)
            w += 600;  // arrows, degrees
    return w / 1000 * std::max(px, 6.0);
}
static Box boxOf(const Op& o, double W, double H) {  // text: the height of the capitals
    if (!o.text) return {o.x * W, o.y * H, (o.x + o.w) * W, (o.y + o.h) * H, ""};
    const double px = o.h * H, w = widthOf(o.str, px),
                 x = o.x * W - (o.align == 1   ? w / 2
                                : o.align == 2 ? w
                                               : 0),
                 mid = o.y * H + 0.73 * px;
    return {x, mid - 0.35 * px, x + w, mid + 0.35 * px, o.str};
}
static Data plain() {
    Data d;
    d.flying = true;
    d.agl = 100;
    d.pos = {0, 0, 120};
    d.vel = {0, 20, 0};
    d.torque = 0.6;
    return d;
}
static bool has(const Glass& h, const char* s) {
    for (const Op& o : h.ops)
        if (o.str == s) return true;
    return false;
}
static std::vector<std::pair<Alert, double>> spans(
    double T, double dt, auto change, int* frames = nullptr) {  // what the warning place shows and for how long
    Warner w;
    Radar r;
    r.works = true;
    std::vector<std::pair<Alert, double>> out;
    for (double t = 0; t < T; t += dt) {
        Data d = plain();
        change(d, r, t);
        const Alert a = w.tick(dt, d, r);
        if (frames) frames[int(a)]++;
        if (out.empty() || out.back().first != a) out.push_back({a, 0});
        out.back().second += dt;
    }
    return out;
}

int main() {
    std::mt19937 rng(5);
    const auto any = [&](double a, double b) { return std::uniform_real_distribution<double>(a, b)(rng); };
    const auto coin = [&](double p) { return any(0, 1) < p; };
    const auto wild = [&](auto& d, auto& r) {
        d.m.turn({any(-0.5, 0.5), any(-0.9, 0.9), any(-3, 3)});
        d.vel = {any(-40, 40), any(-40, 40), any(-9, 9)};
        d.pos = {any(-900, 900), any(-900, 900), any(1, 500)};
        d.agl = any(0, 300);
        d.torque = any(0, 1.2);
        d.g = any(0, 3);
        d.rpm = any(0.7, 1.1);
        d.collective = any(0, 1);
        d.pitch = any(-1, 1);
        d.roll = any(-1, 1);
        d.yaw = any(-1, 1);
        d.flying = coin(0.8);
        d.standing = !d.flying && coin(0.7);
        d.time = any(0, 1000);
        d.hover = int(any(0, 3));
        d.vrs = any(0, 0.5);
        d.avoid = coin(0.1);
        if (coin(0.5)) {
            d.wpt = true;
            d.wptAt = d.pos + V3{any(-900, 900), any(-900, 900), -20};
            if (coin(0.5)) {
                d.guided = d.spotKnown = true;
                d.cue = "DESCEND";
                d.note = "300 m to the spot";
                d.wantSpeed = 20;
                d.wantAlt = d.pos.z - 9;
            }
        }
        if (coin(0.3)) d.trafficText = "2 O'CLOCK  900 m", d.traffic = {{d.pos + V3{90, 60, 20}, 0, 2}};
        r.works = coin(0.8);
        for (int k = 0; k < 72; ++k)
            r.slot[k] = {d.pos + V3{std::sin(k * 5 * kDeg), std::cos(k * 5 * kDeg), 0} * any(5, 300), coin(0.5),
                         any(0, 2)};
    };
    {  // the glass cockpit: nothing outside its two screens and the warning place, no texts over each other
        int out = 0, cross = 0, broken = 0;
        std::set<std::string> which;
        size_t most = 0;
        for (int i = 0; i < 3000; ++i) {
            Data d;
            Radar r;
            wild(d, r);
            if (i % 7 == 0) d.m.turn({any(-3, 3), any(-3, 3), any(-3, 3)});
            if (i % 9 == 0) d.pos.z = any(-30, 3200);
            sys::Status& s = d.sys;
            if (coin(0.8)) s.fuel = any(0, 1), s.fuelMinutes = coin(0.2) ? -1 : any(0, 900);
            if (coin(0.8)) s.temp = any(0, 1.6);
            s.wind = {any(-20, 20), any(-20, 20), 0};
            s.radarOut = coin(0.2);
            s.leak = coin(0.4);
            s.refuelling = coin(0.2);
            s.fire = coin(0.2);
            s.fireLeft = any(-1, 60);
            for (double* x : {&s.hydraulics, &s.gearbox, &s.blade, &s.ice, &s.powerLost})
                *x = coin(0.4) ? any(0, 1) : 0;
            s.pedalsStuck = coin(0.3);
            s.flameout = coin(0.1);
            s.birdHit = coin(0.1) ? 1 : 99;
            s.displays = coin(0.2) ? any(0, 1.1) : 0;
            d.engine = coin(0.9);
            d.tail = coin(0.8);
            d.boom = d.tail || coin(0.5);
            if (coin(0.3)) {
                d.glide = {true,
                           coin(0.3),
                           coin(0.3),
                           any(0, 60),
                           any(-15, 24),
                           any(0, 1500),
                           {any(-300, 300), any(-300, 300), 0}};
                d.guided = false;
                d.cue = "SPEED UP TO 110";
                d.note = "NOSE TO THE AMBER MARKS";
            }
            if (coin(0.1)) {
                d.result = "GOOD LANDING  100";
                d.resultNote = "engine out   1.4 m/s down   drift 0.5   12.3 m off";
            }
            static constexpr double sizes[][2] = {{1080, 1},   {1440, 1},   {1440, 0.8},
                                                  {1080, 1.6}, {1440, 0.7}, {2160, 1}};
            const double H = sizes[i % 6][0], W = H * 16 / 9, one = H / 1080, S = one * sizes[i % 6][1];
            Glass g;
            g.knots = i % 2;
            g.draw(d, r, W, H, sizes[i % 6][1], true);
            most = std::max(most, g.ops.size());
            const double lx = Glass::kEdge * one, ly = Glass::kBottom * one, rx = W - Glass::kEdge * one,
                         ry = Glass::kMiddle * one, wy = 508 * one - 281 * S, f = Glass::kFrame * S;
            std::vector<Box> words;
            for (const Op& o : g.ops) {
                if (!std::isfinite(o.x + o.y + o.w + o.h) || (!o.text && (o.w <= 0 || o.h <= 0))) ++broken;
                const Box b = boxOf(o, W, H);
                const auto in = [&](double x0, double y0, double x1, double y1, double e) {
                    return b.x0 > x0 - e && b.x1 < x1 + e && b.y0 > y0 - e && b.y1 < y1 + e;
                };
                const double e = o.img >= 0 && o.img <= SheenRight ? 1.5 : 1.5 - f;
                const bool l = in(lx, ly - Glass::kLeftH * S, lx + Glass::kLeftW * S, ly, e),
                           q = in(rx - Glass::kRightW * S, ry - Glass::kRightH / 2 * S, rx, ry + Glass::kRightH / 2 * S,
                                  e),
                           w = in(W / 2 - 215 * S, wy - 27 * S, W / 2 + 215 * S, wy + 27 * S, 1);
                if (!l && !q && !w) {
                    ++out;
                    which.insert(o.text ? o.str : "drawing");
                }
                if (o.text && ((l && (b.y0 > ly - f - 166 * S || b.y1 < ly - f - 362 * S)) ||
                               (q && b.y0 > ry + 12 * S - Glass::kRightH / 2 * S + 191 * S)))
                    words.push_back(b);
            }
            for (size_t a = 0; a < words.size(); ++a)
                for (size_t c = a + 1; c < words.size(); ++c) {
                    const Box &p = words[a], &q = words[c];
                    if (p.x0 < q.x1 && q.x0 < p.x1 && p.y0 < q.y1 && q.y0 < p.y1) {
                        ++cross;
                        which.insert(p.s + " / " + q.s);
                    }
                }
        }
        int shown = 0;
        for (const std::string& s : which)
            if (shown++ < 12) std::printf("      %s\n", s.c_str());
        check(!broken, "glass cockpit, 3000 wild states, six sizes, both units: impossible drawings", broken);
        check(!out, "  outside the screens and the warning place", out);
        check(!cross, "  texts over each other", cross);
        check(most < 4800, "  things to draw, at most (4K, everything wrong at once)", double(most));
        const auto is = [](const char* a, const char* b) {
            const std::string s = inKnotsAndFeet(a);
            if (s != b) std::printf("      %s -> %s\n", a, s.c_str());
            return s == b;
        };
        check(is("SLOW TO 50", "SLOW TO 27 KT") && is("HOLD 110 KM/H", "HOLD 59 KT") &&
                  is("8.6 m to the spot", "28 ft to the spot") && is("FORWARD 7 m", "FORWARD 23 ft") &&
                  is("2 O'CLOCK  900 m", "2 O'CLOCK  2953 ft") && is("GOOD LANDING  84", "GOOD LANDING  84") &&
                  is("TURN LEFT 30\xC2\xB0", "TURN LEFT 30\xC2\xB0") &&
                  is("1.4 m/s down   drift 0.5   2.3 m off", "276 fpm down   drift 1.0 kt   8 ft off"),
              "cues in knots and feet", 1);
        Data d = plain();
        Radar r;
        d.sys.displays = 1;
        d.engine = false;
        Glass g;
        g.draw(d, r, 1920, 1080, 1, true);
        int text = 0, pictures = 0;
        for (const Op& o : g.ops) text += o.text, pictures += o.img >= 0;
        check(pictures == 4 && text == 2 && has(g, "ENGINE OUT"),
              "  displays gone: dark screens, and the warning still comes", text);
        for (const auto& c : {std::pair{1, "PULL UP"}, std::pair{int(Alert::Ice), "ICE"}}) {
            Data e = plain();
            e.warning = Alert(c.first);
            g.draw(e, r, 1920, 1080, 1, false);
            check(has(g, c.second) && !has(g, "NR"), "  a warning with only the left screen on", c.first);
        }
    }
    {  // which warning wins
        const auto is = [&](Alert want, const char* what, auto set) {
            Data d = plain();
            Radar r;
            r.works = true;
            set(d, r);
            const Alert a = alert(d, r);
            check(a == want, what, double(int(a)));
        };
        const auto all = [](Data& d) {
            d.sys.hydraulics = d.sys.gearbox = d.sys.blade = d.sys.ice = 1;
            d.sys.leak = d.sys.pedalsStuck = true;
            d.sys.temp = 1.3;
            d.sys.fuel = 0.01;
            d.sys.powerLost = 0.5;
        };
        is(Alert::None, "nothing wrong: no warning", [](Data&, Radar&) {});
        is(Alert::PullUp, "PULL UP over fire, traffic and engine out", [&](Data& d, Radar&) {
            all(d);
            d.vel.z = -25;
            d.agl = 25;
            d.sys.fire = true;
            d.engine = false;
            d.avoid = 1;
        });
        is(Alert::Climb, "traffic over fire", [&](Data& d, Radar&) {
            all(d);
            d.sys.fire = true;
            d.avoid = 1;
        });
        is(Alert::EngineFire, "fire over engine out and tail", [&](Data& d, Radar&) {
            all(d);
            d.sys.fire = true;
            d.engine = d.tail = false;
        });
        is(Alert::MainRotor, "main rotor gone over fire, engine out and tail", [&](Data& d, Radar&) {
            all(d);
            d.sys.fire = true;
            d.rotor = d.engine = d.tail = false;
            d.rpm = 0.3;
        });
        is(Alert::EngineOut, "engine out over tail and low rotor", [&](Data& d, Radar&) {
            all(d);
            d.engine = d.tail = false;
            d.rpm = 0.7;
        });
        is(Alert::Lower, "gliding with the lever up: LOWER COLLECTIVE over everything but a wall",
           [&](Data& d, Radar&) {
               all(d);
               d.engine = false;
               d.vel.z = -25;
               d.agl = 25;
               d.glide.on = d.glide.lower = true;
           });
        is(Alert::EngineOut, "gliding: the ground coming up is no PULL UP", [&](Data& d, Radar& r) {
            d = plain();
            d.engine = false;
            d.vel.z = -12;
            d.agl = 6;
            d.glide.on = true;
            r.pathHit = 12;
            r.pathNormal = {0, 0, 1};
        });
        is(Alert::PullUp, "  but a wall is", [&](Data& d, Radar& r) {
            d = plain();
            d.engine = false;
            d.vel = {0, 30, -9};
            d.agl = 40;
            d.glide.on = true;
            r.pathHit = 20;
            r.pathNormal = {0, -1, 0};
        });
        is(Alert::FuelOut, "out of fuel: FUEL OUT, not ENGINE OUT", [&](Data& d, Radar&) {
            all(d);
            d.engine = false;
            d.sys.flameout = true;
        });
        is(Alert::TailRotor, "tail over low rotor and hydraulics", [&](Data& d, Radar&) {
            all(d);
            d.tail = false;
            d.rpm = 0.7;
        });
        is(Alert::LowRotor, "low rotor over the lasting ones", [&](Data& d, Radar&) {
            all(d);
            d.rpm = 0.7;
        });
        is(Alert::Obstacle, "obstacle over the lasting ones", [&](Data& d, Radar& r) {
            all(d);
            d.vel = {0, 30, 0};
            r.pathHit = 72;
            r.pathNormal = {0, -1, 0};
        });
        is(Alert::Sink, "sink rate over the lasting ones", [&](Data& d, Radar&) {
            all(d);
            d.vel = {0, 0, -14};
            d.agl = 17;
        });
        is(Alert::Bank, "bank angle over the lasting ones", [&](Data& d, Radar&) {
            all(d);
            d.m.turn({0, 75 * kDeg, 0});
        });
        is(Alert::TailSpin, "the tail rotor letting go over the lasting ones", [&](Data& d, Radar&) {
            all(d);
            d.slip = 0.4;
        });
        is(Alert::Gearbox, "the gearbox first among the lasting ones", [&](Data& d, Radar&) { all(d); });
        is(Alert::None, "radar out: it can't warn of an obstacle", [&](Data& d, Radar& r) {
            d.vel = {0, 30, 0};
            r.pathHit = 72;
            r.pathNormal = {0, -1, 0};
            d.sys.radarOut = true;
        });
        is(Alert::None, "low fuel while filling up: no warning", [&](Data& d, Radar&) {
            d.sys.fuel = 0.05;
            d.sys.refuelling = true;
        });
        const struct {
            Alert a;
            const char* s;
            void (*set)(sys::Status&);
        } each[] = {{Alert::EngineFire, "ENGINE FIRE", [](sys::Status& s) { s.fire = true; }},
                    {Alert::FuelLeak, "FUEL LEAK", [](sys::Status& s) { s.leak = true; }},
                    {Alert::LowFuel, "LOW FUEL", [](sys::Status& s) { s.fuel = 0.09; }},
                    {Alert::FuelOut, "FUEL OUT",
                     [](sys::Status& s) {
                         s.flameout = true;
                         s.fuel = 0;
                     }},
                    {Alert::EngineHot, "ENGINE HOT", [](sys::Status& s) { s.temp = 1.05; }},
                    {Alert::LowPower, "LOW POWER", [](sys::Status& s) { s.powerLost = 0.2; }},
                    {Alert::EngineOut, "ENGINE OUT", [](sys::Status& s) { s.powerLost = 1; }},
                    {Alert::Gearbox, "GEARBOX", [](sys::Status& s) { s.gearbox = 0.1; }},
                    {Alert::Hydraulics, "HYDRAULICS", [](sys::Status& s) { s.hydraulics = 0.3; }},
                    {Alert::Pedals, "PEDALS STUCK", [](sys::Status& s) { s.pedalsStuck = true; }},
                    {Alert::RotorDamage, "ROTOR DAMAGE", [](sys::Status& s) { s.blade = 0.2; }},
                    {Alert::Ice, "ICE", [](sys::Status& s) { s.ice = 0.3; }},
                    {Alert::BirdStrike, "BIRD STRIKE", [](sys::Status& s) { s.birdHit = 1; }}};
        int wrong = 0;
        for (const auto& c : each) {
            Data d = plain();
            Radar r;
            c.set(d.sys);
            Glass h;
            h.draw(d, r, 1920, 1080, 1, false);
            if (alert(d, r) != c.a || !has(h, c.s)) {
                ++wrong;
                std::printf("      %s\n", c.s);
            }
        }
        check(!wrong, "each of the new warnings, by its name on the screen", wrong);
    }
    {  // six seconds, then only in the list
        auto v = spans(30, 1 / 40., [](Data& d, Radar&, double t) { d.sys.hydraulics = t > 5; });
        check(v.size() == 3 && v[1].first == Alert::Hydraulics && std::fabs(v[1].second - 6) < 0.1,
              "HYDRAULICS: shown once, for, s", v.size() > 1 ? v[1].second : 0);
        Warner w;
        Radar r;
        Data d;
        for (int i = 0; i < 800; ++i) {
            d = plain();
            d.sys.hydraulics = 1;
            w.tick(1 / 40., d, r);
        }
        Glass h;
        h.draw(d, r, 1920, 1080, 1, true);
        int n = 0;
        for (const Op& o : h.ops) n += o.str == "HYD PRESS" || o.str == "HYDRAULICS";
        check(n == 1 && *d.warning == Alert::None && d.problems.size() == 1, "  after 20 s it is only in the list", n);
        v = spans(150, 1 / 40., [](Data& d, Radar&, double) { d.sys.fuel = 0.09; });
        check(v.size() == 6 && std::fabs(v[1].second - 54) < 0.3,
              "  and comes back after a minute: LOW FUEL, times in 150 s", double(v.size() / 2));
        v = spans(40, 1 / 40., [](Data& d, Radar&, double t) { d.sys.gearbox = std::min(1.0, 0.05 + t / 40); });
        check(v.size() == 6 && v[0].first == Alert::Gearbox && v[2].first == Alert::Gearbox &&
                  v[4].first == Alert::Gearbox,
              "a gearbox going from bad to worse in 40 s: shown at each step", double((v.size() + 1) / 2));
        v = spans(20, 1 / 40., [](Data& d, Radar&, double t) {
            d.sys.pedalsStuck = true;
            if (t > 2 && t < 4) {
                d.vel = {0, 0, -14};
                d.agl = 17;
            }
        });
        check(v.size() == 4 && v[1].first == Alert::Sink && v[2].first == Alert::Pedals &&
                  std::fabs(v[0].second + v[2].second - 6) < 0.1,
              "SINK RATE cuts into PEDALS STUCK, which then gets its rest of the 6 s",
              v.size() > 2 ? v[0].second + v[2].second : 0);
        v = spans(30, 1 / 40., [](Data& d, Radar& r, double t) {
            d.tail = false;
            r.pathHit = -1;
            if (t > 2 && t < 3) d.m.turn({0, 75 * kDeg, 0});
            if (t > 10 && t < 12) {
                d.vel = {0, 30, 0};
                r.pathHit = 72;
                r.pathNormal = {0, -1, 0};
            }
        });
        check(v.size() == 3 && v[0].first == Alert::TailRotor && v[1].first == Alert::Obstacle &&
                  v[2].first == Alert::TailRotor,
              "TAIL ROTOR stays; after 6 s an obstacle gets through, and only then", double(v.size()));
        v = spans(30, 1 / 40., [](Data& d, Radar&, double t) {
            d.engine = false;
            d.rpm = 0.8;
            if (t > 12) d.sys.ice = 0.4;
        });
        check(v.size() == 3 && v[1].first == Alert::Ice && v[2].first == Alert::EngineOut,
              "ENGINE OUT: not hidden by its own low rotor; a new fault gets its 6 s", double(v.size()));
        v = spans(200, 1 / 40., [&](Data& d, Radar&, double) {
            d.sys.temp = 1 + any(-0.02, 0.02);
            d.sys.ice = 0.25 + any(-0.03, 0.03);
        });
        check(v.size() < 16, "temperature and ice trembling at their limits for 200 s: changes on the screen",
              double(v.size()));
        Warner p;
        int shows = 0;
        Alert last = Alert::None;
        for (int i = 0; i < 40 * 300; ++i) {
            Data e = plain();
            e.flying = false;
            e.standing = true;
            e.vel = {};
            e.agl = 0;
            e.sys.fuel = 0.05;
            const Alert a = p.tick(1 / 40., e, r);
            shows += a != Alert::None && a != last;
            last = a;
        }
        check(shows == 1, "parked for 5 minutes with low fuel: told, times", shows);
    }
    {  // ten minutes with three lasting faults, with and without Warner
        for (int with = 1; with >= 0; --with) {
            Warner w;
            guide::Voice v;
            guide::Guide g;
            guide::Spot s;
            Radar r;
            std::map<std::string, std::vector<double>> said;
            double talk = 0, busy = 0;
            int clips = 0;
            const double dt = 1 / 40.;
            for (double t = 0; t < 600; t += dt) {
                Data d = plain();
                d.sys.hydraulics = 1;
                if (t > 3) d.sys.leak = true;
                if (t > 60) d.sys.fuel = 0.09;
                const Alert a = with ? w.tick(dt, d, r) : alert(d, r);
                busy += a != Alert::None ? dt : 0;
                const guide::Say c = v.tick(dt, a, d.agl, 0, true, g, s, true, t < talk, with && w.anew);
                if (c.clip) {
                    said[c.clip].push_back(t);
                    talk = t + 0.9;
                    ++clips;
                }
            }
            double least = 999;
            for (auto& [k, at] : said)
                for (size_t i = 1; i < at.size(); ++i) least = std::min(least, at[i] - at[i - 1]);
            check(least >= 60,
                  with ? "10 minutes, three lasting faults: the same is said again after at least, s"
                       : "  without Warner",
                  least);
            if (with) {
                check(said.size() == 3 && clips <= 13, "  all three said, clips in 10 minutes", clips);
                check(busy < 80, "  warning place taken for, s of 600", busy);
            }
        }
        Warner w;
        guide::Voice v;
        guide::Guide g;
        guide::Spot s;
        Radar r;
        int n = 0;
        for (double t = 0; t < 40; t += 0.025) {
            Data d = plain();
            d.sys.hydraulics = t < 10 || t > 20;
            const Alert a = w.tick(0.025, d, r);
            n += v.tick(0.025, a, 100, 0, true, g, s, true, false, w.anew).clip != nullptr;
        }
        check(n == 2, "repaired and broken again within a minute: said again, times", n);
        guide::Voice b;
        n = 0;
        for (double t = 0; t < 20; t += 0.025)
            n += b.tick(0.025, Alert::LowPower, 100, 0, true, g, s, true, t < 4).clip != nullptr;
        check(n == 1, "said after the clip that is playing, not lost", n);
        guide::Voice c;
        n = 0;
        for (double t = 0; t < 20; t += 0.025)
            n += c.tick(0.025, Alert::EngineFire, 100, 0, true, g, s, true, false).clip != nullptr;
        check(n == 3, "ENGINE FIRE is repeated every 8 s, times in 20 s", n);
    }
    {  // chimes: before the first announcement only, none on what needs a reaction at once
        guide::Guide g;
        guide::Spot s;
        const auto chimes = [&](Alert a, double T) {
            guide::Voice v;
            std::vector<std::string> out;
            for (double t = 0; t < T; t += 0.025)
                if (const guide::Say c = v.tick(0.025, a, 100, 0, true, g, s, true, false); c.clip)
                    out.push_back(c.chime ? c.chime : "");
            return out;
        };
        const auto fire = chimes(Alert::EngineFire, 15);
        check(fire.size() == 2 && fire[0] == "chime_warning" && fire[1].empty(), "engine fire: red chime once, said",
              double(fire.size()));
        const auto hot = chimes(Alert::EngineHot, 2);
        check(hot.size() == 1 && hot[0] == "chime_caution", "engine hot: amber chime, said", double(hot.size()));
        int late = 0;
        for (Alert a : {Alert::PullUp, Alert::Sink, Alert::Bank, Alert::Obstacle, Alert::Vortex, Alert::LowRotor})
            for (const std::string& c : chimes(a, 2)) late += !c.empty();
        check(!late, "pull up, sink rate and the like: no chime in the way", late);
    }
    {  // check height
        const auto sink = [&](double at, double from, double rate, double low, bool mute, double spot, Alert a) {
            guide::Voice v;
            guide::Guide g;
            guide::Spot s;
            v.checkAt = at;
            v.checkMute = mute;
            g.active = spot > 0;
            g.dist = spot;
            std::vector<double> said;
            double talk = 0;
            for (double t = 0; t < 40; t += 0.025) {
                const double h = std::max(low, from + rate * t);
                const guide::Say c = v.tick(0.025, a, h, h > low ? rate : 0, true, g, s, false, t < talk);
                if (c.clip) talk = t + (c.chime ? 1.3 : 0.5);
                if (c.clip && !std::strcmp(c.clip, "check_height")) said.push_back(h);
            }
            return said;
        };
        const auto n = [](const std::vector<double>& x) { return double(x.size()); };
        auto x = sink(40, 80, -2, 20, false, 0, Alert::None);
        check(x.size() == 2 && x[0] <= 40 && x[0] > 38, "sinking through 40 m: check height, at m",
              x.empty() ? 0 : x[0]);
        x = sink(40, 80, -2, 39, false, 0, Alert::None);
        check(x.size() == 1, "levelled off just below: not repeated, times", n(x));
        x = sink(100, 160, -5, 20, false, 0, Alert::None);
        check(x.size() == 2 && x[0] > 90, "also where a height is counted, first at m", x.empty() ? 0 : x[0]);
        check(sink(0, 80, -2, 0, false, 0, Alert::None).empty(), "set to 0: never", 0);
        check(sink(40, 5, 2, 0, false, 0, Alert::None).empty(), "climbing out: never", 0);
        check(sink(40, 80, -2, 0, true, 0, Alert::None).empty(), "engine-out help is talking: silent", 0);
        check(sink(40, 80, -2, 0, false, 200, Alert::None).empty(), "guided to a spot 200 m away: silent", 0);
        x = sink(40, 80, -2, 0, false, 1200, Alert::None);
        check(x.size() == 2, "waypoint still 1200 m away: said, times", n(x));
        check(sink(40, 80, -2, 0, false, 0, Alert::Sink).empty(), "sink rate is more urgent", 0);
    }
    {  // the rotor's tones
        guide::RotorTone r;
        const auto is = [&](bool flying, double rpm, const char* want) {
            const char* got = r.tick(flying, rpm);
            return want ? got && !std::strcmp(got, want) : !got;
        };
        check(is(true, 1, nullptr) && is(true, 0.89, "rotor_horn") && is(true, 0.95, nullptr), "rotor too slow: tone",
              1);
        check(is(true, 1.07, nullptr) && is(true, 1.08, "rotor_high") && is(true, 1.065, "rotor_high") &&
                  is(true, 1.05, nullptr),
              "rotor too fast: tone, without flicker", 1);
        check(is(false, 0.2, nullptr) && is(false, 1.09, nullptr), "on the ground: silent", 1);
    }
    {  // a wav for every warning
        std::string dir = __FILE__;
        dir = dir.substr(0, dir.find_last_of("/\\")) + "/../sounds/";
        int missing = 0, unlisted = 0;
        const std::set<std::string> listed(std::begin(guide::kClips), std::end(guide::kClips));
        std::vector<std::string> wavs(std::begin(guide::kClips), std::end(guide::kClips));
        for (const char* c : ColdStart::kClicks) wavs.push_back(c);
        for (const std::string& c : wavs) {
            FILE* f = std::fopen((dir + c + ".wav").c_str(), "rb");
            if (f)
                std::fclose(f);
            else {
                ++missing;
                std::printf("      no %s.wav\n", c.c_str());
            }
        }
        check(!missing, "every clip has its wav, missing", missing);
        for (int i = 1; i < kAlerts; ++i) {
            const Alert a = Alert(i);
            if (a == Alert::Lower || a == Alert::Climb || a == Alert::Descend ||
                a == Alert::Traffic)  // others speak for these
                continue;
            guide::Voice v;
            guide::Guide g;
            guide::Spot s;
            std::string said;
            for (int k = 0; k < 20; ++k)
                if (const guide::Say c = v.tick(0.025, a, 100, 0, true, g, s, true, false); c.clip) said = c.clip;
            if (!listed.count(said)) {
                ++unlisted;
                std::printf("      alert %d says '%s'\n", i, said.c_str());
            }
        }
        check(!unlisted, "every warning is spoken and in kClips, not so", unlisted);
    }
    {  // failing displays
        Data d = plain();
        d.sys.fuel = 0.5;
        d.sys.temp = 0.5;
        Radar r;
        r.works = true;
        Glass h;
        h.draw(d, r, 1920, 1080, 1, true);
        const size_t whole = h.ops.size();
        int fewer = 0, dials = 0, dark = 0, frames = 0, flips = 0;
        bool was = false;
        double sum = 0;
        d.sys.displays = 0.5;
        for (double t = 0; t < 60; t += 1 / 30.) {
            d.time = t;
            h.draw(d, r, 1920, 1080, 1, true);
            ++frames;
            const bool gone = h.ops.size() < whole / 8;
            fewer += h.ops.size() < whole * 0.98;
            dials += has(h, "NR");
            dark += gone;
            flips += gone && !was;
            was = gone;
            uint32_t bright = 0;  // whatever is written: nothing is dimmed on purpose there
            for (const Op& o : h.ops)
                if (o.text) bright = std::max(bright, o.rgba & 0xFF);
            sum += bright;
        }
        check(fewer > frames * 0.2 && fewer < frames * 0.9 && dark < frames * 0.05,
              "displays half gone: parts missing, share of the time", double(fewer) / frames);
        check(dials > frames * 0.65 && dials < frames * 0.9, "  one instrument is still there, share of the time",
              double(dials) / frames);
        check(sum / frames < 255 * 0.9 && sum / frames > 255 * 0.4, "  dimmed, on average to", sum / frames / 255);
        check(flips < 60, "  dark for a blink, times a minute", flips);
        Glass a, b;
        d.time = 17.35;
        a.draw(d, r, 1920, 1080, 1, true);
        b.draw(d, r, 1920, 1080, 1, true);
        bool same = a.ops.size() == b.ops.size();
        for (size_t i = 0; same && i < a.ops.size(); ++i) same = a.ops[i].rgba == b.ops[i].rgba;
        check(same, "  the same moment looks the same", same);
        const auto harmed = [&](double level) {  // share of the time that something is missing or clearly dimmer
            int n = 0, seen = 0;
            d.sys.displays = level;
            for (double t = 0; t < 60; t += 1 / 30.) {
                d.time = t;
                h.draw(d, r, 1920, 1080, 1, true);
                uint32_t bright = 0;
                for (const Op& o : h.ops)
                    if (o.text) bright = std::max(bright, o.rgba & 0xFF);
                ++n;
                seen += bright < 204 || h.ops.size() < whole * 0.98;
            }
            return double(seen) / n;
        };
        check(harmed(0.1) > 0.5, "  one second after they began to fail it shows, share of the time", harmed(0.1));
        d.sys.displays = 0.02;
        int told = 0;
        for (double t = 0; t < 10; t += 0.1)
            d.time = t, h.draw(d, r, 1920, 1080, 1, true), told += has(h, "DISPLAY FAIL");
        check(told > 70, "  and the crew messages say so, times in 100", told);
        d.sys.displays = 1;
        h.draw(d, r, 1920, 1080, 1, true);
        check(h.ops.size() == 4 && !has(h, "NR"), "displays gone: only the frames and their glass",
              double(h.ops.size()));
        d.engine = false;
        h.draw(d, r, 1920, 1080, 1, true);
        check(has(h, "ENGINE OUT") && !has(h, "NR"), "  but warnings still come", double(h.ops.size()));
    }
    {  // radar out, wind, gauges
        Data d = plain();
        Radar r;
        r.works = true;
        for (int k = 0; k < 72; ++k)
            r.slot[k] = {d.pos + V3{std::sin(k * 5 * kDeg), std::cos(k * 5 * kDeg), 0} * 150.0, true, 0.1};
        d.traffic = {{d.pos + V3{90, 60, 24}, 0, 1}};
        d.sys.radarOut = true;
        Glass h;
        h.draw(d, r, 1920, 1080, 1, true);
        const size_t n = h.ops.size();
        r.works = false;
        for (auto& e : r.slot) e.hit = false;
        Glass g;
        g.draw(d, r, 1920, 1080, 1, true);
        check(has(h, "RADAR OUT") && has(h, "+24") && n == g.ops.size(), "RADAR OUT: no echoes, traffic stays",
              double(n));
        const auto lean = [&](V3 wind, double head) {
            Data e = plain();
            Radar q;
            e.m.turn({0, 0, -head * kDeg});
            e.sys.wind = wind;
            Glass w;
            w.draw(e, q, 1920, 1080, 1, true);
            double up = 0, all = 0;
            const double cy = Glass::kBottom - Glass::kLeftH + Glass::kFrame + 325,
                         cx = Glass::kEdge + Glass::kFrame + 23;
            for (const Op& o : w.ops)
                if (!o.text && o.rgba == Glass::gWhite) {
                    const Box b = boxOf(o, 1920, 1080);
                    const double x = (b.x0 + b.x1) / 2 - cx, y = (b.y0 + b.y1) / 2 - cy,
                                 area = (b.x1 - b.x0) * (b.y1 - b.y0);
                    if (std::hypot(x, y) < 16) up -= y * area, all += area;
                }
            return all > 0 ? up / all : 99;
        };
        check(lean({0, -8, 0}, 0) < -1 && lean({0, -8, 0}, 0) > -90, "headwind: the arrow points down, at you",
              lean({0, -8, 0}, 0));
        check(lean({0, -8, 0}, 180) > 1 && lean({0, -8, 0}, 180) < 90, "  turned round, a tailwind: up",
              lean({0, -8, 0}, 180));
        check(lean({0.7, 0, 0}, 0) == 99, "  under 1 m/s: no arrow", 0);
        const auto colour = [&](double fuel, double temp, const char* s) -> uint32_t {
            Data e = plain();
            e.sys.fuel = fuel;
            e.sys.temp = temp;
            Radar q;
            Glass k;
            k.draw(e, q, 1920, 1080, 1, true);
            for (const Op& o : k.ops)
                if (o.str == s) return o.rgba;
            return 0;
        };
        check(colour(0.5, 0.3, "50 %") == Glass::gGreen && colour(0.15, 0.3, "15 %") == Glass::gYellow &&
                  colour(0.07, 0.3, "7 %") == Glass::gRed,
              "fuel: green, yellow under 20 %, red under 8 %", 1);
        check(colour(0.5, 0.8, "691 °C") == Glass::gGreen && colour(0.5, 0.95, "766 °C") == Glass::gYellow &&
                  colour(0.5, 1.1, "841 °C") == Glass::gRed && colour(0.5, 0, "15 °C") == Glass::gGreen,
              "temperature in degrees Celsius: yellow over 741, red over the red line at 791", 1);
    }
    {  // the pictures: there in every size, and drawn as large as they are
        std::string dir = __FILE__;
        dir = dir.substr(0, dir.find_last_of("/\\")) + "/../images/";
        int wrong = 0;
        for (int size = 0; size < kImageSizes; ++size)
            for (const auto& i : kImages) {
                const double k = size == 0 ? 1 : size == 1 ? 4 / 3. : 2;
                unsigned char b[24] = {};
                FILE* f = std::fopen((dir + i.name + "_" + std::to_string(size) + ".png").c_str(), "rb");
                if (f) {
                    if (std::fread(b, 1, 24, f) != 24) b[0] = 0;
                    std::fclose(f);
                }
                const int w = b[18] << 8 | b[19], h = b[22] << 8 | b[23];
                if (b[1] != 'P' || std::fabs(w - i.w * k) > 0.6 || std::fabs(h - i.h * k) > 0.6) {
                    ++wrong;
                    std::printf("      %s_%d.png\n", i.name, size);
                }
            }
        check(!wrong, "a picture for everything round, in three sizes, missing or of the wrong size", wrong);
    }
    {  // running landings
        const auto land = [](V3 v, bool running, V3 nose) {
            guide::Judge j;
            for (int i = 0; i < 400; ++i) j.tick(0.03, false, 12.6 - i * 0.03, {v.x, v.y, -0.6}, -1, running, nose);
            for (int i = 0; i < 400; ++i)
                if (j.tick(0.03, true, 0, i < 200 ? V3{v.x, v.y, 0} * ((200 - i) / 200.0) : V3{}, -1, running, nose))
                    return j.last.points;
            return -1;
        };
        check(land({0, 15, 0}, false, {0, 1, 0}) < 5, "rolling on at 54 km/h with nothing wrong: points",
              land({0, 15, 0}, false, {0, 1, 0}));
        check(land({0, 15, 0}, true, {0, 1, 0}) == 100 && land({15, 0, 0}, true, {1, 0, 0.1}) == 100,
              "  with a broken tail rotor: points", land({0, 15, 0}, true, {0, 1, 0}));
        check(land({4, 15, 0}, true, {0, 1, 0}) < 70, "  but 4 m/s sideways still count",
              land({4, 15, 0}, true, {0, 1, 0}));
        check(land({0, -5, 0}, true, {0, 1, 0}) < 60, "  and so does rolling backwards",
              land({0, -5, 0}, true, {0, 1, 0}));
    }
    {  // the start panel: every moment of a start, a hot one and a shutdown, in all sizes and with the longest key names
        int out = 0, cross = 0, left = 0, frames = 0, blind = 0;
        std::set<std::string> which;
        for (const auto& [H, wide, scale] : {std::tuple{1080., 16 / 9., 1.},
                                             {1440., 16 / 9., 0.8},
                                             {1080., 4 / 3., 1.6},
                                             {720., 16 / 9., 0.8},
                                             {2160., 21 / 9., 1.}})
            for (const char* key : {"Page Up", "Scroll Lock", "X"})
                for (int kind = 0; kind < 3; ++kind) {
                    ColdStart c;
                    if (kind == 2)
                        c.shutDown(1, 0.4);
                    else
                        c.begin();
                    double hurry = 0;
                    for (double t = 0; t < 45; t += 0.25) {
                        ColdStart::In in;
                        in.dt = 0.25;
                        hurry += 0.25;
                        in.press = c.next() >= 0 ? std::fmod(t, 1) == 0 : kind == 1 && hurry > 6 && (hurry = 0, true);
                        c.tick(in);
                        Data d;
                        d.standing = true;
                        d.time = t;
                        d.sys.temp = c.temp;
                        d.dark = !c.power();
                        d.start = startOf(c, key);
                        Glass g;
                        const double W = H * wide, one = H / 1080, S = std::min(one * scale, 1.2 * one);
                        g.draw(d, Radar(), W, H, scale, true);
                        if (d.start.on != has(g, "BATTERY")) ++blind;
                        ++frames;
                        if (!d.start.on) continue;
                        const double x0 = W / 2 - StartPanel::kWide / 2 * S, x1 = W - x0,
                                     y0 = (Glass::kBottom + 12) * one, y1 = y0 + StartPanel::kHigh * S;
                        if (y1 > H - 20 * one) ++left;
                        std::vector<Box> words;
                        bool display = false;
                        for (const Op& o : g.ops) {
                            const Box b = boxOf(o, W, H);
                            display |= o.img == BezelLeft;  // the panel comes first, then the displays
                            if (display) {
                                if (b.x0 < x1 && b.x1 > x0 && b.y1 > y0 + 1 && b.y0 < y1)
                                    ++out, which.insert("display");
                                continue;
                            }
                            if (b.y0 < y0 - 1) ++out, which.insert("above " + o.str);
                            if (b.x0 < x0 - 1 || b.x1 > x1 + 1 || b.y1 > y1 + 1) ++out, which.insert(o.str);
                            if (o.text) words.push_back(b);
                        }
                        for (size_t a = 0; a < words.size(); ++a)
                            for (size_t q = a + 1; q < words.size(); ++q)
                                if (words[a].x0 < words[q].x1 && words[q].x0 < words[a].x1 &&
                                    words[a].y0 < words[q].y1 && words[q].y0 < words[a].y1)
                                    ++cross, which.insert(words[a].s + " / " + words[q].s);
                    }
                }
        for (const std::string& s : which) std::printf("      %s\n", s.c_str());
        check(!out && !left, "start panel, every moment: outside its plate or the window", out + left);
        check(!cross, "  texts over each other", cross);
        check(!blind && frames > 2000, "  there while it is needed, also in the dark, and gone after", blind);
    }
    std::printf(bad ? "%d FAILED\n" : "all passed\n", bad);
    return bad != 0;
}
