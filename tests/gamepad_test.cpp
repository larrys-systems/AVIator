// Offline checks of the gamepad: sticks and triggers, which device is in use, and LB + RB with a button.
#include <cstdio>
#include <initializer_list>
#include <string>
#include "advisors/autorot.h"
#include "display/menu.h"
#include "flight/gamepad.h"
#include "settings/settings.h"

static int bad = 0;
static void check(bool ok, const char* what, double v) {
    std::printf("%s  %-72s %8.3f\n", ok ? "ok  " : "FAIL", what, v);
    if (!ok) ++bad;
}
static pad::State stick(double x, double y) {
    pad::State s;
    s.lx = int16_t(x * 32767);
    s.ly = int16_t(y * 32767);
    return s;
}

int main() {
    using namespace pad;
    std::printf("-- sticks and triggers\n");
    Axes a = axes(stick(0, 1), 0.08, 0);
    check(a.pitch == -1 && a.roll == 0, "stick forward: nose down, all of it", a.pitch);
    a = axes(stick(1, 0), 0.08, 0);
    check(a.roll == 1, "stick right: roll right", a.roll);
    State low;
    low.lx = low.ly = -32768;
    a = axes(low, 0, 0);
    check(std::hypot(a.pitch, a.roll) < 1.0001 && a.pitch > 0 && a.roll < 0, "the very end of the scale", a.pitch);
    a = axes(stick(0.1, -0.1), 0.08, 0);
    check(a.pitch == 0 && a.roll == 0, "a worn stick that rests 14 % off does nothing", a.pitch);
    a = axes(stick(0.1, 0.9), 0.08, 0);
    check(a.roll > 0.05, "pushed forward, a little to the side still counts", a.roll);
    double last = 0, step = 0;
    for (int i = 0; i <= 1000; ++i) {
        const double r = axes(stick(i / 1000.0, 0), 0.08, 0.5).roll;
        if (r < last) step = 9;
        step = std::max(step, r - last);
        last = r;
    }
    check(step < 0.005, "no jump anywhere on the way out", step);
    check(axes(stick(0.4, 0), 0.08, 1).roll < 0.3 * axes(stick(0.4, 0), 0.08, 0).roll, "the curve: finer in the middle",
          axes(stick(0.4, 0), 0.08, 1).roll);
    check(axes(stick(1, 0), 0.08, 1).roll == 1, "  and full stick stays full", 1);
    State t;
    t.rt = 128;
    a = axes(t, 0.08, 0);
    check(a.up > 0.45 && a.up < 0.55 && a.down == 0, "right trigger half way: half the climb", a.up);
    t = {};
    t.lt = 255;
    check(axes(t, 0.08, 0).down == 1, "left trigger: down", 1);
    t.lt = 8;
    check(axes(t, 0.08, 0).down == 0, "a trigger that doesn't quite come back does nothing", 0);
    t = {};
    t.buttons = LB;
    check(axes(t, 0, 0).yaw == 1, "LB: nose left", 1);
    t.buttons = RB;
    check(axes(t, 0, 0).yaw == -1, "RB: nose right", -1);
    t.buttons = kBoth;
    check(axes(t, 0, 0).yaw == 0, "both: no pedal", 0);

    State r;
    r.rx = 32767;
    check(axes(r, 0.08, 0).yaw == 0, "right stick: only the camera, normally", 0);
    check(axes(r, 0.08, 0, true).yaw == -1, "  as pedals: right turns the nose right", -1);
    r.rx = -16384;
    a = axes(r, 0.08, 0, true);
    check(a.yaw > 0.3 && a.yaw < 0.6, "  half way left: some left pedal", a.yaw);
    r.rx = 3000;
    r.buttons = LB;
    check(axes(r, 0.08, 0, true).yaw == 0, "  then LB is no pedal, and a resting stick isn't either", 0);

    std::printf("-- gamepad or keyboard\n");
    InUse u;
    u.tick(stick(0.3, 0));
    u.tick(stick(0.3, 0));
    check(!u.pad, "a stick that rests off its middle isn't used", u.pad);
    u.tick(stick(0.6, 0));
    check(u.pad, "one that moves is", u.pad);
    u.key();
    for (int i = 0; i < 100; ++i) u.tick(stick(0.6 + 0.02 * (i % 2), 0));
    check(!u.pad, "a key takes over, a trembling stick doesn't take it back", u.pad);
    u.tick(stick(0, 0));
    check(u.pad, "moving it does", u.pad);
    u.lost();
    check(!u.pad, "unplugged: the keyboard", u.pad);

    std::printf("-- LB + RB and a button\n");
    Combo c;
    check(!c.tick(A, true) && !c.hides(), "A alone is the game's", 0);
    check(!c.tick(A | LB | RB, true), "A held before LB and RB doesn't count", 0);
    c.tick(LB | RB, true);
    check(c.tick(A | LB | RB, true) == A && c.hides(), "LB + RB, then A", A);
    check(c.tick(A | LB | RB, true) == 0, "  once, not every frame", 0);
    c.tick(A, true);
    check(c.hides() && c.isDown(A), "  A let go last: the game doesn't see it", 1);
    c.tick(0, true);
    check(!c.hides(), "  then the game has its buttons back", 0);
    check(!c.tick(LB | RB, false) && !c.tick(LB | RB | A, false) && !c.hides(), "on foot: nothing", 0);

    std::printf("-- the settings\n");
    cfg::Config f;
    check(cfg::padJob(f, A) == cfg::PadHover && cfg::padJob(f, Down) == cfg::PadMenu, "A hovers, down opens the menu",
          0);
    check(cfg::padJob(f, 0) == cfg::kCount && cfg::padJob(f, Left) == cfg::kCount, "a free button does nothing", 0);
    for (cfg::Id x : cfg::kPadJobs)
        for (cfg::Id y : cfg::kPadJobs)
            if (x != y && f.n(x)) check(f.n(x) != f.n(y), "no button has two functions", f[x]);
    check(cfg::startPrompt(f) == "Page Up", "the prompt names the key", 0);
    f.padInUse = true;
    check(cfg::startPrompt(f) == "LB+RB+Up", "  or the buttons, if you fly with the pad", 0);
    check(cfg::isFunctionKey(f, 0x23) && !cfg::isFunctionKey(f, 'W') && !cfg::isFunctionKey(f, 0),
          "End is AVIator's key and leaves the pad in charge, W isn't", 0);
    check(cfg::padJob(f, B) == cfg::PadView, "B switches to first person", 0);
    f.set(cfg::PadTest, 2);
    check(cfg::padJob(f, B) == cfg::PadTest, "  unless you had given it to something else before", 0);
    f.set(cfg::PadTest, 0);
    f.set(cfg::PadView, 0);
    menu::Menu m;
    m.show(true);
    for (int i = 0; i < cfg::Gamepad; ++i) m.key(0xC7, true, f);
    check(m.tab == cfg::Gamepad, "RB turns the pages of the menu", m.tab);
    while (m.at().id != cfg::PadTest) m.key(0xCC, true, f);
    m.key(0xCE, true, f);
    check(cfg::padButton(f, cfg::PadTest) == B, "a choice skips buttons that are in use", f[cfg::PadTest]);
    m.key(0xCE, true, f);
    check(f.n(cfg::PadTest) == 0, "  and there is always None", f[cfg::PadTest]);
    m.key(0xCD, true, f);
    check(cfg::padButton(f, cfg::PadTest) == B, "  backwards, too", f[cfg::PadTest]);
    m.key(0xC4, true, f);
    check(!m.open, "B closes it", 0);
    std::printf("-- texts name what you fly with\n");
    const auto word = [](const std::string& t, const std::string& w) {  // on its own, not inside another
        const auto letter = [](char ch) { return (ch >= 'a' && ch <= 'z') || (ch >= 'A' && ch <= 'Z'); };
        for (size_t at = t.find(w); at != std::string::npos; at = t.find(w, at + 1))
            if ((!at || !letter(t[at - 1])) && (at + w.size() >= t.size() || !letter(t[at + w.size()]))) return true;
        return false;
    };
    f = {};
    for (int device = 0; device < 2; ++device) {
        f.padInUse = device;
        std::string wrong;
        const auto look = [&](const std::string& t) {
            for (const char* w : device ? std::initializer_list<const char*>{"W", "S", "Q", "Esc", "Delete", "Enter"}
                                        : std::initializer_list<const char*>{"RT", "LT"})
                if (word(t, w)) wrong = t;
            if (t.find('{') != std::string::npos) wrong = t;
        };
        m.show(true);
        for (m.tab = 0; m.tab < cfg::kTabs; ++m.tab)
            for (m.row = 0; m.row < int(menu::Menu::rows(m.tab).size()); ++m.row)
                for (int preset = 0; preset < cfg::kBuiltIn; ++preset)
                    for (const bool listens : {false, true}) {
                        f.usePreset(preset);
                        m.listening = listens && m.at().kind == cfg::Kind::Key;
                        m.draw(f, 1920, 1080, "0", true, false);
                        for (const hud::Op& o : m.ops) look(o.str);
                    }
        autorot::Coach coach;
        for (int cue = 0; cue <= int(autorot::Cue::Pull); ++cue) {
            coach.cue = autorot::Cue(cue);
            look(cfg::named(coach.text(), f));
            look(cfg::named(coach.note(true), f));
            look(cfg::named(coach.note(false), f));
        }
        check(wrong.empty(), (std::string(device ? "gamepad: " : "keyboard: ") + "no wrong name " + wrong).c_str(), 0);
        coach.cue = autorot::Cue::Pull;
        check(cfg::named(coach.text(), f) == (device ? "PULL: HOLD RT" : "PULL: HOLD W"), "  the last pull", 0);
        check(cfg::prompt(f, cfg::MenuKey, cfg::PadMenu) == (device ? "LB+RB+Down" : "F1"), "  opens the menu", 0);
        check(cfg::named("{pedals}", f) == (device ? "LB and RB" : "Q and E"), "  the pedals", 0);
    }
    m.tab = cfg::Keys;
    m.row = 1;
    f = {};
    m.listening = true;
    m.key(0xC5, true, f);
    check(!m.listening && f.n(cfg::ToggleKey) == 0, "X takes a key away, as Delete does", f[cfg::ToggleKey]);
    std::printf(bad ? "%d FAILED\n" : "all good\n", bad);
    return bad ? 1 : 0;
}
