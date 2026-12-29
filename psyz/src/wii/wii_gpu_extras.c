// Desktop rendering extras (HD art, widescreen, interpolation, keyboard) that
// the Wii does not have. Queries say "off" and loads say "not available", so
// the game takes its original PS1 path.
#include <psyz.h>
#include <psyz/overlay_sdl3.h>

int Psyz_VideoSetInternalResolution(unsigned multiplier) { return multiplier == 1 ? 0 : -1; }
unsigned Psyz_VideoGetInternalResolution(void) { return 1; }
int Psyz_VideoGetGeometryCorrection(void) { return 0; }
int Psyz_VideoGetAntialiasing(void) { return 0; }
int Psyz_VideoGetModelFiltering(void) { return 0; }
int Psyz_VideoGetDynamicLighting(void) { return 0; }

int Psyz_VideoGetWidescreen(void) { return 0; }
void Psyz_VideoSetWidescreenPicture(int buffer_y, int left, int right) {
    (void)buffer_y; (void)left; (void)right;
}
void Psyz_VideoSetWidescreenPictureShifted(
    int buffer_y, int left, int right, float dx, float dy, int camera_x) {
    (void)buffer_y; (void)left; (void)right; (void)dx; (void)dy; (void)camera_x;
}
void Psyz_VideoSetWidescreenCentred(int enabled) { (void)enabled; }
void Psyz_VideoSetWidescreenField(int enabled) { (void)enabled; }

int Psyz_VideoSetRgb24Backdrop(
    const char* filename, const unsigned char* reference, int width, int height,
    int top, int bottom) {
    (void)filename; (void)reference; (void)width; (void)height; (void)top; (void)bottom;
    return 0;
}
int Psyz_VideoSetMovieFrame(int page_y, const char* filename) {
    (void)page_y; (void)filename;
    return 0;
}
int Psyz_VideoPrefetchMovieFrame(const char* filename) { (void)filename; return 0; }

int Psyz_GpuLoadSpriteAtlas(uint64_t key, const char* filename) {
    (void)key; (void)filename;
    return 0;
}
void Psyz_GpuResetSpriteAtlases(void) {}
int Psyz_GpuGetSpriteAtlasesEnabled(void) { return 0; }
void Psyz_GpuSelectSpriteAtlas(uint64_t key, unsigned int cell) { (void)key; (void)cell; }

int Psyz_GpuGetFrameInterpolation(void) { return 0; }
void Psyz_GpuResetInterpolation(void) {}
void Psyz_GpuClearInterpolationPackets(void) {}
void Psyz_GpuBeginInterpolationFrame(void) {}
void Psyz_GpuPrepareInterpolatedPresent(int next_y) { (void)next_y; }
void Psyz_GpuSetInterpolationCamera(int x, int y) { (void)x; (void)y; }
void Psyz_GpuRegisterInterpolationPair(const void* a, const void* b) { (void)a; (void)b; }
void Psyz_GpuEnsureInterpolationPair(const void* a, const void* b) { (void)a; (void)b; }
void Psyz_GpuRegisterInterpolationBackgroundPair(const void* a, const void* b) { (void)a; (void)b; }
void Psyz_GpuEnsureInterpolationBackgroundPair(const void* a, const void* b) { (void)a; (void)b; }
void Psyz_GpuCopyInterpolationPacket(const void* from, const void* to) { (void)from; (void)to; }

int Psyz_GetKeyboardBinding_SDL3(unsigned button) { (void)button; return SDL_SCANCODE_UNKNOWN; }
int Psyz_SetKeyboardBinding_SDL3(unsigned button, SDL_Scancode key) { (void)button; (void)key; return 0; }
PsyzOverlayEventCB_SDL3 Psyz_OverlayEvent_SDL3(PsyzOverlayEventCB_SDL3 cb) { (void)cb; return NULL; }
