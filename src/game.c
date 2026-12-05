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
#define FN_SHOP_COMPONENT        0x0FE6A00ULL /* () -> the player's purchase component */
#define FN_PURCHASE              0x10DD4A0ULL /* (component *, int *id, bool charge, bool remote) */
#define FN_SHOP_ITEM             0x18D7530ULL /* (uint16 index) -> shop item definition */
#define FN_SET_POSSESSION        0x18D5C10ULL /* (definition *, state, force); 2 = purchased */
#define FN_LIST_RECIPES          0x18D9A70ULL /* (list *) every crafting recipe */
#define FN_FREE_LIST             0x209F240ULL
#define FN_FIND_INVENTORY_ITEM   0x171B8E0ULL /* (inventory *, uint64 *id) */
#define FN_LEVEL_UP_ITEM         0x17798E0ULL /* (item *, step, threshold, max level) */
#define FN_ACTIVATE_ITEM         0x1778960ULL
#define FN_SHOP_ITEM_KIND        0x1005E60ULL /* (unused, index): which buy path the shop uses */
#define FN_ITEM_CATEGORY         0x18D7810ULL /* (u8 category) -> category object, +16 its name hash */
#define FN_PLAYER_STATE          0x0FA72E0ULL /* () -> player state component; +8 entity handle */
#define FN_MAP_COMPONENT_TYPE    0x208F900ULL /* registers the map component type below */
#define PTR_MAP_COMPONENT        0x379C528ULL
#define FN_GIVE_KARMA            0x10DA430ULL /* (progression *, amount, force, popup) */
#define PTR_CATEGORY_SYRINGE_A   0x371E1C8ULL /* shop categories bought as stock, not owned: */
#define PTR_CATEGORY_SYRINGE_B   0x371E1F4ULL
#define PTR_CATEGORY_STOCK_A     0x371E1CCULL
#define PTR_CATEGORY_STOCK_B     0x371E1F8ULL
#define PTR_POSSESSION_ROOT      (0x375EA88ULL + 0x10) /* saved shop states: tree root */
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
typedef uint8_t *(*GetShopComponent_t)(void);
typedef uint8_t (*Purchase_t)(uint8_t *component, int32_t *id, uint8_t charge, uint64_t remote);
typedef uint8_t *(*GetShopItem_t)(uint32_t index);
typedef void (*SetPossession_t)(uint8_t *definition, int32_t state, uint8_t force);
typedef struct { uint8_t **data; uint64_t meta; } GameList; /* count in the low 32 bits of meta */
typedef void (*ListRecipes_t)(GameList *list);
typedef void (*FreeList_t)(GameList *list);
typedef uint8_t *(*FindInventoryItem_t)(uint8_t *inventory, uint64_t *id);
typedef void (*LevelUpItem_t)(uint8_t *item, int32_t step, uint32_t threshold, uint32_t max_level);
typedef void (*ActivateItem_t)(uint8_t *item);
typedef uint32_t (*ShopItemKind_t)(void *unused, uint32_t index);
typedef uint8_t *(*ItemCategory_t)(uint32_t category);
typedef uint8_t *(*PlayerState_t)(void);
typedef void (*GiveKarma_t)(uint8_t *progression, int32_t amount, bool force, bool popup);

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
    { FN_SHOP_COMPONENT,        "554889e541574156534883ec184c8b3d7c996802498b07488945e0488d050ec2" },
    { FN_PURCHASE,              "554889e54157415641554154534883ec688955844989f64989fc488b05cf2e59" },
    { FN_SHOP_ITEM,             "554889e541574156534883ec184c8b3d4c8ed901498b07488945e0488d0546ad" },
    { FN_SET_POSSESSION,        "554889e5415741564154534883ec304189d74189f64889fb488b0561a7d90148" },
    { FN_LIST_RECIPES,          "554889e54157415641554154534883ec584989fc488b050569d901488b004889" },
    { FN_FREE_LIST,             "554889e5534883ec38488b1d40115d01488b03488945f048897dc848897dd048" },
    { FN_FIND_INVENTORY_ITEM,   "554889e5415741564154534883ec204989fe4c8b3d974af501498b07488945d8" },
    { FN_LEVEL_UP_ITEM,         "554889e54157415641554154534881ec9800000089cb4189d74189f44989fe48" },
    { FN_ITEM_CATEGORY,        "554889e541574156534883ec184c8b3d6c8bd901498b07488945e0488d0566aa" },
    { FN_PLAYER_STATE,         "554889e541574156534883ec184c8b3d9c906c02498b07488945e0488d052eb9" },
    { FN_MAP_COMPONENT_TYPE,   "554889e5415741564154534883ec104c8b357a0a5e01498b06488945d84c8d3d" },
    { FN_SHOP_ITEM_KIND,        "554889e5415741564154534883ec40488b051aa56602488b00488945d889f7e8" },
    { FN_GIVE_KARMA,            "554889e54157415641554154534881ec880000004189cc4189d64189f74889fb" },
    { FN_ACTIVATE_ITEM,         "554889e54157415641554154534881ec480100004989ff488b05127aef01488b" },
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

