// What can go wrong with the helicopter, and what the parts that work it out tell each other. No game code.
//
//   faults.h   which failure is on: test mode, random failures, one failure leading to another
//   engine.h   fuel, engine temperature, fire, loss of power
//   engine_fire.h  the game's own fire for it
//   rotor.h    blades, hydraulics, pedals, gearbox
//   weather.h  wind, rain, ice, birds
//
// faults.h gives out sys::Active. The other three turn that and the state of the flight into fl::Effects, which
// flight/flight.h flies with, and sys::Status, which the display and the voice tell you about.
#pragma once
#include <algorithm>
#include <cmath>
#include <iterator>
#include "flight/flight.h"

namespace sys {

// The order is the order in the menu and of the test key. None is 0.
enum Fault {
    None,
    TailRotor,
    WholeTail,
    StuckPedals,
    EngineOut,
    PartialPower,
    Overheat,
    FuelLeak,
    EngineFire,
    BladeDamage,
    Hydraulics,
    Gearbox,
    Icing,
    BirdStrike,
    Displays,
    RadarOut,
    kFaults
};
constexpr const char* kFaultNames[] = {"Off",
                                       "Tail rotor broken",
                                       "Whole tail missing",
                                       "Pedals stuck",
                                       "Engine failure",
                                       "Engine loses power",
                                       "Engine overheats",
                                       "Fuel leak",
                                       "Engine fire",
                                       "Damaged rotor blade",
                                       "Hydraulics fail",
                                       "Gearbox fails",
                                       "Ice on the rotor",
                                       "Bird strike",
                                       "Displays fail",
                                       "Radar fails"};
static_assert(std::size(kFaultNames) == kFaults);

// What is broken right now. level: 0 fine .. 1 as bad as it gets (faults.h lets it grow where that makes sense).
struct Active {
    double level[kFaults] = {}, age[kFaults] = {};  // age: seconds since it began
    bool on(Fault f) const { return level[f] > 0; }
    double of(Fault f) const { return level[f]; }
};

// For the display and the voice. Everything at its default means nothing is wrong and nothing to show.
struct Status {
    // engine.h
    double fuel = -1;         // 0..1 of a full tank, -1 fuel isn't simulated
    double fuelMinutes = -1;  // left at the present burn, -1 unknown
    double temp = -1;         // 0 cold .. 1 the red line .. above it, damage. -1 not simulated
    double powerLost = 0;     // 0..1, share of the engine's power that is gone
    bool leak = false, fire = false, refuelling = false, flameout = false;  // flameout: it stopped for want of fuel
    double fireLeft = -1;                                                   // seconds until the engine goes, -1 no fire
    // rotor.h
    double blade = 0, hydraulics = 0, gearbox = 0;  // 0 fine .. 1 worst
    bool pedalsStuck = false;
    // weather.h
    fl::V3 wind{};             // m/s, where the air is going (world axes)
    double rain = 0, ice = 0;  // 0..1
    double birdHit = 99;       // seconds since a bird hit
    // faults.h
    double displays = 0;  // 0 fine .. 1 dark
    bool radarOut = false;
};
}  // namespace sys
