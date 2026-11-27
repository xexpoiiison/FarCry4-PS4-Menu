/* Far Cry 4 (PS4, update 1.08) game interface. See docs/addresses.md. */
#include "game.h"

#include <string.h>

/* Addresses below are written as they appear in IDA (image base 0x400000). */
#define IDA_BASE 0x400000ULL

#define FN_GET_LOCAL_PLAYER_ID 0x18F4FD0ULL
#define FN_ADD_MONEY           0x190DCB0ULL
#define FN_GIVE_XP             0x1909C70ULL
#define FN_GIVE_SKILL_POINTS   0x1904330ULL

#define PTR_PLAYER_LIST        0x36F7550ULL
#define PTR_GAME_ROOT          0x3753C80ULL
#define PTR_TIME_MANAGER       0x374E350ULL

typedef uint64_t (*GetLocalPlayerId_t)(void);
typedef void (*AddMoney_t)(uint64_t *entity_id, uint32_t amount);
typedef void (*GiveXp_t)(uint64_t *entity_id, uint32_t amount, uint8_t flag);
typedef uint8_t (*GiveSkillPoints_t)(uint64_t *entity_id, uint32_t amount);

typedef struct {
    uint64_t address;
    uint8_t bytes[12];
} Signature;

/* First bytes of each function we rely on, taken from the 1.08 eboot. */
static const Signature k_signatures[] = {
    { FN_GET_LOCAL_PLAYER_ID, {0x55,0x48,0x89,0xE5,0x41,0x56,0x53,0x48,0x83,0xEC,0x10,0x4C} },
    { FN_ADD_MONEY,           {0x55,0x48,0x89,0xE5,0x41,0x57,0x41,0x56,0x41,0x55,0x41,0x54} },
    { FN_GIVE_XP,             {0x55,0x48,0x89,0xE5,0x41,0x57,0x41,0x56,0x53,0x48,0x83,0xEC} },
    { FN_GIVE_SKILL_POINTS,   {0x55,0x48,0x89,0xE5,0x41,0x57,0x41,0x56,0x41,0x55,0x41,0x54} },
    /* God mode and time scale setters: confirms the data offsets belong to this build. */
    { 0xB2FA00ULL,            {0x55,0x48,0x89,0xE5,0x53,0x50,0x89,0xFB,0xE8,0x83,0x93,0xB1} },
    { 0x14A3EB0ULL,           {0xC5,0xF0,0x57,0xC9,0xC5,0xF8,0x2E,0xC1,0x72,0x08,0xC5,0xFA} },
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

bool game_init(uint64_t base_address)
{
    g_base = base_address;

    for (size_t i = 0; i < sizeof(k_signatures) / sizeof(k_signatures[0]); i++) {
        const Signature *sig = &k_signatures[i];
        if (memcmp(game_address(sig->address), sig->bytes, sizeof(sig->bytes)) != 0) {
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

    /* Co-op and PvP have more than one entry; the menu stays inert there. */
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

bool game_set_time_scale(float scale)
{
    if (!g_base)
        return false;

    uint8_t *manager = read_pointer(game_address(PTR_TIME_MANAGER));
    if (!manager)
        return false;

    uint8_t *clock = read_pointer(manager + 0x10);
    if (!clock)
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
