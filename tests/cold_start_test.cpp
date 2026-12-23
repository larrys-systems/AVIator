// Starts a made-up helicopter with cold_start.h: right, too early, too late, in a hurry.
#include <cstdio>
#include <cstring>
#include "systems/cold_start.h"

static int bad = 0;
static void check(bool ok, const char* what, double v) {
    std::printf("%s  %-78s %9.3f\n", ok ? "ok  " : "FAIL", what, v);
    if (!ok) ++bad;
}
struct Start {
    ColdStart c;
    ColdStart::In in;
    double time = 0, hottest = 0;
    const char* said = "";
    explicit Start(double dt = 1 / 60.) {
        in.dt = dt;
        c.begin();
    }
    void frame() {
        if (const char* s = c.tick(in)) said = s;
        in.press = in.hold = false;
        time += in.dt;
        hottest = std::max(hottest, c.temp);
    }
    void press() {
        in.press = true;
        frame();
    }
    template <class F>
    bool until(F done, double most = 40) {
        for (double t = 0; t < most; t += in.dt) {
            if (done()) return true;
            frame();
        }
        return done();
    }
    void crank() {
        press();
        press();
    }
    bool finish() {
        if (!until([&] { return c.stage == ColdStart::Idle; })) return false;
        press();
        return until([&] { return !c.on(); });
    }
};

