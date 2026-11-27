# Far Cry 4 PS4 Menu

A GoldHEN plugin with a single-player menu for Far Cry 4 on a jailbroken PS4, **update 1.08**.

Status: it builds, and the menu logic passes 85 host tests. It has **not been run on a console yet**.

The menu is drawn as a PS4 system notification for now. Drawing it inside the game's own
Flash UI is the next step; see [docs/game-ui.md](docs/game-ui.md).

## Menu

```
Player     God mode (Off / Level 1 / Level 2), Unlimited ammo
           Rewards   money, XP and skill points: pick an amount, then Give
           Supplies  medkits and armor: pick an amount, then Give
World      Game speed 0.10x-3.00x, Time of day (15-minute steps), Freeze time,
           Use current game time, Dawn / Noon / Dusk / Midnight
Teleport   Current position, 5 slots (Save / Teleport), Height change -100 to +500 m
Unlocks    All safe houses, all shop items (hold Cross to confirm)
Settings   Appearance  accent color (5 presets or custom RGB), opacity, position, scale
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
| L1 + R1 + D-pad Up | Open or close (you can change this in Settings > Controls) |
| D-pad Up / Down | Move; hold to scroll faster |
| L2 / R2 | Page up / down |
| D-pad Left / Right | Change a value; Right also opens a submenu |
| Cross | Select, toggle, or run an action; hold it on actions marked "hold" |
| Square | Reset the item to its default |
| Circle | Back; closes the menu at the top level |
| Triangle | Back to the main menu |
| Options | Close |

The game ignores your buttons while the menu is open. Turn on "Hold player still while open"
to also center the sticks.

Settings are saved to `/data/GoldHEN/fc4_menu/settings.ini`.

## Install

1. Download `fc4_menu.prx` from the latest run under the repository's **Actions** tab.
2. Copy it to `/data/GoldHEN/plugins/` on the console.
3. Add it to `/data/GoldHEN/plugins.ini` under your game's title ID:

```ini
[CUSAxxxxx]
/data/GoldHEN/plugins/fc4_menu.prx
```

4. Enable the plugin loader in GoldHEN and start the game.

At launch the plugin compares code bytes against 1.08 and refuses to run on any other build.

## Build

GitHub Actions builds every push and runs the host tests with gcc and clang under
AddressSanitizer and UndefinedBehaviorSanitizer.

- `make test` runs the host tests with any C compiler (`HOST_CC=gcc` or `clang`).
- `make` builds the plugin on Linux. Set `OO_PS4_TOOLCHAIN` and `GOLDHEN_SDK` first, and build the SDK.

| Folder | What it holds |
|---|---|
| `src/menu/` | Menu engine (no game code) and the settings file |
| `src/render/` | Renderers |
| `src/game.c` | Calls into the game, each checked against 1.08 code bytes |
| `src/fc4_features.c` | The menu tree and what each option does |
| `tests/` | Host tests and a fake game layer |

## First-test checklist

- [ ] "FC4 Menu loaded" appears at launch
- [ ] The menu opens in a loaded single-player save, and the game ignores input while it is open
- [ ] God mode: note what Level 1 and Level 2 each do
- [ ] Unlimited ammo
- [ ] Game speed, then back to 1x
- [ ] Time of day, the presets, and Freeze time
- [ ] Money, XP and skill points (these call game functions from the controller thread, so watch for crashes)
- [ ] Medkits and armor
- [ ] Save a slot, walk away, Teleport back
- [ ] Move up or down: check that up is really up
- [ ] Unlock safe houses and shop items, on a backed-up save
- [ ] Change a setting, restart the game, and check that it stayed
