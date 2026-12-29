// Display side of the PS1 GPU: which part of video memory is on screen, and when.
// Drawing is in wii_raster.c, the Wii's own video hardware in wii_video.c.
#include <psyz.h>
#include <psyz/log.h>
#include <libgpu.h>
#include <stdbool.h>
#include <stdlib.h>
#include <string.h>
#include "../draw.h"
#include "../internal.h"
#include "../psyz/os.h"
#include "wii.h"
#include "wii_raster.h"

static uint64_t last_vsync_us;
static unsigned boot_vcount;
static bool is_init;
static unsigned long long frames;
static bool display_on, display_rgb24, display_double_height;
static int display_x, display_y, display_w = 256, display_lines = 240;
static PsyzVsyncMode vsync_mode;
static PsyzDitherMode dither_mode;
static PsyzAspectMode aspect_mode;
static unsigned game_speed = 1;

static void Init(void) {
    if (!is_init) {
        is_init = true;
        boot_vcount = Wii_VBlankCount();
        last_vsync_us = Psyz_OsNowUs();
    }
}

static int DisplayHeight(void) { return display_lines * (display_double_height ? 2 : 1); }

static void Present(void) {
    if (display_on) {
        Wii_ShowPicture(&wii_vram[0][0], display_x, display_y, display_w,
                        DisplayHeight(), display_rgb24);
    } else {
        Wii_ShowPicture(NULL, 0, 0, 0, 0, 0);
    }
}

int Psyz_VideoVSync(int mode) {
    Init();
    if (mode < 0) {
        return (int)(Wii_VBlankCount() - boot_vcount);
    }
    // a line is approximated as 64 us
    int lines = (int)(((Psyz_OsNowUs() - last_vsync_us) >> 6) & 0xFFFF);
    if (mode == 0) {
        Wii_LogFrame((unsigned)(Psyz_OsNowUs() - last_vsync_us));
        Present();
        Wii_WaitVBlank();
        boot_vcount += (unsigned)Wii_RunMenu(); // the game does not see that time
        frames++;
        last_vsync_us = Psyz_OsNowUs();
    }
    return lines;
}

void Draw_DisplayEnable(unsigned int on) { display_on = on != 0; }
void Draw_DisplayArea(unsigned int x, unsigned int y) {
    display_x = (int)x;
    display_y = (int)y;
}
void Draw_DisplayHorizontalRange(unsigned int start, unsigned int end) {
    (void)start; (void)end; // the width comes from the mode
}
void Draw_DisplayVerticalRange(unsigned int start, unsigned int end) {
    display_lines = end > start ? (int)(end - start) : 0;
}
void Draw_SetDisplayMode(DisplayMode* mode) {
    static const short widths[] = {256, 320, 512, 640};
    display_w = mode->horizontal_resolution_368 ? 368 : widths[mode->horizontal_resolution];
    display_double_height = mode->vertical_resolution;
    display_rgb24 = mode->rgb24;
}
void Draw_PutDispEnv(DISPENV* disp) { (void)disp; }

void Psyz_SetTitle(const char* str) { (void)str; }
const char* Psyz_VideoInitError(void) { return ""; }
int Psyz_VideoSetVsyncMode(PsyzVsyncMode mode) { return vsync_mode = mode, 0; }
PsyzVsyncMode Psyz_VideoGetVsyncMode(void) { return vsync_mode; }
int Psyz_VideoSetDitheringMode(PsyzDitherMode mode) { return dither_mode = mode, 0; }
PsyzDitherMode Psyz_VideoGetDitheringMode(void) { return dither_mode; }
int Psyz_VideoSetAspectMode(PsyzAspectMode mode) { return aspect_mode = mode, 0; }
PsyzAspectMode Psyz_VideoGetAspectMode(void) { return aspect_mode; }
PsyzSize Psyz_VideoGetDisplaySize(void) { return (PsyzSize){display_w, DisplayHeight()}; }
void Psyz_VideoSetDrawArea(PsyzRect rect) { (void)rect; }
int Psyz_VideoSetSpeed(unsigned speed) {
    if (!speed || speed > PSYZ_SPEED_MAX) {
        return -1;
    }
    game_speed = speed;
    return 0;
}
unsigned Psyz_VideoGetSpeed(void) { return game_speed; }
int Psyz_VideoStats(PsyzVideoStats* stats) {
    if (!stats) {
        return -1;
    }
    memset(stats, 0, sizeof(*stats));
    stats->target_frame_time_us = 1000000.0 / 60.0;
    stats->total_frames = frames;
    stats->using_driver_vsync = 1;
    return 0;
}
unsigned char* Psyz_VideoAllocCapturedFrame(int* w, int* h) {
    if (w) *w = 0;
    if (h) *h = 0;
    return NULL;
}
unsigned char* Psyz_VideoAllocRenderedFrame(int* w, int* h) {
    return Psyz_VideoAllocCapturedFrame(w, h);
}
unsigned char* Psyz_VideoAllocVramDump(int* w, int* h) {
    unsigned char* out = malloc(VRAM_W * VRAM_H * 3);
    if (!out) {
        return NULL;
    }
    for (int i = 0; i < VRAM_W * VRAM_H; i++) {
        const u8* texel = &wii_vram[0][0] + i * 2;
        unsigned color = texel[0] | texel[1] << 8;
        for (int c = 0; c < 3; c++) {
            unsigned v = color >> (c * 5) & 31;
            out[i * 3 + c] = (unsigned char)(v << 3 | v >> 2);
        }
    }
    if (w) *w = VRAM_W;
    if (h) *h = VRAM_H;
    return out;
}
