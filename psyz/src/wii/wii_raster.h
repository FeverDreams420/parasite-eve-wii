// Software renderer, shared by wii_raster.c and wii_gpu.c.
#ifndef PSYZ_WII_RASTER_H
#define PSYZ_WII_RASTER_H
#include "../internal.h"

// PS1 video memory in PS1 byte order: rows of little-endian halfwords, exactly
// as uploaded from disc.
extern unsigned char wii_vram[VRAM_H][VRAM_W * 2];

#endif
