// The flight display: the glass cockpit of a real helicopter. Left the flight display: airspeed and
// height on tapes with rolling digits, horizon, climb, compass rose. Right terrain and traffic, engine dials, crew
// messages, controls. The colours mean what they mean in a real one: green normal, yellow caution, red warning, magenta
// where the computer leads you, cyan traffic. Measures are pixels of a window 1080 high at size 100 %, from the upper
// left corner of each screen.
#pragma once
#include <cctype>
#include "display/start_panel.h"

namespace hud {

// Cues come in km/h and metres. For a cockpit in knots and feet: "SLOW TO 50" -> "SLOW TO 27 KT", "78 m to the spot" ->
// "256 ft to the spot"
inline std::string inKnotsAndFeet(const std::string& s) {
    std::string out;
    size_t i = 0;
    char b[24];
    const auto before = [&](const char* w) {
        const size_t n = std::strlen(w);
        return i >= n && s.compare(i - n, n, w) == 0;
    };
    while (i < s.size()) {
        if (!std::isdigit(static_cast<unsigned char>(s[i]))) {
            out += s[i++];
            continue;
        }
        size_t used = 0;
        const double v = std::stod(s.substr(i), &used);
        size_t end = i + used;
        const char* f = nullptr;
        double k = 1;
        const auto after = [&](const char* w) {
            const size_t n = std::strlen(w);
            return s.compare(end, n, w) == 0 && (end + n == s.size() || s[end + n] == ' ');
        };
        if (after(" KM/H"))
            f = "%.0f KT", k = 1 / 1.852, end += 5;
        else if (after(" m/s"))
            f = "%.0f fpm", k = 196.85, end += 4;
        else if (after(" m"))
            f = "%.0f ft", k = 3.28084, end += 2;
        else if (before("TO "))
            f = "%.0f KT", k = 1 / 1.852;
        else if (before("drift "))
            f = "%.1f kt", k = 1.94384;
        if (f) {
            std::snprintf(b, sizeof b, f, v * k);
            out += b;
        } else
            out += s.substr(i, used);
        i = end;
    }
    return out;
}

class Glass : public StartPanel {
public:
    bool knots = false;  // knots, feet, feet a minute. Otherwise km/h, metres, metres a second
    // kEdge, kBottom: the left one stands above the game's vehicle card and map
    static constexpr double kEdge = 32.4, kBottom = 755, kFrame = 12, kLeftW = 392, kLeftH = 420, kRightW = 248,
                            kRightH = 476,
                            kMiddle = 487;  // with the bezel; kMiddle: of the right one, from above

    static constexpr uint32_t gWhite = 0xF2F5F7FF, gGrey = 0x9AA2AAFF, gLine = 0x59616AFF, gGreen = 0x2FE36BFF,
                              gYellow = 0xFFD21FFF, gRed = 0xFF3B3BFF, gMagenta = 0xFF5CF4FF, gCyan = 0x4FE3FFFF,
                              gBlack = 0x05070AFF;
    static constexpr double kW = 368, kHe = 396, kX = 172, kY = 132, kTop = 35, kEnd = 229, kTapeL = 62, kTapeR = 282,
                            kVsi = 342;  // kX, kY: middle of the horizon
    // Colours of the horizon by elevation, brighter towards it: the first kGround are below it, the others above
    static constexpr double kBandEnds[] = {-24, -14, -7, -3, 0, 2, 5, 10, 18, 30};
    static constexpr uint32_t kBands[] = {0x3A2411FF, 0x4B2F17FF, 0x5C3B1DFF, 0x6C4724FF, 0x7B532BFF, 0x5E9BD6FF,
                                          0x468ACCFF, 0x3179C0FF, 0x1F67B1FF, 0x12549EFF, 0x0A438AFF};
    static constexpr int kGround = 5;
    static constexpr double kDegree = 4.6;  // pixels of the horizon

    void draw(const Data& d, const Radar& radar, double pxW, double pxH, double scale, bool full) {
        ops.clear();
        W = pxW;
        H = pxH;
        const double one = H / 1080;
        S = one * scale;
        imageSize = S < 1.05 ? 0 : S < 1.4 ? 1 : 2;
        const V3 air = d.vel - d.sys.wind, body = d.m.toBody(air);
        const double ias = fl::len(air), v = fl::len(d.vel), ground = std::hypot(d.vel.x, d.vel.y),
                     heading = wrap360(std::atan2(d.m.f.x, d.m.f.y) / kDeg), solid = clamp(0.4 + 0.6 * shade, 0, 1);
        feelWind(d);
        if (d.start.on)  // under the edge where the left panel ends, so nothing can meet
            overhead(d, one, solid);
        if (d.dark) return;
        cx = kEdge * one + kFrame * S;
        cy = kBottom * one - (kLeftH - kFrame) * S;
        image(BezelLeft, kLeftW / 2 - kFrame, kLeftH / 2 - kFrame, solid);
        part(d, 0, 1, [&] { attitude(d, body, ias); });
        part(d, 0, 3, [&] { speedTape(d, ias, v); });
        part(d, 0, 4, [&] {
            heightTape(d);
            climb(d);
        });
        part(d, 0, 2, [&] { rose(d, heading, ground); });
        part(d, 0, 5, [&] { modes(d); });
        image(SheenLeft, kLeftW / 2 - kFrame, kLeftH / 2 - kFrame);
        if (full) {
            cx = W - kEdge * one - (kRightW - kFrame) * S;
            cy = kMiddle * one - (kRightH / 2 - kFrame) * S;
            image(BezelRight, kRightW / 2 - kFrame, kRightH / 2 - kFrame, solid);
            part(d, 1, 6, [&] { terrain(d, radar, heading, ground); });
            part(d, 1, 7, [&] { engine(d); });
            part(d, 1, 8, [&] {
                messages(d, d.warning ? d.problems : problems(d));
                controls(d);
            });
            image(SheenRight, kRightW / 2 - kFrame, kRightH / 2 - kFrame);
        }
        cx = W / 2;
        cy = 508 * one;
        if (showAlerts) annunciator(d, radar);
    }

private:
    void overhead(const Data& d, double one, double solid) {
        const double was = S;
        S = std::min(S, 1.2 * one);
        startPanel(d, W / 2, (kBottom + 12) * one, std::max(solid, 0.85));
        S = was;
    }
    double speed(double v) const { return v * (knots ? 1.943844 : 3.6); }
    double height(double m) const { return knots ? m * 3.28084 : m; }
    std::string away(double m) const {
        return !knots ? metres(m) : m > 900 ? num("%.1f NM", m / 1852) : num("%.0f ft", height(m));
    }
    std::string cue(const std::string& s) const { return knots ? inKnotsAndFeet(s) : s; }

