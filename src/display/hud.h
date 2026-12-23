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
    EngineFire,
    EngineOut,
    FuelOut,
    TailRotor,
    LowRotor,
    Vortex,
    Obstacle,
    Sink,
    Bank,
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
    double vne = 70, g = 1, torque = 0, rpm = 1, vrs = 0;
    double collective = 0.5, pitch = 0, roll = 0, yaw = 0;
    bool flying = false;  // our physics are at work, so the engine figures mean something
    bool engine = true, tail = true, boom = true, wpt = false;  // boom: false when the whole tail is gone
    V3 wptAt;
    double time = 0;
    int hover = 0;          // auto hover: 0 off, 1 braking or moving to your stick, 2 over its spot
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
    if (d.sys.fire) all.push_back({Alert::EngineFire, 3});
    if (d.flying && d.sys.flameout)
        all.push_back({Alert::FuelOut, 3});
    else if (d.flying && (!d.engine || d.sys.powerLost > 0.95))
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
            if (now == Alert::LowRotor && !d.glide.on && e != Alert::TailRotor && e != Alert::EngineFire)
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

constexpr uint32_t kInk = 0xF6F3EEFF, kDim = 0xF6F3EE8C, kGrey = 0xC9C4CEFF, kCoal = 0x211F28FF, kMint = 0x6BE3CCFF,
                   kAmber = 0xFFB83DFF, kRed = 0xFF5468FF, kCyan = 0x8FD6FFFF, kSky = 0x4C8FA8C7, kEarth = 0x6B4A3AE6,
                   kTape = 0x211F289E, kFoot = 0x38343EEB;

// Pictures for what upright rectangles can't draw: images/<name>_<size>.png, from tools/make_images.py. w and h: in a window
// 1080 high.
enum Img {  // of the glass cockpit
    RingInk,
    RingAmber,
    RingRed,
    IconRotor,
    IconTorque,
    IconLoad,
    IconFuel,
    IconTemp,
    Disc,
    Rim,
    Stick,
    Dot,
    North,
    Band,
    CueMint,
    CueAmber,
    CueRed,
    PillMint,
    PillAmber,
    WarnLight,
    WarnDark,
    BezelLeft,
    BezelRight,
    SheenLeft,
    SheenRight,
    DialRotor,
    DialTorque,
    DialTemp,
    Hub,
    Scope,
    kImgs
};
constexpr struct {
    const char* name;
    double w, h;
} kImages[] = {{"ring_ink", 26, 26},      {"ring_amber", 26, 26},   {"ring_red", 26, 26},      {"icon_rotor", 26, 26},
               {"icon_torque", 26, 26},   {"icon_load", 26, 26},    {"icon_fuel", 26, 26},     {"icon_temp", 26, 26},
               {"disc", 200, 200},        {"rim", 200, 200},        {"stick", 64, 64},         {"dot", 16, 16},
               {"north", 20, 20},         {"band", 302, 34},        {"cue_mint", 302, 48},     {"cue_amber", 302, 48},
               {"cue_red", 302, 48},      {"pill_mint", 104, 23},   {"pill_amber", 104, 23},   {"warn_light", 34, 34},
               {"warn_dark", 34, 34},     {"bezel_left", 392, 420}, {"bezel_right", 248, 476}, {"sheen_left", 392, 420},
               {"sheen_right", 248, 476}, {"dial_rotor", 72, 72},   {"dial_torque", 72, 72},   {"dial_temp", 72, 72},
               {"hub", 14, 14},           {"scope", 176, 176}};
static_assert(std::size(kImages) == kImgs);
constexpr int kImageSizes = 3;

// Looks like the game's own display: thick dark outlines, round badges, its colours. The left panel stands on the
// vehicle's card and is as wide as that and the map. All measures are pixels of a window 1080 high at size 100 %.
class Hud {
public:
    std::vector<Op> ops;
    double shade = 1;
    bool showAlerts = true;  // from the menu: panel darkness, warnings on screen
    int imageSize = 0;       // which of the three sizes of the pictures fits, after draw()
    static constexpr double kEdge = 32.4, kBottom = 755, kWide = 302, kHead = 34, kHigh = 200, kFootH = 46,
                            kRight = 213, kRightTop = -98, kRightEnd = 361;

