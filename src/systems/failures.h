// Puts the systems together once a frame: what is broken, what that and the weather do to the flying, and what to show.
// No game code: plugin/plugin.cpp hands over what the game says, tests/failures_test.cpp makes it up.
#pragma once
#include "flight/control.h"
#include "systems/cabin.h"
#include "systems/engine.h"
#include "systems/faults.h"
#include "systems/rotor.h"
#include "systems/weather.h"

class Failures {
public:
    faults::Director director;
    eng::Settings engine;
    wx::Settings weather;  // from the menu
    int randomness = 0;
    sys::Active active;
    sys::Status status;
    bool rotorOff = false;

    explicit Failures(uint64_t seed = 1) : director(seed), sky_(seed * 2 + 1) {}

    // another: not the helicopter you just got out of. fuel: what was in its tank, 0..1.
    void enter(const fl::Heli& h, double fuel = 1) {
        h_ = h;
        engine_.enter(h, fuel);
        rotor_.reset();
        sky_.reset();
        cabin_.reset();
        director.reset();
        active = {};
        status = {};
        rotorOff = wantsFire = false;
        wind_ = {};
    }
    double fuel() const { return engine_.fuel(); }
    void setTemp(double t) { engine_.setTemp(t); }
    // Our physics are off: nothing is broken, nothing blows, the tank stays as it is.
    void off() {
        if (idle_) return;
        idle_ = true;
        director.repairAll();
        rotor_.reset();
        active = {};
        status = {};
        rotorOff = wantsFire = false;
        wind_ = {};
    }

    struct In {
        fl::V3 pos;
        double agl = 0;
        bool flying = false;  // flying: our physics have it
        bool menu = false;
        int picked = 0;  // picked: the failure to test
        double gameWind = -1, rain = 0, snow = 0;
        bool bird = false;     // one has just hit the rotor
        double tank = -1;      // the game's own fuel tank, 0..1, -1 unknown
        bool burning = false;  // the game says it is on fire
        int passengers = 0;
        double density = 1;  // of the air, see fl::airAt
    };
    // Changes what the pilot is told about the helicopter (s), before Pilot::tick. r: what the model said last frame.
    void tick(fl::Sense& s, const In& in, const fl::Readout& r, const hud::Radar& radar) {
        idle_ = false;
        const bool standing = !in.flying && !s.inAir;
        active = director.tick(s.dt, in.flying && !in.menu, standing, in.picked, randomness);
        status = {};
        const double airspeed = fl::len(s.vel - wind_);

        wx::In w;
        w.dt = s.dt;
        w.pos = in.pos;
        w.vel = s.vel;
        w.agl = in.agl;
        w.airspeed = airspeed;
        w.standing = standing;
        w.gameWind = in.gameWind;
        w.rainLevel = in.rain;
        w.snowLevel = in.snow;
        w.bird = in.bird;
        const wx::Out sky = sky_.tick(w, active, radar, weather);
        if (sky.broke) director.start(sky.broke);
        status.wind = sky.part.wind;
        status.rain = sky.part.rain;
        status.ice = sky.part.ice;
        status.birdHit = sky.part.birdHit;
        wind_ = sky.fx.wind;

        const rotor::Faults::Out rot = rotor_.tick(s.dt, active, r, airspeed, standing);
        status.blade = rot.part.blade;
        status.hydraulics = rot.part.hydraulics;
        status.gearbox = rot.part.gearbox;
        status.pedalsStuck = rot.part.pedalsStuck;
        rotorOff = !rot.rotor;

        // A failure under test needs its system, even if that is switched off otherwise.
        eng::Settings es = engine;
        es.fuel |= in.picked == sys::FuelLeak;
        es.heat |= in.picked == sys::Overheat;
        eng::In e{};
        e.dt = s.dt;
        e.running = s.engine;
        e.standing = standing;
        e.torque = r.torque;
        e.rpm = r.rpm;
        e.airspeed = airspeed;
        e.agl = in.agl;
        e.rain = status.rain;
        e.health = s.engineHealth;
        e.tank = in.tank;
        e.burning = in.burning;
        e.density = in.density;
        const auto motor = engine_.tick(e, active, h_, es);
        status.fuel = motor.part.fuel;
        status.fuelMinutes = motor.part.fuelMinutes;
        status.temp = motor.part.temp;
        status.powerLost = motor.part.powerLost;
        status.leak = motor.part.leak;
        status.fire = motor.part.fire;
        status.refuelling = motor.part.refuelling;
        status.flameout = motor.part.flameout;
        status.fireLeft = motor.part.fireLeft;
        engineStopped = !motor.engine;
        fill = motor.fill;
        wantsFire = motor.wantsFire;

        status.displays = active.of(sys::Displays);
        status.radarOut = active.on(sys::RadarOut);

        s.fx = {};
        fl::mix(s.fx, sky.fx);
        fl::mix(s.fx, rot.fx);
        fl::mix(s.fx, motor.fx);
        s.fx.load += cabin_.tick(s.dt, in.passengers, h_);
        s.fx.air = in.density;
        if (engineStopped) s.engine = false;
        if (rotorOff) s.rotor = false;
        if (active.on(sys::TailRotor) || active.on(sys::WholeTail)) s.tailRotor = false;
        if (active.on(sys::WholeTail)) s.boom = false;
    }
    double fill = -1;            // what the game's tank should hold from now on, -1 leave it
    bool wantsFire = false;      // the engine should be burning: the game is asked for the flames
    bool engineStopped = false;  // by us; the game's engine may well be running

private:
    fl::Heli h_{};
    eng::Engine engine_;
    rotor::Faults rotor_;
    wx::Weather sky_;
    Cabin cabin_;
    fl::V3 wind_;
    bool idle_ = false;
};
