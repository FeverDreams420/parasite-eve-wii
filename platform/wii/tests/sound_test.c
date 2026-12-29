/* The sound driver and the software SPU, from sound files in disc byte order to
 * samples. The files are made up here: every plain sequence opcode with small
 * random arguments, sound effects, and the global commands. The sums were taken
 * from the unchanged code built for 32-bit little-endian. A 64-bit build gives
 * others: commands 0xA8-0xAD use PS1 offsets into AkaoTrack, which holds
 * pointers. */
#include <math.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include "pe1/akao.h"
#include "pe1/akao/file_header.h"

void Akao_Tick(void);
void Spu_InitHardware(void);
int Spu_UploadSampleBlockBlocking(void *block, int wait);
int Spu_UploadStreamBlockB(unsigned bank, unsigned char *block);
int Spu_UploadStreamBlockA(unsigned bank, unsigned char *block, unsigned available);
int Spu_SetStreamModeA(void);
int Spu_SetStreamModeB(void);
int Akao_StepNoteSequencer(unsigned char *block, unsigned available);
void Spu_SetSampleTableBase(unsigned short *table);
int Akao_Cmd_10(void *file);
int Akao_Cmd_24(void *program, int id, int pan, int volume);
void Psyz_SpuInit(void);
void Psyz_SpuPullSamples(short *out, int frames);
unsigned short Psyz_SpuRead(unsigned offset);
extern AkaoStagedCommand g_AkaoCmd;
extern unsigned char g_AkaoOpcodeArgLengths[96], g_AkaoExtOpcodeArgLengths[32];

static uint32_t seed = 12345;
static unsigned Random(unsigned limit) {
    seed = seed * 1664525u + 1013904223u;
    return (seed >> 8) % limit;
}
static void Put16(uint8_t *p, unsigned v) { p[0] = v; p[1] = v >> 8; }
static void Put32(uint8_t *p, unsigned v) { Put16(p, v); Put16(p + 2, v >> 16); }

/* A tune's CD audio, and the parts of the console the driver only starts. */
size_t Psyz_CdPullSamples(short *out, size_t frames) {
    static int at;
    for (size_t i = 0; i < frames; ++i, ++at) {
        out[i * 2] = (short)(at * 37 % 4001 - 2000);
        out[i * 2 + 1] = (short)(at * 53 % 6001 - 3000);
    }
    return frames;
}
/* wii_audio.c is linked for its resampler. */
void Wii_AudioLock(void) {}
void Wii_AudioUnlock(void) {}
int Wii_AudioStart(void (*fill)(short *out, int frames)) { return 0; }
void Wii_AudioStop(void) {}
long GetRCnt(long id) { return 0; }
long SetRCnt(long id, unsigned short target, long mode) { return 1; }
long StartRCnt(long id) { return 1; }
long OpenEvent(unsigned long a, long b, long c, long (*handler)(void)) { return 1; }
long EnableEvent(unsigned long event) { return 1; }
long WaitEvent(unsigned long event) { return 1; }
void DeliverEvent(unsigned long a, unsigned long b) {}
void Psyz_KernelRaise(unsigned long a, unsigned long b) {}
int PS1_EnterCriticalSection(void) { return 1; }
void PS1_ExitCriticalSection(void) {}
int VSync(int mode) { return 0; }
static void (*dma_done)(void);
void *DMACallback(int channel, void (*callback)(void)) { dma_done = callback; return 0; }
void *InterruptCallback(int irq, void (*callback)(void)) { return 0; }
void psyz_log(int level, const char *file, unsigned line, const char *function, const char *text, ...) {}

static unsigned MakeSamples(uint8_t *file, unsigned address, unsigned first, unsigned end) {
    unsigned count = (end ? end : 256) - first, blocks = 64;
    uint8_t *record = file + 0x40, *sample = record + count * 0x40;
    memset(file, 0, 0x40);
    memcpy(file, "AKAO", 4);
    Put32(file + 0x10, address);
    Put32(file + 0x14, blocks * 16);
    Put32(file + 0x18, first);
    Put32(file + 0x1C, end);
    for (unsigned i = 0; i < count; ++i, record += 0x40) {
        unsigned start = Random(blocks / 8) * 8;
        Put32(record, address + start * 16);
        Put32(record + 4, address + (start + 4) * 16);
        static const uint8_t adsr_limit[8] = {0x30, 8, 16, 0x50, 24, 1, 1, 1};
        for (unsigned j = 0; j < 8; ++j) record[8 + j] = Random(adsr_limit[j]);
        record[13] = Random(2) * 4 + 1; record[14] = Random(4) * 2 + 1; record[15] = Random(2) * 4 + 3;
        for (unsigned j = 0; j < 12; ++j) Put32(record + 16 + j * 4, 0x800 + j * 0x90 + Random(0x700));
    }
    for (unsigned i = 0; i < blocks; ++i, sample += 16) {
        sample[0] = Random(5) << 4; sample[0] |= 3 + Random(5);
        sample[1] = i % 8 == 7 ? 3 : i % 8 == 4 ? 6 : 2;
        for (unsigned j = 2; j < 16; ++j) sample[j] = Random(256);
    }
    return sample - file;
}

