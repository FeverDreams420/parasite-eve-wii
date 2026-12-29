/* The small part of the SDL3 API the game's own sources use, for the Wii build.
 * There is no SDL on this target: files go to newlib (sdl_shim.c) and window,
 * keyboard and mouse calls do nothing. Values match SDL3 where the game compares them. */
#ifndef PE_WII_SDL_H
#define PE_WII_SDL_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>

#define SDLCALL
typedef int8_t Sint8; typedef uint8_t Uint8;
typedef int16_t Sint16; typedef uint16_t Uint16;
typedef int32_t Sint32; typedef uint32_t Uint32;
typedef int64_t Sint64; typedef uint64_t Uint64;

/* stdinc */
#define SDL_malloc malloc
#define SDL_calloc calloc
#define SDL_realloc realloc
#define SDL_free free
#define SDL_qsort qsort
#define SDL_strlen strlen
#define SDL_getenv getenv
size_t SDL_strlcpy(char *dst, const char *src, size_t size);
typedef struct SDL_Environment SDL_Environment;
static inline SDL_Environment *SDL_GetEnvironment(void) { return NULL; }
static inline const char *SDL_GetEnvironmentVariable(SDL_Environment *env, const char *name) {
    (void)env;
    return getenv(name);
}

/* log, error, time */
void SDL_Log(const char *format, ...) __attribute__((format(printf, 1, 2)));
const char *SDL_GetError(void);
typedef Sint64 SDL_Time;
#define SDL_NS_PER_SECOND 1000000000LL
typedef struct SDL_DateTime {
    int year, month, day, hour, minute, second, nanosecond, day_of_week, utc_offset;
} SDL_DateTime;
bool SDL_GetCurrentTime(SDL_Time *ticks);
bool SDL_TimeToDateTime(SDL_Time ticks, SDL_DateTime *date, bool local);
bool SDL_DateTimeToTime(const SDL_DateTime *date, SDL_Time *ticks);
Uint64 SDL_GetTicksNS(void);

/* files */
typedef enum SDL_PathType {
    SDL_PATHTYPE_NONE, SDL_PATHTYPE_FILE, SDL_PATHTYPE_DIRECTORY, SDL_PATHTYPE_OTHER
} SDL_PathType;
typedef struct SDL_PathInfo {
    SDL_PathType type;
    Uint64 size;
    SDL_Time create_time, modify_time, access_time;
} SDL_PathInfo;
typedef enum SDL_EnumerationResult {
    SDL_ENUM_CONTINUE, SDL_ENUM_SUCCESS, SDL_ENUM_FAILURE
} SDL_EnumerationResult;
typedef SDL_EnumerationResult (*SDL_EnumerateDirectoryCallback)(void *userdata, const char *dirname,
                                                                const char *fname);
bool SDL_GetPathInfo(const char *path, SDL_PathInfo *info);
bool SDL_EnumerateDirectory(const char *path, SDL_EnumerateDirectoryCallback callback, void *userdata);
bool SDL_CreateDirectory(const char *path);
bool SDL_RemovePath(const char *path);
bool SDL_RenamePath(const char *from, const char *to);
void *SDL_LoadFile(const char *path, size_t *size);
bool SDL_SaveFile(const char *path, const void *data, size_t size);

typedef struct SDL_IOStream SDL_IOStream;
SDL_IOStream *SDL_IOFromFile(const char *path, const char *mode);
Sint64 SDL_GetIOSize(SDL_IOStream *stream);
size_t SDL_ReadIO(SDL_IOStream *stream, void *data, size_t size);
size_t SDL_WriteIO(SDL_IOStream *stream, const void *data, size_t size);
bool SDL_FlushIO(SDL_IOStream *stream);
bool SDL_CloseIO(SDL_IOStream *stream);

