# Contributing

Run the tests before you open a pull request:

```powershell
powershell -ExecutionPolicy Bypass -File tools\build.ps1 -TestOnly
```

## Where things are

| Folder | What is in it |
|---|---|
| `src/flight` | Flight model, controller and the data of each helicopter |
| `src/systems` | Fuel, heat, weather and everything that can break. `systems.h` is what they share |
| `src/advisors` | Landing guidance, engine-out help and traffic warnings |
| `src/display` | The flight display and the settings menu. `hud.h` has its data and warnings, `hud_glass.h` draws it |
| `src/settings` | `settings.h` is the table all settings come from, `store` keeps them in the ini |
| `src/audio` | The voice and the rotor horn |
| `src/game` | Everything that talks to the game: ViceHook, native functions, game memory |
| `src/plugin` | Puts it all together: `plugin` runs once a frame, `cockpit` feeds the display and the voice, `screen` draws |
| `tests` | Offline tests, one program each |
| `tools` | Build and release scripts, the makers of pictures and sounds, and a preview of the display without the game |
| `images`, `sounds`, `AVIator.ini` | What the plugin loads in the game |

`flight`, `systems`, `advisors` and `display` contain no game code, so they can be tested without the game. Please keep it that way.

## Rules of thumb

- Format C++ with clang-format 23 (`.clang-format`). GitHub checks it.
- Whenever you add or change a feature, ask whether sounds, controls (keyboard and gamepad) and the display need to change with it. The checklist is in [AGENTS.md](AGENTS.md).
- Add a new setting to the table in `settings.h`, to `AVIator.ini` and, if a flight model or system needs it, to `Plugin::applySettings`.
- The "Combat" preset must stay equal to the default settings.
- Self-levelling and auto hover never switch on by themselves.
- Keep the middle of the screen free, except for warnings.
- Don't commit your own settings in `AVIator.ini`: the file in the repository holds the defaults.

## Making a release

Versions stay at 0.x until AVIator is stable.

1. Change `kVersion` in `src/version.h` and add the version to `CHANGELOG.md`.
2. Run `tools\build.ps1`, try the build in the game, and commit.
3. Tag the commit `v<version>`, run `tools\package.ps1` and attach the zip from `dist` to a GitHub release.
