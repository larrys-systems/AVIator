#include "plugin/plugin.h"
#include <algorithm>
#include <cmath>
#include <cstring>
#include "version.h"

using namespace game;

namespace {

bool readAxes(Ent e, fl::M3& m) {  // from points 100 m along each axis: no rotation order or unit to get wrong
    const auto point = [&](Vec offset) { return v3(call<Vec>(GET_OFFSET_IN_WORLD, e, offset)); };
    const fl::V3 o = point({});
    const fl::V3 f = (point({0, 100, 0, 0}) - o) * 0.01, u = (point({0, 0, 100, 0}) - o) * 0.01;
    if (!fl::finite(f) || !fl::finite(u) || std::fabs(fl::len(f) - 1) > 0.05 || std::fabs(fl::len(u) - 1) > 0.05)
        return false;
    m.f = f * (1 / fl::len(f));
    m.r = fl::cross(m.f, u);
    m.r = m.r * (1 / fl::len(m.r));
    m.u = fl::cross(m.r, m.f);
    return true;
}
double control(uint32_t c, double deadzone) {
    const float raw = call<float>(GET_CONTROL_NORMAL, 0, c);
    const double v = std::isfinite(raw) ? fl::clamp(raw, -1, 1) : 0, a = std::fabs(v);
    return a <= deadzone ? 0 : (v < 0 ? -1 : 1) * (a - deadzone) / (1 - deadzone);
}
double heading(fl::V3 nose) {  // degrees, clockwise from north
    return std::fmod(std::atan2(nose.x, nose.y) / fl::kDeg + 360, 360);
}

}  // namespace

void Plugin::run() {
    init();
    for (;;) {
        frame();
        screen_.draw(menu_, heli_ != nullptr, pilot_.holding);  // last, so it's on top
        scriptWait(0);
    }
}

void Plugin::init() {
    store_.load(true);
    applySettings();
    static constexpr uint64_t kNeeded[] = {
        PLAYER_PED_ID,  IS_PED_IN_ANY_VEHICLE, GET_VEHICLE_PED_IS_USING, GET_PED_IN_VEHICLE_SEAT,    GET_ENTITY_MODEL,
        GET_FRAME_TIME, GET_OFFSET_IN_WORLD,   GET_ENTITY_SPEED_VECTOR,  HEIGHT_ABOVE_GROUND,        IS_ENTITY_IN_AIR,
        HAS_COLLIDED,   GET_CONTROL_NORMAL,    SET_ENTITY_VELOCITY,      SET_ENTITY_ANGULAR_VELOCITY};
    for (uint64_t native : kNeeded) {
        if (nativeExists(native)) continue;
        log("this game build has no native 0x%016llX: switched off", (unsigned long long)native);
        showNotification("AVIator: this game version isn't supported");
        for (;;) scriptWait(60000);
    }
    log("%s ready, %d helicopters", kVersion, int(std::size(fl::kHelis)));

    scanner_.init();
    birds_.init();
    shaker_.init();
    pad_.init();
    camera_.init();
    shots_.init();
    speaker_.load(SettingsStore::folder() + L"sounds\\");
    tank_.init(getGameVersion(), getGameBase());
    leftRunning_.init(getGameVersion(), getGameBase());
    cockpit_.init();
    canBlock_ = nativeExists(DISABLE_CONTROL_ACTION);
    canGuard_ = canBlock_ && nativeExists(GET_VEHICLE_ENGINE_HEALTH) && nativeExists(SET_VEHICLE_ENGINE_HEALTH);
    if (!canGuard_) log("the engine can't be protected on the ground in this game version");
    fire_.possible =
        nativeExists(START_ENTITY_FIRE) && nativeExists(STOP_ENTITY_FIRE) && nativeExists(IS_ENTITY_ON_FIRE);
    if (!fire_.possible) log("fire: this game version has none for us, there is no engine fire");
    applySettings();
    toldFrame_ = pilot_.frame;
    menuLast_ = GetTickCount();
}

void Plugin::frame() {
    now_ = GetTickCount();
    pressed_ = {};
    if (due(now_, nextIni_)) {
        nextIni_ = now_ + 1000;
        if (!store_.pending() && store_.load(false)) applySettings();
    }
    runMenu();
    switches();
    if (const Ent v = drivenVehicle(); !(v == vehicle_)) changeVehicle(v);
    if (!vehicle_.ok()) onFoot_ = true;
    if (!cfg_.on(cfg::ManualStart) || !cfg_.on(cfg::Enabled)) leftRunning_.forget();
    leftRunning_.tick(now_);
    if (!heli_) return speaker_.start(nullptr);

    // Held in place by something else (noclip, a cutscene): leave it alone, and start fresh afterwards.
    if (yes(IS_ENTITY_FROZEN, vehicle_)) frozen_ = 15;
    const bool wreck = yes(IS_ENTITY_DEAD, vehicle_);
    if (wreck != wreck_) log("the game says the helicopter is %s", wreck ? "a wreck" : "whole again");
    if (wreck && !wreck_)
        log("wreck: shield %s, on fire %d, health: engine %.3f, body %.3f, fuel tank %.3f, whole %d",
            shielded_ ? "up" : "down", yes(IS_ENTITY_ON_FIRE, vehicle_),
            call<float>(GET_VEHICLE_ENGINE_HEALTH, vehicle_), call<float>(GET_VEHICLE_BODY_HEALTH, vehicle_),
            call<float>(GET_VEHICLE_PETROL_TANK_HEALTH, vehicle_), call<int>(GET_ENTITY_HEALTH, vehicle_));
    if (wreck && !wreck_ && shielded_ && fire_.burning) noFire("the game blew it up all the same");
    if (wreck) shield(false);
    wreck_ = wreck;
    if (frozen_ > 0 || wreck) {
        if (frozen_ > 0) --frozen_;
        pilot_.release();
        hits_.reset();
        vibration_.reset();
        shaker_.stop();
        camera_.stop();
        wasActive_ = false;
        cockpit_.heldInPlace();
        speaker_.horn(nullptr);
        speaker_.start(nullptr);
        return;
    }

    fl::Sense s;
    if (!sense(s)) return;
    const fl::V3 pos = v3(call<Vec>(GET_OFFSET_IN_WORLD, vehicle_, Vec{}));
    if (!s.inAir && fl::len(s.vel) < 0.3 && s.height > 0.2 && s.height < 5) rest_ = s.height;
    if (cfg_.on(cfg::Radar))
        scanner_.tick(vehicle_, pos, s.vel, rest_, s.dt);
    else
        scanner_.off();
    testFailures(s);
    coldStart(s, pos);
    speaker_.start(&cold_);
    runSystems(s, pos);
    breakParts(s);
    followFire(s);
    autoHover();
    if (cold_.on()) pilot_.release();  // too slow a rotor to fly with: a hop is left to the game
    const bool active = !cold_.on() && fly(s);
    // If it isn't fixed after all, the dead rotor is felt again.
    if (damage_.report(vehicle_, pilot_.gameRotorDead, now_)) {
        pilot_.gameRotorDead = false;
        failures_.director.repairAll();
    }
    if (pilot_.gameRotorDead || !s.rotor) s.engine = false;  // for the display and the voice
    guardEngine(s);
    vibrate(s);
    firstPerson(s, pos);
    logHover(s);
    screen_.draw(cockpit_.tick(s, pos, rest_, cold_), scanner_.radar);
    logFlight(s, active);
}

