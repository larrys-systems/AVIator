// What a helicopter sounds like while its engine is started or stopped by hand: the fuel pumps from the battery on, the
// whine of the starter and the ticking of the igniter, the light-off, the turbine up to idle and beyond. Real recordings
// (tools/make_start_noises.py), mixed here so that they follow the engine speed. No game code: tests/ambience_test.cpp.
#pragma once
#include <cmath>
#include <cstdint>
#include <random>
#include <string>
#include <vector>
#include "audio/sounds.h"
#include "systems/cold_start.h"

namespace snd {

class Ambience {
public:
    static constexpr int kRate = 44100;
    static constexpr const char* kClips[] = {"st_pump", "st_starter", "st_idle", "st_light", "st_sparks"};
    struct In {
        bool on = false, power = false, starter = false, lit = false;
        double n1 = 0;
    };
    static In of(const ColdStart& c) {
        return {c.on(), c.on() && c.power(), c.on() && c.isOn(ColdStart::StarterSwitch), c.on() && c.lit(), c.n1};
    }

    void load(const std::vector<Clip>& all) {
        for (int i = 0; i < kSources; ++i)
            for (const Clip& c : all)
                if (c.name == kClips[i] && c.rate == kRate) source_[i].pcm = c.pcm;
    }
    // Once a frame. hurry: silence soon, you got out.
    void set(const In& in, bool hurry = false) {
        if (in.on && in.lit && !in_.lit && in_.on && in_.starter) source_[Light].at = 0, lightOff_ = true;
        if (in.on) in_ = in;  // when it is over, everything fades as it was: the game's own engine takes over
        if (in.on && !in.lit) lightOff_ = false;
        on_ = in.on;
        fade_ = hurry ? 0.15 : 1.2;
    }
    bool silent() const { return !on_ && master_ < 0.002; }

    void render(int16_t* to, int n, double volume) {
        for (int k = 0; k < n; k += 32)
            some(to + k, n - k < 32 ? n - k : 32, volume);  // or you hear the pitch in steps
    }

private:
    enum { Pump, Starter, Idle, Light, Sparks, kSources };
    struct Source {
        std::vector<int16_t> pcm;
        double at = 0, gain = 0;
        double next(double rate, bool loops) {
            const size_t i = size_t(at), n = pcm.size();
            if (i + 1 >= n && !loops) return 0;
            if (n < 2) return 0;
            const double f = at - double(i), y = pcm[i] + (pcm[i + 1 < n ? i + 1 : 0] - pcm[i]) * f;
            at += rate;
            if (loops && at >= double(n)) at -= double(n);
            return y / 32768;
        }
    } source_[kSources];
    In in_;
    bool on_ = false, lightOff_ = false;
    double n1_ = 0, pump_ = 0, master_ = 0, loud_ = 0, fade_ = 1, wait_ = 0;
    std::minstd_rand dice_{7};

    static double clamp(double v, double a, double b) { return v < a ? a : v > b ? b : v; }
    static double step(double a, double b, double v) {
        const double t = clamp((v - a) / (b - a), 0, 1);
        return t * t * (3 - 2 * t);
    }
    // The igniter fires about seven times a second for as long as the starter runs, never quite evenly.
    double spark(bool firing) {
        Source& a = source_[Sparks];
        const size_t each = size_t(0.12 * kRate);
        if (a.pcm.size() < each) return 0;
        wait_ -= 1.0 / kRate;
        if (firing && wait_ <= 0) {
            a.at = double(each * (dice_() % (a.pcm.size() / each)));
            left_ = each;
            wait_ = 0.13 + 0.03 * double(dice_() % 100) / 100;
        }
        if (!left_) return 0;
        --left_;
        return a.pcm[size_t(a.at++)] / 32768.0;
    }
    size_t left_ = 0;

