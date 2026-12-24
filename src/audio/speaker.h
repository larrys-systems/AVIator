// The voice and the horn: which sounds are wanted, and which one may cut in on another.
#pragma once
#include <string>
#include <vector>
#include "advisors/autorot.h"
#include "advisors/guide.h"
#include "advisors/traffic.h"
#include "audio/ambience.h"
#include "audio/sounds.h"
#include "game/vicehook.h"
#include "settings/settings.h"
#include "systems/cold_start.h"

class Speaker {
public:
    explicit Speaker(const cfg::Config& c) : cfg_(c) {}

    void load(const std::wstring& dir) {  // dir: with a backslash at the end
        std::vector<std::string> names(std::begin(guide::kClips), std::end(guide::kClips));
        for (const std::string& n : traffic::clips()) names.push_back(n);
        for (const char* n : autorot::kClips) names.push_back(n);
        for (const char* n : ColdStart::kClicks) names.push_back(n);
        for (const char* n : snd::Ambience::kClips) names.push_back(n);
        int missing = 0;
        for (const std::string& n : names) {
            snd::Clip c;
            if (snd::loadWav(dir + std::wstring(n.begin(), n.end()) + L".wav", c)) {
                c.name = n;
                clips_.push_back(std::move(c));
            } else
                ++missing;
        }
        ambience_.load(clips_);
        game::log("voice: %d sounds%s", int(clips_.size()), missing ? ", some are missing or not 16-bit mono wav" : "");
    }
    void say(const guide::Say& s) {
        if (!s.clip || !wanted(s) || !audible() || (voice_.busy() && s.rank <= rank_)) return;
        const char* chime = s.chime && cfg_.sound(s.chime) ? s.chime : nullptr;
        play(voice_, s.clip, chime);
        rank_ = s.rank;
        if (cfg_.on(cfg::DebugLog)) game::log("says: %s%s", s.clip, chime ? ", after a chime" : "");
    }
    void horn(const char* tone) {  // repeats it, null: silence
        if (tone && !cfg_.sound(tone)) tone = nullptr;
        if (!tone || !audible()) {
            if (horn_.busy()) horn_.stop();
        } else if (!horn_.busy() || tone != tone_)
            play(horn_, tone);
        tone_ = tone;
    }
    void click(const char* name) {  // a switch: on its own channel, so the voice doesn't swallow it
        const snd::Clip* k = name && audible() ? find(name) : nullptr;
        if (k && cfg_[cfg::SwitchVolume] > 0) click_.play(*k, cfg_[cfg::SwitchVolume]);
    }
    // Every frame: pumps, starter, igniter and turbine while the engine is started or stopped by hand. Null: you are out.
    void start(const ColdStart* c) {
        const bool heard = c && cfg_[cfg::StartVolume] > 0 && audible();
        ambience_.set(heard ? snd::Ambience::of(*c) : snd::Ambience::In{}, !heard);
        if (!ambience_.silent())
            stream_.feed([&](int16_t* to, int n) { ambience_.render(to, n, cfg_[cfg::StartVolume]); });
    }
    bool busy() const { return voice_.busy(); }
    void sample(const char* name) {
        play(voice_, name);
        rank_ = 0;
    }
    void hush() {
        voice_.stop();
        horn_.stop();
    }

private:
    const cfg::Config& cfg_;
    std::vector<snd::Clip> clips_;
    snd::Channel voice_, horn_, click_;
    snd::Ambience ambience_;
    snd::Stream stream_;
    int rank_ = 0;
    const char* tone_ = nullptr;
    bool wanted(const guide::Say& s) const {  // the switches on the menu's voice and sounds pages
        if (!cfg_.sound(s.clip)) return false;
        const std::string c = s.clip;
        const auto ends = [&](const char* e) {
            const size_t n = std::strlen(e);
            return c.size() >= n && !c.compare(c.size() - n, n, e);
        };
        if (c[0] == 'h' && c.size() > 1 && c[1] >= '0' && c[1] <= '9') return cfg_.on(cfg::VoiceHeights);
        if (ends("_landing")) return cfg_.on(cfg::VoiceScore) && cfg_.on(cfg::HudScore);
        if (c == "auto_hover" || c == "hover_off") return cfg_.on(cfg::VoiceHover);
        return s.rank < 2 || c.rfind("tcas", 0) == 0 || c.rfind("ar_", 0) == 0 || c.rfind("tfc", 0) == 0 ||
               cfg_.on(cfg::VoiceWarnings);
    }
    bool audible() const {  // silent while you're in another window
        DWORD pid = 0;
        GetWindowThreadProcessId(GetForegroundWindow(), &pid);
        return cfg_.on(cfg::Voice) && pid == GetCurrentProcessId();
    }
    const snd::Clip* find(const char* name) const {
        for (const snd::Clip& k : clips_)
            if (name && k.name == name) return &k;
        return nullptr;
    }
    void play(snd::Channel& c, const char* name, const char* before = nullptr) {
        const snd::Clip *k = find(name), *b = find(before);
        if (k) c.play(b ? snd::join(*b, *k) : *k, cfg_[cfg::Volume]);
    }
};
