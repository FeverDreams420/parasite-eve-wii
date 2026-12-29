/* A small made-up room, written byte by byte as the disc stores it, converted and
 * then read by the game's own code. */
#include "common.h"
#include <stdlib.h>
#include <string.h>
#include "pe1/archive_order.h"
#include "pe1/battle.h"
#include "pe1/cdrom.h"
#include "pe1/collision_database.h"
#include "pe1/field_collision.h"
#include "pe1/floor_polygon.h"
#include "pe1/game_state.h"
#include "pe1/geom_state.h"
#include "pe1/psyq_gpu.h"
#include "pe1/render_buffers.h"
#include "pe1/render_packets.h"
#include "pe1/render_prim.h"
#include "pe1/scene_room.h"
#include "check.h"

void *Asset_FindTable08ByU32Key(void *base, int key);
int Asset_SearchByKeyType(int type);
int Draw_LoadTimAsset(TimUploadRecord *asset, void *base);
int Render_LoadGeomState(int index);
int Render_ScrollEntries(void);
int Render_DrawSpriteEntry(GeomEntry *entry);
extern RECT g_ImageRect;
extern void *g_ImagePixels;

int Psyz_GpuLoadSpriteAtlas(uint64_t key, const char *filename) { return 0; }
void Psyz_GpuRegisterInterpolationBackgroundPair(const void *first, const void *second) {}
void Psyz_GpuEnsureInterpolationBackgroundPair(const void *first, const void *second) {}
int Psyz_VideoGetWidescreen(void) { return 0; }

enum { ROOM_BYTES = 0x1000, TABLES = 0x100, TASKS = 0x400, FLOOR = 0x600, GEOMETRY = 0x800,
       PICTURE = 0xC00, TEXT = 0xC40 };
static _Alignas(8) u8 s_Room[ROOM_BYTES];
static size_t s_At;

static void B(u32 v) { s_Room[s_At++] = (u8)v; }
static void H(u32 v) { B(v); B(v >> 8); }
static void W(u32 v) { H(v); H(v >> 16); }
static void At(size_t at) { s_At = at; }

static size_t s_Table;
/* Starts directory table `index` (0 is scripts); its records are written next. */
static void Table(int index, int count, int bytes) {
    At(8 + 4 + 4 * index); W((u32)count << 22 | (u32)s_Table);
    At(s_Table); s_Table += (size_t)count * bytes;
}

