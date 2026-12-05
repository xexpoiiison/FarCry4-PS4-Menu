# Addresses, update 1.08

Source eboot SHA-256: `790dafc7aceda930e408b414d89d20855d3d033bf14aafde28cf1b7724e011ab`

Addresses use image base `0x400000`. At run time: `process base + (address - 0x400000)`.
File offset in the decrypted eboot, for code: `address - 0x400000 + 0x4000`.

The names come from the game's Lua script bindings: each handler is registered with
`lua_pushcclosure` (`0x4031D0`) followed by `lua_setfield` (`0x404570`).

| Script name | Lua handler | Native | Native signature |
|---|---|---|---|
| EnableUnlimitedAmmo | `0x2565D00` | `0xB2FB10` | `(bool)` |
| EnableGodMode | `0x2565C30` | `0xB2FA00` | `(uint level)` |
| GetLocalPlayerId | `0x2594B40` | `0x18F4FD0` | `uint64 ()`, -1 if none |
| AddPlayerMoney | `0x257DD00` | `0x190DCB0` | `(uint64 *id, uint amount)` |
| GivePlayerXP | `0x257C170` | `0x1909C70` | `(uint64 *id, uint amount, bool)` |
| GiveSkillPoints | `0x2582B80` | `0x1904330` | `bool (uint64 *id, uint amount)` |
| SetTimeScale | `0x2569600` | `0x14A3EB0` | `(object *, float)` |
| GiveMedpacksToPlayer | `0x2580840` | `0x190B750` | `(uint64 *id, uint amount)` |
| AddArmor | | `0x190BFA0` | `(uint64 *id, int amount)` |
| GetPlayerPosition | | `0x18F0D20` | `(float out[4], uint64 *id)` |
| SetPlayerPosition | | `0x18F0F60` | `(uint64 *id, const float vec[4])` |
| GetTimeOfDay | | `0x18EB000` | `(float out[4])`: hour, minute, second |
| SetTimeOfDay (offline) | `0x25697D0` | `0x14AD880` | `(clock *, h, m, s)` |
| SetTimeOfDay (online) | | `0xB31520` | `(h, m, s)` |
| UnlockAllSafeHouses | | `0x18F8570` | `()` |
| UnlockAllShopItems | | `0x18F8BD0` | `(bool)` |
| SetGravity | `0x2597D20` | `0x18F1420` | `(uint64 *id, const float vec[4])`, physics component vtable +720 |
| SetAnimSpeedScale | `0x2596570` | `0x18F33D0` | `(uint64 *id, float scale)` |
| SetLandingDamageEnabled | `0x257A780` | `0x1910830` | `(uint64 *id, bool)` |
| SetImmuneToCollisions | `0x2597820` | `0x18F0840` | `(uint64 *id, bool)`, byte +443 of a component |
| SetIgnoreSkillLock | `0x258F800` | `0x18F8EE0` | `(bool)`, byte +592 of the skill manager |
| SetNumberOfWeaponSlots | `0x2580060` | `0x1907E40` | `(uint64 *id, uint count)` |

Leads, not in the menu yet:

| Script name | Lua handler | Native | Notes |
|---|---|---|---|
| AddLootItem | `0x25898F0` | `0x1901890` | `(uint64 *id, uint item, int count)`; item ids come from the game data, not the eboot |
| AddRecipeQuantity | `0x2580430` | `0x1908490` | `bool (uint64 *id, uint64 recipe, int count)` |
| SetRecipeUnlocked | `0x2580230` | `0x19087D0` | `(uint64 *id, bool, uint64 recipe)` |

`src/game.c` checks the first 32 bytes of each of these against the 1.08 eboot before it
calls anything.

## Data

| What | Path |
|---|---|
| God mode level | `[[[0x3753C80] + 0x30] + 0x68] + 0x34` |
| Unlimited ammo | same block, `+ 0x38` |
| Game speed (float) | `[[0x374E350] + 0x10] + 0x8AC` |
| Game clock | `[0x374E350] + 0x10` |
| Player count | `[0x36F7550] + 0x10` |
| Online flag (chooses which SetTimeOfDay) | byte `[0x36C7528] + 8` |

