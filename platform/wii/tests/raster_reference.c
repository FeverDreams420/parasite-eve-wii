/* PsyZ's reference renderer, built without SDL. */
#include <math.h>
#define SDL_floor floor
#define SDL_ceil ceil
#define SDL_min(a, b) ((a) < (b) ? (a) : (b))
#define SDL_max(a, b) ((a) > (b) ? (a) : (b))
#define RECT PS1_RECT /* the name rasterizer.h uses */
#include "../../../third_party/psyz/psyz/src/platform/sdl3_software.c"
