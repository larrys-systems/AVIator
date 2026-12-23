// The overhead panel for starting and stopping the engine by hand (systems/cold_start.h): four controls that move, a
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
    static constexpr double kWide = 480, kHigh = 178;  // pixels of a window 1080 high, at size 100 %

protected:
    // x, y: the middle of its upper edge, in pixels of the window. k: how solid its plate is
    void startPanel(const Data& d, double x, double y, double k) {
        const Data::Start& s = d.start;
        const double hw = kWide / 2, left = -hw + 16, right = hw - 16;
        cx = x;
        cy = y;
        const bool lit = std::fmod(std::max(d.time, 0.0), 0.9) < 0.6;
        plate(-hw, 0, kWide, kHigh, fade(0x1D2024FF, k), 0x4A4F56FF, 1.5);
        for (const double sx : {-hw + 7, hw - 7})
            for (const double sy : {7.0, kHigh - 7}) disc(sx, sy, 2.4, 0x59616AFF);
        text(s.stopping ? "ENGINE SHUTDOWN" : "ENGINE START", left, 14, 11.5, kSteel, 0);
        if (s.next >= 0) text((s.stopping ? "HOLD: BACK TO FULL" : "HOLD: AUTOMATIC"), right, 14, 10.5, kSteel, 2);
        static const char* const names[] = {"BATTERY", "STARTER", "FUEL", "THROTTLE"};
        for (int i = 0; i < 4; ++i) {
            const double m = -hw + 60 + 120 * i;
            const bool now = s.next == i, on = s.at[i];
            if (now) plate(m - 55, 25, 110, 92, lit ? 0x3A2C0CFF : 0x26231CFF, lit ? kAmber : 0x7A5A20FF, 2);
            // the lamp: amber and flashing when it is your turn, green while it is on
            const uint32_t c = now ? kAmber : on ? kGo : 0x59616AFF;
            const bool glows = now ? lit : on;
            plate(m - 46, 31, 92, 21, !glows ? 0x0C0D0FFF : now ? 0x5A3F06FF : 0x0B3D1EFF, glows ? c : 0x3A3D42FF, 1.3);
            text(names[i], m, 41.5, 12, glows ? c : kSteel);
            if (i == 3)
                knob(m, 85, on);
            else
                toggle(m, 84, on, i == 2);
        }
        rect(left, 122, right - left, 1, 0x4A4F56FF);
        const double line1 = s.why.empty() ? 149 : 142;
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
        if (!s.why.empty()) text(s.why, left, 167, 12, 0xFF8A66FF, 0);
    }

private:
    static constexpr uint32_t kSteel = 0x9AA2AAFF, kWhite = 0xF2F5F7FF, kGo = 0x2FE36BFF;

    static std::string upper(std::string s) {
        for (char& c : s)
            if (c >= 'a' && c <= 'z') c = char(c - 32);
        return s;
    }
    void disc(double x, double y, double r, uint32_t c) {  // a slice for every pixel of height
        const double a = X(x), m = Y(y), q = r * S;
        for (double v = std::floor(m - q); v < m + q; ++v) {
            const double t = std::max(v, m - q), e = std::min(v + 1, m + q), h = (t + e) / 2 - m,
                         w = std::sqrt(std::max(0.0, q * q - h * h));
            px(a - w, t, a + w, e, c);
        }
    }
    void labels(double x, double y, const char* up, const char* down, bool on) {
        text(up, x, y - 18, 11, on ? kWhite : 0x59616AFF, 0);
        text(down, x, y + 18, 11, on ? 0x59616AFF : kWhite, 0);
    }
    void toggle(double x, double y, bool on, bool red) {  // a bat handle in its nut, up is on
        const double dir = on ? -1 : 1, tip = y + dir * 21;
        x -= 14;
        disc(x, y, 13, 0x0A0B0DFF);
        disc(x, y, 11.5, 0x6A727BFF);
        disc(x, y, 7.5, 0x0A0B0DFF);
        const uint32_t c = red ? 0xE0483AFF : 0xD5DADFFF;
        const double a = std::min(y, tip), b = std::max(y, tip);
        fill({{x - (on ? 6.0 : 3.5), a},
              {x + (on ? 6.0 : 3.5), a},
              {x + (on ? 3.5 : 6.0), b},
              {x - (on ? 3.5 : 6.0), b}},
             c);
        disc(x, tip, 6, c);
        disc(x, tip, 3, red ? 0xFF8A7CFF : 0xFFFFFFFF);
        labels(x + 21, y, "ON", "OFF", on);
    }
    void knob(double x, double y, bool on) {  // turned to FLY or IDLE
        x -= 14;
        disc(x, y, 20, 0x0A0B0DFF);
        disc(x, y, 18.5, 0x4A5159FF);
        disc(x, y, 14, 0x2B2F34FF);
        const double a = (on ? 45 : 135) * kDeg, s = std::sin(a), c = -std::cos(a);
        line(x - 8 * s, y - 8 * c, x + 17 * s, y + 17 * c, kWhite, 3.5);
        labels(x + 24, y, "FLY", "IDLE", on);
    }
};
}  // namespace hud