    // Digits on wheels: the last one turns all the time, the others when it passes over. step: what the last wheel
    // counts in (20: two digits, 00 20 40 ..)
    void wheels(double right, double y, double v, int step, double size, uint32_t c) {
        const bool below = v < 0;
        v = std::fabs(v);
        const int cycle = step == 1 ? 10 : 100;
        const double w = 0.556 * size, sp = size * 0.86;
        double x = right;
        const auto wheel = [&](double pos, int digits, double room,
                               bool blankZero) {  // pos: 3.2 = the 3, turning towards the 4
            const double base = std::floor(pos), r = pos - base;
            for (int k = -1; k <= 1; ++k) {
                const double dy = (r - k) * sp, a = clamp((room - std::fabs(dy)) / (size * 0.32), 0, 1);
                const int64_t n = int64_t(base) + k;
                if (a <= 0.02 || n < 0 || (blankZero && n == 0)) continue;
                const int digit = int(n % (cycle / step)) * step;
                text(digits == 2 ? num("%02.0f", digit) : num("%.0f", digits == 1 ? double(n % 10) : 0), x, y + dy,
                     size, fade(c, a), 2);
            }
        };
        wheel(v / step, step == 1 ? 1 : 2, size * 1.05, false);
        x -= w * (step == 1 ? 1 : 2);
        for (int64_t unit = cycle; unit <= 10000; unit *= 10) {
            const double turn = clamp((std::fmod(v, double(unit)) - double(unit - step)) / step, 0, 1),
                         base = std::floor(v / double(unit));
            if (base < 1 && turn <= 0) break;
            const double pos = base + turn, r = pos - std::floor(pos);
            for (int k = 0; k <= 1; ++k) {
                const int64_t n = int64_t(std::floor(pos)) + k;
                const double dy = (r - k) * sp, a = clamp((size * 0.72 - std::fabs(dy)) / (size * 0.32), 0, 1);
                if (a > 0.02 && n > 0) text(num("%.0f", double(n % 10)), x, y + dy, size, fade(c, a), 2);
            }
            x -= w;
        }
        if (below) text("-", x, y, size, c, 2);
    }
    // Black window with a white frame; the part where the last wheel turns is higher
    void window(double x0, double x1, double y, double wheelW, bool tipRight, uint32_t c) {
        const double h = 13, big = 20;
        if (tipRight)
            fill({{x1, y - 6}, {x1 + 7, y}, {x1, y + 6}}, c);
        else
            fill({{x0, y - 6}, {x0 - 7, y}, {x0, y + 6}}, c);
        plate(x0, y - h, x1 - x0, h * 2, gBlack, c, 1.3);
        plate(x1 - wheelW, y - big, wheelW, big * 2, gBlack, c, 1.3);
        rect(x1 - wheelW - 1, y - h + 1.5, 3, h * 2 - 3, gBlack);
    }
    void bug(double x, double y, double dir) { fill({{x, y}, {x + dir * 8, y - 7}, {x + dir * 8, y + 7}}, gMagenta); }

