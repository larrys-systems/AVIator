// AVIator's flight display. No game code: it gets the numbers and a list to draw into, so tools/hud_preview.cpp can
// render it to a picture. Everything needed to fly on instruments alone: attitude, speed, height, heading, climb,
// drift, what's around you, and the way to the waypoint.
//
// ViceHook draws upright rectangles, pictures and text. A slanted line is made of thin slices, cut at whole pixels
// along its length and placed at fractions of a pixel across it, which its anti-aliasing turns into a smooth line.
#pragma once
#include <cstdio>
#include <cstring>
#include <initializer_list>
#include <iterator>
#include <optional>
#include <string>
#include <vector>
#include "systems/systems.h"

namespace hud {
using fl::clamp;
using fl::kDeg;
using fl::M3;
using fl::V3;

struct Op {  // 0..1 of the window; text size in h. img: a picture (Img), only the alpha of rgba counts
    bool text;
    float x, y, w, h;
    uint32_t rgba;
    int align;
    std::string str;
    int img = -1;
};

// Echoes from level rays around the helicopter, one slot per 5 degrees of compass, kept as places in the world.
struct Radar {
    static constexpr int kSlots = 72;
    static constexpr double kRange = 300;
    struct Echo {
        V3 at;
        bool hit = false;
        double age = 99;
    } slot[kSlots];
    bool works = false;      // the probes have answered sensibly
    double pathHit = -1;     // metres to whatever is ahead on the flight path, -1 nothing
    V3 pathNormal{0, 0, 0};  // which way that surface faces, zero if unknown
    void tick(double dt) {
        for (Echo& e : slot) e.age += dt;
    }
};

// Braking needed, m/s2, to meet a surface at an acceptable 3 m/s: flat ground and a wall are judged alike.
inline double braking(double closing, double dist) {
    return closing <= 3 ? 0 : (closing * closing - 9) / (2 * std::max(dist, 0.5));
}
inline double brakingAhead(const Radar& r, V3 vel) {
    const double v = fl::len(vel);
    if (!r.works || r.pathHit < 0 || v < 8) return 0;
    V3 n = r.pathNormal;
    const double l = fl::len(n);
    n = l > 0.9 && l < 1.1 ? n * (1 / l) : vel * (-1 / v);
    if (fl::dot(n, vel) > 0) n = n * -1;
    const double closing = -fl::dot(n, vel),
                 wall = std::sqrt(std::max(0.0, 1 - n.z * n.z));  // walls: keep the rotor clear
    return braking(closing, r.pathHit * closing / v - 6 * wall);
}

// Warnings. The order is not the order of urgency (that's alert()), but red ones come before Obstacle and lasting ones
// after Traffic.
enum class Alert {  // from Gearbox on: they last, worst first
    None,
    PullUp,
    Lower,
    Climb,
    Descend,
    MainRotor,
    EngineFire,
    EngineOut,
    FuelOut,
    TailRotor,
    LowRotor,
    Vortex,
    Obstacle,
    Sink,
    Bank,
    TailSpin,
    Overspeed,
    Traffic,
    BirdStrike,
    Gearbox,
    RotorDamage,
    Hydraulics,
    EngineHot,
    LowPower,
    FuelLeak,
    LowFuel,
    Pedals,
    Ice,
    kCount
};
constexpr int kAlerts = int(Alert::kCount), kFirstLasting = int(Alert::Gearbox);
constexpr bool red(Alert a) {
    return a < Alert::Obstacle;
}
constexpr bool lasting(Alert a) {
    return int(a) >= kFirstLasting && a < Alert::kCount;
}
struct Problem {  // stage: 1 on .. 3 as bad as it gets
    Alert what;
    int stage;
};

struct Data {
    sys::Status sys;  // damage, fuel, weather
    std::optional<Alert> warning;
    std::vector<Problem> problems;  // from Warner. Without it: alert() and problems()
    M3 m;
    V3 pos, vel;
    double agl = 0;  // skids to whatever is below
    double vne = 70, g = 1, torque = 0, rpm = 1, vrs = 0, slip = 0;
    double collective = 0.5, pitch = 0, roll = 0, yaw = 0;
    bool flying = false;  // our physics are at work, so the engine figures mean something
    bool rotor = true;    // false: the main rotor is gone
    bool engine = true, tail = true, boom = true, wpt = false;  // boom: false when the whole tail is gone
    V3 wptAt;
    double time = 0;
    int hover = 0;          // auto hover: 0 off, 1 braking or moving to your stick, 2 over its spot
    bool dark = false;      // no electricity: nothing to see
    bool standing = false;  // on its skids, so the game has the engine: rpm is worked out, not simulated
    // Landing guidance (guide.h). wptAt.z is only meaningful with spotKnown.
    bool guided = false, spotKnown = false, over = false;
    double wantAlt = 0, wantSpeed = 0;
    std::string cue, note;
    bool cueGood = false;
    // Gliding without an engine (autorot.h). speed: where the tape should be, 0 no matter; reach, drift: how far it
    // goes, and the wind's part of it.
    struct Glide {  // lower: the lever is up and eats the rotor
        bool on = false, lower = false, slow = false;
        double speed = 0, pitch = 0, reach = 0;
        V3 drift;
    } glide;
    struct Start {  // the engine is started or stopped by hand: start_panel.h
        bool on = false, stopping = false, ready = false;
        bool at[4] = {};                 // battery, starter, fuel, throttle: where they stand
        int next = -1;                   // the one to move now, -1 wait
        double progress = -1, mark = 0;  // 0..1 of what is waited for, and where it is enough. -1, 0 none
        std::string key, say, note, why;
    } start;
    std::string result, resultNote;
    bool resultGood = false;  // after a landing
    // Other aircraft (traffic.h). level: 0 around, 1 near, 2 "traffic", 3 collision course
    struct Blip {
        V3 pos;
        double vz = 0;
        int level = 0;
    };
    std::vector<Blip> traffic;
    int avoid = 0;
    std::string trafficText;  // avoid: +1 climb, -1 descend
};

// How bad a lasting condition is, 0 not there .. 3. was: what it was before; it goes back later than it came, so
// nothing flickers at a limit.
inline int stage(const Data& d, Alert a, int was = 0) {
    const sys::Status& s = d.sys;
    const auto of = [&](double v, double one, double two, double three, double slack) {
        const double at[] = {one, two, three};
        int n = 0;
        for (int i = 0; i < 3; ++i)
            if (v > at[i] - (was > i ? slack : 0)) n = i + 1;
        return n;
    };
    switch (a) {
        case Alert::Gearbox: return of(s.gearbox, 0.02, 0.5, 0.8, 0.01);
        case Alert::RotorDamage: return of(s.blade, 0.02, 0.5, 0.8, 0.01);
        case Alert::Hydraulics: return of(s.hydraulics, 0.02, 0.5, 0.8, 0.01);
        case Alert::EngineHot: return s.fire ? 0 : of(s.temp, 1, 1.12, 1.25, 0.03);
        case Alert::LowPower:
            return s.powerLost > 0.95 || s.flameout || !d.engine ? 0 : of(s.powerLost, 0.15, 0.4, 0.7, 0.04);
        case Alert::FuelLeak: return s.leak && !s.flameout;
        case Alert::LowFuel:
            return s.fuel < 0 || s.refuelling || (s.flameout && d.flying) ? 0 : of(-s.fuel, -0.10, -0.05, -0.02, 0.01);
        case Alert::Pedals: return s.pedalsStuck && d.tail ? 2 : 0;
        case Alert::Ice: return of(s.ice, 0.25, 0.5, 0.75, 0.05);
        default: return 0;
    }
}
inline Alert emergency(const Data& d) {  // on until the end of the flight, most of them
    if (d.flying && !d.rotor) return Alert::MainRotor;
    if (d.sys.fire) return Alert::EngineFire;
    if (d.flying && d.sys.flameout) return Alert::FuelOut;
    if (d.flying && (!d.engine || d.sys.powerLost > 0.95)) return Alert::EngineOut;
    if (d.flying && !d.tail) return Alert::TailRotor;
    return Alert::None;
}
inline double surfaceAhead(const Data& d, const Radar& radar) {
    if (d.glide.on && !(fl::len(radar.pathNormal) > 0.9 && std::fabs(radar.pathNormal.z) < 0.5))
        return 0;  // gliding, the ground is where you're going: only walls count
    return d.sys.radarOut ? 0 : brakingAhead(radar, d.vel);
}
inline Alert danger(const Data& d, const Radar& radar) {  // what the flying itself leads to: here and gone
    const double sink = braking(-d.vel.z, d.agl), ahead = surfaceAhead(d, radar),
                 bank = std::fabs(std::atan2(-d.m.r.z, d.m.u.z)) / kDeg;
    if (d.flying && (d.glide.on ? d.glide.slow : d.rpm < 0.85)) return Alert::LowRotor;
    if (d.vrs > 0.25) return Alert::Vortex;  // early: there is about a second before it bites
    if (ahead > 5) return Alert::Obstacle;
    if (sink > 4.5 && !d.glide.on) return Alert::Sink;
    if (d.slip > 0.3) return Alert::TailSpin;  // early, while the pedal still holds it
    if (bank > 65 && !d.standing) return Alert::Bank;
    return Alert::None;
}
inline Alert atOnce(const Data& d, const Radar& radar) {  // seconds left
    if ((!d.glide.on && braking(-d.vel.z, d.agl) > 8) || surfaceAhead(d, radar) > 9)
        return Alert::PullUp;  // gliding, "pull up" at the wrong moment costs you the rotor: autorot.h says when
    if (d.glide.lower) return Alert::Lower;
    return d.avoid ? d.avoid > 0 ? Alert::Climb : Alert::Descend : Alert::None;
}
inline Alert leastUrgent(const Data& d) {
    return fl::len(d.vel) > d.vne ? Alert::Overspeed : !d.trafficText.empty() ? Alert::Traffic : Alert::None;
}

// One warning at a time, the most urgent of everything that is true now. Warner decides when it is worth showing.
inline Alert alert(const Data& d, const Radar& radar) {
    for (const Alert a : {atOnce(d, radar), emergency(d), danger(d, radar)})
        if (a != Alert::None) return a;
    if (d.sys.birdHit < 4) return Alert::BirdStrike;
    for (int i = kFirstLasting; i < kAlerts; ++i)
        if (stage(d, Alert(i))) return Alert(i);
    return leastUrgent(d);
}

// Everything that is broken or running out, worst first. was: the stages of the last time, by Alert.
inline std::vector<Problem> problems(const Data& d, const int* was = nullptr) {
    std::vector<Problem> all;
    if (d.flying && !d.rotor) all.push_back({Alert::MainRotor, 3});
    if (d.sys.fire) all.push_back({Alert::EngineFire, 3});
    if (d.flying && d.sys.flameout)
        all.push_back({Alert::FuelOut, 3});
    else if (d.flying && d.rotor && (!d.engine || d.sys.powerLost > 0.95))
        all.push_back({Alert::EngineOut, 3});
    if (d.flying && !d.tail) all.push_back({Alert::TailRotor, 3});
    for (int worst = 3; worst > 0; --worst)
        for (int i = kFirstLasting; i < kAlerts; ++i)
            if (stage(d, Alert(i), was ? was[i] : 0) == worst) all.push_back({Alert(i), worst});
    return all;
}

// The warning to show and say now. A lasting condition has the place for 6 s when it begins or gets worse, and one of
// them comes back every minute, in turn; the rest of the time it's only in the list on the right panel.
class Warner {
public:
    static constexpr double kShow = 6, kRemind = 60;
    bool anew = false;  // this tick a lasting condition comes up for the first time: for the voice

