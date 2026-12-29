/* Made-up models and animations, written byte by byte as the disc stores them,
 * converted, then set up, posed and drawn by the game's own code. */
#include "common.h"
#include <stdlib.h>
#include <string.h>
#include "pe1/archive_order.h"
#include "pe1/byte_order.h"
#include "pe1/field_model_draw.h"
#include "pe1/field_textured_model.h"
#include "pe1/game_state.h"
#include "pe1/geom_state.h"
#include "pe1/gte.h"
#include "pe1/pe_image.h"
#include "pe1/render_animation_frame.h"
#include "pe1/render_buffers.h"
#include "pe1/render_lighting.h"
#include "pe1/render_object.h"
#include "pe1/render_prim.h"
#include "pe1/render_setup.h"
#include "pe1/scene_assets.h"
#include "fx_common.h"
#include "fx_common_model.h"
#include "check.h"

void *Asset_FindTable08ByU32Key(void *base, int key);
void Render_DrawWithAnim(RenderObjectEntity *object, void *animation, s16 frame, union RenderLightingMatrix *light);
int FxCommon_LoadEffectSectors(void);
extern int g_DrawPacketOffset;
extern FxCommonBuffer *g_FxCommonActiveBuffer;


enum { BYTES = 0x1000, MODEL = 0x200, BYTE_ANIMATION = 0x500, SHORT_ANIMATION = 0x600, EFFECT = 0x700,
       WIREFRAME = 0x900, SOUND = 0xA00 };
static _Alignas(16) u8 s_File[BYTES];
static size_t s_At;

static void B(u32 v) { s_File[s_At++] = (u8)v; }
static void H(u32 v) { B(v); B(v >> 8); }
static void W(u32 v) { H(v); H(v >> 16); }
static void At(size_t at) { s_At = at; }
static void V(int x, int y, int z, int w) { H(x); H(y); H(z); H(w); }

