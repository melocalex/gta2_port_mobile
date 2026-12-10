// Software rasteriser for the GTA2 draw list (original code for this port). See rast.h for the contract.
//
// Structure: per triangle a float setup (edge slopes, attribute gradients); per scanline two float edge
// intersections and a handful of float attribute bases; per pixel only integer work. The span fillers are templates
// over (blend, texture kind, gouraud) so each combination gets a tight loop without per-pixel branches on the mode.
#include "rast.h"

#include <math.h>
#include <string.h>

RastStats gRastStats;
static bool gPerspective = false;
static bool gDisabled = false;

void rast_set_perspective(bool on)
{
    gPerspective = on;
}
bool rast_perspective()
{
    return gPerspective;
}
void rast_set_disabled(bool off)
{
    gDisabled = off; // measurement aid: skip all rasterisation but keep counting triangles
}

// ---------------------------------------------------------------------------------------------------------------
// RGB565 helpers. "Expanded" form spreads the three channels over one 32-bit word with guard bits so that a
// multiply by a 0..32 weight cannot spill into the next channel: blue [0..4], red [11..15], green [21..26].
static const uint32_t kMask = 0x07E0F81Fu;

static inline uint32_t expand(uint32_t c)
{
    return (c | (c << 16)) & kMask;
}
static inline uint16_t compact(uint32_t x)
{
    return static_cast<uint16_t>(x | (x >> 16));
}
// (s * a + d * (32 - a)) / 32 per channel, a in 0..32; exact (no negative intermediates).
static inline uint16_t blend_alpha(uint32_t s, uint32_t d, uint32_t a32)
{
    return compact(((expand(s) * a32 + expand(d) * (32u - a32)) >> 5) & kMask);
}
static inline uint16_t blend_add(uint32_t s, uint32_t d)
{
    uint32_t t = expand(s) + expand(d);
    const uint32_t cbr = t & 0x00010020u; // carries out of blue (bit 5) and red (bit 16)
    const uint32_t cg = t & 0x08000000u;  // carry out of green (bit 27)
    t |= (cbr - (cbr >> 5)) | (cg - (cg >> 6));
    return compact(t & kMask);
}
// light factor f (0..255; 255 = unchanged): channel * (f + 1) / 256
static inline uint16_t light565(uint32_t c, uint32_t fr, uint32_t fg, uint32_t fb)
{
    const uint32_t r = ((c >> 11) * (fr + 1)) >> 8;
    const uint32_t g = (((c >> 5) & 63u) * (fg + 1)) >> 8;
    const uint32_t b = ((c & 31u) * (fb + 1)) >> 8;
    return static_cast<uint16_t>((r << 11) | (g << 5) | b);
}

