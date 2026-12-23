// AVIator flight model. No game code in here, so it can be tested offline.
//
// Axes follow the game: body x = right, y = forward, z = up. Rates are rad/s about those axes:
//   +x nose up, +y roll right, +z yaw left. Units: metres, seconds, kilograms.
//
// Rotor: blade element theory for thrust, momentum theory for the induced flow. Vertical damping, translational lift,
// ground effect, over-pitching and autorotation all come out of that instead of being scripted.
#pragma once
#include <algorithm>
#include <cmath>
#include <cstdint>

namespace fl {

constexpr double kG = 9.81, kRho = 1.225, kPi = 3.14159265358979, kDeg = kPi / 180.0;

struct V3 {
    double x = 0, y = 0, z = 0;
    V3 operator+(V3 b) const { return {x + b.x, y + b.y, z + b.z}; }
    V3 operator-(V3 b) const { return {x - b.x, y - b.y, z - b.z}; }
    V3 operator*(double k) const { return {x * k, y * k, z * k}; }
};
inline double dot(V3 a, V3 b) {
    return a.x * b.x + a.y * b.y + a.z * b.z;
}
inline V3 cross(V3 a, V3 b) {
    return {a.y * b.z - a.z * b.y, a.z * b.x - a.x * b.z, a.x * b.y - a.y * b.x};
}
inline double len(V3 a) {
    return std::sqrt(dot(a, a));
}
inline bool finite(V3 a) {
    return std::isfinite(a.x) && std::isfinite(a.y) && std::isfinite(a.z);
}
inline V3 limit(V3 a, double m) {
    const double l = len(a);
    return l > m ? a * (m / l) : a;
}
inline double clamp(double v, double lo, double hi) {
    return std::min(hi, std::max(lo, v));
}

// How dense the air is at a height above the sea, as a share of what it is down there (standard atmosphere).
// strength: 0 the same everywhere, 1 real, 2 as if you were twice as high.
inline double airAt(double z, double strength) {
    const double h = std::isfinite(z) ? clamp(z, 0, 9000) * strength : 0;
    return std::pow(1 - 2.25577e-5 * std::min(h, 9000.0), 4.25588);
}

struct M3 {  // the body axes, in world space
    V3 r{1, 0, 0}, f{0, 1, 0}, u{0, 0, 1};
    V3 toWorld(V3 b) const { return r * b.x + f * b.y + u * b.z; }
    V3 toBody(V3 w) const { return {dot(w, r), dot(w, f), dot(w, u)}; }
    void turn(V3 w) {  // by a rotation vector, in world space
        const double a = len(w);
        if (a < 1e-9) return;
        const V3 k = w * (1 / a);
        const double c = std::cos(a), s = std::sin(a);
        const auto rot = [&](V3 v) { return v * c + cross(k, v) * s + k * (dot(k, v) * (1 - c)); };
        f = rot(f);
        u = rot(u);
        f = f * (1 / len(f));
        r = cross(f, u);
        r = r * (1 / len(r));
        u = cross(r, f);
    }
};

struct Heli {
    const char* name;
    uint64_t key;  // the game's 64-bit model key
    double mass, radius;
    double vne;                           // m/s; past it the retreating blade stalls
    double pitchRate, rollRate, yawRate;  // deg/s at full input
    double lag;                           // s, how long the body takes to follow the stick
    double flatPlate;                     // m2 of drag area from the front
    double power;                         // engine power available / power needed to hover
};

struct Tuning {
    double assist = 0.8;  // 0 raw airframe .. 1 all cross-coupling trimmed out. Never levels or holds height.
    double cyclic = 1.0, pedals = 1.0;
    double turbulence = 0.3;
    double vortexRing = 1.0;  // 0 off .. 1 like the real thing .. 2 worse
    double tailSpin = 1.0;    // 0 off .. 1 like real .. 2 worse: the tail rotor losing its grip, see Model::loseTail
    double level = 0;         // 0 keeps its tilt .. 1 levels itself when the stick is let go (arcade)
    double agility = 1.0;     // how fast the body answers the stick
    double weight = 1.0;  // 0 nimble .. 1 the real mass .. 2 a loaded truck: inertia, g limit, speed lost in hard turns
    double groundEffect = 1.0;
    double power = 1.0;
    double drag = 1.0;
};

// What damage, fuel and weather do to the flying. The defaults change nothing, bit for bit. Several sources: mix()
// them.
struct Effects {
    double power = 1;  // times what the engine can give: 1 healthy, 0.6 can't hover any more, 0 none
    double drive = 1;  // times the engine torque that reaches the rotor (gearbox)
    double lift = 1;   // times the rotor's thrust for the same blade angle, and its stall limit (ice, a damaged blade)
    double drag = 1;   // times the air resistance
    double load = 1;   // times the helicopter's mass in the table (fuel on board)
    double air = 1;    // times the density of the air at sea level: airAt
    double shake = 0;  // 0..1, the body trembles, on top of what the flight model shakes by itself
    double heavy = 0;  // 0..1, no hydraulics: the stick moves less, slower, and pulls back
    bool pedalsStuck = false;  // the tail rotor keeps the push it had: stuckAt
    double stuckAt = 0;        // tail rotor push it is stuck at, as a torque it balances: 1 = a hover, 0.5 = cruise
    V3 wind{};                 // m/s, the air moves with this (world axes)
};
inline void mix(Effects& a, const Effects& b) {
    a.power *= b.power;
    a.drive *= b.drive;
    a.lift *= b.lift;
    a.drag *= b.drag;
    a.load *= b.load;
    a.air *= b.air;
    a.shake = std::min(1.0, a.shake + b.shake);
    a.heavy = std::max(a.heavy, b.heavy);
    a.wind = a.wind + b.wind;
    if (b.pedalsStuck) {
        a.pedalsStuck = true;
        a.stuckAt = b.stuckAt;
    }
}

struct Controls {
    Effects fx;
    double collective = 0.5;              // 0..1; 0.5 hovers out of ground effect at full rpm
    double pitch = 0, roll = 0, yaw = 0;  // -1..1: nose up, roll right, yaw left
    bool engine = true, tailRotor = true;
    bool boom = true;   // false: the whole tail is gone, rotor, fin and all
    bool rotor = true;  // false: the blades are gone, there is nothing left to fly with
};

struct Readout {
    double thrustG = 1, torque = 1, rpm = 1, vrs = 0 /* 0..1, how far the vortex ring has built up */, airspeed = 0,
           over = 0;
    double slip = 0;  // 0..1, how far the tail rotor has lost its grip
    double tail = 1;  // the tail rotor's push, as the torque it balances: 1 a hover, like Effects::stuckAt
    double margin =
        2;  // power there is / power the blades ask for. Under 1 something has to give: lift, then rotor speed
};

class Model {
public:
    V3 vel, rates;  // world velocity, body rates
    Readout out;

