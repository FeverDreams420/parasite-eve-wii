/* GTE loads and stores in gte.h and the matrix functions built on them. Results
 * are compared with the same sums done one matrix element at a time. */
#include "common.h"
#include <string.h>
#include "pe1/floor_edge_point.h"
#include "pe1/gte.h"
#include "pe1/gte_sine_table.h"
#include "pe1/render_lighting.h"
#include "pe1/render_object.h"
#include "check.h"

GteMatrix *MulMatrix0(const GteMatrix *left, const GteMatrix *right, GteMatrix *out);
GteMatrix *MulRotMatrix(GteMatrix *matrix);
void Render_DrawObject(RenderObjectEntity *entity, union RenderLightingMatrix *view);
void Render_DrawObjectAlt(RenderObjectEntity *entity, s16 limit, u8 red, u8 green, u8 blue);
extern s32 g_IdentityMatrixSource[8];
RenderLightingState g_RenderLightingBlock;
int Psyz_VideoGetDynamicLighting(void) { return 0; }
int Psyz_GpuGetFrameInterpolation(void) { return 0; } /* so these two are not called */
void Psyz_GpuEnsureInterpolationPair() {}
void Psyz_GpuRegisterInterpolationPair() {}

static const GteMatrix A = {{{4000, 300, -200}, {-250, 4050, 150}, {220, -120, 4060}}, {12, -30, 9000}};
static const GteMatrix B = {{{1000, -2000, 3000}, {-4000, 500, 600}, {700, -800, -900}}, {-5, 70000, 7}};
static const GteShortVector V[3] = {{100, -200, 300, 0x55}, {-40, 50, -60, 0x66}, {7, 8, -9, 0x77}};

static int Row(const GteMatrix *m, int row, int x, int y, int z) {
    return (m->m[row][0] * x + m->m[row][1] * y + m->m[row][2] * z) >> 12;
}
static void CheckMatrix(const GteMatrix *m, unsigned reg) {
    /* Registers hold elements in pairs, the first in the low half. */
    const s16 *e = &m->m[0][0];
    for (int i = 0; i < 4; ++i)
        CHECK(Psyz_GteCtrlRead(reg + i), (u16)e[i * 2] | (u32)(u16)e[i * 2 + 1] << 16);
    CHECK((s16)Psyz_GteCtrlRead(reg + 4), e[8]);
}
#define CHECK_VECTORS(v0, v1, v2) do {                                           \
        const GteShortVector *check_v[3] = {(v0), (v1), (v2)};                   \
        for (int i = 0; i < 3; ++i) {                                            \
            CHECK(Psyz_GteDataRead(i * 2), (u16)check_v[i]->x | (u32)(u16)check_v[i]->y << 16); \
            CHECK((s16)Psyz_GteDataRead(i * 2 + 1), check_v[i]->z);              \
        }                                                                        \
    } while (0)
static void Clear(void) {
    for (int i = 0; i < 6; ++i) Psyz_GteDataWrite(i, 0);
}