static void WriteArchive(void) {
    memset(s_File, 0, sizeof(s_File));
    At(4); W(8); At(8 + 4);
    W(0); W(4u << 22 | 0x80); W(2u << 22 | 0x40); W(3u << 22 | 0xC0);
    At(0x40); W(0x300); W(MODEL); W(0); W(0x300); W(0x01000000 | MODEL); W(0); /* one model twice */
    At(0x80);
    W(0x100); W(EFFECT); W(0xCB8704); W(0x100); W(WIREFRAME); W(0xCAAD0704);
    W(16); W(SOUND); W(0x5EAF6804); W(0x300); W(MODEL); W(0xC4B5BA04);
    At(0xC0);
    W(0x80); W(BYTE_ANIMATION); W(0); W(0x80); W(0x01000000 | SHORT_ANIMATION); W(0);
    W(0); W(0x02000000); W(0); /* an empty row */

    /* Three parts; the last is hidden. One face of each class. */
    At(MODEL); H(77); B(3); B(2); H(0); H(8); H(1); H(1); H(1); H(1);
    H(-55); H(1); H(0x1234); H(0x1000); H(5); H(9);
    H(0); H(4); B(1); B(0); H(0); W(0);
    H(4); H(4); B(1); B(0); H(0); W(-60);
    H(8); H(0); B(0); B(0); H(0); W(25);
    V(-50, -40, 10, 1); V(50, -40, 20, 7); V(-50, 40, 30, 100); V(50, 40, 40, 239);
    V(-30, -20, -5, 11); V(35, -25, -10, 12); V(-35, 30, -15, 13); V(45, 35, -20, 14);
    for (u32 i = 0; i < 8; ++i) W(i == 5 ? 0x01904020 : 0x00102030 + i);
    static const u8 faces[4][5] = {{0x0B, 1, 0, 3, 2}, {0x0F, 1, 0, 2, 0}, {0x15, 5, 4, 7, 6}, {0x19, 5, 4, 6, 0}}; /* models are mirrored */
    for (int i = 0; i < 4; ++i) { B(0); B(0); B(0); B(faces[i][0]); for (int j = 1; j < 5; ++j) H(faces[i][j]); }
    V(3, -4, 5, 0x222); V(0, 0, 0, 0); /* reach, then a pair of bounds for each part, then the shadow's centre */
    V(1, 2, 3, 150); V(4, 5, 6, 350); V(7, -8, 9, 160); V(10, 11, 12, 360); V(0, 0, 0, 0); V(0, 0, 0, 0);
    V(12, -90, 13, 0x340);
    B(0); B(-1); B(1); B(-2); B(2); B(0); B(0); B(0);
    B(0x11); B(0x21); H(0x7003); B(0x12); B(0x22); H(9); B(0x13); B(0x23); H(0); B(0x14); B(0x24); H(0);
    B(0x31); B(0x81); H(0x7005); B(0x32); B(0x82); H(11); B(0x33); B(0x83); H(0);

    /* Five frames. The short one has its marker on some channels only. */
    At(BYTE_ANIMATION); B(1); B(1); B(5); B(0); H(70); H(-71); H(72); H(73);
    H(1); H(-300); H(0); for (int i = 0; i < 5; ++i) H(-10 * i); H(1); H(500);
    B(1); B(3); H(0); B(0); for (int i = 0; i < 7; ++i) B(0x10 + i);
    for (int i = 0; i < 4; ++i) { B(1); B(0xF8 + i); H(0); }
    At(SHORT_ANIMATION); B(2); B(1); B(5); B(0); H(80); H(81); H(-82); H(83);
    H(0); for (int i = 0; i < 5; ++i) H(100 + i); H(0x100); H(-20); H(1); H(600);
    H(0); for (int i = 0; i < 5; ++i) H(0x40 * i); H(1); H(-0x55); H(1); H(0x66);
    for (int i = 0; i < 3; ++i) { H(1); H(0x101 * i); }

    /* Two triangles and two quads. */
    enum { VERTICES = 16 + 2 * 12 + 2 * 16, COLORS = VERTICES + 4 * 8 };
    At(EFFECT); H(1); H(1); H(1); H(1); H(COLORS); H(3); H(0); H(0);
    for (int i = 0; i < 2; ++i) { for (int j = 0; j < 3; ++j) H(VERTICES + 8 * j); for (int j = 0; j < 3; ++j) { B(0x10 * i + j); B(0x80 + j); } }
    for (int i = 0; i < 2; ++i) { for (int j = 0; j < 4; ++j) H(VERTICES + 8 * j); for (int j = 0; j < 4; ++j) { B(0x20 * i + j); B(0x90 + j); } }
    V(-40, -30, 5, COLORS); V(40, -30, 6, COLORS + 4); V(-40, 30, 7, COLORS + 8); V(40, 30, 8, COLORS);
    W(0x00302010); W(0x00605040); W(0x00908070);

    /* A pyramid of four vertices; its materials follow the faces. */
    At(WIREFRAME); B(1); B(4); W(0); H((28 + 4 * 8 + 4 * 4) / 4); B(0); B(0); B(4); B(0);
    for (int i = 0; i < 16; ++i) B(0);
    static const s16 corners[4][3] = {{-9000, 0, -9000}, {9000, 0, -9000}, {0, 0, 9000}, {0, -9000, 0}};
    for (int i = 0; i < 4; ++i) { H(corners[i][0]); H(corners[i][1]); H(corners[i][2]); B(i & 1); B(0); }
    B(0); B(1); B(2); B(0); B(0); B(3); B(1); B(0); B(1); B(3); B(2); B(0); B(2); B(3); B(0); B(0);
    W(0); W(0x21000000);
    At(SOUND); W(0x4F414B41); W(1); W(2); W(3);
}

static _Alignas(16) u8 s_Packets[0x4000];
static RenderNativeTag s_Ordering[4096];
static GteMatrix s_View = {{{4000, 300, -200}, {-250, 4050, 150}, {220, -120, 4060}}, {12, -30, 900}};

