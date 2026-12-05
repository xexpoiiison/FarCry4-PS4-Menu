/* Far Cry 4 (PS4, update 1.08) game interface. See docs/addresses.md. */
#include "game.h"

#include <stddef.h>
#include <string.h>

#include <Common.h>
#include <orbis/libkernel.h>

/* Addresses are written as they appear in IDA (image base 0x400000). */
#define IDA_BASE 0x400000ULL

#define FN_GET_LOCAL_PLAYER_ID   0x18F4FD0ULL
#define FN_ADD_MONEY             0x190DCB0ULL
#define FN_GIVE_XP               0x1909C70ULL
#define FN_GIVE_SKILL_POINTS     0x1904330ULL
#define FN_SET_GOD_MODE          0x0B2FA00ULL
#define FN_SET_UNLIMITED_AMMO    0x0B2FB10ULL
#define FN_SET_TIME_SCALE        0x14A3EB0ULL
#define FN_GIVE_MEDPACKS         0x190B750ULL
#define FN_ADD_ARMOR             0x190BFA0ULL
#define FN_GET_POSITION          0x18F0D20ULL
#define FN_SET_POSITION          0x18F0F60ULL
#define FN_UNLOCK_SAFE_HOUSES    0x18F8570ULL
#define FN_UNLOCK_SHOP           0x18F8BD0ULL
#define FN_SET_TIME_OF_DAY_LOCAL 0x14AD880ULL
#define FN_SET_TIME_OF_DAY_NET   0x0B31520ULL
#define FN_GET_TIME_OF_DAY       0x18EB000ULL
#define FN_SET_GRAVITY           0x18F1420ULL
#define FN_SET_ANIM_SPEED        0x18F33D0ULL
#define FN_SET_LANDING_DAMAGE    0x1910830ULL
#define FN_SET_IGNORE_SKILL_LOCK 0x18F8EE0ULL
#define FN_SET_WEAPON_SLOTS      0x1907E40ULL
#define FN_SET_IMMUNE_COLLISIONS 0x18F0840ULL
#define FN_ENTITY_LOOKUP         0x1D698B0ULL /* (handle **out, world *, uint64 id) */
#define FN_PLAYER_COMPONENT_TYPE 0x20345E0ULL /* registers the type below */
#define FN_GET_COMPONENT         0x661DE0ULL  /* (entity *, type *) */
#define FN_RELEASE_HANDLE        0x518730ULL
#define PTR_ENTITY_WORLD         0x36F43F0ULL
#define PTR_PLAYER_COMPONENT     (0x3799B70ULL + 0x1C)

#define PTR_PLAYER_LIST          0x36F7550ULL
#define PTR_GAME_ROOT            0x3753C80ULL
#define PTR_TIME_MANAGER         0x374E350ULL
#define PTR_NETWORK_STATE        0x36C7528ULL

typedef uint64_t (*GetLocalPlayerId_t)(void);
typedef void (*AddMoney_t)(uint64_t *entity_id, uint32_t amount);
typedef void (*GiveXp_t)(uint64_t *entity_id, uint32_t amount, uint8_t flag);
typedef uint8_t (*GiveSkillPoints_t)(uint64_t *entity_id, uint32_t amount);
typedef void (*GiveMedpacks_t)(uint64_t *entity_id, uint32_t amount);
typedef void (*AddArmor_t)(uint64_t *entity_id, int32_t amount);
typedef void (*GetPosition_t)(float out[4], uint64_t *entity_id);
typedef void (*SetPosition_t)(uint64_t *entity_id, const float position[4]);
typedef void (*UnlockSafeHouses_t)(void);
typedef void (*UnlockShop_t)(uint8_t enabled);
typedef void (*SetTimeOfDayLocal_t)(void *clock, uint32_t hour, uint32_t minute, uint32_t second);
typedef void (*SetTimeOfDayNet_t)(uint32_t hour, uint32_t minute, uint32_t second);
typedef void (*GetTimeOfDay_t)(float out[4]);
typedef void (*SetGravity_t)(uint64_t *entity_id, const float gravity[4]);
typedef void (*SetAnimSpeed_t)(uint64_t *entity_id, float scale);
typedef void (*SetEntityFlag_t)(uint64_t *entity_id, uint8_t enabled);
typedef void (*SetIgnoreSkillLock_t)(uint8_t enabled);
typedef void (*SetWeaponSlots_t)(uint64_t *entity_id, uint32_t count);
typedef void (*EntityLookup_t)(uint8_t **handle, void *world, uint64_t entity_id);
typedef void (*RegisterType_t)(void);
typedef uint8_t *(*GetComponent_t)(uint8_t *entity, void *type);
typedef void (*ReleaseHandle_t)(uint8_t *handle);

