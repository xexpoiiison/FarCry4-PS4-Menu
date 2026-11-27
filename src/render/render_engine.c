/*
 * In-game backend: draws the menu with the engine's own debug renderer, the
 * way Daybreak draws with the engine's own draw commands in BO3.
 *
 * Far Cry 4 keeps one debug draw object (global at 0x370DDB0, vtable
 * 0x34B44C0) whose scene text, lines and triangles are cleared once a frame
 * by a callback at 0x830700. We replace that callback with frame_callback():
 * it does the same three clears, then adds the menu. Everything is checked
 * against the 1.08 code bytes first. See docs/addresses.md.
 */
#include "render_internal.h"

#include <stddef.h>
#include <stdint.h>
#include <string.h>

#include <orbis/libkernel.h>

#define IDA_BASE 0x400000ULL

#define FN_FRAME_CLEAR    0x0830700ULL
#define FN_DRAW_TEXT      0x0831000ULL  /* vtable slot 9 */
#define FN_DRAW_TRIANGLE  0x0831320ULL  /* vtable slot 11 */
#define FN_ADD_TEXT       0x0767CF0ULL
#define FN_GET_TEXT       0x1ED2D20ULL
#define FN_CLEAR_TEXT     0x0767EB0ULL
#define FN_GET_LINES      0x1ED1B20ULL
#define FN_CLEAR_LINES    0x0767C10ULL
#define FN_GET_PRIMS      0x1ED63B0ULL
#define FN_CLEAR_PRIMS    0x076E870ULL

#define DATA_TEXT_POOL    0x36F8E30ULL
#define DATA_LINE_POOL    0x36F8D90ULL
#define DATA_PRIM_POOL    0x36FA6B0ULL
#define DATA_DEBUG_VTABLE 0x34B44C0ULL

#define SLOT_DRAW_TEXT     9
#define SLOT_DRAW_TRIANGLE 11

/* Text entry flags as the game's own screen-space callers pass them. */
#define TEXT_FLAGS_HUD 0x103u

#define TEXT_DEPTH 0.5f

#define JUMP_SIZE 14
#define PAGE_MASK 0x3FFFULL
#define PROT_RX   (0x1 | 0x4)
#define PROT_RWX  (0x1 | 0x2 | 0x4)

typedef void *(*GetObject_t)(void *pool, void *handle, int create);
typedef void (*ClearObject_t)(void *object);
typedef void (*DrawText_t)(void *self, const float position[3], const float *color,
                           const char *text, int screen);
typedef void (*DrawTriangle_t)(void *self, const float *a, const float *b, const float *c,
                               const float *color, int mode);
typedef void (*AddText_t)(void *object, const float position[3], const float *color,
                          uint32_t flags, const char *text);

typedef struct {
    uint64_t address;
    const char *hex;
} Signature;

/* The whole frame callback, since we replace it, then the start of each callee. */
static const Signature k_signatures[] = {
    { FN_FRAME_CLEAR,
      "554889e553504889fb488d3df086ec024883c730488d7308ba01000000e8fe25"
      "6a014889c7e88677f3ff488d3d2f86ec024883c730488d730cba01000000e8dd"
      "136a014889c7e8c574f3ff488d3d2e9fec024883c730488d7310ba01000000e8"
      "4c5c6a014889c74883c4085b5de9fee0f3ff" },
    { FN_DRAW_TEXT,     "554889e54157415641554154534883ec684589c54989ce4989d44889f3488b05" },
    { FN_DRAW_TRIANGLE, "554889e54157415641554154534881ec9800000044898d54ffffff4d89c54989" },
    { FN_ADD_TEXT,      "554889e54157415641554154534883ec684c894598894d944989d54889f34989" },
    { FN_GET_TEXT,      "554889e54157415641554154534883ec188955cc488975d04989fe498b7e1049" },
    { FN_CLEAR_TEXT,    "554889e5534883ec384889fb488b05cd84f002488b00488945f0488b43084885" },
    { FN_GET_LINES,     "554889e54157415641554154534883ec188955cc488975d04989fc498b7c2410" },
    { FN_CLEAR_LINES,   "554889e553504889fb488d7b1031f6e8dc887101488d7b2031f6e8d188710148" },
    { FN_GET_PRIMS,     "554889e54157415641554154534883ec584189d748897588488b05c19f790148" },
    { FN_CLEAR_PRIMS,   "554889e54156534883ec404889fb488b050b1bf002488b00488945e8488d7b08" },
};