static void Begin(void) {
    memset(s_Packets, 0, sizeof(s_Packets));
    for (int i = 0; i < 4096; ++i) {
        s_Ordering[i].address = i ? (uintptr_t)&s_Ordering[i - 1] : 0xFFFFFF;
        s_Ordering[i].length = 0;
    }
    g_ActiveDrawSlot = 0; g_DrawPacketOffset = 0;
    D_800B0E38.ordering[0] = (void *)s_Ordering;
    g_RenderAnimBufferBase[0] = (void *)s_Packets;
    D_800BCFA4.value = (void *)&s_View;
    g_GeomScroll.words.viewMatrix = (void *)&s_View;
    gte_SetGeomOffset(160, 112); gte_ctc2_26(400);
    Psyz_GteCtrlWrite(29, 341); Psyz_GteCtrlWrite(30, 256); /* depth averages, as InitGeom sets them */
    gte_ldrotmatrix(&s_View); gte_ldtransmatrix(&s_View);
}

/* Draws, then checks how many words there were and an FNV-1a sum of them. The
 * sums are those of the PC code, which reads the bytes as they are. */
static void End(int line, int count, unsigned expected) {
    unsigned sum = 2166136261u;
    Log_Submit(&s_Ordering[4095]);
    for (int i = 0; i < g_LogCount; ++i) sum = (sum ^ g_Log[i]) * 16777619u;
    ++g_Checks;
    if (g_LogCount != count || sum != expected) {
        ++g_Failures;
        printf("%s:%d: drew %d words, sum %08X; expected %d, %08X\n", __FILE__, line, g_LogCount, sum, count, expected);
    }
}
#define END(count, sum) End(__LINE__, count, sum)

