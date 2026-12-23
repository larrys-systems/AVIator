// Keeps the settings in AVIator\AVIator.ini, beside ViceHook.dll (ViceHook runs plugins from a temporary copy).
#pragma once
#include <windows.h>
#include <string>
#include "settings/settings.h"

class SettingsStore {
public:
    explicit SettingsStore(cfg::Config& c) : cfg_(c) {}

    static const std::wstring& folder();  // ends in a backslash
    // Reads the file if it has changed since last time. True: there is something new.
    bool load(bool force);
    void save();
    void savePreset();  // My preset
    // Written a moment after the last change, not on every step of a slider.
    void saveSoon() { saveAt_ = (GetTickCount() + 700) | 1; }
    bool pending() const { return saveAt_ != 0; }
    void tick(DWORD now) {
        if (saveAt_ && int(now - saveAt_) >= 0) save();
    }
    // Changes a setting for now, without writing it to the file.
    void setUnsaved(cfg::Id id, double v) { cfg_.v[id] = saved_[id] = v; }

private:
    cfg::Config& cfg_;
    double saved_[cfg::kCount] = {};  // what the file says
    FILETIME seen_{};
    DWORD saveAt_ = 0;  // 0: nothing to save

    bool changed();
};
