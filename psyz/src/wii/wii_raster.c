// PS1 GPU in software: draws into a 1 MB copy of PS1 video memory, so read-back,
// palettes drawn at run time and feedback effects behave as on the console.
// Pixels match ../platform/sdl3_software.c, which is written for clarity and is
// far too slow here. That file is the reference: change its result first.
#include <psyz.h>
#include <psyz/log.h>
#include <libgpu.h>
#include <stdbool.h>
#include <stdlib.h>
#include <string.h>
#include "../draw.h"
#include "wii_raster.h"

#define INLINE static inline __attribute__((always_inline))

unsigned char wii_vram[VRAM_H][VRAM_W * 2] __attribute__((aligned(32)));

// One load or store with byte reversal on PowerPC (lhbrx, sthbrx).
INLINE unsigned Get(const void* pixel) {
#if __BYTE_ORDER__ == __ORDER_BIG_ENDIAN__
    return __builtin_bswap16(*(const u16*)pixel);
#else
    return *(const u16*)pixel;
#endif
}
INLINE void Put(void* pixel, unsigned color) {
#if __BYTE_ORDER__ == __ORDER_BIG_ENDIAN__
    *(u16*)pixel = __builtin_bswap16((u16)color);
#else
    *(u16*)pixel = (u16)color;
#endif
}

#define SEMITRANSP 0x02
#define TEXTURED 0x04
#define EXTRA_VERTEX 0x08
#define GOURAUD 0x10

typedef struct {
    int x, y;
    int c[5]; // r, g, b, u, v
} Vertex;
enum { R, G, B, U, V };

static struct {
    int x0, y0, x1, y1; // inclusive
} area = {0, 0, VRAM_W - 1, VRAM_H - 1};
static int offset_x, offset_y;
static unsigned cur_tpage;
static bool dither_enabled;
static unsigned set_mask; // 0 or 0x8000
static bool preserve_masked;
static struct {
    u8 and_x, and_y, or_x, or_y;
} window = {0xFF, 0xFF, 0, 0};

static const signed char dither_table[5][4] = {
    {-4, 0, -3, 1}, {2, -2, 3, -1}, {-3, 1, -4, 0}, {3, -1, 2, -2}, {0, 0, 0, 0}};
// (value + 4) to a 5-bit channel, for a value of up to 31 * 255 / 16 plus dither
static u8 channel[512];

static void InitTables(void) {
    if (!channel[511]) {
        for (int i = 0; i < 512; i++) {
            int value = i - 4;
            channel[i] = (u8)(value < 0 ? 0 : value > 255 ? 31 : value >> 3);
        }
    }
}

static bool Dithering(void) {
    return dither_enabled && Psyz_VideoGetDitheringMode() != PSYZ_DITHER_OFF;
}

// The whole colour is worked on at once. The spare bit above each channel
// catches its carry or borrow.
INLINE unsigned Blend(unsigned src, unsigned dst, int mode) {
    unsigned s = src & 0x7FFF, d = dst & 0x7FFF;
    switch (mode) {
    case 0:
        return (s & d) + (((s ^ d) & 0x7BDE) >> 1);
    case 2: {
        unsigned diff = d - s + 0x8420;
        unsigned keep = (diff - ((d ^ s) & 0x8420)) & 0x8420;
        return (diff - keep) & (keep - (keep >> 5));
    }
    case 3:
        s = (s >> 2) & 0x1CE7;
        break;
    }
    unsigned sum = s + d;
    unsigned carry = (sum - ((s ^ d) & 0x0421)) & 0x8420;
    return (sum - carry) | (carry - (carry >> 5));
}

// What stays the same over one primitive.
static struct {
    u32 step[5]; // per pixel, 12 fractional bits
    unsigned color;
    unsigned mul[3];
    const u8* page; // first texel row
    unsigned page_x; // bytes
    const u8* clut_row;
    unsigned clut_x; // pixels
    int abr;
    bool semi, dither;
} job;

