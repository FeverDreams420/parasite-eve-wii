/* Made-up pictures, written byte by byte as the disc stores them, then loaded,
 * decoded and drawn by the game's own code. Pixels stay in disc order. */
#include "common.h"
#include <stdlib.h>
#include <string.h>
#include "pe1/archive_order.h"
#include "pe1/asset_tim.h"
#include "pe1/boot_display.h"
#include "pe1/byte_order.h"
#include "pe1/cdrom.h"
#include "pe1/cdrom_buffers.h"
#include "pe1/field_bg_load.h"
#include "pe1/game_state.h"
#include "pe1/menu_background.h"
#include "pe1/pe_image.h"
#include "pe1/psyq_press.h"
#include "pe1/scene_assets.h"
#include "../../../src/overlays/menu_memcard/menu_memcard_image.h"
#include "../../../src/overlays/menu_memcard/menu_memcard_video.h"
#include "check.h"

int Boot_LoadOverlayTables(void);
int CdRom_LoadBootAudio(void);
void *Asset_FindTable08ByU32Key(void *base, int key);
void MdecDiag_ExpandDecoderTable(void *buffer);
s32 BootDisplay_GetGlyphIndex(u8 character);
void BootDisplay_BrightenGlyph(s16 x, s16 y, u8 character);
void BootDisplay_BrightenImageRegion(u8 intensity);
int DrawSync(int mode);
extern BootDisplayImageBuffer g_BootDisplayImageBuffers[2];
extern s32 g_BootDisplayBufferIndex;

/* State and calls from modules that are not linked. */
u8 *g_CdLoadAreaBase, *g_StrFileDirBuffer;
char *g_BootDisplayPlaybackFilePath;
DRAWENV g_RenderDrawEnvArray[2];
u32 g_ScriptVariableBank[256];
void Akao_Cmd_F0(void) {}
void Spu_SetVoiceVolume(s32 value) {}
void MenuCard_UpdateFadeCounter(MemcardImageNode *node) {}

enum { BYTES = 0x42800 };
static _Alignas(16) u8 s_File[BYTES], s_Work[2][BYTES], s_Credits[BOOT_DISPLAY_WORK_SIZE], s_Vlc[0x11000];
static size_t s_At;

static void B(u32 v) { s_File[s_At++] = (u8)v; }
static void H(u32 v) { B(v); B(v >> 8); }
static void W(u32 v) { H(v); H(v >> 16); }
static void At(size_t at) { s_At = at; }

/* A block of a TIM file; its pixels start with `seed`. */
static void Block(int x, int y, int w, int h, u32 seed) {
    W(12 + w * h * 2); H(x); H(y); H(w); H(h);
    for (int i = 0; i < w * h * 2; ++i) B(seed + i * 7);
}
static void Tim(u32 flags, int x, int w, int h, u32 seed) {
    W(0x10); W(flags);
    if (flags & 8) Block(x, 480, 16, 1, seed + 1);
    Block(x, 256, w, h, seed);
}
/* The sum of the two uploads of that file: the picture, then the palette. */
static unsigned TimSum(unsigned sum, int x, int w, int h, u32 seed) {
    u8 pixels[256];
    for (int i = 0; i < w * h * 2; ++i) pixels[i] = (u8)(seed + i * 7);
    sum = Image_Sum(sum, x, 256, w, h, pixels);
    for (int i = 0; i < 32; ++i) pixels[i] = (u8)(seed + 1 + i * 7);
    return Image_Sum(sum, x, 480, 16, 1, pixels);
}
static void Begin(void) { g_ImageCount = 0; g_ImageSum = 0; }