// ---- settings and keys ----

void Plugin::applySettings() {  // from the table to where it's used, except what is looked up there directly
    using namespace cfg;
    const Config& c = cfg_;
    pilot_.lever = c.on(Collective);
    pilot_.leverRate = c[LeverSpeed];
    fl::Tuning& t = pilot_.tune;
    t.assist = c[Assist];
    t.level = c[Level];
    t.agility = c[Agility];
    t.weight = c[Weight];
    t.power = c[Power];
    t.drag = c[Drag];
    t.cyclic = c[Cyclic];
    t.pedals = c[Pedals];
    t.turbulence = c[Turbulence];
    t.vortexRing = c[Vortex];
    t.tailSpin = c[TailSpin];
    t.groundEffect = c[GroundEffect];
    failures_.engine.fuel = c.on(Fuel);
    failures_.engine.burn = c[FuelBurn];
    failures_.engine.heat = c.on(Heat);
    failures_.randomness = c.n(RandomFail);
    failures_.weather.wind = c[Wind];
    failures_.weather.rain = c.on(Rain);
    failures_.weather.birds = c.on(Birds);
    faults::Director& d = failures_.director;  // what is switched off can't fail by itself
    d.allow(sys::FuelLeak, c.on(Fuel));
    d.allow(sys::Overheat, c.on(Heat));
    d.allow(sys::EngineFire, fire_.possible);
    d.allow(sys::RadarOut, c.on(Radar));
    d.allow(sys::Displays, c.n(Hud) > 0);
}

void Plugin::menuDid(const menu::Did& d) {
    if (d.changed) {
        applySettings();
        store_.saveSoon();
    }
    if (d.save) store_.savePreset();
    if (d.sample && !std::strncmp(d.sample, "sw_", 3))
        speaker_.click(d.sample);
    else if (d.sample)
        speaker_.sample(d.sample);
    if (d.closed && store_.pending()) store_.save();
}

// While the menu is open the keyboard is its own, and of the gamepad the buttons.
void Plugin::runMenu() {
    const double dt = std::min(0.1, (now_ - menuLast_) * 0.001);
    menuLast_ = now_;
    pad_.tick();
    for (KeyQueue::Press k; keys.pop(k);) {
        if (k.down && !pad::isPadKey(k.vk) && !cfg::isFunctionKey(cfg_, k.vk)) inUse_.key();
        if (!pad::isPadKey(k.vk) || !pad_.there) key(k.vk, k.down);  // the pad's buttons: readPad has them
    }
    readPad();
    menuDid(menu_.tick(dt, cfg_));
    if (menu_.open) blockUntil_ = now_ + 250;                // and a moment longer, so the game doesn't see the
    if (int(blockUntil_ - now_) > 0) blockGameInput(1 | 2);  // key that closed it. Keyboard; the pad's d-pad, A, B
    if (combo_.hides()) blockGameInput(2);
    store_.tick(now_);
}

void Plugin::key(int vk, bool down) {
    if (!down && vk == cfg_.n(cfg::StartKey) && !padHold_) keyDown_ = false;
    const bool menuKey = vk == cfg_.n(cfg::MenuKey);
    if (menu_.open) {
        if (down && !menu_.listening && (menuKey || vk == VK_F4)) {  // F4: Kerosene's menu takes over
            menu_.show(false);
            if (store_.pending()) store_.save();
        } else
            menuDid(menu_.key(vk, down, cfg_));
        return;
    }
    if (!down) return;
    for (cfg::Id k : {cfg::MenuKey, cfg::ToggleKey, cfg::HudKey, cfg::HoverKey, cfg::TestKey, cfg::PracticeKey,
                      cfg::StartKey, cfg::ViewKey})
        if (vk == cfg_.n(k)) {
            if (k == cfg::StartKey) padHold_ = false;
            return doJob(k);
        }
}

void Plugin::doJob(cfg::Id key) {
    switch (key) {
        case cfg::MenuKey: menu_.show(true); break;
        case cfg::ToggleKey: pressed_.toggle = true; break;
        case cfg::HudKey: pressed_.hud = true; break;
        case cfg::HoverKey: pressed_.hover = true; break;
        case cfg::TestKey: pressed_.test = true; break;
        case cfg::PracticeKey: pressed_.practice = true; break;
        case cfg::ViewKey: pressed_.view = true; break;
        case cfg::StartKey:
            pressed_.start = keyDown_ = true;
            keySince_ = now_;
            break;
        default: break;
    }
}

// The gamepad's buttons: in the menu they are keys, in a helicopter LB + RB and one more is a function.
void Plugin::readPad() {
    if (!pad_.there) {
        inUse_.lost();
        if (padHold_) keyDown_ = padHold_ = false;
    } else
        inUse_.tick(pad_.now);
    if (cfg_.padInUse != inUse_.pad) log("gamepad: you fly with the %s", inUse_.pad ? "gamepad" : "keyboard");
    cfg_.padInUse = inUse_.pad;
    const uint16_t b = pad_.now.buttons, changed = b ^ padWas_;
    padWas_ = b;
    // With the pedals on the right stick LB alone is the game's again, and opens its weapon wheel.
    if (heli_ && inUse_.pad && cfg_.on(cfg::Enabled) &&
        (!cfg_.on(cfg::PadPedals) || !cfg_.on(cfg::PadRead) || (b & pad::kBoth) == pad::kBoth))
        pad_.hideWheel();
    const uint16_t pressed = combo_.tick(b, heli_ && !menu_.open);
    if (menu_.open) {
        for (const pad::Key& k : pad::kKeys)
            if (changed & k.button) key(k.vk, (b & k.button) != 0);
        return;
    }
    if (padHold_ && !combo_.isDown(cfg::padButton(cfg_, cfg::PadStart))) keyDown_ = padHold_ = false;
    switch (cfg::padJob(cfg_, pressed)) {
        case cfg::PadHover: return doJob(cfg::HoverKey);
        case cfg::PadHud: return doJob(cfg::HudKey);
        case cfg::PadMenu: return doJob(cfg::MenuKey);
        case cfg::PadToggle: return doJob(cfg::ToggleKey);
        case cfg::PadTest: return doJob(cfg::TestKey);
        case cfg::PadPractice: return doJob(cfg::PracticeKey);
        case cfg::PadView: return doJob(cfg::ViewKey);
        case cfg::PadStart: padHold_ = true; return doJob(cfg::StartKey);
        default: return;
    }
}

