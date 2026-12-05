/*
 * Renders the menu exactly as the HUD backend would (same layout, same quads)
 * into PNG files over a stand-in game scene, so the look can be checked on a PC:
 *
 *     preview <output folder>
 *
 * Pixel centres inside a quad are filled, like the GPU does, and colours are
 * interpolated across each quad.
 */
#include "../../src/fc4_features.h"
#include "../../src/menu/menu.h"
#include "../../src/render/drawlist.h"
#include "../../src/render/quads.h"
#include "../../tests/game_fake.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define W 1920
#define H 1080

static float g_canvas[H][W][3];
static MenuState g_state;
static DrawList g_list;
static QuadList g_quads;

static void frame(uint32_t buttons)
{
    menu_update(&g_state, buttons);
    features_tick(&g_state);
}

static void press(uint32_t buttons)
{
    frame(buttons);
    frame(0);
}

/* A dim outdoor scene: sky, hills and ground, so contrast looks like in game. */
static void background(void)
{
    for (int y = 0; y < H; y++) {
        for (int x = 0; x < W; x++) {
            float t = (float)y / H;
            float r = 0.30f + 0.25f * t, g = 0.38f + 0.15f * t, b = 0.48f - 0.10f * t;
            float hill = 560.0f + 90.0f * ((x % 700) < 350 ? (x % 350) / 350.0f : 1.0f - (x % 350) / 350.0f);
            if (y > hill) {
                float d = (y - hill) / (H - hill);
                r = 0.20f - 0.08f * d + ((x / 37 + y / 23) % 5) * 0.012f;
                g = 0.22f - 0.09f * d + ((x / 29 + y / 31) % 4) * 0.010f;
                b = 0.14f - 0.06f * d;
            }
            g_canvas[y][x][0] = r;
            g_canvas[y][x][1] = g;
            g_canvas[y][x][2] = b;
        }
    }
}

/* Fills one triangle like the GPU: pixel centres inside, colours interpolated. */
static void blend_triangle(const Quad *q, int a, int b, int c)
{
    float ax = q->x[a], ay = q->y[a], bx = q->x[b], by = q->y[b], cx = q->x[c], cy = q->y[c];
    float area = (bx - ax) * (cy - ay) - (by - ay) * (cx - ax);
    if (area == 0.0f)
        return;
    float minx = ax < bx ? ax : bx, maxx = ax > bx ? ax : bx;
    float miny = ay < by ? ay : by, maxy = ay > by ? ay : by;
    if (cx < minx) minx = cx;
    if (cx > maxx) maxx = cx;
    if (cy < miny) miny = cy;
    if (cy > maxy) maxy = cy;
    int x0 = (int)minx - 1, x1 = (int)maxx + 1, y0 = (int)miny - 1, y1 = (int)maxy + 1;
    if (x0 < 0) x0 = 0;
    if (y0 < 0) y0 = 0;
    if (x1 > W - 1) x1 = W - 1;
    if (y1 > H - 1) y1 = H - 1;
    for (int y = y0; y <= y1; y++) {
        float py = y + 0.5f;
        for (int x = x0; x <= x1; x++) {
            float px = x + 0.5f;
            float wa = ((bx - px) * (cy - py) - (by - py) * (cx - px)) / area;
            float wb = ((cx - px) * (ay - py) - (cy - py) * (ax - px)) / area;
            float wc = 1.0f - wa - wb;
            if (wa < 0.0f || wb < 0.0f || wc < 0.0f)
                continue;
            float col[4];
            for (int i = 0; i < 4; i++)
                col[i] = (wa * q->rgba[a][i] + wb * q->rgba[b][i] + wc * q->rgba[c][i]) / 255.0f;
            for (int i = 0; i < 3; i++)
                g_canvas[y][x][i] = col[i] * col[3] + g_canvas[y][x][i] * (1.0f - col[3]);
        }
    }
}

