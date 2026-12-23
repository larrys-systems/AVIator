// The engine and what feeds it: fuel, temperature, fire, loss of power. No game code: tests/engine_test.cpp flies it.
//
// Temperature: 0 cold, about 0.65 in a hover, 1 the red line, 1.25 the end. At full power it climbs at a steady pace,
// so there is a minute before the red line and most of another one after it, and it cools a good deal faster than it
// heats up.
#pragma once
#include <algorithm>
#include <cmath>
#include <string_view>
#include "systems/systems.h"

namespace eng {
using fl::clamp;

struct Settings {
    bool fuel = true;
    double burn = 10;  // times real life: a real tank lasts 2 to 4 hours, nobody flies that long in a game
    bool heat = true;
};
struct In {
    double dt = 0;
    bool running = true, standing = false;  // standing: on its skids
    double torque = 0.7, rpm = 1, airspeed = 0, agl = 0,
           rain = 0;       // torque: Readout::torque, 1.05 is everything it has
    double health = -1;    // the game's engine health 0..1, -1 unknown
    double tank = -1;      // the game's own tank 0..1, -1 unknown: then ours is worked out here
    bool burning = false;  // the game says it is on fire
    double density = 1;    // of the air, see fl::airAt
};
struct Out {  // engine false: it has stopped. fill: what the game's tank should hold from now on, -1 leave it
    fl::Effects fx;
    sys::Status part;
    bool engine = true;
    double fill = -1;
    bool wantsFire = false;  // it should be burning: the game is asked for the flames
};

// hours: a full tank in real life, in a normal cruise. share: how much of the full weight is fuel.
struct Tank {
    double hours, share;
};
inline Tank tankOf(const fl::Heli& h) {
    static constexpr struct {
        std::string_view name;
        Tank t;
    } kTanks[] = {
        {"buzzard", {2.4, 0.14}}, {"cargobob", {3.8, 0.15}},   {"maverick", {3.1, 0.15}},
        {"polmav", {3.4, 0.15}},  {"seasparrow", {3.3, 0.12}}, {"supervolito", {2.9, 0.15}},
        {"swift", {2.8, 0.14}},   {"valkyrie", {2.5, 0.14}},   {"volatus", {3.6, 0.15}},
    };
    if (h.name)
        for (const auto& k : kTanks)
            if (k.name == h.name) return k.t;
    return {std::isfinite(h.mass) ? clamp(2.6 + h.mass / 12000, 2.6, 4) : 3,
            0.14};  // one we don't know: bigger ones stay up longer
}

class Engine {
public:
    void enter(const fl::Heli& h, double fuel = 1) {
        *this = Engine();
        key_ = h.key;
        known_ = true;
        tank_ = tankOf(h);
        fuel_ = std::isfinite(fuel) ? clamp(fuel, 0, 1) : 1;
    }
    double fuel() const { return fuel_; }                              // 0..1, also while fuel is switched off
    void setTemp(double t) { temp_ = clamp(sane(t, temp_), 0, 1.2); }  // what a start by hand made it, below the end

