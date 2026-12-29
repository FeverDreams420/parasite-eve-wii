/* Byte order of the archives in PE.IMG; see pe1/archive_order.h. */
#include "pe1/archive_order.h"

#if PE1_BIG_ENDIAN

#include <stdlib.h>
#include <string.h>
#include "pe1/aya.h"
#include "pe1/collision_database.h"
#include "pe1/draw_state.h"
#include "pe1/field_collision.h"
#include "pe1/field_textured_model.h"
#include "pe1/geom_state.h"
#include "pe1/inventory.h"
#include "pe1/render_object.h"
#include "pe1/scene_assets.h"
#include "pe1/scene_room.h"

/* `done` has a byte for each halfword of the archive, so that data two records
 * share is swapped once, and never as halves by one and as words by the other. */
typedef struct ArchiveOrder {
    u8 *data;
    size_t size;
    u8 *done;
    int bad;
} ArchiveOrder;

enum { AS_HALF = 1, AS_WORD, AS_WORD_END };

static int InRange(ArchiveOrder *archive, size_t at, size_t count, size_t width)
{
    if (at % width || at > archive->size || count > (archive->size - at) / width) archive->bad = 1;
    return !archive->bad;
}

static void Halves(ArchiveOrder *archive, size_t at, size_t count)
{
    if (!InRange(archive, at, count, 2)) return;
    for (; count; --count, at += 2) {
        u8 *p = archive->data + at, *done = &archive->done[at / 2];
        if (*done > AS_HALF) archive->bad = 1;
        if (*done) continue;
        u8 low = p[0];
        p[0] = p[1]; p[1] = low;
        *done = AS_HALF;
    }
}

static void Words(ArchiveOrder *archive, size_t at, size_t count)
{
    if (!InRange(archive, at, count, 4)) return;
    for (; count; --count, at += 4) {
        u8 *p = archive->data + at, *done = &archive->done[at / 2];
        if (done[0] == AS_WORD && done[1] == AS_WORD_END) continue;
        if (done[0] || done[1]) { archive->bad = 1; return; }
        u32 word = Pe1_ReadLe32(p);
        memcpy(p, &word, sizeof(word));
        done[0] = AS_WORD; done[1] = AS_WORD_END;
    }
}

/* Values already converted; 0 outside the archive. */
static u32 Word(ArchiveOrder *archive, size_t at)
{
    u32 word;
    if (!InRange(archive, at, 1, 4)) return 0;
    memcpy(&word, archive->data + at, sizeof(word));
    return word;
}

static u16 Half(ArchiveOrder *archive, size_t at)
{
    u16 half;
    if (!InRange(archive, at, 1, 2)) return 0;
    memcpy(&half, archive->data + at, sizeof(half));
    return half;
}

/* A model's sections follow its header without gaps: parts, vertices, colours
 * (bytes), faces, bounds, matrix commands (bytes), then the faces' texture records. */
static void Model(ArchiveOrder *archive, size_t at)
{
    if (!InRange(archive, at, sizeof(RenderObjectHeader) / 4, 4)) return;
    Halves(archive, at, 1);
    Halves(archive, at + 6, (sizeof(RenderObjectHeader) - 6) / 2);
    const RenderObjectHeader *header = (const RenderObjectHeader *)(archive->data + at);
    size_t faces = (size_t)header->packet34_count + header->packet28_count +
                   header->packet24_count + header->packet1c_count;
    at += sizeof(*header);
    for (unsigned i = header->part_count; i && !archive->bad; --i, at += sizeof(RenderObjectPart)) {
        Halves(archive, at, 2);
        Words(archive, at + PE1_OFFSETOF(RenderObjectPart, translation_z), 1);
    }
    Halves(archive, at, header->vertex_count * 4u);
    at += header->vertex_count * (sizeof(RenderVec3s) + 4);
    for (; faces && !archive->bad; --faces, at += sizeof(RenderPrimitiveDescriptor))
        Halves(archive, at + PE1_OFFSETOF(RenderPrimitiveDescriptor, lookup_indices), 4);
    Halves(archive, at, (3 + 2u * header->part_count) * 4);
    at += (3 + 2u * header->part_count) * sizeof(RenderVec3s) + ((header->matrix_command_bytes + 3u) & ~3u);
    /* u and v are bytes, then the palette, the page or padding. */
    size_t corners = header->packet34_count * 4u + header->packet28_count * 3u;
    for (; corners && !archive->bad; --corners, at += 4) Halves(archive, at + 2, 1);
}

