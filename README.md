# AVIator

AVIator is a realistic helicopter mod for GTA 6 (GTA VI) story mode on PC. It replaces the game's helicopter handling with a rotor flight model: mass, momentum, torque, wind, engine failures and a vortex ring that can kill you. It comes with a glass cockpit, a cockpit voice and an in-game settings menu.

> **Early version, not stable yet.** Expect bugs, and expect handling and settings to change between versions. Reports are welcome: see [Problems](#problems).

![Glass cockpit with a traffic warning](docs/glass_cockpit.png)

*The flight display with a traffic warning. The middle of the screen stays free. Pictures are rendered by the HUD preview tool, not taken in the game.*

## Features

Nearly everything here can be adjusted or switched off in the menu.

### Flight model

- All nine helicopters: Buzzard, Cargobob, Maverick, Police Maverick, Sea Sparrow, SuperVolito, Swift, Valkyrie and Volatus.
- Real mass, momentum, torque and ground cushion. No automatic hover or self-levelling unless you ask for it.
- **Vortex ring:** sink too fast straight down and you fall in your own rotor wash.
- **Tail rotor stall:** slow, at high power and with the wind from the left, the nose can start to spin right. Left pedal, less power or more speed stop it.
- **Thin air:** less lift and engine power the higher you are, so every helicopter has a ceiling.
- **Passengers have a weight:** a full cabin climbs more slowly and answers later.
- **Presets** from arcade to real life, and room for one of your own. See [Handling](#handling).
- **Auto hover** on a key: brakes to a stop and stays over the spot. With it on, the stick moves you slowly.

### Flight display

- **Left panel:** horizon, speed, height, climb and sink, compass, wind, radar altitude, and the way to your waypoint.
- **Right panel:** radar, rotor speed, torque, engine temperature in °C, fuel, G-force, your controls, and a list of everything that is broken.
- **Warnings** in the upper middle, the most urgent one first. The rest of the middle stays free.
- Metric, or knots and feet. Size and background are adjustable, and you can show only the left panel or none.

### Help from the cockpit

- **Obstacle radar** that finds walls and roofs and warns you before you hit them.
- **Traffic warnings:** other aircraft on the radar, and "climb" or "descend" before a collision.
- **Landing guidance** down to your map waypoint. It also tells you if the spot is water or uneven.
- **Landing score** for softness, drift and distance to the waypoint.
- **Engine-out help** that talks you through an autorotation and shows on the radar how far you can glide. A key lets you practise it.

They only advise. None of them steers for you.

### Failures and damage

- **16 failures to test:** tail rotor broken, whole tail missing, main rotor breaks off, pedals stuck, engine failure, loss of power, overheating, fuel leak, engine fire, damaged rotor blade, hydraulics, gearbox, ice on the rotor, bird strike, displays and radar.
- **Real breakage:** rotors and tails come off the helicopter and fly away, and an engine fire really burns. Somebody who falls into the main rotor breaks it, too.
- **Battle damage:** gunfire and explosions that hit you can break something.
- **Random failures**, off by default: rare, sometimes or often.
- Land and stand still for 8 seconds, and random failures and battle damage are repaired.

### Engine, fuel and weather

- **Fuel:** the game's own tank. When it is empty, the engine stops. Standing on the ground fills it up.
- **Engine temperature:** too much power for too long overheats the engine and damages it.
- **Wind** that follows the game's weather, turbulence, rain and ice.
- **Birds:** one of the game's own birds in your main rotor can break something.
- **Cold start and shutdown** by hand, off by default: battery, starter, fuel, throttle. A panel with moving switches shows what is next. The engine runs on when you get out.

### Sound, view and vibration

- **Cockpit voice** for warnings, heights, traffic and landing directions, with chimes and rotor speed tones like in real helicopters.
- **Start-up noises** made from real recordings, among them a Bell 206, and a click for every switch.
- **Your choice of sounds:** each callout, chime and tone has its own switch, and you can swap in your own recordings.
- **First person** through your character's eyes, with adjustable field of view and eye position.
- **Vibration** in the camera and the gamepad: in a vortex ring, in hard turns, when something is broken or when you are hit.

### Controls and menu

- **Keyboard and gamepad**, both with keys or buttons you can change. The gamepad is read directly, so every bit of stick and trigger counts.
- **In-game menu** with every setting and a short explanation for each. It works with the gamepad, too, and the helicopter hovers while it is open.

![Autorotation after an engine failure](docs/engine_out.png)

## Requirements

- GTA 6 (GTA VI), build 1.0.2.1. On other builds, first person, traffic warnings, the game's own fuel gauge and rotors or tails that come off don't work. If a function the flight model needs is missing, AVIator says so and stays off.
- [ViceHook](https://github.com/0x000NULL/vicehook) 0.3.2 or newer

Use it in offline story mode only.

## Install

1. Install ViceHook.
2. Download the latest `AVIator-<version>.zip` from the Releases page.
3. Unpack it into the folder that contains `ViceHook.dll`, so that `AVIator.asi` and the `AVIator` folder are next to it.
4. Start the game, or press Insert to reload the plugins.
5. Get into a helicopter and press F1 for the settings.

**Updating:** keep your own `AVIator/AVIator.ini` if you want to keep your settings.
**Uninstalling:** delete `AVIator.asi` and the `AVIator` folder.

## Keys

| Key | What it does |
|---|---|
| F1 | Settings menu |
| F2 | Flight display: both panels, left only, off |
| F3 | AVIator physics on or off |
| B | Auto hover on or off |
| N | First person or the view from outside |
| End | Test the next failure, press again to repair |
| Home | Practise an engine failure (from 80 m up) |
| Page Up | Next step of starting or stopping the engine by hand, if you switched on the cold start. Hold it: starts by itself |

You can change all of them in the menu. On the keyboard the helicopter flies with the game's own controls.

### Gamepad

| Control | What it does |
|---|---|
| Left stick | Tilt: nose and roll |
| Right / left trigger | Climb / sink, or the power lever up / down |
| LB / RB | Pedals: nose left / right. Or the right stick, if you set "Pedals" to it |
| LB + RB, then A | Auto hover on or off |
| LB + RB, then B | First person or the view from outside |
| Right stick | Look around |
| LB + RB, then d-pad up | Next step of the cold start. Hold it: starts by itself |
| LB + RB, then d-pad right | Flight display |
| LB + RB, then d-pad down | Settings menu |

Hold LB and RB first, then press the button. Together they are no pedal at all, and the game doesn't see the third button. You can change the buttons and the feel of the stick on the menu page PAD. On a PlayStation pad, LB and RB are L1 and R1, and A is cross.

AVIator follows what you used last, gamepad or keyboard, and the display and the menu name the buttons or keys to match. It can read every pad that ViceHook reads. While LB is a pedal, it doesn't open the game's weapon wheel. With the pedals on the right stick it does again, and the camera turns with it unless you have ViceHook 0.31 or newer. If the sticks do something wrong, set "Read the gamepad" to "Through the game".

## Handling

| Preset | How it flies |
|---|---|
| Combat (default) | Real mass, keeps its tilt, simple climb and sink on W and S |
| Arcade, Casual | Lighter, and it levels itself |
| Realistic | W and S move a real power lever, and you get less help |
| Real life | Like Realistic with almost no help. Also switches on first person and the cold start |
| GTA original | The game's own physics. The display, the voice and the landing guidance still work |
| My preset | Your own flight settings, saved from the menu |

If you're falling and W doesn't help, you're in a vortex ring: push the nose forward and fly out of it.

## Build

You need Windows and g++ with C++20, for example from [MSYS2](https://www.msys2.org) (ucrt64).

Clone the repository as `AVIator` into the folder that contains `ViceHook.dll`. The game then uses its settings, pictures and sounds directly. If you clone it somewhere else, add `-Mods <folder with ViceHook.dll>` and copy `AVIator.ini`, `images` and `sounds` there yourself.

```powershell
powershell -ExecutionPolicy Bypass -File tools\build.ps1             # test, build and install
powershell -ExecutionPolicy Bypass -File tools\build.ps1 -TestOnly   # only test, needs no ViceHook
powershell -ExecutionPolicy Bypass -File tools\package.ps1           # zip for a release, into dist
```

The flight model contains no game code, so the tests run without the game. See [CONTRIBUTING.md](CONTRIBUTING.md) for how the source is organised.

## Problems

Set `debug_log=1` (menu: Features, Flight log), fly until it happens again, and open an issue with the `[AVIator]` lines from `ViceHook.log`.

## Mod pages

- [LibertyCity (larrys-systems)](https://libertycity.net/user/larrys-systems/)
- [gta6-mods.fr](https://gta6-mods.fr/aviator-realistic-helicopter-physics-engine-tcas-failures/)

## Credits

ViceHook by Ethan Aldrich makes this possible. See [THIRD_PARTY.md](THIRD_PARTY.md).

AVIator is an unofficial fan project. It is not affiliated with or endorsed by Rockstar Games or Take-Two Interactive, and it contains no game files.

## Licence

AVIator is under the [MIT licence](LICENSE). The spoken callouts in `sounds/` were made with a Windows text-to-speech voice, so the MIT licence may not cover them. [THIRD_PARTY.md](THIRD_PARTY.md) lists the code from others.
