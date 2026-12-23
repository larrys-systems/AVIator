// A whole start and shutdown by ear: mixes the noises as the game would and looks at what comes out.
//   ambience_test [file.wav]      also writes it, to listen to
#include <cstdio>
#include "audio/ambience.h"

static int bad = 0;
static void check(bool ok, const char* what, double v) {
    std::printf("%s  %-86s %8.3f\n", ok ? "ok  " : "FAIL", what, v);
    if (!ok) ++bad;
}
static std::vector<int16_t> all;
static double level(double a, double b) {  // of these seconds
    double s = 0;
    const size_t i = size_t(a * snd::Ambience::kRate), j = std::min(all.size(), size_t(b * snd::Ambience::kRate));
    for (size_t k = i; k < j; ++k) s += double(all[k]) * all[k];
    return j > i ? std::sqrt(s / double(j - i)) / 32768 : 0;
}
static double tone(double hz, double a, double b) {  // how much of exactly this pitch
    double re = 0, im = 0;
    const size_t i = size_t(a * snd::Ambience::kRate), j = std::min(all.size(), size_t(b * snd::Ambience::kRate));
    for (size_t k = i; k < j; ++k) {
        const double p = 6.283185307 * hz * double(k - i) / snd::Ambience::kRate;
        re += all[k] * std::cos(p), im += all[k] * std::sin(p);
    }
    return std::hypot(re, im) / double(j - i);
}
static double whine(double a, double b) {  // the strongest pitch between 1 and 8 kHz
    double best = 0, at = 0;
    for (double f = 1000; f < 8000; f += 8)
        if (const double v = tone(f, a, b); v > best) best = v, at = f;
    return at;
}

int main(int argc, char** argv) {
    std::string dir = __FILE__;
    dir = dir.substr(0, dir.find_last_of("/\\")) + "/../sounds/";
    std::vector<snd::Clip> clips, clicks;
    const auto load = [&](std::vector<snd::Clip>& to, const char* n) {
        snd::Clip c;
        const std::string f = dir + n + ".wav";
        if (!snd::loadWav(std::wstring(f.begin(), f.end()), c)) return;
        c.name = n;
        to.push_back(std::move(c));
    };
    for (const char* n : snd::Ambience::kClips) load(clips, n);
    for (const char* n : ColdStart::kClicks) load(clicks, n);
    check(clips.size() == std::size(snd::Ambience::kClips), "every recording is there", double(clips.size()));

    snd::Ambience amb;
    amb.load(clips);
    ColdStart c;
    c.begin();
    c.click();
    double t = 0, at[8] = {};
    std::vector<std::pair<size_t, const snd::Clip*>> played;
    const auto run = [&](double seconds, bool press = false) {
        for (const double end = t + seconds; t < end; t += 0.05) {
            ColdStart::In in;
            in.dt = 0.05;
            in.press = press;
            press = false;
            c.tick(in);
            if (const char* k = c.click())
                for (const snd::Clip& q : clicks)
                    if (q.name == k) played.push_back({all.size(), &q});
            amb.set(snd::Ambience::of(c));
            const size_t n = all.size();
            all.resize(n + snd::Ambience::kRate / 20);
            amb.render(&all[n], snd::Ambience::kRate / 20, 0.6);
        }
    };
    run(1);
    check(level(0, 1) == 0, "battery off: silence", level(0, 1));
    run(3, true);  // battery
    at[0] = t;
    run(5, true);  // starter
    at[1] = t;
    run(0.05, true);  // fuel
    while (c.stage != ColdStart::Idle) run(0.05);
    at[2] = t;
    run(3);
    at[3] = t;
    run(0.05, true);  // throttle
    while (c.on()) run(0.05);
    at[4] = t;
    run(8);
    check(amb.silent() && level(t - 1, t) < 0.001, "running: it leaves the game's engine alone", level(t - 1, t));
    c.shutDown(1, 0.4);
    run(3);
    at[5] = t;
    run(12, true);  // fuel cut
    at[6] = t;
    run(3, true);  // battery off
    const double pump = level(at[0] - 1, at[0]), start = level(at[1] - 1, at[1]), light = level(at[1] + .3, at[1] + 3),
                 idle = level(at[3] - 1, at[3]);
    check(pump > 0.01 && pump < start, "battery on: the pumps, softly", pump);
    check(start < light && light < 0.35, "the starter is louder, the light-off the loudest", light);
    check(idle > pump && idle < light, "idle", idle);
    const double early = whine(at[0] + 1.5, at[0] + 1.6), late = whine(at[1] - 0.1, at[1]);
    check(late > 1.5 * early, "the whine climbs with the engine, times", late / early);
    check(level(at[5] + 8, at[5] + 9) < idle * 0.6, "fuel cut: it runs down", level(at[5] + 8, at[5] + 9));
    check(level(t - 0.5, t) < 0.003, "battery off: silence again", level(t - 0.5, t));
    int most = 0, jump = 0;
    for (size_t i = 1; i < all.size(); ++i) {
        most = std::max(most, std::abs(all[i]));
        jump = std::max(jump, std::abs(all[i] - all[i - 1]));
    }
    check(most < 32100, "never overloaded", most / 32768.);
    std::printf("      loudest step between two samples %.2f, %.0f s\n", jump / 32768., t);

    c.begin();  // the player gets out in the middle
    amb.set({true, true, true, false, 0.2});
    std::vector<int16_t> some(snd::Ambience::kRate);
    amb.render(some.data(), int(some.size()), 1);
    amb.set({}, true);
    amb.render(some.data(), int(some.size()), 1);
    check(amb.silent(), "you get out: quiet within a second", 0);

    if (argc > 1) {
        for (const auto& [from, k] : played)
            for (size_t i = 0; i < k->pcm.size() && from + i < all.size(); ++i)
                all[from + i] = int16_t(std::max(-32000., std::min(32000., all[from + i] + k->pcm[i] * 0.5)));
        const uint32_t bytes = uint32_t(all.size() * 2);
        struct {
            char a[4] = {'R', 'I', 'F', 'F'};
            uint32_t size;
            char b[8] = {'W', 'A', 'V', 'E', 'f', 'm', 't', ' '};
            uint32_t len = 16;
            uint16_t pcm = 1, ch = 1;
            uint32_t rate = snd::Ambience::kRate, bps = snd::Ambience::kRate * 2;
            uint16_t align = 2, bits = 16;
            char c[4] = {'d', 'a', 't', 'a'};
            uint32_t data;
        } h;
        h.size = bytes + 36;
        h.data = bytes;
        if (FILE* f = std::fopen(argv[1], "wb")) {
            std::fwrite(&h, sizeof h, 1, f);
            std::fwrite(all.data(), 2, all.size(), f);
            std::fclose(f);
        }
        std::printf("      stages end at %.1f %.1f %.1f %.1f %.1f %.1f %.1f s\n", at[0], at[1], at[2], at[3], at[4],
                    at[5], at[6]);
    }
    std::printf(bad ? "%d FAILED\n" : "all passed\n", bad);
    return bad;
}