    void draw(const Data& d, const Radar& radar, double pxW, double pxH, double scale, bool full) {
        ops.clear();
        W = pxW;
        H = pxH;
        const double one = H / 1080;
        S = one * scale;
        imageSize = S < 1.05 ? 0 : S < 1.4 ? 1 : 2;
        const double v = fl::len(d.vel), ground = std::hypot(d.vel.x, d.vel.y);
        const double heading = wrap360(std::atan2(d.m.f.x, d.m.f.y) / kDeg);
        const V3 body = d.m.toBody(d.vel);
        feelWind(d);
        // left edge, on top of the game's card and map: the flight instruments. From the middle of the horizon
        cx = kEdge * one + kWide / 2 * S;
        cy = kBottom * one - (kFootH + kHigh / 2) * S;
        part(d, 0, 0, [&] {
            image(Band, 0, -kHigh / 2 - kHead / 2, shade);
            rect(-kWide / 2, kHigh / 2, kWide, kFootH, shaded(kFoot));
        });
        part(d, 0, 1, [&] { attitude(d, body, v); });
        part(d, 0, 2, [&] { headingTape(d, heading, ground); });
        part(d, 0, 3, [&] { speedTape(d, v); });
        part(d, 0, 4, [&] { heightTape(d); });
        part(d, 0, 5, [&] {
            climb(d);
            wind(heading);
            guidance(d);
        });
        if (full) {  // right edge, above the speedometer: surroundings, engine, controls. From the middle of the radar
            cx = W - kEdge * one - 98 * S;
            cy = 487 * one - (kRightTop + kRightEnd) / 2 * S;
            const std::vector<Problem> wrong = d.warning ? d.problems : problems(d);
            part(d, 1, 0, [&] {
                image(Disc, 0, 0, shade);
                image(Rim, 0, 0);
            });
            part(d, 1, 6, [&] { disc(d, radar, heading, ground); });
            part(d, 1, 7, [&] { engine(d); });
            part(d, 1, 8, [&] {
                stick(d);
                list(d, wrong);
            });
        }
        cx = W / 2;
        cy = 508 * one;  // only when something is wrong
        if (showAlerts) warnings(d, radar);
    }

protected:  // also for the glass cockpit, hud_glass.h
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
        const double k = d.sys.displays;
        if (k <= 0) return 1;
        if (k > 0.95) return 0;
        const auto step = [&](double hz) { return int64_t(std::floor(d.time * hz)); };
        if (chance(step(5), side) < 0.10 * k) return 0;                      // the whole panel, for a blink
        if (id && chance(step(0.7) + id * 7, 10 + id) < 0.20 * k) return 0;  // one instrument, for a second or so
        const double a = d.time * 7, n = std::floor(a), f = a - n,
                     wave = chance(int64_t(n), 30 + side) * (1 - f) + chance(int64_t(n) + 1, 30 + side) * f;
        return 1 - k * (0.25 + 0.55 * wave);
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
    static double wrap180(double a) {
        a = wrap360(a);
        return a > 180 ? a - 360 : a;
    }
    double X(double u) const { return cx + u * S; }
    double Y(double u) const { return cy + u * S; }
    static uint32_t fade(uint32_t c, double k) { return (c & 0xFFFFFF00) | uint32_t((c & 0xFF) * clamp(k, 0, 1)); }
    uint32_t shaded(uint32_t c) const { return (c & 0xFFFFFF00) | uint32_t(clamp((c & 0xFF) * shade, 0, 255)); }

