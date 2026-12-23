// AVIator controller: turns what the game reports each tick into the velocities to write back.
// Still no game code: tests/flight_test.cpp flies this against a fake game that has its own auto-hover.
#pragma once
#include "flight/flight.h"

namespace fl {

struct Sense {
    Effects fx;  // damage, fuel, weather
    M3 m;
    V3 vel;             // world, as the game reports it now
    double height = 0;  // above ground
    bool inAir = false, collided = false;
    double up = 0, down = 0, pitch = 0, roll = 0, yaw = 0;            // pitch + nose up, roll + right, yaw + left
    bool engine = true, tailRotor = true, boom = true, rotor = true;  // boom: false when the whole tail is gone
    double engineHealth = 1;                                          // 0 dead .. 1 new, -1 the game doesn't say
    double dt = 1.0 / 60;
};
struct Command {  // ang: as the game's setter wants it
    bool active = false;
    V3 vel, ang;
};

enum class Frame { Unknown, World, Body, Broken };

class Pilot {
public:
    Tuning tune;
    bool lever = true;       // the collective is a lever and stays where it was left; false: easy, see easyCollective
    double leverRate = 0.8;  // of its travel per second at full input
    Model model;
    Frame frame = Frame::World;  // seen in game on build 1.0.2.1 (Unknown: find out in flight)
    double collective = 0.5, restHeight = 1e9;
    bool active = false;
    bool holding = false;          // auto hover: on only because the pilot asked for it
    int contacts = 0, upsets = 0;  // for the log: touches, and times something else turned the helicopter
    double lastJolt = 0, attitudeError = 0;
    bool gameRotorDead = false;  // felt, not reported: see feelRotor
    double stockLift = 0;        // m/s2, what the game's own physics does to our climb, gravity included. For the log

    void enter(const Heli& h) {
        h_ = h;
        active = holding = gameRotorDead = false;
        stockLift = 0;
        collective = 0.5;
        restHeight = 1e9;
        stood_ = false;
        airTime_ = groundTime_ = 0;
        sinceFlight_ = 99;
    }
    void release() {
        active = holding = false;
        airTime_ = aliveFor_ = 0;
    }
    bool anchored() const { return holding && anchored_; }
    bool canHold() const {  // it would hold you in the vortex ring
        return active && engine_ && tail_ && able_ && model.out.vrs < 0.5;
    }
    bool engineOk() const { return engine_; }
    void hold(bool on) {
        holding = on && canHold();
        at_ = {};
        trim_ = {};
        turnTrim_ = 0;
        anchored_ = headed_ = level_ = false;
    }

