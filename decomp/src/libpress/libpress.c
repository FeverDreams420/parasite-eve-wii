#include <common.h>
#include <libpress.h>
#include <libetc.h>
#include "libpress_private.h"
#ifdef __psyz
#include <psyz/platform.h>
#endif

/* The MDEC reads bytes and little-endian words, whatever the host's order. */
#ifdef PLATFORM_BE
#define LE16(x) ((u_short)((u_short)(x) >> 8 | (u_short)(x) << 8))
#define LE32(x) ((u32)LE16((u32)(x) >> 16) | (u32)LE16((u32)(x) & 0xFFFF) << 16)
#else
#define LE16(x) (x)
#define LE32(x) (x)
#endif

static u32 mdec_iq[] = {
    LE32(0x40000001), LE32(0x13101002), LE32(0x16161310), LE32(0x16161616),
    LE32(0x1B1A181A), LE32(0x1A1A1B1B), LE32(0x1B1B1A1A), LE32(0x1D1D1D1B),
    LE32(0x1D222222), LE32(0x1B1B1D1D), LE32(0x20201D1D), LE32(0x26252222),
    LE32(0x22232325), LE32(0x28262623), LE32(0x30302828), LE32(0x38382E2E),
    LE32(0x5345453A), LE32(0x13101002), LE32(0x16161310), LE32(0x16161616),
    LE32(0x1B1A181A), LE32(0x1A1A1B1B), LE32(0x1B1B1A1A), LE32(0x1D1D1D1B),
    LE32(0x1D222222), LE32(0x1B1B1D1D), LE32(0x20201D1D), LE32(0x26252222),
    LE32(0x22232325), LE32(0x28262623), LE32(0x30302828), LE32(0x38382E2E),
    LE32(0x5345453A)};

static u32 mdec_coef[] = {
    LE32(0x60000000), LE32(0x5A825A82), LE32(0x5A825A82), LE32(0x5A825A82),
    LE32(0x5A825A82), LE32(0x6A6D7D8A), LE32(0x18F8471C), LE32(0xB8E3E707),
    LE32(0x82759592), LE32(0x30FB7641), LE32(0x89BECF04), LE32(0xCF0489BE),
    LE32(0x764130FB), LE32(0xE7076A6D), LE32(0xB8E38275), LE32(0x7D8A471C),
    LE32(0x959218F8), LE32(0xA57D5A82), LE32(0x5A82A57D), LE32(0xA57D5A82),
    LE32(0x5A82A57D), LE32(0x8275471C), LE32(0x6A6D18F8), LE32(0xE7079592),
    LE32(0xB8E37D8A), LE32(0x89BE30FB), LE32(0xCF047641), LE32(0x7641CF04),
    LE32(0x30FB89BE), LE32(0xB8E318F8), LE32(0x82756A6D), LE32(0x95927D8A),
    LE32(0xE707471C)};

#ifndef __psyz
static u32 D_800BF848[] = {0x150E7350, 0x0040AE9C};

static volatile u32* mdec_d0_madr = (volatile u32*)0x1F801080;
static volatile u32* mdec_d0_bcr = (volatile u32*)0x1F801084;
static volatile u32* mdec_d0_chcr = (volatile u32*)0x1F801088;
static volatile u32* mdec_d1_madr = (volatile u32*)0x1F801090;
static volatile u32* mdec_d1_bcr = (volatile u32*)0x1F801094;
static volatile u32* mdec_d1_chcr = (volatile u32*)0x1F801098;
static volatile u32* mdec_d2_madr = (volatile u32*)0x1F8010A0;
static volatile u32* mdec_d2_bcr = (volatile u32*)0x1F8010A4;
static volatile u32* mdec_d2_chcr = (volatile u32*)0x1F8010A8;
static volatile u32* mdec_d3_madr = (volatile u32*)0x1F8010B0;
static volatile u32* mdec_d3_bcr = (volatile u32*)0x1F8010B4;
static volatile u32* mdec_d3_chcr = (volatile u32*)0x1F8010B8;
static volatile u32* mdec0 = (volatile u32*)0x1F801820;
static volatile u32* mdec1 = (volatile u32*)0x1F801824;
static volatile u32* mdec_d_pcr = (volatile u32*)0x1F8010F0;
#endif

