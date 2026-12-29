// Shows a picture from PS1 video memory: copies it into a GX texture and lets the
// GPU scale it to the screen. libogc side, see wii_os.c.
#include <gccore.h>
#include <malloc.h>
#include <stdbool.h>
#include <string.h>
#include "wii.h"

#define VRAM_W 1024
#define VRAM_H 512
#define MAX_W 640
#define MAX_H 512
#define FIFO_SIZE (256 * 1024)

static GXRModeObj* mode;
static void *console_fb, *frames[2];
static u8* texture;
static int next_frame;
static bool ready, failed, smooth_picture, narrow_picture;

void Wii_SetPicture(int smooth, int narrow) {
    smooth_picture = smooth != 0;
    narrow_picture = narrow != 0;
}

void Wii_VideoInit(void* video_mode, void* console) {
    mode = video_mode;
    console_fb = console;
}

static bool StartGx(void) {
    static const GXColor black = {0, 0, 0, 255};
    void* fifo = memalign(32, FIFO_SIZE);
    texture = memalign(32, MAX_W * MAX_H * 4);
    frames[0] = SYS_AllocateFramebuffer(mode);
    frames[1] = SYS_AllocateFramebuffer(mode);
    if (!fifo || !texture || !frames[0] || !frames[1]) {
        return false;
    }
    memset(fifo, 0, FIFO_SIZE);
    for (int i = 0; i < 2; i++) {
        DCInvalidateRange(frames[i], VIDEO_GetFrameBufferSize(mode));
        frames[i] = MEM_K0_TO_K1(frames[i]);
        VIDEO_ClearFrameBuffer(mode, frames[i], COLOR_BLACK);
    }
    GX_Init(fifo, FIFO_SIZE);
    GX_SetCopyClear(black, GX_MAX_Z24);
    GX_SetViewport(0, 0, mode->fbWidth, mode->efbHeight, 0, 1);
    GX_SetScissor(0, 0, mode->fbWidth, mode->efbHeight);
    GX_SetDispCopySrc(0, 0, mode->fbWidth, mode->efbHeight);
    GX_SetDispCopyDst(mode->fbWidth,
        GX_SetDispCopyYScale(GX_GetYScaleFactor(mode->efbHeight, mode->xfbHeight)));
    // The flicker filter would blur lines together. PS1 lines are drawn twice, so
    // they do not flicker on an interlaced TV.
    GX_SetCopyFilter(mode->aa, mode->sample_pattern, GX_FALSE, mode->vfilter);
    GX_SetFieldMode(mode->field_rendering,
        mode->viHeight == 2 * mode->xfbHeight ? GX_ENABLE : GX_DISABLE);
    GX_SetPixelFmt(GX_PF_RGB8_Z24, GX_ZC_LINEAR);
    GX_SetDispCopyGamma(GX_GM_1_0);
    GX_SetCullMode(GX_CULL_NONE);
    GX_SetZMode(GX_FALSE, GX_ALWAYS, GX_FALSE);
    GX_SetAlphaUpdate(GX_FALSE);
    GX_SetBlendMode(GX_BM_NONE, GX_BL_ONE, GX_BL_ZERO, GX_LO_CLEAR);

    GX_ClearVtxDesc();
    GX_SetVtxDesc(GX_VA_POS, GX_DIRECT);
    GX_SetVtxDesc(GX_VA_TEX0, GX_DIRECT);
    GX_SetVtxAttrFmt(GX_VTXFMT0, GX_VA_POS, GX_POS_XY, GX_F32, 0);
    GX_SetVtxAttrFmt(GX_VTXFMT0, GX_VA_TEX0, GX_TEX_ST, GX_F32, 0);
    GX_SetNumChans(0);
    GX_SetNumTexGens(1);
    GX_SetTexCoordGen(GX_TEXCOORD0, GX_TG_MTX2x4, GX_TG_TEX0, GX_IDENTITY);
    GX_SetNumTevStages(1);
    GX_SetTevOp(GX_TEVSTAGE0, GX_REPLACE);
    GX_SetTevOrder(GX_TEVSTAGE0, GX_TEXCOORD0, GX_TEXMAP0, GX_COLORNULL);

    Mtx view;
    Mtx44 projection;
    guMtxIdentity(view);
    GX_LoadPosMtxImm(view, GX_PNMTX0);
    guOrtho(projection, 0, 1, 0, 1, 0, 1);
    GX_LoadProjectionMtx(projection, GX_ORTHOGRAPHIC);
    return true;
}

