/* PsyZ's primitives, its GPU queue and its GTE stores. The renderer is replaced
 * by functions that log what they are given. */
#include <psyz.h>
#include <stdlib.h>
#include <string.h>
#include <libgte.h>
#include <libgpu.h>
#include <psyz/gte.h>
#include "../../../third_party/psyz/decomp/src/libgpu/libgpu_private.h"
#include "../../../third_party/psyz/psyz/src/draw.h"
#include "check.h"

int g_Checks, g_Failures, g_LogCount;
unsigned g_Log[LOG_MAX];
static GpuVtable s_Gpu;

static void Log(int count, const unsigned *words) {
    for (int i = 0; i < count; ++i) {
        if (g_LogCount == LOG_MAX) abort();
        g_Log[g_LogCount++] = words[i];
    }
}
#define LOG(...) Log((int)(sizeof((unsigned[]){__VA_ARGS__}) / 4), (unsigned[]){__VA_ARGS__})

void Draw_ClearImage(RECT *r, u_char red, u_char green, u_char blue) {
    LOG(LOG_CLEAR, r->x, r->y, r->w, r->h, red, green, blue);
}
void Draw_MoveImage(RECT *r, unsigned x, unsigned y) { LOG(LOG_MOVE, r->x, r->y, r->w, r->h, x, y); }
void Draw_SetTexpageMode(ParamDrawTexpageMode *p) {
    LOG(LOG_TEXPAGE, p->tex_x, p->tex_y, p->semi_transparency, p->bpp, p->dither, p->dfe);
}
void Draw_SetTextureWindow(unsigned mx, unsigned my, unsigned ox, unsigned oy) { LOG(LOG_WINDOW, mx, my, ox, oy); }
void Draw_SetAreaStart(int x, int y) { LOG(LOG_AREA_START, x, y); }
void Draw_SetAreaEnd(int x, int y) { LOG(LOG_AREA_END, x, y); }
void Draw_SetOffset(int x, int y) { LOG(LOG_OFFSET, x, y); }
void Draw_SetMask(int a, int b) { LOG(LOG_MASK, a, b); }
void Draw_ResetBuffer(void) {}
void Draw_FlushBuffer(void) {}
int Draw_ExequeSync(void) { return 0; }
/* Not checked. */
void Draw_DisplayArea(unsigned x, unsigned y) {}
void Draw_DisplayEnable(unsigned on) {}
void Draw_DisplayHorizontalRange(unsigned a, unsigned b) {}
void Draw_DisplayVerticalRange(unsigned a, unsigned b) {}
RECT g_ImageRect;
void *g_ImagePixels;
int g_ImageCount;
unsigned g_ImageSum;
unsigned Image_Sum(unsigned sum, int x, int y, int w, int h, const void *pixels) {
    int place[] = {x, y, w, h};
    for (int i = 0; i < 4; ++i) sum = (sum ^ (unsigned)place[i]) * 16777619u;
    for (int i = 0; i < w * h * 2; ++i) sum = (sum ^ ((const u_char *)pixels)[i]) * 16777619u;
    return sum;
}
void Draw_LoadImage(RECT *r, u_long *p) {
    g_ImageRect = *r; g_ImagePixels = p;
    ++g_ImageCount;
    g_ImageSum = Image_Sum(g_ImageSum, r->x, r->y, r->w, r->h, p);
}
void Draw_StoreImage(RECT *r, u_long *p) { abort(); }
void Draw_Reset(void) {}
void Draw_SetDisplayMode(DisplayMode *mode) {}
void Psyz_GpuCopyInterpolationPacket(const void *from, const void *to) {}
int ResetCallback(void) { return 0; }
void Psyz_DmaComplete(unsigned channel) {}
int VSync(int mode) { return 0; }
void psyz_log(unsigned level, const char *file, unsigned line, const char *func, const char *fmt, ...) {
    if (strstr(fmt, "not implemented")) return; /* clearing the texture cache */
    printf("%s:%u: %s\n", file, line, fmt);
    ++g_Failures;
}
int Draw_PushPrim(u_long *packet, int max_len) {
    /* The test only sends one command per packet, except that 64-bit hosts queue
     * several packets first; find the length from the command. */
    unsigned op = (unsigned)packet[0] >> 24;
    int gouraud = op >> 4 & 1, textured = op >> 2 & 1, count;
    if (op < 0x40) {
        int corners = op & 8 ? 4 : 3;
        count = 1 + corners * (1 + textured) + gouraud * (corners - 1);
    } else if (op < 0x60) count = 3 + gouraud;
    else count = 2 + textured + !(op >> 3 & 3);
    if (count > max_len) { printf("command %02X is cut short\n", op); ++g_Failures; count = max_len; }
    for (int i = 0; i < count; ++i) LOG((unsigned)packet[i]);
    return count;
}

