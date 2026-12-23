// Starting the engine by hand, one key for every step: battery, starter, fuel at 15 %, throttle. Fuel too early and it
// starts too hot. The same key stops it: idle, fuel cut, battery off. No game code: see tests/cold_start_test.cpp.
#pragma once
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <string>
#include "flight/flight.h"
#include "systems/systems.h"

class ColdStart {
public:
    enum Stage { Off, Dark, Battery, Cranking, LightUp, Idle, RunUp };  // Off: the game and the pilot have it
    struct In {
        double dt = 0;
        bool press = false, hold = false;  // the key: now, and held down for a second
        bool away = false;                 // it moves or flies: no time for this
        bool fuel = true;                  // there is some, and the engine isn't ruined
        double warm = 0.4;                 // where the temperature is once it idles, as sys::Status::temp
    };
    static constexpr double kFuelAt = 0.15, kTooHot = 1.03;

    Stage stage = Off;
    double n1 = 0, temp = 0, rotor = 0;  // engine speed; temperature, 1 = the red line; rotor speed

    bool on() const { return stage != Off; }
    bool power() const { return stage != Dark; }                   // the displays have some
    bool lit() const { return stage == Off || stage >= LightUp; }  // it burns fuel
    // The game's engine has to be on for its rotor to turn at all, so that is from the moment the starter moves it.
    bool turns() const { return lit() || (stage == Cranking && n1 > kMoves); }
    bool ready() const { return ready_ > 0; }  // just done

    void begin(double turning = 0) {  // turning: how fast the rotor still is
        *this = ColdStart();
        stage = Dark;
        rotor = fl::clamp(turning, 0, 1);
    }
    void reset() { *this = ColdStart(); }
    // The first step of stopping it. turning: the rotor, warm: the temperature it has.
    const char* shutDown(double turning, double warm) {
        begin(turning);
        stage = Idle;
        n1 = 0.85;
        temp = warm;
        stopping_ = true;
        return "throttle to idle";
    }
    bool stopping() const { return stopping_; }

    // What happened, for the log and the notifications, null nothing.
    const char* tick(const In& in) {
        const double dt = std::isfinite(in.dt) ? fl::clamp(in.dt, 0, 0.25) : 0;
        ready_ = std::max(0.0, ready_ - dt);
        if (!on()) return nullptr;
        time_ += dt;
        away_ = in.away ? away_ + dt : 0;
        if (in.hold || away_ > 0.5) {
            bool stood[4];
            std::copy(stood_, stood_ + 4, stood);
            reset();
            if (in.hold) std::copy(stood, stood + 4, stood_);  // you hear them go over
            return in.hold ? "started by itself" : "it moves: started by itself";
        }
        const char* what = in.press ? press() : nullptr;
        const char* then = run(in, dt);
        return then ? then : what;
    }

    // The top line of the display. key: its name. {up} is for cfg::named.
    std::string cue() const {
        switch (stage) {
            case Dark: return "BATTERY";
            case Battery: return stopping_ ? "BATTERY OFF" : "STARTER";
            case Cranking: return fuelNow() ? "FUEL" : temp > kCool ? "COOLING" : "WAIT";
            case LightUp: return "LIGHT-UP";
            case Idle: return stopping_ ? "CUT THE FUEL" : "THROTTLE";
            case RunUp: return "WAIT FOR ROTOR";
            default: return ready() ? "READY" : "";
        }
    }
    std::string note(const std::string& key) const {
        char b[96];
        switch (stage) {
            case Dark: return stopping_ ? key + ": start again" : key;
            case Idle: return stopping_ ? key + ", or hold it: back to full" : key;
            case Battery:
                std::snprintf(b, sizeof b, "%s%s",
                              hot_   ? "Hot start. Cool it: "
                              : dry_ ? "It didn't light. "
                                     : "",
                              key.c_str());
                break;
            case Cranking:
                if (fuelNow()) return key + " now";
                if (temp > kCool)
                    std::snprintf(b, sizeof b, "%.0f °C, fuel below %.0f °C", sys::celsius(temp),
                                  std::floor(sys::celsius(kCool) / 10) * 10);
                else
                    std::snprintf(b, sizeof b, "N1 %.0f %%, fuel at 15 %%", n1 * 100);
                break;
            case LightUp: std::snprintf(b, sizeof b, "N1 %.0f %%, watch the TOT", n1 * 100); break;
            case RunUp: std::snprintf(b, sizeof b, "Rotor %.0f %%", rotor * 100); break;
            case Off: return ready() ? "{up} to lift off" : "";
            default: return key;
        }
        return b;
    }
    // ---- the panel with the switches ----
    enum Control { BatterySwitch, StarterSwitch, FuelSwitch, Throttle };
    bool isOn(Control c) const {  // where it stands
        switch (c) {
            case BatterySwitch: return power();
            case StarterSwitch: return stage == Cranking || (stage == LightUp && n1 < 0.5);  // lets go by itself
            case FuelSwitch: return lit();
            default: return stage == RunUp || stage == Off;
        }
    }
    // The sound of the control that moved since the last look, null none. Starting by itself moves several: only the
    // heaviest is heard. After begin() call it once to forget where they stood.
    const char* click() {
        const char* s = nullptr;
        for (const int i : {int(StarterSwitch), int(BatterySwitch), int(FuelSwitch), int(Throttle)}) {
            const bool now = isOn(Control(i));
            if (now != stood_[i]) s = kClicks[i * 2 + !now];
            stood_[i] = now;
        }
        return s;
    }
    static constexpr const char* kClicks[] = {"sw_battery_on", "sw_battery_off", "sw_starter_on",  "sw_starter_off",
                                              "sw_fuel_on",    "sw_fuel_off",    "sw_throttle_on", "sw_throttle_off"};
    int next() const {  // the control to move now, -1 there is nothing to do. Off for good is not a request
        switch (stage) {
            case Dark: return stopping_ ? -1 : BatterySwitch;
            case Battery: return stopping_ ? BatterySwitch : StarterSwitch;
            case Cranking: return fuelNow() ? FuelSwitch : -1;
            case Idle: return stopping_ ? FuelSwitch : Throttle;
            default: return -1;
        }
    }
    std::string order() const {
        switch (next()) {
            case BatterySwitch: return stopping_ ? "BATTERY OFF" : "BATTERY ON";
            case StarterSwitch: return "STARTER ON";
            case FuelSwitch: return stopping_ ? "FUEL OFF" : "FUEL ON";
            case Throttle: return "THROTTLE TO FLY";
            default: return stage == Dark ? "ENGINE OFF" : cue();
        }
    }
    std::string why() const {  // the last try went wrong
        return stage != Battery || stopping_ ? ""
               : hot_                        ? "Hot start, fuel cut. Cool the engine with the starter"
               : dry_                        ? "It didn't light. Is there fuel?"
                                             : "";
    }
    double progress() const {  // 0..1 of what is waited for, -1 nothing
        if (next() >= 0) return -1;
        switch (stage) {
            case Cranking: return temp > kCool ? kCool / temp : n1 / 0.24;
            case LightUp: return std::min(1.0, n1 / kIdle);
            case RunUp: return rotor;
            default: return -1;
        }
    }
    double enough() const { return stage == Cranking && temp <= kCool ? kFuelAt / 0.24 : 0; }  // on the same scale
    bool good() const { return stage == Dark || stage == Battery || stage == Idle || fuelNow() || !on(); }  // your turn

private:
    static constexpr double kMoves = 0.09;  // the engine speed at which the rotor begins to move
    static constexpr double kCool = 0.3, kIdle = 0.62, kStarter = 25;  // the starter gives up after that, seconds
    double time_ = 0, ready_ = 0, peak_ = 0, away_ = 0;                // time_: in this stage
    bool stood_[4] = {true, false, true, true};                        // as with the engine running
    bool hot_ = false, dry_ = false, stopping_ = false;

