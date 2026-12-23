// The game's helicopters, with figures from the real aircraft each one resembles (rounded; "rates" are by feel).
#pragma once
#include "flight/flight.h"

namespace fl {
//   name, model key, mass, rotor radius, Vne, pitch/roll/yaw deg/s, lag, drag area, power
static const Heli kHelis[] = {
    {"buzzard", 0x964E35F77D2E6F77ull, 1400, 4.2, 72, 62, 105, 85, 0.14, 0.75, 1.50},     // MD 500
    {"cargobob", 0x27169B29EB40B641ull, 15000, 11., 80, 34, 50, 42, 0.26, 4.50, 1.40},    // CH-53
    {"maverick", 0x7261F9EAA39B720Eull, 1450, 5.1, 65, 50, 78, 68, 0.19, 0.95, 1.35},     // Bell 206
    {"polmav", 0x58FC7079F9A30ABAull, 1900, 5.3, 70, 54, 84, 72, 0.17, 1.00, 1.45},       // police AS350
    {"seasparrow", 0xA71A14DE62ABC578ull, 1200, 5.6, 46, 46, 68, 64, 0.22, 1.60, 1.30},   // Bell 47
    {"supervolito", 0x1B71D2901009EB57ull, 2900, 5.6, 78, 50, 78, 64, 0.19, 1.25, 1.45},  // light twin
    {"swift", 0x82DB2B6C2C21A79Aull, 2700, 5.5, 78, 54, 84, 66, 0.18, 0.90, 1.55},        // AW109
    {"valkyrie", 0x8BE72B3190F3264Eull, 4200, 7.3, 62, 44, 65, 58, 0.24, 2.20, 1.35},     // UH-1
    {"volatus", 0xD1AC77F0E14DBC67ull, 5500, 6.7, 82, 46, 70, 58, 0.22, 1.60, 1.52},      // H160
};
}  // namespace fl