static void Actor(void) {
    static RenderObjectEntity object;
    static _Alignas(16) u8 allocation[0x1000];
    s8 *textures;
    RenderObjectHeader *model = (RenderObjectHeader *)(s_File + MODEL);
    memset(&object, 0, sizeof(object));
    CHECK(model->prim_block_count, 77); CHECK(model->part_count, 3); CHECK(model->vertex_count, 8);
    CHECK(model->scale, 0x1000); CHECK(model->matrix_command_bytes, 5);
    Render_SetupEntityPrims(&object, model, allocation, 960, 256, 0, 480, 1, &textures, 1);
    CHECK((u8 *)textures - (u8 *)model, 28 + 3 * 12 + 8 * 12 + 4 * 12 + 9 * 8 + 8);
    CHECK(object.parts[1].vertex_start, 4); CHECK(object.parts[1].translation_z, -60); CHECK(object.parts[2].visible, 0);
    CHECK(object.vertices[7].x, 45); CHECK(object.vertices[3].pad, 239);
    CHECK(((RenderColor *)object.vertex_colours)[5].code, 1); CHECK(((RenderColor *)object.vertex_colours)[5].r, 0x20);
    CHECK(object.primitive_descriptors[2].kind, 0x15); CHECK(object.primitive_descriptors[2].lookup_indices[3], 6);
    CHECK(object.hit_cylinder.radius, 0x222); CHECK(object.hit_cylinder.bounds_value1, 0x340);
    CHECK(object.projection_origin->y, -90); CHECK(object.matrix_commands[1], -1);
    CHECK(object.animation_entries[1].radius, 160); CHECK(object.animation_entries[1].bounds_value1, 360);
    CHECK(object.animation_entries[1].animation_id, 1); CHECK(model->visible_part_count, 7);
    RenderPacket34 *quad = (RenderPacket34 *)allocation;
    RenderPacket28 *triangle = (RenderPacket28 *)(quad + 2);
    CHECK(quad->u0, 0x11); CHECK(quad->v3, 0x24); CHECK(quad->values0.bytes.command, 0x3E);
    CHECK((u16)quad->clut, (u16)(0x7003 + 480 * 64 - 0x7080)); CHECK(quad[1].page_bits, quad->page_bits);
    CHECK(quad->page_bits, 9 + ((((960 >> 6) - 8) * 2 + 2 + 30) >> 1));
    CHECK(triangle->u2, 0x33); CHECK(triangle->v0, 0x81); CHECK((u16)triangle->clut, (u16)(0x7005 + 480 * 64 - 0x7080));

    RenderAnimationDataHeader *bytes = (void *)(s_File + BYTE_ANIMATION), *shorts = (void *)(s_File + SHORT_ANIMATION);
    CHECK(bytes->frame_count, 5);
    Anim_BuildRotationMatrices(&object, bytes, 3);
    CHECK(object.matrices[0].translation[0], -300); CHECK(object.matrices[0].translation[1], -30);
    CHECK(object.matrices[0].translation[2], 500); CHECK(object.hit_body.radius, 73); CHECK(object.hit_body.value1, -71);
    RenderMatrix expected; GteShortVector angle = {0x30, 0x130, 0xF80, 0};
    RotMatrixYXZ(&angle, (GteMatrix *)&expected);
    CHECK(memcmp(object.matrices[0].rotation, expected.rotation, 18), 0);
    Anim_BuildRotationMatrices(&object, shorts, 4);
    CHECK(object.matrices[0].translation[0], 104); CHECK(object.matrices[0].translation[1], -20);
    CHECK(object.matrices[0].translation[2], 600); CHECK(object.hit_body.value2, -82);
    angle = (GteShortVector){0, 0x101, 0x202, 0};
    RotMatrixYXZ(&angle, (GteMatrix *)&expected);
    CHECK(memcmp(object.matrices[1].rotation, expected.rotation, 18), 0);
    angle = (GteShortVector){0x100, -0x55, 0x66, 0};
    RotMatrixYXZ(&angle, (GteMatrix *)&expected);
    CHECK(memcmp(object.matrices[0].rotation, expected.rotation, 18), 0);

    object.shade = 0x60; object.lightPositiveY = 0x20; object.lightNegativeY = 0x10;
    g_RoomLightTint.r = 200; g_RoomLightTint.g = 150; g_RoomLightTint.b = 100;
    Render_InitRoomPrimState(&object);
    g_RenderFadeColour = 0x00808080;
    for (int i = 0; i < 2; ++i) {
        Begin();
        memset(&object.model_matrix, 0, sizeof(object.model_matrix));
        for (int j = 0; j < 3; ++j) object.model_matrix.rotation[j][j] = 4096;
        Render_DrawWithAnim(&object, i ? shorts : bytes, 2, (union RenderLightingMatrix *)&g_RenderLightingState);
        Render_TransformMorphVertices(&object, (u32 *)&s_View);
        Render_TransformSkinnedVertices(&object, (u32 *)&s_View);
        Render_DrawTexturedQuads(&object);
        CHECK(object.animation_entries[0].value2, i ? 603 : 502);
        if (i) END(35, 0x0510531E); else END(35, 0x195B6DA1); /* 12 + 9 + 8 + 6 */
    }
}

static void Effects(void) {
    FieldTexturedModel *model = Asset_FindTable08ByU32Key(s_File, 0xCB8704);
    CHECK((u8 *)model - s_File, EFFECT);
    GteMatrix place = {{{4096, 0, 0}, {0, 4096, 0}, {0, 0, 4096}}, {5, 6, 7}};
    FieldFx_ModelSetTexture(0x1F, 0x7A3C); FieldFx_ModelSetSemiTrans(1);
    Begin(); FieldFx_ModelDraw(model, &place); END(37, 0xD61698BF);
    FieldFx_ModelScrollUv(model, 0xF0, 0x7F);
    CHECK(model->header.uOffset, 0xF0); CHECK(model->header.tris[0].uv[1], 0x00F1); CHECK(model->header.tris[1].uv[2], 0x0102);
    FieldFx_ModelSaveColors((char *)model); FieldFx_ModelSetColors((char *)model, 1, 2, 3);
    FieldFx_ModelShiftColors((char *)model, 10, -10, 300); FieldFx_ModelScaleColors((char *)model, 0x100);
    CHECK(*(u32 *)(model->bytes + model->header.colorOffset + 4), 0x00FF0016);
    Begin(); FieldFx_ModelDraw(model, &place); END(37, 0xAE1C7CC9);
    FieldFx_ModelRestoreColors((char *)model);
    CHECK(*(u32 *)(model->bytes + model->header.colorOffset + 8), 0x00908070);

    s32 position[4] = {0, 0, 0, 0}; /* the dome: code bytes, vertices and materials */
    Begin();
    CHECK(Render_DrawWireframeModel(Asset_FindTable08ByU32Key(s_File, 0xCAAD0704), position, 0x01000000, 0x200,
                                    s_Ordering, s_Packets, sizeof(s_Packets)) > 0, 1);
    END(68, 0xCA47D23A);
    static const u8 sound[] = {'A', 'K', 'A', 'O', 1};
    CHECK(memcmp(s_File + SOUND, sound, sizeof(sound)), 0); /* not touched */
}