static void WriteRoom(int sloped) {
    memset(s_Room, 0, sizeof(s_Room));
    At(0); W(0); W(8); B(0); B(11); B(0); B(3); /* entity bank, room type */
    s_Table = TABLES;
    Table(0, 1, 12); W(0); W(0x05000010); W(0x80191234);
    Table(1, 2, 12); W(12); W(PICTURE); W(0x73DECD80); W(0x02000040); W(TEXT); W(0x00118703);
    Table(2, 1, 12); W(0); /* model_test.c has models */ W(0x07000123); W(0x00A1B2C3);
    Table(3, 1, 12); W(0); W(0x15000321); W(0x02000000);
    Table(4, 1, 12); W(0x68); W(TASKS); W(0);
    Table(5, 1, 12); W(0x180); W(FLOOR); W(0);
    Table(6, 1, 12); W(0x300); W(GEOMETRY); W(0);
    Table(7, 2, 8); W(5); W(TEXT); W(5); W(0x01000000 | TEXT);
    Table(8, 1, 8); W(0x10000800); H(0x0123); H(2);
    Table(9, 1, 20); W(0); W(0x20000200); W(64 | 320 << 10 | 256u << 21); W(0x01000080); W(16 | 5 << 10 | 480u << 21);
    Table(10, 1, 12); W(0x20000010); W(0x04000456); B(9); B(0); H(0x1235);
    Table(11, 1, 12); W(0x10000900); W(0x789); H(0x0102); H(0x4567);

    /* The spawn list is bytes, between the offsets and the first script. */
    At(TASKS); W(0x10); W(2); W(0x18); W(0x28);
    B(2); B(1); B(4); B(3); B(5); At(TASKS + 0x18);
    W(1 << 13 | 0); W(0); W(0xFFFFFFFE); W(1); /* a jump, then the next script */
    W(2 << 13 | 227); W(0); W(16); W(4);        /* sets this polygon: word 0x20 */
    At(TASKS + 0x48);
    W(0x000A8000); W(0xFFF60000); W(0x00140000); W(0xFFF60000);
    W(0x00140000); W(0x000A0000); W(0x000A8000); W(0x000A0000);

    /* Two triangles over the square (0,0)-(100,100); the second has its own height. */
    static const u8 corners[4][2] = {{0, 0}, {100, 0}, {100, 100}, {0, 100}};
    static const u8 order[2][3] = {{0, 1, 2}, {0, 2, 3}};
    size_t regions = 0x40, vertices = 0x60, triangles = 0x80, planes = 0xC0, ramps = 0xE0;
    At(FLOOR); H(0); H(sloped ? 1 : 2); H(2); H(sloped ? 1 : 0); H(40); H(0); W(0); W(0); W(0);
    W(vertices); W(triangles); W(sloped ? planes : 0); W(ramps); W(regions); if (!sloped) W(regions + 8);
    At(FLOOR + regions);
    if (sloped) { H(0); H(0); H(2); H(0); H(1); }
    else { H((u32)-300); H(1); H(0); H(0); H(520); H(1); H(1); }
    At(FLOOR + vertices);
    for (int i = 0; i < 4; ++i) { H(corners[i][0]); if (sloped) H(7); H(corners[i][1]); }
    At(FLOOR + triangles);
    for (int i = 0; i < 2; ++i) {
        B(i ? 0x80 : 1); B(sloped ? 0 : i);
        if (sloped) { H(0); W(0x00500000 + i); }
        for (int j = 0; j < 3; ++j) H(order[i][j]);
        for (int j = 0; j < 3; ++j) H(j + 3 * i);
        for (int j = 0; j < 3; ++j) H(0xFFFF);
        H(0);
    }
    if (sloped) { At(FLOOR + planes); W(0x8000); W(0x10000); W((u32)-0x4000); }
    At(FLOOR + ramps); W(0x00648000); W(0x1000); W((u32)-0x1000);

    /* One control, two views, and two layers sharing three tiles. */
    At(GEOMETRY); W(0x300); H(1); H(2); H(0); H(2); W(0); W(0x40); W(0x60); W(0); W(0xE0); W(0);
    H(5); H(0x100); H(1); H(2); H(3); H(4); H((u32)-10); H(11); H((u32)-12); H(13); H(20); H((u32)-21);
    At(GEOMETRY + 0x40); W(0x203); W(0x00000180); H((u32)-2); H(0x55); W(0x10);
    B(1); B((u32)-3); B(0); B(4);
    for (int i = 0; i < 2; ++i) {
        size_t layer = 0x60 + 0x38 * i;
        At(GEOMETRY + layer); W(i ? 0x00012304 : 0x00045602); H(640); H(448); H(9); H(8); H(30 + i); H((u32)-4);
        H((u32)-100); H(101); H((u32)-102); H(103); H(0); H(0); H(0x180); H((u32)-0x80); H(0x40); H(0);
        B(i); B(0); H(3); W(0x180 - layer); W(0x1A0 - layer); W(0); W(0);
    }
    for (int i = 0; i < 2; ++i) {
        At(GEOMETRY + 0xE0 + 0x34 * i); H(500 + i);
        for (int j = 0; j < 9; ++j) H((u32)(j * 100 - 400));
        W(1000 + i); W((u32)-2000); W(3000); W(0); W(0); H(640); H(480); H((u32)-5); H(6); H((u32)-7); H(8);
    }
    At(GEOMETRY + 0x180); for (u32 i = 0; i < 3; ++i) W((16 * i + 1) << 22 | (32 + i) << 12 | (0x10 + i));
    At(GEOMETRY + 0x1A0);
    for (u32 i = 0; i < 3; ++i) { W(0xA0u << 24 | 1u << 22 | (0x140u >> 6) << 16 | 10u << 9 | 490 + i); W((i == 1) << 28 | (0x30 + i)); }

    At(PICTURE); W(0x47000001); W(0x1000000C); W(32 | 832 << 10 | 256u << 21);
    At(TEXT); for (int i = 0; i < 12; ++i) B(0xF0 + i);
}

static u8 *Payload(u32 table) { return (u8 *)s_Room + (((SceneRoomRecord *)(s_Room + (table & 0x3FFFFF)))->source.offsetAndSlot & 0xFFFFFF); }

