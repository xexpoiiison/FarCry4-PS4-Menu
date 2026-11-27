# Far Cry 4 PS4 Menu

A GoldHEN plugin with a single-player menu for Far Cry 4 on a jailbroken PS4, **update 1.08**.

Status: early. It has not been tested on a console yet.

## Features

| Item | Options |
|---|---|
| God mode | Off, Level 1, Level 2 |
| Unlimited ammo | Off, On |
| Game speed | 0.25x to 2x |
| Add money | 1,000 / 10,000 / 100,000 (the wallet limit applies) |
| Add XP | 500 / 2,500 / 10,000 |
| Add skill points | 1 / 5 / 10 |

The menu only works with exactly one player in the session. It does nothing in co-op or PvP.

Money, XP and skill points are saved with your game. Back up your save first.

## Controls

| Buttons | Action |
|---|---|
| L1 + R1 + D-pad Up | Open or close |
| D-pad Up / Down | Move |
| D-pad Left / Right | Change value |
| Cross | Toggle, or give the reward |
| Circle | Close |

The menu is drawn with PS4 system notifications, one line at a time.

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

GitHub Actions builds every push. To build on Linux, set `OO_PS4_TOOLCHAIN` and `GOLDHEN_SDK`
(with the SDK already built), then run `make`.

## First-test checklist

- [ ] "FC4 Menu loaded" appears at launch
- [ ] The menu opens in a loaded single-player save and the game ignores input while it is open
- [ ] God mode: note what Level 1 and Level 2 each do
- [ ] Unlimited ammo
- [ ] Game speed, then back to 1x
- [ ] Money, XP and skill points (these call game functions from the controller thread, so watch for crashes)