    Out tick(const In& in, const sys::Active& a, const fl::Heli& h, const Settings& s) {
        if (!known_ || h.key != key_) enter(h);
        const double dt = in.dt > 0 ? std::min(in.dt, 0.5) : 0;  // a loading screen is not half a minute of flying
        const double air = clamp(sane(in.airspeed, 0) / 50, 0, 1), rain = clamp(sane(in.rain, 0), 0, 1);
        // On the ground the reading can be an old one from the flight: it isn't pulling anything there.
        torque_ = clamp(sane(in.torque, torque_), 0, 1.5);
        const double torque = in.standing ? std::min(torque_, 0.2) : torque_,
                     rpm = sane(in.rpm, 1) > 0 ? clamp(sane(in.rpm, 1), 0.3, 1.2) : 1;
        time_ += dt;
        const bool game = std::isfinite(in.tank) && in.tank >= 0;
        const double tank = game ? clamp(in.tank, 0, 1) : -1;
        follow(tank, dt, s);
        stand_ = in.standing ? std::min(stand_ + dt, 30.0)
                             : std::max(0.0, std::min(stand_, 3.0) -
                                                 10 * dt);  // a skid that lifts for a frame doesn't start it over

        repairs(a, s);
        fire(level(a, sys::EngineFire), in.burning, in.standing, dt);
        const bool out = a.on(sys::EngineOut), turning = in.running && !out && !flame_ && !cooked_ && !burnt_;
        fuel(level(a, sys::FuelLeak), torque * rpm, turning, in.standing, game, s, dt);
        heat(a, torque / clamp(sane(in.density, 1), 0.1, 1), turning, air, rain, s, dt);
        const bool dead = out || flame_ || cooked_ || burnt_;

        // ---- what is left of its power ----
        const double sick = level(a, sys::PartialPower),
                     hurt = std::isfinite(in.health) && in.health >= 0 ? clamp((0.6 - in.health) / 0.55, 0, 1) : 0;
        const double steady = (1 - 0.39 * std::pow(sick, 1.4)) * (1 - 0.5 * std::pow(hurt, 1.3)) * fade() *
                              (1 - 0.45 * clamp((25 - left_) / 25, 0, 1));
        // A sick engine surges: it breathes unevenly and now and then it coughs. Always downwards, it never gives more
        // than it has.
        const double ill = std::max(sick, 0.7 * hurt),
                     wave = 0.5 + 0.3 * std::sin(time_ * 5.3) + 0.2 * std::sin(time_ * 8.9 + 1),
                     cough = std::max(0.0, std::sin(time_ * 0.83) * std::sin(time_ * 1.31) - 0.8) * 5;
        Out o;
        o.engine = !dead;
        o.wantsFire = wants_;
        if (game && std::fabs(fuel_ - tank) > 1e-7) {
            o.fill = fuel_;
            last_ = fuel_;
        }
        o.fx.power = dead ? 0 : steady * (1 - ill * (0.035 * wave + 0.08 * cough));
        o.fx.shake = dead ? 0
                          : std::min(1.0, ill * (0.10 + 0.15 * cough) + (burning_ ? 0.08 : 0) +
                                              0.3 * clamp((temp_ - 1.1) / 0.15, 0, 1) * (s.heat ? 1 : 0));
        o.fx.load = s.fuel ? 1 - tank_.share * (1 - fuel_) : 1;

        sys::Status& p = o.part;
        p.powerLost = dead ? 1 : clamp(1 - steady, 0, 1);  // without the surging, or the figure would flicker
        if (s.fuel) {
            const double rate = (game ? used_ : perSecond(smooth_, s)) + leaking_;
            p.fuel = fuel_;
            p.fuelMinutes = flame_ ? 0 : rate > 1e-9 ? std::min(999.0, fuel_ / rate / 60) : -1;
            p.leak = leaking_ > 0;
            p.refuelling = filling_;
            p.flameout = flame_;
        }
        if (s.heat) p.temp = temp_;
        p.fire = burning_;
        p.fireLeft = burning_ ? left_ / pace_ : -1;
        return o;
    }

private:
    static constexpr double kIdle = 0.35;  // share of the full-power fuel flow it burns doing nothing
    static constexpr double kFire = 60, kDead = 1.25, kWarm = 0.55,
                            kClimb = 0.0053;  // kClimb: temperature per second at full power
    uint64_t key_ = 0;
    bool known_ = false;
    Tank tank_{3, 0.14};
    double fuel_ = 1, smooth_ = 0.6, leaking_ = 0;  // smooth_: power, averaged over some seconds
    double last_ = -1, used_ = 0;  // the game's tank last time, and how fast it goes down, tanks per second
    double temp_ = kWarm, left_ = kFire, pace_ = 1;  // left_: what the fire has still to eat, in seconds at its worst
    double torque_ = 0.7, stand_ = 0, time_ = 0;
    bool flame_ = false, cooked_ = false, burnt_ = false;  // why it stopped: no fuel, too hot, fire
    bool wants_ = false, burning_ = false, doused_ = false, filling_ = false,
         byFault_ = false;  // byFault_: too hot because of the Overheat fault
    bool hadLeak_ = false, hadHeat_ = false, hadFire_ = false;

    static double sane(double v, double or_) { return std::isfinite(v) ? v : or_; }
    static double level(const sys::Active& a, sys::Fault f) { return a.on(f) ? clamp(a.of(f), 0, 1) : 0; }
    double fade() const { return 1 - 0.18 * clamp((temp_ - 1) / (kDead - 1), 0, 1); }
    // Tanks per second. The hours in the table are for 60 % power.
    double perSecond(double power, const Settings& s) const {
        return (kIdle + (1 - kIdle) * power) / (kIdle + (1 - kIdle) * 0.6) / (tank_.hours * 3600) *
               clamp(sane(s.burn, 10), 0, 1000);
    }

    // The game burns its own fuel: take what is there and watch how fast it goes. A jump is somebody filling it up.
    void follow(double tank, double dt, const Settings& s) {
        if (tank < 0) {
            last_ = -1;
            return;
        }
        if (last_ < 0)
            used_ = perSecond(0.6, Settings{});
        else if (dt > 0 && std::fabs(tank - last_) < 0.02)
            used_ = std::max(0.0, used_ + ((last_ - tank) / dt - used_) * (1 - std::exp(-dt / 12)));
        last_ = fuel_ = tank;
        if (tank > 0.01) flame_ = false;
        if (!s.fuel && tank < 0.25)
            fuel_ = 0.25;  // switched off means it never runs dry, and the game would stop the engine
    }