static void Loads(void) {
    Clear(); gte_ldv0(&V[0]); gte_ldv1(&V[1]); gte_ldv2(&V[2]); CHECK_VECTORS(&V[0], &V[1], &V[2]);
    Clear(); gte_ldv3(&V[2], &V[0], &V[1]); CHECK_VECTORS(&V[2], &V[0], &V[1]);
    Clear(); gte_ldv012(V); CHECK_VECTORS(&V[0], &V[1], &V[2]);
    Clear(); gte_ldv3c(V); CHECK_VECTORS(&V[0], &V[1], &V[2]);
    Clear(); gte_lwc2_0_0(&V[1]); gte_lwc2_1_4(&V[1]); gte_lwc2_2_0(&V[2]); gte_lwc2_3_4(&V[2]);
    gte_lwc2_4_0(&V[0]); gte_lwc2_5_4(&V[0]); CHECK_VECTORS(&V[1], &V[2], &V[0]);
    Clear(); gte_lwc2_0_0(V); gte_lwc2_1_4(V); gte_lwc2_2_8(V); gte_lwc2_3_12(V);
    gte_lwc2_4_16(V); gte_lwc2_5_20(V); CHECK_VECTORS(&V[0], &V[1], &V[2]);
    Clear(); gte_ldvxy0_precise(&V[0]); gte_ldvz0_precise(&V[0]); gte_ldvxy1_precise(&V[1]);
    gte_ldvz1_precise(&V[1]); gte_ldvxy2_precise(&V[2]); gte_ldvz2_precise(&V[2]);
    CHECK_VECTORS(&V[0], &V[1], &V[2]);
    Clear(); gte_ldvxy0_mem(&V[2]); gte_ldvz0_mem(&V[2]); gte_ldvxy1_mem(&V[0]);
    gte_ldvz1_precise(&V[0]); gte_ldvxy2_precise(&V[1]); gte_ldvz2_precise(&V[1]);
    CHECK_VECTORS(&V[2], &V[0], &V[1]);

    s32 words[3] = {-100, 0x12345, -300};
    Clear(); gte_ldlv0(words);
    CHECK(Psyz_GteDataRead(0), 0x2345FF9C); CHECK((s16)Psyz_GteDataRead(1), -300);
    Clear(); gte_ldv0_word3(words);
    CHECK(Psyz_GteDataRead(0), 0x2345FF9C); CHECK((s16)Psyz_GteDataRead(1), -300);

    gte_ldrotmatrix(&A); CheckMatrix(&A, 0);
    gte_ldtransmatrix(&A);
    for (int i = 0; i < 3; ++i) CHECK(Psyz_GteCtrlRead(5 + i), A.t[i]);
    gte_SetLightMatrix(&B); CheckMatrix(&B, 8);
    gte_SetColorMatrix(&A); CheckMatrix(&A, 16);
    GteMatrix back; memset(&back, 0x5A, sizeof(back));
    gte_ReadMatrix(&back);
    for (int i = 0; i < 9; ++i) CHECK(back.m[i / 3][i % 3], A.m[i / 3][i % 3]);
    for (int i = 0; i < 3; ++i) CHECK(back.t[i], A.t[i]);

    const u8 colour[4] = {0x12, 0x34, 0x56, 0x78}; /* r, g, b, code */
    gte_ldrgb(colour); CHECK(Psyz_GteDataRead(6), 0x78563412);
    u32 packed[3];
    gte_ldrgb0(colour); gte_ldrgb1(colour); gte_ldrgb2(colour);
    gte_strgb3(&packed[0], &packed[1], &packed[2]);
    for (int i = 0; i < 3; ++i) CHECK(packed[i], 0x78563412);

    /* The outer product takes three words, not a matrix, in the same registers. */
    s32 up[3] = {0, 4096, 0}, ahead[3] = {1000, 0, 3000}, side[3];
    gte_ldopv1_psyq(up); gte_ldopv2(ahead); gte_op12_psyq(); gte_stlvnl(side);
    CHECK(side[0], 3000); CHECK(side[1], 0); CHECK(side[2], -1000);
}

static void CheckProduct(const GteMatrix *out) {
    for (int c = 0; c < 3; ++c)
        for (int r = 0; r < 3; ++r)
            CHECK(out->m[r][c], Row(&A, r, B.m[0][c], B.m[1][c], B.m[2][c]));
}
static void Matrices(void) {
    GteMatrix out, m = B;
    CHECK(MulMatrix0(&A, &B, &out) == &out, 1); CheckProduct(&out);
    gte_ldrotmatrix(&A); MulRotMatrix(&m); CheckProduct(&m);
    CHECK(m.t[1], 70000); /* translation is left alone */
    gte_MulMatrix0(&A, &B, &out); CheckProduct(&out);
    m = B; m.t[0] = 500; m.t[1] = -600; m.t[2] = 700;
    gte_CompMatrix(&A, &m, &out); CheckProduct(&out);
    for (int r = 0; r < 3; ++r) CHECK(out.t[r], Row(&A, r, 500, -600, 700) + A.t[r]);

    GteShortVector rotated;
    ApplyMatrixSV(&A, &V[0], &rotated);
    CHECK(rotated.x, Row(&A, 0, 100, -200, 300)); CHECK(rotated.y, Row(&A, 1, 100, -200, 300));
    CHECK(rotated.z, Row(&A, 2, 100, -200, 300));
    GteVector far = {100000, -70000, 50000, 0}, turned;
    ApplyMatrixLV(&A, &far, &turned);
    s32 *t = &turned.x;
    for (int r = 0; r < 3; ++r) { /* high and low 15 bits are turned separately */
        s32 high = A.m[r][0] * (100000 / 32768) + A.m[r][1] * (-70000 / 32768) + A.m[r][2] * (50000 / 32768);
        CHECK(t[r], high * 8 + Row(&A, r, 100000 % 32768, -70000 % 32768, 50000 % 32768));
    }

    GteShortVector mean;
    LoadAverageShort12((void *)&V[0], (void *)&V[1], 1024, 3072, &mean);
    CHECK(mean.x, -5); CHECK(mean.y, -13); CHECK(mean.z, 30);
    LoadAverageShort0((void *)&V[0], (void *)&V[2], 2, 3, &mean);
    CHECK(mean.x, 221); CHECK(mean.y, -376); CHECK(mean.z, 573);

    /* The "identity" the object code copies word by word mirrors x. */
    memcpy(&m, g_IdentityMatrixSource, sizeof(m));
    for (int i = 0; i < 9; ++i) CHECK(m.m[i / 3][i % 3], i % 4 ? 0 : i ? 4096 : -4096);
}

