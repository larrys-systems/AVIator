// Every setting in one table: the ini file, the menu and the defaults all come from here. No game code.
#pragma once
#include <array>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <iterator>
#include <string>
#include <string_view>
#include "flight/flight.h"
#include "systems/systems.h"

namespace cfg {

enum Id : int {
    Preset,
    Collective,
    LeverSpeed,
    Assist,
    Level,
    Agility,
    Weight,
    Power,
    Drag,
    Turbulence,
    Vortex,
    TailSpin,
    GroundEffect,
    SavePreset,
    Cyclic,
    Pedals,
    Deadzone,
    InvertPitch,
    InvertRoll,
    InvertYaw,
    Hud,
    HudUnits,
    HudScale,
    HudShade,
    HudRate,
    HudWarnings,
    HudScore,
    Radar,
    Voice,
    Volume,
    VoiceWarnings,
    VoiceHeights,
    CheckHeight,
    VoiceScore,
    VoiceHover,
    Horn,
    TestVoice,
    Enabled,
    Guidance,
    Autorot,
    Traffic,
    ProtectEngine,
    MenuHover,
    DebugLog,
    TestFail,
    RandomFail,
    Fuel,
    FuelBurn,
    Heat,
    Wind,
    Rain,
    ThinAir,
    Birds,
    BattleDamage,
    MenuKey,
    ToggleKey,
    HudKey,
    HoverKey,
    TestKey,
    PracticeKey,
    ResetAll,
    kFirstSound  // from here on: one switch for each of kSounds
};
enum Tab { Flight, Controls, Display, Sound, Sounds, Features, Failures, Keys, kTabs };
constexpr const char* kTabNames[] = {"FLIGHT", "CONTROLS", "DISPLAY",  "VOICE",
                                     "SOUNDS", "FEATURES", "FAILURES", "KEYS"};
enum class Kind { Toggle, Choice, Slider, Key, Action };

// The failures as a choice, "Off|Tail rotor broken|...", put together from the one list there is, so the menu can't
// name the wrong one.
constexpr size_t faultChars() {  // with a '|' or the end after each
    size_t n = 0;
    for (const char* s : sys::kFaultNames) {
        while (*s++) ++n;
        ++n;
    }
    return n;
}
constexpr auto kFaultChoice = [] {
    std::array<char, faultChars()> a{};
    size_t n = 0;
    for (const char* s : sys::kFaultNames) {
        if (n) a[n++] = '|';
        while (*s) a[n++] = *s++;
    }
    return a;
}();

// ---- every sound with a switch of its own. The key is "sound_" and the name of the wav file ----
enum SoundGroup { Warn, Chimes, Check, Tones, Heights, Landing, Rating, EngineOut, Aircraft, Hover };
struct GroupInfo {
    const char* name;
    Id master;     // the setting that decides about the whole group
    double least;  // which has to be at least this
    const char* help;
};
constexpr GroupInfo kGroups[] = {
    {"Warnings", VoiceWarnings, 1, "Off: silent, without its chime too. Needs Warnings (Voice)."},
    {"Chimes", VoiceWarnings, 1, "Played before a failure warning. Needs Warnings (Voice)."},
    {"Check height", CheckHeight, 1, "The height is set under Voice. The chime comes before the words."},
    {"Rotor tones", Horn, 1, "Needs Rotor speed tones (Voice)."},
    {"Heights", VoiceHeights, 1, "Height above the ground. Needs Heights (Voice)."},
    {"Landing guidance", Guidance, 2, "Needs Landing guidance: Shown and spoken (Features)."},
    {"Landing rating", VoiceScore, 1, "Needs Landing rating (Voice)."},
    {"Engine-out help", Autorot, 2, "Needs Engine-out help: Shown and spoken (Features)."},
    {"Traffic", Traffic, 2, "Needs Traffic warnings: Shown and spoken (Features)."},
    {"Auto hover", VoiceHover, 1, "Needs Auto hover (Voice)."},
};
struct SoundInfo {
    const char *key, *label;
    SoundGroup group;
    constexpr const char* clip() const { return key + 6; }
};
constexpr SoundInfo kSounds[] = {
    {"sound_pull_up", "Pull up", Warn},
    {"sound_engine_failure", "Engine failure", Warn},
    {"sound_engine_fire", "Engine fire", Warn},
    {"sound_fuel_out", "Out of fuel", Warn},
    {"sound_tail_rotor", "Tail rotor failure", Warn},
    {"sound_main_rotor", "Main rotor failure", Warn},
    {"sound_low_rotor", "Low rotor", Warn},
    {"sound_vortex_ring", "Vortex ring", Warn},
    {"sound_obstacle", "Obstacle ahead", Warn},
    {"sound_sink_rate", "Sink rate", Warn},
    {"sound_bank_angle", "Bank angle", Warn},
    {"sound_left_pedal", "Left pedal", Warn},
    {"sound_overspeed", "Overspeed", Warn},
    {"sound_bird_strike", "Bird strike", Warn},
    {"sound_gearbox", "Gearbox failure", Warn},
    {"sound_rotor_damage", "Rotor damage", Warn},
    {"sound_hydraulics", "Hydraulic failure", Warn},
    {"sound_engine_hot", "Engine hot", Warn},
    {"sound_low_power", "Low power", Warn},
    {"sound_fuel_leak", "Fuel leak", Warn},
    {"sound_fuel_low", "Fuel low", Warn},
    {"sound_pedals_stuck", "Pedals stuck", Warn},
    {"sound_ice", "Ice on the rotor", Warn},
    {"sound_chime_warning", "Red warning chime", Chimes},
    {"sound_chime_caution", "Amber warning chime", Chimes},
    {"sound_check_height", "Check height", Check},
    {"sound_chime_height", "Check height chime", Check},
    {"sound_rotor_horn", "Rotor too slow", Tones},
    {"sound_rotor_high", "Rotor too fast", Tones},
    {"sound_h200", "200 metres", Heights},
    {"sound_h100", "100 metres", Heights},
    {"sound_h50", "50 metres", Heights},
    {"sound_h30", "30 metres", Heights},
    {"sound_h20", "20 metres", Heights},
    {"sound_h10", "10 metres", Heights},
    {"sound_h5", "5 metres", Heights},
    {"sound_h3", "3 metres", Heights},
    {"sound_h2", "2 metres", Heights},
    {"sound_h1", "1 metre", Heights},
    {"sound_turn_left", "Turn left", Landing},
    {"sound_turn_right", "Turn right", Landing},
    {"sound_slow_down", "Slow down", Landing},
    {"sound_descend", "Descend", Landing},
    {"sound_hold_height", "Hold height", Landing},
    {"sound_climb", "Climb", Landing},
    {"sound_on_path", "On path", Landing},
    {"sound_forward", "Forward", Landing},
    {"sound_back", "Back", Landing},
    {"sound_left", "Left", Landing},
    {"sound_right", "Right", Landing},
    {"sound_stop_drift", "Stop drift", Landing},
    {"sound_over_spot", "Over the spot", Landing},
    {"sound_ease_down", "Ease down", Landing},
    {"sound_spot_water", "The spot is water", Landing},
    {"sound_spot_uneven", "The spot is uneven", Landing},
    {"sound_perfect_landing", "Perfect landing", Rating},
    {"sound_good_landing", "Good landing", Rating},
    {"sound_rough_landing", "Rough landing", Rating},
    {"sound_hard_landing", "Hard landing", Rating},
    {"sound_ar_lower", "Lower collective", EngineOut},
    {"sound_ar_nose_up", "Nose up", EngineOut},
    {"sound_ar_nose_down", "Nose down", EngineOut},
    {"sound_ar_flare", "Flare", EngineOut},
    {"sound_ar_level", "Level", EngineOut},
    {"sound_ar_pull", "Pull", EngineOut},
    {"sound_tfc", "Traffic, 3 o'clock", Aircraft},
    {"sound_tcas_climb", "Climb", Aircraft},
    {"sound_tcas_climb_now", "Climb now", Aircraft},
    {"sound_tcas_descend", "Descend", Aircraft},
    {"sound_tcas_descend_now", "Descend now", Aircraft},
    {"sound_tcas_level", "Level off", Aircraft},
    {"sound_tcas_clear", "Clear of conflict", Aircraft},
    {"sound_auto_hover", "Auto hover", Hover},
    {"sound_hover_off", "Hover off", Hover},
};
constexpr int kSoundCount = int(std::size(kSounds)), kCount = kFirstSound + kSoundCount;
constexpr bool isSound(Id i) {
    return i >= kFirstSound && i < kCount;
}
constexpr const SoundInfo& soundOf(Id i) {
    return kSounds[i - kFirstSound];
}
// What to play to hear it. Traffic has a clip for every direction, and one switch.
constexpr const char* sampleOf(const SoundInfo& s) {
    return std::string_view(s.clip()) == "tfc" ? "tfc_3" : s.clip();
}

// names: choices split by '|'. In the ini a choice is its number, except where "from" says at which number the list
// starts.
struct Item {
    Id id;
    const char *key, *label;
    Tab tab;
    Kind kind;
    double lo, hi, step, def;
    const char* names;
    const char *help, *help2;
};

constexpr Item kOwnItems[] = {
    {Preset, nullptr, "Preset", Flight, Kind::Choice, 0, 7, 1, 3,
     "GTA original|Arcade|Casual|Combat|Realistic|Real life|My preset|Custom", nullptr, nullptr},  // its help: kPresets
    {Collective, "collective_stays", "W / S", Flight, Kind::Choice, 0, 1, 1, 0, "Climb and sink|Power lever",
     "Climb and sink: let go and it holds its height.",
     "Power lever: stays where you leave it, like the real collective."},
    {LeverSpeed, "collective_speed", "Power lever speed", Flight, Kind::Slider, 0.2, 2, 0.1, 0.8, "%.1f",
     "How fast W and S move the power lever.", "Only matters with the power lever."},
    {Assist, "assist", "Trim help", Flight, Kind::Slider, 0, 1, 0.05, 0.8, "%",
     "Low: power swings the nose, it drifts sideways, the nose rises with speed.",
     "High: calm, and it flies banked turns round for you."},
    {Level, "auto_level", "Self-levelling", Flight, Kind::Slider, 0, 1, 0.05, 0, "%",
     "Levels the helicopter when you let go of the stick.", "0 %: it keeps its tilt, like a real one."},
    {Agility, "agility", "Agility", Flight, Kind::Slider, 0.3, 2.5, 0.05, 1, "%",
     "How quickly it answers the stick, and how far it turns for it.", ""},
    {Weight, "weight", "Weight", Flight, Kind::Slider, 0, 2, 0.05, 1, "%",
     "How heavy it feels in turns. 0 %: light and nimble. 100 %: its real mass.", "200 %: fully loaded."},
    {Power, "engine_power", "Engine power", Flight, Kind::Slider, 0.7, 2, 0.05, 1, "%",
     "More power climbs faster and pulls out of a dive sooner.", ""},
    {Drag, "drag", "Air resistance", Flight, Kind::Slider, 0.3, 3, 0.1, 1, "%", "Lower: faster, and it coasts further.",
     ""},
    {Turbulence, "turbulence", "Turbulence", Flight, Kind::Slider, 0, 3, 0.1, 0.3, "%", "Bumpy air. 0 %: still.", ""},
    {Vortex, "vortex_ring", "Vortex ring", Flight, Kind::Slider, 0, 2, 0.1, 1.0, "%",
     "Sink fast straight down and you fall in your own rotor wash. W won't save you.",
     "Push the nose forward to get out. 100 %: like real. 0 %: off."},
    {TailSpin, "tail_spin", "Tail rotor stall", Flight, Kind::Slider, 0, 2, 0.1, 1.0, "%",
     "Slow, at high power, wind from the left: the tail lets go and the nose spins right.",
     "Left pedal, less power, nose forward. 100 %: like real. 0 %: off."},
    {GroundEffect, "ground_effect", "Ground cushion", Flight, Kind::Slider, 0, 1.5, 0.1, 1, "%",
     "Extra lift close to the ground.", ""},
    {SavePreset, nullptr, "Save as My preset", Flight, Kind::Action, 0, 0, 0, 0, "Save",
     "Keeps the flight settings above as My preset.", ""},

    {Cyclic, "cyclic_sensitivity", "Stick sensitivity", Controls, Kind::Slider, 0.2, 3, 0.1, 1, "%",
     "How much tilt you get for the same press.", ""},
    {Pedals, "pedal_sensitivity", "Pedal sensitivity", Controls, Kind::Slider, 0.2, 3, 0.1, 1, "%",
     "How fast Q and E turn the nose.", ""},
    {Deadzone, "stick_deadzone", "Stick deadzone", Controls, Kind::Slider, 0, 0.5, 0.01, 0.08, "%",
     "Gamepad: how far the stick moves before anything happens.", "Raise it if the helicopter wanders by itself."},
    {InvertPitch, "invert_pitch", "Invert pitch", Controls, Kind::Toggle, 0, 1, 1, 0, nullptr,
     "Swaps nose up and nose down.", ""},
    {InvertRoll, "invert_roll", "Invert roll", Controls, Kind::Toggle, 0, 1, 1, 0, nullptr,
     "Swaps rolling left and right.", ""},
    {InvertYaw, "invert_yaw", "Invert pedals", Controls, Kind::Toggle, 0, 1, 1, 0, nullptr,
     "Swaps turning left and right.", ""},

    {Hud, "hud", "Flight display", Display, Kind::Choice, 0, 2, 1, 2, "Off|Left panel|Both panels",
     "Left panel: horizon, speed, height, compass, landing guidance.", "Right panel: radar, engine, your controls."},
    {HudUnits, "hud_units", "Units", Display, Kind::Choice, 0, 1, 1, 0, "km/h and metres|Knots and feet",
     "Knots and feet: as real pilots read them.", "The voice always counts in metres."},
    {HudScale, "hud_scale", "Size", Display, Kind::Slider, 0.5, 1.6, 0.05, 1, "%", "Size of the panels.", ""},
    {HudShade, "hud_background", "Panel background", Display, Kind::Slider, 0, 1.6, 0.1, 1, "%",
     "How dark the panels are behind the instruments.", ""},
    {HudRate, "hud_rate", "Redraws a second", Display, Kind::Slider, 5, 120, 5, 30, "%.0f",
     "Lower costs less performance.", ""},
    {HudWarnings, "hud_warnings", "Warnings on screen", Display, Kind::Toggle, 0, 1, 1, 1, nullptr,
     "PULL UP, ENGINE OUT and so on, in the upper middle.", ""},
    {HudScore, "landing_score", "Landing score", Display, Kind::Toggle, 0, 1, 1, 1, nullptr,
     "Rates each landing for softness, drift and distance to the waypoint.", ""},
    {Radar, "radar", "Radar", Display, Kind::Toggle, 0, 1, 1, 1, nullptr,
     "Finds walls and roofs. Off: no obstacle warnings, no height over roofs,",
     "and the landing guidance can't check the spot."},

    {Voice, "voice", "Cockpit sounds", Sound, Kind::Toggle, 0, 1, 1, 1, nullptr, "Everything below at once.", ""},
    {Volume, "voice_volume", "Volume", Sound, Kind::Slider, 0, 1, 0.05, 0.7, "%",
     "You hear a sample when you change it.", ""},
    {VoiceWarnings, "voice_warnings", "Warnings", Sound, Kind::Toggle, 0, 1, 1, 1, nullptr,
     "\"Pull up\", \"Sink rate\", \"Engine failure\" and so on.", ""},
    {VoiceHeights, "voice_heights", "Heights", Sound, Kind::Toggle, 0, 1, 1, 1, nullptr,
     "Counts down the metres above the ground: 200, 100, 50 ... 3, 2, 1.", ""},
    {CheckHeight, "check_height", "Check height", Sound, Kind::Slider, 0, 200, 5, 40, "%.0f m",
     "A chime and \"Check height\" when you sink through this height. 0 m: off.",
     "Silent while landing guidance or engine-out help leads you down."},
    {VoiceScore, "voice_score", "Landing rating", Sound, Kind::Toggle, 0, 1, 1, 1, nullptr,
     "\"Good landing\" after you touch down.", "Needs the landing score (Display)."},
    {VoiceHover, "voice_hover", "Auto hover", Sound, Kind::Toggle, 0, 1, 1, 1, nullptr,
     "Says when auto hover goes on and off.", ""},
    {Horn, "rotor_horn", "Rotor speed tones", Sound, Kind::Toggle, 0, 1, 1, 1, nullptr,
     "Slow falling tone: the rotor is too slow, lower the power.",
     "Fast rising tone: it is too fast, raise the power."},
    {TestVoice, nullptr, "Play a sample", Sound, Kind::Action, 0, 0, 0, 0, "Play",
     "Spoken landing directions are under Features: Landing guidance.", ""},

    {Enabled, "enabled", "AVIator physics", Features, Kind::Toggle, 0, 1, 1, 1, nullptr,
     "Off: the game flies the helicopter its own way.", "The displays and the voice stay."},
    {Guidance, "guidance", "Landing guidance", Features, Kind::Choice, 0, 2, 1, 2, "Off|Shown|Shown and spoken",
     "Leads you down to the map waypoint.", ""},
    {Autorot, "autorotation", "Engine-out help", Features, Kind::Choice, 0, 2, 1, 2, "Off|Shown|Shown and spoken",
     "Engine dead: tells you when to lower the collective, flare and pull,",
     "and the ring on the radar shows how far you get. It never steers."},
    {Traffic, "traffic", "Traffic warnings", Features, Kind::Choice, 0, 2, 1, 2, "Off|Shown|Shown and spoken",
     "Warns you of other aircraft that come too close.", ""},
    {ProtectEngine, "protect_engine", "Protect the engine", Features, Kind::Toggle, 0, 1, 1, 1, nullptr,
     "Holding S on the ground can't ruin the engine (a bug of the game).", "Crashes and gunfire still count."},
    {MenuHover, "menu_hover", "Hover while in this menu", Features, Kind::Toggle, 0, 1, 1, 1, nullptr,
     "Your keys don't reach the helicopter while the menu is open.",
     "On: it brakes and waits. Off: it flies on by itself."},
    {DebugLog, "debug_log", "Flight log", Features, Kind::Toggle, 0, 1, 1, 0, nullptr,
     "Writes flight data to ViceHook.log twice a second.", "Helps to find out what went wrong."},

    {TestFail, nullptr, "Test a failure", Failures, Kind::Choice, 0, sys::kFaults - 1, 1, 0, kFaultChoice.data(),
     "Starts when you close this menu, and stops when you choose Off.",
     "In flight, its key (see Keys) goes through them at once. Not saved."},
    {RandomFail, "random_failures", "Random failures", Failures, Kind::Choice, 0, 3, 1, 0, "Off|Rare|Sometimes|Often",
     "Something breaks every 30, 12 or 4 minutes of flying, on average.",
     "Land and stand still for 8 seconds: that repairs it."},
    {Fuel, "fuel", "Fuel", Failures, Kind::Toggle, 0, 1, 1, 1, nullptr,
     "The game's own tank, on the panel: weight, warnings, leaks. Empty: the engine stops.",
     "Standing on the ground fills it up. Off: the tank never runs dry."},
    {FuelBurn, "fuel_burn", "Fuel use", Failures, Kind::Slider, 1, 30, 1, 10, "%.0f x",
     "How many times faster than real the fuel runs out.",
     "Only where the game's own tank can't be read. Otherwise the game decides."},
    {Heat, "engine_heat", "Engine temperature", Failures, Kind::Toggle, 0, 1, 1, 1, nullptr,
     "Too much power for too long overheats the engine and damages it.", ""},
    {Wind, "wind", "Wind", Failures, Kind::Slider, 0, 2, 0.1, 1, "%",
     "How much the wind pushes you around. It follows the weather.", "0 %: no wind."},
    {Rain, "rain_ice", "Rain and ice", Failures, Kind::Toggle, 0, 1, 1, 1, nullptr, "Rain and ice cost lift.", ""},
    {ThinAir, "thin_air", "Thin air at height", Failures, Kind::Slider, 0, 5, 0.5, 1, "%",
     "High up the rotor and the engine have less air to work with.", "100 %: like real. 500 %: five times as strong."},
    {Birds, "birds", "Birds", Failures, Kind::Toggle, 0, 1, 1, 1, nullptr,
     "A bird that flies into your rotor can break something.", ""},
    {BattleDamage, "battle_damage", "Battle damage", Failures, Kind::Toggle, 0, 1, 1, 1, nullptr,
     "Gunfire and explosions that hit the helicopter can break something.",
     "The harder the hit, the likelier. Land and stand still for 8 seconds: that repairs it."},

    {MenuKey, "menu_key", "This menu", Keys, Kind::Key, 0, 255, 1, 0x70, nullptr, "Enter, then press the new key.", ""},
    {ToggleKey, "toggle_key", "AVIator physics on / off", Keys, Kind::Key, 0, 255, 1, 0x72, nullptr,
     "Enter, then press the new key. Delete: no key.", ""},
    {HudKey, "hud_key", "Switch the display", Keys, Kind::Key, 0, 255, 1, 0x71, nullptr,
     "Enter, then press the new key. Delete: no key.", ""},
    {HoverKey, "hover_key", "Auto hover", Keys, Kind::Key, 0, 255, 1, 'B', nullptr,
     "Enter, then press the new key. Delete: no key.",
     "Brakes to a stop and stays over the spot until you press it again."},
    {TestKey, "test_key", "Test a failure", Keys, Kind::Key, 0, 255, 1, 0x23, nullptr,
     "In flight: starts the next failure in the list, or repairs the one you test.",
     "Enter, then press the new key. Delete: no key."},
    {PracticeKey, "practice_key", "Practise an engine failure", Keys, Kind::Key, 0, 255, 1, 0x24, nullptr,
     "In flight, 80 m up or more: the engine quits. Land, and it's repaired. Again: stops it.",
     "Enter, then press the new key. Delete: no key."},
    {ResetAll, nullptr, "Reset everything", Keys, Kind::Action, 0, 0, 0, 0, "Reset",
     "All settings on all pages back to their defaults. My preset stays.", ""},
};
static_assert(std::size(kOwnItems) == kFirstSound);
constexpr auto kItems = [] {
    std::array<Item, kCount> a{};
    for (int i = 0; i < kFirstSound; ++i) a[i] = kOwnItems[i];
    for (int i = kFirstSound; i < kCount; ++i) {
        const SoundInfo& s = soundOf(Id(i));
        a[i] = {Id(i), s.key, s.label, Sounds,  Kind::Toggle,          0,
                1,     1,     1,       nullptr, kGroups[s.group].help, "You hear it when you switch it on."};
    }
    return a;
}();
constexpr bool inOrder() {
    for (int i = 0; i < kCount; ++i)
        if (kItems[i].id != i) return false;
    return true;
}
static_assert(inOrder(), "kItems must follow Id");

// ---- presets: only what decides how it flies. Sensitivity, inversion and keys are yours and stay ----
constexpr Id kPhysics[] = {Enabled, Collective, LeverSpeed, Assist, Level,    Agility,     Weight,
                           Power,   Drag,       Turbulence, Vortex, TailSpin, GroundEffect};
constexpr int kPhysicsCount = int(std::size(kPhysics)), kBuiltIn = 6, kMine = 6, kCustom = 7;
struct PresetInfo {
    double v[kPhysicsCount];
    const char *help, *help2;
};
constexpr PresetInfo kPresets[kBuiltIn] = {
    //  on lever speed assist level agil  weight power drag turb vortex tail ground
    {{0, 0, 0.8, 0.80, 0.00, 1.00, 1.00, 1.00, 1.0, 0.3, 1.0, 1.0, 1.0},
     "The game's own helicopter physics, auto hover included.",
     "The display, voice and landing guidance still work."},
    {{1, 0, 0.8, 1.00, 1.00, 1.60, 0.20, 1.40, 1.3, 0.0, 0.0, 0.0, 1.0},
     "Light, strong and quick. Levels itself when you let go.",
     "Nothing in the air can surprise you."},
    {{1, 0, 0.8, 1.00, 0.35, 1.20, 0.60, 1.20, 1.0, 0.1, 0.2, 0.3, 1.0},
     "Some weight and momentum, and it slowly levels itself.",
     "A good start if Combat is too much."},
    {{1, 0, 0.8, 0.80, 0.00, 1.00, 1.00, 1.00, 1.0, 0.3, 1.0, 1.0, 1.0},
     "The default. Real mass, keeps its tilt, W and S stay easy.",
     "Made for hard turns and combat landings."},
    {{1, 1, 0.8, 0.60, 0.00, 0.90, 1.10, 1.00, 1.0, 0.6, 1.0, 1.0, 1.0},
     "Like Combat, but W and S move a real power lever.",
     "The nose swings when you change power."},
    {{1, 1, 0.6, 0.15, 0.00, 0.80, 1.25, 1.00, 1.0, 1.0, 1.0, 1.0, 1.0},
     "Almost no help: power, speed and wind all push it around,",
     "and you hold it steady yourself. Hard to fly on a keyboard."},
};

struct Config {
    double v[kCount], mine[kPhysicsCount];
    bool hasMine = false;
    bool gameTank =
        false;  // not a setting: the game's own fuel tank can be read, so how fast it empties isn't ours to say
    Config() {
        for (const Item& i : kItems) v[i.id] = i.def;
        for (int i = 0; i < kPhysicsCount; ++i) mine[i] = kPresets[3].v[i];
    }
    double operator[](Id i) const { return v[i]; }
    bool on(Id i) const { return v[i] > 0.5; }
    int n(Id i) const { return int(std::lround(v[i])); }
    // The switch of a single sound, by the name of its clip.
    bool sound(std::string_view clip) const {
        if (clip.substr(0, 4) == "tfc_") clip = "tfc";
        for (int i = 0; i < kSoundCount; ++i)
            if (clip == kSounds[i].clip()) return on(Id(kFirstSound + i));
        return true;
    }
    // Keeps a value in range and on whole numbers where only those make sense.
    void set(Id i, double x) {
        const Item& t = kItems[i];
        if (!std::isfinite(x)) x = t.def;
        x = fl::clamp(x, t.lo, t.hi);
        v[i] = t.kind == Kind::Slider ? x : std::round(x);
    }
    bool same(const double* p) const {
        for (int i = 0; i < kPhysicsCount; ++i)
            if (kPhysics[i] != LeverSpeed || on(Collective))
                if (std::fabs(v[kPhysics[i]] - p[i]) > 0.004) return false;
        return true;
    }
    int preset() const {  // which one the values are
        if (!on(Enabled)) return 0;
        for (int i = 1; i < kBuiltIn; ++i)
            if (same(kPresets[i].v)) return i;
        return hasMine && same(mine) ? kMine : kCustom;
    }
    void usePreset(int p) {
        if (p == 0) {  // the rest waits for when it's on again
            v[Enabled] = 0;
            return;
        }
        const double* from = p == kMine ? mine : p < kBuiltIn ? kPresets[p].v : nullptr;
        if (from)
            for (int i = 0; i < kPhysicsCount; ++i) set(kPhysics[i], from[i]);
    }
    void saveMine() {
        for (int i = 0; i < kPhysicsCount; ++i) mine[i] = v[kPhysics[i]];
        mine[0] = 1;
        hasMine = true;
    }
};

inline std::string keyName(int vk) {
    char b[24];
    if (vk <= 0) return "None";
    if (vk >= 0x70 && vk <= 0x87) {
        std::snprintf(b, sizeof b, "F%d", vk - 0x6F);
        return b;
    }
    if ((vk >= '0' && vk <= '9') || (vk >= 'A' && vk <= 'Z')) return std::string(1, char(vk));
    if (vk >= 0x60 && vk <= 0x69) {
        std::snprintf(b, sizeof b, "Numpad %d", vk - 0x60);
        return b;
    }
    static constexpr struct {
        int vk;
        const char* n;
    } names[] = {
        {0x05, "Mouse 4"},   {0x06, "Mouse 5"},  {0x04, "Mouse 3"},     {0x09, "Tab"},       {0x13, "Pause"},
        {0x14, "Caps Lock"}, {0x20, "Space"},    {0x21, "Page Up"},     {0x22, "Page Down"}, {0x23, "End"},
        {0x24, "Home"},      {0x6A, "Numpad *"}, {0x6B, "Numpad +"},    {0x6D, "Numpad -"},  {0x6E, "Numpad ."},
        {0x6F, "Numpad /"},  {0x90, "Num Lock"}, {0x91, "Scroll Lock"}, {0xBB, "+"},         {0xBC, ","},
        {0xBD, "-"},         {0xBE, "."}};
    for (const auto& n : names)
        if (n.vk == vk) return n.n;
    std::snprintf(b, sizeof b, "Key %d", vk);
    return b;
}
// Why a key can't be used, null if it can.
inline const char* keyRefused(int vk, const Config& c, Id forItem) {
    for (int k : {int('W'), int('A'), int('S'), int('D'), int('Q'), int('E'), int('F'), int('G'), 0x10, 0x11,
                  0x12,     0xA0,     0xA1,     0xA2,     0xA3,     0xA4,     0xA5,     0x20,     0x01, 0x02})
        if (vk == k) return "The game needs that key to fly.";
    for (int k : {0x25, 0x26, 0x27, 0x28, 0x0D, 0x08, 0x09, 0x2E, 0x1B})
        if (vk == k) return "That key moves around in this menu.";
    if (vk == 0x2D || vk == 0xC0 || vk == 0xDC) return "ViceHook uses that key.";
    if (vk == 0x73) return "Kerosene opens its menu with F4.";
    if (vk >= 0x74 && vk <= 0x7A) return "VODKA uses F5 to F11.";
    if (vk >= 0xC3 && vk <= 0xDA) return "Only keys on the keyboard work here.";
    for (Id i : {MenuKey, ToggleKey, HudKey, HoverKey, TestKey, PracticeKey})
        if (i != forItem && c.n(i) == vk) return "Another AVIator function already uses that key.";
    return nullptr;
}
inline std::string valueText(const Item& t, double v) {
    if (t.kind == Kind::Toggle) return v > 0.5 ? "On" : "Off";
    if (t.kind == Kind::Key) return keyName(int(std::lround(v)));
    if (t.kind == Kind::Slider) {
        char b[24];
        if (!std::strcmp(t.names, "%"))
            std::snprintf(b, sizeof b, "%.0f %%", v * 100);
        else
            std::snprintf(b, sizeof b, t.names, v);
        return b;
    }
    const char* s = t.names;
    int skip = t.kind == Kind::Choice ? int(std::lround(v)) : 0;
    while (skip > 0 && *s)
        if (*s++ == '|') --skip;
    const char* e = std::strchr(s, '|');
    return e ? std::string(s, e) : std::string(s);
}
}  // namespace cfg