    // A fault that is taken back is repaired on the spot, in the air too. Without one, only standing on the ground
    // helps.
    void repairs(const sys::Active& a, const Settings& s) {
        const bool leak = a.on(sys::FuelLeak), hot = a.on(sys::Overheat), fire = a.on(sys::EngineFire);
        if (hadLeak_ && !leak) {  // what ran out is gone, but enough to fly on
            fuel_ = std::max(fuel_, 0.25);
            flame_ = false;
        }
        if (hadHeat_ && !hot) {
            temp_ = std::min(temp_, 0.95);
            if (byFault_) cooked_ = byFault_ = false;
        }
        if (hadFire_ && !fire) {
            burnt_ = burning_ = doused_ = false;
            left_ = kFire;
        }
        hadLeak_ = leak;
        hadHeat_ = hot;
        hadFire_ = fire;
        if (cooked_ && !hot && stand_ > 5 && temp_ < 0.9) cooked_ = byFault_ = false;
        if (!s.fuel && flame_) {
            flame_ = false;
            fuel_ = 0.25;
        }
        if (!s.heat) {
            cooked_ = byFault_ = false;
            temp_ = kWarm;
        }
    }

    // It eats its way through the engine; on the ground somebody puts it out. Once out it stays out until the fault is
    // new. Without flames in the game nothing happens.
    void fire(double level, bool flames, bool standing, double dt) {
        wants_ = level > 0 && !burnt_ && !doused_;
        burning_ = wants_ && flames;
        if (!burning_) return;
        pace_ = std::max(level, 0.2);
        left_ = std::max(0.0, left_ - dt * pace_);
        if (left_ <= 0) {
            burnt_ = true;
            wants_ = burning_ = false;
        } else if (standing && stand_ > 5) {
            doused_ = true;
            wants_ = burning_ = false;
        }
    }

    void fuel(double leak, double power, bool turning, bool standing, bool game, const Settings& s, double dt) {
        leaking_ = 0;
        if (!s.fuel) {
            filling_ = false;
            return;
        }
        if (turning) smooth_ += (std::min(power, 1.1) - smooth_) * (1 - std::exp(-dt / 6));
        const bool served = standing && stand_ > 3 && !burning_;
        if (served && fuel_ < 0.97) filling_ = true;
        if (!served) filling_ = false;
        leaking_ = fuel_ > 0 ? leak / 195 : 0;
        if (filling_) {
            fuel_ += dt / 17;
            if (fuel_ >= 1) {
                fuel_ = 1;
                filling_ = false;
            }
        } else if (!served)
            fuel_ -=
                dt * (leaking_ + (turning && !game ? perSecond(power, s) : 0));  // served and full: it is kept full
        fuel_ = clamp(fuel_, 0, 1);
        if (fuel_ <= 0)
            flame_ = true;
        else if (filling_ && fuel_ > 0.05)
            flame_ = false;
    }

    void heat(const sys::Active& a, double torque, bool turning, double air, double rain, const Settings& s,
              double dt) {
        if (!s.heat) return;
        const double broken = level(a, sys::Overheat);
        // How hard it works, against what it can still give: an engine that has faded and is asked for everything stays
        // at its limit.
        const double work = torque / fade();
        double to = 0, up = kClimb;
        if (turning) {
            to = 0.38 + 0.40 * std::min(work, 0.8) + 1.8 * clamp(work - 0.8, 0, 0.1) +
                 5 * clamp(work - 0.9, 0, 0.15);  // easy up to 80 %, too much from about 95 %
            to += 0.80 * std::pow(broken, 1.2) * std::min(work, 1.0) + 0.10 * level(a, sys::PartialPower) - 0.05 * air -
                  0.04 * rain;
            up *= (1 - 0.22 * air) * (1 - 0.10 * rain) * (1 + 0.8 * broken * clamp((work - 0.8) / 0.15, 0, 1));
        }
        if (burning_) to += 0.2;
        if (temp_ < kWarm) up *= 4;  // a cold start warms through quickly
        const double step = (to - temp_) * (1 - std::exp(-dt / 25));
        temp_ = clamp(temp_ + std::min(step, up * dt), 0, 1.3);
        if (turning && temp_ >= kDead) {
            cooked_ = true;
            byFault_ = broken > 0;
        }
    }
};
}  // namespace eng
