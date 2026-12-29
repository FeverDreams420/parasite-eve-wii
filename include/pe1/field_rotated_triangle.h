#ifndef PE1_FIELD_ROTATED_TRIANGLE_H
#define PE1_FIELD_ROTATED_TRIANGLE_H

#include "pe1/byte_order.h"
#include "common.h"
#include "pe1/field_tile.h"
#include "pe1/gte_types.h"
#include "pe1/render_object.h"
#include "pe1/render_prim.h"
#include "pe1/render_tint.h"

/* Field engine rotated triangle (FieldFx_DrawRotatedTriangle): a gouraud fan blade with
 * its apex at the anchor and its base `length` away in the local XZ plane,
 * turned by a YXZ rotation and drawn as a PSY-Q POLY_G3. */

typedef struct FieldG3Packet {
    RenderGpuTag tag;
    PE1_GP0_BYTES(r0, g0, b0, code);
    PE1_GP0_HALVES(s16, x0, y0);
    PE1_GP0_BYTES(r1, g1, b1, p1);
    PE1_GP0_HALVES(s16, x1, y1);
    PE1_GP0_BYTES(r2, g2, b2, p2);
    PE1_GP0_HALVES(s16, x2, y2);
} FieldG3Packet;

PE1_STATIC_ASSERT(sizeof(FieldG3Packet) == ((sizeof(RenderGpuTag) + 24 + _Alignof(FieldG3Packet) - 1) / _Alignof(FieldG3Packet)) * _Alignof(FieldG3Packet), field_g3_packet_size);

/* Black default for a missing corner colour. */
extern RenderColor g_FieldFxBlackColor;

void SetPolyG3(FieldG3Packet *packet);
GteMatrix *MulRotMatrix(GteMatrix *matrix);

#endif /* PE1_FIELD_ROTATED_TRIANGLE_H */