/* Three position channels, then three angles for each bone. A channel is a
 * marker and either one value or one for each frame; most files have byte angles. */
static void Animation(ArchiveOrder *archive, size_t at)
{
    if (!InRange(archive, at, sizeof(RenderAnimationDataHeader) / 4, 4)) return;
    const RenderAnimationDataHeader *header = (const RenderAnimationDataHeader *)(archive->data + at);
    unsigned channels = (header->encoding_flags & 3) == 2 ? 3 + 3 * (header->last_bone_index + 1) : 3;
    size_t frames = (header->frame_count / 2 + 1) * 2 - 1;
    Halves(archive, at + 4, 4);
    for (at += sizeof(*header); channels && !archive->bad; --channels) {
        size_t samples;
        Halves(archive, at, 1);
        samples = Half(archive, at) ? 1 : frames;
        Halves(archive, at + 2, samples);
        at += 2 + samples * 2;
    }
}

/* Faces hold byte offsets of vertices, vertices those of colours. */
static void EffectModel(ArchiveOrder *archive, size_t at)
{
    Halves(archive, at, 8);
    if (archive->bad) return;
    const FieldModelHeader *header = (const FieldModelHeader *)(archive->data + at);
    size_t vertices = PE1_OFFSETOF(FieldModelHeader, tris) +
                      ((size_t)header->flatTris + header->shadedTris) * sizeof(FieldModelTri) +
                      ((size_t)header->flatQuads + header->shadedQuads) * sizeof(FieldModelQuad);
    if (header->colorOffset < vertices) { archive->bad = 1; return; }
    Halves(archive, at + 16, (header->colorOffset - 16u) / 2);
    Words(archive, at + header->colorOffset, header->colorCount);
}

/* The weapon range dome: only its vertices are more than bytes. */
static void Wireframe(ArchiveOrder *archive, size_t at)
{
    if (!InRange(archive, at, 7, 4)) return;
    unsigned vertices = archive->data[at + 1];
    Halves(archive, at + 6, 1); /* where the materials start */
    for (at += 28; vertices && !archive->bad; --vertices, at += 8) Halves(archive, at, 3);
}

/* Directory tables from offset 4 on: each record is words, then halfwords.
 * Bytes packed in either are declared with PE1_LOW_HIGH. */
enum { TABLE_KEYS = 1, TABLE_MODELS, TABLE_ANIMATIONS, TABLE_TASKS, TABLE_COLLISION, TABLE_GEOMETRY, TABLE_COUNT = 12 };
static const struct { u8 words, halves; } s_Tables[TABLE_COUNT] = {
    {3, 0}, {3, 0}, {3, 0}, {3, 0}, /* scripts, keyed assets, bank roots, bank rows */
    {3, 0}, {3, 0}, {3, 0}, {2, 0}, /* tasks, collision, geometry, text */
    {1, 2}, {5, 0}, {2, 2}, {2, 2}, /* streams, pictures, samples, tracks */
};
PE1_STATIC_ASSERT(sizeof(SceneRoomDirectory) == 4 + 4 * TABLE_COUNT, archive_table_count);

static void Tables(ArchiveOrder *archive)
{
    Words(archive, 0, 2);
    size_t directory = Word(archive, 4);
    Words(archive, directory + 4, TABLE_COUNT); /* its first word is four bytes */
    for (unsigned table = 0; table < TABLE_COUNT && !archive->bad; ++table) {
        u32 packed = Word(archive, directory + 4 + 4 * table);
        size_t at = packed & 0x3FFFFF;
        for (u32 i = packed >> 22; i && !archive->bad; --i) {
            Words(archive, at, s_Tables[table].words);
            at += s_Tables[table].words * 4;
            Halves(archive, at, s_Tables[table].halves);
            at += s_Tables[table].halves * 2;
        }
    }
}