// The keys that work without flying.
void Plugin::switches() {
    if (pressed_.toggle) {
        store_.setUnsaved(cfg::Enabled, !cfg_.on(cfg::Enabled));  // for now: the key isn't saved, the menu is
        applySettings();
        pilot_.release();
        showNotification(cfg_.on(cfg::Enabled) ? "AVIator on" : "AVIator off: standard helicopter physics");
    }
    if (pressed_.hud && heli_) {  // both panels, left only, off
        const int panels = cfg_.n(cfg::Hud);
        cfg_.v[cfg::Hud] = panels == 2 ? 1 : panels == 1 ? 0 : 2;
        applySettings();
        store_.saveSoon();
    }
    if (pressed_.view && heli_) {
        cfg_.v[cfg::FirstPerson] = !cfg_.on(cfg::FirstPerson);
        camera_.again();
        store_.saveSoon();
    }
}

// ---- getting in and out ----

Ent Plugin::drivenVehicle() const {
    const Ent ped = call<Ent>(PLAYER_PED_ID);
    if (!ped.ok() || !yes(IS_PED_IN_ANY_VEHICLE, ped, 0, 0, 0)) return {};
    const Ent v = call<Ent>(GET_VEHICLE_PED_IS_USING, ped, 0);
    return v.ok() && call<Ent>(GET_PED_IN_VEHICLE_SEAT, v, -1) == ped ? v : Ent{};
}

void Plugin::changeVehicle(Ent vehicle) {
    if (heli_) leave();
    if (practising_) stopPractice();
    vehicle_ = vehicle;
    heli_ = nullptr;
    wasActive_ = false;
    pilot_.release();
    if (!vehicle.ok()) return;
    const uint64_t key = call<uint64_t>(GET_ENTITY_MODEL, vehicle);
    for (const fl::Heli& h : fl::kHelis)
        if (h.key == key) heli_ = &h;
    if (heli_) enter();
}

void Plugin::leave() {
    shield(false);
    shaker_.stop();
    camera_.stop();
    vibration_.reset();
    halfDone_ = cold_.on() && !cold_.lit();
    if (halfDone_ && yes(DOES_ENTITY_EXIST, vehicle_)) {  // off, but whoever gets in next may start it
        if (nativeExists(KEEP_ENGINE_ON)) call<uint64_t>(KEEP_ENGINE_ON, vehicle_, 0);
        call<uint64_t>(SET_VEHICLE_ENGINE_ON, vehicle_, 0, 1, 0);
    } else if (running_ && !wreck_ && cfg_.on(cfg::ManualStart) && cfg_.on(cfg::Enabled))
        leftRunning_.keep(vehicle_, *heli_, turning_, now_);
    running_ = false;
    cold_.reset();
    left_ = vehicle_;
    leftAt_ = now_;
    speaker_.hush();
    Parked* place = nullptr;
    for (Parked& p : parked_)
        if (p.vehicle == vehicle_) place = &p;
    if (!place) place = &parked_[parkedNext_++ % std::size(parked_)];
    *place = {vehicle_, failures_.fuel()};
}

void Plugin::enter() {
    const bool same = vehicle_ == left_;
    pilot_.enter(*heli_);
    scanner_.reset();
    birds_.reset();
    hits_.reset();
    rest_ = 1.5;
    tank_.reset();
    guard_.reset();
    ranDry_ = false;
    passengers_ = 0;
    saidOnBoard_ = -1;
    nextCount_ = now_;
    engineLost_ = 0;
    const bool turning = (same && now_ - leftAt_ <= 8000) || leftRunning_.is(vehicle_);
    cockpit_.enter(*heli_, vehicle_, turning);
    satIn_ = !onFoot_ && !welcomed_;
    wantCold_ = satIn_ || (onFoot_ && (!turning || halfDone_));
    coldAnyway_ = halfDone_ && same;
    halfDone_ = false;
    if (leftRunning_.is(vehicle_)) leftRunning_.forget();
    runs_ = true;
    shaker_.enter();
    camera_.again();
    damage_.enter(vehicle_);
    if (!same) {
        fire_.reset();
        breakOff_.reset();
        hadRotor_ = false;
        beforeFire_ = -1;
        toldFire_ = wreck_ = false;
        engineProof_ = tankProof_ = wholeProof_ = {};
        double fuel = 1;
        for (const Parked& p : parked_)
            if (p.vehicle == vehicle_) fuel = p.fuel;
        failures_.enter(*heli_, fuel);
    }
    if (!welcomed_) {
        welcomed_ = true;
        showNotification(("AVIator: " + cfg::prompt(cfg_, cfg::MenuKey, cfg::PadMenu) + " opens the settings").c_str());
    }
    log("flying: %s", heli_->name);
}

// ---- one frame of flight ----

