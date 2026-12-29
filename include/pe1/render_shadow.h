#ifndef PE1_RENDER_SHADOW_H
#define PE1_RENDER_SHADOW_H

#include "pe1/byte_order.h"
#include "common.h"
#include "pe1/field_actor.h"
#include "pe1/gte_types.h"
#include "pe1/render_object.h"
#include "pe1/render_tint.h"

/* Ground shadow quad drawn under a field actor (POLY_FT4 layout). */
typedef struct RenderShadowQuad {
    RenderNativeTag tag;
    PE1_GP0_BYTES(r0, g0, b0, code);
    s32 xy0;
    PE1_GP0_UV(u0, v0, clut);
    s32 xy1;
    PE1_GP0_UV(u1, v1, tpage);
    s32 xy2;
    PE1_GP0_UV(u2, v2, pad2);
    s32 xy3;
    PE1_GP0_UV(u3, v3, pad3);
} RenderShadowQuad;

/* 16.16 world coordinate; the shadow uses the integer half. */
typedef struct RenderShadowCoord {
    PE1_LOW_HIGH(int fraction : 16, int integer : 16);
} RenderShadowCoord;

/* The shadow pass uses the same native actor as movement and battle. */
typedef FieldActor RenderShadowActor;
PE1_STATIC_ASSERT(PE1_OFFSETOF(RenderShadowQuad, r0) == sizeof(RenderNativeTag) + PE1_GP0_OFFSET(0, 1), render_shadow_payload_offset);
PE1_STATIC_ASSERT(sizeof(((FieldActor *)0)->shadow_quads) ==
                  sizeof(((FieldActor *)0)->allocation_block), shadow_allocation_pointer_size);

int Render_DrawActorShadow(RenderShadowActor *actor);

#endif
