# For coding agents

How the source is organised, the rules and the build are in [CONTRIBUTING.md](CONTRIBUTING.md). Read it first.

## Every feature: sounds, controls, display

A feature isn't finished when its logic works. Whenever you add, change or remove one, ask these three questions before you write code, and again before you commit. That includes small changes and fixes that alter what the player sees, hears or does.

**In your final message, say for each of the three what you changed, or why nothing had to change.** "Sounds: none, it only shows while the menu is open" is a good answer. Leaving one out is not. If the answer is a matter of taste, such as a new voice line, suggest it and let the user decide.

### 1. Sounds

- Does the pilot have to notice this without looking? Then it may need a callout, a chime or a tone.
- Does an existing callout now say the wrong thing, come at the wrong moment, or cover a more urgent one? Check its rank.
- A new clip goes into the list that `Speaker::load` reads, into `sounds/`, and into the tool that makes it (`tools/make_sounds.ps1` for the voice).
- Every sound must obey the volume and the switches on the menu page SOUNDS.
- When the feature is removed or renamed, remove or rename its clips, too.

### 2. Controls

- Does it need a key? Then it needs a gamepad button as well, or a reason why not. Keys are on the page KEYS, buttons on the page PAD. LB + RB with a button is how the gamepad reaches AVIator's functions.
- Try it in your head with both: keyboard keys are on or off, sticks and triggers are anything in between.
- Does the game already use that key or button? Its own action has to be blocked while ours is meant.
- Never write the name of a key into a text. Write `{up}`, `{down}`, `{pedals}`, `{key}`, `{ok}`, `{del}` or `{esc}` and pass the text through `cfg::named`, or use `cfg::prompt` for the key of a function. The display then names what the player really holds.
- Does it change how the helicopter answers the stick? Look at auto hover, self-levelling and the simple W and S, too.

### 3. Display

- Can the pilot see that it is on, that it failed, and what to do about it? Look at the instruments, the warnings (`hud::Alert`), the crew messages, the line for cues and the start panel.
- Does something shown until now become wrong or useless?
- Does it need a setting? Then it needs a row in the menu with a help text, and a line in `AVIator.ini`.
- Units: metric, and knots and feet.
- Look at the result: render it with `tools/hud_preview.cpp` and `tools/hud_direct2d.cpp`, and add a scene if none shows it.

### Then

- Add or extend a test. `tests/gamepad_test.cpp` finds key names written into texts, `tests/menu_test.cpp` finds texts that don't fit.
- Bring `README.md` and `CHANGELOG.md` up to date.
- Say what you couldn't check without the game. Offline tests don't prove that a sound is heard or a button isn't taken.