// What the game says about the helicopter. False: nothing to fly this frame.
bool Plugin::sense(fl::Sense& s) {
    s.dt = call<float>(GET_FRAME_TIME);
    if (!(s.dt > 0.0005)) return false;  // paused
    // Scripts miss a frame now and then; the helicopter doesn't. The game's clock says how long it really was.
    const int timer = call<int>(GET_GAME_TIMER), gone = timer - lastTimer_;
    lastTimer_ = timer;
    if ((pilot_.active || cold_.on()) && gone * 0.001 > s.dt * 1.6 && gone < 250) {
        s.dt = gone * 0.001;
        ++skipped_;
    }
    bool sane = readAxes(vehicle_, s.m);
    if (sane) {
        s.vel = v3(call<Vec>(GET_ENTITY_SPEED_VECTOR, vehicle_, 0));
        s.height = call<float>(HEIGHT_ABOVE_GROUND, vehicle_, 0);
        s.inAir = yes(IS_ENTITY_IN_AIR, vehicle_);
        s.collided = yes(HAS_COLLIDED, vehicle_);
        sane = fl::finite(s.vel) && std::isfinite(s.height);
    }
    if (!sane) {
        pilot_.release();
        return false;
    }
    const double dead = cfg_[cfg::Deadzone];
    const auto sign = [&](cfg::Id inverted) { return cfg_.on(inverted) ? -1 : 1; };
    pad::Axes in;
    if (cfg_.on(cfg::PadRead) && inUse_.pad) {
        const bool stick = cfg_.on(cfg::PadPedals);
        in = pad::axes(pad_.now, dead, cfg_[cfg::PadCurve], stick);
        if (stick && cfg_.on(cfg::Enabled)) pad_.holdRightStick();
    } else {
        in.up = control(FLY_UP, dead);
        in.down = control(FLY_DOWN, dead);
        in.pitch = control(FLY_PITCH, dead);  // stick forward reads -1: nose down
        in.roll = control(FLY_ROLL, dead);
        in.yaw = control(FLY_YAW_L, dead) - control(FLY_YAW_R, dead);
    }
    if (menu_.open) in.yaw = 0;  // LB and RB turn its pages
    s.up = in.up;
    s.down = in.down;
    s.pitch = in.pitch * sign(cfg::InvertPitch);
    s.roll = in.roll * sign(cfg::InvertRoll);
    s.yaw = in.yaw * sign(cfg::InvertYaw);
    damage_.read(vehicle_);
    s.engine = damage_.drive;
    s.tailRotor = damage_.tail;
    s.boom = damage_.boom;
    s.rotor = damage_.rotor;
    s.engineHealth = damage_.engineHealth(vehicle_);
    return true;
}

// Until the engine is started by hand, the game's stays off and the helicopter down.
void Plugin::coldStart(fl::Sense& s, fl::V3 pos) {
    const bool wanted = cfg_.on(cfg::ManualStart) && cfg_.on(cfg::Enabled), was = cold_.on();
    const bool can =
        canBlock_ && nativeExists(SET_VEHICLE_ENGINE_ON) && (cfg_.n(cfg::StartKey) || cfg_.n(cfg::PadStart));
    double real = -1;  // how fast the game's rotor turns
    const bool standing = !s.inAir && !pilot_.active && fl::len(s.vel) < 1;
    if (wantCold_ || cold_.on() || (wanted && standing)) {
        tank_.read(pos, heli_->key, now_);  // finds the helicopter
        real = game::rotorSpeed(tank_.image(), tank_.entity(), 0);
    }
    if (wantCold_) {
        wantCold_ = false;
        if (wanted) log("cold start: the rotor turns at %.0f %%", real * 100);
        if (wanted && nativeExists(KEEP_ENGINE_ON)) call<uint64_t>(KEEP_ENGINE_ON, vehicle_, 1);
        if (wanted && !can) log("cold start: needs a key, and a game version that lets the engine be stopped");
        if (wanted && can && !s.inAir && fl::len(s.vel) < 1 && s.engine && s.rotor && (real < 0.5 || coldAnyway_) &&
            (!satIn_ || real >= 0)) {
            cold_.begin(std::max(real, 0.0));
            cold_.click();  // found like that, nobody moved them
            turned_ = -1;
            nextEngine_ = now_;
            nextHint_ = now_ + 500;
            log("cold start: begins");
        }
    }
    if (was && !wanted) cold_.reset();
    ColdStart::In in;
    in.dt = s.dt;
    in.press = pressed_.start;
    in.hold = keyDown_ && now_ - keySince_ > 1000;
    in.away = s.inAir && fl::len(s.vel) > 2;
    in.fuel = failures_.fuel() > 0.01 && (s.engineHealth < 0 || s.engineHealth > 0.05);
    const char* news = nullptr;
    if (pressed_.start && wanted && can && !cold_.on() && standing && s.engine && s.rotor) {
        const double temp = failures_.status.temp;
        news = cold_.shutDown(real < 0 ? 1 : real, temp < 0 ? in.warm : temp);
        turned_ = -1;
        in.press = false;
    } else
        news = cold_.tick(in);
    speaker_.click(cold_.click());
    running_ = standing && s.engine && s.rotor && cold_.lit();
    turning_ = real < 0 ? 1 : real;
    if (news) {
        log("cold start: %s (N1 %.0f %%, temperature %.2f, rotor: wanted %.1f %%, the game's %.1f %%)", news,
            cold_.n1 * 100, cold_.temp, turned_ * 100, real * 100);
        nextHint_ = now_;
    }
    if (in.hold) keyDown_ = false;
    const bool coasts = cold_.rotor > 0;  // switched off at once, the game would stop the blades dead
    if (cold_.turns() != runs_ || (cold_.on() && (!runs_ || !s.engine) && due(now_, nextEngine_))) {
        runs_ = cold_.turns();
        nextEngine_ = now_ + (runs_ || coasts ? 2000 : 250);
        if (runs_)
            call<uint64_t>(SET_VEHICLE_ENGINE_ON, vehicle_, 1, 0, 0);
        else
            call<uint64_t>(SET_VEHICLE_ENGINE_ON, vehicle_, 0, coasts ? 0 : 1, 1);  // and it doesn't start by itself
    }
    if (!cold_.on()) return;
    failures_.setTemp(cold_.temp);  // or the reading jumps when the start is over
    if (!cold_.lit()) s.engine = false;
    if ((cold_.rotor > 0 || real > 0) && due(now_, nextTurn_)) {
        nextTurn_ = now_ + 1000;
        log("cold start: rotor wanted %.1f %%, the game's %.1f %%, engine %s, %.0f C", turned_ * 100, real * 100,
            runs_ ? "on" : "off", sys::celsius(cold_.temp));
    }
    // The blades you see follow the start. Where they can't, the game turns them its own way.
    const bool ours = real >= 0 && game::turnRotors(tank_.image(), tank_.entity(), tank_.address(), cold_.rotor);
    turned_ = ours ? cold_.rotor : -1;
    s.up = 0;
    call<uint64_t>(DISABLE_CONTROL_ACTION, 0, FLY_UP, 1);
    // With the display switched off, the next step comes as a message.
    if (cfg_.n(cfg::Hud) || !cold_.good() || !due(now_, nextHint_)) return;
    nextHint_ = now_ + (cold_.stopping() ? 3600000 : 15000);  // you know that you switched it off
    const std::string key = cfg::startPrompt(cfg_);
    showNotification(
        ("AVIator: " + key + ": " + cold_.cue() + (cold_.power() ? "" : ". Hold it: starts by itself")).c_str());
}