typedef struct {
    uint64_t address;
    const char *hex; /* first 32 bytes of the function in the 1.08 eboot */
} Signature;

static const Signature k_signatures[] = {
    { FN_GET_LOCAL_PLAYER_ID,   "554889e54156534883ec104c8b35aeb3d701498b06488945e8488d056025e001" },
    { FN_ADD_MONEY,             "554889e54157415641554154534883ec784189f7488b05c526d601488b004889" },
    { FN_GIVE_XP,               "554889e541574156534883ec784189d64189f7488b050667d601488b00488945" },
    { FN_GIVE_SKILL_POINTS,     "554889e54157415641554154534883ec184189f64c8b2d45c0d601498b450048" },
    { FN_SET_GOD_MODE,          "554889e5535089fbe88393b1004889c7e8bb201b01488b4068895834488d057d" },
    { FN_SET_UNLIMITED_AMMO,    "554889e54157415641554154534881ecf800000089fb488b056308b402488b00" },
    { FN_SET_TIME_SCALE,        "c5f057c9c5f82ec17208c5fa1187ac080000c3666666662e0f1f840000000000" },
    { FN_GIVE_MEDPACKS,         "554889e54157415641554154534883ec184189f6488b05254cd601488b004889" },
    { FN_ADD_ARMOR,             "554889e5415741564154534883ec204189f64c8b25d743d601498b0424488945" },
    { FN_GET_POSITION,          "554889e541574156534883ec184989fe4c8b3d59f6d701498b07488945e0488b" },
    { FN_SET_POSITION,          "554889e541574156534883ec284889f34c8b3d19f4d701498b07488945e0488b" },
    { FN_UNLOCK_SAFE_HOUSES,    "488d05b9a6dc01488b0031ff80786000740a488d052779e101488b384885ff74" },
    { FN_UNLOCK_SHOP,           "554889e5415741564155415453504189fe488d0548a0dc01488b0831c0807960" },
    { FN_SET_TIME_OF_DAY_LOCAL, "554889e54157415641554154534883ec184189ce4189d74189f44889fb488b05" },
    { FN_SET_TIME_OF_DAY_NET,   "554889e5415741564155415453504189d64189f74189fc4c8d2d12cec102498b" },
    { FN_GET_TIME_OF_DAY,       "554889e5415741564154534883ec204989ff4c8b257753d801498b0424488945" },
    { FN_SET_GRAVITY,           "554889e54157415641554154534883ec184989f74c8b2555efd701498b042448" },
    { FN_SET_ANIM_SPEED,        "554889e541574156534883ec18c5fa1145d4488b05a7cfd701488b00488945e0" },
    { FN_SET_LANDING_DAMAGE,    "554889e5415741564154534883ec104189f64c8b2547fbd501498b0424488945" },
    { FN_SET_IGNORE_SKILL_LOCK, "488d05499ddc01488b0831c080796000740a488d05e7c8e101488b004885c074" },
    { FN_SET_WEAPON_SLOTS,      "554889e5415741564154534883ec104189f64c8b253785d601498b0424488945" },
    { FN_SET_IMMUNE_COLLISIONS, "554889e5415741564154534883ec104189f64c8b2537fbd701498b0424488945" },
    { FN_ENTITY_LOOKUP,         "554889e5415741564154534883ec104989d64889f34989ff4c8b25c16a900149" },
    { FN_PLAYER_COMPONENT_TYPE, "554889e5415741564154534883ec104c8b359abd6301498b06488945d84c8d3d" },
    { FN_GET_COMPONENT,         "554889e54157415641554154534883ec184989f54989fe488b0592e50003488b" },
    { FN_RELEASE_HANDLE,        "554889e553504889fb4885db74164889dfe8eafdffff4889df4883c4085b5de9" },
};

static uint64_t g_base;