static void Points(void) {
    /* Points on the floor are packed like screen points for the area test. */
    FloorEdgePoint a, b;
    s32 area;
    a.point.x = 10; a.point.z = -20; b.point.x = 50; b.point.z = 30;
    CHECK(a.packed, 0xFFEC000A);
    gte_ldsxy3(a.packed, b.packed, 0x00460005); /* 5, 70 */
    gte_nclip(); gte_stmac0(&area);
    CHECK(area, (50 - 10) * (70 + 20) - (5 - 10) * (30 + 20));
    GteSineWord angle = {.part = {-1234, 3905}};
    CHECK((s16)Pe1_GteReadPair(&angle), -1234); CHECK((s32)Pe1_GteReadPair(&angle) >> 16, 3905);
}

static void Lighting(void) {
    /* One light along +y in the model's own axes, with a different share of it
     * in each colour, so that mixing up any axis or channel shows. */
    static RenderObjectHeader header = {.part_count = 1, .vertex_count = 3};
    static RenderObjectPart part = {.vertex_count = 3, .visible = 1};
    static RenderVec3s vertices[3], bounds[2] = {{0, 100, 0, 0}};
    static RenderMatrix matrix = {.rotation = {{4096, 0, 0}, {0, 4096, 0}, {0, 0, 4096}}};
    static u8 colours[3][4] = {{0}, {0x40, 0x80, 0xC0, 0x34}, {0}};
    static RenderLightingMatrix light = {{{{0, 4096, 0}, {0, 0, 0}, {0, 0, 0}}}};
    static const GteMatrix shares = {{{4096, 0, 0}, {2048, 0, 0}, {1024, 0, 0}}};
    RenderObjectEntity object;
    memset(&object, 0, sizeof(object));
    object.header = &header; object.parts = &part; object.vertices = vertices;
    object.vertex_colours = (void *)colours; object.matrices = &matrix;
    object.bounds_vertices = bounds; object.draw_count = 1;
    s16 (*normals)[4] = (void *)g_RenderNormalTable;
    memset(normals, 0, 3 * sizeof(*normals));
    normals[0][1] = 4096; normals[1][1] = 2048; normals[2][0] = 4096;
    for (int i = 0; i < 3; ++i) { vertices[i].pad = i; vertices[i].y = i * 50; }
    g_RenderFadeColour = 0x2C808080;
    gte_SetColorMatrix(&shares);
    Render_DrawObject(&object, &light);
    CHECK(g_RenderClutLookupTable[0], 0x2C204080); CHECK(g_RenderClutLookupTable[1], 0x2C102040);
    CHECK(g_RenderClutLookupTable[2], 0x2C000000);
    CHECK(g_RenderVertexWorkWords[0], 0x34304040); CHECK(g_RenderVertexWorkWords[1], 0x34182020);
    /* Vertices below the limit are tinted: the third only. */
    Render_DrawObjectAlt(&object, 60, 1, 2, 3);
    CHECK(g_RenderClutLookupTable[1], 0x2C102040); CHECK(g_RenderClutLookupTable[2], 0x2C030201);
}

void Test_Gte(void) { Loads(); Matrices(); Points(); Lighting(); }