    void reset(const Heli& h, V3 v, V3 bodyRates) {
        h_ = h;
        vel = v;
        rates = bodyRates;
        rpm_ = 1;
        strain_ = 1;
        ring_ = slip_ = 0;
        disc_ = {bodyRates.x, bodyRates.y, 0};
        gust_ = {};
        out = {};
        wobble_ = sloppy_ = fall_ = {};
        beat_ = noTail_ = 0;
        area_ = kPi * h.radius * h.radius;
        const double ct = h.mass * kG / (kRho * area_ * kTip * kTip);
        sigma_ = ct / 0.075;
        lamHover_ = std::sqrt(ct / 2);
        thetaHover_ = 3 * (2 * ct / (sigma_ * kLift) + lamHover_ / 2);
        lamI_ = lamHover_;
        powerHover_ = shaftPower(h.mass * kG, lamHover_ * kTip, 0, 0, 1);
    }

    void step(const Controls& c, const M3& m, double height, const Tuning& t, double dt) {
        const int n = std::max(1, int(std::ceil(dt / 0.006)));
        for (int i = 0; i < n; ++i) sub(c, m, height, t, dt / n);
    }

    // How much of the usual help there is from the engine: 1 it carries the rotor, 0 too weak to matter, that's a
    // glide.
    static double alive(const Effects& fx) { return clamp((fx.power * fx.drive * fx.drive - 0.05) / 0.35, 0, 1); }
    // Power to hover out of ground effect, as a share of what a sound helicopter of the usual weight needs. Thin air
    // costs a little more: a faster wash, but less drag on the blades.
    static double toHover(const Effects& fx) {
        return std::pow(std::max(fx.load, 0.1), 1.5) * std::pow(fx.air, -0.25) + rough(fx);
    }
    // What the air does to a body moving through it (body axes), m/s2.
    V3 drag(V3 air, const Effects& fx, const Tuning& t) const {
        const double k = 0.5 * kRho * fx.air * t.drag * len(air) * fx.drag / (h_.mass * fx.load),
                     c = 0.020 * fx.air * fx.drag;
        return {-air.x * (k * h_.flatPlate * 6 + c), -air.y * (k * h_.flatPlate + c),
                -air.z * k * h_.flatPlate * (air.z < 0 ? 9 : 5)};
    }
    V3 steady() const { return rates - wobble_; }  // how it turns, without the trembling: nobody steers against that
    void spin(double rpm) { rpm_ = rpm; }          // the rotor speed to start with, when it isn't a full one

private:
    static double rough(const Effects& fx) {  // blades that lift badly drag as well
        return 0.6 * (1 / clamp(fx.lift, 0.2, 1) - 1);
    }
    static constexpr double kTip = 210, kLift = 5.7, kCd0 = 0.011, kPitchRange = 0.22;
    Heli h_{};
    double area_ = 1, sigma_ = 0.05, lamHover_ = 0.04, thetaHover_ = 0.14, lamI_ = 0.04, powerHover_ = 1, rpm_ = 1,
           strain_ = 1, ring_ = 0, slip_ = 0;
    V3 gust_, disc_;             // disc_: where the tilt of the rotor disc is driving the body, x and y
    V3 wobble_, sloppy_, fall_;  // damage: the part of rates that isn't the stick's, trembling or falling over; the
                                 // stick wandering without hydraulics; toppling without a tail (world)
    double beat_ = 0,
           noTail_ = 0;  // where the rotor is in its turn, for the trembling; seconds since the tail came off
    uint32_t seed_ = 0x1234567;