void Log_Submit(void *ordering_table) {
    g_LogCount = 0;
    s_Gpu.cwc((u_long *)ordering_table);
    s_Gpu.exeque();
}
void Log_Check(const char *file, int line, const unsigned *expected, int count) {
    ++g_Checks;
    if (count == g_LogCount && !memcmp(expected, g_Log, count * sizeof(*expected))) return;
    ++g_Failures;
    printf("%s:%d: %d words, expected %d\n", file, line, g_LogCount, count);
    for (int i = 0; i < g_LogCount || i < count; ++i)
        printf("  %2d  %08X  %08X%s\n", i, i < g_LogCount ? g_Log[i] : 0, i < count ? expected[i] : 0,
               i >= g_LogCount || i >= count || g_Log[i] != expected[i] ? "  <--" : "");
}
#define SUBMIT(p) (termPrim(p), Log_Submit(p))

static void Primitives(void) {
    POLY_GT4 gt4 = {0}; POLY_FT3 ft3 = {0}; SPRT sprt = {0}; TILE tile = {0}; LINE_G2 line = {0};
    SetPolyGT4(&gt4);
    setRGB0(&gt4, 0x11, 0x22, 0x33); setRGB1(&gt4, 0x44, 0x55, 0x66);
    setRGB2(&gt4, 0x77, 0x88, 0x99); setRGB3(&gt4, 0xAA, 0xBB, 0xCC);
    setXY4(&gt4, -1, 2, 3, -4, 5, 6, 7, 8);
    setUV4(&gt4, 0x10, 0x20, 0x30, 0x40, 0x50, 0x60, 0x70, 0x80);
    gt4.clut = 0x7A3C; gt4.tpage = 0x011F;
    SetSemiTrans(&gt4, 1);
    SUBMIT(&gt4);
    CHECK_LOG(0x3E332211, 0x0002FFFF, 0x7A3C2010, 0x00665544, 0xFFFC0003, 0x011F4030,
              0x00998877, 0x00060005, 0x00006050, 0x00CCBBAA, 0x00080007, 0x00008070);
    SetPolyFT3(&ft3); setRGB0(&ft3, 1, 2, 3); setXY3(&ft3, 10, 11, 12, 13, 14, 15);
    setUV3(&ft3, 1, 2, 3, 4, 5, 6); ft3.clut = 0x1234; ft3.tpage = 0x5678;
    SUBMIT(&ft3);
    CHECK_LOG(0x24030201, 0x000B000A, 0x12340201, 0x000D000C, 0x56780403, 0x000F000E, 0x00000605);
    SetSprt(&sprt); setRGB0(&sprt, 0x80, 0x81, 0x82); setXY0(&sprt, -160, 100);
    setUV0(&sprt, 0xF0, 0x0F); setWH(&sprt, 64, 32); sprt.clut = 0x4321;
    SUBMIT(&sprt);
    CHECK_LOG(0x64828180, 0x0064FF60, 0x43210FF0, 0x00200040);
    SetTile(&tile); setRGB0(&tile, 1, 0, 0); setXY0(&tile, 0, 1); setWH(&tile, 320, 240);
    SUBMIT(&tile);
    CHECK_LOG(0x60000001, 0x00010000, 0x00F00140);
    SetLineG2(&line); setRGB0(&line, 1, 2, 3); setRGB1(&line, 4, 5, 6); setXY2(&line, 7, 8, 9, 10);
    SUBMIT(&line);
    CHECK_LOG(0x50030201, 0x00080007, 0x00060504, 0x000A0009);
}

