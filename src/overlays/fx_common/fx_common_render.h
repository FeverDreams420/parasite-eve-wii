#ifndef FX_COMMON_RENDER_H
#define FX_COMMON_RENDER_H

#include "pe1/byte_order.h"
#include "fx_common.h"

typedef GteShortVector FxCommonVector;
long RotAverageNclip3(const FxCommonVector *, const FxCommonVector *, const FxCommonVector *, u32 *,
                  u32 *, u32 *, s32 *, s32 *, u32 *);
long RotAverageNclip4(const FxCommonVector *, const FxCommonVector *, const FxCommonVector *,
                  const FxCommonVector *, u32 *, u32 *, u32 *, u32 *, s32 *, s32 *, u32 *);

struct FxCommonPolyResource {
    u16 counts[8];
    s32 offsets[8];
};

typedef union FxCommonUv {
    u16 packed;
    struct {
#if PE1_BIG_ENDIAN
        u8 v, u;
#else
        u8 u, v;
#endif
    } components;
} FxCommonUv;
typedef struct FxCommonRenderScratchpad {
    u32 screenCoordinates[4];
    s32 perspective;
    u32 transformFlags;
    s32 orderingDepth;
    s32 reserved1c;
    s32 normalClip;
    s32 depthBias;
    FxCommonVector *vertices[4];
    FxCommonVector midpoints[5];
    u32 midpointScreenCoordinates[5];
    FxCommonUv midpointUv[6];
} FxCommonRenderScratchpad;
typedef struct FxCommonFt4Packet {
    RenderNativeTag tag;
    u32 color;
    u32 xy0;
    PE1_GP0_HALVES(u16, uv0, clut);
    u32 xy1;
    PE1_GP0_HALVES(u16, uv1, tpage);
    u32 xy2;
    PE1_GP0_HALVES(u16, uv2, pad0);
    u32 xy3;
    PE1_GP0_HALVES(u16, uv3, pad1);
} FxCommonFt4Packet;

typedef struct FxCommonTextureHeader {
    u16 clut;
    FxCommonUv uv1;
    u16 tpage;
} FxCommonTextureHeader;
typedef struct FxCommonFt3Packet {
    RenderNativeTag tag;
    u32 color;
    u32 xy0;
    PE1_GP0_HALVES(u16, uv0, clut);
    u32 xy1;
    PE1_GP0_HALVES(u16, uv1, tpage);
    u32 xy2;
    PE1_GP0_HALVES(u16, uv2, pad);
} FxCommonFt3Packet;
PE1_STATIC_ASSERT(offsetof(FxCommonFt3Packet,uv2)==sizeof(RenderNativeTag)+PE1_GP0_OFFSET(24, 2), fx_common_ft3_uv2);
typedef struct FxCommonTextureSet {
#if PE1_BIG_ENDIAN /* whole words are copied into packets */
    u16 clut;
    FxCommonUv uv0;
    u16 tpage;
    FxCommonUv uv1;
    FxCommonUv uv3;
    FxCommonUv uv2;
#else
    FxCommonUv uv0;
    u16 clut;
    FxCommonUv uv1;
    u16 tpage;
    FxCommonUv uv2;
    FxCommonUv uv3;
#endif
} FxCommonTextureSet;
typedef struct FxCommonTexturedQuad {
    u32 color;
    FxCommonTextureSet textures[3];
    FxCommonVector vertices[4];
} FxCommonTexturedQuad;
typedef struct FxCommonTexturedTriangle {
    u32 color;
    FxCommonTextureSet textures[3];
    FxCommonVector vertices[3];
} FxCommonTexturedTriangle;

typedef struct FxCommonGt3Packet {
    RenderNativeTag tag;
    u32 color0, xy0, texture0, color1, xy1, texture1, color2, xy2, texture2;
} FxCommonGt3Packet;
typedef struct FxCommonGt4Packet {
    RenderNativeTag tag;
    u32 color0;
    u32 xy0;
    u32 texture0;
    u32 color1;
    u32 xy1;
    u32 texture1;
    u32 color2;
    u32 xy2;
    u32 texture2;
    u32 color3;
    u32 xy3;
    PE1_GP0_HALVES(u16, uv3, pad);
} FxCommonGt4Packet;
typedef struct FxCommonF3Packet {
    RenderNativeTag tag;
    u32 color, xy0, xy1, xy2;
} FxCommonF3Packet;
typedef struct FxCommonF4Packet {
    RenderNativeTag tag;
    u32 color, xy0, xy1, xy2, xy3;
} FxCommonF4Packet;
typedef struct FxCommonG3Packet {
    RenderNativeTag tag;
    u32 color0, xy0, color1, xy1, color2, xy2;
} FxCommonG3Packet;
typedef struct FxCommonG4Packet {
    RenderNativeTag tag;
    u32 color0, xy0, color1, xy1, color2, xy2, color3, xy3;
} FxCommonG4Packet;
typedef struct FxCommonFlatTriangle {
    u32 color;
    FxCommonVector vertices[3];
} FxCommonFlatTriangle;
typedef struct FxCommonFlatQuad {
    u32 color;
    FxCommonVector vertices[4];
} FxCommonFlatQuad;
typedef struct FxCommonColoredTriangle {
    u32 colors[3];
    FxCommonVector vertices[3];
} FxCommonColoredTriangle;
typedef struct FxCommonColoredQuad {
    u32 colors[4];
    FxCommonVector vertices[4];
} FxCommonColoredQuad;
typedef struct FxCommonColoredTexturedTriangle {
    u32 colors[3];
    FxCommonTextureSet texture;
    u8 unknown18[12];
    FxCommonVector vertices[3];
} FxCommonColoredTexturedTriangle;
typedef struct FxCommonColoredTexturedQuad {
    u32 colors[4];
    FxCommonTextureSet texture;
    u8 unknown1c[16];
    FxCommonVector vertices[4];
} FxCommonColoredTexturedQuad;
extern s32 g_FxCommonDepthBase;

#endif