    double noise() {  // -1..1
        seed_ ^= seed_ << 13;
        seed_ ^= seed_ >> 17;
        seed_ ^= seed_ << 5;
        return double(seed_) / 2147483648.0 - 1.0;
    }
    double shaftPower(double thrust, double vi, double vc, double mu, double rpm, double loading = 0,
                      double density = 1) const {
        const double tip = kTip * rpm;
        // Blades worked close to the stall drag much more: what costs you the rotor when you pull too hard.
        const double load = std::max(0.0, loading - 0.10), cd = kCd0 * std::min(15.0, 1 + 1000 * load * load);
        return thrust * (1.15 * vi + vc) +
               kRho * density * area_ * tip * tip * tip * sigma_ * cd / 8 * (1 + 4.65 * mu * mu);
    }

    // Loss of tail rotor effectiveness. The rotor turns left seen from above, so power turns the nose right and the tail
    // rotor holds it. Slow, at high power, with the air coming from the left it works in its own wash or in the main
    // rotor's, and lets go within about three seconds, twice as fast with right pedal; air from behind pushes the tail round as well. Once the nose swings
    // round by itself the turn keeps it going from any side. Left pedal, less power or more speed end it. Returns what
    // that adds to the turn, rad/s2. bite: how strong, 0 off. A steep bank is a turn being flown, not this.
    double loseTail(const Controls& c, V3 air, double flow, double torque, double bite, double dt) {
        const double from = std::atan2(air.x, air.y) / kDeg,  // where the air comes from: 0 ahead, -90 left
            left = clamp((-from - 40) / 15, 0, 1) * clamp((from + 165) / 15, 0, 1),
                     behind = 0.4 * clamp((std::fabs(from) - 130) / 20, 0, 1),
                     swing = clamp((-rates.z - 0.5) / 0.5, 0, 1) * clamp((slip_ - 0.25) / 0.2, 0, 1);
        const double feeds = bite <= 0 || !c.engine || !c.rotor
                                 ? 0
                                 : std::max({left, behind, swing}) * clamp((torque - 1.10 + 0.1 * swing) / 0.15, 0, 1) *
                                       clamp((flow - 6 + 3 * swing) / 2.5, 0, 1) * clamp((16 - flow) / 3, 0, 1);
        slip_ += clamp(feeds - slip_, -dt / 0.8, dt / (c.yaw < -0.2 ? 1.6 : 3.2));
        out.slip = slip_;
        return -1.5 * slip_ * bite * torque;
    }

