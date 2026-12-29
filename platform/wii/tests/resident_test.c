/* The resident tables: a made-up pack, written byte by byte as the disc stores it,
 * converted and then read by the game's own lookups. */
#include "common.h"
#include <string.h>
#include "pe1/archive_order.h"
#include "pe1/aya.h"
#include "pe1/draw_state.h"
#include "pe1/inventory.h"
#include "pe1/resident_tables.h"
#include "pe1/textbox.h"
#include "check.h"

DrawGlyphDescriptor *Draw_LookupGlyphDescriptor(int index);
void *Text_LookupTable4(unsigned int index);
void *Text_LookupTable10(unsigned int index);
void *Aya_GetParasiteSpellUnlockTable(void);
AyaLevelStats *Aya_LookupLevelStats(int level);
void *Aya_GetLevelExpTable(void);

enum { TEXT = 0x30, GLYPHS = 0x100, ITEMS = 0x200, GROWTH = ITEMS + 255 * 32, LEVELS = GROWTH + 7 * 512,
       EXP = LEVELS + 99 * 24, ICON = EXP + 400, SPELLS = ICON + 192, IDS = SPELLS + 80, BYTES = 0x7800 };

static void H(size_t at, u32 v) { g_ResidentDataPack.bytes[at] = (u8)v; g_ResidentDataPack.bytes[at + 1] = (u8)(v >> 8); }
static void W(size_t at, u32 v) { H(at, v); H(at + 2, v >> 16); }

static void WritePack(void) {
    static const u32 directory[12] = {11, TEXT, GLYPHS, ITEMS, GROWTH, LEVELS, EXP, ICON, SPELLS, IDS, IDS + 16, IDS + 32};
    memset(&g_ResidentDataPack, 0, sizeof(g_ResidentDataPack));
    for (int i = 0; i < 12; ++i) W(i * 4, directory[i]);
    W(TEXT, 4);
    for (int t = 0; t < 4; ++t) {
        size_t table = TEXT + 0x20 + t * 0x20;
        W(TEXT + 4 + t * 4, 0x20 + t * 0x20);
        H(table, 2); H(table + 2, 8); H(table + 4, 0x10);
        g_ResidentDataPack.bytes[table + 8] = 0x30 + t; g_ResidentDataPack.bytes[table + 0x10] = 0x40 + t;
    }
    for (int i = 0; i < 32; ++i) {
        size_t glyph = GLYPHS + i * 8;
        W(glyph, (0x7000u + i) << 16 | 0x2010); W(glyph + 4, 0x00010C08);
    }
    for (int i = 0; i < 255; ++i) {
        size_t item = ITEMS + i * 32;
        for (int b = 0; b < 32; ++b) g_ResidentDataPack.bytes[item + b] = (u8)(i + b);
        H(item + 10, 0x100 + i); H(item + 12, 0x200 + i); H(item + 14, 0xFF00 + i); H(item + 18, 999);
    }
    for (int i = 0; i < 7 * 128; ++i) W(GROWTH + i * 4, 0x10000 + i);
    for (int i = 0; i < 99; ++i) {
        size_t level = LEVELS + i * 24;
        H(level, 45 + i); H(level + 2, 300 + i); H(level + 4, 600 + i); H(level + 6, 0x0A00 | i);
        W(level + 8, 0x20000 + i); W(level + 12, 0x30000 + i); W(level + 16, 0x40000 + i);
        H(level + 20, 0x1100 + i); H(level + 22, 0x2200 + i);
    }
    for (int i = 0; i < 100; ++i) W(EXP + i * 4, i * 70000);
    for (int i = 0; i < 48; ++i) W(ICON + i * 4, 0x01020304 + i);
    for (int i = 0; i < 20; ++i) W(SPELLS + i * 4, (u32)(0x300 + i) << 16 | (0x500 + i));
}

void Test_Resident(void) {
    TextboxControl control = {0x02170503};
    CHECK(control.parts.delay, 3); CHECK(control.parts.elapsed, 5); CHECK(control.parts.bits, 0x0217);
    WritePack();
    CHECK(ResidentPack_ToNative(&g_ResidentDataPack, BYTES), 1);
    CHECK(Resident_LoadGameplayTables(BYTES), 1);
    CHECK(*(u8 *)Text_LookupTable4(0), 0x30); CHECK(*(u8 *)Text_LookupTable10(1), 0x43);
    CHECK(Text_LookupTable4(2) != NULL, 0);
    CHECK(Draw_LookupGlyphDescriptor(5)->clut, 0x7005); CHECK(Draw_LookupGlyphDescriptor(5)->u, 0x10);
    CHECK(Draw_LookupGlyphDescriptor(31)->width, 8); CHECK(Draw_LookupGlyphDescriptor(31)->clut, 0x701F);
    const ItemDataRecord *item = Item_LookupBaseData(254);
    CHECK(item->iconId, 254); CHECK(item->kind, 4); CHECK(item->ammo, 0x1FE); CHECK(item->reserveAmmo, 0x2FE);
    CHECK(item->bonusStats[0], -2); CHECK(item->bonusStats[2], 999); CHECK(item->tailCount, 0x12);
    CHECK(Item_LookupBaseData(255) != NULL, 0);
    CHECK(((s32 *)Aya_GetStatGrowthTable(6))[127], 0x1037F);
    const AyaLevelStats *level = Aya_LookupLevelStats(98);
    CHECK(level->hp, 143); CHECK(level->defense, 698); CHECK(level->battleStat22, 98); CHECK(level->inventoryCapacity, 10);
    CHECK(level->battleMaxAtk, 0x20062); CHECK(level->battleAtbStep, 0x40062); CHECK(level->statusStep3E, 0x2262);
    const s32 *experience = Aya_GetLevelExpTable();
    CHECK(experience[99], 6930000); CHECK(experience[100], 0x01020304); CHECK(experience[127], 0x0102031F);
    CHECK(Text_GetSaveIconData()[0], 4); /* bytes, as on the disc */
    const ParasiteSpellEntry *spell = Aya_GetParasiteSpellUnlockTable();
    CHECK(spell[19].unlockKey, 0x513); CHECK(spell[19].cost, 0x313);
#if PE1_BIG_ENDIAN
    static const struct { u16 at; u32 value; } damage[] = {
        {4, 0x7FFFFFF0}, {4, 6}, {12, GLYPHS - 8}, {16, 0x7FFFFF00}, {24, BYTES - 8}, {32, BYTES}, {TEXT + 8, 0x40000000},
        {TEXT + 0x20, 0xFFFF},
    };
    for (size_t i = 0; i < sizeof(damage) / sizeof(*damage); ++i) {
        WritePack(); W(damage[i].at, damage[i].value);
        CHECK(ResidentPack_ToNative(&g_ResidentDataPack, BYTES) ? i : 0xBAD, 0xBAD);
    }
#endif
}
