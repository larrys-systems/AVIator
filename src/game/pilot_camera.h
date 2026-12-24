// First person: a camera of our own at the pilot's head, fixed to the helicopter.
//
// It hangs on the helicopter (ATTACH_CAM_TO_ENTITY), because a place in the world is a frame old when it is drawn: more
// than a metre at full speed. If the game turns out not to do that, the camera is put where the eye will be.
#pragma once
#include <algorithm>
#include <cmath>
#include "display/pilot_view.h"
#include "game/vicehook.h"

namespace game {

class PilotCamera {
public:
    struct In {
        Ent heli, ped;
        fl::M3 m;  // the helicopter's axes
        fl::V3 pos, vel;
        double dt = 0, shake = 0;
        view::Seat seat;
        double fov = 65, back = 0;
        double lookSpeed = 1;
        double nearest = 0.25;  // metres: what is closer to the eye isn't drawn, or you'd see your own head from inside
        bool invert = false, body = true;
        double stickLeft = 0, stickUp = 0;  // the gamepad's right stick, -1..1
        bool pad = false;                   // you fly with the gamepad
        bool stickMoves = false;            // its right stick is read directly and not in the middle
        bool stickRead = false;
    };
    bool possible = false;

    void init() {
        possible = true;
        for (uint64_t n : {CREATE_CAMERA, DESTROY_CAM, DOES_CAM_EXIST, SET_CAM_ACTIVE, SET_CAM_COORD, SET_CAM_ROT,
                           SET_CAM_FOV, RENDER_SCRIPT_CAMS, IS_CAM_RENDERING, GET_FINAL_RENDERED_CAM_COORD})
            possible = possible && nativeExists(n);
        if (!possible) log("first person: not possible in this game version");
        hang_ = nativeExists(ATTACH_CAM_TO_ENTITY);
        // Reloaded while it was on: the old camera would stay for good, and so would a hidden pilot.
        wchar_t b[16] = L"";
        if (possible && GetEnvironmentVariableW(kLeft, b, 16)) {
            cam_ = int(std::wcstol(b, nullptr, 10));
            hidden_ = true;
            if (yes(DOES_CAM_EXIST, cam_)) {
                ped_ = call<Ent>(PLAYER_PED_ID);
                log("first person: takes back the camera from before the reload");
                stop();
            }
            forget();
        }
    }
    bool on() const { return cam_ >= 0; }
    void again() { failed_ = lost_ = false; }  // you pressed the key, or got in

    void tick(const In& in, DWORD now) {
        if (!possible || failed_) return;
        if (lost_) {  // something else took the view: a cutscene, Kerosene's free camera. Wait until it's over
            if (!nativeExists(IS_GAMEPLAY_CAM_RENDERING) || !yes(IS_GAMEPLAY_CAM_RENDERING)) return;
            lost_ = false;
        }
        if (!on() && !start(in, now)) return;
        if (in.body == hidden_) hide(!in.body);
        findHead(in);
        turnHead(in);
        time_ += in.dt;
        fl::M3 m = in.m;  // as it will be when this frame is drawn
        if (const fl::V3 w = view::turned(was_, in.m); fl::len(w) < 0.2) m.turn(w);
        was_ = in.m;
        const view::Shot s = view::shot(m, head_, in.seat, look_, in.shake, time_);
        if (hang_)
            call<uint64_t>(ATTACH_CAM_TO_ENTITY, cam_, in.heli, vec(s.eye), 1);
        else
            call<uint64_t>(SET_CAM_COORD, cam_, vec(in.pos + in.vel * in.dt + m.toWorld(s.eye)), 0);
        call<uint64_t>(SET_CAM_ROT, cam_, vec(view::angles(s.m)), 2, 0);
        call<uint64_t>(SET_CAM_FOV, cam_, float(in.fov));
        if (nativeExists(SET_CAM_NEAR_CLIP)) call<uint64_t>(SET_CAM_NEAR_CLIP, cam_, float(in.nearest));
        watch(in, in.pos + in.m.toWorld(s.eye), now);
    }

