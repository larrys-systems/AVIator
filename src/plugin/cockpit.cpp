#include "plugin/cockpit.h"
#include "display/start_panel.h"
#include <algorithm>
#include <cmath>
#include "game/vicehook.h"

using game::log;

void Cockpit::init() {
    air_.init(getGameVersion(), getGameBase());
    if (!air_.supported()) log("traffic: this game build isn't known, off");
}

void Cockpit::enter(const fl::Heli& h, game::Ent vehicle, bool same) {
    heli_ = &h;
    vehicle_ = vehicle;
    spot_ = {};
    guide_ = {};
    coach_.enter(h);
    judge_.reset();
    voice_.reset();
    warner_.reset();
    tcas_.reset();
    air_.reset();
    if (!same) spool_.enter(game::yes(game::IS_ENTITY_IN_AIR, vehicle));
}

hud::Data Cockpit::tick(const fl::Sense& s, fl::V3 pos, double rest, const ColdStart& start) {
    time_ += s.dt;
    hud::Data d;
    d.pos = pos;
    readState(d, s, rest, start);
    const bool airborne = d.flying || s.inAir;
    findSpot(d);
    coachGlide(d, s);
    guideDown(d, s, rest, airborne);
    judgeLanding(d, s);
    if (start.on() || (start.ready() && d.standing)) {
        d.cue = start.cue();
        d.note = cfg::named(start.note(cfg::startPrompt(cfg_)), cfg_);
        d.cueGood = start.good();
        d.result.clear();
        d.start = hud::startOf(start, cfg::startPrompt(cfg_));
        d.start.note = cfg::named(d.start.note, cfg_);
    }
    watchTraffic(d, s, airborne);
    warn(d, s, airborne);
    return d;
}

void Cockpit::readState(hud::Data& d, const fl::Sense& s, double rest, const ColdStart& start) {
    d.sys = failures_.status;
    d.m = s.m;
    d.vel = s.vel;
    d.vne = heli_->vne;
    d.time = time_;
    double agl = s.height - rest;                                         // the game's ground
    if (scanner_.below >= 0) agl = std::min(agl, scanner_.below - rest);  // roofs, decks, vehicles
    if (d.pos.z - rest > 0) agl = std::min(agl, d.pos.z - rest);          // the sea, not its bed
    d.agl = std::max(0.0, agl);
    const fl::Readout& r = pilot_.model.out;
    d.flying = pilot_.active;
    d.standing = !d.flying && !s.inAir;
    if (d.flying) {
        d.g = r.thrustG;
        d.torque = r.torque;
        d.vrs = r.vrs;
        d.slip = r.slip;
    }
    if (start.on()) {  // the game only knows on and off: what the instruments show is worked out
        spool_.rpm = start.rotor;
        if (d.sys.temp >= 0) d.sys.temp = start.temp;
        d.dark = !start.power();
    } else
        spool_.tick(s.dt, s.engine, s.inAir, d.flying, r.rpm);
    d.rpm = spool_.rpm;
    d.collective = d.flying ? pilot_.collective : 0;
    d.hover = !pilot_.holding ? 0 : pilot_.anchored() ? 2 : 1;
    d.engine = s.engine;
    d.rotor = s.rotor;
    d.tail = s.tailRotor;
    d.boom = s.boom;
    d.pitch = s.pitch;
    d.roll = s.roll;
    d.yaw = s.yaw;
}

// The map waypoint is where you want to land.
void Cockpit::findSpot(hud::Data& d) {
    const DWORD now = GetTickCount();
    if (game::due(now, nextWaypoint_)) {
        nextWaypoint_ = now + 250;
        const bool on = game::yes(game::IS_WAYPOINT_ACTIVE);
        const fl::V3 at = on ? game::v3(game::call<game::Vec>(game::GET_WAYPOINT_COORDS)) : fl::V3{};
        spot_.follow(on && fl::finite(at), at, d.pos);
    }
    if (game::due(now, nextLook_)) {
        nextLook_ = now + 700;
        scanner_.look(spot_, d.pos, vehicle_);
    }
    d.wpt = spot_.on;
    d.wptAt = spot_.at;
}