// Kinds of span. Each combination in use is compiled on its own.
enum {
    TEX4 = 1,
    TEX8 = 2,
    TEX16 = 3,
    TEX = 3,
    SHADE = 4,  // one colour multiplies the texture
    SMOOTH = 8, // colour changes per pixel
    ROW = 16,   // v is constant
    MIX = 32,   // blending or mask bits: the destination is read
};

INLINE void Span(u8* out, int x, int y, int count, const u32* start, int kind) {
    u32 r = start[R], g = start[G], b = start[B], u = start[U], v = start[V];
    const u32 dr = job.step[R], dg = job.step[G], db = job.step[B];
    const u32 du = job.step[U], dv = job.step[V];
    const u8* const page = job.page;
    const unsigned page_x = job.page_x, clut_x = job.clut_x;
    const u8* const clut = job.clut_row;
    const unsigned mr = job.mul[0], mg = job.mul[1], mb = job.mul[2];
    const unsigned and_x = window.and_x, or_x = window.or_x;
    const unsigned and_y = window.and_y, or_y = window.or_y;
    const signed char* dither = dither_table[job.dither ? y & 3 : 4];
    const u8* const level = channel + 4;
    const bool semi = job.semi, keep = preserve_masked;
    const unsigned mask = set_mask;
    const int abr = job.abr;
    const u8* row = page;
    if (kind & ROW) {
        row += (((v >> 12) & and_y) | or_y) * (VRAM_W * 2);
    }
    for (; count > 0; count--, out += 2, x++) {
        unsigned color, dst = 0;
        bool blend = semi;
        if (kind & TEX) {
            unsigned tu = ((u >> 12) & and_x) | or_x;
            if (!(kind & ROW)) {
                row = page + (((v >> 12) & and_y) | or_y) * (VRAM_W * 2);
                v += dv;
            }
            u += du;
            if ((kind & TEX) == TEX4) {
                unsigned index = row[page_x + (tu >> 1)] >> ((tu & 1) * 4) & 15;
                color = Get(clut + (clut_x + index) * 2);
            } else if ((kind & TEX) == TEX8) {
                unsigned index = row[(page_x + tu) & (VRAM_W * 2 - 1)];
                color = Get(clut + ((clut_x + index) & (VRAM_W - 1)) * 2);
            } else {
                color = Get(row + ((page_x + tu * 2) & (VRAM_W * 2 - 1)));
            }
            if (!color) {
                if (kind & SMOOTH) {
                    r += dr, g += dg, b += db;
                }
                continue;
            }
            blend = semi && (color & 0x8000);
            if (kind & (SHADE | SMOOTH)) {
                int d = dither[x & 3];
                unsigned cr = kind & SMOOTH ? r >> 12 & 255 : mr;
                unsigned cg = kind & SMOOTH ? g >> 12 & 255 : mg;
                unsigned cb = kind & SMOOTH ? b >> 12 & 255 : mb;
                color = level[(int)((color & 31) * cr >> 4) + d] |
                        level[(int)((color >> 5 & 31) * cg >> 4) + d] << 5 |
                        level[(int)((color >> 10 & 31) * cb >> 4) + d] << 10 |
                        (color & 0x8000);
            }
        } else if (kind & SMOOTH) {
            int d = dither[x & 3];
            color = level[(int)(r >> 12 & 255) + d] |
                    level[(int)(g >> 12 & 255) + d] << 5 |
                    level[(int)(b >> 12 & 255) + d] << 10;
        } else {
            color = job.color;
        }
        if (kind & SMOOTH) {
            r += dr, g += dg, b += db;
        }
        if (kind & MIX) {
            dst = Get(out);
            if (keep && (dst & 0x8000)) {
                continue;
            }
            if (blend) {
                color = Blend(color, dst, abr) | (color & 0x8000);
            }
            color |= mask;
        }
        Put(out, color);
    }
}

