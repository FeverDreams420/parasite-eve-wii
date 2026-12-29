// Sound: the software SPU's 44.1 kHz output, resampled to the 48 kHz of the
// audio interface. Threads, lock and playback are in wii_audio_out.c.
#include <psyz.h>
#include <math.h>
#include <string.h>
#include "../internal.h"
#include "wii.h"

// 44100 : 48000 = 147 : 160. One windowed-sinc filter per output phase.
#define STEP 147
#define PHASES 160
#define TAPS 16
#define PULL_FRAMES 64

static short filter[PHASES][TAPS];
static short history[TAPS - 1 + PULL_FRAMES][2]; // oldest first
static int position, phase; // of the next output frame, in history

static int is_audio_init;
static volatile int is_paused;
static volatile unsigned output_volume = 100;
static PsyzAudioCaptureCallback capture_callback;
static void* capture_userdata;

void Wii_ResamplerInit(void) {
    const double pi = 3.14159265358979323846, cutoff = 0.93;
    for (int p = 0; p < PHASES; p++) {
        double weight[TAPS], sum = 0;
        for (int t = 0; t < TAPS; t++) {
            double x = t - (TAPS / 2 - 1) - (double)p / PHASES;
            double w = 2 * pi * (x / TAPS);
            double window = 0.42 + 0.5 * cos(w) + 0.08 * cos(2 * w);
            weight[t] =
                window * (x == 0 ? cutoff : sin(pi * cutoff * x) / (pi * x));
            sum += weight[t];
        }
        for (int t = 0; t < TAPS; t++) {
            filter[p][t] = (short)floor(weight[t] / sum * 16384 + 0.5);
        }
    }
    memset(history, 0, sizeof(history));
    position = PULL_FRAMES;
    phase = 0;
}

static short Clamp16(int v) { return v < -32768 ? -32768 : v > 32767 ? 32767 : v; }

// Interleaved stereo at 48 kHz; pull gives `frames` more at 44.1 kHz.
void Wii_Resample(
    short* out, int frames, void (*pull)(short* samples, int frames)) {
    for (; frames; frames--, out += 2) {
        if (position >= PULL_FRAMES) {
            memmove(history, history[PULL_FRAMES], sizeof(short) * 2 * (TAPS - 1));
            pull(history[TAPS - 1], PULL_FRAMES);
            position -= PULL_FRAMES;
        }
        const short* in = history[position];
        const short* weight = filter[phase];
        int left = 8192, right = 8192;
        for (int t = 0; t < TAPS; t++) {
            left += weight[t] * in[t * 2];
            right += weight[t] * in[t * 2 + 1];
        }
        out[0] = Clamp16(left >> 14);
        out[1] = Clamp16(right >> 14);
        phase += STEP;
        if (phase >= PHASES) {
            phase -= PHASES;
            position++;
        }
    }
}

// On the audio thread. The lock is held for one short block at a time, so
// that the sequencer's register writes land close to when they were made.
static void PullMix(short* samples, int frames) {
    Psyz_AudioLock();
    if (is_paused) {
        memset(samples, 0, sizeof(short) * 2 * frames);
    } else {
        Psyz_SpuPullSamples(samples, frames);
        if (capture_callback) {
            capture_callback(samples, frames, capture_userdata);
        }
    }
    Psyz_AudioUnlock();
}

static void FillOutput(short* out, int frames) {
    int volume = (int)output_volume;
    Wii_Resample(out, frames, PullMix);
    if (volume != 100) {
        for (int i = 0; i < frames * 2; i++) {
            out[i] = (short)(out[i] * volume / 100);
        }
    }
}

int Psyz_AudioInit(void) {
    if (is_audio_init) {
        return 0;
    }
    Psyz_SpuInit();
    Wii_ResamplerInit();
    if (Wii_AudioStart(FillOutput) < 0) {
        return -1;
    }
    is_audio_init = 1;
    return 0;
}

void Psyz_AudioDestroy(void) {
    if (is_audio_init) {
        Wii_AudioStop();
    }
    is_audio_init = 0;
    capture_callback = NULL;
}

void Psyz_AudioSetCaptureCallback(PsyzAudioCaptureCallback cb, void* userdata) {
    Psyz_AudioLock();
    capture_callback = cb;
    capture_userdata = userdata;
    Psyz_AudioUnlock();
}

// Playback and root counters run independently of the calling thread.
int Psyz_AudioWaitForTimer(void) { return 0; }
void Psyz_AudioPause(void) { is_paused = 1; }
void Psyz_AudioUnpause(void) { is_paused = 0; }
int Psyz_AudioIsPaused(void) { return !is_audio_init || is_paused; }
int Psyz_AudioSetOutputVolume(unsigned percent) {
    if (percent > 100) {
        return -1;
    }
    output_volume = percent;
    return 0;
}
unsigned Psyz_AudioGetOutputVolume(void) { return output_volume; }
void Psyz_AudioLock(void) { Wii_AudioLock(); }
void Psyz_AudioUnlock(void) { Wii_AudioUnlock(); }