static void Commands(void) {
    RECT rect = {640, 256, 64, 32};
    g_LogCount = 0;
    s_Gpu.clr(&rect, 0x332211); s_Gpu.exeque();
    CHECK_LOG(LOG_MASK, 0, 0, LOG_CLEAR, 640, 256, 64, 32, 0x11, 0x22, 0x33);
    DR_MOVE move = {0}; RECT from = {320, 16, 48, 24};
    SetDrawMove(&move, &from, 700, 300);
    SUBMIT(&move);
    int at = 0; while (at < g_LogCount && g_Log[at] != LOG_MOVE) ++at;
    CHECK(g_LogCount - at >= 7, 1);
    CHECK(g_Log[at + 1], 320); CHECK(g_Log[at + 2], 16); CHECK(g_Log[at + 3], 48);
    CHECK(g_Log[at + 4], 24); CHECK(g_Log[at + 5], 700); CHECK(g_Log[at + 6], 300);
    DR_TPAGE page = {0};
    SetDrawTPage(&page, 1, 0, 0x5B | 1 << 7); /* page 11, lower half, mode 2, 8 bits */
    SUBMIT(&page);
    CHECK_LOG(LOG_TEXPAGE, 11, 1, 2, 1, 0, 1);
    /* one at a time, without an ordering table */
    TILE tile = {0}; SetTile(&tile); setRGB0(&tile, 4, 5, 6); setXY0(&tile, 7, 8); setWH(&tile, 9, 10);
    g_LogCount = 0; DrawPrim(&page); DrawPrim(&tile);
    CHECK_LOG(LOG_TEXPAGE, 11, 1, 2, 1, 0, 1, 0x60060504, 0x00080007, 0x000A0009);
    DRAWENV env; memset(&env, 0, sizeof(env));
    env.clip = (RECT){0, 240, 320, 224}; env.ofs[0] = 160; env.ofs[1] = 352;
    env.tpage = 10; env.isbg = 1; env.r0 = 0x10; env.g0 = 0x20; env.b0 = 0x30; env.dtd = 1;
    SetDrawEnv(&env.dr_env, &env);
    SUBMIT(&env.dr_env);
    CHECK_LOG(LOG_AREA_START, 0, 240, LOG_AREA_END, 319, 463, LOG_OFFSET, 160, 352,
              LOG_TEXPAGE, 10, 0, 0, 0, 1, 0, LOG_WINDOW, 0, 0, 0, 0, LOG_MASK, 0, 0,
              0x60302010, 0xFF90FF60, 0x00E00140);
}

static void Gte(void) {
    POLY_GT3 poly = {0}; CVECTOR in = {0x12, 0x34, 0x56, 0x78}, out[3] = {{0}};
    for (int i = 0; i < 3; ++i) Psyz_GteDataWrite(20 + i, 0x34302010u + 0x010101u * i);
    Psyz_GteStRgb3Gt3(&poly);
    CHECK(poly.r0, 0x10); CHECK(poly.g0, 0x20); CHECK(poly.b0, 0x30); CHECK(poly.code, 0x34);
    CHECK(poly.r2, 0x12); CHECK(poly.g2, 0x22); CHECK(poly.b2, 0x32);
    Psyz_GteStRgb3(&out[0], &out[1], &out[2]);
    CHECK(out[1].r, 0x11); CHECK(out[1].g, 0x21); CHECK(out[1].b, 0x31); CHECK(out[1].cd, 0x34);
    Psyz_GteLdRgb(&in); /* a CVECTOR in memory order; the register has r lowest */
    CHECK(Psyz_GteDataRead(6), 0x78563412);
    Psyz_GteDataWrite(6, 0x04030201);
    CHECK(Psyz_GteDataRead(6), 0x04030201);
    Psyz_GteDataWrite(14, 0xFFFC0003);
    Psyz_GteStoreSxyTo(14, PSYZ_GP0_WORD(poly.x1));
    CHECK(poly.x1, 3); CHECK(poly.y1, -4);
    CHECK((int)((char *)PSYZ_GP0_WORD(poly.y1) - (char *)PSYZ_GP0_WORD(poly.r1)), 4);
}

int main(void) {
    setvbuf(stdout, NULL, _IONBF, 0); /* keep the results if a test crashes */
    unsigned probe = 1;
    ResetGraph(0); /* screen limits for the drawing area */
    GPU_cw((u_long *)&s_Gpu);
    Primitives();
    Commands();
    Gte();
    Test_Game();
    printf("%s-endian, %d-bit: %d checks, %d failed\n", *(char *)&probe ? "little" : "big",
           (int)sizeof(void *) * 8, g_Checks, g_Failures);
    return g_Failures != 0;
}
