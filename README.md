# Far Cry 4 PS4 Menu

A GoldHEN plugin with a single-player menu for Far Cry 4 on a jailbroken PS4, **update 1.08**.

Status: it builds, and the menu logic and layout pass 137 host tests. It has **not been run on a
console yet**.

The menu is drawn in-game as a panel, through the game engine's own debug renderer, the same
way Daybreak draws through BO3's draw commands. PS4 notifications are used only for short status
messages, and as a fallback if in-game drawing is off on this build.


![Main menu](docs/preview/1_root.png) ![World page](docs/preview/3_world_on.png)

Screenshots come from `tools/preview/build.bat <folder>`, which renders the real
layout and quads on a PC (MSVC).

## Menu

```
Player     God mode (Off / Level 1 / Level 2), Unlimited ammo
           Movement  player speed 1x-5x, gravity (Normal / Low / Moon / Zero), Fly
                     (stick to fly the way you face, Cross up, Circle down), fly speed, no fall damage,
                     immune to collisions
           Rewards   money, XP and skill points: pick an amount, then Give
           Supplies  medkits and armor: pick an amount, then Give
World      Game speed 0.10x-3.00x, Time of day (15-minute steps), Freeze time,
           Use current game time, Dawn / Noon / Dusk / Midnight
Teleport   Current position, 5 slots (Save / Teleport), Height change -100 to +500 m
Unlocks    All safe houses, all shop items, four weapon slots (hold Cross to confirm),
           skills without prerequisites
Settings   Appearance  accent color (8 presets, Rainbow or custom RGB), opacity, position, scale
           Display     draw with (game / notifications / both), text mode, coordinates,
                       panel background, letter width, row height, text offset
           Controls    open combo, hold player still while open, visible rows (5-12)
           Save automatically, Save now, Load, Reset everything (hold to confirm)
About      Version, game build, session state, button help
```

Every option works only with exactly one player in the session. In co-op or PvP the menu
still opens, but the options are locked. Toggles you turned on are undone once when you
leave single player.

Money, XP, skill points and unlocks are saved with your game. **Back up your save first.**

Crafting "unlock all" is not included: the retail build ships that function as an empty stub.

## Controls

| Button | Action |
|---|---|
| L3 + R3 (click both sticks) | Open or close (you can change this in Settings > Controls) |
| D-pad Up / Down | Move; hold to scroll faster |
| L2 / R2 | Page up / down |
| D-pad Left / Right | Change a value; Right also opens a submenu |
| Cross | Select, toggle, or run an action; hold it on actions marked "hold" |
| Square | Reset the item to its default |
| Circle | Back; closes the menu at the top level |
| Triangle | Back to the main menu |
| Touchpad | Next HUD layer to draw on (see First run) |
| Options | Close |

The game ignores your buttons while the menu is open. Turn on "Hold player still while open"
to also center the sticks.

Settings are saved to `/data/GoldHEN/fc4_menu/settings.ini`.

## Install

1. Download `fc4_menu.sprx` from the latest run under the repository's **Actions** tab.
   (`fc4_menu.prx` is the same file.)
2. Copy it to `/data/GoldHEN/plugins/` on the console.
3. Add it to `/data/GoldHEN/plugins.ini` under your game's title ID:

```ini
[CUSAxxxxx]
/data/GoldHEN/plugins/fc4_menu.sprx
```

4. Enable the plugin loader in GoldHEN and start the game.

At launch the plugin compares code bytes against 1.08 and refuses to run on any other build.

## First run

The menu is drawn as part of the game's own HUD, which is made of several layers. Which layer
sits on top, and which screen units it uses, can only be confirmed on a console.

1. Load into a single-player save and press **L3 + R3** to open the menu.
2. If no panel shows, press the **touchpad** while the menu is open. Each press moves the menu to
   the next HUD layer and shows a notification such as "HUD layer 2 of 5".
3. If the panel shows but is tiny, huge or off screen, change **Settings > Display > Coordinates**
   (1920 x 1080, 1280 x 720, 0 to 1, Twips).
4. Fine-tune it in **Settings > Display**: Letter width, Row height and Text offset.

Settings save automatically. Report which layer and coordinates worked, so they become the
default.

## Build

GitHub Actions builds every push and runs the host tests with gcc and clang under
AddressSanitizer and UndefinedBehaviorSanitizer.

- `make test` runs the host tests with any C compiler (`HOST_CC=gcc` or `clang`).
- `make` builds `bin/fc4_menu.prx` and `bin/fc4_menu.sprx` on Linux. Set `OO_PS4_TOOLCHAIN` and
  `GOLDHEN_SDK` first, and build the SDK.

| Folder | What it holds |
|---|---|
| `src/menu/` | Menu engine (no game code) and the settings file |
| `src/render/` | Layout (`drawlist.c`), in-game drawing (`render_engine.c`), notifications |
| `src/game.c` | Calls into the game, each checked against 1.08 code bytes |
| `src/fc4_features.c` | The menu tree and what each option does |
| `tests/` | Host tests and a fake game layer |

## First-test checklist

- [ ] "FC4 Menu loaded" appears at launch
- [ ] Settings > Display says Ready, and the panel shows (see First run)
- [ ] The menu opens in a loaded single-player save, and the game ignores input while it is open
- [ ] God mode: note what Level 1 and Level 2 each do
- [ ] Unlimited ammo
- [ ] Game speed, then back to 1x
- [ ] Time of day, the presets, and Freeze time
- [ ] Money, XP and skill points (these call game functions from the controller thread, so watch for crashes)
- [ ] Medkits and armor
- [ ] Save a slot, walk away, Teleport back
- [ ] Player speed 2x and 5x on foot; check vehicles are not affected
- [ ] Gravity Low and Moon: jump; then Normal and check jumps are normal again
- [ ] Fly: hold Cross and Circle with the menu closed; turn it off in the air and land
- [ ] No fall damage: jump from a cliff
- [ ] Four weapon slots, on a backed-up save
- [ ] Skills without prerequisites: open the skills page
- [ ] Move up or down: check that up is really up
- [ ] Unlock safe houses and shop items, on a backed-up save
- [ ] Change a setting, restart the game, and check that it stayed