    // Once a frame. Also fills in d.warning and d.problems for the display.
    Alert tick(double dt, Data& d, const Radar& radar) {
        since_ += dt;
        hold_ -= dt;
        anew = false;
        bool waiting = false;
        for (int i = kFirstLasting; i < kAlerts; ++i) {
            Item& k = item_[i];
            stage_[i] = stage(d, Alert(i), stage_[i]);
            k.age += dt;
            if (!stage_[i]) {
                k.left = 0;
                if ((k.gone += dt) > 3) k.told = 0, k.begun = false;
                continue;
            }
            k.gone = 0;
            if (stage_[i] > k.told) {
                k.begun |= !k.told;
                k.told = stage_[i];
                k.left = kShow;
            }
            waiting |= k.left > 0;
        }
        const Alert e = emergency(d);
        if (!waiting && since_ >= kRemind && e == Alert::None && !d.standing) {  // the one not seen for longest
            Item* next = nullptr;
            for (int i = kFirstLasting; i < kAlerts; ++i)
                if (stage_[i] && (!next || item_[i].age > next->age)) next = &item_[i];
            if (next) next->left = kShow;
        }
        const Alert a = pick(dt, d, radar, e);
        d.warning = a;
        d.problems = problems(d, stage_);
        return a;
    }
    void reset() { *this = Warner(); }

private:
    struct Item {  // age: since it was last shown
        double left = 0, age = 0, gone = 0;
        int told = 0;
        bool begun = false;
    } item_[kAlerts];
    int stage_[kAlerts] = {};
    double since_ = 0, seen_ = 0, hold_ = 0;
    Alert emergency_ = Alert::None, through_ = Alert::None;

