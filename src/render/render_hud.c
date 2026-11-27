/*
 * In-game backend: draws the menu through the game's own HUD renderer, the
 * code that draws Far Cry 4's Flash HUD (FireUI) as solid and textured quads
 * into a CSceneFireUiPrimitives scene object.
 *
 * Each HUD layer (Flash player) has a renderer whose vtable lives in the game's
 * writable data. We swap the "end display" slot for our own function, which,
 * on the layer the user picked, adds the menu's quads through the renderer's
 * own calls and then runs the original. See docs/addresses.md.
 */
#include "render_internal.h"

#include "quads.h"

#include <stddef.h>
#include <stdint.h>
#include <string.h>

#include <orbis/libkernel.h>

#define IDA_BASE 0x400000ULL

/* The two renderer classes (Flash players with and without a 3D anchor). */
#define VT_HUD_A 0x348FFA0ULL
#define VT_HUD_B 0x348FE70ULL

#define FN_END_DISPLAY_A 0x6A4220ULL
#define FN_END_DISPLAY_B 0x6A4170ULL
#define FN_LOCK_VERTICES 0x6A4BA0ULL /* slot 9:  void *(self, uint32_t *capacity) */
#define FN_DRAW_VERTICES 0x6A4BC0ULL /* slot 10: (self, vertices, count), per-vertex color */
#define FN_SET_BITMAP    0x6A62B0ULL /* slot 12: (self, fill) */
#define FN_SET_CXFORM    0x6A3C50ULL /* slot 15: (self, float add[4] + mult[4], blend) */
#define FN_SET_TEXTURE   0x6A62E0ULL /* slot 16: (self, texture) */

#define SLOT_END_DISPLAY  3
#define SLOT_LOCK         9
#define SLOT_DRAW         10
#define SLOT_SET_BITMAP   12
#define SLOT_SET_CXFORM   15
#define SLOT_SET_TEXTURE  16

#define OFFSET_PRIMITIVES 0x110 /* CSceneFireUiPrimitives *, set between begin and end */

#define BLEND_NORMAL 1          /* the game maps Flash blend 1 to its plain alpha blend */
#define VERTS_PER_QUAD 6

#define PAGE_MASK 0x3FFFULL
#define PROT_RW   (0x1 | 0x2)

typedef struct {
    float x, y, u, v;
    uint8_t rgba[4];
} HudVertex; /* vertex format 4 of the primitives object: 20 bytes */

_Static_assert(sizeof(HudVertex) == 20, "HUD vertices are 20 bytes");

typedef uint64_t (*EndDisplay_t)(void *self);
typedef void *(*LockVertices_t)(void *self, uint32_t *capacity);
typedef uint64_t (*DrawVertices_t)(void *self, void *vertices, uint32_t count);
typedef uint64_t (*SetPointer_t)(void *self, void *value);
typedef uint64_t (*SetCxform_t)(void *self, const float cxform[8], int blend);

typedef struct {
    uint64_t vtable;
    uint64_t end_display;
    EndDisplay_t original;
    void **slot;
} HudClass;

static uint64_t g_base;
static DrawExchange *g_exchange;
static HudClass g_classes[2];
static bool g_installed;

static void *volatile g_layers[HUD_LAYERS]; /* renderers in the order they first drew */
static volatile uint32_t g_layer_count;
static volatile uint32_t g_frames, g_drawn;
static uint32_t g_drawing;

static QuadList g_quads;

static void *at(uint64_t ida_address)
{
    return (void *)(g_base + (ida_address - IDA_BASE));
}

static bool write_pointer(void **slot, void *value)
{
    void *page = (void *)((uintptr_t)slot & ~(uintptr_t)PAGE_MASK);
    if (sceKernelMprotect(page, PAGE_MASK + 1, PROT_RW) != 0)
        return false;
    __atomic_store_n(slot, value, __ATOMIC_RELEASE);
    return *slot == value;
}

/* ---- Drawing ------------------------------------------------------------ */

static int layer_index(void *self)
{
    uint32_t count = __atomic_load_n(&g_layer_count, __ATOMIC_ACQUIRE);
    for (uint32_t i = 0; i < count; i++) {
        if (g_layers[i] == self)
            return (int)i;
    }
    if (count >= HUD_LAYERS)
        return -1;
    /* New renderer: claim the next slot (two render threads may race here). */
    if (__atomic_compare_exchange_n(&g_layer_count, &count, count + 1, false,
                                    __ATOMIC_ACQ_REL, __ATOMIC_ACQUIRE)) {
        g_layers[count] = self;
        return (int)count;
    }
    return -1;
}

static void scale_for(int coords, float *sx, float *sy)
{
    switch (coords) {
    case COORDS_720P:  *sx = 1280.0f / DRAW_SCREEN_W; *sy = 720.0f / DRAW_SCREEN_H; break;
    case COORDS_UNIT:  *sx = 1.0f / DRAW_SCREEN_W;    *sy = 1.0f / DRAW_SCREEN_H;   break;
    case COORDS_TWIPS: *sx = 20.0f;                   *sy = 20.0f;                  break;
    default:           *sx = 1.0f;                    *sy = 1.0f;                   break;
    }
}

