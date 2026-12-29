// Host primitives (../psyz/os.h) and start-up on libogc.
// libogc's u32/s32 are based on long and PsyZ's on int, so no file in this
// folder may include both sets of headers.
#include <fat.h>
#include <fcntl.h>
#include <gccore.h>
#include <math.h>
#include <ogc/cond.h>
#include <ogc/lwp.h>
#include <ogc/lwp_watchdog.h>
#include <ogc/machine/processor.h>
#include <ogc/mutex.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <sys/iosupport.h>
#include <wiiuse/wpad.h>
#include "../psyz/os.h"
#include "wii.h"

// The game's main thread runs at 64 (LWP_PRIO_IDLE 0, highest 127).
#define IRQ_THREAD_PRIORITY 80
#define IRQ_THREAD_STACK 0x8000

#define POINTER_W 640
#define POINTER_H 480
#define POINTER_LOST 30 // reads without the sensor bar until the Remote is held sideways again

static GXRModeObj* video_mode;
static void* console_fb;
static volatile int quit_requested;
static volatile u32 retrace_count;

static void OnRetrace(u32 count) { retrace_count = count; }

static void OnReset(u32 irq, void* ctx) {
    (void)irq;
    (void)ctx;
    quit_requested = 1;
}

static void OnPower(void) { quit_requested = 1; }
static void OnRemotePower(s32 channel) { (void)channel; quit_requested = 1; }

static const devoptab_t *console_device, *report_device;
static devoptab_t both_devices;

static ssize_t WriteBoth(struct _reent* r, void* fd, const char* text, size_t size) {
    Wii_LogText(text, (int)size); // first: the report changes the line end
    report_device->write_r(r, fd, text, size);
    return console_device->write_r(r, fd, text, size);
}

int Wii_PlatformInit(void) {
    VIDEO_Init();
    PAD_Init();
    WPAD_Init();
    WPAD_SetDataFormat(WPAD_CHAN_0, WPAD_FMT_BTNS_ACC_IR);
    WPAD_SetVRes(WPAD_CHAN_0, POINTER_W, POINTER_H);
    WPAD_SetPowerButtonCallback(OnRemotePower);
    SYS_SetResetCallback(OnReset);
    SYS_SetPowerCallback(OnPower);

    // A text console for the log, until the game shows its first picture.
    video_mode = VIDEO_GetPreferredMode(NULL);
    console_fb = MEM_K0_TO_K1(SYS_AllocateFramebuffer(video_mode));
    console_init(console_fb, 20, 20, video_mode->fbWidth, video_mode->xfbHeight,
                 video_mode->fbWidth * VI_DISPLAY_PIX_SZ);
    VIDEO_SetPostRetraceCallback(OnRetrace);
    VIDEO_Configure(video_mode);
    VIDEO_SetNextFramebuffer(console_fb);
    VIDEO_SetBlack(FALSE);
    VIDEO_Flush();
    VIDEO_WaitVSync();
    if (video_mode->viTVMode & VI_NON_INTERLACE) {
        VIDEO_WaitVSync();
    }
    Wii_VideoInit(video_mode, console_fb);
    // Also to Dolphin's log (OSReport), where long output can be read back.
    console_device = devoptab_list[STD_OUT];
    SYS_STDIO_Report(true);
    report_device = devoptab_list[STD_OUT];
    both_devices = *console_device;
    both_devices.write_r = WriteBoth;
    devoptab_list[STD_OUT] = devoptab_list[STD_ERR] = &both_devices;
    return fatInitDefault();
}

// Called by the compiler's checks when a function has written past a local buffer.
uintptr_t __stack_chk_guard = 0x5AFE00C5;
void __stack_chk_fail(void) {
    printf("Stopped: memory overwritten in the function at %p\n", __builtin_return_address(0));
    Wii_Halt();
    exit(1);
}

int Psyz_QuitRequested(void) { return quit_requested; }

void Wii_Halt(void) {
    Wii_LogClose();
    Wii_ShowConsole();
    printf("\nPress START, HOME or RESET to exit\n");
    while (!quit_requested) {
        PAD_ScanPads();
        WPAD_ScanPads();
        if (PAD_ButtonsDown(0) & PAD_BUTTON_START ||
            WPAD_ButtonsDown(0) & (WPAD_BUTTON_HOME | WPAD_CLASSIC_BUTTON_HOME)) {
            break;
        }
        VIDEO_WaitVSync();
    }
    exit(0);
}

unsigned Wii_VBlankCount(void) { return retrace_count; }

void Wii_WaitVBlank(void) { VIDEO_WaitVSync(); }

typedef struct {
    u32 remote;
    unsigned pad;
} ButtonMap;

