/* Field effects, projected by the GTE and drawn. The sums are those of the PC
 * code before it was changed for big-endian. */
#include "pe1/byte_order.h"
#include "common.h"
#include "pe1/field_billboard.h"
#include "pe1/field_glow_layers.h"
#include "pe1/field_oriented_sprite.h"
#include "pe1/field_particle_chain.h"
#include "pe1/field_shaded_quad.h"
#include "pe1/field_shaded_ring.h"
#include "pe1/field_sprite_state.h"
#include "pe1/field_textured_strip.h"
#include "pe1/geom_state.h"
#include "pe1/gte.h"
#include "pe1/gte_types.h"
#include "pe1/psyq_libc.h"
#include "pe1/render_object.h"
#include "pe1/render_prim.h"
#include "pe1/render_animation_frame.h"
#include "pe1/render_matrix_slot.h"
#include "pe1/particle_augment.h"
#include "pe1/field_sprite_params.h"
#include "pe1/field_texture_tables.h"
#include "pe1/asset_find.h"
#include "pe1/field_actor.h"
#include "pe1/field_effect_modules.h"
#include "pe1/field_effect_pool.h"
#include "pe1/field_flash_burst.h"
#include "pe1/field_glow_line.h"
#include "pe1/field_history_trail.h"
#include "pe1/field_orbit_point.h"
#include "pe1/field_owner_actor.h"
#include "pe1/field_pulled_sprite.h"
#include "pe1/field_ring_band.h"
#include "pe1/field_ring_geometry.h"
#include "pe1/field_rotated_quad.h"
#include "pe1/field_rotated_triangle.h"
#include "pe1/field_shape_quads.h"
#include "pe1/field_sprite_draw.h"
#include "pe1/field_star_fan.h"
#include "pe1/field_textured_ribbon.h"
#include "pe1/field_tile.h"
#include "pe1/field_tri_test.h"
#include "pe1/fieldfx_task.h"
#include "pe1/fieldfx_calls.h"
#include "pe1/pe_image.h"
#include "pe1/psyq_gpu.h"
#include "pe1/random.h"
#include "pe1/room_fx.h"
#include "pe1/scene_assets.h"
#include "pe1/field_textured_chain_node.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "check.h"
extern int g_DrawPacketOffset;
extern GteShortVector g_FieldFxCellQuad[4];
static _Alignas(16) u8 arena[2][0x8000];
static RenderNativeTag table[2][4096];
static GteMatrix view = {{{4000,300,-200},{-250,4050,150},{220,-120,4060}},{12,-30,900}};
static const char *name;
int g_ActiveDrawSlot;
static void begin(const char *n){
    name=n; g_ActiveDrawSlot=0; g_DrawPacketOffset=0; memset(arena,0,sizeof arena);
    g_RenderAnimBufferBase[0]=(void*)arena[0]; g_RenderAnimBufferBase[1]=(void*)arena[1];
    D_800B0E38.ordering[0]=(void*)table[0]; D_800B0E38.ordering[1]=(void*)table[1];
    for(int k=0;k<2;++k)for(int i=0;i<4096;++i){table[k][i].address=i?(uintptr_t)&table[k][i-1]:0xFFFFFF;table[k][i].length=0;}
    D_800BCFA4.value=(void*)&view;
}
/* FNV-1a over the words drawn. */
static const unsigned s_Sums[] = {
    0x795DFF64, 0xD3790055, 0x98E94B37, 0xEB32026A, 0xB38A35DE, 0x2C147091,
    0xAB082027, 0xF37336A6, 0x34C31F2B, 0xB603911F, 0xE9368339, 0x60AFE53F,
    0x2AF60554, 0xED8E5AC6, 0xBA476B5B, 0x22FB17C3, 0xC1795815, 0xC5D4F1EE,
    0xC038273E, 0xC5223DBB, 0xEDEA96D5, 0xAA59B0EC,
};
static void end(void){
    static unsigned draw;
    unsigned sum=2166136261u;
    Log_Submit(&table[0][4095]);
    for(int i=0;i<g_LogCount;++i)sum=(sum^g_Log[i])*16777619u;
    unsigned expected=draw<sizeof(s_Sums)/sizeof(*s_Sums)?s_Sums[draw]:0;
    ++draw; ++g_Checks;
    if(sum!=expected){++g_Failures;printf("%s: %d words, sum %08X, expected %08X\n",name,g_LogCount,sum,expected);}
}
static int s_distance[2]={400,400};
void Test_Effects(void){
    g_GeomScroll.state.position.projectionDistance=(void*)s_distance;
    GteShortVector pos={40,-25,300,0}, to={-60,35,420,0};
    GteRotation rot={200,300,-150,0};
    RenderColor c0={0x20,0x60,0xA0,0}, c1={0x91,0x52,0x13,0}, c2={0x0F,0xEE,0x77,0};
    gte_SetGeomOffset(160,112); gte_ctc2_26(400); gte_lddqa(-100); gte_lddqb(0x100000);
    gte_ldrotmatrix(&view); gte_ldtransmatrix(&view);
    begin("shape quads");FieldFx_DrawShapeQuads(&pos,&rot,4096,5000,3,0x7A3C,0x1F,100,&c0);end();
    begin("star fan");FieldFx_DrawStarFan(&pos,60,30,8,&rot,4096,4096,&c0,&c1,120,1);end();
    begin("ring band");FieldFx_DrawRingBand(&pos,30,60,8,&rot,4096,4096,&c0,&c1,120,1);end();
    begin("rotated triangle");FieldFx_DrawRotatedTriangle(&pos,&rot,50,20,&c0,&c1,&c2,120,1);end();
    FieldTrailPair trail[6]; memset(trail,0,sizeof trail);
    for(int i=0;i<5;++i){GteShortVector a={10*i,5*i,300+i*9,1},b={10*i+30,5*i-20,310+i*9,1};memcpy(&trail[i].head,&a,8);memcpy(&trail[i].tail,&b,8);}
    begin("history trail");FieldFx_DrawHistoryTrail(&pos,&to,4,(u8*)&c0,(u8*)&c1,110,trail,1);end();
    begin("screen tint");FieldFx_DrawScreenTint((u8*)&c0,100,1,7);end();
    begin("haloed point");FieldFx_DrawHaloedPoint(&pos,&c0,100,1);end();
    begin("point tile");FieldFx_DrawPointTile(&pos,(u8*)&c0,100,1);end();
    begin("rotated quad");FieldFx_DrawRotatedQuad(&pos,&rot,50,20,8,16,32,48,0x7A3C,&c0,&c1,120,1);end();
    begin("orbit point");FieldFx_DrawOrbitPoint(33,-44,&c0,100,1);end();
    begin("glow line");FieldFx_DrawGlowLine(&pos,&to,(u8*)&c0,(u8*)&c1,100,120,1);end();
    GteShortVector pts[5]={{0,0,300,0},{30,10,310,0},{60,-10,330,0},{90,25,350,0},{120,5,360,0}};
    begin("textured ribbon");FieldFx_DrawTexturedRibbon(pts,4,12,8,16,24,31,0x1F,0x7A3C,110,&c0,&c1,1);end();
    begin("pulled sprite");FieldFx_DrawPulledSprite(&pos,4096,5000,3,0x7A3C,0x1F,100,&c0,900);end();

    FieldFx_SetSpriteTexturePreset(0); FieldFx_SetSpriteColorMode(0); FieldFx_SetSpriteCellSize(16,24);
    FieldFx_SetSpriteBlendMode(1);
    FieldOrientedSprite os={{40,-25,300,0},{200,300,-150,0},{4096,5000,4096,0},{0x20,0x60,0xA0,0},0x35,0x12,2,0x70};
    begin("oriented sprite");FieldFx_DrawOrientedSprite(&os);end();
    FieldBillboard bb;memset(&bb,0,sizeof bb);bb.position=pos;bb.scaleX=4096;bb.scaleY=6000;memcpy(bb.rgb,&c0,4);bb.cell=0x35;bb.clut=0x12;bb.depth=2;bb.brightness=0x70;
    begin("billboard");FieldFx_DrawBillboard(&bb);end();
    bb.angle=333;bb.brightness=0x80;begin("turned billboard");FieldFx_DrawBillboard(&bb);end();
    GteMatrix place={{{4096,100,0},{-100,4096,0},{0,0,4096}},{40,-25,300}},m;
    FieldGlowSprite gs={0x20,0x60,0xA0,0,0x35,0x12,3,0,2,0x70,{0}};
    for(int mode=0;mode<2;++mode){m=place;begin("glow sprite");FieldFx_DrawGlowSprite(&gs,&m,mode);end();}
    FieldShadedQuadColors q={{{1,2,3,0},{40,50,60,0},{70,80,90,0},{100,110,120,0}},2,0x70};
    for(int mode=0;mode<2;++mode){m=place;begin("shaded quad");FieldFx_DrawShadedQuad(&q,&m,mode);end();}
    GteShortVector ringv[16];FieldRingGeometry ring={0};ring.source=ringv;ring.color0[0]=9;ring.color0[1]=0x60;ring.color0[2]=0xA0;ring.color1[0]=0x90;ring.color1[1]=0x50;ring.color1[2]=0x10;ring.mode=8;ring.extent0=20;ring.extent1=50;ring.offset=2;ring.intensity=0x70;
    FieldFx_BuildRingGeometry(&ring);
    m=place;begin("shaded ring");FieldFx_DrawShadedRing(&ring,&m,0);end();
    FieldStripNode nodes[3];memset(nodes,0,sizeof nodes);
    for(int i=0;i<3;++i){memcpy(nodes[i].rgb,&c0,4);nodes[i].visible=1;nodes[i].brightness=0x70;nodes[i].edgeA=(GteShortVector){20*i,0,300,0};nodes[i].edgeB=(GteShortVector){20*i+4,30,320,0};}
    FieldTexturedStrip strip;memset(&strip,0,sizeof strip);strip.nodes=nodes;strip.count=3;strip.cell=0x35;strip.clut=0x12;
    begin("textured strip");FieldFx_DrawTexturedStrip(&strip);end();
}
