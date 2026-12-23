// Offline checks of the display and the voice with damage, fuel and weather.
#include <cstdio>
#include <map>
#include <random>
#include <set>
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
static bool has(const Hud& h, const char* s) {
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
    {  // everything stays in its panel, the middle stays free, texts don't run into each other
        int out = 0, middle = 0, cross = 0, crossLeft = 0, box = 0;
        std::set<std::string> which;
        int most = 0;
        for (int i = 0; i < 4000; ++i) {
            Data d;
            Radar r;
            wild(d, r);
            sys::Status& s = d.sys;
            if (coin(0.8))
                s.fuel = coin(0.3)   ? any(0, 0.1)
                         : coin(0.1) ? 1
                                     : any(0, 1),
                s.fuelMinutes = coin(0.2)   ? -1
                                : coin(0.1) ? 5000
                                            : any(0, 130);
            if (coin(0.8)) s.temp = any(0, 1.6);
            s.leak = coin(0.4);
            s.refuelling = coin(0.2);
            s.fire = coin(0.2);
            if (s.fire && coin(0.7)) s.fireLeft = any(0, 60);
            s.flameout = coin(0.1);
            s.powerLost = coin(0.3) ? any(0, 1) : 0;
            s.hydraulics = coin(0.4) ? any(0, 1) : 0;
            s.gearbox = coin(0.3) ? any(0, 1) : 0;
            s.blade = coin(0.3) ? any(0, 1) : 0;
            s.ice = coin(0.3) ? any(0, 1) : 0;
            s.pedalsStuck = coin(0.3);
            s.wind = {any(-30, 30), any(-30, 30), 0};
            s.radarOut = coin(0.2);
            s.birdHit = coin(0.1) ? 1 : 99;
            s.displays = coin(0.2) ? any(0, 1.1) : 0;
            d.tail = coin(0.8);
            d.engine = coin(0.9);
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
                d.cue = "LOWER COLLECTIVE";
                d.note = "NOSE TO THE AMBER MARKS";
            }
            static constexpr double sizes[][2] = {{1080, 1},   {1440, 1},   {1440, 1.6},
                                                  {1080, 1.6}, {1440, 0.7}, {2160, 0.5}};
            const double H = sizes[i % 6][0], W = H * 16 / 9, one = H / 1080, S = one * sizes[i % 6][1];
            Hud h;
            h.draw(d, r, W, H, sizes[i % 6][1], true);
            {
                Data e = d;
                e.sys = {};
                e.engine = e.tail = e.boom = true;
                Hud p;
                p.draw(e, r, W, H, sizes[i % 6][1], true);
                most = std::max(most, int(h.ops.size()) - int(p.ops.size()));
            }
            const double edge = Hud::kEdge * one, lx = edge, lx1 = edge + Hud::kWide * S, ly1 = Hud::kBottom * one,
                         ly = ly1 - (Hud::kFootH + Hud::kHigh + Hud::kHead + 56) * S, rx1 = W - edge,
                         rx = rx1 - Hud::kRight * S, cx = rx1 - 98 * S,
                         cy = 487 * one - (Hud::kRightTop + Hud::kRightEnd) / 2 * S, wy = 508 * one - 281 * S;
            std::vector<Box> words, leftWords;
            for (const Op& o : h.ops) {
                const Box b = boxOf(o, W, H);
                const double e = 3 + 4 * S;
                const auto in = [&](double x0, double y0, double x1, double y1) {
                    return b.x0 > x0 - e && b.x1 < x1 + e && b.y0 > y0 - e && b.y1 < y1 + e;
                };
                const bool l = in(lx, ly, lx1, ly1),
                           rr = in(rx, cy + (Hud::kRightTop - 8) * S, rx1 + 8 * S, cy + Hud::kRightEnd * S),
                           w = in(W / 2 - 200 * S, wy - 22 * S, W / 2 + 200 * S, wy + 22 * S);
                if (!l && !rr && !w) {
                    ++out;
                    which.insert(o.text ? o.str : "rect");
                }
                if (b.x1 > W * 0.35 && b.x0 < W * 0.65 && b.y1 > wy + 30 * S && !l) ++middle;
                if (o.text && (o.rgba >> 8 != kCoal >> 8) && rr && b.y0 > cy + 100 * S) words.push_back(b);
                if (o.text && l && (b.y0 > ly1 - Hud::kFootH * S || b.y1 < ly + (56 + Hud::kHead) * S))
                    leftWords.push_back(b);
            }
            for (size_t a = 0; a < words.size(); ++a)
                for (size_t c = a + 1; c < words.size(); ++c) {
                    const Box &p = words[a], &q = words[c];
                    if (p.x0 < q.x1 && q.x0 < p.x1 && p.y0 < q.y1 && q.y0 < p.y1) {
                        ++cross;
                        which.insert(p.s + " / " + q.s);
                    }
                }
            for (size_t a = 0; a < leftWords.size(); ++a)
                for (size_t c = a + 1; c < leftWords.size(); ++c) {
                    const Box &p = leftWords[a], &q = leftWords[c];
                    if (p.x0 < q.x1 && q.x0 < p.x1 && p.y0 < q.y1 && q.y0 < p.y1) {
                        ++crossLeft;
                        which.insert(p.s + " / " + q.s);
                    }
                }
            for (const Box& p : words)
                if (p.y0 > cy + 279 * S && p.x1 > cx - 3 * S) {
                    ++box;
                    which.insert(p.s + " in the stick box");
                }
        }
        for (const std::string& s : which) std::printf("      %s\n", s.c_str());
        check(!out, "4000 wild states, six sizes: drawn outside the panels and the warning place", out);
        check(!middle, "  in the middle of the screen", middle);
        check(!cross, "  right panel, engine and below: texts over each other", cross);
        check(!crossLeft, "  left panel, compass and the figures below: texts over each other", crossLeft);
        check(!box, "  words of the list in the stick's box", box);
        check(most < 150, "  more things to draw than with nothing wrong, at most", most);
    }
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
            const double lx = Hud::kEdge * one, ly = Hud::kBottom * one, rx = W - Hud::kEdge * one,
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
            Hud h;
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
        Hud h;
        h.draw(d, r, 1920, 1080, 1, true);
        int n = 0;
        for (const Op& o : h.ops) n += o.str == "HYDRAULICS";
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
    {  // a wav for every warning
        std::string dir = __FILE__;
        dir = dir.substr(0, dir.find_last_of("/\\")) + "/../sounds/";
        int missing = 0, unlisted = 0;
        const std::set<std::string> listed(std::begin(guide::kClips), std::end(guide::kClips));
        for (const char* c : guide::kClips) {
            FILE* f = std::fopen((dir + c + ".wav").c_str(), "rb");
            if (f)
                std::fclose(f);
            else {
                ++missing;
                std::printf("      no %s.wav\n", c);
            }
        }
        check(!missing, "every clip has its wav, missing", missing);
        for (int i = 1; i < kAlerts; ++i) {
            const Alert a = Alert(i);
            if (a == Alert::Lower || a == Alert::Climb || a == Alert::Descend || a == Alert::Traffic) continue;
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
        Hud h;
        h.draw(d, r, 1920, 1080, 1, true);
        const size_t whole = h.ops.size();
        int fewer = 0, dark = 0, frames = 0, flips = 0;
        bool was = false;
        double sum = 0;
        d.sys.displays = 0.5;
        for (double t = 0; t < 60; t += 1 / 30.) {
            d.time = t;
            h.draw(d, r, 1920, 1080, 1, true);
            ++frames;
            const bool gone = h.ops.size() < whole / 8;
            fewer += h.ops.size() < whole * 0.98;
            dark += gone;
            flips += gone && !was;
            was = gone;
            sum += h.ops.empty() ? 0 : h.ops[0].rgba & 0xFF;
        }
        check(fewer > frames * 0.2 && fewer < frames * 0.7 && dark < frames * 0.05,
              "displays half gone: parts missing, share of the time", double(fewer) / frames);
        check(sum / frames < 255 * 0.9 && sum / frames > 255 * 0.4, "  dimmed, on average to", sum / frames / 255);
        check(flips < 60, "  dark for a blink, times a minute", flips);
        Hud a, b;
        d.time = 17.35;
        a.draw(d, r, 1920, 1080, 1, true);
        b.draw(d, r, 1920, 1080, 1, true);
        bool same = a.ops.size() == b.ops.size();
        for (size_t i = 0; same && i < a.ops.size(); ++i) same = a.ops[i].rgba == b.ops[i].rgba;
        check(same, "  the same moment looks the same", same);
        d.sys.displays = 1;
        h.draw(d, r, 1920, 1080, 1, true);
        check(h.ops.empty(), "displays gone: nothing drawn", double(h.ops.size()));
        d.engine = false;
        h.draw(d, r, 1920, 1080, 1, true);
        check(has(h, "ENGINE OUT") && h.ops.size() == 7, "  but warnings still come", double(h.ops.size()));
    }
    {  // radar out, wind, gauges
        Data d = plain();
        Radar r;
        r.works = true;
        for (int k = 0; k < 72; ++k)
            r.slot[k] = {d.pos + V3{std::sin(k * 5 * kDeg), std::cos(k * 5 * kDeg), 0} * 150.0, true, 0.1};
        d.traffic = {{d.pos + V3{90, 60, 24}, 0, 1}};
        d.sys.radarOut = true;
        Hud h;
        h.draw(d, r, 1920, 1080, 1, true);
        const size_t n = h.ops.size();
        r.works = false;
        for (auto& e : r.slot) e.hit = false;
        Hud g;
        g.draw(d, r, 1920, 1080, 1, true);
        check(has(h, "RADAR OUT") && has(h, "+24") && n == g.ops.size(), "RADAR OUT: no echoes, traffic stays",
              double(n));
        const auto lean = [&](V3 wind, double head) {
            Data e = plain();
            Radar q;
            e.m.turn({0, 0, -head * kDeg});
            e.sys.wind = wind;
            Hud w;
            w.draw(e, q, 1920, 1080, 1, true);
            double up = 0, all = 0;
            const double cy = Hud::kBottom - Hud::kFootH / 2, cx = Hud::kEdge + Hud::kWide / 2 + 97;
            for (const Op& o : w.ops)
                if (!o.text && o.rgba == kInk) {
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
            Hud k;
            k.draw(e, q, 1920, 1080, 1, true);
            for (const Op& o : k.ops)
                if (o.str == s && o.rgba >> 8 != kCoal >> 8) return o.rgba;
            return 0;
        };
        check(
            colour(0.5, 0.3, "50 %") == kInk && colour(0.15, 0.3, "15 %") == kAmber && colour(0.07, 0.3, "7 %") == kRed,
            "fuel: white, amber under 20 %, red under 8 %", 1);
        check(colour(0.5, 0.8, "80 %") == kInk && colour(0.5, 0.95, "95 %") == kAmber &&
                  colour(0.5, 1.1, "110 %") == kRed,
              "temperature: amber over 90 %, red over the red line", 1);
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
    std::printf(bad ? "%d FAILED\n" : "all passed\n", bad);
    return bad != 0;
}
