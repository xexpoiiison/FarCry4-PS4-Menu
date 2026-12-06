# Changelog

From the first build to the Golden Path release. Newest first.

## 1.1.2 — Golden Path (release)
- The menu is now called **Golden Path**: menu title, load message, About page and plugin name.
- The plugin file is now `golden_path.sprx`.

## 1.1.1 — Release cleanup
- Removed the developer tools: the Settings > Display calibration page, the touchpad
  HUD-layer switcher, frame counters, the unused settings-file code and the log messages.
- Panel background moved to Settings > Appearance.
- About page shows the version, the supported game update and the button help.

## 1.1.0 — Max buttons
- New in Rewards: **Max Everything**, **Max Money**, **Max Level (XP)** and **Max Karma**.
  - Max Money fills your wallet to its limit straight away.
  - Max Level gives the XP for every level up to the last one, skill points included.
  - Max Karma raises karma to the top karma level.
- Buy All Maps now includes the maps it used to skip.

## 1.0.9
- Fixed a crash in Unlock & Purchase Weapons, Buy All Maps and Buy All Items: a few hidden shop
  entries with no category made the game crash. They are now skipped.

## 1.0.8
- Removed the scroll indicator from the side of the panel; the header counter shows where you are.
- Buy All Maps and Buy All Items only write the saved "bought" state.

## 1.0.5 – 1.0.7 — Look
- Scrollbar redesigned, then replaced, then removed.
- The selection bar is one flat accent colour.

## 1.0.4
- New buttons: **Buy All Maps** and **Buy All Items**. Syringes and ammo are left alone so they
  stay buyable.

## 1.0.0 – 1.0.3 — Unlocks that stick
- Weapons are now **bought**, not just unlocked: weapons, attachments and paints are marked owned.
- Unlocks are written into your game save, so they stay after reloading.
- Items wrongly marked bought by early builds (like syringes) are put back to buyable.
- No more notifications when the menu opens or closes.

## 0.9.5 – 0.9.9 — Buttons, not automatic
- Unlocks became one-shot buttons (hold Cross to confirm): Unlock Skills, Unlock & Purchase
  Weapons, Unlock Craftables and Unlock Everything.
- Nothing runs until you press it, and the menu waits for the game to finish loading.
- Fixed the crash at game start: there is no settings file any more, and everything starts off
  on every boot.

## 0.9.0 – 0.9.4 — Movement and cheats
- Movement page: player speed, gravity (Normal / Low / Moon / Zero), fly mode, no fall damage,
  immune to collisions.
- Four weapon slots, skills without prerequisites.
- Unlock all skills, unlock all weapons, guns never jam, enemies ignore you.
- Free crafting: every recipe affordable, crafting takes no materials.
- Fixed the plugin not loading on the console.

## 0.5.0 – 0.8.1 — Design
- Restyled panel with smooth Roboto text.
- Animations: the panel opens smoothly and the selection slides between rows.
- Button glyphs in the footer and a sleeker header.

## 0.3.0 – 0.4.0 — Drawn in game
- The menu is drawn in-game as a panel on the game's own HUD.
- Controller hooked through the game; opens with **L3 + R3**.

## 0.2.0 — Menu engine
- Full menu with submenus, toggles, sliders and lists.
- New pages: World (game speed, time of day, freeze time), Teleport (5 save slots, height
  change), Unlocks (safe houses, shop items), Supplies (medkits, armor) and Settings
  (accent colour, opacity, position, scale, controls).

## 0.1.0 — First build
- GoldHEN plugin for Far Cry 4 update 1.08, drawn with PS4 notifications: god mode, unlimited
  ammo, game speed, and money, XP and skill points.