/* ---- Permanent unlocks ----------------------------------------------------
 * Everything here goes through the game's own purchase path, so it is written to
 * the save like a normal purchase. The player's purchase component holds a catalog
 * (+64, count +72, 40-byte entries: +0 item, +28 id) of everything that can be
 * owned: skills and the unlocks behind shop weapons. Buying with charge = 0 is how
 * the game hands out story and level rewards. */

#define SHOP_ITEM_INDICES 0x10000 /* shop items are looked up by a 16-bit index */
#define MAX_WEAPON_IDS    1024
#define MAX_LEVEL_STEPS   10

static uint8_t *shop_component(void)
{
    if (!game_is_solo_ready())
        return NULL;
    return ((GetShopComponent_t)game_address(FN_SHOP_COMPONENT))();
}

/* Buys one catalog entry up to its maximum count. Returns true if anything was bought. */
static bool buy_entry(uint8_t *component, uint8_t *entry)
{
    uint8_t *item = read_pointer(entry);
    if (!item)
        return false;

    int32_t id = *(int32_t *)(entry + 28);
    uint8_t *data = read_pointer(item + 24);
    uint32_t max = data ? *(uint32_t *)(data + 8) : 1;
    bool bought = false;
    for (int i = 0; i < MAX_LEVEL_STEPS && *(volatile uint32_t *)(item + 16) < max; i++) {
        if (!((Purchase_t)game_address(FN_PURCHASE))(component, &id, 0, 0))
            break;
        bought = true;
    }
    return bought;
}

static uint8_t *find_entry(uint8_t *component, int32_t id)
{
    uint8_t *entries = read_pointer(component + 64);
    uint32_t count = *(uint32_t *)(component + 72);
    for (uint32_t i = 0; entries && i < count; i++) {
        if (*(int32_t *)(entries + 40 * i + 28) == id)
            return entries + 40 * i;
    }
    return NULL;
}

/* Walks every shop item that hands out an unlock (weapons and their kin). */
static int shop_unlock_ids(int32_t *ids, int capacity)
{
    int count = 0;
    for (uint32_t index = 0; index < SHOP_ITEM_INDICES && count < capacity; index++) {
        uint8_t *definition = ((GetShopItem_t)game_address(FN_SHOP_ITEM))(index);
        if (!definition)
            continue;
        int32_t id = *(int32_t *)(definition + 92);
        if (id != -1)
            ids[count++] = id;
    }
    return count;
}

/* The shop's buy path by kind: 0 weapons, 1 and 6 attachments and paints - buying
 * one just sets the saved "bought" state. */
static bool kind_is_owned_outright(uint32_t kind)
{
    return kind == 0 || kind == 1 || kind == 6;
}

#define KIND_UNKNOWN 0xFFFFFFFFu

/* The game's kind lookup reads the item's category without checking it exists (it
 * only ever asks about items on sale), so items with no category are skipped here -
 * asking about one crashed every button that walks the shop. */
static uint32_t item_kind(uint8_t *definition, uint32_t index)
{
    if (!((ItemCategory_t)game_address(FN_ITEM_CATEGORY))(*(definition + 25)))
        return KIND_UNKNOWN;
    return ((ShopItemKind_t)game_address(FN_SHOP_ITEM_KIND))(NULL, index);
}