    // ---- horizon: gradients, ladder, bank with slip, flight path ----
    void attitude(const Data& d, V3 body, double ias) {
        const double k = kDegree, up = kY - kTop, down = kEnd - kY, bx = 106, ox = cx, oy = cy;
        cx = X(kX);
        cy = Y(kY);  // from its middle
        const double pitch = std::asin(clamp(d.m.f.z, -1, 1)) / kDeg, bank = std::atan2(-d.m.r.z, d.m.u.z),
                     c = std::cos(-bank), s = std::sin(-bank), x0 = -kX, x1 = kW - kX;
        const auto put = [&](double x, double deg, double& a, double& b) {
            const double y = (pitch - deg) * k;
            a = x * c - y * s;
            b = x * s + y * c;
        };
        const auto bar = [&](double a, double b, double deg, double deg1, uint32_t col, double w, double top) {
            double p, q, e, f;
            put(a, deg, p, q);
            put(b, deg1, e, f);
            clipped(p, q, e, f, bx, top, down, col, w);
        };
        {  // bands of elevation, row by row, equal rows as one
            const int rows = std::max(1, int(std::ceil((up + down) / 1.5)));
            const double rh = (up + down) / rows;
            int was = -1;
            double from = -up;
            const auto elevation = [&](double x, double y) {  // of a point on the display
                return pitch - (y * c - x * s) / k;
            };
            const auto band = [&](double e) {
                int i = 0;
                while (i < 10 && e > kBandEnds[i]) ++i;
                return i;
            };
            const auto flush = [&](double to) {
                if (was >= 0 && to > from) rect(x0, from, x1 - x0, to - from, kBands[was]);
            };
            for (int i = 0; i < rows; ++i) {
                const double y = -up + rh * i, m = y + rh / 2;
                const int a = band(elevation(x0, m)), b = band(elevation(x1, m));
                if (a == b) {
                    if (a != was) {
                        flush(y);
                        from = y;
                        was = a;
                    }
                    continue;
                }
                flush(y);
                was = -1;
                double x = x0;
                for (int n = a;; n += a < b ? 1 : -1) {
                    const double lim =
                        n == b ? x1 : clamp((m * c - (pitch - kBandEnds[a < b ? n : n - 1]) * k) / s, x, x1);
                    rect(x, y, lim - x, rh, kBands[n]);
                    x = lim;
                    if (n == b) break;
                }
                from = y + rh;
            }
            flush(down);
        }
        {
            double a, b, e, f;
            put(-400, 0, a, b);
            put(400, 0, e, f);
            const double mid = kW / 2 - kX;
            cx += mid * S;
            clipped(a - mid, b, e - mid, f, kW / 2 - 1.5, up, down, 0xFFFFFFFF, 1.8);
            cx -= mid * S;
        }
        rect(-kX, -up, kTapeL, up + down, 0x0A0E1373);
        rect(kTapeR - kX, -up, kW - kTapeR, up + down, 0x0A0E1373);
        const double clear = 62;
        for (int n = -36; n <= 36; ++n) {  // every 2.5 degrees
            const double deg = n * 2.5;
            if (!n || std::fabs(deg - pitch) > 22) continue;
            const double w = n % 4 == 0 ? 38 : n % 2 == 0 ? 20 : 9;
            bar(-w, w, deg, deg, gWhite, 1.5, clear);
            if (n % 4 == 0)
                for (int side = -1; side <= 1; side += 2) {
                    double a, b;
                    put(side * (w + 12), deg, a, b);
                    if (std::fabs(a) < bx - 8 && b < down - 8 && b > -clear && (b > -35 || std::hypot(a, b) < 68))
                        text(num("%.0f", std::fabs(deg)), a, b, 12, gWhite);
                }
        }
        if (std::fabs(pitch) > 21) {  // the horizon is out of view: red arrows to it
            const double dir = pitch > 0 ? 1 : -1;
            for (int i = 0; i < 2; ++i) {
                const double y = dir * (44 + 16 * i), h = dir * 14;
                line(-24 * c - (y - h) * s, -24 * s + (y - h) * c, -y * s, y * c, gRed, 5);
                line(-y * s, y * c, 24 * c - (y - h) * s, 24 * s + (y - h) * c, gRed, 5);
            }
        }
        // bank: scale, pointer, and under the pointer the slip bar. Where it goes, that pedal
        const double r = 80;
        const auto pt = [](double a, double rad) { return P{rad * std::sin(a), -rad * std::cos(a)}; };
        for (int i = -12; i < 12; ++i) {
            const P a = pt(i * 5 * kDeg, r), b = pt((i + 1) * 5 * kDeg, r);
            line(a.x, a.y, b.x, b.y, gWhite, 1.3);
        }
        for (int a : {-60, -45, -30, -20, -10, 10, 20, 30, 45, 60}) {
            const P p = pt(a * kDeg, r), q = pt(a * kDeg, r + (a % 30 ? 6 : 11));
            line(p.x, p.y, q.x, q.y, gWhite, a % 30 ? 1.3 : 2);
        }
        fill({pt(0, r + 1), pt(-0.075, r + 11), pt(0.075, r + 11)}, gWhite);
        const double q = clamp(bank, -66 * kDeg, 66 * kDeg),
                     slip =
                         ias > 8 ? clamp(std::atan2(body.x, std::max(body.y, 1.0)) / kDeg / 15, -1.3, 1.3) * 0.17 : 0,
                     deep = std::fabs(bank / kDeg);
        const uint32_t bc = deep > 60 ? gRed : deep > 45 ? gYellow : gWhite;
        fill({pt(q, r - 2), pt(q - 0.085, r - 12), pt(q + 0.085, r - 12)}, bc);
        fill({pt(q + slip - 0.09, r - 14), pt(q + slip + 0.09, r - 14), pt(q + slip + 0.115, r - 18),
              pt(q + slip - 0.115, r - 18)},
             bc);
        if (d.glide.on)
            for (const auto& [col, w] : {std::pair{gBlack, 6.0}, std::pair{kAmber, 3.5}})
                for (int side = -1; side <= 1; side += 2) {  // the nose goes here
                    const double p = clamp(d.glide.pitch, pitch - 13, pitch + 13);
                    bar(side * 62, side * 92, p, p, col, w, up);
                    bar(side * 62, side * 62, p - 1.6, p + 1.6, col, w, up);
                }
        const double lx = bx - 16, ly = std::min(up, down) - 16;
        if (d.guided && d.spotKnown) {  // the landing spot
            const V3 to = d.m.toBody(d.wptAt - (d.pos - V3{0, 0, 1.5}));
            double fx = std::atan2(to.x, to.y) / kDeg * k,
                   fy = -std::atan2(to.z, std::max(std::hypot(to.x, to.y), 0.1)) / kDeg * k;
            const bool out = std::fabs(fx) > lx || std::fabs(fy) > ly;
            fx = clamp(fx, -lx, lx);
            fy = clamp(fy, -ly, ly);
            for (int i = 0; i < 4; ++i) {
                const double sx = i & 1 ? 1 : -1, sy = i & 2 ? 1 : -1;
                const uint32_t m = fade(gMagenta, out ? 0.6 : 1);
                line(fx + sx * 11, fy + sy * 11, fx + sx * 5, fy + sy * 11, m, 1.8);
                line(fx + sx * 11, fy + sy * 11, fx + sx * 11, fy + sy * 5, m, 1.8);
            }
        }
        if (fl::len(d.vel) > 5) {  // flight path: where you will be, over the ground
            const V3 b = d.m.toBody(d.vel);
            double fx = std::atan2(b.x, std::max(b.y, 0.2 * std::max(std::fabs(b.y), 1e-3))) / kDeg * k,
                   fy = -std::atan2(b.z, std::hypot(b.x, b.y)) / kDeg * k;
            const bool out = std::fabs(fx) > lx || std::fabs(fy) > ly || b.y < 0;
            fx = clamp(fx, -lx, lx);
            fy = clamp(fy, -ly, ly);
            const uint32_t g = fade(gGreen, out ? 0.55 : 1);
            ring(fx, fy, 6, g, 1.7, 14);
            line(fx - 16, fy, fx - 6, fy, g, 1.7);
            line(fx + 6, fy, fx + 16, fy, g, 1.7);
            line(fx, fy - 6, fx, fy - 12, g, 1.7);
        }
        // the helicopter: yellow wings and a nose, black edges
        for (int side = -1; side <= 1; side += 2) {
            fill({{side * 72.0, -4}, {side * 72.0, 4}, {side * 44.0, 4}, {side * 38.0, 0}, {side * 44.0, -4}}, gBlack);
            fill({{side * 70.5, -2.6}, {side * 70.5, 2.6}, {side * 44.6, 2.6}, {side * 40.4, 0}, {side * 44.6, -2.6}},
                 gYellow);
            fill({{0, -1.5}, {side * 28.0, 14}, {side * 13.0, 14}}, gBlack);
            fill({{0, 0.5}, {side * 24.0, 12.8}, {side * 13.4, 12.8}}, gYellow);
        }
        cx = ox;
        cy = oy;
    }