int main() {
    using S = ColdStart::Stage;
    for (const double dt : {1 / 200., 1 / 60., 1 / 20.}) {
        Start s(dt);
        check(!s.c.lit() && !s.c.power(), "you get into a dark, silent helicopter", dt);
        s.press();
        check(s.c.power() && !s.c.lit() && s.c.stage == S::Battery, "battery: the displays come on", s.c.stage);
        s.press();
        check(!s.c.turns(), "the starter has only just begun", s.c.n1);
        check(s.until([&] { return s.c.cue() == "FUEL"; }) && s.c.turns(), "the starter turns it up to 15 %", s.c.n1);
        s.press();
        check(s.c.rotor > 0.003 && s.c.rotor < 0.05, "the blades have just begun to creep", s.c.rotor);
        s.until([] { return false; }, 3);
        check(s.c.rotor < 0.12, "3 s after the fuel they are still slow", s.c.rotor);
        check(s.c.lit(), "fuel: now the game's engine may run", s.c.n1);
        check(s.finish() && s.c.ready() && s.c.lit(), "idle, throttle, ready", s.time);
        check(s.hottest < 1, "it never gets too hot", s.hottest);
        check(s.time > 15 && s.time < 30, "the whole start, seconds", s.time);
        s.until([] { return false; }, 5);
        check(!s.c.ready() && s.c.cue().empty(), "the last message goes away", 0);
    }
    {
        Start s;
        s.c.begin(0.8);
        double was = s.c.rotor, least = 1;
        for (int i = 0; i < 1200; ++i) {
            s.frame();
            least = std::min(least, was - s.c.rotor);
            was = s.c.rotor;
        }
        check(least >= 0 && was < 0.1, "a rotor that still turns runs down by itself", was);
    }
    {
        Start s;
        s.crank();
        double most = 0, was = 0;
        while (s.c.on() && s.time < 60) {
            if (s.c.cue() == "FUEL" || s.c.stage == S::Idle) s.in.press = true;
            s.frame();
            if (s.c.on()) most = std::max(most, std::fabs(s.c.rotor - was) / s.in.dt), was = s.c.rotor;
        }
        check(most < 0.2, "the rotor never jumps, fastest gain a second", most);
    }
    {
        Start s;
        s.crank();
        s.until([] { return false; }, 0.8);
        s.press();
        check(s.until([&] { return s.c.stage == S::Battery; }, 10), "fuel too early: a hot start, cut off", s.hottest);
        check(!s.c.lit() && s.hottest > 1, "the engine is off again", s.hottest);
        s.press();
        check(s.c.cue() == "COOLING", "the display says that it has to cool", s.c.temp);
        check(s.c.stage == S::Cranking && s.until([&] { return s.c.cue() == "FUEL"; }, 20), "the starter cools it",
              s.c.temp);
        s.hottest = 0;
        s.press();
        check(s.finish() && s.hottest < 1, "and then it starts", s.hottest);
    }
    {
        Start s;
        s.crank();
        check(s.until([&] { return s.c.stage == S::Battery; }, 30), "no fuel at all: the starter gives up", s.time);
        s.press();
        s.until([&] { return s.c.cue() == "FUEL"; });
        s.in.fuel = false;
        s.press();
        s.until([] { return false; }, 1);
        check(s.c.stage == S::Battery && !s.c.lit(), "an empty tank doesn't light", s.c.stage);
    }
    {
        Start s;
        s.c.reset();
        s.c.shutDown(1, 0.4);
        check(s.c.on() && s.c.lit() && s.c.rotor == 1, "stopping: first to idle, the engine still runs", s.c.rotor);
        s.until([] { return false; }, 8);
        check(std::fabs(s.c.rotor - 0.65) < 0.02 && s.c.lit(), "the rotor settles at idle", s.c.rotor);
        s.press();
        check(!s.c.lit() && s.c.power(), "fuel cut: the engine is off, the displays still on", s.c.stage);
        s.until([] { return false; }, 5);
        check(s.c.rotor > 0.2 && s.c.rotor < 0.5, "the blades coast down slowly", s.c.rotor);
        s.press();
        check(!s.c.power(), "battery off", s.c.stage);
        s.until([] { return false; }, 25);
        check(s.c.rotor == 0, "and at last they stand still", s.c.rotor);
        s.crank();
        s.until([&] { return s.c.cue() == "FUEL"; });
        s.press();
        check(s.finish() && s.c.ready(), "it starts again", s.time);
        s.c.shutDown(1, 0.4);
        s.in.hold = true;
        s.frame();
        check(!s.c.on() && s.c.lit(), "held while it idles: it keeps running", s.c.stage);
    }
    for (int n = 0; n < 7; ++n) {
        Start s;
        for (int i = 0; i < n; ++i) {
            s.press();
            s.until([] { return false; }, 5);
        }
        const bool was = s.c.on();
        s.in.hold = true;
        s.frame();
        check(!s.c.on() && s.c.lit(), "held: it starts by itself, whatever was done before", n + (was ? 0 : 100));
    }
    {
        Start s;
        s.in.away = true;
        s.until([] { return false; }, 0.3);
        check(s.c.on(), "a bump isn't a flight", s.time);
        s.until([] { return false; }, 0.4);
        check(!s.c.on() && s.c.lit(), "it moves: the engine is left alone", s.time);
    }
    {
        Start s;
        s.until([] { return false; }, 120);
        check(s.c.stage == S::Dark, "nothing happens without the key", s.c.stage);
        s.c.reset();
        s.press();
        check(!s.c.on() && s.c.lit(), "off: the key does nothing", s.c.stage);
        for (int i = 0; i < 7; ++i) {
            s.c.stage = S(i);
            check(s.c.note("Page Up").size() < 45, "the hint fits its line", double(s.c.note("Page Up").size()));
        }
    }
    {  // the panel: one control at a time asks to be moved, and moving it is what the key does
        Start s;
        std::string asked;
        bool one = true, moved = true;
        for (int frames = 0; s.c.on() && frames < 60 * 60; ++frames) {
            const int n = s.c.next();
            one &= (n >= 0) == s.c.good() && (n < 0) == (s.c.progress() >= 0) && s.c.progress() <= 1;
            if (n < 0) {
                s.frame();
                continue;
            }
            asked += char('0' + n);
            const bool was = s.c.isOn(ColdStart::Control(n));
            s.press();
            moved &= !was && s.c.isOn(ColdStart::Control(n));
        }
        check(asked == "0123", "the panel asks for battery, starter, fuel, throttle", double(asked.size()));
        check(one && moved, "  each one moves when the key is pressed, and otherwise it shows a wait", one);
        s.c.shutDown(1, 0.4);
        check(s.c.next() == 2 && s.c.isOn(ColdStart::FuelSwitch), "shutdown: first the fuel", s.c.next());
        s.press();
        check(s.c.next() == 0 && !s.c.isOn(ColdStart::FuelSwitch), "  then the battery", s.c.next());
        s.press();
        check(s.c.next() == -1 && s.c.order() == "ENGINE OFF", "  then it asks for nothing", s.c.next());
    }
    {  // what you hear: each control once, when it moves
        Start s;
        std::string heard;
        const auto listen = [&] {
            if (const char* k = s.c.click()) heard += std::string(k + 3) + " ";
        };
        const auto run = [&](double most) {
            for (double t = 0; t < most && s.c.on(); t += s.in.dt) {
                if (s.c.next() >= 0 && std::fmod(t, 1) < s.in.dt) s.in.press = true;
                s.frame();
                listen();
            }
        };
        s.c.click();
        run(60);
        check(heard == "battery_on starter_on fuel_on starter_off throttle_on ", "a start: five clicks",
              double(heard.size()));
        std::printf("      %s\n", heard.c_str());
        heard = "";
        s.c.shutDown(1, 0.4);
        listen();
        run(20);
        check(heard == "throttle_off fuel_off battery_off ", "a shutdown: three", double(heard.size()));
        std::printf("      %s\n", heard.c_str());
        heard = "";
        s.in.hold = true;
        s.frame();
        listen();
        check(heard == "throttle_on ", "starting by itself: one, not all at once", double(heard.size()));
        heard = "";
        s.c.begin();
        s.c.click();
        s.frame();
        listen();
        check(heard.empty(), "getting into a dark one: silent", double(heard.size()));
    }
    std::printf(bad ? "\n%d FAILED\n" : "\nall ok\n", bad);
    return bad;
}