## Stubbed in the retail build

| Script name | Why it is not in the menu |
|---|---|
| SetCraftingUnlockAll, SetCraftingFulfill | both call the empty `0x18DD1F0` |
| Debug draw functions | empty functions |
| DrawTextToScreen (`0x259CC90`), DrawFixedTextToScreen (`0x259C530`) | both call the empty `0x18DD1F0` |

## Display

| What | Value |
|---|---|
| Buffer setup | `0x7C0B00`: 2 buffers, `sceVideoOutSetBufferAttribute(attr, 0x88000000, 0, 0, w, h, w)` |
| Pixel format | `0x88000000`, 10-bit A2R10G10B10 sRGB |
| Tiling | mode 0 (tiled), so CPU drawing needs a GPU tiling layout |
| Present | `sceGnmSubmitAndFlipCommandBuffers`, called from `0x1C0ADA0` |

## Engine debug drawing (used by the in-game renderer)

| What | Address | Notes |
|---|---|---|
| Debug draw object | global `0x370DDB0` | created at start-up by `0x8308F0` (called from `0x56095C`) |
| Its vtable | `0x34B44C0` | slot 9 `DrawText`, slot 10 `DrawLine`, slot 11 `DrawTriangle` |
| DrawText | `0x831000` | `(self, float pos[3], vec4 *color, const char *text, bool)`; bool → entry flags 2, else 1; color is gamma'd with `powf(c, 2.2)`; color must be 16-byte aligned |
| DrawLine | `0x8311E0` | `(self, float a[3], float b[3], vec4 *color)` |
| DrawTriangle | `0x831320` | `(self, a[3], b[3], c[3], vec4 *color, bool)`; bool goes to the primitive batch |
| Frame clear | `0x830700` | `(self)`: clears the three scene objects below; the renderer replaces it |
| Scene text | pool `0x36F8E30`, handle `self+8` | get `0x1ED2D20`, clear `0x767EB0`, add `0x767CF0` |
| Scene lines | pool `0x36F8D90`, handle `self+0xC` | get `0x1ED1B20`, clear `0x767C10` |
| Scene triangles | pool `0x36FA6B0`, handle `self+0x10` | get `0x1ED63B0`, clear `0x76E870` |
| AddText | `0x767CF0` | `(text, float pos[3], vec4 *color, uint flags, const char *)`; 48-byte entries `{flags, x, y, z, color, len<<32 | offset}`; game HUD callers pass flags `0x103` and z `0.5` |
| Text renderer | ctor `0x8CF6B0` | `CSceneDebugTextRenderer`: `DebugText` shader, `ViewportSizeLocal` constant, font bank `DebugFontsBank` (`0x8CFAF0`) |

Not yet confirmed on a console: which entry flags mean screen space, the coordinate units, and
what DrawTriangle's bool does. Settings > Display exposes each choice.

## HUD text

| What | Notes |
|---|---|
| ShowTutorialBox handler `0x25738E0` | native `0x19167A0` → `0x10477F0`; takes a key, two string-table IDs, a reference ID and a callback name |
| String table lookup | `0x6E0560(out, table [0x36F5B48], id, ...)`; text comes from IDs, not raw strings |
| HUD movies named in the eboot | `ui\singleplayer\hud\tutorial\h_tutorialmessagebox.feu`, `UI\Singleplayer\Menu\DebugMenu\M_DebugMenu.feu` |

## Leads not used yet

| Script name | Location |
|---|---|
| CheatSetAmmoToPlayer | handler `0x25809C0`, native `0x190AF30` |

## UI (for the Flash renderer)

| What | Address |
|---|---|
| UICreatePlayer(name, EntityId) | `0x19148E0` |
| UILoadMovie(player, CPathID) | `0x1915330` |
| UICreateElement(player, symbol) | `0x19154C0` |
| UISetElementText(player, element, text) | `0x1915540` |
| Screen factory (debug menu is type 8) | `0xE01860` |
| Debug menu screen vtable | `0x352B7F0` (file values need `+ 0x400000`) |
| Debug menu item fill | `0xEBE100` |
| UI data: create object / set field | `0x68DC00` / `0x68DD60` |
| UI data: set string / set number / append | `0x68E970` / `0x68E8B0` / `0x68EB90` |