/* The payload of a table's first record, as an archive of its own. */
static int Payload(const ArchiveOrder *archive, unsigned table, ArchiveOrder *payload)
{
    ArchiveOrder whole = *archive;
    u32 packed = Word(&whole, Word(&whole, 4) + 4 + 4 * table);
    size_t record = packed & 0x3FFFFF;
    size_t size = Word(&whole, record) & 0xFFFFFF, at = Word(&whole, record + 4) & 0xFFFFFF;
    if (!(packed >> 22) || !InRange(&whole, at, 1, 4) || size > archive->size - at) return 0;
    *payload = (ArchiveOrder){archive->data + at, size, archive->done + at / 2, 0};
    return 1;
}

/* Script code, and the polygons it points to, are words. The list of actors to
 * spawn, which the first word points to, is bytes. */
static int Tasks(ArchiveOrder *tasks)
{
    Words(tasks, 0, 2);
    size_t spawn = Word(tasks, 0), count = Word(tasks, 4), end = tasks->size;
    Words(tasks, 8, count);
    for (size_t i = 0; i < count && !tasks->bad; ++i) {
        size_t script = Word(tasks, 8 + 4 * i);
        if (script > spawn && script < end) end = script;
    }
    if (spawn > tasks->size) return 0;
    Words(tasks, 0, spawn / 4);
    if (end < tasks->size) Words(tasks, end, (tasks->size - end) / 4);
    return !tasks->bad && spawn % 4 == 0;
}

/* Where the section after `at` starts. */
static size_t SectionEnd(ArchiveOrder *floor, size_t at)
{
    size_t end = floor->size;
    const size_t first = PE1_OFFSETOF(CollisionDatabaseFile, vertices);
    u32 count = 4u + Half(floor, PE1_OFFSETOF(CollisionDatabaseFile, regionCount));
    for (u32 i = 0; i < count; ++i) {
        size_t section = Word(floor, first + 4 * i);
        if (section > at && section < end) end = section;
    }
    return end;
}

static int Collision(ArchiveOrder *floor)
{
    Halves(floor, 0, 6);
    u32 regions = Half(floor, PE1_OFFSETOF(CollisionDatabaseFile, regionCount));
    u32 triangles = Half(floor, PE1_OFFSETOF(CollisionDatabaseFile, triangleCount));
    u32 planes = Half(floor, PE1_OFFSETOF(CollisionDatabaseFile, planeCount));
    Words(floor, PE1_OFFSETOF(CollisionDatabaseFile, reserved0C),
          (sizeof(CollisionDatabaseFile) - PE1_OFFSETOF(CollisionDatabaseFile, reserved0C)) / 4 + regions);
    size_t vertices = Word(floor, PE1_OFFSETOF(CollisionDatabaseFile, vertices));
    size_t triangle = Word(floor, PE1_OFFSETOF(CollisionDatabaseFile, triangles));
    size_t plane = Word(floor, PE1_OFFSETOF(CollisionDatabaseFile, planes));
    size_t ramps = Word(floor, PE1_OFFSETOF(CollisionDatabaseFile, rampEdges));
    if (floor->bad || vertices > floor->size || ramps > floor->size) return 0;

    Halves(floor, vertices, (SectionEnd(floor, vertices) - vertices) / 2);
    Words(floor, ramps, (SectionEnd(floor, ramps) - ramps) / 4);
    if (plane) Words(floor, plane, planes * (sizeof(CollisionPlane) / 4));
    for (u32 i = 0; i < triangles && !floor->bad; ++i) {
        if (plane) { /* kind, region, plane, distance, links */
            Halves(floor, triangle + 2, 1);
            Words(floor, triangle + 4, 1);
            Halves(floor, triangle + 8, sizeof(CollisionTriangleLinks) / 2);
            triangle += sizeof(CollisionTriangleXYZ);
        } else { /* kind, region, links */
            Halves(floor, triangle + 2, sizeof(CollisionTriangleLinks) / 2);
            triangle += sizeof(CollisionTriangleXZ);
        }
    }
    for (u32 i = 0; i < regions && !floor->bad; ++i) {
        size_t region = Word(floor, sizeof(CollisionDatabaseFile) + 4 * i);
        size_t head = plane ? 3 : 2; /* the last of these is the triangle count */
        Halves(floor, region, head);
        Halves(floor, region + 2 * head, Half(floor, region + 2 * head - 2));
    }
    return !floor->bad;
}

