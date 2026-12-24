# Changelog

AVIator is not stable yet, so its versions start with 0. The ones up to 0.17.0 were first numbered 1.x, and up to 0.16.1 the mod was called RealHeli.

## 0.19.2 (2026-12-24)

- Fixed: after ViceHook's plugins were reloaded in first person, the game could be stuck in the outside view, so the phone couldn't switch to first person
- Fixed: in big helicopters like the Cargobob, the field of view and the position of the eye did nothing in first person

## 0.19.1 (2026-12-24)

- The preset "Real life" also switches on first person and the cold start. You can switch either off again and it stays Real life. Picking another preset puts both back to what they were

## 0.19.0 (2026-12-24)

- First person: N (gamepad: LB + RB, then B) switches to the game's own view through your character's eyes and back. Field of view and position of the eye are on the new menu page VIEW, and you see each change at once. The view stays still in the cockpit instead of swaying with your character's head, unless you want that. Needs game build 1.0.2.1 (`first_person`, `view_key`, `view_fov`, `view_height`, `view_forward`, `view_side`, `view_head`)
- Gamepad: sticks and triggers are read directly, so climb, sink and tilt follow every bit of them, with a deadzone round the middle and a curve for finer control (`gamepad`, `stick_curve`)
- The display, the messages and the menu name the buttons of the gamepad while you fly with it, and the keys while you use the keyboard
- Gamepad: the pedals are on the shoulder buttons, or on the right stick if you prefer (`pad_pedals`)
- Gamepad: LB no longer opens the game's weapon wheel while it is a pedal
- Gamepad: hold LB and RB and press A for auto hover, d-pad up for the cold start, right for the display, down for the menu. You can change them on the new menu page PAD, and the whole menu works with the pad
- Every single sound can be switched on or off: a new menu page, CLIPS, lists them all and plays each one when you switch it on (`sound_...`)
- Lost rotors and tails are real: in the failures "Tail rotor broken" and "Whole tail missing" the part comes off the helicopter and flies away. Ending the test puts it back.
- New failure to test: "Main rotor breaks off". A damaged blade that tears the rotor off does the same.
- Battle damage: gunfire and explosions that hit the helicopter can break its systems (`battle_damage`).
- Passengers have a weight, 90 kg each: a full cabin climbs more slowly and answers later
- Engine failures are easier to survive with the simple W and S: S lowers the collective all the way, and with both released it gives way by itself while the rotor is slow
- Thin air at height: the higher you are above the sea, the less lift and engine power there is, so every helicopter has a ceiling (`thin_air`, 1 = like real)
- Loss of tail rotor effectiveness: slow, at high power and with the wind from the left, the nose can start to spin right. Left pedal, less power or more speed stop it, and the voice says "Left pedal" (`tail_spin`)
- Somebody who falls into the main rotor breaks it, and you fall. The game no longer blows the helicopter up at once
- A lost main rotor is called that by the display and the voice, no longer an engine failure
- Vibration you can feel: the camera and the gamepad shake in a vortex ring, in hard turns, above the top speed, with a damaged or slow rotor, on a hard touch and when you are hit (`camera_shake`, `gamepad_shake`, 0 = off)
- Cold start, off by default: battery, starter, fuel at 15 %, throttle, all with one key and guided by a panel with switches: the next one flashes and shows the key to press. Every control has its own click (`switch_volume`). You hear the fuel pumps, the starter, the ticking igniter, the light-off and the turbine (`start_volume`), recorded from a real Bell 206. The blades creep at first and gather speed slowly. Fuel too early is a hot start. Hold the key for a second and the engine starts by itself. It keeps running when you get out, and on the ground the same key stops it: idle, fuel cut, battery off (`cold_start`, `start_key`, Page Up)
- The engine temperature (TOT) is shown in °C like in real helicopters, no longer in percent: yellow over 741 °C, red over 791 °C.

## 0.18.0 (2026-12-23)

- Bird strikes are real: one only happens when one of the game's own birds goes through your main rotor. They no longer come at random.
- Cockpit sounds built like the ones in real helicopters: a chime before failure warnings, one for red and one for amber
- "Check height" with its chime when you sink through a height you choose (`check_height`, 40 m)
- Rotor tones like in an EC135: slow and falling when the rotor is too slow, fast and rising when it is too fast
- The engine fire is a real one: the game sets the helicopter on fire, and the warning only shows while it burns. If the game can't, there is no engine fire
- The flight display is always the glass cockpit. The style that looked like the game's own display and the setting `hud_style` are gone.
- Failing displays flicker and lose instruments from the first second, and the crew messages say DISPLAY FAIL.

## 0.17.1 (2026-12-23)

- A helicopter that had run dry no longer affects the engine of the next one you get into.
- The source is sorted into folders and `plugin.cpp` is split up. Nothing else changes in the game.

## 0.17.0 (2026-12-23)

- The mod is now called AVIator. The files are `AVIator.asi` and `AVIator/AVIator.ini`, and the section in the ini is `[AVIator]`.
- The flight log is off by default.

## 0.16.1 (2026-12-23)

- Traffic advice never climbs into an aircraft above you over a roof, new orders cut in on old ones, quiet beside a standing helicopter

## 0.16.0 (2026-12-23)

- Two styles of the flight display to choose from: a glass cockpit like in a real helicopter, or like the game's own

## 0.15.0 (2026-12-23)

- A new flight display that looks like the game's own: panel on top of the vehicle card, round radar, bars with badges

## 0.14.1 (2026-12-23)

- Traffic advice turns round once you are on the other side of the aircraft, and is silent once it has passed

## 0.14.0 (2026-12-23)

- Autorotation helper: when to lower the collective, flare and pull, how far the glide reaches, and a key to practise it

## 0.13.1 (2026-12-23)

- The fuel gauge is the game's own tank

## 0.13.0 (2026-12-23)

- Fuel, engine heat, fire, weather, ice, birds and 15 failures to test; a missing tail can't be flown any more

## 0.12.0 (2026-12-23)

- A vortex ring that is dangerous like the real one; W won't save you, flying forward does

## 0.11.1 (2026-12-23)

- Engine health decides, no more engine failure on a sound helicopter

## 0.10.3 (2026-12-23)

- Engine health decides, no more engine failure on a sound helicopter

## 0.11.0 (2026-12-23)

- Test mode for a broken tail rotor or a missing tail; a missing tail flies differently

## 0.10.2 (2026-12-23)

- A dead rotor stays dead through a landing; noticed in climbs and when tilted too

## 0.10.1 (2026-12-23)

- A stopped or broken main rotor no longer flies on

## 0.10.0 (2026-12-23)

- In-game settings menu, physics presets, optional self-levelling

## 0.9.0 (2026-12-23)

- Traffic avoidance

## 0.8.1 (2026-12-23)

- Voice, landing guidance, auto hover, engine protection

## 0.6.0 (2026-12-23)

- Weight and inertia