    Alert pick(double dt, const Data& d, const Radar& radar, Alert e) {
        if (e != emergency_) {
            emergency_ = e;
            seen_ = 0;
            hold_ = 0;
        }
        if (const Alert a = atOnce(d, radar); a != Alert::None) return a;
        Alert now = danger(d, radar);
        if (e != Alert::None) {  // once it has been read, what the flying leads to gets through
            if (seen_ < kShow) {
                seen_ += dt;
                return e;
            }
            if (now == Alert::LowRotor && !d.glide.on && e != Alert::TailRotor && e != Alert::EngineFire &&
                e != Alert::MainRotor)
                now = Alert::None;  // of course it is
            if (now != Alert::None) {
                through_ = now;
                hold_ = 0.8;
            } else if (hold_ > 0)
                now = through_;
        }
        if (now != Alert::None) return now;
        if (d.sys.birdHit < 4) return Alert::BirdStrike;
        for (int i = kFirstLasting; i < kAlerts; ++i)
            if (Item& k = item_[i]; k.left > 0) {
                if (k.left == kShow) since_ = 0;
                k.left -= dt;
                k.age = 0;
                anew = k.begun;
                k.begun = false;
                return Alert(i);
            }
        return e != Alert::None ? e : leastUrgent(d);
    }
};

constexpr uint32_t kInk = 0xF6F3EEFF, kDim = 0xF6F3EE8C, kCoal = 0x211F28FF, kMint = 0x6BE3CCFF, kAmber = 0xFFB83DFF;

// Pictures for what upright rectangles can't draw: images/<name>_<size>.png, from tools/make_images.py and render_switches.py. w and h: in a window
// 1080 high.
enum Img {
    BezelLeft,
    BezelRight,
    SheenLeft,
    SheenRight,
    DialRotor,
    DialTorque,
    DialTemp,
    Hub,
    Scope,
    StartPlate,
    LampOff,
    LampGreen,
    LampAmber,
    ToggleOff,
    ToggleOn,
    GuardOff,
    GuardOn,
    KnobIdle,
    KnobFly,
    kImgs
};
constexpr struct {
    const char* name;
    double w, h;
} kImages[] = {{"bezel_left", 392, 420}, {"bezel_right", 248, 476}, {"sheen_left", 392, 420}, {"sheen_right", 248, 476},
               {"dial_rotor", 72, 72},   {"dial_torque", 72, 72},   {"dial_temp", 72, 72},    {"hub", 14, 14},
               {"scope", 176, 176},      {"start_plate", 480, 214}, {"lamp_off", 96, 24},     {"lamp_green", 96, 24},
               {"lamp_amber", 96, 24},   {"toggle_off", 52, 72},    {"toggle_on", 52, 72},    {"guard_off", 52, 84},
               {"guard_on", 52, 84},     {"knob_idle", 64, 64},     {"knob_fly", 64, 64}};
static_assert(std::size(kImages) == kImgs);
constexpr int kImageSizes = 3;

// What the flight display (hud_glass.h) draws with: shapes, pictures and text around a middle, and displays that fail.
class Canvas {
public:
    std::vector<Op> ops;
    double shade = 1;
    bool showAlerts = true;  // from the menu: panel darkness, warnings on screen
    int imageSize = 0;       // which of the three sizes of the pictures fits, after draw()

protected:
    double W = 1920, H = 1080, S = 1, cx = 0, cy = 0;
    bool near_ = false, close_ = false, windy_ = false;
    V3 wind_;
    double felt_ = -1;
    struct P {
        double x, y;
    };