    Command tick(const Sense& in) {
        Sense s = in;
        const double dt = clamp(s.dt, 0.001, 0.1);
        // Two signs of flight, in case the game's own flag doesn't count a helicopter: that flag, or 3 m of height
        // gained.
        stillTime_ = !s.inAir && len(s.vel) < 0.3 ? stillTime_ + dt : 0;
        if (stillTime_ > (active ? 0.4 : 0.0)) {
            restHeight = s.height;
            stood_ = true;
        }
        const bool air = s.inAir || s.height > restHeight + 3;
        hitTime_ = s.collided ? hitTime_ + dt : 0;
        if (!air) {
            groundTime_ += dt;
            airTime_ = 0;
        } else {
            airTime_ += dt;
            groundTime_ = 0;
            restHeight = std::min(restHeight, s.height);
        }
        // What the game says about the engine comes first: 1.000 on a sound helicopter and 0 on the one
        // whose rotor had stopped. A sound engine is never overruled by what we feel.
        if (s.engineHealth >= 0.5) {
            gameRotorDead = false;
            deadFor_ = 0;
        } else if (s.engineHealth >= 0 && s.engineHealth <= 0.001)
            gameRotorDead = true;
        if (!active) {
            sinceFlight_ += dt;
            // A dead rotor stays dead through a landing: a bounce isn't a take-off. The game keeps the helicopter, and
            // lets it fall by itself, until its own physics has really carried it: only a repaired one climbs away or
            // stays up.
            if (gameRotorDead) {
                const bool carried = air && !s.collided && s.height > restHeight + 2 && s.vel.z > -1;
                aliveFor_ = carried ? aliveFor_ + dt * (s.vel.z > 4 ? 2 : 1) : 0;
                if (aliveFor_ > 3) {
                    gameRotorDead = false;
                    deadFor_ = aliveFor_ = 0;
                }
            }
            if (gameRotorDead || !s.rotor) {
                last_ = s.m;
                return {};
            }
            // The game keeps start-up and the ground. We take over once the skids are clear.
            if (!(air && airTime_ > 0.1 && (s.height > restHeight + 0.25 || s.height > 6))) {
                last_ = s.m;
                return {};
            }
            active = true;
            if (sinceFlight_ > 3) collective = 0.55;
            model.reset(h_, s.vel, {});
            if (stood_ && (!s.engine || Model::alive(s.fx) <= 0))
                model.spin(0.4);  // nothing has been turning the rotor down there: no hop on its swing
            sent_ = s.vel;
            want_ = {};
            velBias_ = angBias_ = {};
            axisBias_ = 0;
            stick_ = {};
            contact_ = 0;
            last_ = ref_ = s.m;
            first_ = true;
            deadFor_ = aliveFor_ = quiet_ = 0;
        } else if (groundTime_ > 0.2 && ((lever ? collective < 0.5 : s.up < 0.1) ||
                                         len(s.vel) < 1)) {  // lever up: a touch and go, still ours
            active = holding = false;
            sinceFlight_ = aliveFor_ = 0;
            return {};
        }

        // How the body really turned since the last tick, from its axes.
        const V3 turned = (cross(last_.r, s.m.r) + cross(last_.f, s.m.f) + cross(last_.u, s.m.u)) * (0.5 / dt);
        if (!first_) {
            const V3 dv = s.vel - sent_;
            // A touch is a jolt the stock flight code doesn't explain. The game's collision flag alone isn't enough: it
            // only lowers the bar, except close to the ground.
            // The stock hover pushes along the rotor axis, several g of it when banked near 90 degrees. Away from the
            // ground that is never a touch: taking it for one would hand us its speed, again every tick. Anything
            // harder than it can push is a real hit.
            V3 rest = dv - bias(s.m) * (2 * dt / usualDt_);  // a longer frame holds more of the stock code's work
            const bool flag = s.collided && hitTime_ < 0.5, low = s.height < (stood_ ? restHeight + 1 : 3.5);
            if (!low) {
                const double push = dot(rest, s.m.u), most = kStockPush * dt;
                if (std::fabs(push) < most) rest = rest - s.m.u * push;
            }
            const double jolt = len(rest);
            if (jolt > (flag ? (low ? 0.0 : 0.25 + 5 * dt) : 0.6 + 20 * dt)) {
                if (contact_ <= 0) {
                    ++contacts;
                    lastJolt = jolt;
                }
                contact_ = 0.12;
            }
            learnFrame(turned);
            if (contact_ > 0) {  // touching something: what the game's physics made of it counts, not our plan
                contact_ -= dt;
                if (low)
                    model.vel = s.vel;
                else
                    model.vel = model.vel + rest;  // only what the stock code doesn't explain
                if (len(turned - want_) > 0.5) {   // it really turned us, not just brushed past
                    model.rates = limit(s.m.toBody(turned), 3.5);
                    ref_ = s.m;  // what we learned about the stock flight code stays
                }
            }
            feelRotor(s, dv.z / dt, dt);
            // What the stock flight code added since the last tick: cancel it. Its push along the rotor axis turns with
            // the body, so that part is kept as a number; the rest (gravity, braking) as a world vector. A touch adds
            // nothing to what we know about the rest, and an old value must not pile up while it lasts.
            const V3 miss = dv * 0.5 - bias(s.m);
            const double along = dot(miss, s.m.u);
            if (contact_ <= 0) {
                axisBias_ += along * 0.3;
                velBias_ = limit(velBias_ + (miss - s.m.u * along) * 0.2, 1.0);
            } else {
                axisBias_ = low ? axisBias_ * 0.8 : axisBias_ + along * 0.3;
                velBias_ = velBias_ * 0.8;
            }
            axisBias_ = clamp(axisBias_, -1.0, 1.0);
        }

        usualDt_ += (dt - usualDt_) * 0.05;

        if (gameRotorDead || !s.rotor) s.engine = false;
        engine_ = s.engine;
        tail_ = s.tailRotor && s.boom;
        // Could auto hover work with what is broken? Not without pedals, hardly any hydraulics, or the power to stand
        // still.
        // reserve: what a sound engine can give up here, against what a hover up here needs.
        const double power = s.fx.power * s.fx.drive, reserve = s.fx.air * h_.power * tune.power / Model::toHover(s.fx);
        weak_ = power < 1 || s.fx.lift < 1 || (s.fx.air < 0.95 && reserve < 1.2);
        able_ = !s.fx.pedalsStuck && s.fx.heavy <= 0.7 &&
                ((!weak_ && s.fx.load <= 1) || (power > 0.4 && power * reserve > 1.04));
        if (holding && !canHold()) hold(false);
        Controls c;
        // Keys are on or off, a hand isn't: every input gets a short travel time.
        const auto slew = [&](double& v, double to, double rate) { v += clamp(to - v, -rate * dt, rate * dt); };
        V3 hand = holding ? hover(s, dt) : V3{shape(s.pitch), shape(s.roll), shape(s.yaw)};
        if (tune.level > 0 && !holding && s.boom) selfLevel(s, hand);
        slew(stick_.x, hand.x, 7 * tune.agility);
        slew(stick_.y, hand.y, 7 * tune.agility);
        slew(stick_.z, hand.z, 6 * tune.agility);
        c.pitch = stick_.x;
        c.roll = stick_.y;
        c.yaw = stick_.z;
        double lift = clamp(s.up, 0, 1) - clamp(s.down, 0, 1);
        if (holding && lift > 0)  // auto hover climbs slower rather than let the tail rotor go
            lift *= 1 - 0.8 * clamp((model.out.slip - 0.2) / 0.3, 0, 1);
        if (lever && !holding)
            collective = clamp(collective + lift * leverRate * dt, 0, 1);
        else
            easyCollective(s, lift, dt);
        c.fx = s.fx;
        c.collective = collective;
        c.engine = s.engine;
        c.tailRotor = s.tailRotor;
        c.boom = s.boom;
        c.rotor = s.rotor;

        model.step(c, s.m, s.height - (restHeight < 1e8 && restHeight < s.height ? std::min(restHeight, 3.0) : 0), tune,
                   dt);
        if (!finite(model.vel) || !finite(model.rates)) model.reset(h_, s.vel, {});

        // Steer to the attitude the model says we should have, so a nudge from the stock levelling (or a frame we were
        // not called for) is taken back instead of staying. angBias_ is the steady part of that nudge.
        V3 off = (cross(s.m.r, ref_.r) + cross(s.m.f, ref_.f) + cross(s.m.u, ref_.u)) * 0.5;
        attitudeError = len(off);
        if (attitudeError > 0.35) {  // turned by something stronger than us: accept it
            ref_ = s.m;
            off = {};
            ++upsets;
        }
        if (frame == Frame::Unknown)
            off = {};
        else if (contact_ <= 0)
            angBias_ = limit(angBias_ - off * (15 * dt), 0.8);
        want_ = s.m.toWorld(model.rates);
        ref_.turn(want_ * dt);
        if (frame == Frame::Unknown) {
            ref_ = s.m;
            ref_.turn(want_ * dt);
        }
        sent_ = model.vel - bias(s.m);
        sentAng_ = want_ + off * std::min(9.0, 0.35 / dt) - angBias_;
        last_ = s.m;
        first_ = false;
        Command out;
        out.active = true;
        out.vel = sent_;
        out.ang = frame == Frame::Body ? s.m.toBody(sentAng_) : sentAng_;
        rawAng_ = out.ang;
        return out;
    }

private:
    Heli h_{};
    M3 last_, ref_;
    V3 sent_, want_, sentAng_, rawAng_, velBias_, angBias_, stick_;
    double airTime_ = 0, groundTime_ = 0, sinceFlight_ = 99, contact_ = 0, hitTime_ = 0, stillTime_ = 0,
           usualDt_ = 1.0 / 60, touched_ = 99;
    bool engine_ = true, tail_ = true, able_ = true,
         weak_ = false,  // weak_: less power or lift than it was built with, or hardly enough so high up
        anchored_ = false, headed_ = false, level_ = false;
    V3 at_, trim_, nose_;  // auto hover: metres off the spot (z: off the height), lasting push to lean against, heading
    double turnTrim_ = 0;  // the same push against the nose, with wind on the tail
    bool stood_ = false;   // restHeight was seen standing
    double errWorld_ = 0, errBody_ = 0, size_ = 0;
    int samples_ = 0;
    bool first_ = true;
    double deadFor_ = 0, aliveFor_ = 0, quiet_ = 0;

