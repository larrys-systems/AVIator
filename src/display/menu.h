// The settings menu: moving around in it and drawing it. No game code: it gets key presses and gives back a list to
// draw.
#pragma once
#include <vector>
#include "display/hud.h"
#include "settings/settings.h"

namespace menu {
using cfg::Id;
using cfg::Kind;
using cfg::kItems;
using fl::clamp;

enum class Nav { None, Up, Down, Left, Right, Enter, Back, NextTab, PrevTab, Default, Close };
struct Did {  // sample: a sound to play
    bool closed = false, changed = false, save = false, reset = false;
    const char* sample = nullptr;
};

class Menu {
public:
    bool open = false, listening = false;  // listening: the next key becomes the shortcut
    static constexpr int kLines = 14;      // rows on a page, longer ones scroll
    int tab = 0, row = 0;
    std::string note;
    double noteFor = 0;  // an answer to the last press, for a few seconds
    std::vector<hud::Op> ops;

    static std::vector<int> rows(int tab) {
        std::vector<int> r;
        for (const cfg::Item& i : kItems)
            if (i.tab == tab) r.push_back(i.id);
        return r;
    }
    const cfg::Item& at() const { return kItems[rows(tab)[size_t(row)]]; }
    void show(bool on) {
        open = on;
        listening = false;
        noteFor = 0;
        held_ = Nav::None;
    }

    static Nav nav(int vk) {
        switch (vk) {
            case 0x26:
            case 0xCB: return Nav::Up;
            case 0x28:
            case 0xCC: return Nav::Down;
            case 0x25:
            case 0xCD: return Nav::Left;
            case 0x27:
            case 0xCE: return Nav::Right;  // arrows, d-pad
            case 0x0D:
            case 0xC3: return Nav::Enter;
            case 0x08:
            case 0x1B:
            case 0xC4: return Nav::Close;
            case 0x09:
            case 0x22:
            case 0xC7: return Nav::NextTab;  // RB
            case 0x21:
            case 0xC8: return Nav::PrevTab;  // LB
            case 0x2E:
            case 0xC5: return Nav::Default;
            default: return Nav::None;
        }
    }
    Did key(int vk, bool down, cfg::Config& c) {
        const Nav n = nav(vk);
        if (!down) {
            if (n == held_) held_ = Nav::None;
            return {};
        }
        if (!open) return {};
        if (listening) return listen(vk, c);
        if (n == Nav::Up || n == Nav::Down || n == Nav::Left || n == Nav::Right) {
            held_ = n;
            next_ = 0.38;
            times_ = 0;
        }
        return press(n, c, 1);
    }
    // Held arrows repeat, sliders faster the longer you hold.
    Did tick(double dt, cfg::Config& c) {
        noteFor -= dt;
        if (!open || held_ == Nav::None || (next_ -= dt) > 0) return {};
        const bool side = held_ == Nav::Left || held_ == Nav::Right;
        if (side && at().kind != Kind::Slider && !manyNames(at())) return {};  // switches don't flutter
        next_ = !side ? 0.11 : at().kind == Kind::Slider ? 0.06 : 0.16;
        ++times_;  // names need a moment to read
        return press(held_, c, side && times_ > 14 ? 2 : 1, true);
    }