    // ---- airspeed. v: over the ground, what the guidance counts in; its mark is moved by the wind so that lining it
    // up is right ----
    void speedTape(const Data& d, double ias, double v) {
        const double now = speed(ias), vne = speed(d.vne), k = knots ? 1.7 : 1.05, half = kEnd - kY, in = kTapeL;
        const int minor = 10, major = 20;
        const auto y = [&](double s) { return kY - (s - now) * k; };
        const auto strip = [&](double a, double b, uint32_t c) {
            const double t = clamp(y(b), kTop, kEnd), e = clamp(y(a), kTop, kEnd);
            if (e > t) rect(in - 5, t, 5, e - t, c);
        };
        strip(0, vne * 0.95, 0x1FA64EFF);
        strip(vne * 0.95, vne, gYellow);
        if (y(vne) > kTop) {  // striped past never-exceed
            strip(vne, vne + 900, gWhite);
            for (double b = vne; y(b) > kTop; b += 12 / k) strip(b, b + 6 / k, gRed);
        }
        for (int a = std::max(0, int(std::ceil((now - half / k) / minor)) * minor); y(a) > kTop + 5; a += minor) {
            if (y(a) > kEnd - 4) continue;
            const bool big = a % major == 0;
            rect(in - 5 - (big ? 9 : 5), y(a) - 0.7, big ? 9 : 5, 1.4, gWhite);
            if (big && std::fabs(y(a) - kY) > 25 && y(a) > kTop + 24 && y(a) < kEnd - 22)
                text(num("%.0f", a), in - 18, y(a), 14, gWhite, 2);
        }
        const double want = d.glide.on && d.glide.speed > 0 ? d.glide.speed
                            : d.guided && !d.glide.on       ? d.wantSpeed
                                                            : -1;
        if (want >= 0) {
            bug(in - 1, clamp(y(now + speed(want - v)), kTop + 26, kEnd - 24), 1);
            plate(0, kTop, kTapeL, 17, gBlack, gLine, 1);
            text(num("%.0f", speed(want)), kTapeL / 2, kTop + 8.5, 13, gMagenta);
        }
        plate(0, kEnd - 16, kTapeL, 16, gBlack, gLine, 1);
        text(knots ? "IAS KT" : "IAS KM/H", kTapeL / 2, kEnd - 8, 10.5, gGrey);
        const uint32_t c = now > vne ? gRed : now > vne * 0.95 ? gYellow : gWhite;
        window(4, in - 7, kY, 15, true, gWhite);
        wheels(in - 10, kY, now, 1, 20, c);
    }
    void heightTape(const Data& d) {
        const double now = height(d.pos.z), k = knots ? 0.42 : 1.6, x = kTapeR, w = kVsi - kTapeR, half = kEnd - kY;
        const int minor = knots ? 20 : 5, major = knots ? 100 : 20;
        const auto y = [&](double a) { return kY - (a - now) * k; };
        const double g = y(now - height(std::max(d.agl, 0.0)));  // the ground, hatched
        if (g < kEnd) {
            rect(x, g, w, kEnd - g, 0x6B4A1EFF);
            for (double q = g + 5; q < kEnd - 1; q += 6) rect(x, q, w, 1.4, 0xA8782FFF);
            rect(x, g - 1, w, 2, gYellow);
        }
        for (int a = int(std::ceil((now - half / k) / minor)) * minor; y(a) > kTop + 5; a += minor) {
            if (y(a) > kEnd - 4) continue;
            const bool big = a % major == 0;
            rect(x, y(a) - 0.7, big ? 9 : 5, 1.4, gWhite);
            if (big && std::fabs(y(a) - kY) > 25 && y(a) > kTop + 24 && y(a) < kEnd - 22)
                text(num("%.0f", a), x + 13, y(a), 13, gWhite, 0);
        }
        if (d.guided && !d.avoid && !d.glide.on) {
            bug(x + 1, clamp(y(height(d.wantAlt)), kTop + 26, kEnd - 24), -1);
            plate(x, kTop, w, 17, gBlack, gLine, 1);
            text(num("%.0f", height(d.wantAlt)), x + w / 2, kTop + 8.5, 13, gMagenta);
        }
        plate(x, kEnd - 16, w, 16, gBlack, gLine, 1);
        text(knots ? "ALT FT" : "ALT M", x + w / 2, kEnd - 8, 10.5, gGrey);
        const bool wide = std::fabs(now) >= 10000;
        window(x + 7, x + w, kY, knots ? 25 : 14, false, gWhite);
        wheels(x + w - 3, kY, now, knots ? 20 : 1, knots ? (wide ? 14 : 17) : 18, gWhite);
    }
    void climb(const Data& d) {
        const double x = kVsi, w = kW - kVsi, half = 78, vz = d.vel.z;
        const auto at = [&](double v) {  // more room near zero
            return kY - (v < 0 ? -1 : 1) * std::pow(clamp(std::fabs(v) / 16, 0, 1), 0.6) * half;
        };
        rect(x, kTop, w, kEnd - kTop, 0x0A0E13B0);
        rect(x, kTop, 1, kEnd - kTop, gLine);
        if (d.avoid) {  // collision course: out of the red, into the green
            const double g = at(8 * d.avoid), good = at(16 * d.avoid), bad = at(-16 * d.avoid);
            rect(x + 1, std::min(g, good), 6, std::fabs(good - g), gGreen);
            rect(x + 1, std::min(g, bad), 6, std::fabs(bad - g), gRed);
        }
        for (int v : {-16, -8, -4, -2, 0, 2, 4, 8, 16}) {
            rect(x + 1, at(v) - 0.6, v ? 5 : 9, 1.2, gWhite);
            if (v && v % 4 == 0 && std::fabs(at(v) - at(vz)) > 14)
                text(knots ? num("%.0f", std::abs(v) * 1.9685) : num("%.0f", std::abs(v)), x + 9, at(v), 10.5, gWhite,
                     0);
        }
        const double y = at(vz);
        const uint32_t c = braking(-vz, d.agl) > 4.5 ? gRed : gWhite;
        fill({{x + 1, y}, {x + 6, y - 7.5}, {x + 6, y + 7.5}}, c);
        plate(x + 5, y - 7.5, w - 5, 15, gBlack, c, 1);
        const double shown = std::fabs(knots ? vz * 1.9685 : vz);
        text(num(shown < 9.95 && !knots ? "%.1f" : "%.0f", shown), x + w - 2.5, y, 11, c,
             2);  // feet a minute: in hundreds
        plate(x, kEnd - 16, w, 16, gBlack, gLine, 1);
        text(knots ? "FPM" : "M/S", x + w / 2, kEnd - 8, 9.5, gGrey);
    }