    bool fuelNow() const { return stage == Cranking && n1 >= kFuelAt && temp <= kCool; }
    const char* to(Stage s, const char* what) {
        stage = s;
        time_ = 0;
        return what;
    }
    const char* press() {
        switch (stage) {
            case Dark: stopping_ = false; return to(Battery, "battery on");
            case Battery:
                if (stopping_) return to(Dark, "battery off");
                hot_ = dry_ = false;
                return to(Cranking, "starter");
            case Cranking:
                // The less air goes through, the hotter it burns; what is still hot from the last time adds to it.
                peak_ = n1 < 0.12 ? 1.05 + (0.12 - n1) * 4 : std::max(0.7, 1 - (n1 - 0.12) * 5);
                peak_ += std::max(0.0, temp - kCool);
                return to(LightUp, "fuel");
            case Idle:
                if (stopping_) return to(Battery, "fuel cut");
                return to(RunUp, "throttle open");
            default: return nullptr;  // nothing to do but wait
        }
    }
    // The rotor is heavy: it creeps at first, one turn in some seconds, and gathers speed the faster it already is.
    static constexpr double kCreep = 0.03, kSlow = 0.65;
    void turn(double dt, double most) {
        if (rotor > most) return coast(dt);
        rotor = std::min(most, rotor + dt * (0.012 + 0.25 * rotor) * std::min(1.0, (most - rotor) * 8 + 0.1));
    }
    void coast(double dt) { rotor = std::max(0.0, rotor - dt * (0.01 + 0.12 * rotor)); }

    const char* run(const In& in, double dt) {
        const auto go = [&](double& v, double target, double tau) { v += (target - v) * std::min(1.0, dt / tau); };
        switch (stage) {
            case Off: break;
            case Dark:
            case Battery:
                go(n1, 0, 3);
                coast(dt);
                go(temp, 0, 20);
                break;
            case Cranking:
                go(n1, 0.24, 3);
                go(temp, 0, 5);  // air through it cools it
                turn(dt, n1 > kMoves ? kCreep : 0);
                if (time_ > kStarter) return to(Battery, "the starter gives up");
                break;
            case LightUp:
                if (!in.fuel) {
                    dry_ = true;
                    return to(Battery, "no light-up");
                }
                go(n1, n1 < kIdle ? 0.68 : kIdle, 2.5);
                go(temp, n1 < 0.45 ? peak_ : in.warm, n1 < 0.45 ? 0.6 : 1.5);
                turn(dt, n1 > 0.25 ? kSlow : kCreep);
                if (temp > kTooHot) {
                    hot_ = true;
                    return to(Battery, "hot start, fuel cut");
                }
                if (n1 >= kIdle && rotor > kSlow - 0.03) return to(Idle, "idle");
                break;
            case Idle:
                go(n1, kIdle, 1);
                go(temp, in.warm, 1.5);
                turn(dt, kSlow);
                break;
            case RunUp:
                go(n1, 0.85, 1.5);
                go(temp, in.warm, 1.5);
                rotor = std::min(1.0, rotor + 0.08 * dt);
                if (rotor >= 0.98) {
                    reset();
                    ready_ = 4;
                    return "ready";
                }
                break;
        }
        return nullptr;
    }
};