    void draw(const cfg::Config& c, double W, double H, const char* version, bool inHeli, bool hovering) {
        ops.clear();
        W_ = W;
        H_ = H;
        S_ = std::min(H, W * 0.75);
        const std::vector<int> list = rows(tab);
        const double w = 0.74, x = -w / 2, line = 0.0365, top = -0.335, first = top + 0.128,
                     foot = first + kLines * line + 0.012, h = foot + 0.112 - top;
        rect(x, top, w, h, 0x17151CEB);
        rect(x, top, w, 0.003, hud::kMint);
        text("AVIator", x + 0.024, top + 0.036, 0.030, hud::kInk, 0);
        text(version, x + 0.156, top + 0.0385, 0.016, hud::kDim, 0);
        text(!inHeli    ? "Not in a helicopter: changes count from your next flight"
             : hovering ? "Hovering until you close the menu"
                        : "Changes apply at once",
             x + w - 0.024, top + 0.037, 0.016, hud::kDim, 2);
        for (int i = 0; i < cfg::kTabs; ++i) {
            const double tw = (w - 0.048) / int(cfg::kTabs), tx = x + 0.024 + tw * i;
            text(cfg::kTabNames[i], tx + tw / 2, top + 0.082, 0.0132, i == tab ? hud::kMint : 0xE9F5F0B0);
            rect(tx, top + 0.101, tw, i == tab ? 0.0028 : 0.0012, i == tab ? hud::kMint : 0xE9F5F030);
        }
        const int n = int(list.size()), from = std::clamp(row - kLines / 2, 0, std::max(0, n - kLines));
        if (n > kLines) {  // where you are in the list
            const double all = kLines * line;
            rect(x + w - 0.009, first, 0.003, all, 0xE9F5F020);
            rect(x + w - 0.009, first + all * from / n, 0.003, all * kLines / n, 0xE9F5F080);
        }
        for (int i = from; i < std::min(n, from + kLines); ++i) {
            const cfg::Item& t = kItems[list[size_t(i)]];
            const double y = first + line * (i - from + 0.5), right = x + w - 0.036;
            const bool sel = i == row, dead = idle(t.id, c);
            if (sel) {
                rect(x + 0.012, y - line / 2, w - 0.024, line, 0x6BE3CC2E);
                rect(x + 0.012, y - line / 2, 0.003, line, hud::kMint);
            }
            const uint32_t ink = dead ? 0xE9F5F066 : hud::kInk, val = dead ? 0xE9F5F066 : sel ? hud::kMint : hud::kInk;
            text(cfg::named(t.label, c), x + 0.032, y, 0.0195, ink, 0);
            if (cfg::isSound(t.id))
                text(cfg::kGroups[cfg::soundOf(t.id).group].name, x + 0.37, y, 0.0165, dead ? 0xE9F5F066 : hud::kDim,
                     0);
            const double v = t.id == cfg::Preset ? c.preset() : c[t.id];
            if (t.kind == Kind::Slider) {
                const double bx = x + 0.37, bw = 0.225, f = clamp((v - t.lo) / (t.hi - t.lo), 0, 1),
                             d = (t.def - t.lo) / (t.hi - t.lo);
                rect(bx, y - 0.0025, bw, 0.005, 0xE9F5F030);
                rect(bx, y - 0.0025, bw * f, 0.005, val);
                rect(bx + bw * d - 0.0008, y - 0.0075, 0.0016, 0.015, 0xE9F5F080);  // the default
                rect(bx + bw * f - 0.003, y - 0.0095, 0.006, 0.019, val);
                text(cfg::valueText(t, v), right, y, 0.0185, val, 2);
            } else if (t.kind == Kind::Toggle) {
                const bool on = v > 0.5;
                const double bw = 0.040, bx = right - bw;
                rect(bx, y - 0.0095, bw, 0.019, on ? (dead ? 0x6BE3CC50 : 0x6BE3CCB0) : 0xE9F5F030);
                rect(on ? right - 0.0175 : bx + 0.0025, y - 0.007, 0.015, 0.014, on || sel ? hud::kInk : 0xE9F5F0B0);
                text(on ? "On" : "Off", bx - 0.014, y, 0.0185, val, 2);
            } else {
                std::string s = sel && listening ? "Press a key" : cfg::valueText(t, v);
                if (sel && t.kind == Kind::Choice) s = "\xE2\x80\xB9  " + s + "  \xE2\x80\xBA";
                text(s, right, y, 0.0185, sel && listening ? hud::kAmber : val, 2);
            }
        }
        rect(x + 0.024, foot, w - 0.048, 0.0012, 0xE9F5F030);
        const cfg::Item& t = at();
        const int p = c.preset();
        const char *a = t.help, *b = t.help2;
        if (t.id == cfg::Preset) {
            a = p < cfg::kBuiltIn ? cfg::kPresets[p].help
                : p == cfg::kMine ? "The flight settings you saved."
                                  : "Your own mix of the settings below.";
            b = p < cfg::kBuiltIn ? cfg::kPresets[p].help2
                : p == cfg::kMine ? ""
                                  : "Save it as My preset at the bottom of this page if you want to keep it.";
        }
        if (listening)
            a = c.padInUse ? "Press the new key on the keyboard." : "Press the new key.",
            b = t.id == cfg::MenuKey ? "{esc}: leave it as it is." : "{esc}: leave it as it is. {del}: no key.";
        if (noteFor > 0) {
            text(note, x + 0.032, foot + 0.024, 0.0178, hud::kAmber, 0);
        } else {
            text(cfg::named(a, c), x + 0.032, foot + 0.024, 0.0178, hud::kInk, 0);
            if (b && *b) text(cfg::named(b, c), x + 0.032, foot + 0.047, 0.0178, hud::kInk, 0);
        }
        text(c.padInUse ? "D-pad  choose and change      A  select      LB / RB  page      X  default      B  close"
                        : "Up / Down  choose      Left / Right  change      Tab  next page      Delete  default      "
                          "Esc  close",
             0, foot + 0.087, 0.0150, hud::kDim);
    }

private:
    static bool manyNames(const cfg::Item& t) {  // too many to press through one by one
        return t.kind == Kind::Choice && t.hi - t.lo >= 10;
    }
    Nav held_ = Nav::None;
    double next_ = 0;
    int times_ = 0;
    double W_ = 1920, H_ = 1080, S_ = 1080;