    // ---- compass rose ----
    void rose(const Data& d, double heading, double ground) {
        const double x = kX, y = 324, r = 62;
        const auto pt = [&](double deg, double rad) {
            return P{x + rad * std::sin(deg * kDeg), y - rad * std::cos(deg * kDeg)};
        };
        rect(0, kEnd, kW, 1, gLine);
        for (int a = 0; a < 360; a += 10) {
            const bool big = a % 30 == 0;
            const P p = pt(a - heading, r), q = pt(a - heading, r - (big ? 9 : 5));
            line(p.x, p.y, q.x, q.y, gWhite, big ? 1.8 : 1.2);
            if (big) {
                const P t = pt(a - heading, r - 17);
                static const char* const names[] = {"N", "E", "S", "W"};
                text(a % 90 ? num("%.0f", a / 10) : names[a / 90], t.x, t.y, a % 90 ? 11 : 13.5, a ? gWhite : gGreen);
            }
        }
        fill({{x, y - r + 1}, {x - 6, y - r - 8}, {x + 6, y - r - 8}}, gWhite);
        plate(x - 24, kEnd + 4, 48, 21, gBlack, gWhite, 1.3);
        text(num("%03.0f\xC2\xB0", std::fmod(std::round(heading), 360)), x + 1, kEnd + 14.5, 16, gWhite);
        if (ground > 1.5) {  // track
            const P p = pt(std::atan2(d.vel.x, d.vel.y) / kDeg - heading, r);
            line(p.x - 5, p.y, p.x, p.y - 5, gGreen, 1.6);
            line(p.x, p.y - 5, p.x + 5, p.y, gGreen, 1.6);
            line(p.x + 5, p.y, p.x, p.y + 5, gGreen, 1.6);
            line(p.x, p.y + 5, p.x - 5, p.y, gGreen, 1.6);
        }
        const V3 to = d.wptAt - d.pos;
        const double dist = std::hypot(to.x, to.y), bearing = std::atan2(to.x, to.y) / kDeg;
        if (d.wpt) {  // needle to the waypoint
            const double b = bearing - heading;
            P p = pt(b, r - 12), q = pt(b, 21);
            line(p.x, p.y, q.x, q.y, gMagenta, 2.6);
            fill({pt(b, r - 1), pt(b - 8, r - 13), pt(b + 8, r - 13)}, gMagenta);
            p = pt(b, -21);
            q = pt(b, -(r - 6));
            line(p.x, p.y, q.x, q.y, gMagenta, 2.6);
        }
        ring(x, y - 3, 10, gWhite, 1.2, 20);
        line(x, y - 9, x, y + 14, gWhite, 2.6);
        line(x - 4, y + 13, x + 4, y + 13, gWhite, 1.6);
        line(x - 7, y - 10, x + 7, y + 4, gWhite, 1);
        line(x + 7, y - 10, x - 7, y + 4, gWhite, 1);  // you, from above
        // left: over the ground, wind. Right: radar altimeter, waypoint
        const auto field = [&](double left, double top, const char* name, const std::string& s, uint32_t c,
                               double size = 17) {
            text(name, left, top, 10.5, gGrey, 0);
            text(s, left, top + 17, size, c, 0);
        };
        field(10, 246, knots ? "GS  KT" : "GS  KM/H", num("%.0f", speed(ground)), gWhite, 20);
        if (windy_) {
            const double a = std::atan2(wind_.x, wind_.y) - heading * kDeg, wx = 23, wy = 325;
            text("WIND", 10, 300, 10.5, gGrey, 0);
            arrow(wx - 11 * std::sin(a), wy + 11 * std::cos(a), a, 22, 8, gWhite, 1.8);
            text(num("%03.0f\xC2\xB0", std::fmod(std::round(wrap360(std::atan2(-wind_.x, -wind_.y) / kDeg)), 360)), 42,
                 318, 13, gWhite, 0);
            text(num("%.0f", speed(std::hypot(wind_.x, wind_.y))), 42, 334, 13, gWhite,
                 0);  // where it comes from, as in a report
        } else {
            text("WIND", 10, 300, 10.5, gGrey, 0);
            text("CALM", 10, 317, 13, gWhite, 0);
        }
        const double ra = height(std::max(d.agl, 0.0));
        plate(262, 236, 98, 42, gBlack, d.agl < 10 ? gYellow : gLine, 1.3);
        text("RAD ALT", 269, 246, 10.5, gGrey, 0);
        text(!knots && ra < 9.95 ? num("%.1f", ra) : num("%.0f", ra), 353, 263, 22, d.agl < 10 ? gYellow : gGreen, 2);
        if (d.wpt) {
            text("WPT", 269, 300, 10.5, gGrey, 0);
            text(num("%03.0f\xC2\xB0", std::fmod(std::round(wrap360(bearing)), 360)), 353, 300, 13, gMagenta, 2);
            text(away(dist), 353, 318, 15, gMagenta, 2);
            if (ground > 5 && dist / ground < 3600) {
                char t[24];
                const int sec = int(dist / ground);
                std::snprintf(t, sizeof t, "ETE %d:%02d", sec / 60, sec % 60);
                text(t, 353, 336, 12, gMagenta, 2);
            }
        }
        if (d.sys.fuelMinutes >= 0 && d.sys.fuel >= 0) {
            const int m = int(std::min(d.sys.fuelMinutes, 599.0));
            char t[16];
            std::snprintf(t, sizeof t, "%d:%02d", m / 60, m % 60);
            text("ENDURANCE", 269, 362, 10.5, gGrey, 0);
            text(t, 353, 379, 15, d.sys.fuel < 0.08 ? gRed : d.sys.fuel < 0.20 ? gYellow : gWhite, 2);
        }
        text("RPM", 10, 362, 10.5, gGrey, 0);
        text(num("%.0f %%", d.rpm * 100), 10, 379, 15, rotor(d), 0);
    }
    uint32_t rotor(const Data& d) const {
        return !d.flying      ? d.rpm > 0.94 ? gGreen : gYellow
               : d.glide.on   ? d.glide.slow || d.glide.lower ? gRed : gGreen
               : d.rpm < 0.85 ? gRed
               : d.rpm < 0.94 ? gYellow
                              : gGreen;
    }

