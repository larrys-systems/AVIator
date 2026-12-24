// The plugin itself: once a frame it reads the helicopter you fly, runs the flight model and writes the velocities back.
#pragma once
#include <windows.h>
#include <atomic>
#include <string>
#include "audio/speaker.h"
#include "display/menu.h"
#include "flight/control.h"
#include "flight/helis.h"
#include "game/birds.h"
#include "game/damage.h"
#include "game/pad.h"
#include "game/pilot_camera.h"
#include "game/rotors.h"
#include "game/scanner.h"
#include "game/shaker.h"
#include "game/shots.h"
#include "game/sky.h"
#include "game/tank.h"
#include "game/vicehook.h"
#include "plugin/cockpit.h"
#include "plugin/left_running.h"
#include "plugin/screen.h"
#include "settings/settings.h"
#include "settings/store.h"
#include "systems/break_off.h"
#include "systems/cold_start.h"
#include "systems/engine_fire.h"
#include "systems/engine_guard.h"
#include "systems/failures.h"
#include "systems/hits.h"
#include "systems/vibration.h"

// Key presses from ViceHook's keyboard handler, which may run on another thread, to the plugin's frame.
class KeyQueue {
public:
    struct Press {
        int vk;
        bool down;
    };
    void push(int vk, bool down) {
        const uint32_t n = in_.load(std::memory_order_relaxed);
        keys_[n % kSize] = {vk, down};
        in_.store(n + 1, std::memory_order_release);
    }
    bool pop(Press& p) {
        const uint32_t n = in_.load(std::memory_order_acquire);
        if (n - out_ > kSize) out_ = n - kSize;  // too many at once: the oldest are lost
        if (out_ == n) return false;
        p = keys_[out_++ % kSize];
        return true;
    }

private:
    static constexpr uint32_t kSize = 32;
    Press keys_[kSize] = {};
    std::atomic<uint32_t> in_{0};
    uint32_t out_ = 0;
};

class Plugin {
public:
    KeyQueue keys;
    [[noreturn]] void run();
    void unload() { camera_.unload(); }  // no native functions work any more

private:
    // ---- what it is made of ----
    cfg::Config cfg_;
    SettingsStore store_{cfg_};
    fl::Pilot pilot_;
    Failures failures_{GetTickCount64()};  // fuel, heat, weather and everything that can break
    game::Scanner scanner_;
    game::Damage damage_;
    game::Sky sky_;
    game::BirdWatch birds_;
    game::Shots shots_;
    hits::Hits hits_{GetTickCount64()};
    GameTank tank_;
    EngineGuard guard_;
    EngineFire fire_;
    BreakOff breakOff_;
    FireShield shield_;
    FireProof engineProof_, tankProof_, wholeProof_;
    Vibration vibration_;
    game::Shaker shaker_;
    game::PadReader pad_;
    game::PilotCamera camera_;
    pad::InUse inUse_;
    pad::Combo combo_;
    ColdStart cold_;
    LeftRunning leftRunning_;
    Speaker speaker_{cfg_};
    Cockpit cockpit_{cfg_, pilot_, failures_, scanner_, speaker_};
    Screen screen_{cfg_};
    menu::Menu menu_;

    // ---- this frame ----
    DWORD now_ = 0;
    struct Pressed {
        bool toggle = false, hud = false, hover = false, test = false, practice = false, start = false, view = false;
    } pressed_;

    // ---- the helicopter you fly ----
    game::Ent vehicle_;                // what you drive, whatever it is
    const fl::Heli* heli_ = nullptr;   // null: not a helicopter we know
    double rest_ = 1.5;                // the origin's height when it stands on its skids
    bool wasActive_ = false;           // our physics had it last frame
    int frozen_ = 0;                   // frames to keep our hands off
    int lastTimer_ = 0, skipped_ = 0;  // the game's clock, and frames we weren't called for
    game::Ent left_;                   // the last one: its rotor may still be turning
    DWORD leftAt_ = 0;
    struct Parked {  // what was left in the tanks of the last few
        game::Ent vehicle;
        double fuel = 1;
    } parked_[8];
    int parkedNext_ = 0;
    bool welcomed_ = false;