void Plugin::vibrate(const fl::Sense& s) {
    if (!cfg_.on(cfg::Enabled)) {
        vibration_.reset();
        return shaker_.stop();
    }
    Vibration::In in;
    in.dt = s.dt;
    in.flying = pilot_.active;
    in.rotor = s.rotor;
    in.r = pilot_.model.out;
    in.shake = s.fx.shake;
    const fl::V3 air = s.vel - s.fx.wind;
    in.airspeed = std::hypot(air.x, air.y);
    in.agl = groundClearance(s);
    in.starting = cold_.on() ? cold_.rotor : 0;
    in.touches = pilot_.contacts;
    in.jolt = pilot_.lastJolt;
    const double v = vibration_.tick(in);
    shaker_.tick(v * cfg_[cfg::CameraShake], v * cfg_[cfg::PadShake], now_);
}

void Plugin::firstPerson(const fl::Sense& s, fl::V3 pos) {
    if (!cfg_.on(cfg::FirstPerson)) return camera_.stop();
    PilotCamera::In in;
    in.heli = vehicle_;
    in.ped = call<Ent>(PLAYER_PED_ID);
    in.m = s.m;
    in.pos = pos;
    in.vel = s.vel;
    in.dt = s.dt;
    in.shake = vibration_.level * cfg_[cfg::CameraShake];
    in.seat = {cfg_[cfg::ViewForward], cfg_[cfg::ViewSide], cfg_[cfg::ViewHeight], cfg_[cfg::ViewTilt]};
    in.fov = cfg_[cfg::ViewFov];
    in.back = cfg_[cfg::ViewBack];
    in.lookSpeed = cfg_[cfg::ViewSpeed];
    in.invert = cfg_.on(cfg::ViewInvert);
    in.body = cfg_.on(cfg::ViewBody);
    in.nearest = cfg_[cfg::ViewNear];
    in.pad = inUse_.pad;
    in.stickRead = cfg_.on(cfg::PadRead) && inUse_.pad;
    in.stickMoves = in.stickRead && std::hypot(pad_.now.rx, pad_.now.ry) > 0.1 * 32767;
    if (in.stickMoves) {
        const auto part = [](int v) {
            const double a = std::fabs(v / 32767.0);
            return std::copysign(fl::clamp((a - 0.15) / 0.8, 0, 1), v);
        };
        if (!cfg_.on(cfg::PadPedals)) in.stickLeft = -part(pad_.now.rx);  // else it turns the nose
        in.stickUp = part(pad_.now.ry);
    }
    camera_.tick(in, now_);
}

// The failures you ask for. Our physics act them out; the game only knows of lost rotors and tails, see breakParts, and
// of the engine fire, see followFire.
void Plugin::testFailures(const fl::Sense& s) {
    const bool enabled = cfg_.on(cfg::Enabled);
    if (pressed_.test && enabled)
        cfg_.v[cfg::TestFail] = testKeys_.press(cfg_.n(cfg::TestFail));
    else if (pressed_.test)
        showNotification("AVIator: testing a failure needs the AVIator physics");

    // Practice: an engine failure that is repaired once you are down and have your score.
    if (pressed_.practice) {
        if (practising_)
            stopPractice();
        else if (!enabled || !pilot_.active || groundClearance(s) < 80)
            showNotification(
                "AVIator: to practise an engine failure, fly at least 80 m above the ground with the AVIator physics "
                "on");
        else {
            practising_ = true;
            down_ = 0;
            cfg_.v[cfg::TestFail] = sys::EngineOut;
        }
    }
    if (practising_ && cfg_.n(cfg::TestFail) != sys::EngineOut)
        practising_ = false;  // changed by the other key or in the menu
    if (practising_) {
        if (pilot_.active)
            down_ = 0;
        else if (!s.inAir && fl::len(s.vel) < 0.5 && (down_ += s.dt) > 2)
            stopPractice();
    }

    if (cfg_.n(cfg::TestFail) == sys::EngineFire && !fire_.possible && !menu_.open) {
        cfg_.v[cfg::TestFail] = 0;
        showNotification("AVIator: this game version can't set the engine on fire");
    }

    // It waits while the menu is open, because your keys don't reach the helicopter then.
    const int test = menu_.open || !enabled ? 0 : cfg_.n(cfg::TestFail);
    if (test == testing_) return;
    testing_ = test;
    log("test: %s at %.1f m, %.0f m/s", test ? sys::kFaultNames[test] : "off, everything is repaired", s.height,
        fl::len(s.vel));
    if (!menu_.open)
        showNotification(test ? (std::string("AVIator test: ") + sys::kFaultNames[test]).c_str()
                              : "AVIator test over: everything is repaired");
}

// Twice a second. Nobody on board if the game doesn't tell.
void Plugin::countPassengers() {
    if (!due(now_, nextCount_)) return;
    nextCount_ = now_ + 500;
    if (!nativeExists(GET_VEHICLE_NUMBER_OF_PASSENGERS) || !nativeExists(GET_VEHICLE_MAX_NUMBER_OF_PASSENGERS)) return;
    const int total = call<int>(GET_VEHICLE_NUMBER_OF_PASSENGERS, vehicle_),
              seats = total > 0 ? std::min(call<int>(GET_VEHICLE_MAX_NUMBER_OF_PASSENGERS, vehicle_), Cabin::kMost) : 0;
    int seated = 0;  // whether the total has the pilot in it isn't known, so the seats decide. Theirs is -1
    for (int i = 0; i < seats; ++i) seated += call<Ent>(GET_PED_IN_VEHICLE_SEAT, vehicle_, i).ok();
    const int people = Cabin::count(total, seated);
    if (people != passengers_ || total != saidOnBoard_)
        log("cabin: %d passengers, %.0f kg (the game says %d on board, %d of %d seats taken)", people,
            people * Cabin::kPerson, total, seated, seats);
    passengers_ = people;
    saidOnBoard_ = total;
}