static void blend_quad(const Quad *q)
{
    blend_triangle(q, QUAD_TOP_LEFT, QUAD_TOP_RIGHT, QUAD_BOTTOM_RIGHT);
    blend_triangle(q, QUAD_TOP_LEFT, QUAD_BOTTOM_RIGHT, QUAD_BOTTOM_LEFT);
}

/* ---- PNG (stored deflate blocks, no compression library needed) ---------- */

static unsigned long g_crc_table[256];

static unsigned long crc(const unsigned char *data, size_t length, unsigned long c)
{
    if (!g_crc_table[1]) {
        for (unsigned long n = 0; n < 256; n++) {
            unsigned long v = n;
            for (int k = 0; k < 8; k++)
                v = v & 1 ? 0xEDB88320UL ^ (v >> 1) : v >> 1;
            g_crc_table[n] = v;
        }
    }
    for (size_t i = 0; i < length; i++)
        c = g_crc_table[(c ^ data[i]) & 0xFF] ^ (c >> 8);
    return c;
}

static void put32(unsigned char *p, unsigned long v)
{
    p[0] = (unsigned char)(v >> 24);
    p[1] = (unsigned char)(v >> 16);
    p[2] = (unsigned char)(v >> 8);
    p[3] = (unsigned char)v;
}

static void chunk(FILE *f, const char *type, const unsigned char *data, size_t length)
{
    unsigned char head[8];
    put32(head, (unsigned long)length);
    memcpy(head + 4, type, 4);
    fwrite(head, 1, 8, f);
    if (length)
        fwrite(data, 1, length, f);
    unsigned long c = crc((const unsigned char *)type, 4, 0xFFFFFFFFUL);
    c = crc(data, length, c) ^ 0xFFFFFFFFUL;
    unsigned char tail[4];
    put32(tail, c);
    fwrite(tail, 1, 4, f);
}

static void write_png(const char *path, int cx, int cy, int cw, int ch)
{
    size_t row = (size_t)cw * 3 + 1;
    size_t raw_size = row * ch;
    unsigned char *raw = malloc(raw_size);
    for (int y = 0; y < ch; y++) {
        unsigned char *r = raw + y * row;
        r[0] = 0;
        for (int x = 0; x < cw; x++)
            for (int i = 0; i < 3; i++) {
                float v = g_canvas[cy + y][cx + x][i];
                r[1 + x * 3 + i] = (unsigned char)(v <= 0 ? 0 : v >= 1 ? 255 : v * 255 + 0.5f);
            }
    }
    size_t blocks = (raw_size + 65534) / 65535;
    size_t z_size = 2 + raw_size + blocks * 5 + 4;
    unsigned char *z = malloc(z_size), *p = z;
    *p++ = 0x78;
    *p++ = 0x01;
    unsigned long a = 1, b = 0;
    for (size_t off = 0; off < raw_size; off += 65535) {
        size_t n = raw_size - off < 65535 ? raw_size - off : 65535;
        *p++ = off + n >= raw_size ? 1 : 0;
        *p++ = (unsigned char)n;
        *p++ = (unsigned char)(n >> 8);
        *p++ = (unsigned char)~n;
        *p++ = (unsigned char)(~n >> 8);
        memcpy(p, raw + off, n);
        p += n;
    }
    for (size_t i = 0; i < raw_size; i++) {
        a = (a + raw[i]) % 65521;
        b = (b + a) % 65521;
    }
    put32(p, (b << 16) | a);
    p += 4;

    FILE *f = fopen(path, "wb");
    if (!f) {
        fprintf(stderr, "cannot write %s\n", path);
        exit(1);
    }
    static const unsigned char sig[8] = { 137, 80, 78, 71, 13, 10, 26, 10 };
    fwrite(sig, 1, 8, f);
    unsigned char ihdr[13];
    put32(ihdr, (unsigned long)cw);
    put32(ihdr + 4, (unsigned long)ch);
    ihdr[8] = 8;
    ihdr[9] = 2;
    ihdr[10] = ihdr[11] = ihdr[12] = 0;
    chunk(f, "IHDR", ihdr, 13);
    chunk(f, "IDAT", z, (size_t)(p - z));
    chunk(f, "IEND", NULL, 0);
    fclose(f);
    free(raw);
    free(z);
}

