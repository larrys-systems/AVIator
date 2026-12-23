// Offline checks of faults.h: when failures come, which, for how long, and what a test leaves behind.
#include <cstdio>
#include <cstring>
#include "systems/faults.h"
using namespace sys;
static int bad = 0;
static void check(bool ok, const char* what, double v) {
    std::printf("%s  %-72s %8.2f\n", ok ? "ok  " : "FAIL", what, v);
    if (!ok) ++bad;
}
static int count(const Active& a) {
    int n = 0;
    for (int f = 0; f < kFaults; ++f) n += a.on(Fault(f));
    return n;
}
static int which(const Active& a) {
    for (int f = 1; f < kFaults; ++f)
        if (a.on(Fault(f))) return f;
    return 0;
}
static bool said(faults::Director& d, const char* s) {
    const char* n = d.news();
    return s ? n && !std::strcmp(n, s) : !n;
}

int main() {
    char b[160];
    const double dt = 1 / 30.;
    std::printf("-- a test\n");
    {
        faults::Director d;
        int wrong = 0;
        for (int f = 1; f < kFaults; ++f) {
            Active a = d.tick(dt, true, false, f, 0);
            wrong += count(a) != 1 || which(a) != f || a.age[f] != 0;
            if (f != Displays) wrong += a.of(Fault(f)) != 1;
            for (int i = 0; i < 30 * 12; ++i) a = d.tick(dt, true, false, f, 0);
            wrong += a.of(Fault(f)) != 1 || std::fabs(a.age[f] - 12) > 0.01;
            wrong += count(d.tick(dt, true, false, 0, 0)) != 0;
        }
        check(!wrong, "each failure starts at once, alone, and is gone when picked is 0", wrong);
        check(said(d, nullptr), "  no news about tests", 0);
        d.tick(0.01, true, false, Displays, 0);
        double last = 0;
        bool up = true;
        Active a;
        for (int i = 0; i < 499; ++i) {
            a = d.tick(0.01, true, false, Displays, 0);
            up = up && a.of(Displays) >= last;
            last = a.of(Displays);
        }
        check(up && std::fabs(last - 0.5) < 0.01, "displays go dark over 10 s: after 5 s", last);
        d.tick(dt, true, false, BirdStrike, 0);
        d.start(BladeDamage, 0.6);
        d.start(BirdStrike);
        a = d.tick(dt, true, false, BirdStrike, 0);
        check(count(a) == 2 && a.of(BladeDamage) == 0.6, "a tested bird strike breaks a blade", a.of(BladeDamage));
        check(said(d, kFaultNames[BladeDamage]) && said(d, nullptr), "  news once", 0);
        for (int i = 0; i < 30 * 20; ++i) a = d.tick(dt, false, true, BirdStrike, 0);
        check(count(a) == 2, "  standing doesn't end a test", count(a));
        check(count(d.tick(dt, true, false, 0, 0)) == 0, "  ending the test repairs the blade too", 0);
        d.tick(dt, true, false, BirdStrike, 0);
        d.start(EngineOut);
        a = d.tick(dt, true, false, Hydraulics, 0);
        check(count(a) == 1 && a.on(Hydraulics), "  so does going on to the next one", count(a));
        d.repairAll();
        a = d.tick(dt, true, false, Hydraulics, 0);
        check(a.on(Hydraulics) && a.age[Hydraulics] == 0, "repairAll during a test: it begins anew", a.age[Hydraulics]);
        check(count(d.tick(dt, true, false, 99, 0)) + count(d.tick(dt, true, false, -3, 77)) == 0,
              "nonsense picked: nothing", 0);
        d.tick(NAN, true, false, Hydraulics, 0);
        a = d.tick(-5, true, false, Hydraulics, 0);
        check(a.age[Hydraulics] == 0, "nonsense time: ignored", a.age[Hydraulics]);
    }
    std::printf("-- broken by a real bird\n");
    {
        faults::Director d;
        d.tick(dt, true, false, 0, 0);
        d.start(BladeDamage, 0.4);
        d.start(BladeDamage, 0.3);
        Active a;
        for (int i = 0; i < 30 * 600; ++i) a = d.tick(dt, true, false, 0, 0);
        check(a.of(BladeDamage) == 0.4 && std::fabs(a.age[BladeDamage] - 600) < 0.1, "it stays, failures off or not",
              a.of(BladeDamage));
        for (int i = 0; i < 300; ++i) d.tick(dt, true, false, i < 150 ? Hydraulics : 0, 0);
        a = d.tick(dt, true, false, 0, 0);
        check(count(a) == 1 && a.on(BladeDamage), "  also after a test of something else", count(a));
        said(d, kFaultNames[BladeDamage]);
        for (int k = 0; k < 5; ++k) {
            for (int i = 0; i < 30 * 7; ++i) a = d.tick(dt, false, true, 0, 0);
            for (int i = 0; i < 30; ++i) a = d.tick(dt, true, false, 0, 0);
        }
        check(count(a) == 1, "  7 s on the ground, again and again: not repaired", count(a));
        int n = 0;
        do a = d.tick(dt, false, true, 0, 0), ++n;
        while (count(a) && n < 999);
        check(std::fabs(n * dt - 8) < 0.1 && said(d, "Repaired") && said(d, nullptr), "  8 s in one go: repaired, s",
              n * dt);
        d.start(BladeDamage);
        n = 0;
        do a = d.tick(dt, false, ++n % 40, 0, 0);
        while (count(a) && n < 999);
        check(n * dt < 12 && said(d, kFaultNames[BladeDamage]) && said(d, "Repaired"),
              "  a skid that lifts for a frame doesn't start it over, s", n * dt);
        d.start(BladeDamage);
        d.reset();
        check(count(d.tick(dt, true, false, 0, 0)) == 0 && said(d, nullptr),
              "another helicopter: nothing broken, no old news", 0);
    }
    std::printf("-- at random: 20000 failures each, flying until something breaks, then 20 s in the air and landing\n");
    int seen[kFaults] = {}, total = 0;
    double levels[2] = {9, 0};
    int notWhole = 0;
    for (int r = 1; r <= 3; ++r) {
        faults::Director d(uint64_t(100 + r));
        double t = 0, sum = 0, first = 1e9, sq = 0;
        int n = 0, two = 0, news = 0, late = 0;
        const double step = 0.1;
        while (n < 20000) {
            Active a = d.tick(step, true, false, 0, r);
            t += step;
            if (!count(a)) continue;
            const int f = which(a);
            ++seen[f];
            ++total;
            ++n;
            sum += t;
            sq += t * t;
            first = std::min(first, t);
            two += count(a) != 1 || f != d.random();
            const char* s = d.news();
            news += s && !std::strcmp(s, kFaultNames[f]);
            if (faults::kKinds[f].partial && f != Displays) {
                levels[0] = std::min(levels[0], a.of(Fault(f)));
                levels[1] = std::max(levels[1], a.of(Fault(f)));
            } else if (f != Displays)
                notWhole += a.of(Fault(f)) != 1;
            for (int i = 0; i < 200; ++i) a = d.tick(step, true, false, 0, r);
            late += count(a) != 1 || which(a) != f;
            for (int i = 0; i < 82; ++i) a = d.tick(step, false, true, 0, r);
            late += count(a) != 0;
            news += said(d, "Repaired");
            t = 0;
        }
        const double mean = sum / n / 60, spread = std::sqrt(sq / n - sum / n * sum / n) / 60;
        std::snprintf(b, sizeof b, "%s: minutes of flying between failures (spread %.1f)",
                      r == 1   ? "rare"
                      : r == 2 ? "sometimes"
                               : "often",
                      spread);
        check(std::fabs(mean / faults::kMinutes[r] - 1) < 0.03, b, mean);
        check(first > 60, "  never in the first minute, earliest s", first);
        check(!two && !late, "  one at a time, it stays until repaired on the ground", two + late);
        check(news == 2 * n, "  told when it breaks and when it's repaired", news / double(n));
    }
    double weights = 0;
    for (const auto& k : faults::kKinds) weights += k.weight;
    int off = 0;
    for (int f = 0; f < kFaults; ++f) {
        const double want = faults::kKinds[f].weight / weights, got = double(seen[f]) / total;
        off += want == 0 ? seen[f] != 0 : std::fabs(got / want - 1) > 0.1;
        if (f) std::printf("      %-24s %5.1f %%, meant %4.1f %%\n", kFaultNames[f], got * 100, want * 100);
    }
    check(!off, "as often as meant, missing tail, ice and birds never", off);
    check(levels[0] >= 0.5 && levels[0] < 0.51 && levels[1] <= 1 && levels[1] > 0.99 && !notWhole,
          "partial ones from half to full, the others full, least", levels[0]);
    std::printf("-- when it must not\n");
    {
        faults::Director d(7);
        int n = 0;
        for (int i = 0; i < 3600 * 100; ++i) n += count(d.tick(1, true, false, 0, 0));
        check(!n, "off: nothing in 100 hours", n);
        for (int i = 0; i < 3600 * 100; ++i) n += count(d.tick(1, false, i % 9, 0, 3));
        check(!n, "on the ground: nothing in 100 hours", n);
        for (int i = 0; i < 3600 * 100; ++i) n += count(d.tick(1, i % 61 != 60, i % 61 == 60, 0, 3));
        check(!n, "hops of a minute: nothing in 100 hours", n);
        for (int i = 0; i < 3600 * 100; ++i) n += count(d.tick(1, true, false, Hydraulics, 3)) != 1;
        check(!n, "during a test: nothing else", n);
        for (int f = 1; f < kFaults; ++f) d.allow(Fault(f), f == RadarOut);
        for (int k = 0; k < 500; ++k) {
            Active a;
            do a = d.tick(1, true, false, 0, 3);
            while (!count(a));
            n += which(a) != RadarOut;
            for (int i = 0; i < 9; ++i) d.tick(1, false, true, 0, 3);
        }
        check(!n, "what is switched off doesn't fail by itself", n);
        d.allow(RadarOut, false);
        for (int i = 0; i < 3600 * 10; ++i) n += count(d.tick(1, true, false, 0, 3));
        check(!n, "  nothing left to fail: nothing", n);
        d.allow(RadarOut, true);
        Active a;
        do a = d.tick(1, true, false, 0, 3);
        while (!count(a));
        a = d.tick(1, true, false, 0, 1);
        check(count(a) == 1, "rarer while one is on: it stays", count(a));
        d.start(BladeDamage);
        a = d.tick(1, true, false, 0, 0);
        check(count(a) == 1 && a.on(BladeDamage), "switched off: it's repaired in flight, a bird's damage isn't",
              count(a));
    }
    std::printf("-- frame rates\n");
    {  // the same helicopter at 15 to 240 frames a second: the same failures at the same time
        double at[4][30];
        int what[4][30], k = 0;
        for (double fps : {15.0, 30.0, 60.0, 240.0}) {
            faults::Director d(42);
            double t = 0;
            int n = 0;
            while (n < 30) {
                Active a = d.tick(1 / fps, true, false, 0, 3);
                t += 1 / fps;
                if (count(a)) {
                    at[k][n] = t;
                    what[k][n++] = which(a);
                    for (int i = 0; i < 9 * fps; ++i) d.tick(1 / fps, false, true, 0, 3);
                }
            }
            ++k;
        }
        double worst = 0;
        int differ = 0;
        for (int i = 1; i < 4; ++i)
            for (int n = 0; n < 30; ++n) {
                differ += what[i][n] != what[0][n];
                worst = std::max(worst,
                                 std::fabs((at[i][n] - (n ? at[i][n - 1] : 0)) - (at[0][n] - (n ? at[0][n - 1] : 0))));
            }
        check(!differ && worst < 0.15, "same failures, same times, most s apart", worst);
    }
    std::printf(bad ? "%d FAILED\n" : "all passed\n", bad);
    return bad != 0;
}
