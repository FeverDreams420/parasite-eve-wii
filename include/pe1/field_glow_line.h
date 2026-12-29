#ifndef PE1_FIELD_GLOW_LINE_H
#define PE1_FIELD_GLOW_LINE_H

#include "pe1/byte_order.h"
#include "common.h"
#include "pe1/field_tile.h"
#include "pe1/gte_types.h"
#include "pe1/psyq_gpu.h"
#include "pe1/render_prim.h"
#include "pe1/render_tint.h"

/* Field engine glow line (FieldFx_DrawGlowLine): a gouraud line between two
 * projected points plus a textured glow quad laid across it. */

/* PSY-Q LINE_G2. */
typedef struct FieldLineG2Packet {
    RenderGpuTag tag;
    PE1_GP0_BYTES(r0, g0, b0, code);
    union { u32 xy0; struct { PE1_GP0_HALVES(s16, x0, y0); }; };
    PE1_GP0_BYTES(r1, g1, b1, p1);
    union { u32 xy1; struct { PE1_GP0_HALVES(s16, x1, y1); }; };
} FieldLineG2Packet;

/* PSY-Q POLY_GT4. */
typedef struct FieldGlowQuadPacket {
    RenderGpuTag tag;
    PE1_GP0_BYTES(r0, g0, b0, code);
    PE1_GP0_HALVES(s16, x0, y0);
    PE1_GP0_UV(u0, v0, clut);
    PE1_GP0_BYTES(r1, g1, b1, p1);
    PE1_GP0_HALVES(s16, x1, y1);
    PE1_GP0_UV(u1, v1, tpage);
    PE1_GP0_BYTES(r2, g2, b2, p2);
    PE1_GP0_HALVES(s16, x2, y2);
    PE1_GP0_UV(u2, v2, pad2);
    PE1_GP0_BYTES(r3, g3, b3, p3);
    PE1_GP0_HALVES(s16, x3, y3);
    PE1_GP0_UV(u3, v3, pad3);
} FieldGlowQuadPacket;

PE1_STATIC_ASSERT(sizeof(FieldLineG2Packet) == ((sizeof(RenderGpuTag) + 16 + _Alignof(FieldLineG2Packet) - 1) / _Alignof(FieldLineG2Packet)) * _Alignof(FieldLineG2Packet), field_line_g2_size);
PE1_STATIC_ASSERT(sizeof(FieldGlowQuadPacket) == ((sizeof(RenderGpuTag) + 48 + _Alignof(FieldGlowQuadPacket) - 1) / _Alignof(FieldGlowQuadPacket)) * _Alignof(FieldGlowQuadPacket), field_glow_quad_size);

void FieldFx_DrawGlowLine(GteShortVector *from, GteShortVector *to, u8 *color0,
                         u8 *color1, int scale0, int scale1, int mode);

/* Texture page of the shared effect sheet. */
#include "pe1/field_texture_tables.h"

#endif /* PE1_FIELD_GLOW_LINE_H */