typedef void (*SpanFn)(u8*, int, int, int, const u32*);
#define SPAN(kind)                                                             \
    static void Span_##kind(                                                   \
        u8* out, int x, int y, int count, const u32* start) {                  \
        Span(out, x, y, count, start, kind);                                   \
    }
#define SPANS(X)                                                               \
    X(0) X(1) X(2) X(3) X(5) X(6) X(7) X(8) X(9) X(10) X(11)                   \
    X(17) X(18) X(19) X(21) X(22) X(23)                                        \
    X(32) X(33) X(34) X(35) X(37) X(38) X(39) X(40) X(41) X(42) X(43)          \
    X(49) X(50) X(51) X(53) X(54) X(55)
SPANS(SPAN)
#define ENTRY(kind) [kind] = Span_##kind,
static const SpanFn spans[64] = {SPANS(ENTRY)};

// Fills the job for a primitive whose colour, if it has only one, is rgb.
static SpanFn Prepare(bool textured, bool raw, bool semi, bool smooth, bool row,
                      bool dither, unsigned tpage, unsigned clut, const int* rgb) {
    int kind = 0;
    if (textured) {
        int depth = tpage >> 7 & 3;
        kind = depth == 0 ? TEX4 : depth == 1 ? TEX8 : TEX16;
        job.page = wii_vram[(tpage >> 4 & 1) * 256];
        job.page_x = (tpage & 15) * 128;
        job.clut_row = wii_vram[clut >> 6 & 511];
        job.clut_x = (clut & 63) * 16;
        dither = dither && !raw;
        if (raw) {
            smooth = false;
        } else if (!smooth) {
            job.mul[0] = rgb[R], job.mul[1] = rgb[G], job.mul[2] = rgb[B];
            // 128 leaves the texture as it is
            if (dither || rgb[R] != 128 || rgb[G] != 128 || rgb[B] != 128) {
                kind |= SHADE;
            }
        }
        if (row) {
            kind |= ROW;
        }
    } else {
        job.color = rgb[R] >> 3 | (rgb[G] >> 3) << 5 | (rgb[B] >> 3) << 10;
    }
    if (smooth) {
        kind |= SMOOTH;
    }
    if (semi || set_mask || preserve_masked) {
        kind |= MIX;
    }
    job.semi = semi;
    job.abr = tpage >> 5 & 3;
    job.dither = dither;
    return spans[kind];
}

static int FloorDiv(int n, int d) { // d > 0
    return n >= 0 ? n / d : -((-n + d - 1) / d);
}

// The pixels of row y inside a triangle run from *first to *last. Edges are
// taken at (x, y) for polygons, as the GPU does, and at the centre for lines.
typedef struct {
    int step_x, step_y, limit; // inside where step_x * x <= limit
} Edge;

static void SetEdge(Edge* e, const Vertex* a, const Vertex* b, int centred, int y) {
    int dx = b->x - a->x, dy = b->y - a->y;
    bool top_left = dy < 0 || (dy == 0 && dx > 0);
    int unit = centred ? 2 : 1;
    e->step_x = dy * unit;
    e->step_y = dx * unit;
    e->limit = (top_left ? 0 : -1) + (a->x * unit - centred) * dy +
               ((y - a->y) * unit + centred) * dx;
}

static inline void Narrow(const Edge* e, int* first, int* last) {
    if (e->step_x > 0) {
        int x = FloorDiv(e->limit, e->step_x);
        if (x < *last) {
            *last = x;
        }
    } else if (e->step_x < 0) {
        int x = -FloorDiv(e->limit, -e->step_x);
        if (x > *first) {
            *first = x;
        }
    } else if (e->limit < 0) {
        *last = *first - 1;
    }
}

static int Min3(int a, int b, int c) { a = a < b ? a : b; return a < c ? a : c; }
static int Max3(int a, int b, int c) { a = a > b ? a : b; return a > c ? a : c; }

