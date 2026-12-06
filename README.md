# Golden Path

A GoldHEN plugin with a single-player mod menu for Far Cry 4 on a jailbroken PS4, **update 1.08**.

The menu is drawn in-game as a panel on top of the game's own HUD.

![Main menu](docs/preview/1_root.png) ![World page](docs/preview/3_world_on.png)

## Menu

```
Player     God mode (Off / Level 1 / Level 2), Unlimited ammo, Guns never jam,
           Enemies ignore you
           Movement  player speed 1x-5x, gravity (Normal / Low / Moon / Zero), Fly
                     (stick to fly the way you face, Cross up, Circle down), fly speed,
                     no fall damage, immune to collisions
           Rewards   Max Everything, Max Money, Max Level (XP), Max Karma,
                     or pick an amount of money, XP or skill points and Give
           Supplies  medkits and armor
World      Game speed 0.10x-3.00x, Time of day, Freeze time, Use current game time,
           Dawn / Noon / Dusk / Midnight
Teleport   Current position, 5 slots (Save / Teleport), Height change -100 to +500 m
Unlocks    Unlock Everything, Unlock Skills, Unlock & Purchase Weapons, Buy All Maps,
           Buy All Items, Unlock Craftables, all safe houses, four weapon slots,
           Free crafting
Settings   Appearance  panel background, accent color (presets, Rainbow or custom RGB),
                       opacity, position, scale
           Controls    open combo, hold player still while open, visible rows (5-12)
           Reset everything
About      Version and button help
```

- Everything starts **off** each time the game starts. Nothing is written to a settings file.
- Unlocks and Max buttons only run when you hold **Cross** on them. They change your save:
  **back up your save first**, then save the game afterwards.
- Buy All Items leaves syringes and ammo alone, so they stay buyable.
- Every option needs exactly one player in the session. In co-op the menu still opens, but the
  options are locked.

## Controls

| Button | Action |
|---|---|
| L3 + R3 (click both sticks) | Open or close (change it in Settings > Controls) |
| D-pad Up / Down | Move; hold to scroll faster |
| L2 / R2 | Page up / down |
| D-pad Left / Right | Change a value; Right also opens a submenu |
| Cross | Select, toggle or run; hold it on buttons that need confirming |
| Square | Reset the item to its default |
| Circle | Back; closes the menu at the top level |
| Triangle | Back to the main menu |
| Options | Close |

The game ignores your buttons while the menu is open. Turn on "Hold player still while open"
to also center the sticks.

## Install

1. Copy `golden_path.sprx` to `/data/GoldHEN/plugins/` on the console.
2. Add it to `/data/GoldHEN/plugins.ini` under your game's title ID:

```ini
[CUSAxxxxx]
/data/GoldHEN/plugins/golden_path.sprx
```

3. Enable the plugin loader in GoldHEN and start the game. "Golden Path loaded" shows at launch.

The plugin checks the game's code against update 1.08 and does nothing on any other version.

## Build

GitHub Actions builds every push and runs the host tests with gcc and clang under
AddressSanitizer and UndefinedBehaviorSanitizer.

- `make test` runs the host tests with any C compiler (`HOST_CC=gcc` or `clang`).
- `make` builds `bin/golden_path.prx` and `bin/golden_path.sprx` on Linux. Set `OO_PS4_TOOLCHAIN` and
  `GOLDHEN_SDK` first, and build the SDK.

| Folder | What it holds |
|---|---|
| `src/menu/` | Menu engine (no game code) |
| `src/render/` | Layout (`drawlist.c`), in-game drawing (`render_hud.c`), notifications |
| `src/game.c` | Calls into the game, each checked against 1.08 code bytes |
| `src/fc4_features.c` | The menu tree and what each option does |
| `tests/` | Host tests and a fake game layer |