static void SingleTim(void) {
    TimFile *tim = (TimFile *)s_File;
    At(0); Tim(8, 320, 8, 4, 0x35);
    CHECK(TimImage_ToNative(tim, BYTES), 1);
    CHECK(Asset_GetTimClutRect(tim)->y, 480); CHECK(Asset_GetTimImageRect(tim)->x, 320);
    CHECK(Asset_GetTimImageRect(tim)->w, 8); CHECK(*(u8 *)Asset_GetTimImagePixels(tim), 0x35);
    Begin(); Asset_LoadTimImage(tim); DrawSync(0);
    CHECK(g_ImageCount, 2); CHECK(g_ImageSum, TimSum(0, 320, 8, 4, 0x35));
    At(0); Tim(2, 100, 5, 3, 0x81); /* no palette */
    CHECK(TimImage_ToNative(tim, BYTES), 1);
    CHECK((uintptr_t)Asset_GetTimClutRect(tim) != 0, 0);
    Begin(); Asset_LoadTimImage(tim); DrawSync(0);
    CHECK(g_ImageCount, 1);
    CHECK(g_ImageSum, Image_Sum(0, 100, 256, 5, 3, s_File + 20));
}

/* The menu background: uploads one after the other in a shared archive. */
static void ImageList(void) {
    memset(s_File, 0, 0x400);
    At(4); W(8); At(8 + 8); W(1u << 22 | 0x80); At(0x80); W(0x60); W(0x100); W(0xABADC06C);
    At(0x100); Block(448, 0, 6, 2, 9); size_t second = s_At; Block(-3, 5, 2, 1, 77); W(0);
    CHECK(SceneArchive_ToNative(s_File, BYTES), 1);
    FieldBgImageRecord *image = Asset_FindTable08ByU32Key(s_File, 0xABADC06C);
    CHECK(image->length, 36); CHECK(image->rect.x, 448); CHECK(image->rect.w, 6); CHECK(*(u8 *)image->pixels, 9);
    image = (FieldBgImageRecord *)(&image->length + (image->length >> 2));
    CHECK((u8 *)image - s_File, second);
    CHECK(image->rect.x, -3); CHECK(image->rect.y, 5); CHECK(((u8 *)image->pixels)[1], 84);
    image = (FieldBgImageRecord *)(&image->length + (image->length >> 2));
    CHECK(image->length, 0);
}

/* The files the loaders ask for, by sector. */
static u32 Lba(PeImageAsset asset) { PeImageExtent extent; PeImage_FindAsset(asset, &extent); return extent.lba; }
static int s_Active;
static void Frame(void);
int Pictures_Read(u32 lba, void *destination) {
    if (!s_Active) return 0;
    memset(s_File, 0, 0x14000);
    At(0);
    if (lba == Lba(PE_ASSET_OVERLAY_MAIN)) { /* two pictures, though the game asks for three */
        W(8); W(8 + 116); Tim(8, 320, 5, 4, 1); At(8 + 116); Tim(8, 64, 8, 4, 2);
    } else if (lba == Lba(PE_ASSET_OVERLAY_SMALL)) {
        for (int i = 0; i < 0x106; ++i) W(0x106 * 4 + (i & 1) * 256);
        Tim(9, 384, 4, 2, 3); At(0x106 * 4 + 256); Tim(8, 448, 2, 2, 4);
    } else if (lba == Lba(PE_ASSET_CREDITS)) {
        At(4); B('X'); At(0x20); B('A'); B(0); B(255);
        At(0x4ea4); for (int i = 0; i < 31; ++i) W(0x8012e86c + i * 4);
        At(0x4f88); for (int i = 0; i < 745; ++i) W(0x80120d20 + (i == 744 ? 2 : 0));
        At(0x5b2c); W(0x10); W(8); Block(0, 480, 16, 1, 3); Block(320, 0, 64, 256, 0x21);
        CHECK(s_At, 0xdb6c); Frame();
    }
    memcpy(destination, s_File, 0x14000);
    return 1;
}
int CdRom_ReadSectors(u32 lba, u32 offset, void *destination, u32 size) { return CdRom_ReadSectorsFromLba(lba + offset, destination, size); }
int CdRom_ReadAssetSectors(unsigned kind, unsigned index, int channel, void *buffer, u32 maximum, int blocking) { return 0; }