// n * 4096 / area, rounded to zero, modulo 2^32. A double holds n and area
// exactly, and their quotient cannot round up across an integer.
static u32 Gradient(int n, int triangle_area) {
    double q = (double)n * 4096.0 / (double)triangle_area;
    if (q > -2147483648.0 && q < 2147483648.0) {
        return (u32)(s32)q;
    }
    return (u32)((long long)n * 4096 / triangle_area);
}

static void LinePixels(u8* out, int x, int y, int count, const Vertex* a,
                       const Vertex* b, const Vertex* c, int denom);

static void Triangle(Vertex a, Vertex b, Vertex c, bool textured, bool raw,
                     bool semi, bool smooth, unsigned tpage, unsigned clut,
                     bool line) {
    Vertex anchor = b.x <= a.x ? (c.x <= b.x ? c : b) : (c.x < a.x ? c : a);
    int size = (b.x - a.x) * (c.y - a.y) - (b.y - a.y) * (c.x - a.x);
    if (!size) {
        return;
    }
    if (size < 0) {
        Vertex swap = b;
        b = c;
        c = swap;
        size = -size;
    }
    int y = Min3(a.y, b.y, c.y), end = Max3(a.y, b.y, c.y);
    int left = area.x0 > 0 ? area.x0 : 0;
    int right = area.x1 < VRAM_W - 1 ? area.x1 : VRAM_W - 1;
    y = y > area.y0 ? y : area.y0;
    y = y > 0 ? y : 0;
    end = end < area.y1 ? end : area.y1;
    end = end < VRAM_H - 1 ? end : VRAM_H - 1;
    if (y > end || left > right || Max3(a.x, b.x, c.x) < left ||
        Min3(a.x, b.x, c.x) > right) {
        return;
    }

    SpanFn span = Prepare(textured, raw, semi, smooth, false,
                          (textured || smooth) && Dithering(), tpage, clut, a.c);
    u32 start[5] = {0}, step_y[5] = {0};
    if (!line) {
        // Attributes start half a unit above the leftmost vertex.
        int from = smooth && !(textured && raw) ? R : U;
        int to = textured ? V : B;
        for (int i = from; i <= to; i++) {
            int db = b.c[i] - a.c[i], dc = c.c[i] - a.c[i];
            job.step[i] = Gradient(db * (c.y - a.y) - dc * (b.y - a.y), size);
            step_y[i] = Gradient(dc * (b.x - a.x) - db * (c.x - a.x), size);
            start[i] = (u32)(anchor.c[i] * 4096 + 2048) +
                       (u32)(y - anchor.y) * step_y[i];
        }
    }
    Edge edges[3];
    SetEdge(&edges[0], &b, &c, line, y);
    SetEdge(&edges[1], &c, &a, line, y);
    SetEdge(&edges[2], &a, &b, line, y);
    for (; y <= end; y++) {
        int first = left, last = right;
        for (int i = 0; i < 3; i++) {
            Narrow(&edges[i], &first, &last);
            edges[i].limit += edges[i].step_y;
        }
        if (first <= last) {
            u8* out = &wii_vram[y][first * 2];
            if (line) {
                LinePixels(out, first, y, last - first + 1, &a, &b, &c, size * 2);
            } else {
                u32 at[5];
                for (int i = 0; i < 5; i++) {
                    at[i] = start[i] + (u32)(first - anchor.x) * job.step[i];
                }
                span(out, first, y, last - first + 1, at);
            }
        }
        for (int i = 0; i < 5; i++) {
            start[i] += step_y[i];
        }
    }
}

static int Weight(const Vertex* a, const Vertex* b, int x, int y) {
    return (y * 2 + 1 - a->y * 2) * (b->x - a->x) -
           (x * 2 + 1 - a->x * 2) * (b->y - a->y);
}