    // ---- primitives ----
    void px(double x0, double y0, double x1, double y1, uint32_t c) {
        if (x1 > x0 && y1 > y0)
            ops.push_back({false, float(x0 / W), float(y0 / H), float((x1 - x0) / W), float((y1 - y0) / H), c, 0, {}});
    }
    void rect(double x, double y, double w, double h, uint32_t c) {
        px(std::round(X(x)), std::round(Y(y)), std::round(X(x + w)), std::round(Y(y + h)), c);
    }
    void plate(double x, double y, double w, double h, uint32_t c, uint32_t edge = kCoal,
               double t = 2) {  // filled, with an outline inside its size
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
    void diamond(double x, double y, double r, uint32_t c) {
        const double o = r + 1.6;
        fill({{x - o, y}, {x, y - o}, {x + o, y}, {x, y + o}}, kCoal);
        fill({{x - r, y}, {x, y - r}, {x + r, y}, {x, y + r}}, c);
    }
    void arrow(double x, double y, double a, double l, double head, uint32_t c,
               double weight) {  // from x, y, a radians from up
        const double ex = x + l * std::sin(a), ey = y - l * std::cos(a);
        line(x, y, ex, ey, c, weight);
        for (int s = -1; s <= 1; s += 2)
            line(ex, ey, ex - head * std::sin(a + s * 0.58), ey + head * std::cos(a + s * 0.58), c, weight);
    }
    void text(const std::string& s, double x, double y, double size, uint32_t c, int align = 1,
              bool outline = false) {  // y: middle of the capitals. outline: where there is no panel behind it
        const double top = Y(y) - 0.73 * size * S, o = std::max(1.0, 1.3 * S);
        if (outline)
            for (const auto& [a, b] : {P{-o, -o}, P{o, -o}, P{-o, o}, P{o, o}})
                ops.push_back({true, float((X(x) + a) / W), float((top + b) / H), 0, float(size * S / H),
                               fade(kCoal, (c & 0xFF) / 255.0 * 0.85), align, s});
        ops.push_back({true, float(X(x) / W), float(top / H), 0, float(size * S / H), c, align, s});
    }
    static std::string num(const char* f, double v) {
        char b[48];
        std::snprintf(b, sizeof b, f, v);
        return b;
    }
    static std::string metres(double m) { return m >= 999.5 ? num("%.1f km", m / 1000) : num("%.0f m", m); }

    // ---- attitude: horizon, pitch ladder, bank, where you're really going ----
    void attitude(const Data& d, V3 body, double v) {
        const double k = 4.2, wide = kWide / 2, bx = 95, by = kHigh / 2;  // bx: between the tapes
        const double pitch = std::asin(clamp(d.m.f.z, -1, 1)) / kDeg, bank = std::atan2(-d.m.r.z, d.m.u.z);
        const double c = std::cos(-bank), s = std::sin(-bank);
        const auto put = [&](double x, double deg, double& ox, double& oy) {
            const double y = (pitch - deg) * k;
            ox = x * c - y * s;
            oy = x * s + y * c;
        };
        const auto bar = [&](double x0, double x1, double deg, double deg1, uint32_t col, double w, double ex,
                             double top) {
            double a, b, e, f;
            put(x0, deg, a, b);
            put(x1, deg1, e, f);
            clipped(a, b, e, f, ex, top, by, col, w);
        };
        {  // sky and ground, row by row; the horizon line hides the steps. Rows without a horizon in them are drawn as
            // one
            const int rows = int(std::ceil(by * S));
            const double p = pitch * k;
            double from = -by;
            int was = 0;  // was: 1 sky, 2 ground, all across
            const auto flush = [&](double to) {
                if (was && to > from) rect(-wide, from, wide * 2, to - from, was == 1 ? kSky : kEarth);
            };
            for (int i = 0; i < rows; ++i) {
                const double y0 = -by + 2 * by * i / rows, h = 2 * by / rows, y = y0 + h / 2;
                double split;  // where this row crosses the horizon; ground is where y * c - x * s > p (y counts down)
                if (std::fabs(s) < 1e-6)
                    split = (y * c > p) == (s > 0) ? wide : -wide;
                else
                    split = clamp((y * c - p) / s, -wide, wide);
                const uint32_t left = s > 0 ? kEarth : kSky, right = s > 0 ? kSky : kEarth;
                const int now = split >= wide ? (left == kSky ? 1 : 2) : split <= -wide ? (right == kSky ? 1 : 2) : 0;
                if (now != was || !now) {
                    flush(y0);
                    from = y0;
                    was = now;
                }
                if (!now) {
                    rect(-wide, y0, split + wide, h, left);
                    rect(split, y0, wide - split, h, right);
                }
            }
            flush(by);
        }
        bar(-400, 400, 0, 0, kInk, 2.5, wide, by);
        for (int deg = -80; deg <= 80; deg += 10) {  // the ladder stays clear of the bank scale
            if (!deg || std::fabs(deg - pitch) > 30) continue;
            const double w = 50, gap = 24, tip = deg > 0 ? -1.8 : 1.8;  // tips point at the horizon
            for (int side = -1; side <= 1; side += 2) {
                if (deg > 0)
                    bar(side * gap, side * w, deg, deg, kInk, 2, bx, 50);
                else {  // dashed: below
                    bar(side * gap, side * 33, deg, deg, kInk, 2, bx, 50);
                    bar(side * 40, side * w, deg, deg, kInk, 2, bx, 50);
                }
                bar(side * w, side * w, deg, deg + tip, kInk, 2, bx, 50);
                double a, b;
                put(side * (w + 16), deg, a, b);
                if (std::fabs(a) < bx - 10 && b < by - 10 && b > -52) text(num("%.0f", std::abs(deg)), a, b, 13, kInk);
            }
        }
        if (std::fabs(pitch) > 23) {  // the horizon is out of view: arrows to it
            const double dir = pitch > 0 ? 1 : -1;
            for (int i = 0; i < 2; ++i) {
                const double y = dir * (42 + 15 * i), h = dir * 13;
                line(-20 * c - (y - h) * s, -20 * s + (y - h) * c, -y * s, y * c, kAmber, 3.5);
                line(-y * s, y * c, 20 * c - (y - h) * s, 20 * s + (y - h) * c, kAmber, 3.5);
            }
        }
        // bank scale
        const double r = 86;
        for (int a : {-60, -45, -30, -20, -10, 0, 10, 20, 30, 45, 60}) {
            const double q = a * kDeg, l = a % 30 ? 5 : 9;
            line(r * std::sin(q), -r * std::cos(q), (r + l) * std::sin(q), -(r + l) * std::cos(q), kInk, 2);
        }
        const double q = clamp(bank, -68 * kDeg, 68 * kDeg), bankDeg = std::fabs(bank / kDeg);
        const auto at = [](double a, double rad) { return P{rad * std::sin(a), -rad * std::cos(a)}; };
        fill({at(q, r - 3), at(q - 0.09, r - 15), at(q + 0.09, r - 15)}, bankDeg > 60   ? kRed
                                                                         : bankDeg > 45 ? kAmber
                                                                                        : kInk);
        if (d.glide.on)
            for (const auto& [col, w] : {std::pair{kCoal, 7.0}, std::pair{kAmber, 4.0}})
                for (int side = -1; side <= 1; side += 2) {  // where to put the nose: bring the wings between these
                    const double p = clamp(d.glide.pitch, pitch - 14, pitch + 14);
                    bar(side * 56, side * 80, p, p, col, w, bx, by);
                    bar(side * 56, side * 56, p - 1.6, p + 1.6, col, w, bx, by);
                }
        if (d.guided && d.spotKnown) {  // where the landing spot is: put the green circle on it
            const V3 to = d.m.toBody(d.wptAt - (d.pos - V3{0, 0, 1.5}));
            const double flat = std::hypot(to.x, to.y), lx = bx - 15, ly = by - 15;
            double fx = std::atan2(to.x, to.y) / kDeg * k, fy = -std::atan2(to.z, std::max(flat, 0.1)) / kDeg * k;
            const bool out = std::fabs(fx) > lx || std::fabs(fy) > ly;
            fx = clamp(fx, -lx, lx);
            fy = clamp(fy, -ly, ly);
            for (const auto& [col, w] :
                 {std::pair{fade(kCoal, out ? 0.4 : 1), 5.0}, std::pair{fade(kAmber, out ? 0.6 : 1), 2.5}})
                for (int i = 0; i < 4; ++i) {
                    const double sx = i & 1 ? 1 : -1, sy = i & 2 ? 1 : -1;
                    line(fx + sx * 13, fy + sy * 13, fx + sx * 7, fy + sy * 13, col, w);
                    line(fx + sx * 13, fy + sy * 13, fx + sx * 13, fy + sy * 7, col, w);
                }
        }
        if (v > 5) {  // flight path: the spot you will reach
            const double fwd = std::hypot(body.y, 1e-3), lx = bx - 18, ly = by - 18;
            double fx = std::atan2(body.x, std::max(body.y, 0.2 * fwd)) / kDeg * k,
                   fy = -std::atan2(body.z, std::hypot(body.x, body.y)) / kDeg * k;
            const bool out = std::fabs(fx) > lx || std::fabs(fy) > ly || body.y < 0;
            fx = clamp(fx, -lx, lx);
            fy = clamp(fy, -ly, ly);
            for (const auto& [col, w] :
                 {std::pair{fade(kCoal, out ? 0.35 : 1), 5.0}, std::pair{fade(kMint, out ? 0.55 : 1), 2.5}}) {
                ring(fx, fy, 7, col, w, 14);
                line(fx - 17, fy, fx - 7, fy, col, w);
                line(fx + 7, fy, fx + 17, fy, col, w);
                line(fx, fy - 7, fx, fy - 14, col, w);
            }
        }
        // the helicopter itself
        for (const auto& [col, w] : {std::pair{kCoal, 8.0}, std::pair{kInk, 4.0}}) {
            const double e = w > 5 ? 2 : 0;
            line(-42 - e, 0, -16, 0, col, w);
            line(16, 0, 42 + e, 0, col, w);
            line(-17, 0, 0, 11, col, w);
            line(0, 11, 17, 0, col, w);
        }
        if (d.hover) {
            image(d.hover == 2 ? PillMint : PillAmber, 0, 81);
            text("AUTO HOVER", 0, 81, 12.5, kCoal);
        }
    }

    void headingTape(const Data& d, double heading, double ground) {
        const double half = kWide / 2, top = -kHigh / 2 - kHead, end = -kHigh / 2, k = half / 50, mid = top + 13;
        double gone0 = 0, gone1 = 0;  // gone: taken by the waypoint
        double wx = 0, off = 0;
        std::string beside;
        if (d.wpt) {
            const V3 to = d.wptAt - d.pos;
            off = wrap180(std::atan2(to.x, to.y) / kDeg - heading);
            wx = clamp(off * k, -half + 12, half - 12);
            if (std::fabs(off) > 50) beside = num("%.0f\xC2\xB0", std::fabs(off));
            const double more = beside.empty() ? 0 : 36;
            gone0 = wx - 18 - (off > 0 ? more : 0);
            gone1 = wx + 18 + (off > 0 ? 0 : more);
        }
        for (int a = int(std::ceil((heading - 48) / 10)) * 10; a <= heading + 48; a += 10) {
            const double x = (a - heading) * k;
            const int n = ((a % 360) + 360) % 360;
            const bool big = n % 30 == 0;
            rect(x - 0.8, end - (big ? 9 : 5), 1.6, big ? 8 : 4, kInk);
            if (!big || std::fabs(x) < 40 || std::fabs(x) > half - 12 || (x > gone0 && x < gone1)) continue;
            if (n % 90 == 0) {
                static const char* const names[] = {"N", "E", "S", "W"};
                text(names[n / 90], x, mid, 17, kInk);
            } else
                text(num("%02.0f", n / 10), x, mid, 14, kGrey);
        }
        if (d.wpt) {
            diamond(wx, mid - 2, 6, kAmber);
            if (!beside.empty()) text(beside, wx + (off > 0 ? -13 : 13), mid - 1, 14, kAmber, off > 0 ? 2 : 0);
        }
        plate(-27, top + 2, 54, 29, kInk);
        text(num("%03.0f", std::fmod(std::round(heading), 360)), 0, top + 16.5, 21, kCoal);
        if (ground > 4) {  // where you're moving
            const double x = clamp(wrap180(std::atan2(d.vel.x, d.vel.y) / kDeg - heading) * k, -half + 8, half - 8);
            fill({{x, end - 1}, {x - 6, end + 7}, {x + 6, end + 7}}, kMint);
        }
    }

    void bug(double x, double y, double dir) {  // the speed or height to have now: line the plate up with it
        fill({{x - dir * 2, y}, {x + dir * 13, y - 10}, {x + dir * 13, y + 10}}, kCoal);
        fill({{x + dir * 1, y}, {x + dir * 11, y - 7}, {x + dir * 11, y + 7}}, kAmber);
    }
    void guidance(const Data& d) {  // above the panel: what to do next, or how the landing went
        const std::string a = d.avoid            ? d.avoid > 0 ? "CLIMB" : "DESCEND"
                              : d.result.empty() ? d.cue
                                                 : d.result,
                          b = d.avoid            ? "TRAFFIC " + d.trafficText
                              : d.result.empty() ? d.note
                                                 : d.resultNote;  // the way to the spot waits while someone is in it
        if (a.empty()) return;
        const bool good = d.result.empty() ? d.cueGood : d.resultGood;
        const double y = -kHigh / 2 - kHead - 32;
        image(d.avoid ? CueRed : good ? CueMint : CueAmber, 0, y, 0.92);
        text(a, 0, b.empty() ? y : y - 8, 18, d.avoid ? kRed : good ? kMint : kAmber);
        if (!b.empty()) text(b, 0, y + 11.5, 13, kInk);
    }
    static constexpr double kTapeW = 56;
    void speedTape(const Data& d, double v) {
        const double kmh = v * 3.6, vne = d.vne * 3.6, x = -kWide / 2, half = kHigh / 2, k = 1.45, in = x + kTapeW;
        rect(x, -half, kTapeW, half * 2, kTape);
        const double red = clamp(-(vne - kmh) * k, -half, half);
        if (red > -half) rect(in - 4, -half, 4, red + half, kRed);
        for (int a = std::max(0, int(std::ceil((kmh - 70) / 10)) * 10); a <= kmh + 70; a += 10) {
            const double y = -(a - kmh) * k;
            if (y < -half + 8 || y > half - 22) continue;
            const double l = a % 20 ? 5 : 9;
            rect(in - l - 1, y - 0.8, l, 1.6, kInk);
            if (a % 20 == 0 && std::fabs(y) > 27 && y < half - 27) text(num("%.0f", a), in - 14, y, 14, kInk, 2);
        }
        text("KM/H", x + kTapeW / 2, half - 11, 12, kInk);
        const double b = d.glide.on && d.glide.speed > 0 ? d.glide.speed : d.guided && !d.glide.on ? d.wantSpeed : -1;
        if (b >= 0) bug(in, clamp(-(b * 3.6 - kmh) * k, -half + 11, half - 11), 1);
        plate(x, -18, kTapeW + 4, 36, kmh > vne ? kRed : kmh > vne * 0.95 ? kAmber : kInk);
        text(num("%.0f", kmh), in - 4, 0, 26, kCoal, 2);
    }
    void heightTape(const Data& d) {
        const double x = kWide / 2 - kTapeW, half = kHigh / 2, k = 2.2, alt = d.pos.z;
        rect(x, -half, kTapeW, half * 2, kTape);
        const double g = std::max(d.agl * k, 0.0);  // the ground, coming up the tape
        if (g < half) {
            rect(x, g, kTapeW, half - g, 0xFFB83D73);
            rect(x, g - 1.5, kTapeW, 3, kAmber);
        }
        for (int a = int(std::ceil((alt - 45) / 5)) * 5; a <= alt + 45; a += 5) {
            const double y = -(a - alt) * k;
            if (y < -half + 8 || y > half - 22) continue;
            rect(x + 1, y - 0.8, a % 10 ? 5 : 9, 1.6, kInk);
            if (a % 20 == 0 && std::fabs(y) > 27 && y < half - 27) text(num("%.0f", a), x + 13, y, 14, kInk, 0);
        }
        text("ALT m", x + kTapeW / 2 - 4, half - 11, 12, kInk);
        if (d.guided && !d.avoid && !d.glide.on) bug(x, clamp(-(d.wantAlt - alt) * k, -half + 11, half - 11), -1);
        const std::string s = num("%.0f", alt);
        plate(x - 4, -18, kTapeW + 4, 36, kInk);
        text(s, x + kTapeW - 14, 0, s.size() > 4 ? 16 : s.size() > 3 ? 20 : 26, kCoal, 2);
        // skids to ground: the number to land by
        const double y = half + kFootH / 2 - 1;
        text("GROUND", -kWide / 2 + 11, y, 12, kGrey, 0);
        text(d.agl < 9.95 ? num("%.1f m", d.agl) : metres(d.agl), -kWide / 2 + 67, y, 21, d.agl < 10 ? kAmber : kInk,
             0);
    }
    void climb(const Data& d) {  // a bar at the outer edge of the height tape, and the figure below
        const double half = kHigh / 2, edge = kWide / 2, vz = d.vel.z, w = d.avoid ? 12 : 7;
        const auto at = [&](double v) {  // more room near zero
            return -(v < 0 ? -1 : 1) * std::pow(clamp(std::fabs(v) / 16, 0, 1), 0.6) * half;
        };
        const double y = at(vz);
        const uint32_t c = braking(-vz, d.agl) > 4.5 ? kRed : kMint;
        if (d.avoid) {  // collision course: out of the red, into the green. The needle is white then
            const double g = at(8 * d.avoid), good = at(16 * d.avoid), bad = at(-16 * d.avoid);
            rect(edge - w, -half, w, half * 2, kCoal);
            rect(edge - w, std::min(g, good), w, std::fabs(good - g), kMint);
            rect(edge - w, std::min(g, bad), w, std::fabs(bad - g), kRed);
            plate(edge - w - 5, clamp(y, -half + 4, half - 4) - 4, w + 5, 8, kInk);
        } else {
            rect(edge - w, -half, w, half * 2, 0x211F28BF);
            rect(edge - w, std::min(y, -1.5), w, std::max(std::fabs(y), 3.0), c);
        }
        const double f = half + kFootH / 2 - 1;
        text("CLIMB", -17, f, 12, kGrey, 0);
        text(std::fabs(vz) < 0.05 ? "0.0" : num("%+.1f", vz), 24, f, 18, c == kRed ? kRed : kInk, 0);
    }

    // ---- from above, nose up: echoes, drift, waypoint ----
    void disc(const Data& d, const Radar& radar, double heading, double ground) {
        const double r = 91;                                                     // inside the rim
        near_ = near_ ? ground < 16 && d.agl < 110 : ground < 12 && d.agl < 90;  // hovering: zoom in
        close_ = near_ && d.guided &&
                 std::hypot(d.wptAt.x - d.pos.x, d.wptAt.y - d.pos.y) <
                     (close_ ? 20 : 16);  // over the landing spot: closer still
        const double range = close_  ? 20
                             : near_ ? 60
                                     : Radar::kRange,
                     k = r / range, h = heading * kDeg, ch = std::cos(h), sh = std::sin(h);
        const auto put = [&](V3 p, double& ox, double& oy) {
            const double e = p.x - d.pos.x, n = p.y - d.pos.y;
            ox = (e * ch - n * sh) * k;
            oy = -(e * sh + n * ch) * k;
        };
        if (d.sys.radarOut)
            text("RADAR OUT", 0, 58, 14, kAmber, 1, true);
        else if (radar.works) {
            const auto good = [&](const Radar::Echo& e) {
                return e.hit && e.age < 1.5 && std::hypot(e.at.x - d.pos.x, e.at.y - d.pos.y) < range;
            };
            for (int i = 0; i < Radar::kSlots; ++i) {
                const Radar::Echo &e = radar.slot[i], &n = radar.slot[(i + 1) % Radar::kSlots];
                if (!good(e)) continue;
                const V3 to{e.at.x - d.pos.x, e.at.y - d.pos.y, 0};
                const double dist = std::max(1.0, fl::len(to)), closing = fl::dot(V3{d.vel.x, d.vel.y, 0}, to) / dist;
                const uint32_t c =
                    fade(dist < 9 || (closing > 2 && closing * closing / (2 * std::max(dist - 6, 0.5)) > 5) ? kRed
                         : dist < 20 || (closing > 2 && closing * closing / (2 * dist) > 2.5)               ? kAmber
                                                                                                            : kMint,
                         1.2 - e.age * 0.6);
                double a, b;
                put(e.at, a, b);
                const double gap = std::hypot(e.at.x - n.at.x, e.at.y - n.at.y);
                if (good(n) && gap < 6 + dist * 0.2) {
                    double p, q;
                    put(n.at, p, q);
                    line(a, b, p, q, c, 3.5);
                } else
                    rect(a - 2, b - 2, 4, 4, c);
            }
        } else
            text("NO RADAR", 0, 58, 13, kGrey);
        if (d.glide.on) {  // how far you get: everything inside the ring
            const V3 mid = d.pos + d.glide.drift;
            double a, b;
            put(mid, a, b);
            double lx = 0, ly = 0;
            bool was = false;
            for (int i = 0; i <= 48; ++i) {
                const double q = i * 7.5 * kDeg, x = a + d.glide.reach * k * std::sin(q),
                             y = b - d.glide.reach * k * std::cos(q);
                const bool in = std::hypot(x, y) < r;
                if (i && in && was) line(lx, ly, x, y, kMint, 2.5);
                lx = x;
                ly = y;
                was = in;
            }
        }
        if (ground > 0.25)
            arrow(0, 0, std::atan2(d.vel.x, d.vel.y) - h, near_ ? std::min(ground / 10, 1.0) * r : r * 0.8, 10, kInk,
                  near_ ? 3.5 : 2.5);  // drift: hovering, the rim is 10 m/s; otherwise only the direction
        fill({{0, -11}, {9, 10}, {0, 6}}, kCoal);
        fill({{0, -11}, {0, 6}, {-9, 10}}, kCoal);
        fill({{0, -8}, {6, 7}, {0, 3.5}}, kInk);
        fill({{0, -8}, {0, 3.5}, {-6, 7}}, kInk);  // you
        for (const Data::Blip& t : d.traffic) {    // other aircraft; outside the range they sit on the rim. The number:
                                                   // metres above or below you
            const double away = std::hypot(t.pos.x - d.pos.x, t.pos.y - d.pos.y), dz = t.pos.z - d.pos.z;
            if (t.level < 2 && (away > (near_ ? 300 : 1500) || std::fabs(dz) > 300)) continue;
            double a, b;
            put(t.pos, a, b);
            const double l = std::hypot(a, b), rim = r - 6;
            const bool out = l > rim;
            if (out) {
                a *= rim / l;
                b *= rim / l;
            }
            const uint32_t c = t.level == 3 ? kRed : t.level == 2 ? kAmber : fade(kCyan, out ? 0.7 : 1);
            const double s = t.level > 1 ? 8 : t.level ? 6 : 4.5;
            if (t.level == 3)
                plate(a - 7, b - 7, 14, 14, c, kCoal, 1.5);
            else
                diamond(a, b, s, c);
            const int side = a > r * 0.45 ? 2 : 0;
            if (!out || t.level > 1)
                text(num("%+.0f", dz) + (t.vz > 2.5    ? "\xE2\x86\x91"
                                         : t.vz < -2.5 ? "\xE2\x86\x93"
                                                       : ""),
                     a + (side ? -1 : 1) * (s + 5), b, 13, c, side, true);
        }
        const double dist = std::hypot(d.wptAt.x - d.pos.x, d.wptAt.y - d.pos.y);
        if (d.wpt) {
            double a, b;
            put(d.wptAt, a, b);
            const double l = std::hypot(a, b);
            if (l > r - 6) {
                a *= (r - 6) / l;
                b *= (r - 6) / l;
            }
            if (near_ && d.guided && l < r - 6) {  // the landing cross, 6 m across
                const double q = std::max(3 * k, 9.0);
                ring(a, b, q, kAmber, 2.5, 20);
                for (int s = -1; s <= 1; s += 2) {
                    line(a + s * q, b, a + s * q * 0.35, b, kAmber, 2.5);
                    line(a, b + s * q, a, b + s * q * 0.35, kAmber, 2.5);
                }
            } else
                diamond(a, b, 6, kAmber);
        }
        const double nx = -94.5 * sh, ny = -94.5 * ch;
        image(North, nx, ny);
        text("N", nx, ny, 13, kInk);
        // below it: one figure, the one that matters now, and how far the rim is
        const double y = 111;
        text(num("%.0f m", range), 97, y, 15, kInk, 2, true);
        if (d.glide.on) {
            const V3 mid = d.pos + d.glide.drift;
            text("REACH " + metres(d.glide.reach), -97, y, 15,
                 !d.wpt || std::hypot(d.wptAt.x - mid.x, d.wptAt.y - mid.y) < d.glide.reach ? kMint : kAmber, 0, true);
        } else if (d.wpt && !(near_ && d.guided)) {  // close to the spot the distance is in the cue
            std::string s = "WPT " + metres(dist);
            if (ground > 5 && dist / ground < 3600) {
                char t[24];
                const int sec = int(dist / ground);
                std::snprintf(t, sizeof t, "  %d:%02d", sec / 60, sec % 60);
                s += t;
            }
            text(s, -97, y, 15, kAmber, 0, true);
        } else if (near_)
            text("DRIFT " + num("%.1f", ground), -97, y, 15, ground < 1.5 ? kMint : kInk, 0, true);
    }

    // ---- wind: on the left panel, nose up. The arrow flies with the wind ----
    void feelWind(const Data& d) {  // gusts smoothed, or the figure can't be read
        const double dt = d.time - felt_;
        felt_ = d.time;
        wind_ = dt < 0 || dt > 1 ? d.sys.wind : wind_ + (d.sys.wind - wind_) * std::min(1.0, dt / 1.2);
        const double v = std::hypot(wind_.x, wind_.y);
        windy_ = v > (windy_ ? 0.8 : 1.0);
    }
    void wind(double heading) {
        if (!windy_) return;
        const double x = 97, y = kHigh / 2 + kFootH / 2, a = std::atan2(wind_.x, wind_.y) - heading * kDeg;
        arrow(x - 10 * std::sin(a), y + 10 * std::cos(a), a, 20, 9, kInk, 2.5);
        text(num("%.0f", std::hypot(wind_.x, wind_.y) * 3.6), x + 16, y - 1, 18, kInk, 0);
    }

    // ---- like the game's health bars: figure, bar, badge ----
    void engine(const Data& d) {
        const sys::Status& e = d.sys;
        int i = 0;
        const auto row = [&](Img icon, double v, double max, double mark, const std::string& s, uint32_t c) {
            const double y = 141 + 30 * i++, x = -49, w = 115, f = clamp(v / max, 0, 1);
            const bool low = c == kAmber || c == kRed;
            text(s, -57, y, s.size() > 6 ? 13.5 : 16, low ? c : c == kDim ? kGrey : s == "FILLING" ? c : kInk, 2, true);
            plate(x, y - 8, w, 16, 0x211F28AD);
            if (f > 0) rect(x + 2, y - 6, (w - 4) * f, 12, c);
            if (mark > 0) {
                const double m = x + 2 + (w - 4) * mark / max;
                rect(m - 2.5, y - 6, 5, 12, kCoal);
                rect(m - 1.5, y - 6, 3, 12, kInk);
            }
            image(c == kRed ? RingRed : c == kAmber ? RingAmber : RingInk, 85, y);
            image(icon, 85, y);
        };
        const uint32_t still = d.rpm > 0.94 ? kMint : kAmber;  // the game has the engine
        row(IconRotor, d.rpm, 1.15, 1, num("%.0f %%", d.rpm * 100),
            !d.flying      ? still
            : d.glide.on   ? d.glide.slow || d.glide.lower ? kRed : kMint
            : d.rpm < 0.85 ? kRed
            : d.rpm < 0.94 ? kAmber
                           : kMint);
        if (d.flying) {
            row(IconTorque, d.torque, 1.15, 1, num("%.0f %%", d.torque * 100),
                d.torque > 1.02   ? kRed
                : d.torque > 0.92 ? kAmber
                                  : kMint);
            row(IconLoad, d.g, 2.5, 1, num("%.1f g", d.g), d.g < 0.3 ? kAmber : kMint);
        } else if (d.standing) {
            row(IconTorque, d.rpm * 0.18, 1.15, 1, num("%.0f %%", d.rpm * 18), kMint);
            row(IconLoad, 1, 2.5, 1, "1.0 g", kMint);
        } else {
            row(IconTorque, 0, 1, 0, "--", kDim);
            row(IconLoad, 0, 1, 0, "--", kDim);
        }
        if (e.fuel >= 0)
            row(IconFuel, e.fuel, 1, 0,
                e.refuelling        ? "FILLING"
                : e.fuelMinutes < 0 ? num("%.0f %%", e.fuel * 100)
                : e.fuelMinutes < 1 ? "< 1 min"
                                    : num("%.0f min", std::min(e.fuelMinutes, 999.0)),
                e.fuel < 0.08   ? kRed
                : e.fuel < 0.20 ? kAmber
                                : kMint);
        if (e.temp >= 0)
            row(IconTemp, e.temp, 1.3, 1, num("%.0f %%", e.temp * 100),
                e.temp > 1     ? kRed
                : e.temp > 0.9 ? kAmber
                               : kMint);
    }
    void stick(const Data& d) {  // what your hands and feet are doing
        const double x = 42, y = 311;
        image(Stick, x, y);
        image(Dot, x + clamp(d.roll, -1, 1) * 21, y + clamp(d.pitch, -1, 1) * 21);
        const double f = clamp(d.collective, 0, 1);
        plate(83, y - 31, 14, 62, 0x211F28AD, 0xF6F3EE73, 1);
        rect(84, y + 30 - 60 * f, 12, 60 * f, kMint);
        plate(x - 30, y + 37, 60, 9, 0x211F28AD, 0xF6F3EE73, 1);
        plate(x - clamp(d.yaw, -1, 1) * 25 - 5, y + 36, 10, 11, kMint, kCoal, 1.5);
    }
    void list(const Data& d, const std::vector<Problem>& wrong) {  // what is broken, worst first, left of the controls
        const auto word = [&](Alert a) -> std::string {
            switch (a) {
                case Alert::EngineFire:
                    return d.sys.fireLeft >= 0 ? num("FIRE  %.0f s", std::ceil(d.sys.fireLeft)) : "FIRE";
                case Alert::FuelOut: return "FUEL OUT";
                case Alert::EngineOut: return "ENGINE OUT";
                case Alert::TailRotor: return d.boom ? "TAIL ROTOR" : "TAIL LOST";
                case Alert::Gearbox: return "GEARBOX";
                case Alert::RotorDamage: return "BLADE";
                case Alert::Hydraulics: return "HYDRAULICS";
                case Alert::EngineHot: return "ENGINE HOT";
                case Alert::LowPower: return "LOW POWER";
                case Alert::FuelLeak: return "FUEL LEAK";
                case Alert::LowFuel: return "LOW FUEL";
                case Alert::Pedals: return "PEDALS";
                case Alert::Ice: return "ICE";
                default: return "";
            }
        };
        for (size_t i = 0; i < wrong.size() && i < 3; ++i) {
            const double y = 291 + 28 * double(i);
            const uint32_t c = wrong[i].stage > 2 ? kRed : kAmber;
            std::string s = word(wrong[i].what);
            if (i == 2 && wrong.size() > 3) s += num("  +%.0f", double(wrong.size() - 3));  // and so many more
            plate(-115, y - 12, 112, 24, kCoal, c);
            text(s, -59, y - 0.5, 12.5, c);
        }
    }

    void warnings(const Data& d, const Radar& radar) {
        static const char* const names[] = {
            nullptr,        "PULL UP",    "LOWER COLLECTIVE", "TRAFFIC: CLIMB", "TRAFFIC: DESCEND", "ENGINE FIRE",
            "ENGINE OUT",   "FUEL OUT",   "TAIL ROTOR",       "LOW ROTOR",      "VORTEX RING",      "OBSTACLE AHEAD",
            "SINK RATE",    "BANK ANGLE", "OVERSPEED",        "TRAFFIC",        "BIRD STRIKE",      "GEARBOX",
            "ROTOR DAMAGE", "HYDRAULICS", "ENGINE HOT",       "LOW POWER",      "FUEL LEAK",        "LOW FUEL",
            "PEDALS STUCK", "ICE"};
        static_assert(std::size(names) == kAlerts);
        const Alert a = d.warning ? *d.warning : alert(d, radar);
        const std::string t = a == Alert::Traffic                ? "TRAFFIC " + d.trafficText
                              : a == Alert::TailRotor && !d.boom ? "TAIL LOST"
                                                                 : "";
        const char* s = t.empty() ? names[int(a)] : t.c_str();
        const bool red = hud::red(a);
        if (!s) return;
        const bool lit = !red || std::fmod(d.time, 0.4) < 0.26;
        const double n = double(std::string(s).size()), size = n > 16 ? 19 : 25, w = 62 + n * size * 0.63, y = -281;
        plate(-w / 2, y - 21, w, 42, red ? lit ? 0xD9304AF5 : 0x211F28E0 : 0xFFB83DF0, red && !lit ? kRed : kCoal, 3);
        image(red ? WarnLight : WarnDark, -w / 2 + 25, y - 1);
        text(s, 16, y, size, red ? 0xFFFFFFFF : kCoal);
    }
};
}  // namespace hud
