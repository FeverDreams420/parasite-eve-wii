// log.txt beside the disc image: everything printed, and how fast each place ran.
// Text is collected in memory and written between frames, a few seconds apart at most.
#include <gccore.h>
#include <ogc/lwp_watchdog.h>
#include <ogc/machine/processor.h>
#include <stdio.h>
#include <string.h>
#include "wii.h"

#define PENDING 16384
#define WRITE_EVERY_MS 5000
#define SUMMARY_EVERY_MS 60000
#define LONG_FRAME_US 150000
#define MAX_BYTES (1024 * 1024) // of one session

static char pending[PENDING];
static unsigned pending_size, lost, written;
static char log_path[128];
static u64 start_time, last_write, place_time;
static unsigned place, frames, late_at_start;
static unsigned long long work_us;
static unsigned longest_us;

static unsigned MsSince(u64 time) { return (unsigned)ticks_to_millisecs(gettime() - time); }

// From any thread.
void Wii_LogText(const char* text, int size) {
    u32 level;
    if (!log_path[0] || size <= 0) {
        return;
    }
    _CPU_ISR_Disable(level);
    if (pending_size + size <= PENDING) {
        memcpy(pending + pending_size, text, size);
        pending_size += size;
    } else {
        lost += size;
    }
    _CPU_ISR_Restore(level);
}

static void Line(const char* text) {
    char line[200];
    unsigned seconds = MsSince(start_time) / 1000;
    int size = snprintf(line, sizeof(line), "%u:%02u %s\n", seconds / 60, seconds % 60, text);
    Wii_LogText(line, size < (int)sizeof(line) ? size : (int)sizeof(line) - 1);
}

void Wii_LogWrite(void) {
    static char out[PENDING];
    u32 level;
    _CPU_ISR_Disable(level);
    unsigned size = pending_size, missing = lost;
    memcpy(out, pending, size);
    pending_size = lost = 0;
    _CPU_ISR_Restore(level);
    last_write = gettime();
    if (!size || written > MAX_BYTES) {
        return;
    }
    FILE* file = fopen(log_path, "a");
    if (file) {
        fwrite(out, 1, size, file);
        if (missing) {
            fprintf(file, "(%u bytes missing)\n", missing);
        }
        fclose(file);
        written += size;
    }
}

void Wii_LogOpen(const char* folder) {
    char path[sizeof(log_path)], old[sizeof(log_path)];
    snprintf(path, sizeof(path), "%s/log.txt", folder);
    snprintf(old, sizeof(old), "%s/log-before.txt", folder);
    remove(old);
    rename(path, old);
    start_time = last_write = place_time = gettime();
    strcpy(log_path, path);
}

static void Summary(void) {
    WiiAudioStats sound;
    char text[160];
    unsigned ms = MsSince(place_time);
    Wii_AudioStats(&sound);
    if (frames && ms) {
        snprintf(text, sizeof(text),
                 "scene %08X: %u s, %u.%u frames/s, work %u ms, longest %u ms, sound gaps %u",
                 place, ms / 1000, frames * 1000 / ms, frames * 10000 / ms % 10,
                 (unsigned)(work_us / frames / 1000), longest_us / 1000,
                 sound.late_blocks - late_at_start);
        Line(text);
    }
    frames = longest_us = 0;
    work_us = 0;
    late_at_start = sound.late_blocks;
    place_time = gettime();
}

void Wii_LogPlace(unsigned scene) {
    if (scene != place) {
        char text[40];
        Summary();
        place = scene;
        snprintf(text, sizeof(text), "scene %08X entered", scene);
        Line(text);
        Wii_LogWrite(); // now, so that a crash shows where
    }
}

void Wii_LogFrame(unsigned us) {
    if (!log_path[0]) {
        return;
    }
    if (us > 500) { // not a further wait for the same frame
        frames++;
        work_us += us;
        longest_us = us > longest_us ? us : longest_us;
        if (us > LONG_FRAME_US) {
            char text[60];
            snprintf(text, sizeof(text), "scene %08X: a pause of %u ms", place, us / 1000);
            Line(text);
        }
    }
    if (MsSince(place_time) > SUMMARY_EVERY_MS) {
        Summary();
    }
    if (pending_size && MsSince(last_write) > WRITE_EVERY_MS) {
        Wii_LogWrite();
    }
}

void Wii_LogClose(void) {
    Summary();
    Wii_LogWrite();
}