static void LinePixels(u8* out, int x, int y, int count, const Vertex* a,
                       const Vertex* b, const Vertex* c, int denom) {
    const signed char* dither = dither_table[job.dither ? y & 3 : 4];
    for (; count > 0; count--, x++, out += 2) {
        long long wa = Weight(b, c, x, y), wb = Weight(c, a, x, y);
        long long wc = Weight(a, b, x, y);
        unsigned color = 0, dst = Get(out);
        for (int i = 0; i < 3; i++) {
            int value =
                (int)((wa * a->c[i] + wb * b->c[i] + wc * c->c[i]) / denom);
            color |= channel[value + dither[x & 3] + 4] << (i * 5);
        }
        if (preserve_masked && (dst & 0x8000)) {
            continue;
        }
        if (job.semi) {
            color = Blend(color, dst, job.abr);
        }
        Put(out, color | set_mask);
    }
}

static void Rectangle(int x, int y, int w, int h, int u, int v, bool textured,
                      bool raw, bool semi, unsigned clut, const int* rgb) {
    int x0 = x > area.x0 ? x : area.x0, y0 = y > area.y0 ? y : area.y0;
    int x1 = x + w - 1 < area.x1 ? x + w - 1 : area.x1;
    int y1 = y + h - 1 < area.y1 ? y + h - 1 : area.y1;
    x0 = x0 > 0 ? x0 : 0;
    y0 = y0 > 0 ? y0 : 0;
    x1 = x1 < VRAM_W - 1 ? x1 : VRAM_W - 1;
    y1 = y1 < VRAM_H - 1 ? y1 : VRAM_H - 1;
    if (x0 > x1 || y0 > y1) {
        return;
    }
    SpanFn span = Prepare(
        textured, raw, semi, false, true, false, cur_tpage, clut, rgb);
    u32 at[5] = {0};
    job.step[U] = 4096;
    for (; y0 <= y1; y0++) {
        // attributes keep 8 bits, so u and v wrap at 256
        at[U] = (u32)((u + x0 - x) & 255) << 12;
        at[V] = (u32)((v + y0 - y) & 255) << 12;
        span(&wii_vram[y0][x0 * 2], x0, y0, x1 - x0 + 1, at);
    }
}

static void Line(Vertex a, Vertex b, bool semi, unsigned tpage) {
    int dx = b.x - a.x, dy = b.y - a.y;
    if (!dx && !dy) {
        Rectangle(a.x, a.y, 1, 1, 0, 0, false, false, semi, 0, a.c);
        return;
    }
    // a parallelogram one pixel wide across the shorter direction
    bool flat = abs(dx) >= abs(dy);
    int ox = !flat, oy = flat;
    int ex = flat ? (dx >= 0 ? 1 : -1) : 0, ey = flat ? 0 : (dy >= 0 ? 1 : -1);
    Vertex q1 = b, q2 = b, q3 = a;
    q1.x += ex, q1.y += ey;
    q2.x += ex + ox, q2.y += ey + oy;
    q3.x += ox, q3.y += oy;
    Triangle(a, q1, q2, false, false, semi, true, tpage, 0, true);
    Triangle(a, q2, q3, false, false, semi, true, tpage, 0, true);
}

static int Sign11(u32 value) { return (int)((value & 0x7FF) ^ 0x400) - 0x400; }

static void SetVertex(Vertex* v, u32 xy, u32 color) {
    v->x = Sign11(xy) + offset_x;
    v->y = Sign11(xy >> 16) + offset_y;
    v->c[R] = color & 255;
    v->c[G] = color >> 8 & 255;
    v->c[B] = color >> 16 & 255;
    v->c[U] = v->c[V] = 0;
}

