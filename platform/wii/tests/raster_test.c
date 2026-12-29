/* The Wii's software renderer against PsyZ's reference renderer. Both draw the same
 * random commands and must agree on every pixel. The reference is little-endian only,
 * so the big-endian build is checked against the sums the little-endian one gives. */
#define RECT PS1_RECT /* the name rasterizer.h uses */
#include <psyz.h>
#include <stdarg.h>
#include <stdlib.h>
#include <string.h>
#include <libgpu.h>
#include "../../../third_party/psyz/psyz/src/draw.h"
#include "../../../third_party/psyz/psyz/src/wii/wii_raster.h"
#include "check.h"
#ifdef REFERENCE
#include "../../../third_party/psyz/psyz/src/platform/rasterizer.h"
#endif

int g_Checks, g_Failures;
static PsyzDitherMode s_Dither;
PsyzDitherMode Psyz_VideoGetDitheringMode(void) { return s_Dither; }
void psyz_log(unsigned level, const char *file, unsigned line, const char *func, const char *fmt, ...) {}

static unsigned s_Seed;
static unsigned Random(void) {
    s_Seed ^= s_Seed << 13;
    s_Seed ^= s_Seed >> 17;
    return s_Seed ^= s_Seed << 5;
}
static int Below(int n) { return (int)(Random() >> 8) % n; }

static unsigned Sum(void) {
    unsigned sum = 2166136261u;
    for (int i = 0; i < VRAM_H * VRAM_W * 2; ++i) sum = (sum ^ (&wii_vram[0][0])[i]) * 16777619u;
    return sum;
}

static int Differing(void) {
    int count = 0;
#ifdef REFERENCE
    const unsigned short *reference = SoftwareRasterizer_GetVram();
    if (!memcmp(reference, wii_vram, sizeof(wii_vram))) return 0;
    for (int i = 0; i < VRAM_H * VRAM_W; ++i) {
        unsigned got = wii_vram[0][i * 2] | wii_vram[0][i * 2 + 1] << 8;
        if (got != reference[i] && !count++) {
            printf("  (%d, %d) = %04X, expected %04X\n", i % VRAM_W, i / VRAM_W, got, reference[i]);
        }
    }
#endif
    return count;
}

static void Load(int x, int y, int w, int h, void *pixels) {
    PS1_RECT rect = {x, y, w, h};
    Draw_LoadImage(&rect, pixels);
#ifdef REFERENCE
    PS1_RECT same = {x, y, w, h};
    software_rasterizer.load_image(&same, pixels);
#endif
}

static int Push(u_long *words, int count) {
    int used = Draw_PushPrim(words, count);
#ifdef REFERENCE
    CHECK(used, software_rasterizer.push_prim(words, count));
#endif
    return used;
}

enum { PLAIN, BLEND, MASKS, WINDOW, KINDS };

static void State(int kind) {
    u_long mode = Below(0x200) | (Below(2) << 9);
    int x0 = Below(900), y0 = Below(400), x1 = x0 + Below(400), y1 = y0 + Below(300);
    /* mostly where the area is, as the shapes are drawn around the offset */
    int ox = Below(5) ? x0 : Below(1024), oy = Below(5) ? y0 : Below(512);
    int mask = kind == MASKS ? 1 + Below(3) : 0;
    unsigned window[4] = {0, 0, 0, 0};
    if (kind == WINDOW) for (int i = 0; i < 4; ++i) window[i] = Below(32);
    s_Dither = Below(8) ? PSYZ_DITHER_AUTO : PSYZ_DITHER_OFF;
    Draw_SetTexpageMode((ParamDrawTexpageMode *)&mode);
    Draw_SetAreaStart(x0, y0);
    Draw_SetAreaEnd(x1, y1);
    Draw_SetOffset(ox, oy);
    Draw_SetMask(mask & 1, mask >> 1);
    Draw_SetTextureWindow(window[0], window[1], window[2], window[3]);
#ifdef REFERENCE
    software_rasterizer.texpage_mode((ParamDrawTexpageMode *)&mode);
    software_rasterizer.area_start(x0, y0);
    software_rasterizer.area_end(x1, y1);
    software_rasterizer.offset(ox, oy);
    software_rasterizer.mask(mask & 1, mask >> 1);
    software_rasterizer.texture_window(window[0], window[1], window[2], window[3]);
#endif
}