/* Kinds 2, 3 and 5 go through the shop's general item purchase: it hands out the
 * item's unlock and marks it bought (maps included - a bought map is a revealed
 * map). Syringes and other stock-type items take the same path but are bought as
 * stock and never owned; those, ammo (kind 4) and kind 7 are left alone. */
static bool is_one_time_item(uint8_t *definition, uint32_t kind)
{
    if (kind != 2 && kind != 3 && kind != 5)
        return false;
    if (*(definition + 224))
        return false;
    uint8_t *category = ((ItemCategory_t)game_address(FN_ITEM_CATEGORY))(*(definition + 25));
    if (category) {
        uint32_t name = *(uint32_t *)(category + 16);
        if (name == *(uint32_t *)game_address(PTR_CATEGORY_SYRINGE_A) ||
            name == *(uint32_t *)game_address(PTR_CATEGORY_SYRINGE_B) ||
            name == *(uint32_t *)game_address(PTR_CATEGORY_STOCK_A) ||
            name == *(uint32_t *)game_address(PTR_CATEGORY_STOCK_B))
            return false;
    }
    return true;
}

/* Puts an item back to plain "unlocked" (state 1), in the item and in the saved
 * map. The game's own setter only ever raises the state. */
static void lower_to_unlocked(uint8_t *definition)
{
    *(volatile int32_t *)(definition + 292) = 1;
    uint16_t key = *(uint16_t *)(definition + 20);
    uint8_t *found = NULL;
    uint8_t *node = read_pointer(game_address(PTR_POSSESSION_ROOT));
    for (int depth = 0; node && depth < 64; depth++) {
        if (*(uint16_t *)(node + 28) < key) {
            node = read_pointer(node + 8);
        } else {
            found = node;
            node = read_pointer(node);
        }
    }
    if (found && *(uint16_t *)(found + 28) == key)
        *(volatile int32_t *)(found + 32) = 1;
}

/* The player's map component: lists the shop indices that are maps. */
static uint8_t *map_component(void)
{
    uint8_t *state = ((PlayerState_t)game_address(FN_PLAYER_STATE))();
    uint8_t *handle = state ? read_pointer(state + 8) : NULL;
    uint8_t *entity = handle ? read_pointer(handle + 16) : NULL;
    if (!entity)
        return NULL;
    ((RegisterType_t)game_address(FN_MAP_COMPONENT_TYPE))();
    return ((GetComponent_t)game_address(FN_GET_COMPONENT))(entity, game_address(PTR_MAP_COMPONENT));
}

/* Same test as the shop (0xBF5DC0): the lists hold item keys (definition +20). */
static bool is_map(uint8_t *maps, uint32_t key)
{
    for (int list = 0; maps && list < 2; list++) {
        uint32_t *ids = (uint32_t *)read_pointer(maps + 64 + 16 * list);
        uint32_t count = *(uint32_t *)(maps + 72 + 16 * list);
        for (uint32_t i = 0; ids && i < count; i++) {
            if (ids[i] == key)
                return true;
        }
    }
    return false;
}

/* Buys every one-time shop item of one sort: maps, or everything else. A map is
 * anything the map component lists, or kind 7 (the shop's map path). */
static int buy_items(bool want_maps)
{
    uint8_t *component = shop_component();
    if (!component)
        return -1;
    uint8_t *maps = map_component();

    int bought = 0;
    for (uint32_t index = 0; index < SHOP_ITEM_INDICES; index++) {
        uint8_t *definition = ((GetShopItem_t)game_address(FN_SHOP_ITEM))(index);
        if (!definition)
            continue;
        uint32_t kind = item_kind(definition, index);
        if (kind == KIND_UNKNOWN)
            continue;
        bool map = kind == 7 || is_map(maps, *(uint16_t *)(definition + 20));
        if (map != want_maps)
            continue;
        if (map ? *(definition + 224) != 0 : !is_one_time_item(definition, kind))
            continue;
        if (*(volatile int32_t *)(definition + 292) >= 2)
            continue;
        /* Only the saved "bought" state is written, like the weapons button. */
        ((SetPossession_t)game_address(FN_SET_POSSESSION))(definition, 2, 1);
        if (*(volatile int32_t *)(definition + 292) == 2)
            bought++;
    }
    return bought;
}