int Draw_PushPrim(u_long* packet, int max_len) {
    if (max_len <= 0) {
        return 0;
    }
    InitTables();
    unsigned code = (u32)packet[0] >> 24;
    bool textured = (code & TEXTURED) != 0, smooth = (code & GOURAUD) != 0;
    bool semi = (code & SEMITRANSP) != 0, raw = textured && (code & 1);
    u32 color = (u32)packet[0];
    int at = 1;
    Vertex v[4];
    if ((code & 0x60) == 0x20) {
        int count = code & EXTRA_VERTEX ? 4 : 3;
        if (max_len < 1 + count * (1 + textured) + (count - 1) * smooth) {
            return max_len;
        }
        unsigned clut = 0, tpage = cur_tpage;
        for (int i = 0; i < count; i++) {
            SetVertex(&v[i], (u32)packet[at++], color);
            if (textured) {
                u32 uv = (u32)packet[at++];
                v[i].c[U] = uv & 255;
                v[i].c[V] = uv >> 8 & 255;
                if (i == 0) {
                    clut = uv >> 16;
                } else if (i == 1) {
                    tpage = uv >> 16;
                }
            }
            if (smooth && i + 1 < count) {
                color = (u32)packet[at++];
            }
        }
        Triangle(v[0], v[1], v[2], textured, raw, semi, smooth, tpage, clut, false);
        if (count == 4) {
            Triangle(
                v[1], v[3], v[2], textured, raw, semi, smooth, tpage, clut, false);
        }
        return at;
    }
    if ((code & 0x60) == 0x40) {
        int points = (int)(code >> 2 & 3) + 1;
        bool terminated = points != 1;
        points = points == 1 ? 2 : points;
        if (max_len < 1 + points + (points - 1) * smooth + terminated) {
            return max_len;
        }
        for (int i = 0; i < points; i++) {
            SetVertex(&v[i], (u32)packet[at++], color);
            if (i) {
                Line(v[i - 1], v[i], semi, cur_tpage);
            }
            if (smooth && i + 1 < points) {
                color = (u32)packet[at++];
            }
        }
        return at + terminated;
    }
    if ((code & 0x60) == 0x60) {
        static const u8 sizes[4] = {0, 1, 8, 16};
        int w = sizes[code >> 3 & 3], h = w;
        if (max_len < 2 + textured + !w) {
            return max_len;
        }
        u32 uv = 0;
        SetVertex(&v[0], (u32)packet[at++], color);
        if (textured) {
            uv = (u32)packet[at++];
        }
        if (!w) {
            u32 size = (u32)packet[at++];
            w = (short)size;
            h = (short)(size >> 16);
        }
        Rectangle(v[0].x, v[0].y, w, h, uv & 255, uv >> 8 & 255, textured, raw,
                  semi, uv >> 16, v[0].c);
        return at;
    }
    WARNF("unsupported GP0 primitive %02x", code);
    return 1;
}

void Draw_SetTexpageMode(ParamDrawTexpageMode* p) {
    u32 mode = (u32) * (u_long*)p;
    cur_tpage = mode & 0x1FF;
    dither_enabled = (mode & 0x200) != 0;
}
void Draw_SetTextureWindow(unsigned int mask_x, unsigned int mask_y,
                           unsigned int off_x, unsigned int off_y) {
    mask_x &= 31;
    mask_y &= 31;
    window.and_x = (u8) ~(mask_x * 8);
    window.and_y = (u8) ~(mask_y * 8);
    window.or_x = (u8)((off_x & mask_x) * 8);
    window.or_y = (u8)((off_y & mask_y) * 8);
}
void Draw_SetAreaStart(int x, int y) { area.x0 = x, area.y0 = y; }
void Draw_SetAreaEnd(int x, int y) { area.x1 = x, area.y1 = y; }
void Draw_SetOffset(int x, int y) {
    offset_x = Sign11((u32)x);
    offset_y = Sign11((u32)y);
}
// Resizing the picture horizontally is a desktop extra.
int Draw_SetHorizontalGrid(unsigned int source_width, unsigned int target_width) {
    return source_width && source_width == target_width ? 0 : -1;
}
void Draw_SetMask(int bit0, int bit1) {
    set_mask = bit0 ? 0x8000 : 0;
    preserve_masked = bit1 != 0;
}
void Draw_Reset(void) {
    cur_tpage = 0;
    offset_x = offset_y = 0;
    area.x0 = area.y0 = 0;
    area.x1 = VRAM_W - 1;
    area.y1 = VRAM_H - 1;
    Draw_SetMask(0, 0);
}
void Draw_ResetBuffer(void) {}
void Draw_FlushBuffer(void) {}
int Draw_ExequeSync(void) { return 0; }