    // With a badly hurt engine the game may stop the rotor before the health reads 0. Its own physics gives it away:
    // with a live rotor it holds the helicopter up, with a dead one it lets it drop, and we see that in what it adds to
    // our velocity each tick. Only judged when a healthy one is sure to be held: stick at rest, not descending on S,
    // not tilted far. Tilted, or climbing perhaps faster than it would by itself, it takes the very pull of gravity (in
    // the log: 8 to 12 m/s2), and for longer.
    void feelRotor(const Sense& s, double push, double dt) {
        stockLift += (push - stockLift) * std::min(1.0, dt / 0.3);
        quiet_ = std::fabs(s.pitch) + std::fabs(s.roll) > 0.1 || s.down > 0.05 || contact_ > 0 || s.collided
                     ? 0
                     : quiet_ + dt;
        // Only then: a sound one gets pushed down just as hard now and then, at 150 km/h for seconds.
        if (s.engineHealth < 0 || s.engineHealth >= 0.5 || quiet_ < 0.5 || s.m.u.z < 0.8) return;
        const double climb = sent_.z;
        if (!gameRotorDead) {
            const bool strict = climb > 5 || s.m.u.z < 0.94;
            if (climb < -4 || climb > (s.up > 0.5 ? 14 : 0.5)) return;
            const bool falls = strict ? stockLift < -7.5 && stockLift > -13 : stockLift < -3;
            deadFor_ = std::max(0.0, deadFor_ + (falls ? (strict ? 0.67 : 1) * dt : -2 * dt));
            if (deadFor_ > 1) {
                gameRotorDead = true;
                aliveFor_ = 0;
            }
        } else if (climb < 0 && climb > -16) {  // repaired: it catches the fall, which no dead rotor does
            aliveFor_ = std::max(0.0, aliveFor_ + (push > 3 ? dt : -2 * dt));
            if (aliveFor_ > 1) {
                gameRotorDead = false;
                deadFor_ = 0;
            }
        }
    }