    // ---- top line: the autopilot's mode, and what to do next ----
    void modes(const Data& d) {
        rect(0, kTop - 1, kW, 1, gLine);
        rect(66, 5, 1, kTop - 11, gLine);
        text(d.hover ? "HOVER" : "MANUAL", 33, 11, 12, d.hover == 2 ? gGreen : d.hover ? gYellow : gGrey);
        if (d.hover) text(d.hover == 2 ? "HOLD" : "CAPTURE", 33, 25, 10.5, d.hover == 2 ? gGreen : gYellow);
        const std::string a = d.avoid ? d.avoid > 0 ? "CLIMB" : "DESCEND" : cue(d.result.empty() ? d.cue : d.result),
                          b = d.avoid ? "TRAFFIC " + cue(d.trafficText) : cue(d.result.empty() ? d.note : d.resultNote);
        if (a.empty()) return;
        const bool good = d.result.empty() ? d.cueGood : d.resultGood;
        text(a, 217, b.empty() ? 17 : 10.5, 15, d.avoid ? gRed : good ? gGreen : gYellow);
        if (!b.empty()) text(b, 217, 25.5, 11.5, gWhite);
    }

    // ---- terrain and traffic, nose up ----
    void terrain(const Data& d, const Radar& radar, double heading, double ground) {
        const double ox = cx, oy = cy, r = 82;
        cx = X(112);
        cy = Y(97);
        near_ = near_ ? ground < 16 && d.agl < 110 : ground < 12 && d.agl < 90;
        close_ = near_ && d.guided && std::hypot(d.wptAt.x - d.pos.x, d.wptAt.y - d.pos.y) < (close_ ? 20 : 16);
        const double range = close_  ? 20
                             : near_ ? 60
                                     : Radar::kRange,
                     k = 84 / range, h = heading * kDeg, ch = std::cos(h), sh = std::sin(h);
        const auto put = [&](V3 p, double& a, double& b) {
            const double e = p.x - d.pos.x, n = p.y - d.pos.y;
            a = (e * ch - n * sh) * k;
            b = -(e * sh + n * ch) * k;
        };
        image(Scope, 0, 0);
        if (d.sys.radarOut) {
            line(-58, -58, 58, 58, gRed, 2.5);
            line(-58, 58, 58, -58, gRed, 2.5);
            plate(-38, 34, 76, 18, gBlack, gYellow, 1);
            text("RADAR OUT", 0, 43, 12, gYellow);
        } else if (radar.works) {
            const auto good = [&](const Radar::Echo& e) {
                return e.hit && e.age < 1.5 && std::hypot(e.at.x - d.pos.x, e.at.y - d.pos.y) < range * 0.97;
            };
            for (int i = 0; i < Radar::kSlots; ++i) {
                const Radar::Echo &e = radar.slot[i], &n = radar.slot[(i + 1) % Radar::kSlots];
                if (!good(e)) continue;
                const V3 to{e.at.x - d.pos.x, e.at.y - d.pos.y, 0};
                const double dist = std::max(1.0, fl::len(to)), closing = fl::dot(V3{d.vel.x, d.vel.y, 0}, to) / dist;
                const uint32_t c =
                    fade(dist < 9 || (closing > 2 && closing * closing / (2 * std::max(dist - 6, 0.5)) > 5) ? gRed
                         : dist < 20 || (closing > 2 && closing * closing / (2 * dist) > 2.5)               ? gYellow
                                                                                                            : gGreen,
                         1.2 - e.age * 0.6);
                double a, b;
                put(e.at, a, b);
                if (good(n) && std::hypot(e.at.x - n.at.x, e.at.y - n.at.y) < 6 + dist * 0.2) {
                    double p, q;
                    put(n.at, p, q);
                    line(a, b, p, q, fade(c, 0.35), 7);
                    line(a, b, p, q, c, 2.6);
                } else
                    rect(a - 2, b - 2, 4, 4, c);
            }
        } else
            text("NO RADAR", 0, 55, 12, gGrey);
        if (d.glide.on) {  // how far the glide reaches
            const V3 mid = d.pos + d.glide.drift;
            double a, b, lx = 0, ly = 0;
            put(mid, a, b);
            bool was = false;
            for (int i = 0; i <= 48; ++i) {
                const double q = i * 7.5 * kDeg, px = a + d.glide.reach * k * std::sin(q),
                             py = b - d.glide.reach * k * std::cos(q);
                const bool in = std::hypot(px, py) < r;
                if (i && in && was && i % 4 != 3) line(lx, ly, px, py, gGreen, 1.6);
                lx = px;
                ly = py;
                was = in;
            }
        }
        if (ground > 0.25)
            arrow(0, 0, std::atan2(d.vel.x, d.vel.y) - h, near_ ? std::min(ground / 10, 1.0) * r : r * 0.8, 8, gWhite,
                  near_ ? 2.4 : 1.5);
        fill({{0, -8}, {6, 7}, {0, 3.5}}, gWhite);
        fill({{0, -8}, {0, 3.5}, {-6, 7}}, gWhite);
        for (const Data::Blip& t :
             d.traffic) {  // the symbols of a real traffic display: diamond, filled when near, yellow disc, red square
            const double away = std::hypot(t.pos.x - d.pos.x, t.pos.y - d.pos.y), dz = t.pos.z - d.pos.z;
            if (t.level < 2 && (away > (near_ ? 300 : 1500) || std::fabs(dz) > 300)) continue;
            double a, b;
            put(t.pos, a, b);
            const double l = std::hypot(a, b), rim = r - 4;
            const bool out = l > rim;
            if (out) {
                a *= rim / l;
                b *= rim / l;
            }
            const uint32_t c = t.level == 3 ? gRed : t.level == 2 ? gYellow : fade(gCyan, out ? 0.7 : 1);
            if (t.level == 3)
                rect(a - 5, b - 5, 10, 10, c);
            else if (t.level == 2)
                fill({{a - 5.5, b},
                      {a - 3.9, b - 3.9},
                      {a, b - 5.5},
                      {a + 3.9, b - 3.9},
                      {a + 5.5, b},
                      {a + 3.9, b + 3.9},
                      {a, b + 5.5},
                      {a - 3.9, b + 3.9}},
                     c);
            else if (t.level)
                fill({{a - 5.5, b}, {a, b - 5.5}, {a + 5.5, b}, {a, b + 5.5}}, c);
            else {
                line(a - 5, b, a, b - 5, c, 1.5);
                line(a, b - 5, a + 5, b, c, 1.5);
                line(a + 5, b, a, b + 5, c, 1.5);
                line(a, b + 5, a - 5, b, c, 1.5);
            }
            const int side = a > r * 0.45 ? 2 : 0;
            if (!out || t.level > 1)
                text(num("%+.0f", height(dz)) + (t.vz > 2.5    ? "\xE2\x86\x91"
                                                 : t.vz < -2.5 ? "\xE2\x86\x93"
                                                               : ""),
                     a + (side ? -9 : 9), b, 11.5, c, side);
        }
        if (d.wpt) {
            double a, b;
            put(d.wptAt, a, b);
            const double l = std::hypot(a, b);
            if (l > r - 4) {
                a *= (r - 4) / l;
                b *= (r - 4) / l;
            }
            if (near_ && d.guided && l < r - 4) {  // an H, 6 m across
                const double q = std::max(3 * k, 8.0);
                ring(a, b, q, gMagenta, 1.7, 20);
                line(a - q * 0.45, b - q * 0.5, a - q * 0.45, b + q * 0.5, gMagenta, 1.7);
                line(a + q * 0.45, b - q * 0.5, a + q * 0.45, b + q * 0.5, gMagenta, 1.7);
                line(a - q * 0.45, b, a + q * 0.45, b, gMagenta, 1.7);
            } else
                fill({{a, b - 7},
                      {a + 2.2, b - 2.2},
                      {a + 7, b},
                      {a + 2.2, b + 2.2},
                      {a, b + 7},
                      {a - 2.2, b + 2.2},
                      {a - 7, b},
                      {a - 2.2, b - 2.2}},
                     gMagenta);
        }
        {
            const double nx = -76 * sh, ny = -76 * ch;
            text("N", nx, ny, 12, gGreen);
        }
        text("TERR", -107, -90, 10.5, gGreen, 0);
        text("TFC", -107, -78, 10.5, gCyan, 0);
        text(away(range), 107, -90, 11.5, gWhite, 2);
        if (d.glide.on) {
            const V3 mid = d.pos + d.glide.drift;
            const bool there = !d.wpt || std::hypot(d.wptAt.x - mid.x, d.wptAt.y - mid.y) < d.glide.reach;
            text("REACH", -107, 74, 10.5, gGrey, 0);
            text(away(d.glide.reach), -107, 87, 12, there ? gGreen : gYellow, 0);
        } else if (near_) {
            text("DRIFT", -107, 74, 10.5, gGrey, 0);
            text(num("%.1f", knots ? ground * 1.943844 : ground), -107, 87, 13, ground < 1.5 ? gGreen : gWhite, 0);
        }
        cx = ox;
        cy = oy;
        rect(0, 191, kRightW - 2 * kFrame, 1, gLine);
    }

