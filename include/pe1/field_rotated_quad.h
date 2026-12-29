#ifndef PE1_FIELD_ROTATED_QUAD_H
#define PE1_FIELD_ROTATED_QUAD_H

#include "pe1/byte_order.h"
#include "common.h"
#include "pe1/gte_types.h"
#include "pe1/psyq_gpu.h"
#include "pe1/render_object.h"
#include "pe1/render_prim.h"
#include "pe1/render_tint.h"

/* Field engine rotated quad (FieldFx_DrawRotatedQuad): a gouraud textured rectangle
 * spanned in the local XZ plane, turned by a YXZ rotation about a projected
 * anchor and drawn as a PSY-Q POLY_GT4. */

/* Field offsets below describe the serialized payload; the native GPU tag
 * expands while the 48-byte command payload retains its original layout. */
typedef struct FieldGt4Packet {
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
} FieldGt4Packet;

PE1_STATIC_ASSERT(sizeof(FieldGt4Packet) == ((sizeof(RenderGpuTag) + 48 + _Alignof(FieldGt4Packet) - 1) / _Alignof(FieldGt4Packet)) * _Alignof(FieldGt4Packet), field_gt4_packet_size);

/* Black default for a missing corner colour. */
extern RenderColor g_FieldFxBlackColor;
/* Texture page of the current sprite parameter block. */

GteMatrix *MulRotMatrix(GteMatrix *matrix);

#endif /* PE1_FIELD_ROTATED_QUAD_H */