// ---------------------------------------------------------------------------------------------------------------
// Light look-up tables: a palette shaded by one flat (r,g,b) factor, cached (direct mapped).
namespace
{
struct LutSlot
{
    const uint16_t* pal;
    uint32_t rgb; // 0 = empty slot
    uint16_t lut[256];
};
const int kLutSlots = 32;
LutSlot gLut[kLutSlots];

const uint16_t* shaded_palette(const uint16_t* pal, uint32_t r, uint32_t g, uint32_t b)
{
    const uint32_t key = 0x01000000u | (r << 16) | (g << 8) | b;
    const uint32_t h = (static_cast<uint32_t>(reinterpret_cast<uintptr_t>(pal) >> 9) * 2654435761u + key * 40503u) >> 27;
    LutSlot& s = gLut[h & (kLutSlots - 1)];
    if (s.pal == pal && s.rgb == key)
    {
        gRastStats.lutHits++;
        return s.lut;
    }
    gRastStats.lutBuilds++;
    s.pal = pal;
    s.rgb = key;
    s.lut[0] = 0;
    for (int i = 1; i < 256; ++i)
    {
        s.lut[i] = light565(pal[i], r, g, b);
    }
    return s.lut;
}

// ---------------------------------------------------------------------------------------------------------------
// Span fillers
struct Span
{
    uint16_t* dst;
    int n;
    const uint8_t* pix;    // paletted texture base
    const uint16_t* pal;   // palette (possibly a shaded LUT)
    const uint16_t* rgb16; // direct texture base
    int pitch16;
    int32_t u, v, du, dv;  // 16.16 texel coordinates
    int32_t r, g, b, dr, dg, db; // 16.16 light factors 0..255
    uint32_t a32;          // alpha 0..32
    int tw, th;            // texture size (clamp)
};

enum
{
    TEX_PAL = 0,
    TEX_RGB16 = 1
};

template <int BLEND, int TEX, bool GOURAUD> void fill_fast(Span& s)
{
    uint16_t* dst = s.dst;
    const uint8_t* pix = s.pix;
    const uint16_t* pal = s.pal;
    uint32_t u = static_cast<uint32_t>(s.u), v = static_cast<uint32_t>(s.v);
    const uint32_t du = static_cast<uint32_t>(s.du), dv = static_cast<uint32_t>(s.dv);
    uint32_t r = static_cast<uint32_t>(s.r), g = static_cast<uint32_t>(s.g), b = static_cast<uint32_t>(s.b);
    const uint32_t dr = static_cast<uint32_t>(s.dr), dg = static_cast<uint32_t>(s.dg), db = static_cast<uint32_t>(s.db);
    const uint32_t a32 = s.a32;
    for (int i = 0; i < s.n; ++i)
    {
        uint32_t c;
        if (TEX == TEX_PAL)
        {
            const uint32_t idx = pix[((v >> 8) & 0xFF00) + (u >> 16)]; // u, v are in range: the caller checked both span ends
            if (idx == 0)
            {
                u += du;
                v += dv;
                if (GOURAUD)
                {
                    r += dr;
                    g += dg;
                    b += db;
                }
                continue;
            }
            c = pal[idx];
        }
        else
        {
            c = s.rgb16[static_cast<int32_t>(v >> 16) * s.pitch16 + static_cast<int32_t>(u >> 16)];
        }
        if (GOURAUD)
        {
            uint32_t fr = r >> 16, fg = g >> 16, fb = b >> 16;
            fr = fr > 255 ? 255 : fr;
            fg = fg > 255 ? 255 : fg;
            fb = fb > 255 ? 255 : fb;
            c = light565(c, fr, fg, fb);
            r += dr;
            g += dg;
            b += db;
        }
        if (BLEND == RB_OPAQUE)
        {
            dst[i] = static_cast<uint16_t>(c);
        }
        else if (BLEND == RB_ALPHA)
        {
            dst[i] = blend_alpha(c, dst[i], a32);
        }
        else
        {
            dst[i] = blend_add(c, dst[i]);
        }
        u += du;
        v += dv;
    }
}

static inline int clampi(int x, int lo, int hi)
{
    return x < lo ? lo : x > hi ? hi : x;
}

// Generic slow path, used when a span's texture coordinates leave the texture (clamp to edge) and as the readable
// statement of the semantics the fast fillers implement.
void fill_slow(const Span& s, int blend, int tex, bool gouraud)
{
    // unsigned accumulators: absurd steps wrap instead of overflowing (the clamp below keeps the access in range)
    uint32_t uu = static_cast<uint32_t>(s.u), vv = static_cast<uint32_t>(s.v), r = static_cast<uint32_t>(s.r), g = static_cast<uint32_t>(s.g),
             b = static_cast<uint32_t>(s.b);
    for (int i = 0; i < s.n; ++i, uu += static_cast<uint32_t>(s.du), vv += static_cast<uint32_t>(s.dv), r += static_cast<uint32_t>(s.dr),
             g += static_cast<uint32_t>(s.dg), b += static_cast<uint32_t>(s.db))
    {
        const int tu = clampi(static_cast<int32_t>(uu) >> 16, 0, s.tw - 1);
        const int tv = clampi(static_cast<int32_t>(vv) >> 16, 0, s.th - 1);
        uint32_t c;
        if (tex == TEX_PAL)
        {
            const uint32_t idx = s.pix[tv * 256 + tu];
            if (idx == 0)
            {
                continue;
            }
            c = s.pal[idx];
        }
        else
        {
            c = s.rgb16[tv * s.pitch16 + tu];
        }
        if (gouraud)
        {
            c = light565(c, static_cast<uint32_t>(clampi(static_cast<int32_t>(r) >> 16, 0, 255)),
                         static_cast<uint32_t>(clampi(static_cast<int32_t>(g) >> 16, 0, 255)),
                         static_cast<uint32_t>(clampi(static_cast<int32_t>(b) >> 16, 0, 255)));
        }
        uint16_t* d = &s.dst[i];
        *d = blend == RB_OPAQUE ? static_cast<uint16_t>(c) : blend == RB_ALPHA ? blend_alpha(c, *d, s.a32) : blend_add(c, *d);
    }
}

// float -> 16.16 with saturation (NaN and out-of-range values must not reach the integer cast)
static inline int32_t fx(float f, float lo, float hi)
{
    if (!(f > lo))
    {
        f = lo;
    }
    if (f > hi)
    {
        f = hi;
    }
    return static_cast<int32_t>(f * 65536.0f);
}
const float kCoordLimit = 32000.0f;

typedef void (*FillFn)(Span&);
// index: blend * 4 + tex * 2 + gouraud
const FillFn kFill[12] = {
    fill_fast<RB_OPAQUE, TEX_PAL, false>,   fill_fast<RB_OPAQUE, TEX_PAL, true>,   fill_fast<RB_OPAQUE, TEX_RGB16, false>,   fill_fast<RB_OPAQUE, TEX_RGB16, true>,
    fill_fast<RB_ALPHA, TEX_PAL, false>,    fill_fast<RB_ALPHA, TEX_PAL, true>,    fill_fast<RB_ALPHA, TEX_RGB16, false>,    fill_fast<RB_ALPHA, TEX_RGB16, true>,
    fill_fast<RB_ADDITIVE, TEX_PAL, false>, fill_fast<RB_ADDITIVE, TEX_PAL, true>, fill_fast<RB_ADDITIVE, TEX_RGB16, false>, fill_fast<RB_ADDITIVE, TEX_RGB16, true>,
};

struct Edge
{
    float x0, y0, slope;
};
inline Edge make_edge(float xa, float ya, float xb, float yb) // ya <= yb
{
    Edge e;
    e.x0 = xa;
    e.y0 = ya;
    const float dy = yb - ya;
    e.slope = dy > 0.0f ? (xb - xa) / dy : 0.0f;
    return e;
}
inline float edge_x(const Edge& e, float yc)
{
    return e.x0 + (yc - e.y0) * e.slope;
}

// plane through three vertices: value at (x0,y0) is a0; returns d/dx and d/dy
struct Plane
{
    float dx, dy;
};
inline Plane make_plane(const float* x, const float* y, float a0, float a1, float a2, float invA)
{
    Plane p;
    p.dx = ((a1 - a0) * (y[2] - y[0]) - (a2 - a0) * (y[1] - y[0])) * invA;
    p.dy = ((a2 - a0) * (x[1] - x[0]) - (a1 - a0) * (x[2] - x[0])) * invA;
    return p;
}
} // namespace