/* The city map's two files, as FxCommon_LoadEffectSectors reads them. */
enum { SECTOR = 2048 };
static u32 s_ModelLba;
int CdRom_PollReady(void) { return 0; }
int Pictures_Read(u32 lba, void *destination);
int CdRom_ReadSectorsFromLba(u32 lba, void *destination, u32 sectors) {
    static const u8 kinds[2][8] = {{1, 1, 3, 4, 4, 4, 6, 7}, {1, 1, 3, 4, 10, 10, 9, 11}};
    static const u8 colors[8] = {1, 1, 3, 4, 1, 1, 3, 4};
    static const u8 commands[8] = {0x20, 0x28, 0x30, 0x38, 0x24, 0x2C, 0x34, 0x3C};
    static const s16 corners[4][2] = {{-50, -40}, {50, -40}, {-50, 40}, {50, 40}};
    if (Pictures_Read(lba, destination)) return 0;
    memset(s_File, 0, sizeof(s_File));
    if (lba == s_ModelLba) {
        size_t at = 16;
        for (int ground = 0; ground < 2; ++ground) {
            size_t start = ground ? at : at + 4, face = start + (ground ? 48 : 52);
            At(ground ? 4 : 0); W(ground ? start : at); /* the list has one model */
            if (!ground) { At(at); W(4); }
            At(start); for (int i = 0; i < 8; ++i) H(1);
            if (!ground) { At(start + 48); W(-150); }
            for (int i = 0; i < 8; ++i) {
                int vertices = 3 + (i & 1);
                At(start + 16 + 4 * i); W(face - start);
                At(face);
                for (int j = 0; j < kinds[ground][i]; ++j)
                    W(j < colors[i] ? (u32)commands[i] << 24 | 0x102030 + j
                                    : (j == colors[i] ? 0x7A3Cu : 0x1Fu) << 16 | 0x4030 + 0x1010 * j);
                for (int j = 0; j < vertices; ++j) V(corners[j][0], corners[j][1], 20 * i + j, 0);
                face += kinds[ground][i] * 4 + vertices * 8;
            }
            at = face;
        }
    } else {
        At(0); W(16); W(16); W(0x40); W(0x100); At(0x40); W(8); W(8 + 5 * 8);
        V(0, 0, 0, 4); V(100, -200, 300, 0); V(400, 500, -600, 0); V(700, 0, 0, 0); V(0, 0, 0, 0);
        V(1, 2, 3, 0); /* fewer than three points: refused by the reader */
        At(0x100); W(0x4F414B41);
    }
    CHECK(sectors, 1);
    memcpy(destination, s_File, SECTOR);
    return 0;
}