static void Tables(SceneRoomDirectory *directory) {
#define FIRST(type, table) ((type *)(s_Room + (directory->table & 0x3FFFFF)))
    CHECK(directory->entityBank, 11); CHECK(directory->roomType, 3);
    CHECK(directory->reserved08 >> 22, 2);
    SceneRoomRecord *script = FIRST(SceneRoomRecord, scripts);
    CHECK(script->source.bytes.slot, 5); CHECK(script->u.handlerAddress, 0x80191234);
    SceneBankAssetRecord *root = FIRST(SceneBankAssetRecord, bankRoots);
    CHECK(root->source.bytes.id, 7); CHECK(root->source.offsetAndId & 0xFFFFFF, 0x123); CHECK(root->trailing, 0xA1B2C3);
    SceneRoomRecord *row = FIRST(SceneRoomRecord, bankRows);
    CHECK(row->u.row.group, 2); CHECK(row->source.bytes.slot, 0x15);
    SceneRoomShortRecord *text = FIRST(SceneRoomShortRecord, taskSlots) + 1;
    CHECK(text->source.bytes.slot, 1); CHECK(s_Room[text->source.offsetAndSlot & 0xFFFFFF], 0xF0);
    SceneRoomStreamRecord *stream = FIRST(SceneRoomStreamRecord, streams);
    CHECK(stream->flags, 0x10); CHECK(stream->bank.value, 0x123); CHECK(stream->bank.low, 0x23); CHECK(stream->channel, 2);
    CdRange *range = FIRST(CdRange, streams);
    CHECK(range->flags, 0x10); CHECK(range->first, 0x123); CHECK(range->last, 2);
    SceneRoomRecord *sample = FIRST(SceneRoomRecord, samples);
    CHECK(sample->flags, 0x20); CHECK(sample->source.bytes.slot, 4); CHECK(sample->u.track.bank, 9); CHECK(sample->u.track.key, 0x1235);
    CHECK(FIRST(SceneCdStreamRecord, samples)->cdIndex, 9);
    SceneTrackRecord *track = FIRST(SceneTrackRecord, tracks);
    CHECK(track->bank, 0x102); CHECK(track->key, 0x4567); CHECK(track->size, 0x10000900);

    CHECK((u8 *)Asset_FindTable08ByU32Key(s_Room, 0x118703) - s_Room, TEXT);
    CHECK(Asset_FindTable08ByU32Key(s_Room, 0x118704) == NULL, 1);
    g_GameState.loaded_scene_assets = (SceneAssetView *)s_Room;
    CHECK(Asset_SearchByKeyType(0x47), 0); CHECK(Asset_SearchByKeyType(0x46), -1);

    TimUploadRecord *tim = FIRST(TimUploadRecord, tims);
    CHECK(tim->image_source.bytes.height, 32);
    Draw_LoadTimAsset(tim, s_Room); /* the picture, then its palette */
    CHECK(g_ImageRect.x, 5); CHECK(g_ImageRect.y, 480); CHECK(g_ImageRect.w, 16); CHECK(g_ImageRect.h, 1);
    CHECK((u8 *)g_ImagePixels - s_Room, 0x280);
    tim->secondary_source.offsetAndHeight = 0;
    Draw_LoadTimAsset(tim, s_Room);
    CHECK(g_ImageRect.x, 320); CHECK(g_ImageRect.y, 256); CHECK(g_ImageRect.w, 64); CHECK(g_ImageRect.h, 32);
    CHECK((u8 *)g_ImagePixels - s_Room, 0x200);
}

static void Tasks(SceneRoomDirectory *directory) {
    RelocBlock *tasks = Script_RelocBlock(Payload(directory->taskBlock), 0x68);
    CHECK(tasks != NULL, 1); if (!tasks) return;
    static const u8 spawn[] = {2, 1, 4, 3, 5};
    CHECK(tasks->count, 2); CHECK(memcmp(tasks->u0.base, spawn, sizeof(spawn)), 0);
    const u32 *script = (const u32 *)tasks->offsets[1];
    CHECK(((const u32 *)tasks->offsets[0])[2], 0xFFFFFFFE);
    CHECK(script[0] & 0x1FFF, 227); CHECK(script[0] >> 13 & 15, 2);
    const PolygonVertex *polygon = (const PolygonVertex *)(tasks->offsets[1] + script[2] * 2);
    CHECK(polygon[0].x, 10); CHECK(polygon[0].xFraction, 0x8000); CHECK(polygon[0].z, -10);
    CHECK(Geo_PointInPoly(15 << 16, 0, polygon, 4), 1); CHECK(Geo_PointInPoly(25 << 16, 0, polygon, 4), 0);
    CHECK(Geo_PointInPoly(15 << 16, 12 << 16, polygon, 4), 0);
}

