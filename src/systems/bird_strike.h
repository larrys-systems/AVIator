// Did a bird go through the main rotor? No game code: game/birds.h says where the birds are.
#pragma once
#include <algorithm>
#include <cmath>
#include "flight/flight.h"

namespace birds {

constexpr double kThick = 0.6, kBody = 0.3;  // metres above and below the disc that still count, half a bird

// Height of the rotor above the helicopter's origin. rest: the origin's height when it stands on its skids.
inline double hub(double radius, double rest) {
    return 0.35 * radius + 1 - rest;
}

// Where a bird is, seen from the hub: right, forward, up the mast.
inline fl::V3 fromHub(fl::V3 bird, fl::V3 heli, const fl::M3& m, double hub) {
    const fl::V3 d = bird - heli;
    return {fl::dot(d, m.r), fl::dot(d, m.f), fl::dot(d, m.u) - hub};
}

// On the way from a to b (seen from the hub), was it in the disc? A bird passes it in less than a frame.
inline bool throughDisc(fl::V3 a, fl::V3 b, double radius) {
    if (!fl::finite(a) || !fl::finite(b) || !(radius > 0)) return false;
    const fl::V3 d = b - a;
    double from = 0, to = 1;  // the part of the way at the height of the disc
    if (std::fabs(d.z) < 1e-9) {
        if (std::fabs(a.z) > kThick) return false;
    } else {
        const double p = (-kThick - a.z) / d.z, q = (kThick - a.z) / d.z;
        from = std::max(from, std::min(p, q));
        to = std::min(to, std::max(p, q));
        if (from > to) return false;
    }
    const double flat = d.x * d.x + d.y * d.y;
    const double t = flat > 1e-12 ? std::clamp(-(a.x * d.x + a.y * d.y) / flat, from, to) : from;  // nearest the mast
    return std::hypot(a.x + t * d.x, a.y + t * d.y) <= radius + kBody;
}

}  // namespace birds
