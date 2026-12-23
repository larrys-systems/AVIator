// Wind, rain, ice and birds. The game says how windy and wet it is; which way the wind blows, how it gusts and what the
// buildings do to it is worked out here. No game code: tests/weather_test.cpp flies through hours of it.
#pragma once
#include <algorithm>
#include <cmath>
#include <cstdint>
#include "display/hud.h"
#include "systems/systems.h"

namespace wx {
using fl::clamp;
using fl::kDeg;
using fl::V3;

struct Settings {  // wind: times 0..2, 0 none at all. rain: also ice from snow
    double wind = 1;
    bool rain = true;
    bool birds = true;
};
struct In {
    double dt = 0;
    V3 pos, vel;
    double agl = 0, airspeed = 0;
    bool standing = false;                               // agl: metres to whatever is below
    double gameWind = -1, rainLevel = 0, snowLevel = 0;  // as the game gives them, -1 not known
    double hour = 12;
};
struct Out {  // broke: for one tick, what a bird has broken
    fl::Effects fx;
    sys::Status part;
    sys::Fault broke = sys::None;
};

inline double sane(double v, double lo, double hi, double otherwise) {
    return std::isfinite(v) ? clamp(v, lo, hi) : otherwise;
}

struct Dice {
    uint64_t s = 1;
    double roll() {  // 0..1, never 0
        uint64_t z = s += 0x9E3779B97F4A7C15ull;
        z = (z ^ z >> 30) * 0xBF58476D1CE4E5B9ull;
        z = (z ^ z >> 27) * 0x94D049BB133111EBull;
        return (double((z ^ z >> 31) >> 12) + 0.5) / 4503599627370496.0;
    }
};

// A random curve without corners: a spline over random points, one every T seconds. Average 0, usual size 1, never
// above 4.4. It has its own dice and only looks at the time that has passed, so every frame rate sees the same curve.
class Drift {
public:
    void start(uint64_t seed) {
        dice_.s = seed;
        for (double& k : k_) k = point();
        t_ = dice_.roll();
    }
    double step(double dt, double T) {
        for (t_ += dt / T; t_ >= 1; t_ -= 1) {
            k_[0] = k_[1];
            k_[1] = k_[2];
            k_[2] = k_[3];
            k_[3] = point();
        }
        const double t = t_, q = 1 - t;
        return (q * q * q * k_[0] + (4 + t * t * (3 * t - 6)) * k_[1] + (4 + q * q * (3 * q - 6)) * k_[2] +
                t * t * t * k_[3]) /
               (6 * 0.6924);
    }

private:
    double point() { return 2 * (dice_.roll() + dice_.roll() + dice_.roll()) - 3; }
    Dice dice_;
    double k_[4] = {}, t_ = 0;
};

// Follows a value in two lags: starts softly, arrives softly.
struct Soft {
    double mid = 0, v = 0;
    double to(double want, double k) {
        mid += (want - mid) * k;
        v += (mid - v) * k;
        return v;
    }
};

class Weather {
public:
    explicit Weather(uint64_t seed = 1) {
        dice_.s = seed * 0x2545F4914F6CDD1Dull + 77;
        uint64_t n = dice_.s;
        for (Drift* d : {&breeze_, &veer_, &surge_, &along_, &across_, &up_, &roughX_, &roughY_, &roughZ_})
            d->start(n += 0x632BE59BD9B4E019ull);
        dir_ = 2 * fl::kPi * dice_.roll();
        for (int i = 0; i < hud::Radar::kSlots; ++i) {
            const double q = i * 360.0 / hud::Radar::kSlots * kDeg;
            ray_[i] = {std::sin(q), std::cos(q), 0};
            full_ += facing(std::cos(q));
        }
        birdIn_ = nextBird();
        pieceIn_ = wait();
    }

    // A new helicopter: no ice, no bird in it. The weather itself carries on.
    void reset() {
        ice_ = uneven_ = 0;
        icing_ = thaw_ = false;
        bird_ = 99;
        jolt_ = 0;
    }