// Held sideways, with the D-pad under the left thumb.
static const ButtonMap sideways_map[] = {
    {WPAD_BUTTON_RIGHT, WII_PAD_UP}, {WPAD_BUTTON_LEFT, WII_PAD_DOWN},
    {WPAD_BUTTON_UP, WII_PAD_LEFT},  {WPAD_BUTTON_DOWN, WII_PAD_RIGHT},
    {WPAD_BUTTON_2, WII_PAD_A},      {WPAD_BUTTON_1, WII_PAD_B},
    {WPAD_BUTTON_A, WII_PAD_Y},      {WPAD_BUTTON_B, WII_PAD_X},
    {WPAD_BUTTON_PLUS, WII_PAD_START}, {WPAD_BUTTON_MINUS, WII_PAD_Z},
    {WPAD_BUTTON_HOME, WII_PAD_HOME}, {0, 0}};
// A Remote alone, pointed at a menu.
static const ButtonMap pointing_map[] = {
    {WPAD_BUTTON_UP, WII_PAD_UP},     {WPAD_BUTTON_DOWN, WII_PAD_DOWN},
    {WPAD_BUTTON_LEFT, WII_PAD_LEFT}, {WPAD_BUTTON_RIGHT, WII_PAD_RIGHT},
    {WPAD_BUTTON_A, WII_PAD_A},       {WPAD_BUTTON_B, WII_PAD_B},
    {WPAD_BUTTON_1, WII_PAD_Y},       {WPAD_BUTTON_2, WII_PAD_X},
    {WPAD_BUTTON_PLUS, WII_PAD_START}, {WPAD_BUTTON_MINUS, WII_PAD_Z},
    {WPAD_BUTTON_HOME, WII_PAD_HOME}, {0, 0}};
static const ButtonMap nunchuk_map[] = {
    {WPAD_BUTTON_UP, WII_PAD_UP},     {WPAD_BUTTON_DOWN, WII_PAD_DOWN},
    {WPAD_BUTTON_LEFT, WII_PAD_LEFT}, {WPAD_BUTTON_RIGHT, WII_PAD_RIGHT},
    {WPAD_BUTTON_A, WII_PAD_A},       {WPAD_BUTTON_B, WII_PAD_B},
    {WPAD_NUNCHUK_BUTTON_C, WII_PAD_Y}, {WPAD_NUNCHUK_BUTTON_Z, WII_PAD_X},
    {WPAD_BUTTON_1, WII_PAD_L},       {WPAD_BUTTON_2, WII_PAD_R},
    {WPAD_BUTTON_PLUS, WII_PAD_START}, {WPAD_BUTTON_MINUS, WII_PAD_Z},
    {WPAD_BUTTON_HOME, WII_PAD_HOME}, {0, 0}};
// The four round buttons by place, as on a PS1 pad.
static const ButtonMap classic_map[] = {
    {WPAD_CLASSIC_BUTTON_UP, WII_PAD_UP},
    {WPAD_CLASSIC_BUTTON_DOWN, WII_PAD_DOWN},
    {WPAD_CLASSIC_BUTTON_LEFT, WII_PAD_LEFT},
    {WPAD_CLASSIC_BUTTON_RIGHT, WII_PAD_RIGHT},
    {WPAD_CLASSIC_BUTTON_B, WII_PAD_A},
    {WPAD_CLASSIC_BUTTON_A, WII_PAD_B},
    {WPAD_CLASSIC_BUTTON_Y, WII_PAD_X},
    {WPAD_CLASSIC_BUTTON_X, WII_PAD_Y},
    {WPAD_CLASSIC_BUTTON_FULL_L | WPAD_CLASSIC_BUTTON_ZL, WII_PAD_L},
    {WPAD_CLASSIC_BUTTON_FULL_R | WPAD_CLASSIC_BUTTON_ZR, WII_PAD_R},
    {WPAD_CLASSIC_BUTTON_PLUS, WII_PAD_START},
    {WPAD_CLASSIC_BUTTON_MINUS, WII_PAD_Z},
    {WPAD_CLASSIC_BUTTON_HOME, WII_PAD_HOME},
    {WPAD_BUTTON_HOME, WII_PAD_HOME},
    {0, 0}};

// The magnitude is not a number until the extension has been calibrated.
static void AddStick(const joystick_t* stick, int* x, int* y) {
    float size = stick->mag;
    if (size > 0.2f) {
        size = 127 * (size > 1 ? 1 : size);
        *x = (int)(size * sinf(stick->ang * (float)M_PI / 180));
        *y = (int)(size * cosf(stick->ang * (float)M_PI / 180));
    }
}

static void AddRemote(WiiPad* out, const WPADData* data) {
    static bool upright;
    static int unseen = POINTER_LOST;
    if (data->ir.valid) {
        unseen = 0;
        out->pointing = 1;
        out->point_x = data->ir.x / POINTER_W;
        out->point_y = data->ir.y / POINTER_H;
    } else if (unseen < POINTER_LOST) {
        unseen++;
    }
    if (!data->btns_h) { // a held button keeps its meaning
        upright = Wii_PointerWanted() && unseen < POINTER_LOST;
    }
    const ButtonMap* map = upright ? pointing_map : sideways_map;
    if (data->exp.type == WPAD_EXP_NUNCHUK) {
        map = nunchuk_map;
        AddStick(&data->exp.nunchuk.js, &out->stick_x, &out->stick_y);
    } else if (data->exp.type == WPAD_EXP_CLASSIC) {
        map = classic_map;
        AddStick(&data->exp.classic.ljs, &out->stick_x, &out->stick_y);
        AddStick(&data->exp.classic.rjs, &out->c_x, &out->c_y);
    }
    for (; map->remote; map++) {
        if (data->btns_h & map->remote) {
            out->buttons |= map->pad;
        }
    }
}

