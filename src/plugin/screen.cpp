#include "plugin/screen.h"
#include <algorithm>
#include "game/vicehook.h"
#include "game/window.h"
#include "settings/store.h"
#include "version.h"

namespace {

// The size to draw for. False: too small to be worth it.
bool windowSize(RECT& c) {
    c = {0, 0, 1920, 1080};
    if (HWND w = game::gameWindow()) GetClientRect(w, &c);
    return c.right >= 200 && c.bottom >= 200;
}
uint32_t withAlpha(uint32_t colour, uint32_t alpha) {
    return (colour & 0xFFFFFF00) | alpha;
}

}  // namespace

// The pictures in AVIator\images are known to ViceHook from their first use on. Without them the display stays readable.
int Screen::picture(int img, int size) {
    int& id = pictures_[size][img];
    if (!id) {
        const std::wstring& folder = SettingsStore::folder();
        char dir[MAX_PATH * 6] = "";
        const int n =
            WideCharToMultiByte(CP_UTF8, 0, folder.c_str(), int(folder.size()), dir, sizeof dir - 1, nullptr, nullptr);
        dir[std::max(n, 0)] = 0;
        const std::string file =
            std::string(dir) + "images\\" + hud::kImages[img].name + "_" + std::to_string(size) + ".png";
        const int got = createTexture(file.c_str());
        id = got < 0 ? -1 : got + 1;
        if (got < 0) game::log("display: no %s", file.c_str());
    }
    return id < 0 ? -1 : id - 1;
}

void Screen::paint(const hud::Op& o, int size) {
    if (o.text) return drawText(o.str.c_str(), o.x, o.y, o.h, o.rgba, o.align);
    if (o.img < 0) return drawRect(o.x, o.y, o.w, o.h, o.rgba);
    const uint32_t alpha = o.rgba & 0xFF;
    const int id = picture(o.img, size);
    if (id >= 0) return drawImage(id, o.x, o.y, o.w, o.h, alpha / 255.0f);
    // The picture is missing: a plain rectangle where something has to be behind the text.
    const bool pill = o.img == hud::PillMint || o.img == hud::PillAmber;
    const bool backing = o.img == hud::BezelLeft || o.img == hud::BezelRight || o.img == hud::Disc ||
                         o.img == hud::Band || o.img == hud::Stick || (o.img >= hud::CueMint && o.img <= hud::CueRed);
    if (pill)
        drawRect(o.x, o.y, o.w, o.h, withAlpha(o.img == hud::PillMint ? hud::kMint : hud::kAmber, alpha));
    else if (backing)
        drawRect(o.x, o.y, o.w, o.h, withAlpha(hud::kCoal, alpha * 2 / 3));
}

void Screen::draw(const hud::Data& d, const hud::Radar& radar) {
    const int panels = cfg_.n(cfg::Hud);
    if (!panels) return;
    const bool real = cfg_.n(cfg::HudStyle) == 0, both = panels == 2;
    hud::Hud& h = real ? static_cast<hud::Hud&>(glass_) : simple_;
    const int mode = panels + 4 * cfg_.n(cfg::HudStyle) + 8 * cfg_.n(cfg::HudUnits);
    if (d.time - last_ >= 1.0 / cfg_[cfg::HudRate] - 0.004 || mode_ != mode) {
        last_ = d.time;
        mode_ = mode;
        RECT c;
        if (!windowSize(c)) return;
        h.shade = cfg_[cfg::HudShade];
        h.showAlerts = cfg_.on(cfg::HudWarnings);
        if (real) {
            glass_.knots = cfg_.on(cfg::HudUnits);
            glass_.draw(d, radar, c.right, c.bottom, cfg_[cfg::HudScale], both);
        } else
            simple_.draw(d, radar, c.right, c.bottom, cfg_[cfg::HudScale], both);
    }
    for (const hud::Op& o : h.ops) paint(o, h.imageSize);
}

void Screen::draw(menu::Menu& m, bool inHeli, bool hovering) {
    RECT c;
    if (!m.open || !windowSize(c)) return;
    m.draw(cfg_, c.right, c.bottom, kVersion, inHeli, hovering);
    for (const hud::Op& o : m.ops) paint(o, 0);  // rectangles and text only
}