static uint64_t g_base;
static DrawExchange g_exchange;
static uint8_t g_saved[JUMP_SIZE];
static bool g_installed;
static uint32_t g_drawing; /* stops two threads reading the exchange at once */
static volatile uint32_t g_frames, g_drawn; /* shown on the touchpad message */

static GetObject_t g_get_text, g_get_lines, g_get_prims;
static ClearObject_t g_clear_text, g_clear_lines, g_clear_prims;
static AddText_t g_add_text;

static void *at(uint64_t ida_address)
{
    return (void *)(g_base + (ida_address - IDA_BASE));
}

static int hex_value(char c)
{
    if (c >= '0' && c <= '9')
        return c - '0';
    if (c >= 'a' && c <= 'f')
        return c - 'a' + 10;
    return -1;
}

static bool matches(const Signature *signature)
{
    const uint8_t *code = at(signature->address);
    size_t length = strlen(signature->hex) / 2;
    for (size_t i = 0; i < length; i++) {
        int high = hex_value(signature->hex[2 * i]);
        int low = hex_value(signature->hex[2 * i + 1]);
        if (high < 0 || low < 0 || code[i] != (uint8_t)((high << 4) | low))
            return false;
    }
    return true;
}

static bool write_code(void *address, const void *bytes, size_t length)
{
    uintptr_t start = (uintptr_t)address;
    uintptr_t page = start & ~(uintptr_t)PAGE_MASK;
    size_t span = (start + length) - page;
    if (sceKernelMprotect((void *)page, span, PROT_RWX) != 0)
        return false;
    memcpy(address, bytes, length);
    sceKernelMprotect((void *)page, span, PROT_RX);
    return memcmp(address, bytes, length) == 0;
}

/* ---- Drawing ------------------------------------------------------------ */

/* x^2.2 for 0..1, the engine's sRGB to linear step, without libm. */
static float to_linear(float x)
{
    if (x <= 0.0f)
        return 0.0f;
    if (x >= 1.0f)
        return 1.0f;
    float root = 1.0f; /* fifth root of x by Newton's method */
    for (int i = 0; i < 12; i++) {
        float r2 = root * root;
        float r4 = r2 * r2;
        root -= (r4 * root - x) / (5.0f * r4);
    }
    return x * x * root;
}

static void scale_point(const DrawList *list, float x, float y, float out[3])
{
    switch (list->coords) {
    case COORDS_720P:
        out[0] = x * (1280.0f / DRAW_SCREEN_W);
        out[1] = y * (720.0f / DRAW_SCREEN_H);
        break;
    case COORDS_UNIT:
        out[0] = x / DRAW_SCREEN_W;
        out[1] = y / DRAW_SCREEN_H;
        break;
    default:
        out[0] = x;
        out[1] = y;
        break;
    }
    out[2] = TEXT_DEPTH;
}

static void draw_rect(void *self, const DrawList *list, const DrawCommand *command)
{
    DrawTriangle_t triangle = (DrawTriangle_t)(*(void ***)self)[SLOT_DRAW_TRIANGLE];
    float a[4], b[4], c[4], d[4];
    float color[4] __attribute__((aligned(16)));
    memcpy(color, command->color, sizeof(color));

    scale_point(list, command->x, command->y, a);
    scale_point(list, command->x + command->w, command->y, b);
    scale_point(list, command->x + command->w, command->y + command->h, c);
    scale_point(list, command->x, command->y + command->h, d);
    a[3] = b[3] = c[3] = d[3] = 0.0f;

    triangle(self, a, b, c, color, list->shape_mode);
    triangle(self, a, c, d, color, list->shape_mode);
}

