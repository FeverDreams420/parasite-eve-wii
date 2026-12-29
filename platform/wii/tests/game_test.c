/* The game's own drawing code and disc table loader. */
#include "common.h"
#include <stdlib.h>
#include <string.h>
#include "pe1/byte_order.h"
#include "pe1/cdrom.h"
#include "pe1/draw_state.h"
#include "pe1/draw_wipe_rect.h"
#include "pe1/game_state.h"
#include "pe1/gte.h"
#include "pe1/menu_widget.h"
#include "pe1/pe_image.h"
#include "pe1/render_object.h"
#include "pe1/render_packets.h"
#include "pe1/render_prim.h"
#include "pe1/scene_assets.h"
#include "pe1/scene_room.h"
#include "fx_common.h"
#include "check.h"

extern unsigned char *g_DrawPacketCursor, *g_DrawPacketArenaBase;
extern unsigned int *g_DrawOrderingTableEntry;
extern int g_TextCursorX, g_TextCursorY;
extern MenuWidgetSimpleDescriptor g_MenuWidgetSimpleDescriptors[];
extern MenuWidgetGridDescriptor g_MenuWidgetGridDescriptors[];
int Asset_OpenPeImage(void);

/* State and calls from modules that are not linked. */
int g_TextCursorStackBottom[28];
u8 g_GameRegion;
PeDisc *g_CdImage;
Pe1GameState g_GameState;
void Inv_BoundsCheckAssertStub(int code, ...) { printf("packet arena full (%d)\n", code); abort(); }

static _Alignas(16) u8 s_Arena[0x4000];
static RenderNativeTag s_Table[2]; /* [1] is drawn first and links to [0] */

static void Begin(void) {
    g_GameStateFlags = 2;
    s_Table[0].address = 0xFFFFFF; s_Table[0].length = 0;
    s_Table[1].address = (uintptr_t)&s_Table[0]; s_Table[1].length = 0;
    g_DrawPacketArenaBase = g_DrawPacketCursor = s_Arena;
    g_DrawOrderingTableEntry = (unsigned int *)&s_Table[1];
}

static void DrawingCode(void) {
    Begin();
    Draw_AllocColorQuad(40, 80);
    Log_Submit(&s_Table[1]);
    /* Newest packet first: draw mode, tile, then the two gradient quads. */
    int quads = 0;
    for (int i = 0; i + 8 <= g_LogCount; ++i) {
        if (g_Log[i] == 0x38813DFF) { /* r FF, g 3D, b 81 */
            CHECK(g_Log[i + 2], 0x00011383); CHECK(g_Log[i + 3] & 0xFFFF, 0x11D);
            CHECK(g_Log[i + 1] & 0xFFFF, 28 + 0xE5); ++quads;
        }
        if (g_Log[i] == 0x38368200) {
            CHECK(g_Log[i + 1] & 0xFFFF, 0xE5); CHECK(g_Log[i + 1] >> 16, g_Log[i + 3] >> 16);
            CHECK(g_Log[i + 2], 0x003BFF4A); CHECK(g_Log[i + 3] & 0xFFFF, 28 + 0xE5); ++quads;
        }
    }
    CHECK(quads, 2);

    Begin();
    g_TextCursorX = 20; g_TextCursorY = 30;
    Draw_BlendColor(0x605040);
    Draw_EmitWipeBarRect(100, 50, 0);
    Log_Submit(&s_Table[1]);
    int triangles = 0;
    for (int i = 0; i + 4 <= g_LogCount; ++i)
        if (g_Log[i] >> 24 == 0x22) {
            ++triangles;
            for (int k = 1; k < 4; ++k) {
                CHECK((g_Log[i + k] & 0xFFFF) - 20 <= 100, 1); CHECK((g_Log[i + k] >> 16) - 30 <= 50, 1);
            }
        }
    CHECK(triangles, 8);

    static _Alignas(16) u8 data[256];
    static RenderNativeTag end;
    end.address = 0xFFFFFF;
    FxCommonBuffer buffer = {data, &end, data + sizeof(data), 0};
    g_FxCommonActiveBuffer = &buffer;
    FxCommon_DrawFullScreenFade(0x5A);
    Log_Submit((void *)end.address);
    CHECK_LOG(LOG_TEXPAGE, 0, 0, 2, 0, 0, 0, 0x3A5A5A5A, 0x00000000, 0x005A5A5A, 0x00000140,
              0x005A5A5A, 0x00F00000, 0x005A5A5A, 0x00F00140);
}

