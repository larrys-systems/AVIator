// The obstacle radar: short rays through the game's own collision.
#pragma once
#include "advisors/guide.h"
#include "display/hud.h"
#include "game/vicehook.h"

namespace game {

struct Ray {
    bool answered = false, hit = false;
    double dist = 0;
    fl::V3 at, normal;
};
inline Ray cast(fl::V3 from, fl::V3 to, Ent ignore) {
    Ray r;
    const int h = call<int>(SHAPE_PROBE, vec(from), vec(to), -1, ignore, 7);
    if (h <= 0) return r;
    alignas(16) static uint64_t hit[2], end[2], normal[2],
        ent[2];  // must be 16-byte aligned: the native writes whole vectors
    std::memset(hit, 0, sizeof hit);
    std::memset(end, 0, sizeof end);
    std::memset(normal, 0, sizeof normal);
    if (call<uint32_t>(SHAPE_RESULT, h, (uint64_t)hit, (uint64_t)end, (uint64_t)normal, (uint64_t)ent, 0) != 2)
        return r;
    r.answered = true;
    if (!(hit[0] & 0xFF)) return r;
    Vec p;
    std::memcpy(static_cast<void*>(&p), end, sizeof p);
    r.at = v3(p);
    r.dist = fl::len(r.at - from);
    std::memcpy(static_cast<void*>(&p), normal, sizeof p);
    r.normal = v3(p);
    if (!fl::finite(r.normal)) r.normal = {};
    r.hit = fl::finite(r.at) && r.dist <= fl::len(to - from) + 1;
    return r;
}

class Scanner {
public:
    hud::Radar radar;   // what it has seen, for the display and the warnings
    double below = -1;  // metres from the origin to whatever is under us, -1 nothing found
    void reset() {
        radar = {};
        below = -1;
        good_ = bad_ = 0;
    }
    void off() {  // switched off by the pilot
        radar.works = false;
        below = -1;
    }
    void tick(Ent veh, fl::V3 pos, fl::V3 vel, double rest, double dt) {
        radar.tick(dt);
        if (bad_ > 60 || !have_) return;
        LARGE_INTEGER a, b, f;
        QueryPerformanceCounter(&a);
        const fl::V3 under = pos - fl::V3{0, 0, 0.7 * rest};  // starts below the people on board
        const Ray d = cast(under, under - fl::V3{0, 0, 400}, veh);
        d.answered ? (++good_, bad_ = 0) : ++bad_;
        radar.works = good_ > 8 && bad_ < 20;
        below = d.hit ? d.dist + 0.7 * rest : -1;
        const double v = fl::len(vel);
        radar.pathHit = -1;
        if (v > 8) {
            const fl::V3 dir = vel * (1 / v), from = pos + dir * 4;
            const Ray r = cast(from, from + dir * std::min(300.0, v * 7), veh);
            if (r.hit) {
                radar.pathHit = r.dist + 4;
                radar.pathNormal = r.normal;
            }
        }
        // Round the compass, but on the move two of three rays go where we are heading.
        const double track = std::atan2(vel.x, vel.y) / fl::kDeg;
        for (int i = 0; i < rays_; ++i) {
            const bool ahead = v > 12 && i % 3 != 2;
            int slot = ahead ? int(std::floor(track / 5 + 0.5)) - 11 + (front_ = (front_ + 5) % 23)
                             : (round_ = (round_ + 13) % hud::Radar::kSlots);
            slot = ((slot % hud::Radar::kSlots) + hud::Radar::kSlots) % hud::Radar::kSlots;
            const double q = slot * 5 * fl::kDeg;
            const fl::V3 dir{std::sin(q), std::cos(q), 0}, from = pos + dir * 3.5 - fl::V3{0, 0, 0.5 * rest};
            const Ray r = cast(from, from + dir * hud::Radar::kRange, veh);
            if (r.answered) radar.slot[slot] = {r.at, r.hit, 0};
        }
        QueryPerformanceCounter(&b);
        QueryPerformanceFrequency(&f);
        cost_ += ((b.QuadPart - a.QuadPart) * 1000.0 / f.QuadPart - cost_) * 0.02;
        if (++n_ % 300 == 0 && cost_ > 1.5 && rays_ > 2) {
            --rays_;
            log("radar: %.1f ms a frame is too much, down to %d rays", cost_, rays_);
        }
        if (n_ == 300) log("radar: %s, %.2f ms a frame", radar.works ? "works" : "no answer from the game", cost_);
        if (bad_ == 61) log("radar: the game doesn't answer, switched off");
    }
    // The landing spot's surface: five rays from high up, once collision is loaded there. A tree or a car on it shows
    // as uneven.
    void look(guide::Spot& s, fl::V3 pos, Ent veh) {
        if (!have_ || !radar.works || !s.on || std::hypot(s.at.x - pos.x, s.at.y - pos.y) > 450) return;
        const fl::V3 off[5] = {{0, 0, 0}, {4, 0, 0}, {-4, 0, 0}, {0, 4, 0}, {0, -4, 0}};
        double z[5];
        for (int i = 0; i < 5; ++i) {
            const fl::V3 at{s.at.x + off[i].x, s.at.y + off[i].y, 0};
            const Ray r = cast({at.x, at.y, pos.z + 150}, {at.x, at.y, -60}, veh);
            if (!r.hit) return;
            z[i] = r.at.z;
        }
        const bool first = !s.known;
        s.ground(z, 5);
        if (first)
            log("landing spot: surface at %.1f m%s, seen from %.0f m", s.at.z,
                s.water    ? ", water"
                : s.uneven ? ", uneven"
                           : "",
                std::hypot(s.at.x - pos.x, s.at.y - pos.y));
    }
    void init() { have_ = nativeExists(SHAPE_PROBE) && nativeExists(SHAPE_RESULT); }

private:
    bool have_ = false;
    int good_ = 0, bad_ = 0, front_ = 0, round_ = 0, rays_ = 4, n_ = 0;
    double cost_ = 0;
};

}  // namespace game
