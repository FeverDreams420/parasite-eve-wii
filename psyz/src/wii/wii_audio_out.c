// Audio thread, lock and playback on libogc's audio interface (see wii_os.c
// about the headers).
#include <gccore.h>
#include <ogc/lwp.h>
#include <ogc/lwp_watchdog.h>
#include <ogc/machine/processor.h>
#include <ogc/mutex.h>
#include <ogc/semaphore.h>
#include <stdlib.h>
#include <string.h>
#include "wii.h"

#define FRAMES 256 // 5.3 ms at 48 kHz
#define BUFFERS 10 // mixed ahead (53 ms), to cover slow disc image reads
#define BUFFER_BYTES (FRAMES * 2 * sizeof(short))
// Above the game (64), below the thread that runs PS1 interrupts (80).
#define PRIORITY 72
#define STACK 0x10000

static short buffer[BUFFERS][FRAMES * 2] ATTRIBUTE_ALIGN(32);
static short silence[FRAMES * 2] ATTRIBUTE_ALIGN(32);
static void (*fill_output)(short* out, int frames);
static volatile unsigned filled; // buffers handed over for playback so far
static unsigned next_buffer;     // to start after the one that is playing
static int current_is_ours, next_is_ours;
static sem_t free_buffers;
static lwp_t thread = LWP_THREAD_NULL;
static volatile int stop_requested;
static WiiAudioStats stats;

// The interface takes the next address when it starts a block, and interrupts.
static void OnBlockStart(void) {
    if (current_is_ours) { // it has just finished
        LWP_SemPost(free_buffers);
    }
    current_is_ours = next_is_ours;
    next_is_ours = next_buffer != filled;
    if (next_is_ours) {
        AUDIO_InitDMA((u32)buffer[next_buffer % BUFFERS], BUFFER_BYTES);
        next_buffer++;
    } else {
        AUDIO_InitDMA((u32)silence, BUFFER_BYTES);
        stats.late_blocks++;
    }
}

static void* AudioThread(void* arg) {
    (void)arg;
    while (LWP_SemWait(free_buffers) == 0 && !stop_requested) {
        short* out = buffer[filled % BUFFERS];
        u64 start = gettime();
        fill_output(out, FRAMES);
        DCFlushRange(out, BUFFER_BYTES);
        unsigned us = (unsigned)ticks_to_microsecs(gettime() - start);
        filled++;
        stats.blocks++;
        stats.busy_us += us;
        if (us > stats.longest_us) {
            stats.longest_us = us;
        }
    }
    return NULL;
}

int Wii_AudioStart(void (*fill)(short* out, int frames)) {
    fill_output = fill;
    filled = next_buffer = 0;
    current_is_ours = next_is_ours = 0;
    stop_requested = 0;
    memset(&stats, 0, sizeof(stats));
    memset(silence, 0, sizeof(silence));
    DCFlushRange(silence, sizeof(silence));
    if (LWP_SemInit(&free_buffers, BUFFERS, BUFFERS) < 0) {
        return -1;
    }
    if (LWP_CreateThread(&thread, AudioThread, NULL, NULL, STACK, PRIORITY) < 0) {
        LWP_SemDestroy(free_buffers);
        return -1;
    }
    AUDIO_Init(NULL);
    AUDIO_SetDSPSampleRate(AI_SAMPLERATE_48KHZ);
    AUDIO_RegisterDMACallback(OnBlockStart);
    AUDIO_InitDMA((u32)silence, BUFFER_BYTES);
    AUDIO_StartDMA();
    static int stops_at_exit;
    if (!stops_at_exit) {
        stops_at_exit = atexit(Wii_AudioStop) == 0;
    }
    return 0;
}

void Wii_AudioStop(void) {
    if (thread == LWP_THREAD_NULL) {
        return;
    }
    AUDIO_StopDMA();
    AUDIO_RegisterDMACallback(NULL);
    stop_requested = 1;
    LWP_SemPost(free_buffers);
    LWP_JoinThread(thread, NULL);
    LWP_SemDestroy(free_buffers);
    thread = LWP_THREAD_NULL;
}

void Wii_AudioStats(WiiAudioStats* out) { *out = stats; }

// Recursive: the mixer, the SPU registers and the CD each take it.
static mutex_t Lock(void) {
    static mutex_t lock = LWP_MUTEX_NULL;
    if (lock == LWP_MUTEX_NULL) {
        u32 level;
        _CPU_ISR_Disable(level);
        if (lock == LWP_MUTEX_NULL) {
            LWP_MutexInit(&lock, true);
        }
        _CPU_ISR_Restore(level);
    }
    return lock;
}

void Wii_AudioLock(void) { LWP_MutexLock(Lock()); }

void Wii_AudioUnlock(void) { LWP_MutexUnlock(Lock()); }