    // Has no effect right now: shown pale, but still yours to change.
    static bool idle(Id i, const cfg::Config& c) {
        for (Id p : cfg::kPhysics)
            if (i == p && i != cfg::Enabled && !c.on(cfg::Enabled)) return true;
        if (cfg::isSound(i)) {
            const cfg::GroupInfo& g = cfg::kGroups[cfg::soundOf(i).group];
            return !c.on(cfg::Voice) || c[g.master] < g.least || (g.master == cfg::VoiceScore && !c.on(cfg::HudScore));
        }
        switch (i) {
            case cfg::LeverSpeed: return !c.on(cfg::Collective);
            case cfg::PadPedals:
            case cfg::PadCurve: return !c.on(cfg::PadRead);
            case cfg::HudScale:
            case cfg::HudShade:
            case cfg::HudRate:
            case cfg::HudWarnings: return !c.n(cfg::Hud);
            case cfg::VoiceScore: return !c.on(cfg::Voice) || !c.on(cfg::HudScore);
            case cfg::Volume:
            case cfg::VoiceWarnings:
            case cfg::VoiceHeights:
            case cfg::CheckHeight:
            case cfg::VoiceHover:
            case cfg::Horn:
            case cfg::TestVoice: return !c.on(cfg::Voice);
            case cfg::FuelBurn:
                if (!c.on(cfg::Fuel) || c.gameTank) return true;
                [[fallthrough]];
            case cfg::CameraShake:
            case cfg::PadShake:
            case cfg::ManualStart:
            case cfg::MenuHover:
            case cfg::TestFail:
            case cfg::RandomFail:
            case cfg::Fuel:
            case cfg::Heat:
            case cfg::Wind:
            case cfg::Rain:
            case cfg::ThinAir:
            case cfg::Birds:
            case cfg::BattleDamage: return !c.on(cfg::Enabled);
            default: return false;
        }
    }
    void say(const char* s) {
        note = s;
        noteFor = 4;
    }
    Did listen(int vk, cfg::Config& c) {
        const Id id = at().id;
        Did d;
        if (vk == 0x1B || vk == 0xC4) {
            listening = false;
            return d;
        }
        if ((vk == 0x2E || vk == 0xC5) && id != cfg::MenuKey) {  // Delete, X
            c.v[id] = 0;
            listening = false;
            d.changed = true;
            return d;
        }
        if (const char* no = cfg::keyRefused(vk, c, id)) {  // still listening
            say(no);
            return d;
        }
        c.set(id, vk);
        listening = false;
        noteFor = 0;
        d.changed = true;
        return d;
    }
    Did press(Nav n, cfg::Config& c, int steps, bool repeated = false) {
        Did d;
        const std::vector<int> list = rows(tab);
        const cfg::Item& t = at();
        if (n != Nav::None) noteFor = 0;
        switch (n) {
            case Nav::Up:
                if (row > 0)
                    --row;
                else if (!repeated)
                    row = int(list.size()) - 1;
                break;
            case Nav::Down:
                if (row + 1 < int(list.size()))
                    ++row;
                else if (!repeated)
                    row = 0;
                break;
            case Nav::NextTab:
                tab = (tab + 1) % cfg::kTabs;
                row = 0;
                break;
            case Nav::PrevTab:
                tab = (tab + cfg::kTabs - 1) % cfg::kTabs;
                row = 0;
                break;
            case Nav::Close:
            case Nav::Back:
                show(false);
                d.closed = true;
                break;
            case Nav::Default:
                if (t.id == cfg::Preset)
                    c.usePreset(3);
                else if (cfg::isPadJob(t.id) && cfg::padTaken(c, t.id, int(t.def))) {
                    say("Another AVIator function already uses that button.");
                    break;
                } else if (t.kind != Kind::Action)
                    c.v[t.id] = t.def;
                else
                    break;
                d.changed = true;
                break;
            case Nav::Left:
            case Nav::Right:
            case Nav::Enter: {
                const int dir = n == Nav::Left ? -1 : 1;
                if (t.kind == Kind::Action) {
                    if (n != Nav::Enter) break;
                    if (t.id == cfg::SavePreset) {
                        c.saveMine();
                        d.save = d.changed = true;
                        say("Saved as My preset.");
                    } else if (t.id == cfg::ResetAll) {
                        cfg::Config f;
                        std::copy(std::begin(c.mine), std::end(c.mine), f.mine);
                        f.hasMine = c.hasMine;
                        c = f;
                        d.reset = d.changed = true;
                        say("All settings are back to their defaults.");
                    } else
                        d.sample = "on_path";
                    break;
                }
                if (t.kind == Kind::Key) {
                    if (n == Nav::Enter) {
                        listening = true;
                        held_ = Nav::None;
                    }
                    break;
                }
                if (t.kind == Kind::Toggle) {
                    c.v[t.id] = n == Nav::Enter ? !c.on(t.id) : n == Nav::Right;
                    d.changed = true;
                    if (cfg::isSound(t.id) && c.on(t.id)) d.sample = cfg::sampleOf(cfg::soundOf(t.id));
                    break;
                }
                if (t.id ==
                    cfg::Preset) {  // from a mix of your own it goes on from the ends; "Custom" itself can't be picked
                    const int have = c.hasMine ? cfg::kMine + 1 : cfg::kBuiltIn;
                    int p = c.preset();
                    p = p == cfg::kCustom ? (dir > 0 ? 1 : have - 1) : (p + dir + have) % have;
                    c.usePreset(p);
                    d.changed = true;
                    break;
                }
                if (t.kind == Kind::Choice) {  // round and round, but a held key stops at the ends
                    const int k = int(t.hi) + 1;
                    int to = c.n(t.id) + dir;
                    if (cfg::isPadJob(t.id))
                        while (cfg::padTaken(c, t.id, (to + k) % k)) to = (to + k) % k + dir;  // "None" never is
                    if (repeated && (to < 0 || to >= k)) break;
                    c.v[t.id] = (to + k) % k;
                    d.changed = true;
                    break;
                }
                if (n == Nav::Enter) break;
                const double was = c[t.id];
                c.set(t.id, std::round((was + dir * steps * t.step) / t.step) *
                                t.step);  // onto the grid, also from a value typed into the ini
                d.changed = c[t.id] != was;
                if (t.id == cfg::Volume && !repeated) d.sample = "h20";
                if (t.id == cfg::SwitchVolume && !repeated) d.sample = "sw_battery_on";
                break;
            }
            default: break;
        }
        return d;
    }
    // Positions in window heights from the middle.
    void rect(double x, double y, double w, double h, uint32_t c) {
        const double a = std::round(W_ / 2 + x * S_), b = std::round(H_ / 2 + y * S_),
                     e = std::max(a + 1, std::round(W_ / 2 + (x + w) * S_)),
                     f = std::max(b + 1, std::round(H_ / 2 + (y + h) * S_));
        ops.push_back({false, float(a / W_), float(b / H_), float((e - a) / W_), float((f - b) / H_), c, 0, {}});
    }
    void text(const std::string& s, double x, double y, double size, uint32_t c, int align = 1) {
        if (!s.empty())
            ops.push_back({true, float((W_ / 2 + x * S_) / W_), float((H_ / 2 + (y - 0.73 * size) * S_) / H_), 0,
                           float(size * S_ / H_), c, align, s});
    }
};
}  // namespace menu