void Draw_ClearImage(RECT* rect, u_char r, u_char g, u_char b) {
    unsigned color =
        (unsigned)(r >> 3 | (g >> 3) << 5 | (b >> 3) << 10) | set_mask;
    int x0 = CLAMP(rect->x, 0, VRAM_W), x1 = CLAMP(rect->x + rect->w, 0, VRAM_W);
    int y0 = CLAMP(rect->y, 0, VRAM_H), y1 = CLAMP(rect->y + rect->h, 0, VRAM_H);
    for (int y = y0; y < y1; y++) {
        for (int x = x0; x < x1; x++) {
            u8* out = &wii_vram[y][x * 2];
            if (!preserve_masked || !(Get(out) & 0x8000)) {
                Put(out, color);
            }
        }
    }
}

// Part of a transfer that lies in VRAM; the caller's rows keep their stride.
static bool Clip(const RECT* rect, int* x0, int* y0, int* x1, int* y1) {
    *x0 = rect->x > 0 ? rect->x : 0;
    *y0 = rect->y > 0 ? rect->y : 0;
    *x1 = rect->x + rect->w < VRAM_W ? rect->x + rect->w : VRAM_W;
    *y1 = rect->y + rect->h < VRAM_H ? rect->y + rect->h : VRAM_H;
    return *x0 < *x1 && *y0 < *y1;
}
static size_t ClipOffset(const RECT* rect, int x, int y) {
    return ((size_t)(y - rect->y) * rect->w + (x - rect->x)) * 2;
}

void Draw_LoadImage(RECT* rect, u_long* p) {
    int x0, y0, x1, y1;
    if (Clip(rect, &x0, &y0, &x1, &y1)) {
        for (int y = y0; y < y1; y++) {
            memcpy(&wii_vram[y][x0 * 2], (u8*)p + ClipOffset(rect, x0, y),
                   (x1 - x0) * 2);
        }
    }
}

void Draw_StoreImage(RECT* rect, u_long* p) {
    int x0, y0, x1, y1;
    if (rect->w <= 0 || rect->h <= 0) {
        return;
    }
    bool any = Clip(rect, &x0, &y0, &x1, &y1);
    if (!any || x1 - x0 != rect->w || y1 - y0 != rect->h) {
        memset(p, 0, (size_t)rect->w * rect->h * 2);
    }
    if (any) {
        for (int y = y0; y < y1; y++) {
            memcpy((u8*)p + ClipOffset(rect, x0, y), &wii_vram[y][x0 * 2],
                   (x1 - x0) * 2);
        }
    }
}

void Draw_MoveImage(RECT* rect, unsigned int x, unsigned int y) {
    int src_x = CLAMP(rect->x, 0, VRAM_W - 1);
    int src_y = CLAMP(rect->y, 0, VRAM_H - 1);
    int dst_x = CLAMP((int)x, 0, VRAM_W - 1);
    int dst_y = CLAMP((int)y, 0, VRAM_H - 1);
    int far_x = src_x > dst_x ? src_x : dst_x;
    int far_y = src_y > dst_y ? src_y : dst_y;
    int w = CLAMP(rect->w, 0, VRAM_W - far_x);
    int h = CLAMP(rect->h, 0, VRAM_H - far_y);
    for (int row = 0; row < h; row++) {
        memmove(&wii_vram[dst_y + row][dst_x * 2],
                &wii_vram[src_y + row][src_x * 2], (size_t)w * 2);
    }
}