    void some(int16_t* to, int n, double volume) {
        constexpr double dt = 1.0 / kRate;
        const In& s = in_;
        // Which recording speaks for the turbine: the starter's whine at low speed, the idling engine above.
        const double high = step(0.24, 0.42, n1_), moving = step(0.008, 0.06, n1_);
        const double want[kSources] = {s.power ? s.lit ? 0.12 : 0.26 : 0,
                                       (s.starter || s.lit ? 0.8 : 0.45) * moving * (1 - high),
                                       high * (s.lit ? 0.95 : 0.45), lightOff_ ? 0.9 : 0, 0};
        const double rate[kSources] = {0.35 + 0.65 * pump_, clamp(n1_ / 0.155, 0.12, 3), clamp(n1_ / 0.62, 0.35, 1.5),
                                       1, 1};
        for (int k = 0; k < n; ++k) {
            n1_ += (s.n1 - n1_) * dt / 0.12;
            pump_ += ((s.power ? 1.0 : 0.0) - pump_) * dt / (s.power ? 0.25 : 0.6);
            master_ += ((on_ ? 1.0 : 0.0) - master_) * dt / (on_ ? 0.05 : fade_);
            loud_ += (volume - loud_) * dt / 0.05;
            double y = 0;
            for (int i = 0; i < Sparks; ++i) {
                Source& a = source_[i];
                a.gain += (want[i] - a.gain) * dt / (i == Pump ? 0.35 : i == Light ? 0.02 : 0.15);
                if (a.gain > 1e-4) y += a.gain * a.next(rate[i], i != Light);
            }
            y += 0.36 * spark(s.starter);
            y *= master_ * loud_ * 1.6;
            y = std::fabs(y) > 0.7 ? std::copysign(0.7 + 0.28 * std::tanh((std::fabs(y) - 0.7) / 0.28), y) : y;
            to[k] = int16_t(y * 32000);
        }
    }
};

// Feeds the sound card a little ahead, from the game's own frames: like Channel without threads, so when the plugin is
// unloaded or the game is paused, what is queued plays out and then it is quiet.
class Stream {
public:
    template <class F>
    void feed(F render) {  // render(int16_t*, samples)
        if (!open()) return;
        for (int i = 0; i < kBlocks; ++i) {  // in turn, or they would play out of order
            Block& b = s_->block[s_->next];
            if (b.queued && !(b.hdr.dwFlags & WHDR_DONE)) return;
            if (b.queued) waveOutUnprepareHeader(s_->dev, &b.hdr, sizeof b.hdr);
            b.queued = false;
            render(b.pcm, kSamples);
            b.hdr = {};
            b.hdr.lpData = reinterpret_cast<LPSTR>(b.pcm);
            b.hdr.dwBufferLength = sizeof b.pcm;
            if (waveOutPrepareHeader(s_->dev, &b.hdr, sizeof b.hdr) != MMSYSERR_NOERROR ||
                waveOutWrite(s_->dev, &b.hdr, sizeof b.hdr) != MMSYSERR_NOERROR)
                return close();
            b.queued = true;
            s_->next = (s_->next + 1) % kBlocks;
        }
    }
    void close() {  // at once, and gives the device back
        if (!s_ || !s_->dev) return;
        waveOutReset(s_->dev);
        for (Block& b : s_->block) {
            if (b.queued) waveOutUnprepareHeader(s_->dev, &b.hdr, sizeof b.hdr);
            b.queued = false;
        }
        waveOutClose(s_->dev);
        s_->dev = nullptr;
        s_->next = 0;
        retry_ = (GetTickCount() + 2000) | 1;
    }

private:
    static constexpr int kBlocks = 6, kSamples = Ambience::kRate / 20;  // 0.3 s ahead
    struct Block {
        WAVEHDR hdr;
        bool queued;
        int16_t pcm[kSamples];
    };
    struct State {
        HWAVEOUT dev;
        int next;
        Block block[kBlocks];
    };
    State* s_ = nullptr;
    DWORD retry_ = 0;
    bool open() {
        if (!s_) s_ = static_cast<State*>(HeapAlloc(GetProcessHeap(), HEAP_ZERO_MEMORY, sizeof(State)));  // never freed
        if (!s_) return false;
        if (s_->dev) return true;
        const DWORD now = GetTickCount();
        if (retry_ && int(now - retry_) < 0) return false;
        WAVEFORMATEX f{};
        f.wFormatTag = WAVE_FORMAT_PCM;
        f.nChannels = 1;
        f.nSamplesPerSec = Ambience::kRate;
        f.wBitsPerSample = 16;
        f.nBlockAlign = 2;
        f.nAvgBytesPerSec = f.nSamplesPerSec * 2;
        if (waveOutOpen(&s_->dev, WAVE_MAPPER, &f, 0, 0, CALLBACK_NULL) == MMSYSERR_NOERROR) return true;
        s_->dev = nullptr;
        retry_ = (now + 15000) | 1;
        return false;
    }
};
}  // namespace snd