int game_buy_all_maps(void) { return buy_items(true); }
int game_buy_all_items(void) { return buy_items(false); }

int game_purchase_all_weapons(void)
{
    uint8_t *component = shop_component();
    if (!component)
        return -1;

    int bought = 0;
    for (uint32_t index = 0; index < SHOP_ITEM_INDICES; index++) {
        uint8_t *definition = ((GetShopItem_t)game_address(FN_SHOP_ITEM))(index);
        if (!definition)
            continue;
        uint32_t kind = item_kind(definition, index);
        if (kind == KIND_UNKNOWN)
            continue;
        int32_t before = *(volatile int32_t *)(definition + 292);

        if (!kind_is_owned_outright(kind)) {
            /* Stock-type items (syringes, ammo...) must stay buyable: undo 1.0.0/1.0.1
             * marking them bought. Maps and other one-time items have their own buttons. */
            if (before == 2 && !is_one_time_item(definition, kind))
                lower_to_unlocked(definition);
            else if (before < 1)
                ((SetPossession_t)game_address(FN_SET_POSSESSION))(definition, 1, 0);
            continue;
        }

        /* Weapons that hand out an unlock (signature weapons) get it. */
        int32_t unlock_id = *(int32_t *)(definition + 92);
        if (unlock_id != -1) {
            uint8_t *entry = find_entry(component, unlock_id);
            if (entry)
                buy_entry(component, entry);
        }
        /* State 3 is "fitted" for attachments; leave it. */
        if (before < 2)
            ((SetPossession_t)game_address(FN_SET_POSSESSION))(definition, 2, 1);
        if (before < 2 && *(volatile int32_t *)(definition + 292) == 2)
            bought++;
    }
    return bought;
}

/* Skills: everything in the catalog that is not a shop weapon's unlock. */
int game_unlock_all_skills_now(void)
{
    uint8_t *component = shop_component();
    if (!component)
        return -1;

    static int32_t weapon_ids[MAX_WEAPON_IDS];
    int weapon_count = shop_unlock_ids(weapon_ids, MAX_WEAPON_IDS);

    int bought = 0;
    uint32_t count = *(uint32_t *)(component + 72);
    for (uint32_t i = 0; i < count; i++) {
        uint8_t *entries = read_pointer(component + 64); /* re-read: buying may grow other lists */
        if (!entries)
            break;
        uint8_t *entry = entries + 40 * i;
        int32_t id = *(int32_t *)(entry + 28);
        bool weapon = false;
        for (int w = 0; w < weapon_count && !weapon; w++)
            weapon = weapon_ids[w] == id;
        if (!weapon && buy_entry(component, entry))
            bought++;
    }
    return bought;
}

/* Every catalog entry, skills and weapon unlocks alike. */
int game_buy_whole_catalog(void)
{
    uint8_t *component = shop_component();
    if (!component)
        return -1;

    int bought = 0;
    uint32_t count = *(uint32_t *)(component + 72);
    for (uint32_t i = 0; i < count; i++) {
        uint8_t *entries = read_pointer(component + 64);
        if (!entries)
            break;
        if (buy_entry(component, entries + 40 * i))
            bought++;
    }
    return bought;
}

/* Crafted upgrades (pouches, holsters, wallet...): each inventory upgrade item is
 * levelled up to its recipe's maximum, the way the crafting menu does it. */