/* The serialized background: 56-byte tile layers, not the native GeomEntry. */
static int Geometry(ArchiveOrder *room)
{
    Words(room, 0, 1);
    Halves(room, 4, 6);
    Words(room, 0x10, 5);
    Halves(room, 0x24, (sizeof(GeomState) - 0x24) / 2);
    size_t controls = Word(room, PE1_OFFSETOF(GeomState, ctrl_offset));
    size_t layers = Word(room, PE1_OFFSETOF(GeomState, entry_offset));
    size_t views = Word(room, PE1_OFFSETOF(GeomState, entry_offset_1C));
    unsigned control_count = Half(room, PE1_OFFSETOF(GeomState, entry_count));
    unsigned layer_count = Half(room, PE1_OFFSETOF(GeomState, entry_count06));
    unsigned view_count = Half(room, 10);

    for (; control_count && !room->bad; --control_count, controls += sizeof(GeomCtrlEntry)) {
        Words(room, controls, 2);
        Halves(room, controls + 8, 2);
        Words(room, controls + 12, 1); /* the frame list it points to is bytes */
    }
    for (; view_count && !room->bad; --view_count, views += sizeof(CameraViewport)) {
        Halves(room, views, 10);
        Words(room, views + 0x14, 5);
        Halves(room, views + 0x28, 6);
    }
    for (; layer_count && !room->bad; --layer_count, layers += 0x38) {
        Words(room, layers, 1);
        Halves(room, layers + 4, 16); /* then the group byte */
        Halves(room, layers + 0x26, 1);
        Words(room, layers + 0x28, 4);
        size_t tiles = Half(room, layers + 0x26);
        if (tiles) { /* both offsets are signed and count from the layer */
            Words(room, layers + (size_t)(s32)Word(room, layers + 0x28), tiles);
            Words(room, layers + (size_t)(s32)Word(room, layers + 0x2C), tiles * 2);
        }
    }
    return !room->bad;
}

/* One block of a TIM file, or of the list below: its length, rectangle and pixels. */
static size_t ImageBlock(ArchiveOrder *archive, size_t at)
{
    Words(archive, at, 1);
    Halves(archive, at + 4, 4);
    size_t length = Word(archive, at);
    size_t pixels = (size_t)Half(archive, at + 8) * Half(archive, at + 10);
    if (length < 12 || pixels > (length - 12) / 2) archive->bad = 1;
    InRange(archive, at, length, 1);
    return at + length;
}

/* A palette, if there is one, then the picture. */
static void Tim(ArchiveOrder *archive, size_t at)
{
    Words(archive, at, 2);
    if (Word(archive, at) != 0x10) archive->bad = 1;
    size_t image = at + 8;
    if (Word(archive, at + 4) & 8) image = ImageBlock(archive, image);
    if (!archive->bad) ImageBlock(archive, image);
}

/* Blocks one after the other, up to a length of 0. */
static void ImageList(ArchiveOrder *archive, size_t at)
{
    while (InRange(archive, at, 1, 4) && Pe1_ReadLe32(archive->data + at)) at = ImageBlock(archive, at);
}

/* What a key names is known from the key alone. */
static void KeyedAsset(ArchiveOrder *archive, size_t at, u32 key)
{
    switch (key) {
    case 0x5EAF6804: return;                       /* sound programs */
    case 0xABADC06C: ImageList(archive, at); return; /* the menu background */
    case 0xC4B5BA04: Model(archive, at); return;   /* the held weapon in the field */
    case 0xCAAD0704: Wireframe(archive, at); return;
    case 0x6DEAE684: case 0x8AB5B684: EffectModel(archive, at); return;
    }
    if ((key & 0xFF) == 4) EffectModel(archive, at);
    /* Effect pictures have consecutive keys and start with three words. */
    else if (key - 0x73DECD80u < 0x80) Words(archive, at, sizeof(TimPackedImage) / 4);
}