static void *game_address(uint64_t ida_address)
{
    return (void *)(g_base + (ida_address - IDA_BASE));
}

static uint8_t *read_pointer(const void *address)
{
    return *(uint8_t *const *)address;
}

static int hex_digit(char c)
{
    if (c >= '0' && c <= '9') return c - '0';
    if (c >= 'a' && c <= 'f') return c - 'a' + 10;
    if (c >= 'A' && c <= 'F') return c - 'A' + 10;
    return -1;
}

static bool matches(const uint8_t *code, const char *hex)
{
    for (size_t i = 0; hex[i * 2] && hex[i * 2 + 1]; i++) {
        int high = hex_digit(hex[i * 2]);
        int low = hex_digit(hex[i * 2 + 1]);
        if (high < 0 || low < 0 || code[i] != (uint8_t)(high << 4 | low))
            return false;
    }
    return true;
}

bool game_init(uint64_t base_address)
{
    g_base = base_address;

    for (size_t i = 0; i < sizeof(k_signatures) / sizeof(k_signatures[0]); i++) {
        if (!matches(game_address(k_signatures[i].address), k_signatures[i].hex)) {
            g_base = 0;
            return false;
        }
    }
    return true;
}

bool game_is_solo_ready(void)
{
    if (!g_base)
        return false;

    uint8_t *list = read_pointer(game_address(PTR_PLAYER_LIST));
    if (!list)
        return false;

    /* Co-op and PvP have more than one entry; every feature stays inert there. */
    if (*(uint32_t *)(list + 0x10) != 1)
        return false;

    uint8_t *entries = read_pointer(list + 0x08);
    return entries && read_pointer(entries);
}

/* Settings block holding the god mode level (+0x34) and ammo flag (+0x38). */
static uint8_t *cheat_settings(void)
{
    if (!g_base)
        return NULL;

    uint8_t *root = read_pointer(game_address(PTR_GAME_ROOT));
    if (!root)
        return NULL;

    uint8_t *manager = read_pointer(root + 0x30);
    if (!manager)
        return NULL;

    return read_pointer(manager + 0x68);
}

bool game_set_god_mode(uint32_t level)
{
    uint8_t *settings = cheat_settings();
    if (!settings)
        return false;

    *(volatile uint32_t *)(settings + 0x34) = level;
    return true;
}

bool game_set_unlimited_ammo(bool enabled)
{
    uint8_t *settings = cheat_settings();
    if (!settings)
        return false;

    *(volatile uint32_t *)(settings + 0x38) = enabled ? 1 : 0;
    return true;
}

/* Other switches in the same developer cheat block. The offsets come from the
 * block's own reflection table (registered at 0x1645A80), which also gives
 * UnlimitedAmmo +0x38 and MercsGodMode +0x54, both confirmed by the code that
 * reads them. */
static bool set_cheat(uint32_t offset, bool enabled)
{
    uint8_t *settings = cheat_settings();
    if (!settings || !game_is_solo_ready())
        return false;

    *(volatile uint32_t *)(settings + offset) = enabled ? 1 : 0;
    return true;
}

bool game_set_unlimited_reliability(bool enabled) { return set_cheat(0x3C, enabled); }
bool game_set_all_weapons(bool enabled)           { return set_cheat(0x40, enabled); }
bool game_set_ignore_player(bool enabled)         { return set_cheat(0x44, enabled); }

/* ---- Code patches -------------------------------------------------------- */

#define FN_DEBUG_FALSE 0x1CBB930ULL /* shared "return 0", the retail answer to "unlock everything?" */
#define PAGE_SIZE_CODE 0x4000ULL
#define PROT_READ_EXEC 0x5
#define PROT_ALL       0x7

/* Calls to FN_DEBUG_FALSE in the skills screen. Each is `call rel32` followed by a
 * test of al; the patch makes it `mov al, 1` so every skill reads as unlocked. */
static const uint64_t k_skill_sites[] = { 0xFE4629ULL, 0xFE6BE6ULL, 0xFE8A06ULL, 0xFE9967ULL, 0xFE9A92ULL };
static const uint8_t k_true_call[5] = { 0xB0, 0x01, 0x90, 0x90, 0x90 };

/* Byte compare that cannot become a libc call: clang turns memcmp(...) == 0 with a
 * variable length into bcmp, which the PS4's libc does not export, and an
 * unresolved import stops the whole plugin from loading. */