int game_max_all_upgrades(void)
{
    uint64_t id;
    if (!local_player(&id))
        return -1;

    uint8_t *handle = NULL;
    void *world = *(void **)game_address(PTR_ENTITY_WORLD);
    ((EntityLookup_t)game_address(FN_ENTITY_LOOKUP))(&handle, world, id);
    if (!handle)
        return -1;

    int upgraded = -1;
    uint8_t *entity = read_pointer(handle + 0x10);
    if (entity) {
        ((RegisterType_t)game_address(FN_PLAYER_COMPONENT_TYPE))();
        uint8_t *component = ((GetComponent_t)game_address(FN_GET_COMPONENT))(
            entity, game_address(PTR_PLAYER_COMPONENT));
        uint8_t *base = component ? read_pointer(component + 0x70) : NULL;
        if (base) {
            uint8_t *inventory = base + 0x10C8;
            GameList recipes = { NULL, 0 };
            ((ListRecipes_t)game_address(FN_LIST_RECIPES))(&recipes);
            upgraded = 0;
            uint32_t count = (uint32_t)recipes.meta;
            for (uint32_t i = 0; recipes.data && i < count; i++) {
                uint8_t *recipe = recipes.data[i];
                if (!recipe)
                    continue;
                uint64_t item_id = *(uint64_t *)(recipe + 40);
                uint8_t *item = ((FindInventoryItem_t)game_address(FN_FIND_INVENTORY_ITEM))(inventory, &item_id);
                if (!item || *(uint32_t *)(item + 208) != 2) /* 2: an upgrade with levels */
                    continue;
                uint32_t max_level = *(uint32_t *)(recipe + 152);
                if (*(volatile uint32_t *)(item + 152) >= max_level)
                    continue;
                for (int step = 0; step < MAX_LEVEL_STEPS && *(volatile uint32_t *)(item + 152) < max_level; step++)
                    ((LevelUpItem_t)game_address(FN_LEVEL_UP_ITEM))(item, 1, 1, max_level);
                ((ActivateItem_t)game_address(FN_ACTIVATE_ITEM))(item);
                upgraded++;
            }
            ((FreeList_t)game_address(FN_FREE_LIST))(&recipes);
        }
    }
    if (--*(volatile int32_t *)(handle + 8) == 0)
        ((ReleaseHandle_t)game_address(FN_RELEASE_HANDLE))(handle);
    return upgraded;
}

/* ---- Max out ---------------------------------------------------------------
 * The progression component is the purchase component: +48 its data (+152 XP
 * thresholds, +160 XP level count, +168 karma thresholds, +176 karma level count;
 * both cumulative), +96 XP level, +100 total XP, +120 karma level, +124 total karma. */

#define MONEY_FILL 10000000u /* more than any wallet; the game caps it at the wallet */

int game_max_money(void)
{
    return game_add_money(MONEY_FILL) ? 1 : -1;
}

/* What is still missing to reach the last threshold of a level table. */
static uint32_t missing_to_top(uint8_t *component, size_t table, size_t count, size_t total)
{
    uint8_t *data = read_pointer(component + 48);
    if (!data)
        return 0;
    uint32_t *thresholds = (uint32_t *)read_pointer(data + table);
    uint32_t levels = *(uint32_t *)(data + count);
    if (!thresholds || levels == 0 || levels > 1000)
        return 0;
    uint32_t top = thresholds[levels - 1];
    uint32_t have = *(volatile uint32_t *)(component + total);
    return have < top ? top - have : 0;
}

int game_max_xp_level(void)
{
    uint8_t *component = shop_component();
    if (!component)
        return -1;
    uint32_t before = *(volatile uint32_t *)(component + 96);
    uint32_t missing = missing_to_top(component, 152, 160, 100);
    if (missing && !game_add_xp(missing))
        return -1;
    return (int)(*(volatile uint32_t *)(component + 96) - before);
}

int game_max_karma(void)
{
    uint8_t *component = shop_component();
    if (!component)
        return -1;
    uint32_t before = *(volatile uint32_t *)(component + 120);
    uint32_t missing = missing_to_top(component, 168, 176, 124);
    if (missing)
        ((GiveKarma_t)game_address(FN_GIVE_KARMA))(component, (int32_t)missing, true, false);
    return (int)(*(volatile uint32_t *)(component + 120) - before);
}

int game_max_everything(void)
{
    int xp = game_max_xp_level();
    if (xp < 0)
        return -1;
    int karma = game_max_karma();
    game_max_money();
    return xp + (karma > 0 ? karma : 0);
}

int game_unlock_everything(void)
{
    if (!game_is_solo_ready())
        return -1;
    int total = 0;
    int n = game_purchase_all_weapons();
    if (n > 0) total += n;
    n = game_buy_whole_catalog();
    if (n > 0) total += n;
    n = game_buy_all_maps();
    if (n > 0) total += n;
    n = game_buy_all_items();
    if (n > 0) total += n;
    n = game_max_all_upgrades();
    if (n > 0) total += n;
    game_unlock_all_safe_houses();
    return total;
}
