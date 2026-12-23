// Traffic avoidance, after the TCAS real aircraft carry: who is around, who will come too close, and whether to climb
// or descend. It only advises, you fly. No game code: tests/traffic_test.h flies thousands of near misses against it.
#pragma once
#include <algorithm>
#include <cstdio>
#include <string>
#include <vector>
#include "flight/flight.h"

namespace traffic {
using fl::clamp;
using fl::kDeg;
using fl::V3;

struct Seen {  // size: roughly half its span, metres
    int id = 0;
    V3 pos;
    double size = 8;
};
enum class Level { Other, Near, Advisory, Resolution };  // cyan, cyan filled, amber "traffic", red "climb / descend"
struct Plane {
    int id = 0;
    V3 pos, vel;
    double size = 8, age = 0, unseen = 0, moving = 99, quiet = 0, held = 0, in = 99;
    Level level = Level::Other;
    bool told = false;
};
struct Own {  // heading: radians, clockwise from north
    V3 pos, vel;
    double heading = 0, agl = 0;
    bool airborne = false;
};
struct Say {  // 4: a new order cuts in on the one still being spoken
    std::string clip;
    int rank = 0;
};

constexpr double kRate = 8;  // m/s, the climb or descent it asks for

class Tcas {
public:
    std::vector<Plane> planes;
    int sense = 0;          // +1 climb, -1 descend, 0 nothing
    bool advisory = false;  // somebody is amber or worse
    std::string text;       // "2 O'CLOCK HIGH", for the most urgent one

    // Positions as often as the game shows them; velocities are worked out here.
    void see(const std::vector<Seen>& now, double dt) {
        for (Plane& p : planes) p.unseen += dt, p.age += dt, p.moving += dt;
        for (const Seen& s : now) {
            Plane* p = nullptr;
            for (Plane& q : planes)
                if (q.id == s.id) p = &q;
            if (!p) {
                planes.push_back({});
                p = &planes.back();
                p->id = s.id;
                p->pos = s.pos;
                p->size = s.size;
                continue;
            }
            const double gap = p->unseen;
            const V3 step = s.pos - p->pos;
            if (gap <= 0) continue;
            if (fl::len(step) > 60 + 400 * gap) {  // somebody else in its place
                const int id = p->id;
                *p = {};
                p->id = id;
                p->pos = s.pos;
                p->size = s.size;
                continue;
            }
            const V3 v = step * (1 / gap);
            const double k = p->age < 0.35 ? 0.5 : 1 - std::exp(-gap / 0.25);
            p->vel = p->vel + (v - p->vel) * k;
            p->pos = s.pos;
            p->unseen = 0;
            if (fl::len(p->vel) > 4 && p->age > 0.4) p->moving = 0;
        }
        for (size_t i = planes.size(); i-- > 0;)
            if (planes[i].unseen > 0.8) planes.erase(planes.begin() + i);
    }

