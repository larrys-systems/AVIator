// Writes what the flight display draws in 24 situations, one operation per line: 0 rectangle, 1 text, 2 picture with
// its name. hud_direct2d.cpp turns that into pictures, so the display can be judged without the game.
//   hud_preview [height of the window, 1440] [hud_scale, 1] [units, 0] > ops.txt
// Units: 0 km/h and metres, 1 knots and feet. Damage, fuel and weather from scene 6 on.
#include <cstdio>
#include <cstdlib>
#include "advisors/guide.h"
#include "display/hud_glass.h"
using namespace hud;
static M3 att(double head, double pitch, double bank) {
    M3 m;
    m.turn({0, 0, -head * kDeg});
    m.turn(m.r * (pitch * kDeg));
    m.turn(m.f * (bank * kDeg));
    return m;
}
int main(int argc, char** argv) {
    const double tall = argc > 1 ? std::atof(argv[1]) : 1440, wide = tall * 16 / 9,
                 scale = argc > 2 ? std::atof(argv[2]) : 1;
    const bool knots = argc > 3 && std::atoi(argv[3]);
    for (int i = 0; i < 24; ++i) {
        Data d;
        Radar r;
        r.works = i != 5;
        d.flying = i != 4;
        d.pos = {-7000, 1800, 140};
        d.wpt = i != 4;
        d.wptAt = {-5600, 3900, 20};
        d.time = 0.1;
        const auto wall = [&](double from, double to, double dist) {
            for (int s = 0; s < 72; ++s) {
                const double a = s * 5.0;
                double rel = a - from;
                while (rel < 0) rel += 360;
                if (rel > to - from) continue;
                const double q = a * kDeg, mid = (from + to) / 2 * kDeg, l = dist / std::max(0.3, std::cos(q - mid));
                r.slot[s] = {d.pos + V3{std::sin(q) * l, std::cos(q) * l, 0}, true, 0.2};
            }
        };
        switch (i) {
            case 0:
                d.m = att(48, -6, 12);
                d.vel = {34, 31, 1.5};
                d.agl = 112;
                d.torque = 0.71;
                d.g = 1.1;
                d.roll = 0.3;
                d.pitch = -0.2;
                d.collective = 0.58;
                wall(20, 70, 190);
                wall(120, 150, 90);
                break;
            case 1:
                d.m = att(312, 24, -38);
                d.pos.z = 46;
                d.vel = {-33, 26, -9};
                d.agl = 31;
                d.torque = 0.32;
                d.g = 1.7;
                d.pitch = 0.9;
                d.roll = -0.6;
                d.yaw = 0.3;
                d.collective = 0.2;
                wall(290, 335, 70);
                d.wptAt = d.pos + V3{-60, 50, 0};
                break;
            case 2:
                d.m = att(90, 2, -1);
                d.pos.z = 24.4;
                d.vel = {1.2, -0.8, -1.1};
                d.agl = 4.4;
                d.torque = 0.78;
                d.collective = 0.5;
                wall(300, 380, 22);
                wall(60, 110, 34);
                wall(170, 200, 14);
                d.wptAt = d.pos + V3{12, -5, 0};
                break;
            case 3:
                d.m = att(178, -28, 5);
                d.vel = {4, -66, -26};
                d.agl = 42;
                d.torque = 0.9;
                d.g = 0.8;
                wall(160, 200, 120);
                r.pathHit = 95;
                r.pathNormal = {0, 0, 1};
                break;
            case 4:
                d.m = att(5, 0, 0);
                d.vel = {};
                d.agl = 0;
                d.pos.z = 12;
                break;
            default: {  // 6 low fuel and hot, 7 fire, 8 leak, hydraulics and wind, 9 displays failing, 10 radar out, 11
                        // nothing wrong, 12 a lot wrong, 13 filling up, 14 lever up, 15 glide, 16 flare (no engine)
                d.m = att(48, -4, 5);
                d.vel = {24, 21, 0.4};
                d.agl = 96;
                d.torque = 0.68;
                d.g = 1.0;
                d.roll = 0.1;
                d.pitch = -0.15;
                d.collective = 0.55;
                wall(20, 70, 190);
                wall(120, 150, 90);
                sys::Status& s = d.sys;
                s.fuel = 0.64;
                s.fuelMinutes = 71;
                s.temp = 0.62;
                s.wind = {-5, 1.5, 0};
                if (i == 6) s.fuel = 0.07, s.fuelMinutes = 7.6, s.temp = 1.08, s.wind = {};
                if (i == 7) s.fire = true, s.fireLeft = 22.4, s.temp = 1.21, s.powerLost = 0.3;
                if (i == 8) s.leak = true, s.hydraulics = 1, s.fuel = 0.17, s.fuelMinutes = 6, s.wind = {9, -8, 0};
                if (i == 9) s.displays = 0.55, d.time = 1.9;
                if (i == 10) s.radarOut = true, d.traffic = {{d.pos + V3{120, -40, 24}, 0, 1}};
                if (i == 12)
                    s.gearbox = 0.9, s.hydraulics = 0.6, s.blade = 0.3, s.ice = 0.6, s.leak = true, s.fuel = 0.31,
                    s.fuelMinutes = 0.6, s.temp = 0.95, s.wind = {0, 21, 0};
                if (i == 13)
                    d.flying = false, d.standing = true, d.vel = {}, d.agl = 0, s.refuelling = true, s.fuel = 0.46;
                if (i > 13 && i < 17) {
                    d.engine = false;
                    d.torque = 0;
                    s.powerLost = 1;
                    s.temp = 0.5;
                    auto& g = d.glide;
                    g.on = true;
                    g.lower = i == 14;
                    d.rpm = i == 14 ? 0.72 : 0.86;
                    d.collective = i == 14 ? 0.9 : 0.12;
                    d.agl = i == 16 ? 31 : 78;
                    d.vel = i == 16 ? V3{18, 16, -7} : V3{22, 20, -9.5};
                    d.m = att(48, i == 16 ? 6 : -4, 2);
                    g.pitch = i == 16 ? 14 : -4;
                    g.speed = 32;
                    g.reach = d.agl * 3.1;
                    g.drift = {-40, 12, 0};
                    d.wptAt = d.pos + V3{120, 130, -78};
                    d.cue = i == 14 ? "LOWER COLLECTIVE" : i == 15 ? "GLIDE: GOOD" : "FLARE: NOSE UP";
                    d.note = i == 14 ? "LET GO OF W" : i == 15 ? "HOLD 110 KM/H" : "NOSE TO THE AMBER MARKS";
                    d.cueGood = i == 15;
                }
                break;
            }
            case 5:
                d.m = att(355, 3, 68);
                d.vel = {10, 60, -2};
                d.agl = 88;
                d.torque = 1.05;
                d.g = 2.1;
                d.roll = 1;
                break;
        }
        if (d.wpt && i < 3) {  // guided: 0 on the way, 1 short of the spot, 2 over it
            guide::Spot sp;
            sp.on = true;
            sp.at = d.wptAt = d.pos + (i == 0 ? V3{420, 390, 0} : i == 1 ? V3{-60, 50, 0} : V3{7, -5, 0});
            sp.at.z = d.wptAt.z = d.pos.z - d.agl;
            sp.known = true;
            guide::Guide g;
            g.update(sp, d.pos, d.pos.z, d.vel, d.m, d.agl, d.vne, true);
            d.guided = g.active;
            d.spotKnown = true;
            d.over = g.over;
            d.wantSpeed = g.wantSpeed;
            d.wantAlt = d.pos.z + g.wantHeight - g.height;
            d.cue = g.text();
            d.cueGood = g.cue == guide::Cue::OnPath || g.cue == guide::Cue::Land;
            char b[40];
            std::snprintf(b, sizeof b, g.over ? "%.1f m to the spot" : "%.0f m to the spot", g.dist);
            d.note = b;
        }
        if (i == 2)
            d.hover = 2;
        else if (i == 1)
            d.hover = 1;
        if (i == 4) {
            d.standing = true;
            d.rpm = 1;
            d.result = "GOOD LANDING  84";
            d.resultNote = "1.4 m/s down   drift 0.5   2.3 m off";
            d.resultGood = true;
        }
        if (i == 0) {
            d.avoid = 1;
            d.trafficText = "2 O'CLOCK  900 m";
            d.traffic = {{d.pos + V3{90, 60, -14}, 3, 3}, {d.pos + V3{-120, 90, 60}, -3, 1}};
        }
        if (i == 1) {
            d.trafficText = "10 O'CLOCK  1100 m";
            d.traffic = {{d.pos + V3{-110, 30, 24}, 0, 2}, {d.pos + V3{40, -100, -40}, 0, 0}};
        }
        if (i == 2) d.traffic = {{d.pos + V3{50, 60, 35}, 0, 1}};
        if (i == 5) {
            d.avoid = -1;
            d.trafficText = "12 O'CLOCK  700 m";
            d.traffic = {{d.pos + V3{-5, 130, 10}, -4, 3}};
        }
        if (i > 16) {  // by hand: 17 dark, 18 starter, 19 fuel now, 20 light-up, 21 throttle, 22 hot start, 23 stopping
            ColdStart c;
            ColdStart::In in;
            in.dt = 0.05;
            const auto wait = [&](double t) {
                for (in.press = false; t > 0; t -= in.dt) c.tick(in);
            };
            const auto press = [&] {
                in.press = true;
                c.tick(in);
            };
            c.begin();
            if (i > 17) press();
            if (i > 17) press();
            if (i > 17) wait(i == 18 || i == 22 ? 1 : 4);
            if (i > 19) press();
            if (i > 19) wait(i == 20 ? 2 : 14);
            if (i == 23) c.shutDown(1, 0.4), wait(3);
            d.flying = false;
            d.standing = true;
            d.vel = {};
            d.agl = 0;
            d.wpt = false;
            d.dark = !c.power();
            d.rpm = c.rotor;
            d.sys.temp = c.temp;
            d.cue = c.cue();
            d.note = c.note("Page Up");
            d.cueGood = c.good();
            d.start = startOf(c, "Page Up");
        }
        if (i > 5) {
            Warner w;
            w.tick(0.03, d, r);
        }
        Glass h;
        h.knots = knots;
        h.draw(d, r, wide, tall, scale, i != 5);
        if (i == 2) h.draw(d, r, wide, tall, scale, true);
        std::printf("SCENE %d %zu\n", i, h.ops.size());
        for (const Op& o : h.ops)
            std::printf("%d %f %f %f %f %08X %d %s\n", o.img >= 0 ? 2 : o.text, o.x, o.y, o.w, o.h, o.rgba, o.align,
                        o.img >= 0 ? (std::string(kImages[o.img].name) + "_" + std::to_string(h.imageSize)).c_str()
                                   : o.str.c_str());
    }
}
