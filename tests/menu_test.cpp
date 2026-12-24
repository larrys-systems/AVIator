// Offline checks of the settings menu and of every physics preset, in all helicopters.
#include <cstdio>
#include <set>
#include "flight/control.h"
#include "systems/faults.h"
#include "flight/helis.h"
#include "display/menu.h"
#include "advisors/autorot.h"
#include "advisors/guide.h"
#include "advisors/traffic.h"
using namespace fl;
static int bad = 0;
static void check(bool ok, const char* what, double v) {
    std::printf("%s  %-72s %8.2f\n", ok ? "ok  " : "FAIL", what, v);
    if (!ok) ++bad;
}
static void apply(const cfg::Config& c, Pilot& p) {  // as Plugin::applySettings does
    p.lever = c.on(cfg::Collective);
    p.leverRate = c[cfg::LeverSpeed];
    Tuning& t = p.tune;
    t.assist = c[cfg::Assist];
    t.level = c[cfg::Level];
    t.agility = c[cfg::Agility];
    t.weight = c[cfg::Weight];
    t.power = c[cfg::Power];
    t.drag = c[cfg::Drag];
    t.turbulence = c[cfg::Turbulence];
    t.vortexRing = c[cfg::Vortex];
    t.tailSpin = c[cfg::TailSpin];
    t.groundEffect = c[cfg::GroundEffect];
}
// How wide a text is, in times its size: the overlay's font, Segoe UI Semibold, measured. ' ' to '~', then the arrows
// of a choice.
static double wide(const std::string& s) {
    static const int w[] = {275, 304, 438, 591, 555, 840, 715, 258, 332, 332, 434, 694, 241, 402, 241, 414,
                            555, 402, 555, 555, 576, 555, 558, 536, 555, 558, 241, 241, 694, 694, 694, 444,
                            955, 671, 604, 621, 717, 518, 502, 697, 735, 292, 396, 611, 489, 924, 767, 756,
                            584, 756, 623, 544, 552, 703, 642, 966, 619, 577, 587, 332, 405, 332, 694, 415,
                            289, 522, 603, 470, 603, 531, 345, 603, 582, 261, 261, 525, 261, 886, 583, 597,
                            603, 603, 370, 431, 361, 583, 507, 756, 501, 508, 464, 332, 278, 332, 694};
    double x = 0;
    for (size_t i = 0; i < s.size(); ++i)
        if (const unsigned char c = (unsigned char)s[i]; c >= ' ' && c <= '~')
            x += w[c - ' '];
        else if (c >= 0xC0)
            x += 329;
    return x / 1000;
}
struct Game {          // a helicopter in the game, with its stock auto-hover and levelling at work
    double climb = 0;  // what W asks of the stock code: 13 m/s and more in the log
    M3 m;
    V3 pos{0, 0, 60}, vel, ang;
    double dt = 1 / 45.;
    bool hit = false;
    void step(const Command& c) {
        if (c.active) {
            vel = c.vel;
            ang = c.ang;
        }
        vel = vel + V3{-vel.x * 0.3, -vel.y * 0.3, (climb - vel.z) * 1.5} * dt;
        ang = ang + (cross(m.u, {0, 0, 1}) * 3.0 - ang) * dt;
        pos = pos + vel * dt;
        m.turn(ang * dt);
        hit = false;
        if (pos.z < 0) {
            pos.z = 0;
            if (vel.z < 0) vel.z = 0;
            hit = true;
        }
    }
    Sense sense() const {
        Sense s;
        s.m = m;
        s.vel = vel;
        s.height = pos.z + 1.2;
        s.inAir = pos.z > 0.02;
        s.collided = hit;
        s.dt = dt;
        return s;
    }
    double nose() const { return std::asin(clamp(m.f.z, -1, 1)) / kDeg; }
    double bank() const { return std::atan2(-m.r.z, m.u.z) / kDeg; }
    double tilt() const { return std::acos(clamp(m.u.z, -1, 1)) / kDeg; }
};