    // ---- the cold start ----
    bool onFoot_ = false;      // seen outside
    bool satIn_ = false;       // you sat in it when the plugin was loaded: it keeps running, unless the rotor stands
    bool wantCold_ = false;    // just got in
    bool halfDone_ = false;    // left before the engine ran
    bool coldAnyway_ = false;  // you stopped it yourself, so it is off however fast the rotor still is
    bool running_ = false;     // last frame: on its skids with the engine on
    double turning_ = 1;       // and how fast the rotor was
    bool runs_ = true;         // what the game's engine was last told
    bool keyDown_ = false;
    double turned_ = -1;  // the speed the real rotor was given last, -1 none
    DWORD keySince_ = 0, nextEngine_ = 0, nextHint_ = 0, nextTurn_ = 0;

    // ---- failures you test ----
    faults::TestKey testKeys_;
    int testing_ = 0;
    bool practising_ = false;
    double down_ = 0;  // seconds on the ground after a practice
    bool ranDry_ = false, saidNoFill_ = false;
    DWORD nextStart_ = 0;
    int passengers_ = 0, saidOnBoard_ = -1;  // saidOnBoard_: what the game said last, -1 not asked yet
    DWORD nextCount_ = 0;

    float beforeFire_ = -1;  // the game's engine health when it was set on fire, -1 it wasn't
    bool toldFire_ = false, wreck_ = false;
    bool saidWhole_ = false;  // told you that the game doesn't tear parts off
    bool shielded_ = false;   // we made it invincible
    bool hadRotor_ = false;   // last frame
    int crashes_ = 0, touches_ = 0;
    DWORD joltAt_ = 0;
    DWORD nextFire_ = 0, nextLoss_ = 0;

    // ---- the menu ----
    DWORD menuLast_ = 0, blockUntil_ = 0;
    uint16_t padWas_ = 0;                       // the buttons, last frame
    bool padHold_ = false;                      // keyDown_ is the gamepad's
    bool menuHover_ = false, menuWas_ = false;  // menuHover_: it hovers only because the menu is open

    // ---- for the log ----
    bool hovering_ = false;
    int contacts_ = 0, upsets_ = 0;
    fl::Frame toldFrame_ = fl::Frame::World;
    fl::V3 noseWas_;
    double turn_ = 0;  // degrees a second round the compass
    float engineLost_ = 0;
    DWORD nextIni_ = 0, nextLog_ = 0, nextJolt_ = 0, nextLost_ = 0;

    bool canGuard_ = false, canBlock_ = false;

    void init();
    void frame();

    void applySettings();
    void menuDid(const menu::Did& d);
    void runMenu();
    void readPad();
    void key(int vk, bool down);
    void doJob(cfg::Id key);
    void switches();

    game::Ent drivenVehicle() const;
    void changeVehicle(game::Ent vehicle);
    void leave();
    void enter();

    bool sense(fl::Sense& s);
    void coldStart(fl::Sense& s, fl::V3 pos);
    void vibrate(const fl::Sense& s);
    void firstPerson(const fl::Sense& s);
    void testFailures(const fl::Sense& s);
    void runSystems(fl::Sense& s, fl::V3 pos);
    void takeHits(const fl::Sense& s, fl::V3 pos, bool bird);
    void breakParts(const fl::Sense& s);
    void countPassengers();
    void followFire(const fl::Sense& s);
    void withstandFire(bool flames);
    void shield(bool on);
    void noFire(const char* why);
    void followTank(const fl::Sense& s, double tank);
    void autoHover();
    bool fly(const fl::Sense& s);  // true: our physics had it this frame
    void guardEngine(const fl::Sense& s);

    void logHover(const fl::Sense& s);
    void logFlight(const fl::Sense& s, bool active);
    void logDebug(const fl::Sense& s);
    double groundClearance(const fl::Sense& s) const { return s.height - rest_; }
    void stopPractice() {
        practising_ = false;
        cfg_.v[cfg::TestFail] = 0;
    }
};
