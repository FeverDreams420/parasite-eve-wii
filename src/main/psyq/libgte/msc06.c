/*
 * PSY-Q LIBGTE MSC06: LoadAverage12, LoadAverage0, LoadAverageShort12,
 * LoadAverageShort0, LoadAverageByte and LoadAverageCol.
 */

#include "pe1/gte.h"
#include <string.h>

void LoadAverage12(void *first, void *second, int first_scale, int second_scale,
                   void * volatile output) {
    int lzcr;

    gte_ldir0(first_scale);
    gte_ldir123v(first);
    gte_gpf12();
    gte_getlzcr_now(lzcr);
    gte_ldir0(second_scale);
    gte_ldir123v(second);
    gte_gpl12();
    gte_stir123_gpl(output);
}

void LoadAverage0(void *first, void *second, int first_scale, int second_scale,
                  void * volatile output) {
    int lzcr;

    gte_ldir0(first_scale);
    gte_ldir123v(first);
    gte_gpf0();
    gte_getlzcr_now(lzcr);
    gte_ldir0(second_scale);
    gte_ldir123v(second);
    gte_gpl0();
    gte_stir123_gpl(output);
}

void LoadAverageShort12(void *first, void *second, int first_scale,
                        int second_scale, void * volatile output) {
    int lzcr;
    int packed[2];
    int gte_x;
    int gte_y;
    int gte_z;

    /* Packed short vectors need only halfword alignment on the host. */
    packed[0] = Pe1_GteReadPair(first);
    packed[1] = Pe1_GteReadPair((u8 *)first + 4);
    gte_x = packed[0];
    gte_z = packed[1];
    gte_y = gte_x >> 16;
    gte_x &= 0xFFFF;
    gte_z &= 0xFFFF;
    gte_ldir0(first_scale);
    gte_mtc2_9(gte_x);
    gte_mtc2_10(gte_y);
    gte_mtc2_11(gte_z);
    gte_gpf12();
    packed[0] = Pe1_GteReadPair(second);
    packed[1] = Pe1_GteReadPair((u8 *)second + 4);
    gte_x = packed[0];
    gte_z = packed[1];
    gte_y = gte_x >> 16;
    gte_x &= 0xFFFF;
    gte_z &= 0xFFFF;
    gte_getlzcr_now(lzcr);
    gte_ldir0(second_scale);
    gte_mtc2_9(gte_x);
    gte_mtc2_10(gte_y);
    gte_mtc2_11(gte_z);
    gte_gpl12();
    gte_mfc2_9(gte_x);
    gte_mfc2_10(gte_y);
    gte_x &= 0xFFFF;
    gte_y = (unsigned int)gte_y << 16;
    gte_x |= gte_y;
    gte_mfc2_11(gte_z);
    Pe1_GteWritePair(output, gte_x);
    Pe1_GteWritePair((u8 *)output + 4, gte_z);
}

void LoadAverageShort0(void *first, void *second, int first_scale,
                       int second_scale, void * volatile output) {
    int lzcr;
    int packed[2];
    int gte_x;
    int gte_y;
    int gte_z;

    /* Packed short vectors need only halfword alignment on the host. */
    packed[0] = Pe1_GteReadPair(first);
    packed[1] = Pe1_GteReadPair((u8 *)first + 4);
    gte_x = packed[0];
    gte_z = packed[1];
    gte_y = gte_x >> 16;
    gte_x &= 0xFFFF;
    gte_z &= 0xFFFF;
    gte_ldir0(first_scale);
    gte_mtc2_9(gte_x);
    gte_mtc2_10(gte_y);
    gte_mtc2_11(gte_z);
    gte_gpf0();
    packed[0] = Pe1_GteReadPair(second);
    packed[1] = Pe1_GteReadPair((u8 *)second + 4);
    gte_x = packed[0];
    gte_z = packed[1];
    gte_y = gte_x >> 16;
    gte_x &= 0xFFFF;
    gte_z &= 0xFFFF;
    gte_getlzcr_now(lzcr);
    gte_ldir0(second_scale);
    gte_mtc2_9(gte_x);
    gte_mtc2_10(gte_y);
    gte_mtc2_11(gte_z);
    gte_gpl0();
    gte_mfc2_9(gte_x);
    gte_mfc2_10(gte_y);
    gte_x &= 0xFFFF;
    gte_y = (unsigned int)gte_y << 16;
    gte_x |= gte_y;
    gte_mfc2_11(gte_z);
    Pe1_GteWritePair(output, gte_x);
    Pe1_GteWritePair((u8 *)output + 4, gte_z);
}

void LoadAverageByte(void *first, void *second, int first_scale,
                     int second_scale, void * volatile output) {
    int lzcr;
    unsigned char *out;
    int gte_x;
    int gte_y;
    int gte_shift;

    gte_load_byte2(first);
    gte_ldir0(first_scale);
    gte_mtc2_9(gte_x);
    gte_mtc2_10(gte_y);
    gte_gpf0();
    gte_load_byte2(second);
    gte_getlzcr_now(lzcr);
    gte_ldir0(second_scale);
    gte_mtc2_9(gte_x);
    gte_mtc2_10(gte_y);
    gte_set_shift12();
    gte_gpl0_now();
    out = output;
    gte_getmac12_staged(out);
    gte_x >>= gte_shift;
    gte_y >>= gte_shift;
    out[0] = gte_x;
    out[1] = gte_y;
}

void LoadAverageCol(void *first, void *second, int first_scale,
                    int second_scale, void * volatile output) {
    int lzcr;
    unsigned char *out;
    int gte_x;
    int gte_y;
    int gte_z;
    int gte_shift;

    gte_load_byte3(first);
    gte_ldir0(first_scale);
    gte_mtc2_9(gte_x);
    gte_mtc2_10(gte_y);
    gte_mtc2_11(gte_z);
    gte_gpf0();
    gte_load_byte3(second);
    gte_getlzcr_now(lzcr);
    gte_ldir0(second_scale);
    gte_mtc2_9(gte_x);
    gte_mtc2_10(gte_y);
    gte_mtc2_11(gte_z);
    gte_set_shift12();
    gte_gpl0_now();
    out = output;
    gte_getmac123_staged(out);
    gte_x >>= gte_shift;
    gte_y >>= gte_shift;
    gte_z >>= gte_shift;
    out[0] = gte_x;
    out[1] = gte_y;
    out[2] = gte_z;
}