static uint8_t *MakeTrack(uint8_t *p, unsigned notes, int effect) {
    uint8_t *start;
    *p++ = 0xA1; *p++ = Random(128);           /* instrument */
    *p++ = 0xA8; *p++ = 0x50 + Random(0x2F);   /* volume */
    *p++ = 0xA5; *p++ = 3 + Random(3);         /* octave */
    /* Slides of the three wobbles may only follow the opcodes that start them. */
    *p++ = 0xB4; *p++ = 2; *p++ = 4; *p++ = Random(13);
    *p++ = 0xB8; *p++ = 2; *p++ = 4; *p++ = Random(13);
    *p++ = 0xBC; *p++ = 4; *p++ = Random(13);
    if (!effect) { *p++ = 0xFC; *p++ = 0x00; *p++ = 0x00; *p++ = 0x68; } /* tempo */
    start = p;
    while (notes) {
        unsigned op = 0xA2 + Random(0xE1 - 0xA2), length, sub;
        if (Random(5) < 2) { *p++ = Random(0x84); --notes; continue; }
        if (Random(6) == 0) {
            static const uint8_t subs[] = {1, 3, 0x0E, 0x0F, 0x10, 0x12};
            sub = subs[Random(sizeof(subs))];
            length = g_AkaoExtOpcodeArgLengths[sub];
            if (!length) continue;
            *p++ = 0xFC; *p++ = sub; --length;
        } else {
            length = g_AkaoOpcodeArgLengths[op - 0xA0];
            if (!length || op == 0xA5 || op == 0xBA) continue;
            *p++ = op; --length;
        }
        while (length--) *p++ = op == 0xA8 ? 0x30 + Random(0x50) : Random(13);
    }
    if (effect) { *p++ = 0xA0; return p; }
    *p++ = 0xFC; *p++ = 0x06; /* jump back, from after the displacement */
    { int back = (int)(start - (p + 2)); *p++ = back; *p++ = back >> 8; }
    return p;
}

static void MakeTune(uint8_t *file, unsigned id, unsigned mask) {
    uint8_t *offset = file + 32, *p;
    unsigned tracks = __builtin_popcount(mask);
    memset(file, 0, 32);
    memcpy(file, "AKAO", 4);
    Put16(file + 4, id);
    Put16(file + 8, 3 + id % 4);  /* reverb type */
    Put32(file + 16, mask);
    Put32(file + 20, mask & 0x0F0F);
    Put32(file + 24, mask & 0x3333);
    p = offset + tracks * 2;
    for (unsigned i = 0; i < tracks; ++i, offset += 2) {
        Put16(offset, p - (offset + 2));
        p = MakeTrack(p, 60, 0);
    }
}

static void Command(int opcode, int a, int b, int c, int d) {
    g_AkaoCmd.opcode = opcode;
    g_AkaoCmd.arg0.value = a;
    g_AkaoCmd.arg1 = b;
    g_AkaoCmd.arg2 = c;
    g_AkaoCmd.arg3 = d;
    Akao_EnqueueStagedCommand();
}

static uint32_t sum;
static void Add(unsigned value) { sum = (sum ^ (value & 0xFFFF)) * 16777619u; }