## FireUI HUD renderer (used by the in-game renderer)

Each Flash HUD layer has a renderer object; the menu adds its quads at the end of its frame.

| What | IDA address | Notes |
|---|---|---|
| Renderer vtable A | 0x348FFA0 | slot 2 begin display 0x6A4080, slot 3 end display 0x6A4220 (hooked) |
| Renderer vtable B | 0x348FE70 | slot 2 0x6A4030, slot 3 end display 0x6A4170 (hooked) |
| Slot 9 | 0x6A4BA0 | `void *lock(self, uint32_t *capacity)`, 20-byte vertices, capacity 132 |
| Slot 10 | 0x6A4BC0 | `draw(self, vertices, count)`, triangles, per-vertex color (format 4) |
| Slot 11 | 0x6A3B90 | set fill color from rgba bytes |
| Slot 12 | 0x6A62B0 | set bitmap fill (+0x120), NULL for solid |
| Slot 15 | 0x6A3C50 | set color transform `{add[4], mult[4]}` and blend; table 0x2D47A60, pass 1 for normal |
| Slot 16 | 0x6A62E0 | set texture (+0x128), NULL for solid |
| self + 0x110 | | CSceneFireUiPrimitives, set only between begin and end display |

Vertex format 4: `float x, y, u, v; uint8_t rgba[4]`.

## Imports

| What | Address | Notes |
|---|---|---|
| scePadReadState import slot | `0x3671AF0` | in the writable data segment; the menu hooks the controller by swapping this pointer (PLT stub `0x2D426F0`) |

## Free crafting (0.9.4)

Retail `SetCraftingFulfill` / `SetCraftingUnlockAll` natives are empty (`ret` at 0x18DD1F0), so crafting is patched in code.

`sub_171BA70(inventory, item)` returns how many of an item the player owns. The crafting call sites below become `mov eax, 999`:

| Site | Caller | Use |
|------|--------|-----|
| 0xE29BD8 | sub_E29960 | craftable hints |
| 0xEBD05D | (unnamed, 0xEBCxxx) | crafting menu owned count |
| 0xEBD798 | sub_EBD4B0 | crafting menu owned count |
| 0xF6A079 | sub_F69E30 | "can craft" notice |
| 0xFBA90C | sub_FBA5D0 | crafter "enough materials?" check |

`sub_FBA5D0` is the `CraftingRecipeCrafted` handler. Its `jz` at 0xFBA946 (`0F 84 6B 01 00 00`) becomes `jmp` (`E9 6C 01 00 00 90`) to 0xFBAAB7, skipping the loop that removes materials.

## One-shot unlocks (0.9.5)

All go through the game's own purchase path, so they save like normal purchases.

| IDA address | Use |
|---|---|
| 0x0FE6A00 | `GetShopComponent()` – player's purchase component C. Catalog at C+64 (count u32 C+72, 40-byte entries: +0 item, +28 id); item+16 owned, *(item+24)+8 max |
| 0x10DD4A0 | `Purchase(C, int *id, charge, remote)` – buys one; returns 0 at max. Called with charge = 0 |
| 0x18D7530 | `GetShopItem(u16 index)` – shop definition or NULL; def+92 linked unlock id (-1 none) |
| 0x18D5C10 | `SetPossession(def, state, force)` – 2 = purchased, saved |
| 0x18D9A70 / 0x209F240 | list all crafting recipes / free the list. recipe+40 inventory id, recipe+152 max level |
| 0x171B8E0 | find inventory item by id (inventory = [player component+0x70]+0x10C8); item+208 type (2 = upgrade), item+152 level |
| 0x17798E0 / 0x1778960 | level an item up one step / activate it (what the crafting menu does) |

Skills = catalog entries that are not a shop weapon's unlock id.