    // ---- failing displays: everything in a panel passes through here. Driven by the time alone, so the same moment
    // looks the same ----
    static double chance(int64_t n, int salt) {  // 0..1
        uint64_t x = uint64_t(n) * 0x9E3779B97F4A7C15u + uint64_t(salt + 1) * 0xD1B54A32D192ED03u;
        x ^= x >> 31;
        x *= 0xBF58476D1CE4E5B9u;
        x ^= x >> 29;
        return double(x >> 40) / double(1 << 24);
    }
    static double life(const Data& d, int side, int id) {  // 0 dark .. 1 as it should be. id 0: the panel itself
        const double k =
            std::sqrt(clamp(d.sys.displays, 0, 1));  // quick at first: on black, a little dimmer is nothing
        if (k <= 0) return 1;
        if (k > 0.95) return 0;
        const auto step = [&](double hz) { return int64_t(std::floor(d.time * hz)); };
        if (chance(step(5), side) < 0.10 * k) return 0;                      // the whole panel, for a blink
        if (id && chance(step(0.7) + id * 7, 10 + id) < 0.25 * k) return 0;  // one instrument, for a second or so
        const double a = d.time * 7, n = std::floor(a), f = a - n,
                     wave = chance(int64_t(n), 30 + side) * (1 - f) + chance(int64_t(n) + 1, 30 + side) * f;
        return 1 - k * (0.20 + 0.75 * wave);
    }
    template <class F>
    void part(const Data& d, int side, int id, F draw) {
        const double k = life(d, side, id);
        if (k <= 0) return;
        const size_t from = ops.size();
        draw();
        if (k < 1)
            for (size_t i = from; i < ops.size(); ++i) ops[i].rgba = fade(ops[i].rgba, k);
    }