int Test_Sound(int print) {
    static _Alignas(16) uint8_t samples[0x40 + 256 * 0x40 + 64 * 16 + 64];
    static _Alignas(16) uint8_t tune[2][0x4000], effect[8][0x400], table[0x800 + 0x2000];
    static const uint32_t expected[] = {
        0x98ADAB3E, 0x20F5B8AC, 0x6DEC40F7, 0x90C6AB20, 0x3F4DCCE8,
        0x699D4447, 0xCEB8A1DC, 0xAAABC2EF, 0x4E78364E, 0xBA58C275,
        0xF8FB98AF, 0x1D4934F7, 0xB5A532C3, 0x8DC73D6D, 0xA8E5317A,
    };
    static const uint8_t commands[] = {
        0xA0, 0xA1, 0xA2, 0xA3, 0xA4, 0xA5, 0xA8, 0xA9, 0xAA, 0xAB, 0xAC, 0xAD, 0xC0, 0xC1, 0xC2,
        0xC8, 0xC9, 0xCA, 0xD0, 0xD1, 0xD2, 0xD4, 0xD5, 0xD6, 0x80, 0x81, 0x82, 0x92};
    int failed = 0, loud = 0;
    unsigned done = 0, size;

    Psyz_SpuInit();
    Spu_InitHardware();
    MakeSamples(samples, 0x8000, 0, 0);
    if (Spu_UploadSampleBlockBlocking(samples, 1)) return printf("sound: sample block refused\n"), 1;
    MakeSamples(samples, 0x1000, 0, 16);
    if (Spu_UploadStreamBlockB(1, samples)) return printf("sound: stream block B refused\n"), 1;
    size = MakeSamples(samples, 0x1000, 0, 12);
    Spu_SetStreamModeB();
    if (Spu_UploadStreamBlockA(1, samples, size)) return printf("sound: stream block A refused\n"), 1;
    size = MakeSamples(samples, 0x1000, 32, 80);
    Spu_SetStreamModeA();
    if (Akao_StepNoteSequencer(samples, size)) return printf("sound: tune samples refused\n"), 1;
    for (unsigned i = 0; i < 12; ++i)
        for (unsigned j = 0; j < 12; ++j) Add(g_AkaoInstrumentTable[i * 20].pitch[j]);

    memset(table, 0xFF, 0x800);
    { uint8_t *p = table + 0x800;
      for (unsigned i = 0; i < 16; ++i) { Put16(table + i * 2, p - (table + 0x800)); p = MakeTrack(p, 12, 1); } }
    Spu_SetSampleTableBase((unsigned short *)table);
    for (unsigned i = 0; i < 8; ++i) {
        Put16(effect[i], 0); Put16(effect[i] + 2, 0xFFFF);
        uint8_t *p = MakeTrack(effect[i] + 4, 12, 1);
        if (i & 1) { Put16(effect[i] + 2, p - (effect[i] + 4)); MakeTrack(p, 12, 1); }
    }
    MakeTune(tune[0], 11, 0xFFFF);
    MakeTune(tune[1], 12, 0x0FFF0F);

    for (unsigned tick = 0; tick < 1500; ++tick) {
        short out[184 * 2];
        if (tick % 700 == 0) Akao_Cmd_10(tune[tick / 700 & 1]);
        /* Drawn one by one: compilers differ in the order of a call's arguments. */
        unsigned which = Random(8), bit = 1 << Random(20), pan = Random(256), volume = 64 + Random(64);
        if (tick % 90 == 40) Akao_Cmd_24(effect[which], bit, pan, volume);
        if (tick % 130 == 100) Command(0x20, which, bit, pan, volume);
        if (tick % 25 == 10) {
            int op = commands[Random(sizeof(commands))];
            Command(op, 1 + which * 7, op >= 0xA0 && op < 0xB0 ? bit : 1 + pan / 2, pan / 2, volume);
        }
        Akao_Tick();
        Psyz_SpuPullSamples(out, 184);
        for (unsigned i = 0; i < 184 * 2; ++i) { Add(out[i]); loud += out[i] > 1000 || out[i] < -1000; }
        for (unsigned i = 0; i < 0x200; i += 2) Add(Psyz_SpuRead(i));
        if (tick % 100 == 99) {
            if (print) printf("0x%08X,\n", sum);
            else if (sum != expected[done]) { printf("sound: tick %u gives %08X, not %08X\n", tick, sum, expected[done]); return 1; }
            ++done;
        }
    }
    if (loud < 20000) { printf("sound: too quiet, %d\n", loud); failed = 1; }
    if (!print) printf("sound: %u sums of 1500 driver ticks match, %d loud samples\n", done, loud);
    return failed;
}

void Wii_ResamplerInit(void);
void Wii_Resample(short *out, int frames, void (*pull)(short *samples, int frames));
static double tone;
static int pulled;
static void PullTone(short *samples, int frames) {
    for (int i = 0; i < frames; ++i, ++pulled) {
        samples[i * 2] = (short)lrint(20000 * sin(tone * pulled));
        samples[i * 2 + 1] = (short)lrint(20000 * cos(tone * pulled));
    }
}
/* A tone must come out of 44.1 to 48 kHz as the same tone, 8 frames later. */
static int Test_Resampler(void) {
    static const int hz[] = {100, 1000, 5000, 10000};
    static const double limit[] = {8, 8, 40, 300}; /* of 20000 */
    int failed = 0;
    for (unsigned t = 0; t < 4; ++t) {
        double worst = 0;
        static short out[4800 * 2];
        tone = 2 * M_PI * hz[t] / 44100;
        pulled = 0;
        Wii_ResamplerInit();
        for (int at = 0; at < 4800; at += 256) Wii_Resample(out + at * 2, at + 256 > 4800 ? 4800 - at : 256, PullTone);
        for (int i = 40; i < 4800; ++i) {
            double at = i * 147 / 160.0 - 8;
            worst = fmax(worst, fabs(out[i * 2] - 20000 * sin(tone * at)));
            worst = fmax(worst, fabs(out[i * 2 + 1] - 20000 * cos(tone * at)));
        }
        printf("resampler: %d Hz off by at most %.1f of 20000\n", hz[t], worst);
        if (worst > limit[t]) { printf("  that is over %.0f\n", limit[t]); failed = 1; }
    }
    return failed;
}
int main(int argc, char **argv) { return Test_Sound(argc > 1) | Test_Resampler(); }
