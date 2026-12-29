#ifndef PE1_BYTE_ORDER_H
#define PE1_BYTE_ORDER_H

#include "common.h"

/* Byte order of disc data and GPU packets on little- and big-endian hosts.
 *
 * A GPU packet is a list of native 32-bit GP0 words: the command is in bits
 * 24-31, x in the low half, u in the low byte. The game fills packets both by
 * field and by whole word (GTE results, packed colours), so on a big-endian
 * host the fields inside each word are declared in reverse. Both ways then
 * give the same word. Little-endian layouts are the retail ones.
 *
 * Only packets are declared this way. A free-standing colour (RenderColor)
 * keeps r, g, b, code in memory order, because it is also read as bytes. */

#if defined(__BYTE_ORDER__) && __BYTE_ORDER__ == __ORDER_BIG_ENDIAN__
#define PE1_BIG_ENDIAN 1
#else
#define PE1_BIG_ENDIAN 0
#endif

/* PE1_GP0_AUDIT turns the fields into bit-fields, so that code taking the
 * address of one does not compile, and puts a pointer before each word, so that
 * filling a packet by position does not either. Syntax checks only. */
#ifdef PE1_GP0_AUDIT
#define PE1_GP0_BYTES(a, b, c, d) void *audit_##a; u32 a : 8, b : 8, c : 8, d : 8
#define PE1_GP0_HALVES(type, a, b) void *audit_##a; type a : 16, b : 16
#define PE1_GP0_UV(u, v, half) void *audit_##u; u32 u : 8, v : 8, half : 16
#undef PE1_STATIC_ASSERT /* layouts differ here */
#define PE1_STATIC_ASSERT(expr, name) struct pe1_audit_##name
#elif PE1_BIG_ENDIAN
#define PE1_GP0_BYTES(a, b, c, d) u8 d, c, b, a
#define PE1_GP0_HALVES(type, a, b) type b, a
#define PE1_GP0_UV(u, v, half) u16 half; u8 v, u
#else
#define PE1_GP0_BYTES(a, b, c, d) u8 a, b, c, d
#define PE1_GP0_HALVES(type, a, b) type a, b
#define PE1_GP0_UV(u, v, half) u8 u, v; u16 half
#endif

/* Index of byte i (0 = lowest) of a GP0 word seen as an array of four. */
#define PE1_GP0_BYTE(i) (PE1_BIG_ENDIAN ? 3 - (i) : (i))
/* Start of the GP0 word that holds packet field `field`: use it, not the
 * field's own address, to read or write the whole word. PE1_GP0_LOW_HALF is
 * the half with u and v, or x. PE1_GP0_FIELD points at the field alone. */
#ifdef PE1_GP0_AUDIT
#define PE1_GP0_WORD(field) ((void)(field), (u32 *)0)
#define PE1_GP0_LOW_HALF(field) ((void)(field), (u16 *)0)
#define PE1_GP0_FIELD(type, field) ((void)(field), (type *)0)
#else
#define PE1_GP0_WORD(field) ((u32 *)((uintptr_t)&(field) & ~(uintptr_t)3))
#define PE1_GP0_LOW_HALF(field) ((u16 *)PE1_GP0_WORD(field) + PE1_BIG_ENDIAN)
#define PE1_GP0_FIELD(type, field) ((type *)&(field))
#endif

/* The two parts of a value kept as one native word, such as the fraction and
 * whole part of a 16.16 number, declared as fields: low part first. */
#if PE1_BIG_ENDIAN
#define PE1_LOW_HIGH(low, high) high; low
#else
#define PE1_LOW_HIGH(low, high) low; high
#endif
/* The bit-fields of a word whose raw value is used too, lowest bit first; they
 * must fill all 32 bits. Up to 18 fields: PE1_BITS(u32 a : 4, u32 b : 28); */
