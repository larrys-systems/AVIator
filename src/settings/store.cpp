#include "settings/store.h"
#include <cmath>
#include "game/vicehook.h"

namespace {

constexpr wchar_t kSection[] = L"AVIator", kPresetSection[] = L"MyPreset";

const std::wstring& file() {
    static const std::wstring path = SettingsStore::folder() + L"AVIator.ini";
    return path;
}
std::wstring wide(const char* s) {
    return std::wstring(s, s + std::strlen(s));
}
bool read(const wchar_t* section, const char* key, double& v) {
    wchar_t b[64] = L"";
    GetPrivateProfileStringW(section, wide(key).c_str(), L"", b, 64, file().c_str());
    wchar_t* end = b;
    const double x = std::wcstod(b, &end);
    if (end == b || !std::isfinite(x)) return false;
    v = x;
    return true;
}
void write(const wchar_t* section, const char* key, double v) {  // comments and other lines stay
    wchar_t b[32];
    std::swprintf(b, 32, L"%g", std::round(v * 1000) / 1000);
    WritePrivateProfileStringW(section, wide(key).c_str(), b, file().c_str());
}

}  // namespace

const std::wstring& SettingsStore::folder() {
    static const std::wstring path = [] {
        wchar_t p[MAX_PATH * 2] = L"";
        GetModuleFileNameW(GetModuleHandleW(L"ViceHook.dll"), p, MAX_PATH * 2);
        const std::wstring s = p;
        return s.substr(0, s.find_last_of(L'\\') + 1) + L"AVIator\\";
    }();
    return path;
}

bool SettingsStore::changed() {
    WIN32_FILE_ATTRIBUTE_DATA d{};
    if (!GetFileAttributesExW(file().c_str(), GetFileExInfoStandard, &d)) return false;
    const bool is = CompareFileTime(&seen_, &d.ftLastWriteTime) != 0;
    seen_ = d.ftLastWriteTime;
    return is;
}

bool SettingsStore::load(bool force) {
    if (!changed() && !force) return false;
    for (const cfg::Item& t : cfg::kItems) {
        if (!t.key) continue;
        double v = t.def;
        read(kSection, t.key, v);
        cfg_.set(t.id, v);
        saved_[t.id] = cfg_[t.id];
    }
    if (cfg_.n(cfg::MenuKey) == 0) cfg_.v[cfg::MenuKey] = VK_F1;  // or there would be no way back in
    cfg_.hasMine = true;
    cfg_.mine[0] = 1;
    for (int i = 1; i < cfg::kPhysicsCount; ++i) {
        double v = 0;
        const cfg::Item& t = cfg::kItems[cfg::kPhysics[i]];
        if (read(kPresetSection, t.key, v))
            cfg_.mine[i] = fl::clamp(v, t.lo, t.hi);
        else if (cfg::kPhysics[i] != cfg::TailSpin)  // newer than the rest: an older preset flies with the default
            cfg_.hasMine = false;
    }
    game::log("settings loaded (%s, collective %s)", cfg::valueText(cfg::kItems[cfg::Preset], cfg_.preset()).c_str(),
              cfg_.on(cfg::Collective) ? "lever" : "easy");
    return true;
}

void SettingsStore::save() {
    int n = 0;
    saveAt_ = 0;
    for (const cfg::Item& t : cfg::kItems)
        if (t.key && std::fabs(cfg_[t.id] - saved_[t.id]) > 1e-4) {
            write(kSection, t.key, cfg_[t.id]);
            saved_[t.id] = cfg_[t.id];
            ++n;
        }
    changed();  // that was us
    if (n)
        game::log("settings saved: %d changed (%s)", n,
                  cfg::valueText(cfg::kItems[cfg::Preset], cfg_.preset()).c_str());
}

void SettingsStore::savePreset() {
    for (int i = 1; i < cfg::kPhysicsCount; ++i) write(kPresetSection, cfg::kItems[cfg::kPhysics[i]].key, cfg_.mine[i]);
    changed();  // that was us
}