// Fuel, heat, weather and failures: what they make of the helicopter this frame.
void Plugin::runSystems(fl::Sense& s, fl::V3 pos) {
    sky_.read(now_);
    if (!cfg_.on(cfg::Enabled)) {
        hits_.reset();
        return failures_.off();
    }
    Failures::In in;
    in.pos = pos;
    in.agl = std::max(0.0, std::min(s.height, scanner_.below >= 0 ? scanner_.below : 1e9) - rest_);
    in.flying = pilot_.active;
    in.menu = menu_.open;
    in.picked = testing_;
    in.gameWind = sky_.wind;
    in.rain = sky_.rain;
    in.snow = sky_.snow;
    in.burning = fire_.burning;
    countPassengers();
    in.passengers = passengers_;
    in.density = fl::airAt(pos.z, cfg_[cfg::ThinAir]);
    if (cfg_.on(cfg::Birds) && s.rotor && !pilot_.gameRotorDead && (s.engine || s.inAir) &&
        (!cold_.on() || cold_.rotor > 0.3))  // it has to turn
        in.bird =
            birds_.tick(call<Ent>(PLAYER_PED_ID), pos, s.m, heli_->radius, birds::hub(heli_->radius, rest_), now_);
    takeHits(s, pos, in.bird);
    in.tank = tank_.read(pos, heli_->key, now_);
    if (cfg_.gameTank != (in.tank >= 0)) {
        cfg_.gameTank = in.tank >= 0;
        if (cfg_.gameTank)
            log("fuel: the game's own tank, %.1f of %.0f", in.tank * tank_.holds, tank_.holds);
        else
            log("fuel: the game's tank can't be read, ours is worked out");
    }
    failures_.tick(s, in, pilot_.model.out, scanner_.radar);
    while (const char* n = failures_.director.news()) {
        log("failure: %s at %.1f m, %.0f m/s", n, s.height, fl::len(s.vel));
        if (!std::strcmp(n, "Repaired")) showNotification("AVIator: repaired");
    }
    followTank(s, in.tank);
    // The game's engine still runs when ours has stopped: it must not lift off with it.
    if (failures_.engineStopped && !pilot_.active && !s.inAir && canBlock_) {
        call<uint64_t>(DISABLE_CONTROL_ACTION, 0, FLY_UP, 1);
        s.up = 0;
    }
}

// Gunfire and explosions break something, now and then. While it can't be damaged, nothing gets through.
void Plugin::takeHits(const fl::Sense& s, fl::V3 pos, bool bird) {
    if (!cfg_.on(cfg::BattleDamage)) return hits_.reset();
    hits::In in;
    in.dt = s.dt;
    in.bird = bird;
    in.touches = pilot_.contacts;
    in.immune = shielded_;
    in.burning = yes(IS_ENTITY_ON_FIRE, vehicle_);
    shots_.read(vehicle_, pos, pilot_.active, in);
    faults::Director& director = failures_.director;
    const hits::Out o = hits_.tick(in, failures_.active, [&](sys::Fault f) {
        return director.allowed(f) && (f != sys::TailRotor || damage_.tail);
    });
    if (o.what == hits::Out::Nothing) return;
    if (o.what == hits::Out::Other) {  // a slow loss would fill the log
        if (o.loss < 0.005 || !due(now_, nextLoss_)) return;
        nextLoss_ = now_ + 500;
    }
    const auto& lost = o.lost.of;
    const auto& now = in.health.of;
    log("hit: %s, lost engine %.3f tank %.3f body %.3f whole %.3f, now %.3f %.3f %.3f %.3f | %s%s%.2f | ped %d vehicle "
        "%d explosion %d touches %d",
        o.what == hits::Out::Hit ? "yes" : "no, something else", lost[0], lost[1], lost[2], lost[3], now[0], now[1],
        now[2], now[3], o.broke ? sys::kFaultNames[o.broke] : "nothing broke", o.broke ? " " : ", ", o.level,
        shots_.ped, shots_.vehicle, in.explosion, in.touches);
    if (o.what == hits::Out::Hit) vibration_.knock(0.35 + o.level * 0.5);
    if (o.broke) director.start(o.broke, o.level);
}

// A rotor or tail that is gone in our physics comes off the game's helicopter, too, and flies away.
void Plugin::breakParts(const fl::Sense& s) {
    static constexpr const char* kNames[] = {"main rotor", "tail rotor", "tail boom"};
    BreakOff::Parts gone, broken;
    gone.on[BreakOff::MainRotor] = failures_.rotorOff;
    gone.on[BreakOff::TailRotor] = failures_.active.on(sys::TailRotor);
    gone.on[BreakOff::TailBoom] = failures_.active.on(sys::WholeTail);
    broken.on[BreakOff::MainRotor] = !damage_.rotor;
    broken.on[BreakOff::TailRotor] = !damage_.tail;
    broken.on[BreakOff::TailBoom] = !damage_.boom;
    // The menu takes a test back only while it is open: nothing is repaired for that.
    const bool hold = menu_.open && cfg_.on(cfg::Enabled) && cfg_.n(cfg::TestFail) > 0;
    if (!damage_.rotor && hadRotor_ && wasActive_ && !gone.on[BreakOff::MainRotor] &&
        !breakOff_.ours(BreakOff::MainRotor) && now_ - joltAt_ > 1000) {
        log("break: something got into the main rotor, at %.1f m, %.0f m/s", s.height, fl::len(s.vel));
        breakOff_.strike(crashes_);
        shield(true);
    }
    hadRotor_ = damage_.rotor;
    const BreakOff::Do d = breakOff_.tick(s.dt, gone, broken, pilot_.active, hold);
    if (d.tear >= 0) {
        const int bone = nativeExists(BREAK_OFF_PART) ? boneOf(tank_.image(), tank_.entity(), d.tear) : 0;
        log("break: %s, bone %d, at %.1f m, %.0f m/s", kNames[d.tear], bone, s.height, fl::len(s.vel));
        shield(d.shieldFirst && bone);
        if (bone) call<uint64_t>(BREAK_OFF_PART, vehicle_, bone, 0);
        shield(bone != 0);
    }
    if (d.failed >= 0) {
        log("break: the game kept the %s on, only our physics act it out", kNames[d.failed]);
        if (!saidWhole_) showNotification("AVIator: the game doesn't let this part come off, only the flying changes");
        saidWhole_ = true;
    }
    if (d.repair && nativeExists(SET_VEHICLE_FIXED)) {
        log("break: repaired");
        call<uint64_t>(SET_VEHICLE_FIXED, vehicle_);
        if (!yes(IS_VEHICLE_DRIVEABLE, vehicle_, 0, 0) && nativeExists(SET_VEHICLE_ENGINE_ON))
            call<uint64_t>(SET_VEHICLE_ENGINE_ON, vehicle_, 1, 0, 0);
    }
}