static bool same_bytes(const void *a, const void *b, size_t length)
{
    const volatile uint8_t *x = a;
    const volatile uint8_t *y = b;
    for (size_t i = 0; i < length; i++) {
        if (x[i] != y[i])
            return false;
    }
    return true;
}

static bool write_code(uint64_t ida_address, const uint8_t *bytes, size_t length)
{
    uint8_t *target = game_address(ida_address);
    uint64_t start = (uint64_t)target & ~(PAGE_SIZE_CODE - 1);
    uint64_t end = ((uint64_t)target + length + PAGE_SIZE_CODE - 1) & ~(PAGE_SIZE_CODE - 1);

    if (sceKernelMprotect((void *)start, end - start, PROT_ALL) == 0) {
        memcpy(target, bytes, length);
        sceKernelMprotect((void *)start, end - start, PROT_READ_EXEC);
    } else {
        struct proc_rw request;
        request.address = (uint64_t)target;
        request.data = (void *)bytes;
        request.length = length;
        request.write_flags = 1;
        if (sys_sdk_proc_rw(&request) != 0)
            return false;
    }
    return same_bytes(target, bytes, length);
}

static bool is_debug_call(uint64_t ida_address)
{
    const uint8_t *code = game_address(ida_address);
    if (code[0] != 0xE8)
        return false;
    int32_t relative;
    memcpy(&relative, code + 1, sizeof(relative));
    return ida_address + 5 + (int64_t)relative == FN_DEBUG_FALSE;
}

static bool is_patched(uint64_t ida_address)
{
    return same_bytes(game_address(ida_address), k_true_call, sizeof(k_true_call));
}

bool game_set_unlock_all_skills(bool enabled)
{
    if (!g_base)
        return false;

    /* Every site must be either the original call or our patch before any is touched. */
    for (size_t i = 0; i < sizeof(k_skill_sites) / sizeof(k_skill_sites[0]); i++) {
        if (!is_debug_call(k_skill_sites[i]) && !is_patched(k_skill_sites[i]))
            return false;
    }

    bool ok = true;
    for (size_t i = 0; i < sizeof(k_skill_sites) / sizeof(k_skill_sites[0]); i++) {
        uint64_t site = k_skill_sites[i];
        uint8_t bytes[5];
        if (enabled) {
            memcpy(bytes, k_true_call, sizeof(bytes));
        } else {
            int32_t relative = (int32_t)(FN_DEBUG_FALSE - (site + 5));
            bytes[0] = 0xE8;
            memcpy(bytes + 1, &relative, sizeof(relative));
        }
        if (!same_bytes(game_address(site), bytes, sizeof(bytes)))
            ok = write_code(site, bytes, sizeof(bytes)) && ok;
    }
    return ok;
}

/* Free crafting. The five crafting call sites that ask "how many of this item do
 * you own?" (sub_171BA70) are given a fixed 999 instead, so the menu shows every
 * recipe as affordable and the craft check passes; the jump in the crafter that
 * enters the "take the materials" loop is made unconditional past it. Nothing else
 * in the game calls through these sites, so inventory counts elsewhere are real. */
typedef struct {
    uint64_t site;
    uint8_t  length;
    uint8_t  original[6];
    uint8_t  patched[6];
} CodePatch;

#define OWN_999 { 0xB8, 0xE7, 0x03, 0x00, 0x00 }
static const CodePatch k_crafting_patches[] = {
    { 0xE29BD8ULL, 5, { 0xE8, 0x93, 0x1E, 0x8F, 0x00 }, OWN_999 }, /* craftable hints */
    { 0xEBD05DULL, 5, { 0xE8, 0x0E, 0xEA, 0x85, 0x00 }, OWN_999 }, /* menu: owned count */
    { 0xEBD798ULL, 5, { 0xE8, 0xD3, 0xE2, 0x85, 0x00 }, OWN_999 }, /* menu: owned count */
    { 0xF6A079ULL, 5, { 0xE8, 0xF2, 0x19, 0x7B, 0x00 }, OWN_999 }, /* "can craft" notice */
    { 0xFBA90CULL, 5, { 0xE8, 0x5F, 0x11, 0x76, 0x00 }, OWN_999 }, /* crafter: enough? */
    { 0xFBA946ULL, 6, { 0x0F, 0x84, 0x6B, 0x01, 0x00, 0x00 },
                      { 0xE9, 0x6C, 0x01, 0x00, 0x00, 0x90 } },   /* crafter: skip taking */
};