static void draw_text(void *self, const DrawList *list, const DrawCommand *command)
{
    float position[4];
    float color[4] __attribute__((aligned(16)));
    scale_point(list, command->x, command->y, position);
    position[3] = 0.0f;

    if (list->text_mode == TEXT_SCREEN_HUD) {
        /* Straight to the scene text, so the flags can differ from DrawText's. */
        void *object = g_get_text(at(DATA_TEXT_POOL), (uint8_t *)self + 8, 1);
        if (!object)
            return;
        color[0] = to_linear(command->color[0]);
        color[1] = to_linear(command->color[1]);
        color[2] = to_linear(command->color[2]);
        color[3] = command->color[3];
        g_add_text(object, position, color, TEXT_FLAGS_HUD, command->text);
        return;
    }

    DrawText_t draw = (DrawText_t)(*(void ***)self)[SLOT_DRAW_TEXT];
    memcpy(color, command->color, sizeof(color));
    draw(self, position, color, command->text, list->text_mode == TEXT_SCREEN ? 1 : 0);
}

static void draw_menu(void *self)
{
    if (*(void **)self != at(DATA_DEBUG_VTABLE))
        return;

    if (__atomic_exchange_n(&g_drawing, 1, __ATOMIC_ACQUIRE))
        return;

    const DrawList *list = draw_exchange_front(&g_exchange);
    if (list->visible) {
        g_drawn++;
        /* Shapes first so the text lands on top. */
        for (int i = 0; i < list->count; i++) {
            if (list->commands[i].kind == DRAW_RECT)
                draw_rect(self, list, &list->commands[i]);
        }
        for (int i = 0; i < list->count; i++) {
            if (list->commands[i].kind == DRAW_TEXT_LINE)
                draw_text(self, list, &list->commands[i]);
        }
    }

    __atomic_store_n(&g_drawing, 0, __ATOMIC_RELEASE);
}

/* Replaces the game's callback at 0x830700: the same three clears, then the menu. */
static void frame_callback(void *self)
{
    uint8_t *object = self;
    g_frames++;
    g_clear_text(g_get_text(at(DATA_TEXT_POOL), object + 8, 1));
    g_clear_lines(g_get_lines(at(DATA_LINE_POOL), object + 12, 1));
    g_clear_prims(g_get_prims(at(DATA_PRIM_POOL), object + 16, 1));
    draw_menu(self);
}

/* ---- Lifetime ----------------------------------------------------------- */

void engine_counters(uint32_t *frames, uint32_t *drawn)
{
    *frames = g_frames;
    *drawn = g_drawn;
}

DrawExchange *engine_exchange(void)
{
    return &g_exchange;
}

bool engine_init(uint64_t base_address, const char **status)
{
    g_base = base_address;
    draw_exchange_init(&g_exchange);

    for (size_t i = 0; i < sizeof(k_signatures) / sizeof(k_signatures[0]); i++) {
        if (!matches(&k_signatures[i])) {
            *status = "Off: draw code differs from 1.08";
            return false;
        }
    }

    g_get_text = (GetObject_t)at(FN_GET_TEXT);
    g_get_lines = (GetObject_t)at(FN_GET_LINES);
    g_get_prims = (GetObject_t)at(FN_GET_PRIMS);
    g_clear_text = (ClearObject_t)at(FN_CLEAR_TEXT);
    g_clear_lines = (ClearObject_t)at(FN_CLEAR_LINES);
    g_clear_prims = (ClearObject_t)at(FN_CLEAR_PRIMS);
    g_add_text = (AddText_t)at(FN_ADD_TEXT);

    /* Once the loader has filled the vtable, its slots must be the checked functions. */
    void **vtable = at(DATA_DEBUG_VTABLE);
    if (vtable[SLOT_DRAW_TEXT] != at(FN_DRAW_TEXT) ||
        vtable[SLOT_DRAW_TRIANGLE] != at(FN_DRAW_TRIANGLE)) {
        *status = "Off: debug draw table differs";
        return false;
    }

    uint8_t *target = at(FN_FRAME_CLEAR);
    uint8_t jump[JUMP_SIZE] = { 0xFF, 0x25, 0x00, 0x00, 0x00, 0x00 }; /* jmp [rip+0] */
    uint64_t destination = (uint64_t)(uintptr_t)&frame_callback;
    memcpy(jump + 6, &destination, sizeof(destination));

    memcpy(g_saved, target, JUMP_SIZE);
    if (!write_code(target, jump, JUMP_SIZE)) {
        *status = "Off: could not patch game code";
        return false;
    }
    g_installed = true;
    *status = "Ready";
    return true;
}

void engine_shutdown(void)
{
    if (g_installed) {
        write_code(at(FN_FRAME_CLEAR), g_saved, JUMP_SIZE);
        g_installed = false;
    }
}