static unsigned Position(int cx, int cy, int size) {
    int x = cx + Below(size) - size / 2, y = cy + Below(size) - size / 2;
    return (x & 0xFFFF) | (unsigned)(y & 0xFFFF) << 16;
}

/* Any command from 20h to 7Fh with random contents, near enough to be seen. */
static void Primitive(int kind) {
    u_long words[16];
    unsigned code = 0x20 + Below(0x60);
    static const int sizes[] = {6, 24, 24, 100, 300, 2047};
    int size = sizes[Below(6)], cx = Below(300) - 100, cy = Below(260) - 100;
    if (size == 2047 && Below(4)) size = 60;
    if (kind == PLAIN) code &= ~2u;
    unsigned color = Below(4) ? Random() & 0xFFFFFF : 0x808080;
    for (int i = 0; i < 16; ++i) words[i] = (unsigned)Random();
    words[0] = code << 24 | color;
    int textured = code >> 2 & 1, smooth = code >> 4 & 1, at = 1;
    if (code < 0x60) {
        int vertices = code < 0x40 ? 3 + (code >> 3 & 1) : (code >> 2 & 3) ? (int)(code >> 2 & 3) + 1 : 2;
        for (int i = 0; i < vertices; ++i) {
            words[at++] = Position(cx, cy, size);
            if (code < 0x40) at += textured;
            at += smooth;
        }
        if (code >= 0x40) words[at - smooth] = 0x55555555;
    } else {
        words[at++] = Position(cx, cy, size);
        at += textured;
        words[at] = (unsigned)(Below(90) - 4) & 0xFFFF;
        words[at] |= (unsigned)(Below(90) - 4) << 16;
    }
    Push(words, 16);
}

static void Fill(void) {
    static unsigned pixels[VRAM_W * VRAM_H / 2];
    for (int i = 0; i < VRAM_W * VRAM_H / 2; ++i) {
        unsigned value = Random();
        if (!(value & 0x70)) value &= 0xFFFF0000; /* see-through texels */
        for (int b = 0; b < 4; ++b) ((unsigned char *)&pixels[i])[b] = (unsigned char)(value >> (b * 8));
    }
    Load(0, 0, VRAM_W, VRAM_H, pixels);
}

static unsigned char s_Before[VRAM_H][VRAM_W * 2];
static void Random_Drawing(int kind, unsigned expected) {
    int bad = 0, drawn = 0;
    s_Seed = 12345 + kind;
    Fill();
    for (int batch = 0; batch < 400 && !bad; ++batch) {
        State(kind);
        for (int i = 0; i < 25; ++i) {
            unsigned seed = s_Seed;
            memcpy(s_Before, wii_vram, sizeof(wii_vram) * (batch < 40));
            Primitive(kind);
            drawn += batch < 40 && memcmp(s_Before, wii_vram, sizeof(wii_vram));
            /* every time for the first batches, to name the command */
            if ((batch < 4 || i == 24) && (bad = Differing())) {
                printf("kind %d, batch %d, command %d (seed %u): %d pixels differ\n", kind, batch, i, seed, bad);
                break;
            }
        }
    }
    CHECK(bad, 0);
    CHECK(drawn > 200, 1); /* of 1000 */
    if (getenv("SHOW")) printf("kind %d: %d of 1000 commands changed something\n", kind, drawn);
    CHECK(Sum(), expected);
}