void DecDCTReset(int mode) {
    if (mode == 0)
        ResetCallback();
    MDEC_reset(mode);
}
DECDCTENV* DecDCTGetEnv(DECDCTENV* env) {
    int i;
    u32 *dst, *src;
    dst = (u32*)env->iq_y;
    src = &mdec_iq[1];
    for (i = 15; i != -1; i--)
        *dst++ = *src++;
    dst = (u32*)env->iq_c;
    src = &mdec_iq[17];
    for (i = 15; i != -1; i--)
        *dst++ = *src++;
    dst = (u32*)env->dct;
    src = &mdec_coef[1];
    for (i = 31; i != -1; i--)
        *dst++ = *src++;
#ifdef PLATFORM_BE
    for (i = 0; i < 64; i++)
        env->dct[i] = LE16(env->dct[i]);
#endif
    return env;
}
DECDCTENV* DecDCTPutEnv(DECDCTENV* env) {
    int i;
    u32 *dst1, *src1, *dst2, *src2;
    dst1 = &mdec_iq[1];
    src1 = (u32*)env->iq_y;
    for (i = 15; i != -1; i--)
        *dst1++ = *src1++;
    dst2 = &mdec_iq[17];
    src2 = (u32*)env->iq_c;
    for (i = 15; i != -1; i--)
        *dst2++ = *src2++;
    MDEC_in((u_long*)mdec_iq, 32);
    MDEC_in((u_long*)mdec_coef, 32);
    return env;
}
int DecDCTBufSize(u_long* bs) { return LE16(*(u_short*)bs); }
void DecDCTin(u_long* buf, int mode) {
    if (mode & 1)
        *(u32*)buf &= ~LE32(0x08000000);
    else
        *(u32*)buf |= LE32(0x08000000);
    if (mode & 2)
        *(u32*)buf |= LE32(0x02000000);
    else
        *(u32*)buf &= ~LE32(0x02000000);
    MDEC_in(buf, LE16(*(u_short*)buf));
}
void DecDCTout(u_long* buf, int size) { MDEC_out(buf, size); }
int DecDCTinSync(int mode) {
#ifdef __psyz
    return MDEC_in_sync();
#else
    int result;
    if (mode == 0)
        result = MDEC_in_sync();
    else
        result = (MDEC_status() >> 29) & 1;
    return result;
#endif
}
int DecDCToutSync(int mode) {
#ifdef __psyz
    return MDEC_out_sync();
#else
    int result;
    if (mode == 0)
        result = MDEC_out_sync();
    else
        result = (MDEC_status() >> 24) & 1;
    return result;
#endif
}
#ifdef __psyz
DecDCCb DecDCTinCallback(DecDCCb cb) { return DMACallback(0, cb); }
DecDCCb DecDCToutCallback(DecDCCb cb) { return DMACallback(1, cb); }
#else
int DecDCTinCallback(void (*cb)()) { return DMACallback(0, cb); }
int DecDCToutCallback(void (*cb)()) { return DMACallback(1, cb); }
#endif
INCLUDE_ASM("asm/nonmatchings/libpress/libpress", MDEC_reset);
INCLUDE_ASM("asm/nonmatchings/libpress/libpress", MDEC_in);
INCLUDE_ASM("asm/nonmatchings/libpress/libpress", MDEC_out);
INCLUDE_ASM("asm/nonmatchings/libpress/libpress", MDEC_in_sync);
INCLUDE_ASM("asm/nonmatchings/libpress/libpress", MDEC_out_sync);
INCLUDE_ASM("asm/nonmatchings/libpress/libpress", MDEC_status);
INCLUDE_ASM("asm/nonmatchings/libpress/libpress", timeout);