    // Optional and off by default: with the stick let go, an axis is flown back to level, through the same rotor and
    // inertia.
    void selfLevel(const Sense& s, V3& hand) const {
        const double lag = h_.lag * (1 + 0.45 * tune.weight) * s.fx.load + 0.012 + 0.32 * h_.lag * tune.weight +
                           0.25 * s.fx.heavy,
                     ka = 0.60 / lag * tune.agility * tune.level;
        V3 e = s.m.toBody(cross(s.m.u, {0, 0, 1}));
        if (s.m.u.z < 0) e = e * (1 / std::max(len(e), 0.05));
        e = e - V3{model.steady().x, model.steady().y, 0} * (0.5 * lag / tune.agility);
        const double grip = kDeg * tune.cyclic * (1 - 0.10 * tune.weight) * (1 - 0.5 * s.fx.heavy),
                     most = 0.25 + 0.75 * tune.level;
        if (std::fabs(s.pitch) < 0.02) hand.x = clamp(e.x * ka / (h_.pitchRate * grip), -most, most);
        if (std::fabs(s.roll) < 0.02) hand.y = clamp(e.y * ka / (h_.rollRate * grip), -most, most);
    }

    // Auto hover: works the stick and pedals like a pilot would, through the same rotor and the same inertia. It
    // brakes, then stays over the spot. With it on, the stick asks for a slow drift instead of a tilt.
    V3 hover(const Sense& s, double dt) {
        const double lag = h_.lag * (1 + 0.45 * tune.weight) * s.fx.load + 0.012 + 0.32 * h_.lag * tune.weight +
                           0.25 * s.fx.heavy,
                     ka = 0.60 / lag * tune.agility, kv = 0.26 * ka, kp = 0.30 * kv;
        const V3 v{model.vel.x, model.vel.y, 0};
        const bool asked = std::fabs(s.pitch) + std::fabs(s.roll) > 0.02;
        V3 f{s.m.f.x, s.m.f.y, 0};
        if (len(f) < 0.2) f = {-s.m.u.x, -s.m.u.y, 0};
        f = f * (1 / std::max(len(f), 1e-6));
        const V3 r{f.y, -f.x, 0};
        // Standing still in a wind means leaning into it: that much is known, the rest is learned like without wind.
        const bool windy = len(s.fx.wind) > 0;
        const V3 blown = windy ? s.m.toWorld(model.drag(s.m.toBody(s.fx.wind * -1), s.fx, tune)) : V3{};
        const V3 rest = V3{-blown.x, -blown.y, kG} * (1 / len({blown.x, blown.y, kG}));
        if (asked)
            anchored_ = false;
        else if (!anchored_ && len(v) < 0.7 && (windy ? dot(s.m.u, rest) : s.m.u.z) > 0.998) {
            anchored_ = true;
            at_.x = at_.y = 0;
        }
        if (anchored_) {
            at_.x += v.x * dt;
            at_.y += v.y * dt;
            if (std::hypot(at_.x, at_.y) > 15) anchored_ = false;
        }
        const V3 want = asked       ? f * (-8 * shape(s.pitch)) + r * (6 * shape(s.roll))
                        : anchored_ ? limit(V3{at_.x, at_.y, 0} * -kp, 2)
                                    : V3{};
        if (anchored_) trim_ = limit(trim_ + (want - v) * (0.20 * kv * kv * dt), 1);
        const V3 push = r * (0.30 * model.out.torque * h_.power *
                             (1 - clamp(tune.assist, 0, 1)));  // the tail rotor's, as in the model
        const V3 acc = limit((want - v) * kv + trim_ - push - V3{blown.x, blown.y, 0},
                             kG * 0.5);  // about 27 degrees of tilt at most
        const V3 up = V3{acc.x, acc.y, kG} * (1 / len({acc.x, acc.y, kG}));
        V3 e = s.m.toBody(cross(s.m.u, up));
        if (dot(s.m.u, up) < 0) e = e * (1 / std::max(len(e), 0.05));  // on its back: all it has
        e = e - V3{model.steady().x, model.steady().y, 0} *
                    (0.5 * lag / tune.agility);  // the body carries on turning: lead it
        const double grip = kDeg * tune.cyclic * (1 - 0.10 * tune.weight) * (1 - 0.5 * s.fx.heavy);
        V3 out{clamp(e.x * ka / (h_.pitchRate * grip), -1, 1), clamp(e.y * ka / (h_.rollRate * grip), -1, 1),
               shape(s.yaw)};
        if (std::fabs(s.yaw) > 0.02 || len(v) > 6)
            headed_ = false;  // the nose stays where you leave it
        else if (!headed_ && std::fabs(model.rates.z) < 0.15) {
            headed_ = true;
            nose_ = f;
        }
        if (headed_)
            out.z = clamp(1.6 * std::asin(clamp(cross(f, nose_).z, -1, 1)) / (h_.yawRate * kDeg * tune.pedals), -1, 1);
        if (headed_ && windy) {  // the wind on the fin
            turnTrim_ = clamp(turnTrim_ + out.z * 0.8 * dt, -0.8, 0.8);
            out.z = clamp(out.z + turnTrim_, -1, 1);
        }
        if (headed_ && model.out.slip > 0)  // the tail rotor lets go: pedal at once, before the nose has gone anywhere
            out.z = clamp(out.z + model.out.slip * tune.tailSpin * model.out.torque * h_.power /
                                      (h_.yawRate * kDeg * tune.pedals),
                          -1, 1);
        return out;
    }