static int FloorAt(int x, int z, u8 **face) {
    BattleEntity actor;
    memset(&actor, 0, sizeof(actor));
    actor.posX.fixed = x << 16; actor.posZ.fixed = z << 16;
    Entity_FindFloor(&actor);
    *face = (u8 *)actor.collisionFace;
    return actor.posY.fixed;
}

static void Floor(SceneRoomDirectory *directory, int sloped) {
    u8 *face, *data = Payload(directory->taskData);
    g_RoomCollisionData[0] = data;
    Entity_RelocateSceneData();
    CHECK(g_CollisionDb->triangleCount, 2); CHECK(g_CollisionDb->visitedWordCount, 2);
    CHECK(g_SceneDataTable2->length.parts.integer, 100); CHECK(g_SceneDataTable2->directionZ, -0x1000);
    if (sloped) {
        /* y = (distance - a x - c z) / b, on the plane x / 2 + y - z / 4 = 80 */
        CHECK(FloorAt(60, 20, &face), 0x00370000); CHECK(face - data, 0x80);
        CHECK(FloorAt(20, 60, &face), 0x00550001); CHECK(face - data, 0x80 + 28);
        CHECK(((CollisionTriangleXYZ *)face)->layout.links.edgeIds[2], 5);
    } else {
        CHECK(FloorAt(60, 20, &face), -300 * 65536); CHECK(face - data, 0x80);
        CHECK(FloorAt(20, 60, &face), 520 << 16); CHECK(face - data, 0x80 + 22);
        CHECK(((CollisionTriangleXZ *)face)->kind, 0x80); CHECK(((CollisionTriangleXZ *)face)->layout.links.edgeIds[2], 5);
    }
    CHECK(FloorAt(120, 20, &face), 0); CHECK(face == NULL, 1);
    g_RoomCollisionData[0] = NULL;
    Entity_RelocateSceneData();
}