/* window, keyboard and mouse: declared for the desktop input code, never delivered */
typedef struct SDL_Window SDL_Window;
typedef Uint32 SDL_WindowID;
typedef Uint32 SDL_MouseID;
typedef struct SDL_AtomicInt { int value; } SDL_AtomicInt;
#define SDL_TOUCH_MOUSEID ((SDL_MouseID)-1)
enum { SDL_BUTTON_LEFT = 1, SDL_BUTTON_MIDDLE = 2, SDL_BUTTON_RIGHT = 3 };
typedef enum SDL_MouseWheelDirection { SDL_MOUSEWHEEL_NORMAL, SDL_MOUSEWHEEL_FLIPPED } SDL_MouseWheelDirection;
typedef enum SDL_Scancode {
    SDL_SCANCODE_UNKNOWN = 0,
    SDL_SCANCODE_A = 4, SDL_SCANCODE_C = 6, SDL_SCANCODE_D = 7, SDL_SCANCODE_E = 8,
    SDL_SCANCODE_Q = 20, SDL_SCANCODE_S = 22, SDL_SCANCODE_V = 25, SDL_SCANCODE_W = 26,
    SDL_SCANCODE_X = 27, SDL_SCANCODE_Z = 29, SDL_SCANCODE_1 = 30, SDL_SCANCODE_2 = 31,
    SDL_SCANCODE_RETURN = 40, SDL_SCANCODE_TAB = 43, SDL_SCANCODE_SPACE = 44,
    SDL_SCANCODE_F1 = 58, SDL_SCANCODE_F2 = 59,
    SDL_SCANCODE_RIGHT = 79, SDL_SCANCODE_LEFT = 80, SDL_SCANCODE_DOWN = 81, SDL_SCANCODE_UP = 82,
    SDL_SCANCODE_KP_ENTER = 88, SDL_SCANCODE_LSHIFT = 225, SDL_SCANCODE_RSHIFT = 229,
    SDL_SCANCODE_COUNT = 512
} SDL_Scancode;
typedef enum SDL_EventType {
    SDL_EVENT_QUIT = 0x100, SDL_EVENT_WINDOW_FOCUS_GAINED = 0x20E, SDL_EVENT_WINDOW_FOCUS_LOST = 0x20F,
    SDL_EVENT_KEY_DOWN = 0x300, SDL_EVENT_KEY_UP = 0x301,
    SDL_EVENT_MOUSE_MOTION = 0x400, SDL_EVENT_MOUSE_BUTTON_DOWN = 0x401,
    SDL_EVENT_MOUSE_BUTTON_UP = 0x402, SDL_EVENT_MOUSE_WHEEL = 0x403,
    SDL_EVENT_GAMEPAD_AXIS_MOTION = 0x650, SDL_EVENT_GAMEPAD_BUTTON_DOWN = 0x651
} SDL_EventType;
typedef union SDL_Event {
    Uint32 type;
    struct { Uint32 type; SDL_WindowID windowID; SDL_Scancode scancode; bool down, repeat; } key;
    struct { Uint32 type; SDL_WindowID windowID; SDL_MouseID which; float x, y, xrel, yrel; } motion;
    struct { Uint32 type; SDL_WindowID windowID; SDL_MouseID which; Uint8 button; float x, y; } button;
    struct {
        Uint32 type; SDL_WindowID windowID; SDL_MouseID which;
        float x, y; SDL_MouseWheelDirection direction; float mouse_x, mouse_y; Sint32 integer_x, integer_y;
    } wheel;
    struct { Uint32 type; Uint8 axis; Sint16 value; } gaxis;
} SDL_Event;
typedef bool (*SDL_EventFilter)(void *userdata, SDL_Event *event);
typedef void (*SDL_MainThreadCallback)(void *userdata);
static inline bool SDL_AddEventWatch(SDL_EventFilter f, void *u) { (void)f; (void)u; return true; }
static inline void SDL_RemoveEventWatch(SDL_EventFilter f, void *u) { (void)f; (void)u; }
static inline SDL_Window *SDL_GetWindowFromID(SDL_WindowID id) { (void)id; return NULL; }
static inline bool SDL_GetWindowSizeInPixels(SDL_Window *w, int *x, int *y) { (void)w; (void)x; (void)y; return false; }
static inline float SDL_GetWindowPixelDensity(SDL_Window *w) { (void)w; return 1.0f; }
static inline bool SDL_ShowCursor(void) { return true; }
static inline bool SDL_HideCursor(void) { return true; }
static inline int SDL_SetAtomicInt(SDL_AtomicInt *a, int v) { int old = a->value; a->value = v; return old; }
static inline bool SDL_RunOnMainThread(SDL_MainThreadCallback f, void *u, bool wait) { (void)wait; f(u); return true; }

#endif