    Say tick(Own o, double dt) {
        // Between towers the ground is as high as the last roof was: it comes back at 10 m/s only, not from one frame
        // to the next.
        const bool low = o.agl < 20;
        if (!o.airborne)
            low_ = 1e9;
        else
            o.agl = low_ = std::min(o.agl, low_ + 10 * dt);
        time_ += dt;
        sinceTold_ += dt;
        sinceSense_ += dt;
        Say out;
        const Plane* worst = nullptr;
        bool any = false;
        for (Plane& p : planes) {
            const V3 r = p.pos - o.pos;
            const double flat = std::hypot(r.x, r.y);
            // Parked ones are left out: it has to have moved within the last half minute.
            const bool alive = o.airborne && p.moving < 30 && p.age > 0.7 && p.unseen < 0.5;
            Level l = Level::Other;
            double in = 99;
            if (alive) {
                if (flat < 500 && std::fabs(r.z) < 100) l = Level::Near;
                const V3 w = p.vel - o.vel;
                const double apart = fl::len(r), closing = -fl::dot(r, w) / std::max(apart, 1.0);
                const bool was = p.level >= Level::Advisory, wasRed = p.level == Level::Resolution;
                Window q;
                const bool beside = low && closing < 3;  // taking off or landing next to one that isn't coming at you
                if ((closing > 3 || apart < 40 || (was && closing > -2)) &&
                    (q = meets(r, w, 110 + p.size, 55 + p.size / 2)).at < (was ? 30 : 24)) {
                    l = Level::Advisory;
                    in = q.at;
                }
                if (!beside && (closing > 3 || apart < 28 || (wasRed && closing > 0)) &&
                    (q = meets(r, w, 45 + p.size, 22 + p.size / 2)).at < (wasRed ? 16 : 13)) {
                    l = Level::Resolution;
                    in = q.at;
                }
                // It stays red until it has passed, or until levelling off now would keep us well apart.
                else if (!beside && wasRed && closing > 0 &&
                         (q = meets(r, {w.x, w.y, p.vel.z}, 60 + p.size, 45 + p.size / 2)).at < 16) {
                    l = Level::Resolution;
                    in = q.at;
                }
                if (closing < 0 && flat > 600) p.told = false;
            }
            // Up after a moment (a single odd reading in a turn isn't one), down again after a longer one.
            if (l > p.level) {
                p.held += dt;
                if (p.held > (l >= Level::Advisory ? 0.3 : 0)) {
                    p.level = l;
                    p.held = 0;
                }
            } else if (l < p.level) {
                p.quiet += dt;
                if (p.quiet > (p.level >= Level::Advisory ? 1.6 : 0.3)) {
                    p.level = l;
                    p.quiet = 0;
                }
            } else
                p.held = p.quiet = 0;
            if (l >= p.level) p.quiet = 0;
            p.in = in;
            if (p.level >= Level::Advisory) {
                any = true;
                if (!worst || p.level > worst->level || (p.level == worst->level && p.in < worst->in)) worst = &p;
            }
        }
        advisory = any;
        text = worst ? where(o, *worst) : "";

        // Which way out: the one that leaves the most height between us and every red one.
        const bool red = worst && worst->level == Level::Resolution;
        if (red) {
            redGone_ = 0;
            const double up = room(o, 1), down = descentOk(o, worst->in) ? room(o, -1) : -1;
            const double side = o.pos.z - worst->pos.z, stay = clamp(side, -10, 10);  // rather not through its height
            // You ended up on the other side of it than we told you to: then away from it on that side, never back
            // through it.
            const bool passed = worst->in > 90,
                       wrongSide = sense && !passed && side * sense < -3 && sinceSense_ > 1 &&
                                   (sense > 0 ? down > up && descentOk(o, std::max(worst->in, 6.0)) : up > down);
            // No room to descend, and it is above: staying below it beats climbing into it.
            const bool stayLow = side < 0 && !descentOk(o, worst->in) && room(o, -1, true) > up;
            held_ -= dt;
            if (!sense && held_ > 0) {
            } else if (!sense && stayLow) {
                if (held_ < -4) out = {"tcas_level", 4};
                held_ = 1;
            } else if (!sense) {
                sense = up + stay >= down - stay || !descentOk(o, worst->in) ? 1 : -1;
                sinceSense_ = 0;
                again_ = 3;
                out = {sense > 0 ? "tcas_climb" : "tcas_descend", 3};
            } else if (wrongSide) {
                sense = -sense;
                sinceSense_ = 0;
                again_ = 3;
                out = {sense > 0 ? "tcas_climb_now" : "tcas_descend_now", 4};
            } else if (sense < 0 &&
                       o.agl - stop(o.vel.z) <
                           kFloor - 15) {  // low enough: hold it there, unless that isn't clear of them yet
                if (o.pos.z - worst->pos.z > -20 && worst->in > 3 && !passed && !stayLow) {
                    sense = 1;
                    out = {"tcas_climb_now", 4};
                } else {
                    sense = 0;
                    held_ = 4;
                    out = {"tcas_level", 4};
                }
                sinceSense_ = 0;
                again_ = 3;
            } else if (((sense > 0 ? down - up : up - down) > 18 && (sense > 0 ? up : down) < 14 && sinceSense_ > 2.5 &&
                        worst->in > 5)) {
                sense = -sense;
                sinceSense_ = 0;
                again_ = 3;
                out = {sense > 0 ? "tcas_climb_now" : "tcas_descend_now", 4};
            } else if ((again_ -= dt) < 0 && !passed && o.vel.z * sense < kRate * 0.6) {
                again_ = 3;
                out = {sense > 0 ? "tcas_climb" : "tcas_descend", 3};
            }
            for (Plane& p : planes)
                if (p.level == Level::Resolution) p.told = true;
        } else if (sense &&
                   ((redGone_ += dt) > 1.2 || !o.airborne || (sense < 0 && o.agl - stop(o.vel.z) < kFloor - 15))) {
            sense = 0;
            if (o.airborne) out = {"tcas_clear", 2};
            sinceTold_ = 1;
        }
        // A new amber one: where to look. Once each, not all at once.
        if (out.clip.empty() && !sense && worst && sinceTold_ > 3.5)
            for (Plane& p : planes)
                if (p.level == Level::Advisory && !p.told) {
                    p.told = true;
                    sinceTold_ = 0;
                    out = {clip(o, p), 2};
                    break;
                }
        return out;
    }
    void reset() { *this = Tcas(); }