    // Up climbs, down sinks, neither carries the weight at whatever tilt you have. It works the lever for you and
    // nothing else: no levelling, no braking of the drift, and past about 60 degrees of tilt there isn't enough lift to
    // carry you.
    void easyCollective(const Sense& s, double lift, double dt) {
        // Gliding: lever down keeps the rotor turning, up spends it to soften the landing. Let go, and it stays where the
        // glide is best, lower while the rotor is slow. Down is all the way down.
        if (!s.engine || s.fx.power * s.fx.drive < 0.25) {
            const double rest = 0.12 * clamp((model.out.rpm - 0.7) / 0.2, 0, 1);
            const double to = lift > 0 ? 0.9 : rest * (1 + lift);
            collective += clamp(to - collective, -2.5 * dt, 1.5 * dt);
            return;
        }
        const double above =
            std::max(0.0, s.height - (stood_ ? std::min(restHeight, 3.0)
                                             : 1.5));  // not stood yet: a usual height of the origin over the skids
        touched_ = s.inAir ? touched_ + dt : 0;
        const bool settle = lift <= 0 && touched_ < 0.6;  // the skids were just down: stay down, don't hop
        const double stop =
            2.0 - 0.6 * std::min(tune.weight, 1.5);  // m/s2 it plans to brake a descent with: the heavier, the earlier
        if (!holding || lift != 0 || s.vel.z * s.vel.z > 1) {
            level_ = false;
            at_.z = 0;
        } else
            level_ = true;
        if (level_) at_.z += model.vel.z * dt;
        const double want =
            settle     ? -1.0
            : level_   ? clamp(-0.7 * at_.z, -2, 2)
            : lift > 0 ? 12 * lift
                       : lift * std::min(holding ? 4.5 : 12.0 - 1.5 * tune.weight, 0.9 + std::sqrt(2 * stop * above));
        const double brake = !settle && lift < 0 && above < 50 && s.vel.z < want + 1
                                 ? stop * lift * lift * std::min(1.0, above / 0.6)
                                 : 0;  // gone at the end, or half an S would hang there
        const double acc =
            clamp((want - s.vel.z) * (1.8 - 0.3 * tune.weight) + brake, -7 + 2 * tune.weight, 9 - 3 * tune.weight);
        double need = clamp((1 + acc / kG) / std::max(s.m.u.z, 0.5), 0.1, 2.2);
        need += (0.2 - need) *
                clamp(-s.m.u.z / 0.25, 0, 1);  // rolled past 90 degrees, lift only pulls you down: ease it off
        if (settle) collective = std::min(collective, 0.42);
        double move = clamp((need - model.out.thrustG) * 2.2, -2.5, 2.5);
        if (weak_) {
            // Not enough power for that: the lever stops where the engine is at its limit, and comes down a little if
            // the rotor slows. More of it would only cost the rotor. In the last metres the swing of the rotor softens
            // the touch.
            const double rpm = model.out.rpm, spend = above < 4 && s.vel.z < want - 0.3 ? 0.80 : 0.97;
            const double limit = std::min(1.5 * (model.out.margin - 1.02), 6 * (rpm - spend));
            move = std::min(move, spend < 0.9 ? 6 * (rpm - spend) : limit);
        }
        collective = clamp(collective + clamp(move, -2.5, 2.5) * dt, 0, 1);
    }