    Out tick(const In& in, const sys::Active& active, const hud::Radar& radar, const Settings& set) {
        Out o;
        const double dt = sane(in.dt, 0, 0.25, 0);
        const double rain = sane(in.rainLevel, 0, 1, 0), snow = sane(in.snowLevel, 0, 1, 0),
                     agl = sane(in.agl, 0, 3000, 50);
        const double airspeed = sane(in.airspeed, 0, 200, sane(fl::len(in.vel), 0, 200, 0));
        // The game is asked once a second, so its numbers come in steps.
        rain_ += (rain - rain_) * lag(dt, 1.5);
        if (rain_ < 1e-3 && rain <= 0) rain_ = 0;
        blow(o, in, dt, agl, radar, sane(set.wind, 0, 2, 1));
        if (set.rain) {
            const double heavy = clamp((rain_ - 0.5) / 0.5, 0, 1);
            o.fx.lift *= 1 - 0.04 * heavy;
            o.fx.drag *= 1 + 0.10 * heavy;
            o.part.rain = rain_;
        }
        freeze(o, dt, in.standing, set.rain ? snow : 0, sane(active.of(sys::Icing), 0, 1, 0));
        birds(o, in, dt, agl, airspeed, set.birds, sane(active.of(sys::BirdStrike), 0, 1, 0) > 0);
        o.fx.shake = clamp(o.fx.shake, 0, 1);
        return o;
    }

private:
    static constexpr double kDay[2] = {6, 20}, kBirdMinutes = 25;
    Dice dice_;
    Drift breeze_, veer_, surge_, along_, across_, up_, roughX_, roughY_, roughZ_;
    V3 ray_[hud::Radar::kSlots];
    double full_ = 0;  // full_: what a wall all the way across adds up to
    double dir_ = 0, gain_ = 0, rain_ = 0, ref_ = 3, high_ = 0.6;
    Soft lee_, edge_, wall_;
    double ice_ = 0, uneven_ = 0, pieceIn_ = 1;
    bool icing_ = false, thaw_ = false;
    double bird_ = 99, birdIn_ = 1e9, jolt_ = 0;
    bool forced_ = false;

    static double lag(double dt, double tau) { return 1 - std::exp(-dt / tau); }
    // how much something at that angle (cosine) counts: 1 straight ahead, 0 from 33 degrees on
    static double facing(double c) { return std::max(0.0, (c - 0.84) / 0.16); }
    double wait() {  // how long until something that happens once per unit of time on average
        return -std::log(dice_.roll());
    }
    double nextBird() { return 60 + (kBirdMinutes * 60 - 60) * wait(); }

    void blow(Out& o, const In& in, double dt, double agl, const hud::Radar& radar, double want) {
        // Without wind in the settings it all carries on unseen, then comes back over a second.
        gain_ = want <= 0 ? 0 : gain_ < want ? std::min(want, gain_ + dt) : std::max(want, gain_ - dt);
        // How hard it blows 50 m up. There is always a breeze; a wind from the game or a storm drowns it.
        const double own = clamp(3 + 0.7 * breeze_.step(dt, 90), 1.5, 4.5);
        const bool known =
            std::isfinite(in.gameWind) && in.gameWind >= 0 && in.gameWind < 100;  // anything else isn't a wind speed
        const double base = known ? std::hypot(0.85 * own, std::min(in.gameWind, 12.0)) : own;
        ref_ += (std::min(12.0, std::hypot(base, 9 * rain_)) - ref_) * lag(dt, 4);
        // The ground holds it back. agl jumps at the edge of a roof, the wind doesn't.
        high_ += (std::min(1.3, std::pow((agl + 3) / 50, 0.2)) - high_) * lag(dt, 1.5);
        const double speed = std::min(15.0, ref_ * high_ * (1 + 0.08 * surge_.step(dt, 12)));
        dir_ = std::remainder(dir_ + 0.006 * veer_.step(dt, 50) * dt,
                              2 * fl::kPi);                              // some 20 degrees a minute, either way
        const V3 a{std::sin(dir_), std::cos(dir_), 0}, c{a.y, -a.x, 0};  // the way it blows, and to the right of that

        const Walls w = around(radar, in.pos, a);
        const double k = lag(dt, 0.45);
        const double lee = lee_.to(w.lee, k), edge = edge_.to(w.edge, k), wall = wall_.to(w.wall, k);
        // Behind a building it is calmer but rougher. At its corner the wind curls in behind it. In front, it has to go
        // up.
        const V3 mean = a * (speed * (1 - 0.7 * lee) * (1 - 0.3 * wall)) + c * (0.7 * speed * edge);
        const double size = speed * (0.11 + 0.05 * rain_),
                     rough = std::min(2.0, 0.2 * speed * std::min(1.0, lee + std::fabs(edge)));
        const double low = clamp((agl + 4) / 20, 0.2, 1);  // close to the ground air can't go up or down much
        const V3 gust = a * (size * along_.step(dt, 2.4)) + c * (0.7 * size * across_.step(dt, 2.2)) +
                        V3{0, 0, 0.45 * low * size * up_.step(dt, 2)};
        const V3 eddy = V3{roughX_.step(dt, 1.1), roughY_.step(dt, 1.1), 0.6 * low * roughZ_.step(dt, 1)} * rough;
        const V3 rise{0, 0, std::min(2.0, 0.2 * speed * wall) * low};
        o.part.wind = mean * gain_;
        o.fx.wind = fl::limit((mean + rise + gust + eddy) * gain_, 35);
    }

