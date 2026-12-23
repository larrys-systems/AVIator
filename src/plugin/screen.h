// Puts the flight display and the menu on the screen.
#pragma once
#include "display/hud.h"
#include "display/hud_glass.h"
#include "display/menu.h"
#include "settings/settings.h"

class Screen {
public:
    explicit Screen(const cfg::Config& c) : cfg_(c) {}
    // Worked out hud_rate times a second, sent every frame: ViceHook doesn't paint an unchanged list again.
    void draw(const hud::Data& d, const hud::Radar& radar);
    void draw(menu::Menu& m, bool inHeli, bool hovering);

private:
    const cfg::Config& cfg_;
    hud::Hud simple_;  // two styles, one at a time
    hud::Glass glass_;
    double last_ = -1;
    int mode_ = 0;
    int pictures_[hud::kImageSizes][hud::kImgs] = {};  // 0 not asked yet, else ViceHook's number + 1, -1 missing

    int picture(int img, int size);
    void paint(const hud::Op& o, int size);
};