static void WordAccess(void) {
    RenderGouraudQuad quad = {0};
    Psyz_GteDataWrite(12, 0xFFFE0001); Psyz_GteDataWrite(13, 0x0004FFFD); Psyz_GteDataWrite(14, 0x00060005);
    gte_stsxy3(PE1_GP0_WORD(quad.x0), PE1_GP0_WORD(quad.x1), PE1_GP0_WORD(quad.x2));
    CHECK(quad.x0, 1); CHECK(quad.y0, -2); CHECK(quad.x1, -3); CHECK(quad.y1, 4);
    CHECK(quad.x2, 5); CHECK(quad.y2, 6); CHECK(quad.r1, 0); CHECK(quad.pad2, 0);
    s16 screen[2];
    gte_stsxy2(screen); Pe1_SplitScreenXY(screen);
    CHECK(screen[0], 5); CHECK(screen[1], 6);
    quad.code = 0x3A;
    Pe1_SetPacketRgb(PE1_GP0_WORD(quad.r0), (const u8[]){1, 2, 3});
    CHECK(quad.r0, 1); CHECK(quad.g0, 2); CHECK(quad.b0, 3); CHECK(quad.code, 0x3A);
    CHECK(*PE1_GP0_WORD(quad.g0), 0x3A030201);
    u8 color[4]; u32 word = PE1_COLOR_WORD(0x44332211);
    memcpy(color, &word, 4);
    CHECK(color[0], 0x11); CHECK(color[1], 0x22); CHECK(color[2], 0x33); CHECK(color[3], 0x44);
    struct { PE1_GP0_UV(u, v, clut); } uv = {0};
    *PE1_GP0_LOW_HALF(uv.u) = 0x2010; uv.clut = 0x7A3C;
    CHECK(uv.u, 0x10); CHECK(uv.v, 0x20); CHECK(*PE1_GP0_WORD(uv.u), 0x7A3C2010);
}

/* A made-up executable with recognisable numbers in the tables. */
#define EXE_BASE 0x80010000u
#define EXE_SIZE 0x90000u
static u8 s_Exe[0x800 + EXE_SIZE];
static u8 *At(u32 address) { return s_Exe + 0x800 + (address - EXE_BASE); }
static void Put32(u8 *p, u32 v) { for (int i = 0; i < 4; ++i) p[i] = (u8)(v >> 8 * i); }
static void Put16(u8 *p, u32 v) { p[0] = (u8)v; p[1] = (u8)(v >> 8); }

int pe_disc_find(PeDisc *disc, const char *path, PeDiscFile *file) {
    (void)disc; memset(file, 0, sizeof(*file)); file->sector = 1234;
    if (strstr(path, "PEDISC02")) return 0;
    file->size = strstr(path, "SYSTEM") ? 28 : strstr(path, "SLUS") ? sizeof(s_Exe) : 0x7FFFFFFF;
    return 1;
}
int pe_disc_read(PeDisc *disc, const PeDiscFile *file, uint64_t offset, void *data, size_t size) {
    (void)disc;
    if (file->size == 28) memcpy(data, "BOOT=cdrom:\\SLUS_006.62;1\r\n\n", 28);
    else memcpy(data, s_Exe + offset, size);
    return 1;
}
void CdRom_BindImage(PeDisc *disc, const PeDiscFile *archive) { (void)disc; (void)archive; }

static void DiscTables(void) {
    static PeDisc disc;
    disc.stream = (void *)&disc; g_CdImage = &disc;
    memcpy(s_Exe, "PS-X EXE", 8); Put32(s_Exe + 24, EXE_BASE); Put32(s_Exe + 28, EXE_SIZE);
    for (u32 i = 0; i < SCENE_ROOM_COUNT; ++i) {
        Put32(At(0x80093378u + i * 8), 0x1000 + i);
        Put32(At(0x80093378u + i * 8 + 4), 0x12u | 0x345u << 8 | 0x067u << 20);
    }
    for (u32 i = 0; i < 81; ++i) Put16(At(0x800930d8u + i * 2), 0x0102 + i);
    Put32(At(0x8009317cu), 0x00012345);
    for (u32 i = 0; i <= 250; ++i) Put16(At(0x80093180u + i * 2), 0x0100 + i * 3);
    for (u32 i = 0; i < 0x41 * 4; ++i) Put32(At(0x80092478u + i * 4), 0xA1B20000 + i);
    for (u32 i = 0; i < 0x41 * 8; ++i) Put32(At(0x80092888u + i * 4), 0xFFFFFF00 - i);
    CHECK(Asset_OpenPeImage(), 0);
    CHECK(g_RoomSectorTable[5].start, 0x1005); CHECK(g_RoomSectorTable[5].scratchSectors, 0x12);
    CHECK(g_RoomSectorTable[5].textureSectors, 0x345); CHECK(g_RoomSectorTable[5].roomSectors, 0x067);
    CHECK(g_PeImageSectorTable[0], 0x0102); CHECK(g_PeImageSectorTable[80], 0x0152);
    SceneSectorDirectory *directory = (SceneSectorDirectory *)g_SceneSectorDirectory;
    CHECK(directory->base_lba, 0x00012345);
    CHECK(directory->offsets[0], 0x0100); CHECK(directory->offsets[250], 0x0100 + 750);
    CHECK(g_MenuWidgetSimpleDescriptors[0].x, 0xA1B20000);
    CHECK(g_MenuWidgetSimpleDescriptors[0x40].height, 0xA1B20103);
    CHECK(g_MenuWidgetGridDescriptors[0].y, 0xFFFFFEFF);
    CHECK(g_MenuWidgetGridDescriptors[0x40].layoutFlags, 0xFFFFFF00 - 0x207);
}

void Test_Game(void) { DrawingCode(); WordAccess(); DiscTables(); Test_Gte(); Test_Effects();
    Test_Positions(); Test_Battle(); Test_Rooms(); Test_Models(); Test_Pictures(); Test_Resident(); Test_Save(); }