    // ---- engine ----
    void engine(const Data& d) {
        const sys::Status& e = d.sys;
        const double y = 233;
        const auto dial = [&](Img face, double x, const char* name, double v, double top, uint32_t c, bool known = true,
                              const char* unit = "%.0f %%", double times = 100) {
            image(face, x, y);
            text(name, x, y + 19, 9.5, gGrey);
            if (known) {
                const double a = (150 + 240 * clamp(v / top, 0, 1.03)) * kDeg, ca = std::cos(a), sa = std::sin(a);
                fill({{x + 25 * ca, y + 25 * sa}, {x + 2.4 * sa, y - 2.4 * ca}, {x - 2.4 * sa, y + 2.4 * ca}}, gWhite);
            }
            image(Hub, x, y);
            plate(x - 23, y + 28, 46, 17, gBlack, c == gGreen ? gLine : c, 1);
            text(known ? num(unit, v * times) : "--", x, y + 36.5, 13, known ? c : gGrey);
        };
        const bool ours = d.flying || d.standing;
        const double torque = d.flying ? d.torque : d.rpm * 0.18;
        dial(DialRotor, 38, "NR", d.rpm, 1.15, rotor(d));
        dial(DialTorque, 112, "TRQ", torque, 1.15, torque > 1.02 ? gRed : torque > 0.92 ? gYellow : gGreen, ours);
        dial(DialTemp, 186, "TOT", sys::celsius(e.temp), 1000,
             e.temp > 1     ? gRed
             : e.temp > 0.9 ? gYellow
                            : gGreen,
             e.temp >= 0, "%.0f °C", 1);
        // fuel lies on a strip with its colours, a pointer above; beside it the load
        const double fy = 300, x = 40, w = 96;
        text("FUEL", 6, fy + 1, 10.5, gGrey, 0);
        rect(x, fy + 3, w * 0.08, 5, gRed);
        rect(x + w * 0.08, fy + 3, w * 0.12, 5, gYellow);
        rect(x + w * 0.20, fy + 3, w * 0.80, 5, 0x1FA64EFF);
        for (int i = 0; i <= 4; ++i) rect(x + w * i / 4 - 0.6, fy + 1, 1.2, 7, gWhite);
        if (e.fuel >= 0) {
            const double p = x + w * clamp(e.fuel, 0, 1);
            fill({{p, fy + 3}, {p - 5, fy - 6}, {p + 5, fy - 6}}, gWhite);
        }
        const uint32_t fc = e.fuel < 0.08 ? gRed : e.fuel < 0.20 ? gYellow : gGreen;
        text(e.fuel < 0 ? "--" : num("%.0f %%", e.fuel * 100), 172, fy + 1, 13, e.fuel < 0 ? gGrey : fc, 2);
        text(d.flying ? num("%.1f", d.g) : "1.0", 206, fy + 1, 13, d.flying && d.g < 0.3 ? gYellow : gGreen, 2);
        text("G", 218, fy + 1, 10.5, gGrey, 2);
        if (e.refuelling) text("REFUELLING", x + w / 2, fy + 17, 10.5, gGreen);
        rect(0, 323, kRightW - 2 * kFrame, 1, gLine);
    }