// Textures are stored in tiles of 4 by 4. PS1 pixels are little-endian with red
// lowest; RGB5A3 is big-endian with blue lowest.
static void CopyRgb15(const u8* vram, int x, int y, int w, int h) {
    u16* out = (u16*)texture;
    for (int ty = 0; ty < h; ty += 4) {
        for (int tx = 0; tx < w; tx += 4) {
            for (int row = 0; row < 4; row++) {
                const u16* in =
                    (const u16*)&vram[((y + ty + row) & (VRAM_H - 1)) * VRAM_W * 2];
                for (int i = 0; i < 4; i++) {
                    unsigned c = __builtin_bswap16(in[(x + tx + i) & (VRAM_W - 1)]);
                    *out++ = (u16)(0x8000 | (c & 31) << 10 | (c & 0x3E0) | (c >> 10 & 31));
                }
            }
        }
    }
}

// Three bytes per pixel, across halfwords. RGBA8 tiles hold alpha and red, then
// green and blue.
static void CopyRgb24(const u8* vram, int x, int y, int w, int h) {
    u8* out = texture;
    for (int ty = 0; ty < h; ty += 4) {
        for (int tx = 0; tx < w; tx += 4, out += 64) {
            for (int row = 0; row < 4; row++) {
                const u8* in = &vram[((y + ty + row) & (VRAM_H - 1)) * VRAM_W * 2];
                int at = x * 2 + tx * 3;
                for (int i = 0; i < 4; i++, at += 3) {
                    int o = (row * 4 + i) * 2;
                    out[o] = 255;
                    out[o + 1] = in[at & (VRAM_W * 2 - 1)];
                    out[o + 32] = in[(at + 1) & (VRAM_W * 2 - 1)];
                    out[o + 33] = in[(at + 2) & (VRAM_W * 2 - 1)];
                }
            }
        }
    }
}

void Wii_ShowPicture(const unsigned char* vram, int x, int y, int w, int h, int rgb24) {
    if (!ready) {
        if (failed || !vram) {
            return; // keep the console until there is something to see
        }
        ready = StartGx();
        failed = !ready;
        if (failed) {
            return;
        }
    }
    if (vram && w > 0 && h > 0) {
        GXTexObj object;
        w = w < MAX_W ? w : MAX_W;
        h = h < MAX_H ? h : MAX_H;
        int stored_w = (w + 3) & ~3, stored_h = (h + 3) & ~3;
        if (rgb24) {
            CopyRgb24(vram, x, y, w, h);
        } else {
            CopyRgb15(vram, x, y, w, h);
        }
        DCFlushRange(texture, stored_w * stored_h * (rgb24 ? 4 : 2));
        GX_InvalidateTexAll();
        GX_InitTexObj(&object, texture, stored_w, stored_h,
                      rgb24 ? GX_TF_RGBA8 : GX_TF_RGB5A3, GX_CLAMP, GX_CLAMP, GX_FALSE);
        // Whole multiples keep pixels sharp. 224 lines are shown as 448 with a black
        // border, as on a PS1.
        int lines = h <= mode->efbHeight / 2 ? h * 2 : h;
        bool exact = mode->efbHeight == 480 && lines >= 400 && lines <= 480;
        f32 top = exact ? (480 - lines) / 960.0f : 0;
        f32 left = narrow_picture ? 0.125f : 0;
        if (exact && mode->fbWidth % w == 0 && !smooth_picture && !narrow_picture) {
            GX_InitTexObjFilterMode(&object, GX_NEAR, GX_NEAR);
        }
        GX_LoadTexObj(&object, GX_TEXMAP0);
        f32 s = (f32)w / stored_w, t = (f32)h / stored_h;
        GX_Begin(GX_QUADS, GX_VTXFMT0, 4);
        GX_Position2f32(left, top); GX_TexCoord2f32(0, 0);
        GX_Position2f32(1 - left, top); GX_TexCoord2f32(s, 0);
        GX_Position2f32(1 - left, 1 - top); GX_TexCoord2f32(s, t);
        GX_Position2f32(left, 1 - top); GX_TexCoord2f32(0, t);
        GX_End();
    }
    GX_CopyDisp(frames[next_frame], GX_TRUE);
    GX_DrawDone();
    VIDEO_SetNextFramebuffer(frames[next_frame]);
    VIDEO_Flush();
    next_frame ^= 1;
}

void Wii_ShowConsole(void) {
    VIDEO_SetNextFramebuffer(console_fb);
    VIDEO_Flush();
    VIDEO_WaitVSync();
}