// The flames are the game's own. How fast they ruin the engine is ours, to match the seconds on the display.
void Plugin::followFire(const fl::Sense& s) {
    const bool game = fire_.possible && yes(IS_ENTITY_ON_FIRE, vehicle_);
    const EngineFire::Do f = fire_.tick(s.dt, failures_.wantsFire, game);
    if (f.light) {
        if (beforeFire_ < 0 && nativeExists(GET_VEHICLE_ENGINE_HEALTH))
            beforeFire_ = call<float>(GET_VEHICLE_ENGINE_HEALTH, vehicle_);
        log("fire: lit, engine health %.3f", beforeFire_);
        call<uint64_t>(START_ENTITY_FIRE, vehicle_, 1.0f, 0, 0);
    }
    if (f.douse) {
        log("fire: put out");
        call<uint64_t>(STOP_ENTITY_FIRE, vehicle_, 0, 0);
    }
    if (fire_.burning != toldFire_) {
        toldFire_ = fire_.burning;
        log("fire: the game says it %s, engine health %.3f", toldFire_ ? "burns" : "is out", s.engineHealth);
    }
    if (f.failed) noFire("the game didn't light it");
    withstandFire(fire_.burning && failures_.active.on(sys::EngineFire));
    // Repaired: the engine gets back what the fire took.
    if (beforeFire_ < 0 || game || failures_.active.on(sys::EngineFire)) return;
    if (nativeExists(SET_VEHICLE_ENGINE_HEALTH) && call<float>(GET_VEHICLE_ENGINE_HEALTH, vehicle_) < beforeFire_)
        call<uint64_t>(SET_VEHICLE_ENGINE_HEALTH, vehicle_, beforeFire_);
    if (!yes(IS_VEHICLE_DRIVEABLE, vehicle_, 0, 0) && nativeExists(SET_VEHICLE_ENGINE_ON))
        call<uint64_t>(SET_VEHICLE_ENGINE_ON, vehicle_, 1, 0, 0);
    beforeFire_ = -1;
}

// Without a real fire that can be flown with, there is no such failure.
void Plugin::noFire(const char* why) {
    log("fire: %s, there is no engine fire from now on", why);
    fire_.possible = false;
    applySettings();
    failures_.director.repairAll();
    if (cfg_.n(cfg::TestFail) == sys::EngineFire) cfg_.v[cfg::TestFail] = 0;
    showNotification("AVIator: this game version can't set the engine on fire");
}

void Plugin::shield(bool on) {
    if (on == shielded_ || !nativeExists(SET_ENTITY_INVINCIBLE)) return;
    if (on && nativeExists(GET_ENTITY_CAN_BE_DAMAGED) && !yes(GET_ENTITY_CAN_BE_DAMAGED, vehicle_))
        return;  // somebody else's doing, and theirs to end
    shielded_ = on;
    log("the helicopter %s be damaged", on ? "can't" : "can");
    call<uint64_t>(SET_ENTITY_INVINCIBLE, vehicle_, on ? 1 : 0);
}

void Plugin::withstandFire(bool flames) {
    if (pilot_.contacts != touches_) {
        touches_ = pilot_.contacts;
        joltAt_ = now_;
        if (pilot_.lastJolt > 4) ++crashes_;
    }
    shield_.tick(flames, crashes_);
    const bool torn = breakOff_.shield(crashes_);
    shield(shield_.up || torn);
    const auto has = [](uint64_t get, uint64_t set) { return nativeExists(get) && nativeExists(set); };
    float engine = -1, tank = -1, whole = -1;
    if (has(GET_VEHICLE_ENGINE_HEALTH, SET_VEHICLE_ENGINE_HEALTH)) {
        engine = call<float>(GET_VEHICLE_ENGINE_HEALTH, vehicle_);
        if (const float keep = engineProof_.tick(flames, engine); keep >= 0)
            call<uint64_t>(SET_VEHICLE_ENGINE_HEALTH, vehicle_, keep);
    }
    if (has(GET_VEHICLE_PETROL_TANK_HEALTH, SET_VEHICLE_PETROL_TANK_HEALTH)) {
        tank = call<float>(GET_VEHICLE_PETROL_TANK_HEALTH, vehicle_);
        if (const float keep = tankProof_.tick(flames, tank); keep >= 0)
            call<uint64_t>(SET_VEHICLE_PETROL_TANK_HEALTH, vehicle_, keep);
    }
    if (has(GET_ENTITY_HEALTH, SET_ENTITY_HEALTH)) {
        whole = float(call<int>(GET_ENTITY_HEALTH, vehicle_));
        if (const float keep = wholeProof_.tick(flames, whole); keep > whole)
            call<uint64_t>(SET_ENTITY_HEALTH, vehicle_, int(keep), Ent{}, 0, 0);
    }
    if (!flames || !due(now_, nextFire_)) return;
    nextFire_ = now_ + 500;
    log("fire: engine %.3f, fuel tank %.3f, whole %.0f, consumed %d, %.0f s left", engine, tank, whole,
        nativeExists(IS_ENTITY_CONSUMED_BY_FIRE) && yes(IS_ENTITY_CONSUMED_BY_FIRE, vehicle_),
        failures_.status.fireLeft);
}

void Plugin::followTank(const fl::Sense& s, double tank) {
    if (failures_.fill >= 0 && !tank_.write(failures_.fill) && !saidNoFill_) {
        saidNoFill_ = true;
        log("fuel: the game's tank can't be filled");
    }
    // It ran dry and has fuel again: the game doesn't start the engine by itself.
    if (tank == 0) ranDry_ = true;
    if (!ranDry_ || tank <= 0.05 || !cold_.lit()) return;
    if (yes(IS_VEHICLE_DRIVEABLE, vehicle_, 0, 0)) {
        ranDry_ = false;
        log("fuel: the engine runs again, tank %.0f %%", tank * 100);
    } else if (due(now_, nextStart_) && s.engineHealth > 0.3 && nativeExists(SET_VEHICLE_ENGINE_ON)) {
        nextStart_ = now_ + 2000;
        call<uint64_t>(SET_VEHICLE_ENGINE_ON, vehicle_, 1, 0, 0);
    }
}