    // ---- crew messages: red ones first, as in a real one one word each ----
    void messages(const Data& d, const std::vector<Problem>& wrong) {
        const auto word = [&](Alert a) -> std::string {
            switch (a) {
                case Alert::EngineFire:
                    return d.sys.fireLeft >= 0 ? num("ENG FIRE  %.0f s", std::ceil(d.sys.fireLeft)) : "ENG FIRE";
                case Alert::FuelOut: return "ENG FLAMEOUT";
                case Alert::EngineOut: return "ENG OUT";
                case Alert::MainRotor: return "ROTOR LOST";
                case Alert::TailRotor: return d.boom ? "TAIL ROTOR" : "TAIL LOST";
                case Alert::Gearbox: return "XMSN PRESS";
                case Alert::RotorDamage: return "ROTOR TRACK";
                case Alert::Hydraulics: return "HYD PRESS";
                case Alert::EngineHot: return "ENG OVERTEMP";
                case Alert::LowPower: return "ENG POWER";
                case Alert::FuelLeak: return "FUEL LEAK";
                case Alert::LowFuel: return "FUEL LOW";
                case Alert::Pedals: return "PEDALS JAM";
                case Alert::Ice: return "ICE DETECTED";
                default: return "";
            }
        };
        const size_t rows = 7;
        for (size_t i = 0; i < wrong.size() && i < rows; ++i) {
            const double y = 337 + 17 * double(i);
            const uint32_t c = wrong[i].stage > 2 ? gRed : gYellow;
            if (i == rows - 1 && wrong.size() > rows)
                text(num("+%.0f MORE", double(wrong.size() - rows + 1)), 6, y, 12.5, gWhite, 0);
            else {
                rect(6, y - 5, 3, 10, c);
                text(word(wrong[i].what), 13, y, 12.5, c, 0);
            }
        }
        if (d.sys.displays > 0 && wrong.size() < rows) {
            const double y = 337 + 17 * double(wrong.size());
            rect(6, y - 5, 3, 10, gYellow);
            text("DISPLAY FAIL", 13, y, 12.5, gYellow, 0);
        } else if (wrong.empty())
            text("NO MESSAGES", 6, 337, 11, gLine, 0);
    }
    void controls(const Data& d) {
        const double x = 168, y = 379, r = 29;
        text("CONTROLS", 178, 337, 10, gGrey);
        plate(x - r, y - r, r * 2, r * 2, gBlack, gLine, 1);
        rect(x - r, y - 0.5, r * 2, 1, gLine);
        rect(x - 0.5, y - r, 1, r * 2, gLine);
        const double a = x + clamp(d.roll, -1, 1) * (r - 5), b = y + clamp(d.pitch, -1, 1) * (r - 5);
        line(a - 5, b, a + 5, b, gGreen, 2);
        line(a, b - 5, a, b + 5, gGreen, 2);
        ring(a, b, 3.2, gGreen, 1.5, 10);
        const double f = clamp(d.collective, 0, 1), c = 208;
        plate(c - 4, y - r, 8, r * 2, gBlack, gLine, 1);
        for (int i = 1; i < 4; ++i) rect(c - 4, y - r + r * i / 2, 8, 1, gLine);
        const double p = y + r - 2 * r * f;
        fill({{c - 3, p}, {c + 6, p - 5}, {c + 6, p + 5}}, gGreen);
        plate(x - r, y + r + 8, r * 2, 8, gBlack, gLine, 1);
        rect(x - 0.5, y + r + 6, 1, 12, gLine);
        const double q = x - clamp(d.yaw, -1, 1) * (r - 4);
        fill({{q, y + r + 9}, {q - 5, y + r + 18}, {q + 5, y + r + 18}}, gGreen);
        text("CYC", x, y + r + 27, 9.5, gGrey);
        text("COL", c, y + r + 27, 9.5, gGrey);
    }

    // ---- the lit caption panel on top of the instrument board ----
    void annunciator(const Data& d, const Radar& radar) {
        static const char* const names[] = {
            nullptr,          "PULL UP",    "LOWER COLLECTIVE", "CLIMB, CLIMB", "DESCEND, DESCEND", "MAIN ROTOR LOST",
            "ENGINE FIRE",    "ENGINE OUT", "FUEL OUT",         "TAIL ROTOR",   "LOW ROTOR RPM",    "VORTEX RING",
            "OBSTACLE AHEAD", "SINK RATE",  "BANK ANGLE",       "LEFT PEDAL",   "OVERSPEED",        "TRAFFIC",
            "BIRD STRIKE",    "GEARBOX",    "ROTOR DAMAGE",     "HYDRAULICS",   "ENGINE HOT",       "LOW POWER",
            "FUEL LEAK",      "LOW FUEL",   "PEDALS STUCK",     "ICE"};
        static_assert(std::size(names) == kAlerts);
        const Alert a = d.warning ? *d.warning : alert(d, radar);
        if (!names[int(a)]) return;
        const std::string s = a == Alert::Traffic                ? "TRAFFIC " + cue(d.trafficText)
                              : a == Alert::TailRotor && !d.boom ? "TAIL LOST"
                                                                 : names[int(a)];
        const bool red = hud::red(a), lit = !red || std::fmod(d.time, 0.4) < 0.26;
        const double n = double(s.size()), size = n > 16 ? 17 : 22, w = std::max(150.0, 34 + n * size * 0.66), y = -281;
        const uint32_t c = red ? gRed : gYellow;
        plate(-w / 2 - 4, y - 25, w + 8, 50, 0x26282CFF, 0x0B0C0EFF, 1.5);
        plate(-w / 2, y - 21, w, 42, lit ? red ? 0x5A0808FF : 0x4A3A02FF : 0x0C0D0FFF, lit ? c : 0x3A3D42FF, 1.5);
        text(red ? "WARNING" : "CAUTION", 0, y - 12, 9.5, lit ? c : gLine);
        text(s, 0, y + 5.5, size, lit ? red ? 0xFFE3DEFF : 0xFFF0B0FF : gLine);
    }
};
}  // namespace hud