static void put_quad(HudVertex *v, const Quad *q)
{
    const float xs[VERTS_PER_QUAD] = { q->x0, q->x1, q->x1, q->x0, q->x1, q->x0 };
    const float ys[VERTS_PER_QUAD] = { q->y0, q->y0, q->y1, q->y0, q->y1, q->y1 };
    const int corner[VERTS_PER_QUAD] = { QUAD_TOP_LEFT, QUAD_TOP_RIGHT, QUAD_BOTTOM_RIGHT,
                                         QUAD_TOP_LEFT, QUAD_BOTTOM_RIGHT, QUAD_BOTTOM_LEFT };
    for (int i = 0; i < VERTS_PER_QUAD; i++) {
        v[i].x = xs[i];
        v[i].y = ys[i];
        v[i].u = 0.0f;
        v[i].v = 0.0f;
        memcpy(v[i].rgba, q->rgba[corner[i]], sizeof(v[i].rgba));
    }
}

static void draw_quads(void *self)
{
    void **vtable = *(void ***)self;
    LockVertices_t lock = (LockVertices_t)vtable[SLOT_LOCK];
    DrawVertices_t draw = (DrawVertices_t)vtable[SLOT_DRAW];
    SetPointer_t set_bitmap = (SetPointer_t)vtable[SLOT_SET_BITMAP];
    SetPointer_t set_texture = (SetPointer_t)vtable[SLOT_SET_TEXTURE];
    SetCxform_t set_cxform = (SetCxform_t)vtable[SLOT_SET_CXFORM];

    /* Solid fill, no color transform (add 0, multiply 1), plain alpha blend. */
    static const float identity[8] = { 0.0f, 0.0f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f, 1.0f };
    set_texture(self, NULL);
    set_bitmap(self, NULL);
    set_cxform(self, identity, BLEND_NORMAL);

    int next = 0;
    while (next < g_quads.count) {
        uint32_t capacity = 0;
        HudVertex *vertices = lock(self, &capacity);
        int fit = (int)(capacity / VERTS_PER_QUAD);
        if (!vertices || fit <= 0)
            return;
        int batch = g_quads.count - next;
        if (batch > fit)
            batch = fit;
        for (int i = 0; i < batch; i++)
            put_quad(&vertices[i * VERTS_PER_QUAD], &g_quads.quads[next + i]);
        draw(self, vertices, (uint32_t)(batch * VERTS_PER_QUAD));
        next += batch;
    }
}

static void draw_menu(void *self)
{
    __atomic_fetch_add(&g_frames, 1, __ATOMIC_RELAXED);
    int layer = layer_index(self);

    if (!*(void **)((uint8_t *)self + OFFSET_PRIMITIVES))
        return;
    if (__atomic_exchange_n(&g_drawing, 1, __ATOMIC_ACQUIRE))
        return;

    const DrawList *list = draw_exchange_front(g_exchange);
    if (list->visible && layer >= 0 && layer == list->layer) {
        float sx, sy;
        scale_for(list->coords, &sx, &sy);
        quads_build(list, sx, sy, &g_quads);
        draw_quads(self);
        __atomic_fetch_add(&g_drawn, 1, __ATOMIC_RELAXED);
    }

    __atomic_store_n(&g_drawing, 0, __ATOMIC_RELEASE);
}

static uint64_t end_display_a(void *self)
{
    draw_menu(self);
    return g_classes[0].original(self);
}

static uint64_t end_display_b(void *self)
{
    draw_menu(self);
    return g_classes[1].original(self);
}

/* ---- Lifetime ----------------------------------------------------------- */

static bool class_matches(void **vtable, uint64_t end_display)
{
    return vtable[SLOT_END_DISPLAY] == at(end_display) &&
           vtable[SLOT_LOCK] == at(FN_LOCK_VERTICES) &&
           vtable[SLOT_DRAW] == at(FN_DRAW_VERTICES) &&
           vtable[SLOT_SET_BITMAP] == at(FN_SET_BITMAP) &&
           vtable[SLOT_SET_CXFORM] == at(FN_SET_CXFORM) &&
           vtable[SLOT_SET_TEXTURE] == at(FN_SET_TEXTURE);
}

bool hud_init(uint64_t base_address, DrawExchange *exchange, const char **status)
{
    g_base = base_address;
    g_exchange = exchange;

    const uint64_t vtables[2] = { VT_HUD_A, VT_HUD_B };
    const uint64_t ends[2] = { FN_END_DISPLAY_A, FN_END_DISPLAY_B };
    EndDisplay_t hooks[2] = { end_display_a, end_display_b };

    int hooked = 0;
    for (int i = 0; i < 2; i++) {
        void **vtable = at(vtables[i]);
        if (!class_matches(vtable, ends[i]))
            continue;
        HudClass *hud = &g_classes[i];
        hud->vtable = vtables[i];
        hud->end_display = ends[i];
        hud->slot = &vtable[SLOT_END_DISPLAY];
        hud->original = (EndDisplay_t)at(ends[i]);
        if (write_pointer(hud->slot, (void *)hooks[i]))
            hooked++;
        else
            hud->slot = NULL;
    }

    if (!hooked) {
        *status = "Off: HUD renderer differs from 1.08";
        return false;
    }
    g_installed = true;
    *status = "Ready";
    return true;
}

void hud_shutdown(void)
{
    if (!g_installed)
        return;
    for (int i = 0; i < 2; i++) {
        if (g_classes[i].slot)
            write_pointer(g_classes[i].slot, (void *)g_classes[i].original);
        g_classes[i].slot = NULL;
    }
    g_installed = false;
}

int hud_layer_count(void)
{
    return (int)__atomic_load_n(&g_layer_count, __ATOMIC_ACQUIRE);
}

void hud_counters(uint32_t *frames, uint32_t *drawn)
{
    *frames = g_frames;
    *drawn = g_drawn;
}
