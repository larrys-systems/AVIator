// The overhead panel for starting and stopping the engine by hand (systems/cold_start.h): four controls that move (rendered by tools/render_switches.py), a
// lamp above each, and below them the key to press now or what to wait for. Switches need no electricity, so it is
// there while the displays are still dark. Part of the flight display: hud_glass.h draws it.
#pragma once
#include "display/hud.h"
#include "systems/cold_start.h"

namespace hud {

inline Data::Start startOf(const ColdStart& c, const std::string& key) {
    Data::Start p;
    p.on = c.on() || c.ready();
    p.stopping = c.stopping();
    p.ready = c.ready();
    for (int i = 0; i < 4; ++i) p.at[i] = c.isOn(ColdStart::Control(i));
    p.next = c.next();
    p.progress = c.progress();
    p.mark = c.enough();
    p.key = key;
    p.say = c.order();
    p.why = c.why();
    if (p.next < 0) p.note = c.note(key);
    return p;
}

class StartPanel : public Canvas {
public:
    static constexpr double kWide = 480, kHigh = 214;  // pixels of a window 1080 high, at size 100 %

protected:
    // x, y: the middle of its upper edge, in pixels of the window. k: how solid its plate is
    void startPanel(const Data& d, double x, double y, double k) {
        const Data::Start& s = d.start;
        const double hw = kWide / 2, left = -hw + 16, right = hw - 16;
        cx = x;
        cy = y;
        const bool lit = std::fmod(std::max(d.time, 0.0), 0.9) < 0.6;
        image(StartPlate, 0, kHigh / 2, k);
        text(s.stopping ? "ENGINE SHUTDOWN" : "ENGINE START", left + 8, 14, 11.5, kSteel, 0);
        if (s.next >= 0) text((s.stopping ? "HOLD: BACK TO FULL" : "HOLD: AUTOMATIC"), right - 8, 14, 10.5, kSteel, 2);
        static const char* const names[] = {"BATTERY", "STARTER", "FUEL", "THROTTLE"};
        static constexpr Img looks[][2] = {
            {ToggleOff, ToggleOn}, {ToggleOff, ToggleOn}, {GuardOff, GuardOn}, {KnobIdle, KnobFly}};
        for (int i = 0; i < 4; ++i) {
            const double m = -hw + 62 + 118.6 * i;
            const bool now = s.next == i, on = s.at[i];
            if (now) plate(m - 55, 25, 110, 127, lit ? 0xFFB83D22 : 0xFFB83D0C, lit ? kAmber : 0x8A6424FF, 2);
            // the lamp: amber and flashing when it is your turn, green while it is on
            const bool glows = now ? lit : on;
            image(!glows ? LampOff : now ? LampAmber : LampGreen, m, 42);
            text(names[i], m, 42, 12, !glows ? kSteel : now ? 0x2A1800FF : 0xEFFFF4FF);
            image(looks[i][on], m, 104);
            const uint32_t is = kWhite, isNot = 0x7C848CFF;
            if (i == 3) {
                text("FLY", m + 36, 75, 11, on ? is : isNot);
                text("IDLE", m - 37, 134, 11, on ? isNot : is);
            } else {
                text("ON", m + 36, 80, 11, on ? is : isNot);
                text("OFF", m + 37, 128, 11, on ? isNot : is);
            }
        }
        const double line1 = s.why.empty() ? 185 : 177;
        if (s.next >= 0) {  // your turn: the key as a key cap, and what it does
            const std::string key = upper(s.key);
            const double w = std::max(34.0, 20 + 11.5 * double(key.size()));
            plate(left, line1 - 14, w, 28, lit ? kAmber : 0xB07A1EFF, 0xFFE2A8FF, 1.5);
            text(key, left + w / 2, line1, 15, 0x161006FF);
            text(s.say, left + w + 14, line1, 21, kWhite, 0);
        } else {
            text(s.say, left, line1, 21, s.ready ? kGo : kWhite, 0);
            if (s.progress >= 0) {
                const double from = 40, w = right - from, p = clamp(s.progress, 0, 1);
                text(s.note, right, line1 - 11, 12, kSteel, 2);
                plate(from, line1 + 1, w, 11, 0x05070AFF, 0x4A4F56FF, 1);
                rect(from + 2, line1 + 3, (w - 4) * p, 7, kAmber);
                if (s.mark > 0) rect(from + 2 + (w - 4) * clamp(s.mark, 0, 1) - 1, line1 - 2, 2, 17, kGo);
            } else
                text(s.note, right, line1, 13, kSteel, 2);
        }
        if (!s.why.empty()) text(s.why, left + 8, 201, 12, 0xFF8A66FF, 0);
    }

private:
    static constexpr uint32_t kSteel = 0x9AA2AAFF, kWhite = 0xF2F5F7FF, kGo = 0x2FE36BFF;

    static std::string upper(std::string s) {
        for (char& c : s)
            if (c >= 'a' && c <= 'z') c = char(c - 32);
        return s;
    }
};
}  // namespace hud