// The engine is out: how to get down.
void Cockpit::coachGlide(hud::Data& d, const fl::Sense& s) {
    const int help = cfg_.n(cfg::Autorot);
    if (help) {
        autorot::In in;
        in.dt = s.dt;
        in.flying = d.flying;
        in.engine = s.engine;
        in.rotor = s.rotor;
        in.boom = s.boom;
        in.fx = s.fx;
        in.m = s.m;
        in.vel = s.vel;
        in.agl = d.agl;
        in.up = s.up;
        in.collective = pilot_.collective;
        in.rpm = d.rpm;
        in.lever = pilot_.lever;
        const bool was = coach_.on();
        const autorot::Cue before = coach_.cue;
        coach_.tick(in, pilot_.tune);
        if (coach_.on() != was)
            log("autorotation: %s at %.1f m, %.0f m/s, %.1f m/s down, rotor %.2f", was ? "over" : "begins", d.agl,
                std::hypot(s.vel.x, s.vel.y), -s.vel.z, d.rpm);
        else if (coach_.on() && coach_.cue != before && cfg_.on(cfg::DebugLog))
            log("autorotation: %s at %.1f m, %.1f m/s down, rotor %.2f, nose wanted at %.0f",
                cfg::named(coach_.text(), cfg_).c_str(), d.agl, -s.vel.z, d.rpm, coach_.wantPitch);
    } else if (coach_.on())
        coach_.tick({}, pilot_.tune);
    sinceGlide_ = coach_.on() ? 0 : sinceGlide_ + s.dt;
    if (coach_.on()) {
        d.glide.on = true;
        d.glide.lower = coach_.cue == autorot::Cue::Lower;
        d.glide.slow = coach_.slow(d.rpm);
        d.glide.pitch = coach_.wantPitch;
        d.glide.reach = coach_.reach;
        d.glide.drift = coach_.drift;
        if (coach_.phase == autorot::Phase::Glide)
            d.glide.speed = std::max(1.0, fl::len(s.vel) + coach_.wantSpeed - coach_.fast);
        d.cue = cfg::named(coach_.text(), cfg_);
        d.note = cfg::named(coach_.note(pilot_.lever), cfg_);
        d.cueGood = coach_.good();
    }
    if (const autorot::Say c = coach_.say(s.dt); c.clip && help == 2) speaker_.say({c.clip, c.rank});
}

// The way to the waypoint. Without an engine it has to wait.
void Cockpit::guideDown(hud::Data& d, const fl::Sense& s, double rest, bool airborne) {
    const double z = d.pos.z - rest;
    guide_.update(spot_, d.pos, z, s.vel, s.m, d.agl, d.vne, cfg_.n(cfg::Guidance) && airborne && !coach_.on());
    if (!guide_.active) return;
    d.guided = true;
    d.spotKnown = spot_.known;
    d.over = guide_.over;
    d.wantSpeed = guide_.wantSpeed;
    d.wantAlt = d.pos.z + guide_.wantHeight - guide_.height;
    d.cue = guide_.text();
    d.cueGood = guide_.cue == guide::Cue::OnPath || guide_.cue == guide::Cue::Land || guide_.cue == guide::Cue::Ease;
    char b[64];
    std::snprintf(b, sizeof b, guide_.over ? "%.1f m to the spot" : "%.0f m to the spot", guide_.dist);
    d.note = spot_.water ? "SPOT IS WATER" : spot_.uneven ? "SPOT IS UNEVEN" : b;
}