    void sub(const Controls& c, const M3& m, double height, const Tuning& t, double dt) {
        // Gusts: slow random air movement, a little stronger with speed.
        const double gs = t.turbulence * (0.5 + 0.012 * len(vel - c.fx.wind)) +
                          2.5 * std::min(t.vortexRing, 1.5) * ring_,
                     gk = dt / 1.2, gn = gs * std::sqrt(6 * gk);
        gust_ = gust_ * (1 - gk) + V3{noise(), noise(), 0.6 * noise()} * gn;
        const V3 air = m.toBody(vel - gust_ - c.fx.wind);
        const double speed = len(air), help = alive(c.fx), sound = std::min(1.0, c.fx.power * c.fx.drive);
        out.airspeed = speed;

        // ---- rotor ----
        // The same weight in thin air: more blade angle and a faster wash. lamHover, ctHover: a hover up here.
        const double lamHover = lamHover_ / std::sqrt(c.fx.air), ctHover = 0.075 * sigma_ / c.fx.air;
        const double tip = kTip * std::max(rpm_, 0.2);
        const double mu = std::sqrt(air.x * air.x + air.y * air.y) / tip;
        const double lamC = air.z / tip;
        const double theta = thetaHover_ + (clamp(c.collective, 0, 1) - 0.5) * kPitchRange;
        const double lam = lamI_ + lamC;
        // Air from below (a flare, a pull-out) adds lift. Lowering the lever takes that away too, so a hard flare
        // doesn't have to end in a climb. Gentler than the real thing, and only with the engine running.
        const double keep = c.engine && lamC < 0 ? 0.2 + 0.8 * clamp(c.collective / 0.5, 0, 1) : 1;
        double ct = sigma_ * kLift / 2 *
                    (theta / 3 * (1 + 1.5 * mu * mu) - (lamI_ + lamC * (help < 1 ? 1 + (keep - 1) * help : keep)) / 2) *
                    c.fx.lift;
        const double loading = ct / sigma_;  // what the blades are asked for, before the stall caps it
        const double ctMax =
            c.fx.lift * sigma_ * std::max(0.09, 0.19 - 0.030 * t.weight - 0.12 * mu) /
            std::max(1.0,
                     1 + (rpm_ * rpm_ - 1) * t.weight);  // blade stall; a rotor wound up in a flare doesn't lift more
        ct = clamp(ct, -0.3 * ctMax, ctMax);
        // Vortex ring: sinking under power about as fast as the rotor's own wash, it breathes the same air over and
        // over. It takes a second or two to build up. Then there is a limit to the lift, whatever the lever asks for,
        // and more lever only feeds it: the sink runs away to about twice the speed of the wash. Clean air from the
        // side ends it, so fly out of it. It needs a powered rotor and a real descent (a hard turn at a steep bank
        // isn't one), and it never starts in a landing flare, below 25 m. One from higher up follows you all the way
        // down.
        const double x = lamC / lamHover, wash = lamHover * kTip,
                     across = std::max(mu * tip, std::hypot(vel.x - c.fx.wind.x, vel.y - c.fx.wind.y)),
                     fed = 0.6 * clamp(ring_ - 0.25, 0, 0.6);  // fed: once it has formed, less sink keeps it going
        const double feeds = t.vortexRing <= 0 || !c.engine || !c.rotor
                                 ? 0
                                 : help * clamp((-x - 0.74 + fed) / 0.12, 0, 1) * clamp((3 + x) / 0.5, 0, 1) *
                                       clamp((0.95 - across / wash) / 0.4, 0, 1) *
                                       clamp(((c.fx.wind.z - vel.z) / wash - 0.62 + fed) / 0.12, 0, 1) *
                                       clamp((c.collective - 0.05) / 0.15, 0, 1) *
                                       (ring_ > 0.25 ? 1 : clamp((height - 25) / 15, 0, 1));
        ring_ += clamp(feeds - ring_, -dt / 1.0, dt / 1.6);
        if (ring_ > 0) {
            const double bite = std::min(t.vortexRing, 2.0);
            const double most = std::max(0.15, 1 + 0.25 * std::max(0.0, 1 - bite) - 0.4 * bite +
                                                   0.4 * bite * clamp((-x - 1) / (0.6 + 0.3 * bite), 0, 1.5) -
                                                   0.3 * bite * std::max(0.0, c.collective - 0.5));
            ct += (std::min(ct, ctHover * most) - ct) * ring_;
        }

        double lamTarget = std::max(ct, 0.0) / (2 * std::sqrt(mu * mu + lam * lam + 1e-6));
        // Coming down into its own wash at low forward speed: momentum theory has no answer there, so measured data.
        const double slow = clamp(1.4 - mu / lamHover, 0, 1);
        if (x < 0 && slow > 0) {
            const double xx = std::max(x, -2.0);
            const double li = lamHover * (1 + xx * (-1.125 + xx * (-1.372 + xx * (-1.718 + xx * -0.655))));
            const double w = slow * clamp((2.4 + x) / 0.4, 0, 1);
            lamTarget += (std::min(li, 2 * lamHover) * std::sqrt(clamp(ct / ctHover, 0, 2)) - lamTarget) * w;
        }
        if (t.groundEffect > 0) {
            const double hub = std::max(height, 0.0) + 0.35 * h_.radius + 1.0, q = h_.radius / (4 * hub);
            const double fade = 1 / (1 + std::pow(mu / std::max(lamHover, 1e-3), 2));
            lamTarget *= 1 - std::min(0.4, q * q * 1.6) * fade * t.groundEffect;
        }
        lamI_ += (clamp(lamTarget, 0, 4 * lamHover) - lamI_) * std::min(1.0, dt / 0.08);

        const double thrust = ct * kRho * c.fx.air * area_ * tip * tip * strain_ * (c.rotor ? 1 : 0);
        const double p = shaftPower(thrust, lamI_ * tip, air.z, mu, rpm_,
                                    c.engine ? (help < 1 ? loading * (1 - help) : 0) : loading, c.fx.air) +
                         rough(c.fx) * powerHover_ * rpm_ * rpm_ * rpm_;
        // Governor: the engine gives what holds 100% rpm, up to what it has. Beyond that the rotor slows down.
        const double avail =
            c.engine && c.rotor ? powerHover_ * h_.power * t.power * c.fx.power * c.fx.drive * c.fx.air : 0;
        const double engine = clamp(p + (1 - rpm_) * 6 * powerHover_, 0, avail);
        // A healthy engine never lets the rotor bog down: asked for too much for too long, you get less lift instead,
        // and all of it back as soon as you ask for less. Only a dead engine can cost you the rotor.
        rpm_ = std::sqrt(clamp(rpm_ * rpm_ + (engine - p) / (powerHover_ * 1.6) * dt, 0.09, 1.21));
        // A weak one, or one that hardly gets its power to the rotor any more, helps less: at half of it not at all.
        const double carry = 1 - clamp((1 - sound) * 2, 0, 1);
        if (c.engine && c.rotor && rpm_ < 0.95 * carry)
            rpm_ = std::min(0.95 * carry, rpm_ + 0.5 * dt + (rpm_ > 0.9 * carry ? 1 : 0));
        if (!c.rotor) rpm_ = std::max(0.3, rpm_ - 0.7 * dt);
        out.margin = c.engine && c.rotor ? std::min(avail / std::max(p / strain_, 1.0), 2.0) : 0;
        const double least = c.engine ? clamp(avail / std::max(p / strain_, 1.0), 0.7, 1) : 1,
                     can = help < 1 ? 1 + (least - 1) * help : least;
        strain_ += (can - strain_) * std::min(1.0, dt / (can < strain_ ? 1.2 : 0.25));
        const double torque = engine / powerHover_ / std::max(rpm_, 0.3);
        out.thrustG = thrust / (h_.mass * c.fx.load * kG);
        out.torque = torque / h_.power;
        out.rpm = rpm_;
        out.vrs = ring_;
        out.over = speed / h_.vne;

        // ---- forces, body axes ----
        const double raw = 1 - clamp(t.assist, 0, 1);
        V3 a = drag(air, c.fx, t);
        a.z += thrust / (h_.mass * c.fx.load);
        // Pulling g isn't free: the loaded disc drags, so a hard turn eats the speed it is flown with.
        const double flow = std::hypot(air.x, air.y),
                     pull = 2.6 * t.weight * std::max(0.0, out.thrustG - 1.1) * clamp(flow / 20, 0, 1);
        if (flow > 1) {
            a.x -= air.x / flow * pull;
            a.y -= air.y / flow * pull;
        }
        const bool tailRotor = c.tailRotor && c.boom, stuck = tailRotor && c.fx.pedalsStuck;
        if (tailRotor) a.x += 0.30 * (stuck ? c.fx.stuckAt : torque) * raw;  // the tail rotor also pushes sideways
        V3 acc = m.toWorld(a);
        acc.z -= kG;
        vel = vel + acc * dt;

        // ---- rotation ----
        const double grip = clamp(0.7 + 0.3 * out.thrustG, 0.7, 1.1) * (1 - 0.3 * ring_ * std::min(t.vortexRing, 1.5)) *
                            (!c.rotor   ? 0.1
                             : c.engine ? 1
                                        : clamp(rpm_ * rpm_, 0.3, 1));
        const double over = clamp((speed / h_.vne - 1) / 0.2, 0, 1),
                     shake = 0.3 * over + 0.5 * ring_ * std::min(t.vortexRing, 1.5);
        const double heavy =
            (1 - 0.10 * t.weight) * (1 - 0.5 * c.fx.heavy);  // no hydraulics: that's all the arm can do
        rates = rates - wobble_;
        double q = c.pitch * h_.pitchRate * kDeg * t.cyclic * grip * heavy;
        // At speed the air holds the tail in line: the steeper the nose stands against the airflow, the less the stick
        // can still add. It only takes from the stick, it never pushes the nose back.
        const double against = std::atan2(-air.z, std::max(air.y, 1.0)) * (q > 0 ? 1 : -1),
                     most = (42 + 60 * clamp((22 - speed) / 14, 0, 1)) * kDeg;
        if (c.boom)
            q *= 1 - t.weight * 0.95 * clamp(against / most, 0, 1) * clamp((speed - 6) / 10, 0, 1) /
                         std::max(1.0, t.weight);
        double r = c.roll * h_.rollRate * kDeg * t.cyclic * grip * heavy;
        q += raw * raw * 0.0016 * air.y + 0.15 * over;  // flapback; retreating blade stall
        if (!c.boom) {
            // Nothing left behind the rotor to balance the nose, and the further it leans the harder it is pulled over.
            // The spin takes the stick away: the body has turned on before a push arrives where it was meant. In the
            // first few seconds a pilot can still hold it up, long enough to drop it from a low hover and no longer.
            const double hand = 1 - 0.95 * std::max(clamp((std::fabs(rates.z) - 2.2) / 1.0, 0, 1),
                                                    clamp((noTail_ - 2.5) / 2, 0, 1)),
                         topple = 0.42 + 0.4 * clamp(speed / 40, 0, 1) + 0.25 * clamp(noTail_ - 2, 0, 4);
            V3 lean = cross({0, 0, 1}, m.u);
            if (m.u.z < 0) lean = lean * (1 / std::max(len(lean), 0.05));
            q *= hand;
            r *= hand;
            fall_ =
                fall_ + (m.toWorld({-0.32 * clamp(out.thrustG, 0.3, 1.5), 0, 0}) + lean * topple - fall_) * (dt / 0.4);
            noTail_ += dt;
        } else {
            noTail_ = 0;
            fall_ = {};
        }
        r += -raw * raw * 0.0045 * air.x - 0.16 * over;  // dihedral effect; same stall
        // Banked at speed it flies round the turn by itself, bank and nose staying where they are; pulling tightens it.
        V3 turn;
        if (tailRotor && c.rotor && m.u.z > 0.15 && air.y > 6) {
            const double w = kG * clamp(m.r.z / m.u.z, -2.2, 2.2) / std::max(speed, 14.0) *
                             clamp((air.y - 6) / 10, 0, 1) * clamp(t.assist * 1.25, 0, 1);
            turn = m.toBody({0, 0, clamp(w, -0.8, 0.8)});
        }
        q += turn.x;
        r += turn.y;
        // Without hydraulics the blades push back at the stick, so it never stays quite where it is held.
        if (c.fx.heavy > 0) {
            sloppy_ =
                sloppy_ * (1 - dt / 0.8) + V3{noise(), noise(), 0} * (0.12 * c.fx.heavy * c.fx.heavy * std::sqrt(dt));
            q += sloppy_.x;
            r += sloppy_.y;
        }
        // The stick tilts the rotor disc, the disc has to get the mass of the body turning, and that mass keeps turning
        // when you let go. Two lags in a row: no instant start, no instant stop.
        const double kd = std::min(1.0, dt * t.agility / (0.012 + 0.32 * h_.lag * t.weight + 0.25 * c.fx.heavy)),
                     kr = std::min(1.0, dt * t.agility / (h_.lag * (1 + 0.45 * t.weight) * c.fx.load));
        disc_.x += (q - disc_.x) * kd;
        disc_.y += (r - disc_.y) * kd;
        rates.x += (disc_.x - rates.x) * kr + noise() * shake * 2.5 * std::sqrt(dt) * 0.3;
        rates.y += (disc_.y - rates.y) * kr + noise() * shake * 2.5 * std::sqrt(dt) * 0.4;

        const double damp = stuck ? 0.8 : tailRotor ? 1.8 / (0.8 + 0.35 * t.weight) : c.boom ? 0.7 : 0.55;
        double yaw = tailRotor && !stuck ? c.yaw * h_.yawRate * kDeg * t.pedals * damp * clamp(rpm_, 0.3, 1) : 0;
        const double held = stuck       ? c.fx.stuckAt
                            : tailRotor ? (1 + (torque - 1) * clamp(t.assist, 0, 1)) * (c.engine ? help : 0)
                                        : 0;  // stuck: more torque than that turns the nose right, less turns it left
        yaw += damp * turn.z;
        yaw += loseTail(c, air, flow, torque,
                        tailRotor && !stuck ? help * t.tailSpin * clamp((m.u.z - 0.7) / 0.15, 0, 1) : 0, dt);
        yaw -= (c.boom ? 0.9 : 1.6) * (torque - held);  // torque reaction, less what the pedals are trimmed for
        if (c.boom)
            yaw -= 0.0022 * air.x * std::fabs(speed);  // the fin turns the nose into the airflow: with speed it flies
                                                       // straight even without a tail rotor
        rates.z += (yaw - damp * rates.z) * dt;
        out.tail = held;
        // Shaking: once per turn of the rotor, round and round, so it doesn't add up; and a rough part that does, and
        // wants holding.
        wobble_ = c.boom ? V3{} : m.toBody(fall_);
        if (c.fx.shake > 0) {
            beat_ += std::max(rpm_, 0.3) * kTip / h_.radius * dt;
            if (beat_ > 2 * kPi) beat_ -= 2 * kPi;
            wobble_ = wobble_ + V3{std::cos(beat_), 1.4 * std::sin(beat_), 0} * (0.35 * c.fx.shake);
            const double jolt = c.fx.shake * c.fx.shake * 0.12 / h_.lag * std::sqrt(dt);
            rates.x += noise() * jolt;
            rates.y += noise() * jolt * 1.4;
        } else
            beat_ = 0;
        if (c.fx.shake > 0 || !c.boom) {
            rates = rates + wobble_;
            wobble_ = wobble_ * std::min(1.0, 3.5 / std::max(len(rates), 1.0));
        }
        rates = limit(rates, 3.5);
    }
};

}  // namespace fl
