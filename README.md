# AVIator

AVIator is a realistic helicopter mod for GTA 6 (GTA VI) story mode on PC. It replaces the game's helicopter handling with a rotor flight model: mass, momentum, torque, wind, engine failures and a vortex ring that can kill you. It comes with a glass cockpit, a cockpit voice and an in-game settings menu.

> **Early version, not stable yet.** Expect bugs, and expect handling and settings to change between versions. Reports are welcome: see [Problems](#problems).

![Glass cockpit with a traffic warning](docs/glass_cockpit.png)

*The flight display with a traffic warning. The middle of the screen stays free. Pictures are rendered by the HUD preview tool, not taken in the game.*

## Features

- **Flight model** for all nine helicopters: Buzzard, Cargobob, Maverick, Police Maverick, Sea Sparrow, SuperVolito, Swift, Valkyrie and Volatus. No automatic hover or self-levelling unless you ask for it.
- **Presets** from arcade to real life, and every setting adjustable in the game.
- **Flight display**: a glass cockpit like in a real helicopter, metric or in knots and feet.
- **Obstacle radar and traffic warnings**, with "climb" or "descend" before a collision.
- **Landing guidance** to your map waypoint, with a score after you touch down.
- **Failures**: tail rotor, engine, hydraulics, fuel leak, a real engine fire, rotors and tails that really come off, and more. Gunfire causes them, too. Test them with a key, or let them happen at random.
- **Engine-out help** that talks you through an autorotation. It never steers for you.
- **Fuel, engine heat, wind, rain, ice, birds and thin air at height.** Each can be switched off.
- **Vibration** in the camera and the gamepad when the helicopter is in trouble.
- **Cold start and shutdown** by hand, if you like: battery, starter, fuel, throttle, on a panel whose switches move and flash when it is your turn. The engine runs on when you get out.
- **First person** from the pilot's seat on a key, with the field of view and the position of your eyes adjustable.
- **Auto hover** on a key, off until you press it.

![Autorotation after an engine failure](docs/engine_out.png)

## Requirements

- GTA 6 (GTA VI), build 1.0.2.1. On other builds, first person, traffic warnings and the game's own fuel gauge switch off. If a function the flight model needs is missing, AVIator says so and stays off.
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