static void Assets(ArchiveOrder *archive)
{
    for (unsigned table = TABLE_KEYS; table <= TABLE_ANIMATIONS; ++table) {
        u32 packed = Word(archive, Word(archive, 4) + 4 + 4 * table);
        size_t record = packed & 0x3FFFFF;
        for (u32 i = packed >> 22; i && !archive->bad; --i, record += 12) {
            size_t at = Word(archive, record + 4) & 0xFFFFFF;
            if (!(Word(archive, record) & 0xFFFFFF)) continue; /* empty */
            if (table == TABLE_MODELS) Model(archive, at);
            else if (table == TABLE_ANIMATIONS) Animation(archive, at);
            else KeyedAsset(archive, at, Word(archive, record + 8));
        }
    }
}

static int Convert(void *data, size_t bytes, int room)
{
    ArchiveOrder archive = {data, bytes, calloc(bytes / 2 + 1, 1), 0};
    if (!archive.done) return 0;
    Tables(&archive);
    if (!archive.bad) Assets(&archive);
    if (room && !archive.bad) {
        ArchiveOrder part;
        if (!Payload(&archive, TABLE_TASKS, &part) || !Tasks(&part) ||
            !Payload(&archive, TABLE_COLLISION, &part) || !Collision(&part) ||
            !Payload(&archive, TABLE_GEOMETRY, &part) || !Geometry(&part)) archive.bad = 1;
    }
    free(archive.done);
    return !archive.bad;
}

int SceneArchive_ToNative(void *archive, size_t bytes) { return Convert(archive, bytes, 0); }
int SceneRoom_ToNative(void *room, size_t bytes) { return Convert(room, bytes, 1); }

/* Words, then vertices, in the eight kinds of face of a city model. The city's
 * models are not laid out like the ground, which has more texture records. */
static void CityModel(ArchiveOrder *table, size_t at, int ground)
{
    static const struct { u8 model, ground, vertices; } kinds[8] = {
        {1, 1, 3}, {1, 1, 4}, {3, 3, 3}, {4, 4, 4}, {4, 10, 3}, {4, 10, 4}, {6, 9, 3}, {7, 11, 4},
    };
    Halves(table, at, 8);
    Words(table, at + 16, ground ? 8 : 9); /* offsets; a model also has its radius */
    for (unsigned kind = 0; kind < 8 && !table->bad; ++kind) {
        size_t words = ground ? kinds[kind].ground : kinds[kind].model;
        size_t face = at + Word(table, at + 16 + 4 * kind);
        for (unsigned i = Half(table, at + 2 * kind); i && !table->bad; --i) {
            Words(table, face, words);
            Halves(table, face + words * 4, kinds[kind].vertices * 4u);
            face += words * 4 + kinds[kind].vertices * 8u;
        }
    }
}

/* Converts a list of offsets, the first of which is also where it ends. */
static u32 OffsetList(ArchiveOrder *table, size_t at)
{
    Words(table, at, 1);
    u32 count = Word(table, at) / 4;
    Words(table, at, count);
    return table->bad ? 0 : count;
}

int CityModels_ToNative(void *models, size_t bytes)
{
    ArchiveOrder table = {models, bytes, calloc(bytes / 2 + 1, 1), 0};
    if (!table.done) return 0;
    Words(&table, 0, 2);
    size_t bank = Word(&table, 0);
    u32 count = OffsetList(&table, bank);
    for (u32 i = 0; i < count && !table.bad; ++i) CityModel(&table, bank + Word(&table, bank + 4 * i), 0);
    CityModel(&table, Word(&table, 4), 1);
    free(table.done);
    return !table.bad;
}