/* All 32 x 32 values of a channel, with the other channels at their extremes. */
static void Blending(void) {
    for (int abr = 0; abr < 4; ++abr) {
        u_long mode = abr << 5;
        Draw_Reset();
        Draw_SetTextureWindow(0, 0, 0, 0);
        Draw_SetTexpageMode((ParamDrawTexpageMode *)&mode);
        for (int i = 0; i < 4096; ++i) {
            int src = i & 31, dst = i >> 5 & 31, s2 = i & 1024 ? 31 : 0, d2 = i & 2048 ? 31 : 0;
            int out[3];
            unsigned pixel = d2 | dst << 5 | d2 << 10;
            u_char bytes[4] = {(u_char)pixel, (u_char)(pixel >> 8)};
            PS1_RECT rect = {8, 8, 1, 1};
            Draw_LoadImage(&rect, (u_long *)bytes);
            u_long words[2] = {0x6A000000 | s2 << 3 | src << 11 | s2 << 19, 8 | 8 << 16};
            Draw_PushPrim(words, 2);
            for (int c = 0; c < 3; ++c) {
                int s = c == 1 ? src : s2, d = c == 1 ? dst : d2;
                int v = abr == 0 ? (s + d) / 2 : abr == 1 ? s + d : abr == 2 ? d - s : d + s / 4;
                out[c] = v < 0 ? 0 : v > 31 ? 31 : v;
            }
            unsigned got = wii_vram[8][16] | wii_vram[8][17] << 8;
            if (got != (unsigned)(out[0] | out[1] << 5 | out[2] << 10)) {
                CHECK(got, out[0] | out[1] << 5 | out[2] << 10);
                return;
            }
        }
        CHECK(0, 0);
    }
}

/* Transfers, including the parts outside video memory. */
static void Transfers(unsigned expected) {
    static unsigned char buffer[2][400 * 300 * 2];
    int bad = 0;
    s_Seed = 777;
    Fill();
    for (int i = 0; i < 400; ++i) {
        int w = 1 + Below(300), h = 1 + Below(200), x = Below(1100) - 40, y = Below(560) - 30;
        int to_x = Below(1024), to_y = Below(512), red = Below(256), mask = Below(4);
        PS1_RECT rect = {x, y, w, h};
        Draw_SetMask(mask == 1, mask == 2);
#ifdef REFERENCE
        PS1_RECT same = {x, y, w, h};
        software_rasterizer.mask(mask == 1, mask == 2);
#endif
        switch (Below(4)) {
        case 0:
            Draw_ClearImage(&rect, red, 80, 200);
#ifdef REFERENCE
            software_rasterizer.clear_image(&same, red, 80, 200);
#endif
            break;
        case 1:
            for (int b = 0; b < w * h * 2; ++b) buffer[0][b] = (unsigned char)(Random() >> 9);
            Load(x, y, w, h, buffer[0]);
            break;
        case 2:
            Draw_MoveImage(&rect, to_x, to_y);
#ifdef REFERENCE
            software_rasterizer.move_image(&same, to_x, to_y);
#endif
            break;
        case 3:
            Draw_StoreImage(&rect, (u_long *)buffer[0]);
#ifdef REFERENCE
            software_rasterizer.store_image(&same, (u_long *)buffer[1]);
            bad += memcmp(buffer[0], buffer[1], w * h * 2) != 0;
#endif
            Load(to_x, to_y, w, h, buffer[0]);
        }
        bad += Differing() != 0;
    }
    CHECK(bad, 0);
    CHECK(Sum(), expected);
}

int main(void) {
    Random_Drawing(PLAIN, 0x36651EFC);
    Random_Drawing(BLEND, 0x61B48CE0);
    Random_Drawing(MASKS, 0x25ACAA2A);
    Random_Drawing(WINDOW, 0x67521904);
    Blending();
    Transfers(0x91FF7CE0);
    printf("renderer, %s: %d checks, %d failed\n",
#ifdef REFERENCE
           "against the reference",
#else
           "big-endian",
#endif
           g_Checks, g_Failures);
    return g_Failures != 0;
}