void Plugin::autoHover() {
    const bool enabled = cfg_.on(cfg::Enabled);
    if (pressed_.hover && enabled) {
        if (pilot_.active) pilot_.hold(!pilot_.holding);
        if (!pilot_.active || (!pilot_.holding && !pilot_.canHold()))
            showNotification("AVIator: auto hover needs a healthy helicopter in the air, out of the vortex ring");
    }
    // While the menu has the keyboard, it hovers. An auto hover you had on yourself stays on afterwards.
    if (menu_.open && cfg_.on(cfg::MenuHover) && enabled && pilot_.active && !pilot_.holding && pilot_.canHold()) {
        pilot_.hold(true);
        menuHover_ = pilot_.holding;
    } else if (menuHover_ && (!menu_.open || !pilot_.holding)) {
        if (pilot_.holding) pilot_.hold(false);
        menuHover_ = false;
    }
}

bool Plugin::fly(const fl::Sense& s) {
    if (!cfg_.on(cfg::Enabled) || pilot_.frame == fl::Frame::Broken) return false;
    const fl::Command c = pilot_.tick(s);
    if (!c.active) return false;
    call<uint64_t>(SET_ENTITY_VELOCITY, vehicle_, vec(c.vel));
    call<uint64_t>(SET_ENTITY_ANGULAR_VELOCITY, vehicle_, vec(c.ang));
    return true;
}

void Plugin::guardEngine(const fl::Sense& s) {  // after our own use of the key
    if (!canGuard_ || !cfg_.on(cfg::Enabled) || !cfg_.on(cfg::ProtectEngine)) return;
    const float health = call<float>(GET_VEHICLE_ENGINE_HEALTH, vehicle_);
    const EngineGuard::Do e = guard_.tick(pilot_.active, s.inAir, fl::len(s.vel), s.down, health);
    if (e.block) call<uint64_t>(DISABLE_CONTROL_ACTION, 0, FLY_DOWN, 1);  // holds for this frame
    if (e.heal >= 0) call<uint64_t>(SET_VEHICLE_ENGINE_HEALTH, vehicle_, e.heal);
    engineLost_ += e.lost;
    if (engineLost_ > 0.02f && due(now_, nextLost_)) {
        nextLost_ = now_ + 500;
        log("engine lost %.3f health%s (S %.2f, %s, h %.1f, drives %d)", engineLost_, e.heal >= 0 ? ", put back" : "",
            s.down, s.inAir ? "in the air" : "on the ground", s.height, s.engine);
        engineLost_ = 0;
    }
}

// ---- the log ----

void Plugin::logHover(const fl::Sense& s) {
    if (pilot_.holding != hovering_) {
        hovering_ = pilot_.holding;
        log("auto hover %s at %.1f m, %.0f m/s", hovering_ ? "on" : "off", s.height, fl::len(s.vel));
        if ((hovering_ || pilot_.active) && !menu_.open && !menuWas_)
            speaker_.say({hovering_ ? "auto_hover" : "hover_off", 1});
    }
    menuWas_ = menu_.open;
}

void Plugin::logFlight(const fl::Sense& s, bool active) {
    if (active != wasActive_) {
        wasActive_ = active;
        if (active)
            log("airborne at %.1f m: our physics", s.height);
        else
            log("on the ground (%.1f m): the game's physics", s.height);
    }
    if (pilot_.contacts != contacts_ || pilot_.upsets != upsets_) {
        contacts_ = pilot_.contacts;
        upsets_ = pilot_.upsets;
        if (due(now_, nextJolt_)) {
            nextJolt_ = now_ + 500;
            log("jolt: touches %d (last %.2f m/s, flag %d), turned by the game %d, frames missed %d, h %.1f, dt %.3f",
                contacts_, pilot_.lastJolt, s.collided, upsets_, skipped_, s.height, s.dt);
        }
    }
    if (pilot_.frame != toldFrame_) {
        toldFrame_ = pilot_.frame;
        log("angular velocity setter: %s", toldFrame_ == fl::Frame::World  ? "world axes"
                                           : toldFrame_ == fl::Frame::Body ? "body axes"
                                                                           : "has no effect");
        if (toldFrame_ == fl::Frame::Broken) {
            showNotification("AVIator: the game ignores the rotation, switched off");
            pilot_.release();
        }
    }
    logDebug(s);
}

void Plugin::logDebug(const fl::Sense& s) {
    const fl::V3 was = noseWas_, is = s.m.f;
    noseWas_ = is;
    const double turned = std::atan2(was.y * is.x - was.x * is.y, was.x * is.x + was.y * is.y) / fl::kDeg / s.dt;
    if (std::isfinite(turned)) turn_ += (turned - turn_) * std::min(1.0, s.dt / 0.15);
    if (!cfg_.on(cfg::DebugLog) || !due(now_, nextLog_)) return;
    nextLog_ = now_ + 500;
    const fl::Readout& r = pilot_.model.out;
    log("air %d hit %d h %.1f v %.1f %.1f %.1f | in%s up %.2f dn %.2f p %.2f r %.2f y %.2f | col %.2f trq %.2f rpm "
        "%.2f "
        "g %.2f vrs %.2f slip %.2f stock %.1f up %.2f | dt %.4f off %.3f missed %d",
        s.inAir, s.collided, s.height, s.vel.x, s.vel.y, s.vel.z,
        !inUse_.pad             ? ""
        : cfg_.on(cfg::PadRead) ? " (pad)"
                                : " (pad, through the game)",
        s.up, s.down, s.pitch, s.roll, s.yaw, pilot_.collective, r.torque, r.rpm, r.thrustG, r.vrs, r.slip,
        pilot_.stockLift, s.m.u.z, s.dt, pilot_.attitudeError, skipped_);
    const sys::Status& y = failures_.status;
    const fl::Effects& x = s.fx;
    log("sys hdg %.0f turn %.0f tilt %.0f | fuel %.2f (%.0f min) temp %.2f | power %.2f drive %.2f lift %.2f drag %.2f "
        "load %.2f shake %.2f heavy %.2f%s | wind %.1f %.1f %.1f rain %.2f ice %.2f air %.3f | felt %.2f",
        heading(s.m.f), turn_, std::acos(fl::clamp(s.m.u.z, -1, 1)) / fl::kDeg, y.fuel, y.fuelMinutes, y.temp, x.power,
        x.drive, x.lift, x.drag, x.load, x.shake, x.heavy, x.pedalsStuck ? " pedals stuck" : "", x.wind.x, x.wind.y,
        x.wind.z, y.rain, y.ice, x.air, vibration_.level);
}