static bool apply_patches(const CodePatch *patches, size_t count, bool enabled)
{
    if (!g_base)
        return false;

    /* Every site must hold either the original bytes or the patch before any is touched. */
    for (size_t i = 0; i < count; i++) {
        const uint8_t *code = game_address(patches[i].site);
        if (!same_bytes(code, patches[i].original, patches[i].length) &&
            !same_bytes(code, patches[i].patched, patches[i].length))
            return false;
    }

    bool ok = true;
    for (size_t i = 0; i < count; i++) {
        const uint8_t *bytes = enabled ? patches[i].patched : patches[i].original;
        if (!same_bytes(game_address(patches[i].site), bytes, patches[i].length))
            ok = write_code(patches[i].site, bytes, patches[i].length) && ok;
    }
    return ok;
}

bool game_set_free_crafting(bool enabled)
{
    return apply_patches(k_crafting_patches, sizeof(k_crafting_patches) / sizeof(k_crafting_patches[0]), enabled);
}

static uint8_t *game_clock(void)
{
    if (!g_base)
        return NULL;

    uint8_t *manager = read_pointer(game_address(PTR_TIME_MANAGER));
    if (!manager)
        return NULL;

    return read_pointer(manager + 0x10);
}

bool game_set_time_scale(float scale)
{
    uint8_t *clock = game_clock();
    if (!clock || !(scale >= 0.0f))
        return false;

    *(volatile float *)(clock + 0x8AC) = scale;
    return true;
}

static bool local_player(uint64_t *entity_id)
{
    if (!game_is_solo_ready())
        return false;

    *entity_id = ((GetLocalPlayerId_t)game_address(FN_GET_LOCAL_PLAYER_ID))();
    return *entity_id != UINT64_MAX;
}

bool game_add_money(uint32_t amount)
{
    uint64_t id;
    if (!local_player(&id))
        return false;

    ((AddMoney_t)game_address(FN_ADD_MONEY))(&id, amount);
    return true;
}

bool game_add_xp(uint32_t amount)
{
    uint64_t id;
    if (!local_player(&id))
        return false;

    ((GiveXp_t)game_address(FN_GIVE_XP))(&id, amount, 1);
    return true;
}

bool game_add_skill_points(uint32_t amount)
{
    uint64_t id;
    if (!local_player(&id))
        return false;

    return ((GiveSkillPoints_t)game_address(FN_GIVE_SKILL_POINTS))(&id, amount) != 0;
}

bool game_give_medkits(uint32_t amount)
{
    uint64_t id;
    if (!local_player(&id))
        return false;

    ((GiveMedpacks_t)game_address(FN_GIVE_MEDPACKS))(&id, amount);
    return true;
}

bool game_add_armor(int32_t amount)
{
    uint64_t id;
    if (!local_player(&id))
        return false;

    ((AddArmor_t)game_address(FN_ADD_ARMOR))(&id, amount);
    return true;
}

bool game_get_position(float position[3])
{
    uint64_t id;
    if (!local_player(&id))
        return false;

    float out[4] = { 0.0f, 0.0f, 0.0f, 0.0f };
    ((GetPosition_t)game_address(FN_GET_POSITION))(out, &id);
    position[0] = out[0];
    position[1] = out[1];
    position[2] = out[2];
    return true;
}

bool game_set_position(const float position[3])
{
    uint64_t id;
    if (!local_player(&id))
        return false;

    const float in[4] = { position[0], position[1], position[2], 0.0f };
    ((SetPosition_t)game_address(FN_SET_POSITION))(&id, in);
    return true;
}

bool game_get_time_of_day(uint32_t *hour, uint32_t *minute, uint32_t *second)
{
    if (!game_is_solo_ready() || !game_clock())
        return false;

    float out[4] = { 0.0f, 0.0f, 0.0f, 0.0f };
    ((GetTimeOfDay_t)game_address(FN_GET_TIME_OF_DAY))(out);
    *hour = (uint32_t)out[0];
    *minute = (uint32_t)out[1];
    *second = (uint32_t)out[2];
    return true;
}