void Cockpit::judgeLanding(hud::Data& d, const fl::Sense& s) {
    const bool contact = d.agl < 0.6 && (!s.inAir || s.collided || d.agl < 0.06);
    const bool hurt =
        !s.tailRotor || s.fx.pedalsStuck || s.fx.heavy > 0.3 || s.fx.power * s.fx.drive < 0.85 || !s.engine;
    const double off = spot_.on ? std::hypot(spot_.at.x - d.pos.x, spot_.at.y - d.pos.y) : 1e9;
    const guide::Score& c = judge_.last;
    if (judge_.tick(s.dt, contact, d.agl, s.vel, off < 60 ? off : -1, hurt, s.m.f, sinceGlide_ < 1)) {
        log("%s%s: %d of 100, %.1f m/s down, drift %.1f m/s, %.1f m off", c.engineOut ? "engine out, " : "", c.word,
            c.points, c.sink, c.drift, c.off);
        speaker_.say({c.clip, 1});
        if (c.off >= 0) spot_.finish();
    }
    if (judge_.shown >= 8 || d.agl >= 3 || !cfg_.on(cfg::HudScore)) return;
    char b[96];
    std::snprintf(b, sizeof b, "%s  %d", c.word, c.points);
    d.result = b;
    d.resultGood = c.points >= 70;
    const int n =
        std::snprintf(b, sizeof b, "%s%.1f m/s down   drift %.1f", c.engineOut ? "engine out   " : "", c.sink, c.drift);
    if (c.off >= 0) std::snprintf(b + n, sizeof b - n, "   %.1f m off", c.off);
    d.resultNote = b;
}

void Cockpit::watchTraffic(hud::Data& d, const fl::Sense& s, bool airborne) {
    const int help = cfg_.n(cfg::Traffic);
    if (!help || !air_.supported()) return;
    const bool worked = air_.works;
    const auto& seen = air_.read(d.pos, heli_->key, GetTickCount());
    if (air_.works && !worked)
        log("traffic: works, %d aircraft among %d vehicles, you are %.1f m from where you should be", air_.aircraft,
            air_.vehicles, air_.offset);
    else if (!air_.works && worked)
        log("traffic: your helicopter isn't in the game's list (%d aircraft, %d vehicles), off for now", air_.aircraft,
            air_.vehicles);
    tcas_.see(seen, s.dt);
    traffic::Own me;
    me.pos = d.pos;
    me.vel = s.vel;
    me.heading = std::atan2(s.m.f.x, s.m.f.y);
    me.agl = d.agl;
    me.airborne = airborne && d.agl > 3 && !coach_.on();  // without an engine there is no climbing out of the way
    const traffic::Say say = tcas_.tick(me, s.dt);
    d.avoid = tcas_.sense;
    d.trafficText = tcas_.text;
    for (const traffic::Plane& p : tcas_.planes)
        if (p.moving < 30) d.traffic.push_back({p.pos, p.vel.z, int(p.level)});
    if (say.clip.empty()) return;

    const traffic::Plane* worst = nullptr;
    for (const traffic::Plane& p : tcas_.planes)
        if (!worst || p.level > worst->level || (p.level == worst->level && p.in < worst->in)) worst = &p;
    if (worst && worst->level >= traffic::Level::Advisory)
        log("traffic: %s (%s, %.0f m away, %+.0f m, %.0f s)", say.clip.c_str(), tcas_.text.c_str(),
            std::hypot(worst->pos.x - d.pos.x, worst->pos.y - d.pos.y), worst->pos.z - d.pos.z, worst->in);
    else
        log("traffic: %s", say.clip.c_str());
    if (help == 2) speaker_.say({say.clip.c_str(), say.rank});
}

void Cockpit::warn(hud::Data& d, const fl::Sense& s, bool airborne) {
    hud::Alert a = warner_.tick(s.dt, d, scanner_.radar);
    // In the flare you know about the engine, and the heights matter more.
    if (coach_.on() && coach_.phase != autorot::Phase::Glide &&
        (a == hud::Alert::EngineOut || a == hud::Alert::FuelOut || a == hud::Alert::LowRotor))
        a = hud::Alert::None;
    voice_.checkAt = cfg_[cfg::CheckHeight];
    voice_.checkMute = coach_.on() || d.avoid;
    speaker_.say(voice_.tick(s.dt, a, d.agl, s.vel.z, airborne, guide_, spot_, cfg_.n(cfg::Guidance) == 2 && !d.avoid,
                             speaker_.busy(), warner_.anew));
    const char* tone = tone_.tick(d.flying, d.rpm);
    speaker_.horn(cfg_.on(cfg::Horn) ? tone : nullptr);
}