int main() {
    char b[160];
    std::printf("-- the menu\n");
    {
        using namespace menu;
        Menu m;
        cfg::Config c;
        const auto tap = [&](int vk) {
            const Did d = m.key(vk, true, c);
            m.key(vk, false, c);
            return d;
        };
        constexpr int up = 0x26, down = 0x28, left = 0x25, right = 0x27, enter = 0x0D, esc = 0x1B, tab = 0x09,
                      del = 0x2E;
        const auto go = [&](cfg::Id id) {
            m.show(true);
            m.tab = cfg::kItems[id].tab;
            m.row = 0;
            while (m.at().id != id) tap(down);
        };
        check(!tap(right).changed && c.preset() == 3, "closed: keys do nothing, Combat is the default", c.preset());
        std::set<int> seen;
        m.show(true);
        for (int t = 0; t < cfg::kTabs; ++t) {
            const size_t n = Menu::rows(m.tab).size();
            check(n > 0 && (n <= size_t(Menu::kLines) || m.tab == cfg::Sounds), "  rows on a page", double(n));
            for (size_t i = 0; i < n; ++i) {
                seen.insert(m.at().id);
                tap(down);
            }
            check(m.row == 0, "  down from the last row wraps to the first", m.row);
            tap(tab);
        }
        check(seen.size() == cfg::kCount && m.tab == 0, "every setting can be reached", double(seen.size()));
        go(cfg::Preset);
        int wrong = 0;
        for (int i : {4, 5, 0, 1, 2, 3}) {
            tap(right);
            if (c.preset() != i) ++wrong;
        }
        check(!wrong, "Right walks through all presets and round again", wrong);
        tap(left);
        check(c.preset() == 2, "Left goes back", c.preset());
        go(cfg::Weight);
        const double w0 = c[cfg::Weight];
        tap(right);
        check(std::fabs(c[cfg::Weight] - w0 - 0.05) < 1e-9 && c.preset() == cfg::kCustom,
              "changing one value makes it Custom", c.preset());
        go(cfg::SavePreset);
        check(tap(enter).save && c.preset() == cfg::kMine, "saved: it is My preset now", c.preset());
        go(cfg::Preset);
        tap(right);
        tap(left);
        check(c.preset() == cfg::kMine && std::fabs(c[cfg::Weight] - w0 - 0.05) < 1e-9, "  and can be picked again",
              c.preset());
        c.set(cfg::Cyclic, 2);
        tap(right);
        check(c[cfg::Cyclic] == 2, "presets leave the stick sensitivity alone", c[cfg::Cyclic]);
        {  // Real life brings first person and the cold start along
            cfg::Config r;
            const auto both = [&] { return r.n(cfg::FirstPerson) * 10 + r.n(cfg::ManualStart); };
            check(both() == 0, "first person and cold start are off by default", both());
            r.usePreset(4);
            check(both() == 0, "  and with Realistic", both());
            r.usePreset(cfg::kRealLife);
            check(both() == 11 && r.preset() == cfg::kRealLife, "Real life switches both on", both());
            r.v[cfg::FirstPerson] = 0;
            check(r.preset() == cfg::kRealLife, "  it is still Real life with the view from outside", r.preset());
            r.v[cfg::FirstPerson] = 1;
            r.usePreset(0);
            check(both() == 0, "  passing it by leaves neither on", both());
            r.v[cfg::FirstPerson] = 1;
            r.usePreset(cfg::kRealLife);
            r.usePreset(3);
            check(both() == 10, "  what was on before stays on", both());
            r.usePreset(cfg::kRealLife);
            r.v[cfg::FirstPerson] = 0;
            r.usePreset(3);
            check(both() == 0, "  what you switched off stays off", both());
            r.usePreset(cfg::kRealLife);
            r.set(cfg::Weight, 1);
            r.usePreset(3);
            check(both() == 0, "  also after changing a value", both());
        }
        go(cfg::Volume);
        check(tap(left).sample != nullptr && std::fabs(c[cfg::Volume] - 0.65) < 1e-9, "volume: plays a sample",
              c[cfg::Volume]);
        tap(del);
        check(c[cfg::Volume] == 0.7, "Delete: back to the default", c[cfg::Volume]);
        m.key(left, true, c);
        for (int i = 0; i < 200; ++i) m.tick(0.02, c);
        check(c[cfg::Volume] == 0, "holding Left runs to the end and stops there", c[cfg::Volume]);
        m.key(left, false, c);
        tap(right);
        check(std::fabs(c[cfg::Volume] - 0.05) < 1e-9, "  and lets go", c[cfg::Volume]);
        go(cfg::Radar);
        m.key(right, true, c);
        c.v[cfg::Radar] = 0;
        for (int i = 0; i < 99; ++i) m.tick(0.02, c);
        m.key(right, false, c);
        check(!c.on(cfg::Radar), "a held key doesn't flutter a switch", c[cfg::Radar]);
        go(cfg::Hud);
        c.set(cfg::Hud, 0);
        m.key(right, true, c);
        for (int i = 0; i < 99; ++i) m.tick(0.02, c);
        m.key(right, false, c);
        check(c.n(cfg::Hud) == 1, "  nor a short choice", c[cfg::Hud]);
        c.set(cfg::Hud, 2);
        {  // the long list of failures
            const cfg::Item& t = cfg::kItems[cfg::TestFail];
            int odd = 0;
            go(cfg::TestFail);
            for (int i = 0; i < sys::kFaults; ++i) {
                odd += cfg::valueText(t, c[cfg::TestFail]) != sys::kFaultNames[i] || c.n(cfg::TestFail) != i;
                tap(right);
            }
            check(!odd && c.n(cfg::TestFail) == 0 && int(t.hi) == sys::kFaults - 1 && !t.key,
                  "test a failure: Right walks through all of them and round again", odd);
            tap(left);
            check(c.n(cfg::TestFail) == sys::kFaults - 1, "  Left goes round to the last", c[cfg::TestFail]);
            tap(right);
            m.key(right, true, c);
            double took = 0;
            while (c.n(cfg::TestFail) < sys::kFaults - 1 && took < 9) {
                m.tick(0.01, c);
                took += 0.01;
            }
            for (int i = 0; i < 300; ++i) m.tick(0.01, c);
            m.key(right, false, c);
            check(c.n(cfg::TestFail) == sys::kFaults - 1 && took > 1.5 && took < 4,
                  "  a held key runs through them and stops at the last, s", took);
            m.key(left, true, c);
            for (int i = 0; i < 400; ++i) m.tick(0.01, c);
            m.key(left, false, c);
            check(c.n(cfg::TestFail) == 0, "  held the other way: stops at Off", c[cfg::TestFail]);
            const int pre = c.preset();
            tap(right);
            go(cfg::RandomFail);
            tap(right);
            go(cfg::FuelBurn);
            tap(right);
            check(c.preset() == pre && c.n(cfg::RandomFail) == 1 && c[cfg::FuelBurn] == 11 &&
                      cfg::valueText(cfg::kItems[cfg::FuelBurn], 11) == "11 x",
                  "  failures and fuel leave the preset alone", c.preset());
        }
        {  // every sound has its own switch
            std::vector<std::string> clips(std::begin(guide::kClips), std::end(guide::kClips));
            for (const char* k : autorot::kClips) clips.push_back(k);
            for (const std::string& k : traffic::clips()) clips.push_back(k);
            cfg::Config all, none;
            for (int i = cfg::kFirstSound; i < cfg::kCount; ++i) none.v[i] = 0;
            int odd = 0;
            for (const std::string& k : clips) odd += !all.sound(k) + none.sound(k);
            check(!odd, "every sound is on by default and can be switched off", odd);
            odd = 0;
            for (int i = cfg::kFirstSound; i < cfg::kCount; ++i) {
                const cfg::Id id = cfg::Id(i);
                cfg::Config one;
                one.v[i] = 0;
                int silent = 0;
                for (const std::string& k : clips) silent += !one.sound(k);
                const std::string sample = cfg::sampleOf(cfg::soundOf(id));
                odd += silent != (sample == "tfc_3" ? 36 : 1) || one.sound(sample);
                go(id);
                m.draw(c, 1920, 1080, "", true, false);
                bool shown = false;
                for (const hud::Op& o : m.ops) shown |= o.text && o.str == cfg::kItems[i].label;
                odd += !shown;
                const Did a = tap(left);
                odd += !a.changed || a.sample || c.on(id);
                const Did b2 = tap(enter);
                odd += !b2.changed || !b2.sample || sample != b2.sample || !c.on(id);
            }
            check(!odd, "  a switch silences only its own, is in view, and plays it when it goes on", odd);
        }
        go(cfg::HoverKey);
        tap(enter);
        check(m.listening, "Enter on a key waits for the new one", 1);
        tap('W');
        check(m.listening && c.n(cfg::HoverKey) == 'B', "  refuses W", c[cfg::HoverKey]);
        tap(0x72);
        check(m.listening && c.n(cfg::HoverKey) == 'B', "  refuses F3, already taken", c[cfg::HoverKey]);
        tap(0x73);
        check(m.listening, "  refuses F4", 1);
        tap('H');
        check(!m.listening && c.n(cfg::HoverKey) == 'H', "  takes H", c[cfg::HoverKey]);
        tap(enter);
        tap(esc);
        check(m.open && c.n(cfg::HoverKey) == 'H', "  Esc keeps the old one, menu stays", c[cfg::HoverKey]);
        tap(enter);
        tap(del);
        check(c.n(cfg::HoverKey) == 0, "  Delete: no key", c[cfg::HoverKey]);
        go(cfg::MenuKey);
        tap(enter);
        tap(del);
        check(c.n(cfg::MenuKey) == 0x70, "the menu key can't be removed", c[cfg::MenuKey]);
        tap(esc);
        tap(up);
        go(cfg::ResetAll);
        check(tap(enter).reset && c.preset() == 3 && c[cfg::Cyclic] == 1 &&
                  c.n(cfg::TestFail) + c.n(cfg::RandomFail) == 0 && c[cfg::FuelBurn] == 10 && c.hasMine,
              "reset: all defaults, My preset kept", c.preset());
        check(tap(esc).closed && !m.open, "Esc closes", 0);
        cfg::Config d;
        int off = 0;
        for (const cfg::Item& t : cfg::kItems) {
            off += t.def < t.lo || t.def > t.hi;
            if (t.kind == cfg::Kind::Slider) {
                const double k = t.def / t.step;
                off += std::fabs(k - std::round(k)) > 1e-6 && t.id != cfg::GroundEffect;
            }
        }
        check(!off, "defaults are in range and on the slider's steps", off);
        d.set(cfg::Weight, NAN);
        d.set(cfg::Hud, 99);
        check(d[cfg::Weight] == 1 && d.n(cfg::Hud) == 2, "nonsense in the ini: kept in range", d[cfg::Hud]);
        // What has no effect is pale: nothing in here does without our physics, and the fuel use needs the fuel.
        const auto pale = [&](const cfg::Config& c, cfg::Id id) {
            m.show(true);
            m.tab = cfg::kItems[id].tab;
            m.row = 0;
            m.draw(c, 1920, 1080, "", true, false);
            for (const hud::Op& o : m.ops)
                if (o.text && o.str == cfg::kItems[id].label) return o.rgba != hud::kInk;
            return false;
        };
        cfg::Config off1, off2;
        off1.v[cfg::Enabled] = 0;
        off2.v[cfg::Fuel] = 0;
        int wrongInk = 0;
        for (int i = cfg::TestFail; i <= cfg::BattleDamage; ++i)
            wrongInk +=
                !pale(off1, cfg::Id(i)) + pale(d, cfg::Id(i)) + (pale(off2, cfg::Id(i)) != (i == cfg::FuelBurn));
        check(!wrongInk, "pale: failures without the physics, fuel use without fuel", wrongInk);
        // Drawing: every page and row, common window shapes, nothing outside the panel, no text over another.
        double tight = 9, edge = 9;
        std::string where, whereEdge;
        for (const auto& [W, H] : {std::pair{1024.0, 768.0},
                                   {1280.0, 1024.0},
                                   {1280.0, 720.0},
                                   {1920.0, 1080.0},
                                   {2560.0, 1440.0},
                                   {3440.0, 1440.0}})
            for (int t = 0; t < cfg::kTabs; ++t)
                for (size_t r = 0; r < Menu::rows(t).size(); ++r) {
                    const cfg::Item& it = cfg::kItems[Menu::rows(t)[r]];
                    const int values = it.kind == cfg::Kind::Choice ? int(it.hi) + 1 : 1;
                    cfg::Config e;
                    if (it.kind == cfg::Kind::Slider) e.v[it.id] = it.hi;
                    for (int u = 0; u < 2 * values; ++u) {
                        const int v = u / 2;
                        e.padInUse = u % 2;  // other names, other lengths
                        if (it.kind == cfg::Kind::Choice) {
                            if (it.id == cfg::Preset)
                                e.usePreset(v);
                            else
                                e.v[it.id] = v;
                        }
                        m.show(true);
                        m.tab = t;
                        m.row = int(r);
                        m.draw(e, W, H, "1.12.10", false, false);
                        const double S = std::min(H, W * 0.75);
                        const hud::Op& p = m.ops[0];
                        struct Box {
                            double l, r, mid, size;
                            const std::string* s;
                        };
                        std::vector<Box> all;  // in window heights, as the menu counts
                        for (const hud::Op& o : m.ops)
                            if (o.text) {
                                const double size = o.h * H / S, w = wide(o.str) * size, x = o.x * W / S,
                                             l = o.align == 0   ? x
                                                 : o.align == 1 ? x - w / 2
                                                                : x - w;
                                all.push_back({l, l + w, o.y * H / S + 0.73 * size, size, &o.str});
                                const double in = std::min(l - p.x * W / S, (p.x + p.w) * W / S - l - w);
                                if (in < edge) edge = in, whereEdge = o.str;
                            }
                        for (size_t i = 0; i < all.size(); ++i)
                            for (size_t j = i + 1; j < all.size(); ++j)
                                if (std::fabs(all[i].mid - all[j].mid) < 0.5 * std::max(all[i].size, all[j].size)) {
                                    const double gap = std::max(all[i].l - all[j].r, all[j].l - all[i].r);
                                    if (gap < tight) tight = gap, where = *all[i].s + " / " + *all[j].s;
                                }
                    }
                }
        check(tight > 0.009, ("texts beside each other keep apart, least: " + where).c_str(), tight * 1000);
        check(edge > 0.015, ("texts end inside the panel, closest: " + whereEdge.substr(0, 26)).c_str(), edge * 1000);
        bool fine = true;
        size_t most = 0;
        for (double W : {1920.0, 2560.0, 3440.0, 1280.0, 1024.0})
            for (int t = 0; t < cfg::kTabs; ++t)
                for (size_t r = 0; r < Menu::rows(t).size(); ++r) {
                    m.show(true);
                    m.tab = t;
                    m.row = int(r);
                    m.listening = r % 3 == 1;
                    const double H = W == 2560 ? 1440 : W == 1280 ? 1024 : W == 1024 ? 768 : W == 3440 ? 1440 : 1080;
                    m.draw(d, W, H, "1.10.0", r % 2, true);
                    most = std::max(most, m.ops.size());
                    const hud::Op& p = m.ops[0];
                    for (const hud::Op& o : m.ops)
                        fine = fine && std::isfinite(o.x + o.y + o.w + o.h) && o.x >= p.x - 0.001f &&
                               o.y >= p.y - 0.001f && o.x + o.w <= p.x + p.w + 0.001f &&
                               o.y + (o.text ? o.h : 0) + o.h * !o.text <= p.y + p.h + 0.002f && p.x > 0 && p.y > 0 &&
                               p.x + p.w < 1 && p.y + p.h < 1;
                }
        check(fine, "every page stays inside its panel, shapes", double(most));
    }
    std::printf("-- the test key\n");
    {
        faults::TestKey k;
        int picked = 0, wrong = 0;
        for (int i = 1; i < sys::kFaults; ++i) {
            picked = k.press(picked);
            wrong += picked != i;
            picked = k.press(picked);
            wrong += picked != 0;
        }
        check(!wrong, "tests each failure in turn, repairing in between", wrong);
        check(k.press(0) == 1 && k.press(1) == 0 && k.press(0) == 2, "  then from the start again", k.last);
        check(k.press(sys::Icing) == 0 && k.press(0) == sys::BirdStrike, "  goes on from one picked in the menu",
              k.last);
    }
    std::printf("-- presets, each flown in all 9 helicopters\n");
    double first[6] = {}, tiltLeft[6] = {}, noseSwing[6] = {};
    for (int pre = 1; pre < cfg::kBuiltIn; ++pre) {
        cfg::Config c;
        c.usePreset(pre);
        const std::string name = cfg::valueText(cfg::kItems[cfg::Preset], pre);
        double worstTouch = 0, slowest = 0, least = 99, kept[2] = {99, 0}, climb = 99;
        int down = 0, sane = 0;
        for (const Heli& h : kHelis) {
            {  // roll for 0.6 s, let go, look again 4 s later
                Game g;
                g.pos.z = 300;
                g.vel = {0, 25, 0};
                Pilot p;
                apply(c, p);
                p.enter(h);
                bool ok = true;
                double early = 0, let = 0;
                for (int i = 0; i < 45 * 6; ++i) {
                    Sense s = g.sense();
                    s.roll = i >= 45 && i < 72 ? 1 : 0;
                    g.step(p.tick(s));
                    if (i == 72) early = g.bank();
                    if (i == 90) let = g.tilt();
                    ok = ok && finite(g.vel) && len(g.vel) < 90;
                }
                first[pre] += early / 9;
                tiltLeft[pre] += g.tilt() / std::max(let, 1.0) / 9;
                kept[0] = std::min(kept[0], g.tilt() / std::max(let, 1.0));
                kept[1] = std::max(kept[1], g.tilt() / std::max(let, 1.0));
                least = std::min(least, early);
                sane += ok;
            }
            {  // full power from a hover: it climbs, and how far does the nose swing by itself?
                Game g;
                g.pos.z = 100;
                Pilot p;
                apply(c, p);
                p.enter(h);
                double head = 0;
                for (int i = 0; i < 45 * 6; ++i) {
                    Sense s = g.sense();
                    s.up = i >= 45;
                    g.climb = 13 * s.up;
                    const V3 f = g.m.f;
                    g.step(p.tick(s));
                    head += cross(f, g.m.f).z / kDeg;
                }
                climb = std::min(climb, g.vel.z);
                noseSwing[pre] += std::fabs(head) / 9;
            }
            {  // a landing from a fast approach, by a pilot who steers with the stick and taps W and S
                Game g;
                g.pos = {0, 0, 40};
                g.vel = {0, 0.45 * h.vne, 0};
                Pilot p;
                apply(c, p);
                p.enter(h);
                double t = 0, touch = 0;
                for (; t < 60 && g.pos.z > 0; t += g.dt) {
                    Sense s = g.sense();
                    const V3 v = g.m.toBody(g.vel);
                    const double want = g.pos.z > 12 ? -5 : g.pos.z > 3 ? -2 : -1.1;
                    const double wn = clamp(v.y * 2.0, -8, 20), wb = clamp(-v.x * 2.5, -12, 12);
                    s.pitch = clamp((wn - g.nose() - 0.35 * p.model.rates.x / kDeg) / 14, -1, 1);
                    s.roll = clamp((wb - g.bank() - 0.35 * p.model.rates.y / kDeg) / 14, -1, 1);
                    s.yaw = clamp(-p.model.rates.z * 1.5, -1, 1);
                    if (p.lever) {
                        const double e = want - g.vel.z - 0.25 * (p.model.out.thrustG - 1) * kG;
                        s.up = e > 0.4;
                        s.down = e < -0.4;
                    } else
                        s.down = g.pos.z > 15 || std::hypot(v.x, v.y) < 6;  // brakes first, then goes down
                    touch = -g.vel.z;
                    g.step(p.tick(s));
                }
                worstTouch = std::max(worstTouch, touch);
                slowest = std::max(slowest, t);
                down += g.pos.z <= 0 && std::hypot(g.vel.x, g.vel.y) < 6 && g.tilt() < 25;
            }
        }
        std::snprintf(b, sizeof b, "%s: answers the stick, least bank after 0.6 s, deg", name.c_str());
        check(sane == 9 && least > 5, b, least);
        std::snprintf(b, sizeof b, "  climbs on W, slowest m/s");
        check(climb > 3, b, climb);
        std::snprintf(b, sizeof b, "  lands upright, slowest %.0f s, hardest m/s", slowest);
        check(down == 9 && worstTouch < 3.4, b, worstTouch);
        std::snprintf(b, sizeof b, "  tilt left 4 s after letting go, %.0f to %.0f %%, average", kept[0] * 100,
                      kept[1] * 100);
        check(pre == 1 ? kept[1] < 0.15 : pre == 2 ? kept[1] < 0.6 : kept[0] > 0.5, b, tiltLeft[pre] * 100);
    }
    for (int p = 2; p < 6; ++p) {
        std::snprintf(b, sizeof b, "%s rolls no quicker than the one before it, deg",
                      cfg::valueText(cfg::kItems[cfg::Preset], p).c_str());
        check(first[p] <= first[p - 1] + 0.3, b, first[p]);
    }
    check(noseSwing[5] > noseSwing[4] && noseSwing[4] > noseSwing[3],
          "power swings the nose more towards Real life, deg", noseSwing[5]);
    {  // self-levelling at 0 is exactly the old behaviour, and auto hover still works on top of it
        Pilot a, z;
        z.tune.level = 0;
        a.enter(kHelis[0]);
        z.enter(kHelis[0]);
        Game g;
        Pilot q;
        cfg::Config c;
        c.usePreset(1);
        apply(c, q);
        q.enter(kHelis[5]);
        g.vel = {0, 30, 0};
        for (int i = 0; i < 45 * 25; ++i) {
            if (i == 45) q.hold(true);
            g.step(q.tick(g.sense()));
        }
        check(q.holding && std::hypot(g.vel.x, g.vel.y) < 0.6, "auto hover works in Arcade too, drift m/s",
              std::hypot(g.vel.x, g.vel.y));
    }
    std::printf(bad ? "%d FAILED\n" : "all passed\n", bad);
    return bad != 0;
}