#define PE1_BITS(...) PE1_BITS_PICK(__VA_ARGS__, PE1_BITS_18, PE1_BITS_17, PE1_BITS_16, PE1_BITS_15, PE1_BITS_14, PE1_BITS_13, PE1_BITS_12, PE1_BITS_11, PE1_BITS_10, PE1_BITS_9, PE1_BITS_8, PE1_BITS_7, PE1_BITS_6, PE1_BITS_5, PE1_BITS_4, PE1_BITS_3, PE1_BITS_2, PE1_BITS_1, )(__VA_ARGS__)
#define PE1_BITS_PICK(a1, a2, a3, a4, a5, a6, a7, a8, a9, a10, a11, a12, a13, a14, a15, a16, a17, a18, name, ...) name
#define PE1_BITS_1(a) a
#define PE1_BITS_2(a, ...) PE1_LOW_HIGH(a, PE1_BITS_1(__VA_ARGS__))
#define PE1_BITS_3(a, ...) PE1_LOW_HIGH(a, PE1_BITS_2(__VA_ARGS__))
#define PE1_BITS_4(a, ...) PE1_LOW_HIGH(a, PE1_BITS_3(__VA_ARGS__))
#define PE1_BITS_5(a, ...) PE1_LOW_HIGH(a, PE1_BITS_4(__VA_ARGS__))
#define PE1_BITS_6(a, ...) PE1_LOW_HIGH(a, PE1_BITS_5(__VA_ARGS__))
#define PE1_BITS_7(a, ...) PE1_LOW_HIGH(a, PE1_BITS_6(__VA_ARGS__))
#define PE1_BITS_8(a, ...) PE1_LOW_HIGH(a, PE1_BITS_7(__VA_ARGS__))
#define PE1_BITS_9(a, ...) PE1_LOW_HIGH(a, PE1_BITS_8(__VA_ARGS__))
#define PE1_BITS_10(a, ...) PE1_LOW_HIGH(a, PE1_BITS_9(__VA_ARGS__))
#define PE1_BITS_11(a, ...) PE1_LOW_HIGH(a, PE1_BITS_10(__VA_ARGS__))
#define PE1_BITS_12(a, ...) PE1_LOW_HIGH(a, PE1_BITS_11(__VA_ARGS__))
#define PE1_BITS_13(a, ...) PE1_LOW_HIGH(a, PE1_BITS_12(__VA_ARGS__))
#define PE1_BITS_14(a, ...) PE1_LOW_HIGH(a, PE1_BITS_13(__VA_ARGS__))
#define PE1_BITS_15(a, ...) PE1_LOW_HIGH(a, PE1_BITS_14(__VA_ARGS__))
#define PE1_BITS_16(a, ...) PE1_LOW_HIGH(a, PE1_BITS_15(__VA_ARGS__))
#define PE1_BITS_17(a, ...) PE1_LOW_HIGH(a, PE1_BITS_16(__VA_ARGS__))
#define PE1_BITS_18(a, ...) PE1_LOW_HIGH(a, PE1_BITS_17(__VA_ARGS__))
/* Byte offset of the high half and of the high byte of a word, and the address of
 * its low byte. */
#define PE1_HIGH_BYTE_OFFSET (PE1_BIG_ENDIAN ? 0 : 3)
#define PE1_HIGH_HALF_OFFSET (PE1_BIG_ENDIAN ? 0 : 2)
#define PE1_LOW_BYTE(value) ((const u8 *)&(value) + (PE1_BIG_ENDIAN ? sizeof(value) - 1 : 0))

/* Set r, g and b of a packet colour word, keeping its command byte. */
static inline void Pe1_SetPacketRgb(u32 *word, const u8 *rgb) {
    *word = (*word & 0xFF000000u) | rgb[0] | (u32)rgb[1] << 8 | (u32)rgb[2] << 16;
}

/* Turn a stored GTE screen word into two halves in memory: x, then y. */
static inline void Pe1_SplitScreenXY(void *xy) {
#if PE1_BIG_ENDIAN
    u16 half[2], swapped[2];
    __builtin_memcpy(half, xy, sizeof(half));
    swapped[0] = half[1];
    swapped[1] = half[0];
    __builtin_memcpy(xy, swapped, sizeof(swapped));
#else
    (void)xy;
#endif
}

/* Offset in a packet's words of a field of `size` bytes at retail offset `at`. */
#define PE1_GP0_OFFSET(at, size) \
    (PE1_BIG_ENDIAN ? ((at) & ~3) + 4 - (size) - ((at) & 3) : (at))

static inline u32 Pe1_Swap32(u32 value) {
    return value >> 24 | (value >> 8 & 0xFF00) | (value & 0xFF00) << 8 | value << 24;
}

/* A packed colour (r in the low byte) as the word that stores r, g, b, code in
 * memory order, for writing a RenderColor whole; also the other way round. */
#define PE1_COLOR_WORD(word) (PE1_BIG_ENDIAN ? Pe1_Swap32(word) : (u32)(word))

/* Little-endian values in disc data, at any alignment. */
static inline u16 Pe1_ReadLe16(const void *source) {
    const u8 *p = (const u8 *)source;
    return (u16)(p[0] | p[1] << 8);
}
static inline u32 Pe1_ReadLe32(const void *source) {
    const u8 *p = (const u8 *)source;
    return (u32)p[0] | (u32)p[1] << 8 | (u32)p[2] << 16 | (u32)p[3] << 24;
}
/* Pixels and palettes keep the disc's order in memory, since VRAM does too. */
static inline void Pe1_WriteLe16(void *target, u32 value) {
    u8 *p = (u8 *)target;
    p[0] = (u8)value;
    p[1] = (u8)(value >> 8);
}
static inline void Pe1_WriteLe32(void *target, u32 value) {
    Pe1_WriteLe16(target, value);
    Pe1_WriteLe16((u8 *)target + 2, value >> 16);
}

#endif