/* ---- Scenes ------------------------------------------------------------- */

static void render(const char *folder, const char *name, float x, const DrawAnim *anim)
{
    MenuTheme theme;
    memset(&theme, 0, sizeof(theme));
    features_theme(&theme);
    theme.x = x;
    DrawMetrics metrics = { theme.text_scale, theme.row_height, theme.text_offset_y,
                            theme.backgrounds };
    MenuView view;
    menu_build_view(&g_state, &view);
    draw_layout(&view, &theme, &metrics, anim, &g_list);
    quads_build(&g_list, 1.0f, 1.0f, &g_quads);

    background();
    float minx = W, miny = H, maxx = 0, maxy = 0;
    for (int i = 0; i < g_quads.count; i++) {
        const Quad *q = &g_quads.quads[i];
        blend_quad(q);
        for (int k = 0; k < 4; k++) {
            if (q->x[k] < minx) minx = q->x[k];
            if (q->y[k] < miny) miny = q->y[k];
            if (q->x[k] > maxx) maxx = q->x[k];
            if (q->y[k] > maxy) maxy = q->y[k];
        }
    }
    int cx = (int)minx - 40, cy = (int)miny - 40;
    int cw = (int)maxx + 40 - cx, ch = (int)maxy + 40 - cy;
    if (cx < 0) cx = 0;
    if (cy < 0) cy = 0;
    if (cx + cw > W) cw = W - cx;
    if (cy + ch > H) ch = H - cy;

    char path[512];
    snprintf(path, sizeof(path), "%s/%s.png", folder, name);
    write_png(path, cx, cy, cw, ch);
    printf("%s: %d commands, %d quads\n", path, g_list.count, g_quads.count);
}

int main(int argc, char **argv)
{
    const char *folder = argc > 1 ? argv[1] : ".";
    fake_reset();
    menu_reset_defaults(features_root());
    features_init(&g_state, NULL);
    press(MENU_BTN_L3 | MENU_BTN_R3);

    press(MENU_BTN_DOWN);
    render(folder, "1_root", 0.6f, NULL);

    press(MENU_BTN_CROSS); /* World */
    press(MENU_BTN_DOWN);
    press(MENU_BTN_CROSS);
    press(MENU_BTN_DOWN);
    render(folder, "2_world", 0.6f, NULL);

    press(MENU_BTN_CROSS); /* Freeze time on */
    render(folder, "3_world_on", 0.6f, NULL);

    press(MENU_BTN_CIRCLE);
    press(MENU_BTN_UP);
    press(MENU_BTN_CROSS); /* Player */
    press(MENU_BTN_DOWN);
    press(MENU_BTN_CROSS); /* Unlimited ammo on */
    press(MENU_BTN_UP);    /* God mode, a list */
    render(folder, "4_player", 0.6f, NULL);

    /* Mid-animation: half open, selection between rows, toggles moving. */
    DrawAnim anim;
    draw_anim_rest(&anim);
    anim.open = 0.55f;
    anim.cursor = 1.5f;
    anim.page = 0.5f;
    render(folder, "5_animating", 0.6f, &anim);

    /* A long page, scrolled part way, to show the scrollbar. */
    press(MENU_BTN_CIRCLE);
    for (int i = 0; i < 4; i++)
        press(MENU_BTN_DOWN);
    press(MENU_BTN_CROSS); /* Settings */
    press(MENU_BTN_CROSS); /* Appearance */
    menu_set_visible_rows(&g_state, 5);
    for (int i = 0; i < 3; i++)
        press(MENU_BTN_DOWN);
    render(folder, "6_scrolling", 0.6f, NULL);
    return 0;
}