static void Boot(void) {
    g_GameState.scene_object_work = (void *)s_Work[0];
    g_GameState.object_texture_blob = (void *)s_Work[1];
    g_GameState.scene_load_scratch = (void *)s_Credits;
    g_StrFileDirBuffer = s_Credits;
    Begin();
    CHECK(Boot_LoadOverlayTables(), 0);
    DrawSync(0);
    CHECK(g_ImageCount, 2 * (2 + 0x106));
    unsigned sum = TimSum(TimSum(0, 320, 5, 4, 1), 64, 8, 4, 2);
    for (int i = 0; i < 0x106 / 2; ++i) sum = TimSum(TimSum(sum, 384, 4, 2, 3), 448, 2, 2, 4);
    CHECK(g_ImageSum, sum);
}

/* A compressed picture: 16-bit words, filled from the highest bit. */
static u32 s_Bits, s_BitCount;
static void PutBits(u32 value, int count) {
    while (count--) {
        s_Bits = s_Bits << 1 | (value >> count & 1);
        if (++s_BitCount == 16) { H(s_Bits); s_BitCount = s_Bits = 0; }
    }
}
static void FlushBits(void) { while (s_BitCount) PutBits(0, 1); }
static void Frame(void) {
    static const s16 levels[6] = {60, -40, 100, 0, -100, 30}; /* red, blue, four of brightness */
    H(16); H(0x3800); H(2); H(2);
    for (int i = 0; i < 6; ++i) {
        PutBits(levels[i] & 0x3FF, 10);
        PutBits(6 | (i & 1), 3); /* a step of 1 up or down in the next coefficient */
        PutBits(4, 4); PutBits(i & 1, 1); /* two on from there */
        PutBits(2, 2);
    }
    PutBits(0x1FF, 10); FlushBits(); W(0); W(0);
}
static void CheckFrame(void *frame) {
    static _Alignas(4) u8 codes[256], pixels[768];
    memset(codes, 0, sizeof(codes)); memset(pixels, 0, sizeof(pixels));
    MdecDiag_ExpandDecoderTable(s_Vlc);
    CHECK(Image_Sum(0, 0, 0, 0x8800, 1, s_Vlc), 0xFE59F6DB);
    DecDCTvlcSize2(0);
    for (int wide = 1; wide >= 0; --wide) {
        DecDCTReset(0);
        CHECK(DecDCTvlc2(frame, codes, s_Vlc), 0);
        CHECK(Pe1_ReadLe32(codes), 0x38000010); CHECK(Pe1_ReadLe16(codes + 4), 2 << 10 | 60);
        DecDCTin(codes, wide);
        DecDCTout(pixels, (wide ? 768 : 512) / 4);
        CHECK(DecDCToutSync(1), 0);
        CHECK(Image_Sum(0, 0, 0, wide ? 384 : 256, 1, pixels), wide ? 0x17D7DD6A : 0xD7172DAC);
    }
}