static void City(void) {
    PeImageExtent extent;
    g_FxCommonNight = 0;
    PeImage_FindAsset(PE_ASSET_FX_DAY_MODELS, &extent); s_ModelLba = extent.lba;
    CHECK(FxCommon_LoadEffectSectors(), 0);
    CHECK(g_FxCommonModelTable->offsets[0], 16); CHECK(g_FxCommonTimTable->offsets[3], 0x100);
    CHECK(memcmp(&g_FxCommonTimTable->bytes[0x100], "AKAO", 4), 0);
    FxCommonVec3 point; GteShortVector turn;
    void *paths = Draw_GetTimTableEntry(g_FxCommonTimTable, 2);
    CHECK(FxCommon_SamplePath(0x80, 0, paths, &point, &turn), 4);
    CHECK(point.x, 250); CHECK(point.y, 150); CHECK(point.z, -150);
    CHECK(FxCommon_SamplePath(0, 1, paths, &point, &turn), -1);

    FxCommonPolyModel *bank = (void *)Draw_GetTimTableEntry(g_FxCommonModelTable, 0);
    CHECK(FxCommon_GetOffsetTableValue((void *)bank, 0), -150);
    FxCommonBuffer buffer = {s_Packets, s_Ordering, s_Packets + sizeof(s_Packets), 0};
    g_FxCommonActiveBuffer = &buffer;
    g_FxCommonDepthBias = 0; g_FxCommonDepthBase = 0;
    Begin(); FxCommon_DrawModel(NULL, bank, 0); CHECK(buffer.error, 0); END(60, 0xA81A55B0);
    buffer.data = s_Packets;
    Begin(); FxCommon_DrawPolyResource(NULL, (void *)Draw_GetTimTableEntry(g_FxCommonModelTable, 1));
    CHECK(buffer.error, 0); END(108, 0xBAE19FAE);
}

/* Files that point outside themselves are refused, not followed. */
static void Damaged(void) {
#if PE1_BIG_ENDIAN
    static const struct { size_t at; u32 value; } damage[] = {
        {0x44, BYTES - 0x10}, {0x44, MODEL + 2}, {MODEL + 4, 0xFFFF0000}, {MODEL + 8, 0xFFFF0001}, {MODEL + 12, 0x0001FFFF},
        {0xC4, BYTES - 8}, {0xD0, BYTES - 0x10}, {0xC4, BYTE_ANIMATION + 1}, {0x84, BYTES}, {0x84, 0x81},
        {EFFECT, 0xFFFF0001}, {EFFECT + 8, 0x0003FFFC}, {EFFECT + 8, 0xFFFF0068}, {EFFECT + 8, 0x00030010}, {EFFECT + 8, 0x0003006A},
        {0x90, BYTES - 0x10}, {0x90, BYTES - 0x20}, {0x90, 0x40},
    };
    for (size_t i = 0; i < sizeof(damage) / sizeof(*damage); ++i) {
        u8 *copy = malloc(BYTES); /* exact, for a memory checker */
        WriteArchive();
        if (damage[i].at == 0x90) { At(BYTES - 0x20); B(1); B(4); }
        At(damage[i].at); W(damage[i].value);
        memcpy(copy, s_File, BYTES);
        CHECK(SceneArchive_ToNative(copy, BYTES) ? i : 0xBAD, 0xBAD);
        free(copy);
    }
    static const struct { u8 models; u16 at; u32 value; } city[] = {
        {1, 0, SECTOR}, {1, 16, 0x7FFFFFFC}, {1, 20, 0x0001FFFF}, {1, 36, 0xFFFFFFF0}, {1, 4, 2},
        {0, 8, SECTOR - 2}, {0, 0x40, 0x4000}, {0, 0x4E, 0x7FFF}, {0, 0x44, 0xFFFFFF00},
    };
    for (size_t i = 0; i < sizeof(city) / sizeof(*city); ++i) {
        u8 *copy = malloc(SECTOR);
        CdRom_ReadSectorsFromLba(city[i].models ? s_ModelLba : s_ModelLba + 1, copy, 1);
        At(city[i].at); W(city[i].value);
        memcpy(copy, s_File, SECTOR);
        CHECK((city[i].models ? CityModels_ToNative : CityPaths_ToNative)(copy, SECTOR) ? i : 0xBAD, 0xBAD);
        free(copy);
    }
#endif
}

void Test_Models(void) {
    GeomScrollRecord saved = g_GeomScroll;
    WriteArchive();
    CHECK(SceneArchive_ToNative(s_File, sizeof(s_File)), 1);
    Actor(); Effects(); City(); Damaged();
    g_GeomScroll = saved;
}