    void stop() {
        if (!on()) return;
        if (!lost_) call<uint64_t>(RENDER_SCRIPT_CAMS, 0, 0, 0, 1, 0, 0);
        call<uint64_t>(SET_CAM_ACTIVE, cam_, 0);
        call<uint64_t>(DESTROY_CAM, cam_, 0);
        if (hidden_) hide(false);
        cam_ = -1;
        forget();
    }

private:
    static constexpr const wchar_t* kLeft = L"AVIATOR_CAMERA";  // lives as long as the game, unlike the plugin
    bool hang_ = false, failed_ = false, lost_ = false, hidden_ = false;
    bool drawn_ = false, checked_ = false;  // it was on the screen, and in the right place
    int cam_ = -1;
    Ent ped_;
    DWORD since_ = 0, seen_ = 0;
    fl::M3 was_;
    fl::V3 head_;
    bool haveHead_ = false;
    double time_ = 0;
    view::Look look_;
    bool follow_ = false;  // the mouse gets here through the game's camera, not as a control
    double followed_ = 0, side_ = 0;
    view::MouseGain gain_;
    double most_ = 0;  // the largest number the control gave

    static void forget() { SetEnvironmentVariableW(kLeft, nullptr); }

    bool start(const In& in, DWORD now) {
        const int cam = call<int>(CREATE_CAMERA, joaat("DEFAULT_SCRIPTED_CAMERA"), 0);
        if (cam < 0) {
            fail("the game gives us no camera");
            return false;
        }
        cam_ = cam;
        ped_ = in.ped;
        SetEnvironmentVariableW(kLeft, std::to_wstring(cam).c_str());
        call<uint64_t>(SET_CAM_ACTIVE, cam_, 1);
        if (nativeExists(SET_CAM_CONTROLS_MINI_MAP_HEADING)) call<uint64_t>(SET_CAM_CONTROLS_MINI_MAP_HEADING, cam_, 1);
        call<uint64_t>(RENDER_SCRIPT_CAMS, 1, 0, 0, 1, 0, 0);
        since_ = seen_ = now;
        drawn_ = checked_ = haveHead_ = hidden_ = false;
        was_ = in.m;
        followed_ = 0;
        look_.reset();
        gameTurned();  // from here on
        return true;
    }
    void fail(const char* why) {
        log("first person: off, %s", why);
        showNotification("AVIator: first person doesn't work here");
        stop();
        failed_ = true;
    }
    void hide(bool yesHide) {
        hidden_ = yesHide;
        if (nativeExists(SET_ENTITY_VISIBLE)) call<uint64_t>(SET_ENTITY_VISIBLE, ped_, yesHide ? 0 : 1);
    }

    // The head, from the helicopter. It follows the pilot slowly, so the view doesn't nod with every movement.
    void findHead(const In& in) {
        const fl::V3 seat = v3(call<Vec>(GET_OFFSET_IN_WORLD, in.ped, Vec{}));
        fl::V3 head = seat + in.m.u * 0.62;
        const char* from = "guessed from the seat";
        if (nativeExists(GET_ENTITY_BONE_INDEX_BY_NAME) && nativeExists(GET_WORLD_POSITION_OF_ENTITY_BONE)) {
            const int n = call<int>(GET_ENTITY_BONE_INDEX_BY_NAME, in.ped, joaat("SKEL_Head"));
            const fl::V3 bone = n < 0 ? seat : v3(call<Vec>(GET_WORLD_POSITION_OF_ENTITY_BONE, in.ped, n));
            const double up = fl::dot(bone - seat, in.m.u);
            if (fl::finite(bone) && fl::len(bone - seat) < 1.2 && up > 0.35 && up < 1.1) {
                head = bone + in.m.u * 0.07;  // the bone is where the skull begins
                from = "the head bone";
            }
        }
        const fl::V3 at = in.m.toBody(head - in.pos);
        if (!fl::finite(at) || fl::len(at) > 15) return;
        if (!haveHead_ || fl::len(at - head_) > 0.8) {
            if (!haveHead_) log("first person: head at %.2f %.2f %.2f, %s", at.x, at.y, at.z, from);
            head_ = at;
            haveHead_ = true;
        } else
            head_ = head_ + (at - head_) * std::min(1.0, in.dt / 0.5);
    }