    static constexpr double kStockPush = 70;  // m/s2, the most the stock hover has been seen to push with, and some

    double axisBias_ = 0;
    V3 bias(const M3& m) const { return velBias_ + m.u * axisBias_; }

    static double shape(double v) {
        v = clamp(v, -1, 1);
        return 0.65 * v + 0.35 * v * v * v;
    }

    // Does the setter read world or body axes? Compare both readings of what we sent with how the body turned.
    void learnFrame(V3 turned) {
        if (frame != Frame::Unknown || contact_ > 0) return;
        const V3 asWorld = rawAng_, asBody = last_.toWorld(rawAng_);
        if (len(rawAng_) < 0.06 || len(asWorld - asBody) < 0.04) return;
        const V3 a = turned - asWorld, b = turned - asBody;
        errWorld_ += dot(a, a);
        errBody_ += dot(b, b);
        size_ += dot(rawAng_, rawAng_);
        if (++samples_ < 20) return;
        if (std::min(errWorld_, errBody_) > 0.8 * size_)
            frame = samples_ < 90 ? Frame::Unknown : Frame::Broken;
        else if (std::max(errWorld_, errBody_) > 1.5 * std::min(errWorld_, errBody_))
            frame = errWorld_ < errBody_ ? Frame::World : Frame::Body;
    }
};

}  // namespace fl