static void Credits(void) {
    g_CdLoadAreaBase = s_Credits;
    memset(s_Credits, 0, sizeof(s_Credits));
    CHECK(CdRom_LoadBootAudio(), 0);
    CHECK(g_BootDisplayCreditLines[0][0], 'A'); CHECK(g_BootDisplayCreditLines[744][0], 255);
    CHECK((u8 *)g_BootDisplayCreditImages[30] - s_Credits, 0xdb6c + 120);
    TimFile *font = (TimFile *)g_BootDisplayFontTim;
    CHECK(Asset_GetTimImageRect(font)->h, 256); CHECK(Asset_GetTimClutRect(font)->w, 16);

    /* A letter is 4-bit pixels, lowest first; the palette's red is added to the picture. */
    static u8 screen[320 * 224 * 3];
    const u8 *letters = g_BootDisplayFontImagePixels = (u8 *)Asset_GetTimImagePixels(font);
    const u8 *palette = (u8 *)(g_BootDisplayFontClutPixels = (u16 *)Asset_GetTimClutPixels(font));
    g_BootDisplayBufferIndex = 0; g_BootDisplayImageBuffers[0].pixels = (char *)screen;
    memset(screen, 5, sizeof(screen));
    BootDisplay_BrightenGlyph(10, 6, 'A');
    s32 glyph = BootDisplay_GetGlyphIndex('A');
    letters += ((glyph & 15) * 4 + ((glyph & 240) << 6)) * 2;
    for (int x = 0; x < 16; ++x) {
        int index = letters[x / 2] >> (x & 1) * 4 & 15, light = index ? (palette[index * 2] & 31) << 3 : 0;
        CHECK(screen[(6 * 320 + 10 + x) * 3], 5 + light > 255 ? 255 : 5 + light);
    }
    BootDisplay_BrightenImageRegion(0);
    letters = g_BootDisplayFontImagePixels + 0x4000;
    for (int x = 0; x < 16; ++x) {
        int index = letters[x / 2] >> (x & 1) * 4 & 15, light = index ? (palette[index * 2] & 31) << 3 : 0;
        CHECK(screen[0x19DAC + x * 3 + 1], 5 + light > 255 ? 255 : 5 + light);
    }
    CheckFrame(g_BootDisplayCreditImages[0]);
}

/* A movie's sector: a sound sector to skip, then a frame in one sector. */
static PeDisc s_Disc;
int pe_disc_read_raw(PeDisc *disc, const PeDiscFile *file, uint32_t sector, void *data) {
    At(0); memset(s_File, 0, 2352);
    if (sector) {
        At(24); H(0x160); H(0x8001); H(0); H(1); W(7); W(100); H(320); H(224);
        At(56); Frame();
    }
    memcpy(data, s_File, 2352);
    return 1;
}
static void Movie(void) {
    static u8 ring[0x1000]; static VideoEntry entry = {.end = 100}; static VideoDisplay display;
    PeDisc *saved = g_CdImage;
    g_CdImage = &s_Disc;
    g_MenuCardScreenVideoStreamRing = ring; g_MenuCardScreenVideoEntry = &entry;
    g_MenuCardScreenVideoFile.size = 4096; g_MenuCardScreenVideoSector = 0;
    void *frame = MenuCard_UpdateVideoFrame(&display);
    CHECK(frame == ring + sizeof(VideoFrame), 1);
    if (frame) CheckFrame(frame);
    CHECK(display.rect.h, 224); CHECK(display.regions[1].w, 320);
    g_CdImage = saved;
}

/* The title screen's pictures are 24-bit: six halfwords are four pixels. */
static void Title(void) {
    g_StrFileDirBuffer = s_File;
    size_t start = g_MemcardImageBundle - s_File, presets = (u8 *)g_MemcardImagePresets - g_MemcardImageBundle;
    memset(s_File, 0, BYTES);
    At(start); W(9);
    for (int i = 0; i < 9; ++i) W(0x28 + i * 0x80);
    for (int i = 0; i < 9; ++i) { At(start + 0x28 + i * 0x80); Tim(i == 8 ? 8 : 3, 0, 6, 2, i * 16); }
    static const u8 pixel[3] = {200, 100, 50};
    At(start + 0x28 + 20); for (int i = 0; i < 8 * 3; ++i) B(pixel[i % 3]);
    At(start + presets); for (int i = 0; i < 8; ++i) { W(100 + i); W(-20 - i); W(i - 1); }
    CHECK(TitleImages_ToNative(g_MemcardImageBundle, BYTES - start, presets), 1);
    g_MemcardImageNodePool[0].next = NULL; g_MemcardFreeImageNodes = &g_MemcardImageNodePool[0];
    g_MemcardPendingNodeTail = NULL;
    MemcardImageNode *node = MenuCard_CreateImageNode(3);
    CHECK(node->x, 103); CHECK(node->y, -23); CHECK(node->parameter, 2); CHECK(node->width, 4); CHECK(node->height, 2);
    static _Alignas(4) u8 out[64]; memset(out, 0, sizeof(out));
    node->intensity = 0x100; MenuCard_BlendImage(node, out, 1, 4);
    CHECK(memcmp(out, (u8 *)node->image + 20, 12), 0); CHECK(memcmp(out + 16, (u8 *)node->image + 32, 12), 0);
    CHECK(out[0], 48); CHECK(out[12], 0);
    MenuCard_DimBackground((u32 *)out);
    for (int i = 0; i < 8; ++i) { CHECK(out[i * 2], 0x66); CHECK(out[i * 2 + 1], 0x04); }
    TimFile *logo = (TimFile *)(g_MemcardImageBundle + g_MemcardImageOffsets[8]);
    CHECK(Asset_GetTimClutRect(logo)->y, 480); CHECK(Asset_GetTimImageRect(logo)->w, 6);
}