static void Geometry(SceneRoomDirectory *directory) {
    static struct { _Alignas(8) u8 bytes[0x300]; GeomEntry layers[2]; } native;
    static s32 distance; static GteMatrix view;
    static RenderTilePacket packets[2 * 3 + 6];
    void *end;

    /* As Scene_LoadRoom does it: the layers move to native records. */
    memcpy(native.bytes, Payload(directory->taskAux), sizeof(native.bytes));
    GeomState *state = (GeomState *)native.bytes;
    CHECK(*(u32 *)state, 0x300); CHECK(state->entry_count, 1); CHECK(state->entry_count06, 2);
    for (int i = 0; i < 2; ++i) {
        size_t at = 0x60 + 0x38 * i;
        ptrdiff_t moved = native.bytes + at - (u8 *)&native.layers[i];
        memcpy(&native.layers[i], native.bytes + at, 0x30);
        native.layers[i].u28.pos_ptr += moved; native.layers[i].u2C.uv_ptr += moved;
    }
    state->entry_offset = (s32)((u8 *)native.layers - native.bytes);
    CHECK(state->field26, 0x100); CHECK(state->clip_min_x, -10); CHECK(state->out_disp_y, -21);
    GeomCtrlEntry *control = (GeomCtrlEntry *)(native.bytes + state->ctrl_offset);
    CHECK(control->head.b.flags, 3); CHECK(control->head.packed >> 8, 2); CHECK(control->position.bits.group, 0x80);
    CHECK(control->position.bits.value, 1); CHECK(control->step, -2); CHECK(control->elapsed, 0x55);
    CHECK(((GeomAnimationSlot *)((u8 *)control + control->slot_offset))->duration, -3);

    GeomState *previous = g_GeomState;
    GeomScrollRecord saved = g_GeomScroll;
    g_GeomState = state;
    g_GeomScroll.state.position.projectionDistance = &distance;
    g_GeomScroll.words.viewMatrix = &view;
    Render_LoadGeomState(1);
    CHECK(distance, 501); CHECK(view.m[0][0], -400); CHECK(view.m[1][2], 100); CHECK(view.m[2][2], 400);
    CHECK(view.t[0], 1001); CHECK(view.t[1], -2000); CHECK(view.t[2], 3000);
    CHECK(((CameraViewport *)(native.bytes + state->entry_offset_1C))[1].minY, -7);

    GeomEntry *layer = &native.layers[1];
    g_GeomScroll.state.position.otZ = 7;
    Render_LoadMeshEntry(layer, packets, &end);
    CHECK((u8 *)end - (u8 *)packets, 6 * (sizeof(RenderTilePacket) + sizeof(RenderTexturePagePacket)));
    CHECK(packets[2].x, 31 + 20 + 33); CHECK(packets[2].y, (u16)(-4 - 21 + 34));
    CHECK(packets[2].u, 0x32); CHECK(packets[2].v, 0xA0);
    CHECK(packets[1].code, 0x7E); CHECK(packets[2].code, 0x7C);
    CHECK(layer->bounds.minX, -100); CHECK(layer->bounds.maxY, 103); CHECK(layer->group, 1);

    /* Each tile is linked at the depth of the room, its layer and its own. */
    static RenderNativeTag ordering[4096];
    void *previous_ordering = D_800B0E38.ordering[0];
    D_800B0E38.ordering[0] = (void *)ordering;
    memset(ordering, 0, sizeof(ordering));
    Render_LoadMeshEntry(&native.layers[0], packets, &end);
    Render_DrawSpriteEntry(&native.layers[0]);
    RenderTexturePagePacket *pages = (RenderTexturePagePacket *)(packets + 6);
    for (int i = 0; i < 3; ++i) {
        CHECK(ordering[0x100 + 0x456 + 0x10 + i].address == (uintptr_t)&pages[i], 1);
        CHECK(pages[i].address == (uintptr_t)&packets[i], 1);
        CHECK(packets[i].x, 30 + 20 + 1 + 16 * i);
    }
    D_800B0E38.ordering[0] = previous_ordering;
    CHECK(pages[0].command, 0xE1000600 | (GetTPage(1, 1, 0x140, 0) & 0x9FF));
    CHECK(packets[1].clut, GetClut(0xA0, 491));

    g_GameStateFlags = 0;
    layer->field20 = 0x40; /* its position is 31.25 and it moves 1.5 */
    Render_ScrollEntries();
    CHECK(layer->scr_x, 32); CHECK(layer->field20, 0xC0); CHECK(native.layers[0].scr_x, 30);
    Render_ScrollEntries();
    CHECK(layer->scr_x, 34); CHECK(layer->field20, 0x40);
    g_GeomState = previous; g_GeomScroll = saved;
}

/* Rooms that point outside themselves are refused, not followed. */
static void Damaged(void) {
#if PE1_BIG_ENDIAN
    static const struct { size_t at; u32 value; } damage[] = {
        {4, ROOM_BYTES - 0x10}, {8 + 4, 0xFFC00000 | TABLES}, {8 + 4 + 16, 0}, {TASKS, 0x200}, {TASKS + 4, 0x7FFFFFFF},
        {TASKS + 8, 0x1A}, {FLOOR + 0x1C, 0x178}, {FLOOR + 0x18, 0xFFFFFFF0}, {FLOOR + 0x28, 0x17E}, {FLOOR + 2, 0xFFFFFFFF},
        {GEOMETRY + 0x14, 0x2F0}, {GEOMETRY + 4, 0xFFFFFFFF}, {GEOMETRY + 0x60 + 0x28, 0x80000000},
        {GEOMETRY + 0x60 + 0x2C, 0x122}, {GEOMETRY + 0x10, 0x2F4},
    };
    for (size_t i = 0; i < sizeof(damage) / sizeof(*damage); ++i) {
        u8 *copy = malloc(ROOM_BYTES); /* exact, for a memory checker */
        WriteRoom(0);
        At(damage[i].at); W(damage[i].value);
        memcpy(copy, s_Room, ROOM_BYTES);
        CHECK(SceneRoom_ToNative(copy, ROOM_BYTES) ? i : 0xBAD, 0xBAD);
        free(copy);
    }
#endif
}

void Test_Rooms(void) {
    for (int sloped = 0; sloped < 2; ++sloped) {
        WriteRoom(sloped);
        CHECK(SceneRoom_ToNative(s_Room, sizeof(s_Room)), 1);
        SceneRoomDirectory *directory = SceneAsset_ResolveOffset(s_Room, ((SceneAssetBlob *)s_Room)->directoryOffset);
        Tables(directory); Tasks(directory); Floor(directory, sloped); Geometry(directory);
    }
    Damaged();
}