    // What the radar sees upwind and downwind. lee: 0 open .. 1 a wall close by all across. edge: the wall is only on
    // the right (+) or on the left (-), looking the way the wind blows. wall: 0..1, one in front of which the air piles
    // up.
    struct Walls {
        double lee = 0, edge = 0, wall = 0;
    };
    Walls around(const hud::Radar& radar, V3 pos, V3 a) const {
        Walls w;
        if (!radar.works || !fl::finite(pos)) return w;
        double sumUp = 0, sumDown = 0;
        for (int i = 0; i < hud::Radar::kSlots; ++i) {
            const hud::Radar::Echo& e = radar.slot[i];
            V3 d = ray_[i];
            double away = 1e9;
            // Old echoes, and those of a building we have climbed over, are as good as open air.
            if (e.hit && e.age < 6 && fl::finite(e.at) && pos.z - e.at.z < 8) {
                const V3 r{e.at.x - pos.x, e.at.y - pos.y, 0};
                const double l = std::hypot(r.x, r.y);
                if (l > 0.5 && l < 400) {
                    away = l;
                    d = r * (1 / l);
                }
            }
            const double along = d.x * a.x + d.y * a.y, up = facing(-along), down = facing(along);
            sumUp += up;
            sumDown += down;
            if (away > 130) continue;
            const double shelter = up * clamp((130 - away) / 90, 0, 1);
            w.lee += shelter;
            w.edge += shelter * clamp((d.x * a.y - d.y * a.x) / 0.15, -1, 1);
            w.wall += down * clamp((40 - away) / 30, 0, 1);
        }
        sumUp = std::max(sumUp, full_);
        w.lee /= sumUp;
        w.edge /= sumUp;
        w.wall /= std::max(sumDown, full_);
        return w;
    }

    void freeze(Out& o, double dt, bool standing, double snow, double fault) {
        if (fault > 0) {  // repaired: off with it, quickly
            icing_ = true;
            thaw_ = false;
        } else if (icing_) {
            icing_ = false;
            thaw_ = true;
        }
        const double cold = std::max(fault, standing ? 0 : snow);
        if (thaw_) {
            ice_ -= dt / 9;
            if (ice_ <= 0) thaw_ = false;
        } else if (ice_ < cold)
            ice_ = std::min(
                cold,
                ice_ + dt * std::max(fault / 120,
                                     standing ? 0 : snow / 300));  // two minutes to as thick as it gets, five in snow
        else if (cold <= 0)
            ice_ -= dt / 150;
        ice_ = clamp(ice_, 0, 1);
        // Thick ice comes off in pieces, never the same on every blade: it shakes until the others have lost theirs
        // too.
        const double thick = clamp((ice_ - 0.4) / 0.6, 0, 1);
        uneven_ *= std::exp(-dt / 3);
        if (uneven_ < 1e-3) uneven_ = 0;
        if (ice_ > 0.4 || (thaw_ && ice_ > 0.05)) {
            pieceIn_ -= dt / (thaw_ ? 1.5 : 14);
            if (pieceIn_ <= 0) {
                pieceIn_ = wait();
                uneven_ = std::min(0.35, uneven_ + 0.1 + 0.25 * dice_.roll() * std::max(thick, 0.3));
                ice_ = std::max(0.0, ice_ - 0.02);
            }
        }
        o.fx.lift *= 1 - 0.25 * ice_;
        o.fx.drag *= 1 + 0.4 * ice_;
        o.fx.shake += 0.1 * thick + uneven_;
        o.part.ice = ice_;
    }

    void birds(Out& o, const In& in, double dt, double agl, double airspeed, bool on, bool force) {
        bird_ = std::min(99.0, bird_ + dt);
        const double hour = sane(in.hour, 0, 24, 12), fast = clamp((airspeed - 15) / 45, 0, 1);
        bool hit = force && !forced_;
        const bool sure = hit;
        forced_ = force;
        if (on && !in.standing && agl < 150 && airspeed > 15 && hour >= kDay[0] && hour < kDay[1] &&
            (birdIn_ -= dt) <= 0)
            hit = true;
        if (hit) {
            birdIn_ = nextBird();
            bird_ = 0;
            jolt_ = 0.6 + 0.4 * fast;
            // Mostly just a bang. The faster, the more often something breaks, and the more it is blades or engine.
            if (sure || dice_.roll() > 0.75 - 0.3 * fast) {
                const double blade = 0.25 + 0.35 * fast, power = 0.2 + 0.3 * fast, other = 0.2;
                double r = dice_.roll() * (blade + power + 2 * other);
                o.broke = (r -= blade) < 0   ? sys::BladeDamage
                          : (r -= power) < 0 ? sys::PartialPower
                          : r < other        ? sys::RadarOut
                                             : sys::Displays;
            }
        }
        if (bird_ < 0.4) o.fx.shake += jolt_ * (1 - bird_ / 0.4);
        o.part.birdHit = bird_;
    }
};
}  // namespace wx