void rast_palette_released(const uint16_t* pal)
{
    for (LutSlot& s : gLut)
    {
        if (s.pal == pal)
        {
            s.pal = nullptr;
            s.rgb = 0;
        }
    }
}

void rast_fill_rect(const RastTarget& t, uint16_t colour, int l, int top, int r, int b)
{
    l = clampi(l, 0, t.w);
    r = clampi(r, 0, t.w);
    top = clampi(top, 0, t.h);
    b = clampi(b, 0, t.h);
    for (int y = top; y < b; ++y)
    {
        uint16_t* row = t.px + y * t.pitch;
        for (int x = l; x < r; ++x)
        {
            row[x] = colour;
        }
    }
}

void rast_triangle(const RastTarget& T, const RastTexture& tex, int blend, const RastVertex v[3])
{
    gRastStats.tris++;
    if (gDisabled)
    {
        return;
    }
    const bool direct = tex.rgb16 != nullptr;
    float x[3], y[3];
    for (int i = 0; i < 3; ++i)
    {
        x[i] = v[i].x;
        y[i] = v[i].y;
        // reject non-finite or absurd coordinates (they cannot be on a 640x480 panel anyway)
        if (!(fabsf(x[i]) < 16384.0f && fabsf(y[i]) < 16384.0f))
        {
            gRastStats.trisRejected++;
            return;
        }
    }
    const float area = (x[1] - x[0]) * (y[2] - y[0]) - (x[2] - x[0]) * (y[1] - y[0]);
    if (!(fabsf(area) > 1e-7f) || tex.w <= 0 || tex.h <= 0 || (!direct && (tex.pitch != 256 || tex.w > 256 || tex.h > 256)))
    {
        gRastStats.trisRejected++;
        return;
    }
    // sort by y then x
    int o[3] = {0, 1, 2};
    for (int i = 0; i < 2; ++i)
    {
        for (int j = i + 1; j < 3; ++j)
        {
            if (y[o[j]] < y[o[i]] || (y[o[j]] == y[o[i]] && x[o[j]] < x[o[i]]))
            {
                const int t = o[i];
                o[i] = o[j];
                o[j] = t;
            }
        }
    }
    const float ytop = y[o[0]], ymid = y[o[1]], ybot = y[o[2]];
    int r0 = static_cast<int>(ceilf(ytop - 0.5f));
    int r1 = static_cast<int>(ceilf(ybot - 0.5f));
    if (r0 < 0)
    {
        r0 = 0;
    }
    if (r1 > T.h)
    {
        r1 = T.h;
    }
    if (r0 >= r1)
    {
        return;
    }
    gRastStats.trisDrawn++;

    const Edge e02 = make_edge(x[o[0]], y[o[0]], x[o[2]], y[o[2]]);
    const Edge e01 = make_edge(x[o[0]], y[o[0]], x[o[1]], y[o[1]]);
    const Edge e12 = make_edge(x[o[1]], y[o[1]], x[o[2]], y[o[2]]);

    const float invA = 1.0f / area;
    const bool persp = gPerspective;
    // attributes (vertex index order as given)
    float rhw[3] = {v[0].rhw, v[1].rhw, v[2].rhw};
    const bool usePersp = persp && rhw[0] > 0 && rhw[1] > 0 && rhw[2] > 0;
    if (usePersp)
    {
        gRastStats.persTris++;
    }
    // light mode
    const bool flatLight = v[0].r == v[1].r && v[1].r == v[2].r && v[0].g == v[1].g && v[1].g == v[2].g && v[0].b == v[1].b && v[1].b == v[2].b;
    bool gouraud = !flatLight;
    const uint16_t* pal = tex.pal;
    if (!direct && flatLight && !(v[0].r == 255 && v[0].g == 255 && v[0].b == 255))
    {
        pal = shaded_palette(tex.pal, v[0].r, v[0].g, v[0].b);
    }
    if (direct && flatLight)
    {
        gouraud = false; // direct images are drawn with a white diffuse; a flat tint is not applied
    }
    if (gouraud)
    {
        gRastStats.gouraudTris++;
    }
    const uint32_t a32 = (static_cast<uint32_t>((v[0].a + v[1].a + v[2].a) / 3u) + 4u) >> 3;

    // planes: u, v (affine) or u*rhw, v*rhw, rhw (perspective)
    Plane pu, pv, pw, pr, pg, pb;
    float u0, v0, w0;
    if (usePersp)
    {
        pu = make_plane(x, y, v[0].u * rhw[0], v[1].u * rhw[1], v[2].u * rhw[2], invA);
        pv = make_plane(x, y, v[0].v * rhw[0], v[1].v * rhw[1], v[2].v * rhw[2], invA);
        pw = make_plane(x, y, rhw[0], rhw[1], rhw[2], invA);
        u0 = v[0].u * rhw[0];
        v0 = v[0].v * rhw[0];
        w0 = rhw[0];
    }
    else
    {
        pu = make_plane(x, y, v[0].u, v[1].u, v[2].u, invA);
        pv = make_plane(x, y, v[0].v, v[1].v, v[2].v, invA);
        pw = Plane{0, 0};
        u0 = v[0].u;
        v0 = v[0].v;
        w0 = 1.0f;
    }
    if (gouraud)
    {
        pr = make_plane(x, y, v[0].r, v[1].r, v[2].r, invA);
        pg = make_plane(x, y, v[0].g, v[1].g, v[2].g, invA);
        pb = make_plane(x, y, v[0].b, v[1].b, v[2].b, invA);
    }

    const int fillIdx = blend * 4 + (direct ? 2 : 0) + (gouraud ? 1 : 0);
    const FillFn fill = kFill[fillIdx];
    const float fw = static_cast<float>(tex.w), fh = static_cast<float>(tex.h);
    const int64_t maxU = (static_cast<int64_t>(tex.w) << 16) - 1, maxV = (static_cast<int64_t>(tex.h) << 16) - 1;

    Span sp;
    sp.pix = tex.pix;
    sp.pal = pal;
    sp.rgb16 = tex.rgb16;
    sp.pitch16 = tex.pitch;
    sp.a32 = a32;
    sp.tw = tex.w;
    sp.th = tex.h;
    sp.dr = sp.dg = sp.db = sp.r = sp.g = sp.b = 0;

    for (int row = r0; row < r1; ++row)
    {
        const float yc = static_cast<float>(row) + 0.5f;
        float xa = edge_x(e02, yc);
        float xb = yc < ymid ? edge_x(e01, yc) : edge_x(e12, yc);
        if (xa > xb)
        {
            const float t = xa;
            xa = xb;
            xb = t;
        }
        int xs = static_cast<int>(ceilf(xa - 0.5f));
        int xe = static_cast<int>(ceilf(xb - 0.5f));
        if (xs < 0)
        {
            xs = 0;
        }
        if (xe > T.w)
        {
            xe = T.w;
        }
        if (xs >= xe)
        {
            continue;
        }
        const int n = xe - xs;
        gRastStats.spans++;
        gRastStats.pixels += static_cast<uint64_t>(n);

        // attribute bases at pixel centre of column xs
        const float cx = static_cast<float>(xs) + 0.5f - x[0];
        const float cy = yc - y[0];
        sp.dst = T.px + row * T.pitch + xs;
        if (gouraud)
        {
            float rr = v[0].r + pr.dx * cx + pr.dy * cy;
            float gg = v[0].g + pg.dx * cx + pg.dy * cy;
            float bb = v[0].b + pb.dx * cx + pb.dy * cy;
            sp.r = fx(rr, 0.0f, 255.0f);
            sp.g = fx(gg, 0.0f, 255.0f);
            sp.b = fx(bb, 0.0f, 255.0f);
            sp.dr = fx(pr.dx, -255.0f, 255.0f);
            sp.dg = fx(pg.dx, -255.0f, 255.0f);
            sp.db = fx(pb.dx, -255.0f, 255.0f);
        }

        if (!usePersp)
        {
            const float uu = u0 + pu.dx * cx + pu.dy * cy;
            const float vv = v0 + pv.dx * cx + pv.dy * cy;
            sp.u = fx(uu, -kCoordLimit, kCoordLimit);
            sp.v = fx(vv, -kCoordLimit, kCoordLimit);
            sp.du = fx(pu.dx, -kCoordLimit, kCoordLimit);
            sp.dv = fx(pv.dx, -kCoordLimit, kCoordLimit);
            sp.n = n;
            const int64_t ue = static_cast<int64_t>(sp.u) + static_cast<int64_t>(sp.du) * (n - 1);
            const int64_t ve = static_cast<int64_t>(sp.v) + static_cast<int64_t>(sp.dv) * (n - 1);
            if (sp.u < 0 || sp.u > maxU || sp.v < 0 || sp.v > maxV || ue < 0 || ue > maxU || ve < 0 || ve > maxV || uu < 0 || vv < 0)
            {
                fill_slow(sp, blend, direct ? TEX_RGB16 : TEX_PAL, gouraud);
            }
            else
            {
                fill(sp);
            }
        }
        else
        {
            // perspective: exact u,v = (P/R, Q/R) every 16 pixels, affine in between
            float P = u0 + pu.dx * cx + pu.dy * cy;
            float Q = v0 + pv.dx * cx + pv.dy * cy;
            float R = w0 + pw.dx * cx + pw.dy * cy;
            float invR = 1.0f / R;
            float cu = P * invR, cv = Q * invR;
            int done = 0;
            while (done < n)
            {
                const int len = n - done < 16 ? n - done : 16;
                const float P1 = P + pu.dx * static_cast<float>(len);
                const float Q1 = Q + pv.dx * static_cast<float>(len);
                const float R1 = R + pw.dx * static_cast<float>(len);
                const float invR1 = 1.0f / R1;
                const float nu = P1 * invR1, nv = Q1 * invR1;
                const float inv = 1.0f / static_cast<float>(len);
                sp.u = fx(cu, -kCoordLimit, kCoordLimit);
                sp.v = fx(cv, -kCoordLimit, kCoordLimit);
                sp.du = fx((nu - cu) * inv, -kCoordLimit, kCoordLimit);
                sp.dv = fx((nv - cv) * inv, -kCoordLimit, kCoordLimit);
                sp.n = len;
                sp.dst = T.px + row * T.pitch + xs + done;
                const int64_t ue = static_cast<int64_t>(sp.u) + static_cast<int64_t>(sp.du) * (len - 1);
                const int64_t ve = static_cast<int64_t>(sp.v) + static_cast<int64_t>(sp.dv) * (len - 1);
                if (cu < 0 || cv < 0 || sp.u > maxU || sp.v > maxV || ue < 0 || ue > maxU || ve < 0 || ve > maxV)
                {
                    fill_slow(sp, blend, direct ? TEX_RGB16 : TEX_PAL, gouraud);
                }
                else
                {
                    fill(sp);
                }
                if (gouraud)
                {
                    // the fillers advance local copies only; step the light factors here (saturating at the ends)
                    sp.r = clampi(sp.r + sp.dr * len, 0, 255 << 16);
                    sp.g = clampi(sp.g + sp.dg * len, 0, 255 << 16);
                    sp.b = clampi(sp.b + sp.db * len, 0, 255 << 16);
                }
                P = P1;
                Q = Q1;
                R = R1;
                cu = nu;
                cv = nv;
                done += len;
            }
        }
    }
    (void)fw;
    (void)fh;
}

// test hooks (tests/rast_test.cpp checks the packed arithmetic against per-channel integer math)
uint16_t rast_test_blend_alpha(uint16_t s, uint16_t d, uint32_t a32)
{
    return blend_alpha(s, d, a32);
}
uint16_t rast_test_blend_add(uint16_t s, uint16_t d)
{
    return blend_add(s, d);
}