    static double wrap360(double a) {
        a = std::fmod(a, 360);
        return a < 0 ? a + 360 : a;
    }
    double X(double u) const { return cx + u * S; }
    double Y(double u) const { return cy + u * S; }
    static uint32_t fade(uint32_t c, double k) { return (c & 0xFFFFFF00) | uint32_t((c & 0xFF) * clamp(k, 0, 1)); }

    // ---- primitives ----
    void px(double x0, double y0, double x1, double y1, uint32_t c) {
        if (x1 > x0 && y1 > y0)
            ops.push_back({false, float(x0 / W), float(y0 / H), float((x1 - x0) / W), float((y1 - y0) / H), c, 0, {}});
    }
    void rect(double x, double y, double w, double h, uint32_t c) {
        px(std::round(X(x)), std::round(Y(y)), std::round(X(x + w)), std::round(Y(y + h)), c);
    }
    void plate(double x, double y, double w, double h, uint32_t c, uint32_t edge,
               double t) {  // filled, with an outline inside its size
        const double a = std::round(X(x)), b = std::round(Y(y)), e = std::round(X(x + w)), f = std::round(Y(y + h)),
                     q = std::max(1.0, std::round(S * t));
        px(a + q, b + q, e - q, f - q, c);
        px(a, b, e, b + q, edge);
        px(a, f - q, e, f, edge);
        px(a, b + q, a + q, f - q, edge);
        px(e - q, b + q, e, f - q, edge);
    }
    void image(Img id, double x, double y, double alpha = 1) {  // x, y: its middle. On whole pixels, so it stays sharp
        const double w = std::round(kImages[id].w * S), h = std::round(kImages[id].h * S), a = std::round(X(x) - w / 2),
                     b = std::round(Y(y) - h / 2);
        ops.push_back(
            {false, float(a / W), float(b / H), float(w / W), float(h / H), fade(0xFFFFFFFF, alpha), 0, {}, id});
    }
    void stroke(double x0, double y0, double x1, double y1, double t, uint32_t c) {  // pixels
        const bool wide = std::fabs(x1 - x0) >= std::fabs(y1 - y0);
        if (!wide) {
            std::swap(x0, y0);
            std::swap(x1, y1);
        }
        if (x0 > x1) {
            std::swap(x0, x1);
            std::swap(y0, y1);
        }
        const double run = x1 - x0, rise = y1 - y0;
        if (run < 0.5) return;
        const double half = t / 2 * std::sqrt(1 + rise * rise / (run * run));
        const int n = int(clamp(std::ceil(std::min(run / 1.5, std::fabs(rise) * 2.5)), 1, 700));
        double from = x0;
        for (int i = 1; i <= n; ++i) {
            const double to = i == n ? x1 : std::round(x0 + run * i / n);
            if (to <= from) continue;
            const double m = y0 + rise * ((from + to) / 2 - x0) / run;
            if (wide)
                px(from, m - half, to, m + half, c);
            else
                px(m - half, from, m + half, to, c);
            from = to;
        }
    }
    void line(double x0, double y0, double x1, double y1, uint32_t c, double weight = 2) {
        stroke(X(x0), Y(y0), X(x1), Y(y1), std::max(1.2, S * weight), c);
    }
    void clipped(double x0, double y0, double x1, double y1, double bx, double top, double by, uint32_t c,
                 double weight) {
        double a = 0, b = 1;
        const double dx = x1 - x0, dy = y1 - y0;
        const auto cut = [&](double p, double q) {
            if (std::fabs(p) < 1e-12) {
                if (q < 0) b = -1;
            } else if (p < 0)
                a = std::max(a, q / p);
            else
                b = std::min(b, q / p);
        };
        cut(-dx, x0 + bx);
        cut(dx, bx - x0);
        cut(-dy, y0 + top);
        cut(dy, by - y0);
        if (a < b) line(x0 + dx * a, y0 + dy * a, x0 + dx * b, y0 + dy * b, c, weight);
    }
    void ring(double x, double y, double r, uint32_t c, double weight, int n) {
        double px0 = x, py0 = y - r;
        for (int i = 1; i <= n; ++i) {
            const double a = 360.0 * i / n * kDeg, qx = x + r * std::sin(a), qy = y - r * std::cos(a);
            line(px0, py0, qx, qy, c, weight);
            px0 = qx;
            py0 = qy;
        }
    }
    void fill(std::initializer_list<P> shape, uint32_t c) {  // without dents, one slice per pixel of height
        double top = 1e9, end = -1e9;
        std::vector<P> p;
        for (const P& q : shape) {
            p.push_back({X(q.x), Y(q.y)});
            top = std::min(top, p.back().y);
            end = std::max(end, p.back().y);
        }
        for (double y = std::floor(top); y < end; ++y) {
            const double a = std::max(y, top), b = std::min(y + 1, end), m = (a + b) / 2;
            double l = 1e9, r = -1e9;
            for (size_t i = 0; i < p.size(); ++i) {
                const P &s = p[i], &e = p[(i + 1) % p.size()];
                if ((s.y <= m) == (e.y <= m)) continue;
                const double x = s.x + (e.x - s.x) * (m - s.y) / (e.y - s.y);
                l = std::min(l, x);
                r = std::max(r, x);
            }
            px(l, a, r, b, c);
        }
    }
    void arrow(double x, double y, double a, double l, double head, uint32_t c,
               double weight) {  // from x, y, a radians from up
        const double ex = x + l * std::sin(a), ey = y - l * std::cos(a);
        line(x, y, ex, ey, c, weight);
        for (int s = -1; s <= 1; s += 2)
            line(ex, ey, ex - head * std::sin(a + s * 0.58), ey + head * std::cos(a + s * 0.58), c, weight);
    }
    void text(const std::string& s, double x, double y, double size, uint32_t c,
              int align = 1) {  // y: middle of the capitals
        ops.push_back(
            {true, float(X(x) / W), float((Y(y) - 0.73 * size * S) / H), 0, float(size * S / H), c, align, s});
    }
    static std::string num(const char* f, double v) {
        char b[48];
        std::snprintf(b, sizeof b, f, v);
        return b;
    }
    static std::string metres(double m) { return m >= 999.5 ? num("%.1f km", m / 1000) : num("%.0f m", m); }

    // ---- wind ----
    void feelWind(const Data& d) {  // gusts smoothed, or the figure can't be read
        const double dt = d.time - felt_;
        felt_ = d.time;
        wind_ = dt < 0 || dt > 1 ? d.sys.wind : wind_ + (d.sys.wind - wind_) * std::min(1.0, dt / 1.2);
        const double v = std::hypot(wind_.x, wind_.y);
        windy_ = v > (windy_ ? 0.8 : 1.0);
    }
};
}  // namespace hud
