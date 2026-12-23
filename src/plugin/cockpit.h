// The instruments and advisors on board: from what the helicopter does to what the display shows and the voice says.
#pragma once
#include <windows.h>
#include "advisors/autorot.h"
#include "advisors/guide.h"
#include "advisors/traffic.h"
#include "audio/speaker.h"
#include "display/hud.h"
#include "flight/control.h"
#include "game/airspace.h"
#include "game/scanner.h"
#include "settings/settings.h"
#include "systems/cold_start.h"
#include "systems/failures.h"

class Cockpit {
public:
    Cockpit(const cfg::Config& c, const fl::Pilot& p, const Failures& f, game::Scanner& s, Speaker& v)
        : cfg_(c), pilot_(p), failures_(f), scanner_(s), speaker_(v) {}

    void init();
    // Into a helicopter. same: the one you just got out of, its rotor may still be turning.
    void enter(const fl::Heli& h, game::Ent vehicle, bool same);
    void heldInPlace() { judge_.reset(); }
    // Once a frame. rest: the origin's height when it stands on its skids.
    hud::Data tick(const fl::Sense& s, fl::V3 pos, double rest, const ColdStart& start);

private:
    const cfg::Config& cfg_;
    const fl::Pilot& pilot_;
    const Failures& failures_;
    game::Scanner& scanner_;
    Speaker& speaker_;

    guide::Spot spot_;
    guide::Guide guide_;
    guide::Judge judge_;
    guide::Voice voice_;
    guide::Spool spool_;
    guide::RotorTone tone_;
    hud::Warner warner_;
    autorot::Coach coach_;
    traffic::Tcas tcas_;
    Airspace air_;

    game::Ent vehicle_;
    const fl::Heli* heli_ = nullptr;
    double time_ = 0, sinceGlide_ = 99;
    DWORD nextWaypoint_ = 0, nextLook_ = 0;

    void readState(hud::Data& d, const fl::Sense& s, double rest, const ColdStart& start);
    void findSpot(hud::Data& d);
    void coachGlide(hud::Data& d, const fl::Sense& s);
    void guideDown(hud::Data& d, const fl::Sense& s, double rest, bool airborne);
    void judgeLanding(hud::Data& d, const fl::Sense& s);
    void watchTraffic(hud::Data& d, const fl::Sense& s, bool airborne);
    void warn(hud::Data& d, const fl::Sense& s, bool airborne);
};