    static int clock(const Own& o, const Plane& p) {
        const V3 r = p.pos - o.pos;
        const int c = int(std::floor(std::fmod((std::atan2(r.x, r.y) - o.heading) / kDeg + 720 + 15, 360) / 30));
        return c ? c : 12;
    }
    static int high(const Own& o, const Plane& p) {
        const double z = p.pos.z - o.pos.z;
        return z > 25 ? 1 : z < -25 ? -1 : 0;
    }

private:
    double time_ = 0, sinceTold_ = 9, sinceSense_ = 9, again_ = 0, redGone_ = 0, held_ = -9,
           low_ = 1e9;  // held_: just told to level off, below 0: how long ago that ended
    struct Window {     // seconds from now, 99: never
        double at = 99, end = -1;
    };

    // When it is within R metres sideways and H up or down of us, if both keep flying as they do.
    static Window meets(V3 r, V3 w, double R, double H) {
        double a = 0, b = 60;
        const auto slab = [&](double from, double to) {
            a = std::max(a, from);
            b = std::min(b, to);
        };
        const double ww = w.x * w.x + w.y * w.y, rw = r.x * w.x + r.y * w.y, c = r.x * r.x + r.y * r.y - R * R;
        if (ww < 0.01) {
            if (c > 0) return {};
        } else {
            const double q = rw * rw - ww * c;
            if (q < 0) return {};
            const double s = std::sqrt(q);
            slab((-rw - s) / ww, (-rw + s) / ww);
        }
        if (std::fabs(w.z) < 0.01) {
            if (std::fabs(r.z) > H) return {};
        } else {
            const double t0 = (-H - r.z) / w.z, t1 = (H - r.z) / w.z;
            slab(std::min(t0, t1), std::max(t0, t1));
        }
        return a <= b ? Window{a, b} : Window{};
    }
    static constexpr double kFloor = 45;  // metres over the ground it never sends you below
    static double stop(double vz) {       // metres a descent goes on after "level off": you react, then it slows
        const double v = std::max(0.0, -vz);
        return v * 1.6 + v * v / 8;
    }
    static bool descentOk(const Own& o, double in) { return o.agl - kRate * std::min(in, 14.0) > kFloor + 5; }
    // The least height left between us and any red one while it passes, if we climb (dir 1) or descend (-1) from now,
    // or just level off.
    double room(const Own& o, int dir, bool level = false) const {
        double least = 1e9;
        for (const Plane& p : planes) {
            if (p.level != Level::Resolution) continue;
            const V3 r = p.pos - o.pos, w = p.vel - o.vel;
            Window q = meets(r, {w.x, w.y, 0}, 45 + p.size, 1e6);
            if (q.at > 60) q = {0, 3};
            for (double t : {q.at, (q.at + q.end) / 2, std::min(q.end, q.at + 6)}) {
                const double target = level     ? 0
                                      : dir > 0 ? std::max(kRate, o.vel.z)
                                                : std::min(-kRate, o.vel.z),
                             late = std::max(0.0, t - 1.5),
                             ramp = std::fabs(target - o.vel.z) / 4;  // you need a moment, and so does the machine
                const double own = o.vel.z * std::min(t, 1.5) +
                                   (late < ramp ? o.vel.z * late + (target < o.vel.z ? -2 : 2) * late * late
                                                : (o.vel.z + target) / 2 * ramp + target * (late - ramp));
                least = std::min(least, dir * (own - (r.z + p.vel.z * t)));  // on the side we go for
            }
        }
        return least;
    }
    static std::string where(const Own& o, const Plane& p) {
        char b[40];
        const int h = high(o, p);
        std::snprintf(b, sizeof b, "%d O'CLOCK%s", clock(o, p), h > 0 ? " HIGH" : h < 0 ? " LOW" : "");
        return b;
    }
    static std::string clip(const Own& o, const Plane& p) {
        char b[24];
        const int h = high(o, p);
        std::snprintf(b, sizeof b, "tfc_%d%s", clock(o, p), h > 0 ? "_high" : h < 0 ? "_low" : "");
        return b;
    }
};
inline std::vector<std::string> clips() {
    std::vector<std::string> all = {"tcas_climb",       "tcas_descend", "tcas_climb_now",
                                    "tcas_descend_now", "tcas_level",   "tcas_clear"};
    for (int c = 1; c <= 12; ++c)
        for (const char* h : {"", "_high", "_low"}) all.push_back("tfc_" + std::to_string(c) + h);
    return all;
}
}  // namespace traffic