/* The screen behind the save menu is read back, dimmed and put back. */
static void SaveFade(void) {
    static u8 before[512], after[512];
    before[0] = 0x5F; before[1] = 0xD1; /* red 31, green 10, blue 20 and the top bit */
    before[4] = 0x01;
    memset(after, 0x77, sizeof(after));
    g_GameState.save_background_source = (void *)before; g_GameState.save_background_destination = (void *)after;
    g_MenuSaveBgFadeHeight = 1; g_MenuSaveBgFadeLutLen = 2; g_MenuSaveBgFadeLut[0] = 128;
    g_MenuSaveBgFadeIndex = 0; g_MenuSaveBgFadeStep = 0; g_MenuSaveBgFadeTint = 0;
    Menu_SaveBgApplyFadeStep();
    CHECK(after[0], 0xAF); CHECK(after[1], 0xA8); CHECK(after[2], 0); CHECK(after[4], 0); CHECK(after[511], 0);
}

static void Damaged(void) {
#if PE1_BIG_ENDIAN
    static const struct { u16 at; u32 value; } damage[] = {
        {0, 0x11}, {8, 11}, {8, 0x7FFFFFF0}, {8, 46}, {8, 40}, {16, 0xFFFFFFFF}, {52, 0x7FFFFFF0}, {60, 0x00050008},
    };
    for (size_t i = 0; i < sizeof(damage) / sizeof(*damage); ++i) {
        size_t size = 8 + 44 + 12 + 64;
        u8 *copy = malloc(size + 4); /* exact, for a memory checker */
        At(0); Tim(8, 0, 8, 4, 0); At(damage[i].at); W(damage[i].value);
        memcpy(copy, s_File, size);
        CHECK(TimImage_ToNative(copy, size) ? i : 0xBAD, 0xBAD);
        At(0); W(4); Tim(8, 0, 8, 4, 0); At(4 + damage[i].at); W(damage[i].value);
        memcpy(copy, s_File, size + 4);
        CHECK(TimTable_ToNative(copy, size + 4) ? i : 0xBAD, 0xBAD);
        free(copy);
    }
    At(0); W(0x7FFFFFFC); CHECK(TimTable_ToNative(s_File, 64), 0);
    At(0); W(0xFFFFFFFF); CHECK(TitleImages_ToNative(s_File, 64, 0), 0);
    At(0); W(0); CHECK(TitleImages_ToNative(s_File, 64, 60), 0);
#endif
}

void Test_Pictures(void) {
    u16 sectors[81];
    memcpy(sectors, g_PeImageSectorTable, sizeof(sectors));
    for (int i = 71; i <= 75; ++i) g_PeImageSectorTable[i + 1] = g_PeImageSectorTable[i] + 0x14000 / 2048;
    s_Active = 1;
    SingleTim(); ImageList(); Boot(); Credits(); Movie(); Title(); SaveFade(); Damaged();
    s_Active = 0;
    memcpy(g_PeImageSectorTable, sectors, sizeof(sectors));
}