int CityPaths_ToNative(void *textures, size_t bytes)
{
    ArchiveOrder table = {textures, bytes, calloc(bytes / 2 + 1, 1), 0};
    if (!table.done) return 0;
    Words(&table, 0, 4);
    size_t paths = Word(&table, 8);
    u32 count = OffsetList(&table, paths);
    for (u32 i = 0; i < count && !table.bad; ++i) {
        size_t path = paths + Word(&table, paths + 4 * i);
        Halves(&table, path, 4); /* the number of points is the last of these */
        Halves(&table, path + 8, Half(&table, path + 6) * 4u);
    }
    free(table.done);
    return !table.bad;
}

int TimImage_ToNative(void *tim, size_t bytes)
{
    ArchiveOrder file = {tim, bytes, calloc(bytes / 2 + 1, 1), 0};
    if (!file.done) return 0;
    Tim(&file, 0);
    free(file.done);
    return !file.bad;
}

int TimTable_ToNative(void *table, size_t bytes)
{
    ArchiveOrder file = {table, bytes, calloc(bytes / 2 + 1, 1), 0};
    if (!file.done) return 0;
    u32 count = OffsetList(&file, 0);
    for (u32 i = 0; i < count && !file.bad; ++i) Tim(&file, Word(&file, 4 * i));
    free(file.done);
    return !file.bad;
}

int TitleImages_ToNative(void *bundle, size_t bytes, size_t presets)
{
    ArchiveOrder file = {bundle, bytes, calloc(bytes / 2 + 1, 1), 0};
    if (!file.done) return 0;
    Words(&file, 0, 1);
    u32 count = Word(&file, 0);
    Words(&file, 4, count);
    for (u32 i = 0; i < count && !file.bad; ++i) Tim(&file, Word(&file, 4 + 4 * i));
    Words(&file, presets, 8 * 3);
    free(file.done);
    return !file.bad;
}

/* The save icon, map numbers, letter widths and strings are bytes. */
int ResidentPack_ToNative(ResidentDataPack *pack, size_t bytes)
{
    ArchiveOrder file = {pack->bytes, bytes, calloc(bytes / 2 + 1, 1), 0};
    if (!file.done) return 0;
    Words(&file, 0, sizeof(pack->directory) / 4);
    const ResidentTableDirectory *at = &pack->directory;
    size_t text = (size_t)at->text;
    Words(&file, text, 5);
    for (unsigned i = 0; i < 4 && !file.bad; ++i) {
        size_t table = text + Word(&file, text + 4 + 4 * i);
        Halves(&file, table, 1);
        Halves(&file, table + 2, Half(&file, table));
    }
    /* Each of these ends where the next begins. */
    if (at->itemBaseData < at->glyphDescriptors || at->statGrowth < at->itemBaseData ||
        at->levelStats < at->statGrowth) file.bad = 1;
    for (size_t glyph = (size_t)at->glyphDescriptors; glyph + 8 <= (size_t)at->itemBaseData && !file.bad; glyph += 8)
        Halves(&file, glyph + PE1_OFFSETOF(DrawGlyphDescriptor, clut), 1);
    for (size_t item = (size_t)at->itemBaseData; item + sizeof(ItemDataRecord) <= (size_t)at->statGrowth && !file.bad;
         item += sizeof(ItemDataRecord))
        Halves(&file, item + PE1_OFFSETOF(ItemDataRecord, ammo), 5);
    Words(&file, (size_t)at->statGrowth, (size_t)(at->levelStats - at->statGrowth) / 4);
    for (unsigned i = 0; i < 99 && !file.bad; ++i) {
        size_t level = (size_t)at->levelStats + i * sizeof(AyaLevelStats);
        Halves(&file, level, 3);
        Words(&file, level + PE1_OFFSETOF(AyaLevelStats, battleMaxAtk), 3);
        Halves(&file, level + PE1_OFFSETOF(AyaLevelStats, statusStep3C), 2);
    }
    Words(&file, (size_t)at->levelExp, 100);
    Halves(&file, (size_t)at->parasiteSpells, 20 * 2);
    free(file.done);
    return !file.bad;
}

#endif