    void turnHead(const In& in) {
        double left = in.stickLeft * 150 * in.dt, up = in.stickUp * 100 * in.dt;
        const double game = gameTurned();
        // A stick that rests leaves the control to the mouse, also while you fly with the gamepad.
        if (!in.stickMoves) {
            const double lr = call<float>(GET_CONTROL_NORMAL, 0, joaat("INPUT_LOOK_LR")),
                         ud = call<float>(GET_CONTROL_NORMAL, 0, joaat("INPUT_LOOK_UD"));
            const bool mouse = !in.pad || in.stickRead;
            if (std::isfinite(lr) && std::isfinite(ud)) {
                most_ = std::max({most_, std::fabs(lr), std::fabs(ud)});
                if (mouse && gain_.tick(lr, game))
                    log("first person: the mouse turns %.0f degrees for 1, largest so far %.3f", gain_.value, most_);
                // The mouse says how far, a stick how fast.
                left -= lr * (mouse ? gain_.value : 150 * in.dt);
                up -= ud * (mouse ? gain_.value : 100 * in.dt);
            }
        }
        if (most_ < 1e-4 && !in.stickMoves) followGame(in, left);
        look_.tick(left * in.lookSpeed, up * in.lookSpeed * (in.invert ? -1 : 1), in.back, in.dt);
    }
    double gameTurned() {  // the game's own camera, degrees to the left since the last frame
        if (!nativeExists(GET_GAMEPLAY_CAM_ROT)) return 0;
        const double z = call<Vec>(GET_GAMEPLAY_CAM_ROT, 2).z, by = std::remainder(z - side_, 2 * fl::kPi) / fl::kDeg;
        side_ = z;
        return by;
    }
    // Only if the control stays silent, and from 60 degrees on: less than that the game's camera also turns by itself.
    void followGame(const In& in, double& left) {
        if (!nativeExists(GET_GAMEPLAY_CAM_ROT)) return;
        const double side = std::remainder(side_ - std::atan2(-in.m.f.x, in.m.f.y), 2 * fl::kPi) / fl::kDeg;
        if (!std::isfinite(side)) return;
        if (!follow_ && std::fabs(side) > 60) {
            follow_ = true;
            log("first person: no mouse control, the view follows the game's camera");
        }
        if (follow_) left += std::remainder(side - followed_, 360);
        followed_ = side;
    }

    // Is it on the screen, and where it should be?
    void watch(const In& in, fl::V3 eye, DWORD now) {
        if (yes(IS_CAM_RENDERING, cam_)) {
            if (!drawn_) log("first person: on");
            drawn_ = true;
            seen_ = now;
        } else if (now - seen_ > 1000) {
            if (!drawn_) return fail("the game doesn't show our camera");
            log("first person: something else has the view");
            lost_ = true;
            return stop();
        }
        if (checked_ || !drawn_ || now - since_ < 700) return;
        checked_ = true;
        const double off = fl::len(v3(call<Vec>(GET_FINAL_RENDERED_CAM_COORD)) - eye);
        log("first person: the camera is %.2f m from the eye at %.0f m/s, %s", off, fl::len(in.vel),
            hang_ ? "fixed to the helicopter" : "placed by hand");
        if (hang_ && !(off < 1.5 + fl::len(in.vel) * 0.1)) {
            hang_ = checked_ = false;
            since_ = now;
            if (nativeExists(DETACH_CAM)) call<uint64_t>(DETACH_CAM, cam_);
        }
    }
};

}  // namespace game
