#ifndef PE1_FIELD_TEXTURED_RIBBON_H
#define PE1_FIELD_TEXTURED_RIBBON_H

#include "pe1/byte_order.h"
#include "common.h"
#include "pe1/gte_types.h"
#include "pe1/psyq_gpu.h"
#include "pe1/render_object.h"
#include "pe1/render_prim.h"
#include "pe1/render_tint.h"

/* Field engine textured ribbon (FieldFx_DrawTexturedRibbon): a strip of POLY_GT4 quads
 * along a point list, each joint widened across the screen-space direction
 * of its segment and shaded between two colours. */

/* A packet colour seen as bytes or as the whole word copied between
 * corners; the three-byte array keeps the union in memory (BLKmode), so
 * byte stores stay single `sb`s. */
typedef struct FieldRibbonBytes {
    PE1_GP0_BYTES(r, g, b, code);
} FieldRibbonBytes;

typedef union FieldRibbonColor {
    FieldRibbonBytes bytes;
    u32 word;
} FieldRibbonColor;

typedef struct FieldScreenPoint {
    PE1_GP0_HALVES(s16, x, y);
} FieldScreenPoint;

/* A projected corner, copied whole from the previous quad. */
typedef union FieldRibbonPoint {
    FieldScreenPoint xy;
    u32 word;
} FieldRibbonPoint;

/* PSY-Q POLY_GT4. */
typedef struct FieldRibbonPacket {
    RenderGpuTag tag;
    FieldRibbonColor c0;
    FieldRibbonPoint p0;
    PE1_GP0_UV(u0, v0, clut);
    FieldRibbonColor c1;
    FieldRibbonPoint p1;
    PE1_GP0_UV(u1, v1, tpage);
    FieldRibbonColor c2;
    FieldRibbonPoint p2;
    PE1_GP0_UV(u2, v2, pad2);
    FieldRibbonColor c3;
    FieldRibbonPoint p3;
    PE1_GP0_UV(u3, v3, pad3);
} FieldRibbonPacket;

PE1_STATIC_ASSERT(sizeof(FieldRibbonColor) == 4, field_ribbon_color_size);
PE1_STATIC_ASSERT(sizeof(FieldRibbonPacket) == ((sizeof(RenderGpuTag) + 48 + _Alignof(FieldRibbonPacket) - 1) / _Alignof(FieldRibbonPacket)) * _Alignof(FieldRibbonPacket), field_ribbon_packet_size);

#endif /* PE1_FIELD_TEXTURED_RIBBON_H */