bool game_set_time_of_day(uint32_t hour, uint32_t minute, uint32_t second)
{
    if (!game_is_solo_ready() || hour > 23 || minute > 59 || second > 59)
        return false;

    /* Same branch the SetTimeOfDay script function takes. */
    uint8_t *network = read_pointer(game_address(PTR_NETWORK_STATE));
    if (network && network[8]) {
        ((SetTimeOfDayNet_t)game_address(FN_SET_TIME_OF_DAY_NET))(hour, minute, second);
        return true;
    }

    uint8_t *clock = game_clock();
    if (!clock)
        return false;

    ((SetTimeOfDayLocal_t)game_address(FN_SET_TIME_OF_DAY_LOCAL))(clock, hour, minute, second);
    return true;
}

bool game_unlock_all_safe_houses(void)
{
    if (!game_is_solo_ready())
        return false;

    ((UnlockSafeHouses_t)game_address(FN_UNLOCK_SAFE_HOUSES))();
    return true;
}

bool game_unlock_all_shop_items(void)
{
    if (!game_is_solo_ready())
        return false;

    ((UnlockShop_t)game_address(FN_UNLOCK_SHOP))(1);
    return true;
}

/* ---- Movement and abilities (script functions SetGravity, SetAnimSpeedScale, ...) ---- */

bool game_set_gravity(float z)
{
    uint64_t id;
    if (!local_player(&id))
        return false;

    const float gravity[4] = { 0.0f, 0.0f, z, 0.0f };
    ((SetGravity_t)game_address(FN_SET_GRAVITY))(&id, gravity);
    return true;
}

bool game_set_player_speed(float scale)
{
    uint64_t id;
    if (!local_player(&id) || !(scale > 0.0f))
        return false;

    ((SetAnimSpeed_t)game_address(FN_SET_ANIM_SPEED))(&id, scale);
    return true;
}

bool game_set_fall_damage(bool enabled)
{
    uint64_t id;
    if (!local_player(&id))
        return false;

    ((SetEntityFlag_t)game_address(FN_SET_LANDING_DAMAGE))(&id, enabled ? 1 : 0);
    return true;
}

bool game_set_collision_immunity(bool enabled)
{
    uint64_t id;
    if (!local_player(&id))
        return false;

    ((SetEntityFlag_t)game_address(FN_SET_IMMUNE_COLLISIONS))(&id, enabled ? 1 : 0);
    return true;
}

bool game_set_ignore_skill_lock(bool enabled)
{
    if (!game_is_solo_ready())
        return false;

    ((SetIgnoreSkillLock_t)game_address(FN_SET_IGNORE_SKILL_LOCK))(enabled ? 1 : 0);
    return true;
}

bool game_set_weapon_slots(uint32_t count)
{
    uint64_t id;
    if (!local_player(&id) || count < 1 || count > 4)
        return false;

    /* The game clamps the count to a cap (+360 of the inventory) that only the
     * holster upgrades raise, so the cap goes up first. The inventory is found the
     * way SetNumberOfWeaponSlots finds it. */
    uint8_t *handle = NULL;
    void *world = *(void **)game_address(PTR_ENTITY_WORLD);
    ((EntityLookup_t)game_address(FN_ENTITY_LOOKUP))(&handle, world, id);
    if (!handle)
        return false;

    bool raised = false;
    uint8_t *entity = read_pointer(handle + 0x10);
    if (entity) {
        ((RegisterType_t)game_address(FN_PLAYER_COMPONENT_TYPE))();
        uint8_t *component = ((GetComponent_t)game_address(FN_GET_COMPONENT))(
            entity, game_address(PTR_PLAYER_COMPONENT));
        uint8_t *base = component ? read_pointer(component + 0x70) : NULL;
        if (base) {
            volatile uint32_t *cap = (volatile uint32_t *)(base + 0x10C8 + 360);
            if (*cap < count)
                *cap = count;
            raised = true;
        }
    }
    if (--*(volatile int32_t *)(handle + 8) == 0)
        ((ReleaseHandle_t)game_address(FN_RELEASE_HANDLE))(handle);

    if (raised)
        ((SetWeaponSlots_t)game_address(FN_SET_WEAPON_SLOTS))(&id, count);
    return raised;
}
