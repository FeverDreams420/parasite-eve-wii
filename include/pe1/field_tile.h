#ifndef PE1_FIELD_TILE_H
#define PE1_FIELD_TILE_H

#include "pe1/byte_order.h"
#include "common.h"
#include "pe1/field_sprite_draw.h"
#include "pe1/field_sprite_params.h"
#include "pe1/gte_types.h"
#include "pe1/psyq_gpu.h"
#include "pe1/psyq_libc.h"
#include "pe1/render_prim.h"
#include "pe1/render_tint.h"

/* Flat colour tiles linked straight into the active ordering table. */

/* An ordering-table entry or packet seen both as its tag and as the native
 * address the GPU packet chain links through. */
typedef union FieldTileAddress {
    RenderGpuTag *tag;
    char *bytes;
    uintptr_t word;
} FieldTileAddress;

/* Entry `depth` of the table held in `base`: retail adds the scaled depth
 * to the table address as an integer, index first. */
#define TILE_OT_ENTRY(entry, base, table, depth) \
    ((base).word = (uintptr_t)(table), (entry).word = (depth) * sizeof(RenderGpuTag) + (base).word)

/* PSY-Q addPrim: link `packet` (with a RenderGpuTag tag) in front of the
 * chain at `entry`, storing full native addresses in each tag. */
#define TILE_OT_ADDPRIM(entry, packet, link) \
    ((packet)->tag.address = (entry).tag->address, \
     (link).tag = &(packet)->tag, \
     (entry).tag->address = (link).word)

/* One-pixel TILE_1 packet. */
typedef struct FieldTilePoint {
    RenderGpuTag tag;
    PE1_GP0_BYTES(r, g, b, command);
    PE1_GP0_HALVES(s16, x, y);
} FieldTilePoint;

/* PSY-Q POLY_G4 (history trail and ring band quads). */
typedef struct FieldG4Packet {
    RenderGpuTag tag;
    PE1_GP0_BYTES(r0, g0, b0, code);
    PE1_GP0_HALVES(s16, x0, y0);
    PE1_GP0_BYTES(r1, g1, b1, p1);
    PE1_GP0_HALVES(s16, x1, y1);
    PE1_GP0_BYTES(r2, g2, b2, p2);
    PE1_GP0_HALVES(s16, x2, y2);
    PE1_GP0_BYTES(r3, g3, b3, p3);
    PE1_GP0_HALVES(s16, x3, y3);
} FieldG4Packet;

PE1_STATIC_ASSERT(sizeof(FieldG4Packet) == ((sizeof(RenderGpuTag) + 32 + _Alignof(FieldG4Packet) - 1) / _Alignof(FieldG4Packet)) * _Alignof(FieldG4Packet), field_g4_packet_size);

/* Matches render_object.h, for includers that do not include that header. */

void SetSemiTrans(void *packet, int dither);
void SetTile1(FieldTilePoint *tile);

#endif
