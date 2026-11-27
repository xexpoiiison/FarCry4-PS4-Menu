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

## Data

| What | Path |
|---|---|
| God mode level | `[[[0x3753C80] + 0x30] + 0x68] + 0x34` |
| Unlimited ammo | same block, `+ 0x38` |
| Game speed (float) | `[[0x374E350] + 0x10] + 0x8AC` |
| Player count | `[0x36F7550] + 0x10` |

## Leads not used yet

| Script name | Location |
|---|---|
| CheatSetAmmoToPlayer | handler `0x25809C0`, native `0x190AF30` |
| GiveMedpacksToPlayer | handler `0x2580840`, native `0x190B750` |
| SetTimeOfDay | handler `0x25697D0` |