// A GameCube stick reaches about 90 of 127.
static int FullRange(int value) { return value * 127 / 90; }

void Wii_ReadPad(WiiPad* out) {
    PAD_ScanPads();
    out->buttons = PAD_ButtonsHeld(0);
    if ((out->buttons & (WII_PAD_Z | WII_PAD_START)) == (WII_PAD_Z | WII_PAD_START)) {
        out->buttons ^= WII_PAD_Z | WII_PAD_START | WII_PAD_HOME;
    }
    out->stick_x = FullRange(PAD_StickX(0));
    out->stick_y = FullRange(PAD_StickY(0));
    out->c_x = FullRange(PAD_SubStickX(0));
    out->c_y = FullRange(PAD_SubStickY(0));

    out->pointing = 0;
    u32 type;
    WPAD_ScanPads();
    if (WPAD_Probe(0, &type) == WPAD_ERR_NONE) {
        AddRemote(out, WPAD_Data(0));
    }
}

uint64_t Psyz_OsNowUs(void) { return ticks_to_microsecs(gettime()); }

uintptr_t Psyz_OsThreadSelf(void) { return (uintptr_t)LWP_GetSelf() + 1; }

void* Psyz_OsLockCreate(void) {
    mutex_t* lock = malloc(sizeof(*lock));
    if (lock && LWP_MutexInit(lock, false) < 0) {
        free(lock);
        lock = NULL;
    }
    return lock;
}

void Psyz_OsLock(void* lock) { LWP_MutexLock(*(mutex_t*)lock); }

void Psyz_OsUnlock(void* lock) { LWP_MutexUnlock(*(mutex_t*)lock); }

typedef struct {
    mutex_t mutex;
    cond_t cond;
    bool rung;
} Bell;

void* Psyz_OsBellCreate(void) {
    Bell* bell = calloc(1, sizeof(*bell));
    if (!bell) {
        return NULL;
    }
    if (LWP_MutexInit(&bell->mutex, false) < 0) {
        free(bell);
        return NULL;
    }
    if (LWP_CondInit(&bell->cond) < 0) {
        LWP_MutexDestroy(bell->mutex);
        free(bell);
        return NULL;
    }
    return bell;
}

void Psyz_OsBellRing(void* handle) {
    Bell* bell = handle;
    LWP_MutexLock(bell->mutex);
    bell->rung = true;
    LWP_CondSignal(bell->cond);
    LWP_MutexUnlock(bell->mutex);
}

void Psyz_OsBellWait(void* handle, uint32_t timeout_us) {
    Bell* bell = handle;
    LWP_MutexLock(bell->mutex);
    if (timeout_us == PSYZ_OS_FOREVER) {
        while (!bell->rung) {
            LWP_CondWait(bell->cond, bell->mutex);
        }
    } else if (!bell->rung && timeout_us) {
        struct timespec span = {
            .tv_sec = timeout_us / 1000000,
            .tv_nsec = (long)(timeout_us % 1000000) * 1000,
        };
        LWP_CondTimedWait(bell->cond, bell->mutex, &span);
    }
    bell->rung = false;
    LWP_MutexUnlock(bell->mutex);
}

static void* ThreadEntry(void* fn) {
    ((void (*)(void))fn)();
    return NULL;
}

int Psyz_OsThreadStart(void (*fn)(void), const char* name) {
    lwp_t thread;
    (void)name;
    return LWP_CreateThread(&thread, ThreadEntry, (void*)fn, NULL,
                            IRQ_THREAD_STACK, IRQ_THREAD_PRIORITY) < 0
               ? -1
               : 0;
}

// The CPU has no 64-bit atomic access and devkitPPC ships no libatomic. There
// is one core, so masking interrupts is enough.
unsigned long long __atomic_load_8(const volatile void* ptr, int order) {
    u32 level;
    (void)order;
    _CPU_ISR_Disable(level);
    unsigned long long value = *(const volatile unsigned long long*)ptr;
    _CPU_ISR_Restore(level);
    return value;
}

void __atomic_store_8(
    volatile void* ptr, unsigned long long value, int order) {
    u32 level;
    (void)order;
    _CPU_ISR_Disable(level);
    *(volatile unsigned long long*)ptr = value;
    _CPU_ISR_Restore(level);
}

// Missing from newlib on this target.
int creat(const char* path, mode_t mode) {
    return open(path, O_WRONLY | O_CREAT | O_TRUNC, mode);
}
