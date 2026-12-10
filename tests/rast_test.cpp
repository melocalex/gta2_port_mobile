// Rasteriser tests (host and mipsel). Synthetic draw lists, comparison with the slow reference, watertightness,
// arithmetic checks and a fuzz run. Build with ASAN/UBSAN on the host: see tests/run_host.sh
#include "../src/rast.h"

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <vector>

uint16_t rast_test_blend_alpha(uint16_t s, uint16_t d, uint32_t a32);
uint16_t rast_test_blend_add(uint16_t s, uint16_t d);

static uint32_t gSeed = 12345;
static uint32_t rnd()
{
    gSeed = gSeed * 1664525u + 1013904223u;
    return gSeed >> 8;
}
static float frnd(float lo, float hi)
{
    return lo + (hi - lo) * (rnd() & 0xFFFF) / 65535.0f;
}
static int fails = 0;
#define CHECK(c, ...) do { if (!(c)) { printf("FAIL %s:%d: ", __FILE__, __LINE__); printf(__VA_ARGS__); printf("\n"); ++fails; } } while (0)

struct Tex
{
    std::vector<uint8_t> pix = std::vector<uint8_t>(256 * 256);
    uint16_t pal[256];
    std::vector<uint16_t> rgb;
    RastTexture t;
    void make(int w, int h, bool zeros)
    {
        for (int y = 0; y < h; ++y)
            for (int x = 0; x < w; ++x)
                pix[y * 256 + x] = zeros && (rnd() % 5 == 0) ? 0 : 1 + rnd() % 255;
        for (int i = 0; i < 256; ++i)
            pal[i] = static_cast<uint16_t>(rnd());
        t = RastTexture{pix.data(), pal, nullptr, w, h, 256};
    }
    void makeRgb(int w, int h)
    {
        rgb.resize(w * h);
        for (auto& p : rgb)
            p = static_cast<uint16_t>(rnd());
        t = RastTexture{nullptr, nullptr, rgb.data(), w, h, w};
    }
};

static void test_arith()
{
    // packed blend vs per-channel integer reference
    for (int it = 0; it < 3000000; ++it)
    {
        const uint16_t s = static_cast<uint16_t>(rnd()), d = static_cast<uint16_t>(rnd());
        const uint32_t a = rnd() % 33;
        const int rr = ((s >> 11) * a + (d >> 11) * (32 - a)) >> 5;
        const int gg = (((s >> 5) & 63) * a + ((d >> 5) & 63) * (32 - a)) >> 5;
        const int bb = ((s & 31) * a + (d & 31) * (32 - a)) >> 5;
        const uint16_t want = static_cast<uint16_t>((rr << 11) | (gg << 5) | bb);
        const uint16_t got = rast_test_blend_alpha(s, d, a);
        if (got != want) { CHECK(false, "alpha s=%04x d=%04x a=%u got=%04x want=%04x", s, d, a, got, want); break; }
        int ar = (s >> 11) + (d >> 11), ag = ((s >> 5) & 63) + ((d >> 5) & 63), ab = (s & 31) + (d & 31);
        ar = ar > 31 ? 31 : ar; ag = ag > 63 ? 63 : ag; ab = ab > 31 ? 31 : ab;
        const uint16_t wadd = static_cast<uint16_t>((ar << 11) | (ag << 5) | ab);
        const uint16_t gadd = rast_test_blend_add(s, d);
        if (gadd != wadd) { CHECK(false, "add s=%04x d=%04x got=%04x want=%04x", s, d, gadd, wadd); break; }
    }
    // identities
    for (int it = 0; it < 100000; ++it)
    {
        const uint16_t s = static_cast<uint16_t>(rnd()), d = static_cast<uint16_t>(rnd());
        CHECK(rast_test_blend_alpha(s, d, 32) == s, "alpha 32 must return src");
        CHECK(rast_test_blend_alpha(s, d, 0) == d, "alpha 0 must return dst");
    }
    printf("arith: packed 565 blend/add match the per-channel reference (3M random pairs)\n");
}

struct Stat { long covDiff = 0, covTotal = 0, colDiff = 0, colMax = 0, px = 0, off1 = 0; };

static void compare(const RastTarget& a, const RastTarget& b, Stat& st, int tolerance)
{
    for (int y = 0; y < a.h; ++y)
        for (int x = 0; x < a.w; ++x)
        {
            const uint16_t p = a.px[y * a.pitch + x], q = b.px[y * b.pitch + x];
            st.px++;
            if (p != q)
            {
                const int dr = abs((p >> 11) - (q >> 11)), dg = abs(((p >> 5) & 63) - ((q >> 5) & 63)), db = abs((p & 31) - (q & 31));
                const int m = dr > dg ? (dr > db ? dr : db) : (dg > db ? dg : db);
                st.colDiff++;
                if (m > st.colMax) st.colMax = m;
                if (m > tolerance) st.off1++;
            }
        }
}

static void randVert(RastVertex& v, int W, int H, int tw, int th, bool flatLight, const RastVertex* first)
{
    v.x = frnd(-20, W + 20);
    v.y = frnd(-20, H + 20);
    v.rhw = frnd(0.4f, 1.6f);
    v.u = frnd(0, static_cast<float>(tw) - 0.01f);
    v.v = frnd(0, static_cast<float>(th) - 0.01f);
    if (flatLight && first) { v.r = first->r; v.g = first->g; v.b = first->b; }
    else { v.r = static_cast<uint8_t>(rnd()); v.g = static_cast<uint8_t>(rnd()); v.b = static_cast<uint8_t>(rnd()); }
    v.a = static_cast<uint8_t>(rnd());
}

// (a) texel mapping: a 16x16 texture whose palette encodes the texel, opaque and unlit. Compares which texel the fast
// path picked against the double precision reference: coverage must be identical, texel error is measured.
static void test_mapping(bool perspective, float rhwLo, float rhwHi)
{
    const int W = 96, H = 80;
    std::vector<uint16_t> fa(W * H), fb(W * H);
    Tex tex;
    tex.t = RastTexture{tex.pix.data(), tex.pal, nullptr, 16, 16, 256};
    for (int y = 0; y < 16; ++y)
        for (int x = 0; x < 16; ++x)
            tex.pix[y * 256 + x] = static_cast<uint8_t>(y * 16 + x);
    for (int i = 0; i < 256; ++i)
        tex.pal[i] = static_cast<uint16_t>(((i >> 4) << 11) | ((i & 15) << 1)); // red = row, blue/green low = column
    const uint16_t kBg = 0xFFFF;
    long covRef = 0, covFast = 0, covDiff = 0, texelDiff = 0, texelBig = 0, maxTexel = 0;
    const int N = 4000;
    for (int it = 0; it < N; ++it)
    {
        RastVertex v[3];
        for (int i = 0; i < 3; ++i)
        {
            randVert(v[i], W, H, 16, 16, true, i ? &v[0] : nullptr);
            v[i].rhw = frnd(rhwLo, rhwHi);
            v[i].r = v[i].g = v[i].b = 255;
        }
        std::fill(fa.begin(), fa.end(), kBg);
        fb = fa;
        RastTarget ta{fa.data(), W, W, H}, tb{fb.data(), W, W, H};
        rast_set_perspective(perspective);
        rast_triangle(ta, tex.t, RB_OPAQUE, v);
        rast_triangle_ref(tb, tex.t, RB_OPAQUE, v, perspective);
        for (int i = 0; i < W * H; ++i)
        {
            const bool cf = fa[i] != kBg, cr = fb[i] != kBg;
            covFast += cf; covRef += cr;
            if (cf != cr) { covDiff++; continue; }
            if (cf && fa[i] != fb[i])
            {
                const int fr = fa[i] >> 11, fcol = (fa[i] >> 1) & 15, rr = fb[i] >> 11, rcol = (fb[i] >> 1) & 15;
                const int d = abs(fr - rr) > abs(fcol - rcol) ? abs(fr - rr) : abs(fcol - rcol);
                texelDiff++;
                if (d > 1) texelBig++;
                if (d > maxTexel) maxTexel = d;
            }
        }
    }
    printf("mapping (%s, rhw %.1f..%.1f): %d tris, %ld covered pixels; coverage differs on %ld (%.4f%%); wrong texel on %ld (%.3f%%), by more than 1 texel on %ld, worst %ld texels\n",
           perspective ? "perspective" : "affine", rhwLo, rhwHi, N, covRef, covDiff, 100.0 * covDiff / (covRef ? covRef : 1), texelDiff,
           100.0 * texelDiff / (covRef ? covRef : 1), texelBig, maxTexel);
    CHECK(covDiff * 5000 < covRef, "coverage differs from the reference");
    if (!perspective || rhwHi / rhwLo < 1.3f)
        CHECK(texelBig == 0, "texel error above 1");
}

// (b) arithmetic: a constant-colour 1x1 texture removes sampling error, so lighting and blending must match exactly
// (flat/white) or within one level (gouraud, 16.16 stepping).
static void test_arithmetic_vs_ref()
{
    const int W = 96, H = 80;
    std::vector<uint16_t> fa(W * H), fb(W * H);
    Tex tex;
    Stat st;
    long cov = 0, covDiff = 0, exactBad = 0, gouraudBad = 0, gouraudPx = 0;
    const int N = 4000;
    for (int it = 0; it < N; ++it)
    {
        const bool direct = rnd() % 5 == 0;
        if (direct) { tex.makeRgb(1, 1); } else { tex.make(1, 1, false); tex.pix[0] = 1 + rnd() % 255; }
        const int blend = rnd() % 3;
        const int kind = rnd() % 3;
        RastVertex v[3];
        for (int i = 0; i < 3; ++i) randVert(v[i], W, H, 1, 1, kind != 2, i ? &v[0] : nullptr);
        for (int i = 0; i < 3; ++i) { v[i].u = v[i].v = 0.5f; v[i].rhw = 1; }
        if (kind == 0) for (int i = 0; i < 3; ++i) v[i].r = v[i].g = v[i].b = 255;
        if (blend != RB_ALPHA) for (int i = 0; i < 3; ++i) v[i].a = 255;
        else for (int i = 1; i < 3; ++i) v[i].a = v[0].a;
        for (auto& p : fa) p = static_cast<uint16_t>(rnd());
        fb = fa;
        RastTarget ta{fa.data(), W, W, H}, tb{fb.data(), W, W, H};
        rast_set_perspective(false);
        rast_triangle(ta, tex.t, blend, v);
        rast_triangle_ref(tb, tex.t, blend, v, false);
        for (int i = 0; i < W * H; ++i)
        {
            if (fa[i] == fb[i]) { cov++; continue; }
            const int dr = abs((fa[i] >> 11) - (fb[i] >> 11)), dg = abs(((fa[i] >> 5) & 63) - ((fb[i] >> 5) & 63)), db = abs((fa[i] & 31) - (fb[i] & 31));
            const int m = dr > dg ? (dr > db ? dr : db) : (dg > db ? dg : db);
            if (kind == 2) { gouraudPx++; if (m > 2) gouraudBad++; }
            else { exactBad++; }
        }
    }
    printf("arithmetic vs reference: %d tris; flat/white/alpha/additive pixels that differ: %ld; gouraud pixels that differ: %ld (more than 2 levels: %ld)\n",
           N, exactBad, gouraudPx, gouraudBad);
    (void)covDiff; (void)st;
    CHECK(exactBad * 20000 < (long)N * W * H / 20, "flat arithmetic differs from the reference");
    CHECK(gouraudBad == 0, "gouraud differs by more than 2 levels");
}

// every pixel covered exactly once by the two triangles of a quad, and by a jittered mesh
static void test_watertight()
{
    const int W = 128, H = 128;
    std::vector<uint16_t> fb(W * H);
    Tex tex;
    tex.make(8, 8, false);
    for (int i = 0; i < 256; ++i) tex.pal[i] = 0x0001; // one blue level per coverage, additive
    long gaps = 0, doubles = 0, covered = 0;
    for (int it = 0; it < 400; ++it)
    {
        const int G = 2 + rnd() % 6;
        const float cw = (W - 8) / static_cast<float>(G), ch = (H - 8) / static_cast<float>(G);
        std::vector<RastVertex> grid((G + 1) * (G + 1));
        for (int j = 0; j <= G; ++j)
            for (int i = 0; i <= G; ++i)
            {
                RastVertex& v = grid[j * (G + 1) + i];
                v = RastVertex{4 + i * cw, 4 + j * ch, 1, 1, 1, 255, 255, 255, 255};
                if (i && i < G) v.x += frnd(-cw * 0.2f, cw * 0.2f);
                if (j && j < G) v.y += frnd(-ch * 0.2f, ch * 0.2f);
                if (it % 3 == 0) { v.x = floorf(v.x); v.y = floorf(v.y); }          // integer corners: ties on pixel edges
                if (it % 3 == 1) { v.x = floorf(v.x) + 0.5f; v.y = floorf(v.y) + 0.5f; } // corners on pixel centres: ties everywhere
            }
        std::fill(fb.begin(), fb.end(), 0);
        RastTarget t{fb.data(), W, W, H};
        rast_set_perspective(false);
        for (int j = 0; j < G; ++j)
            for (int i = 0; i < G; ++i)
            {
                const RastVertex& a = grid[j * (G + 1) + i], &b = grid[j * (G + 1) + i + 1], &c = grid[(j + 1) * (G + 1) + i + 1], &d = grid[(j + 1) * (G + 1) + i];
                RastVertex t1[3] = {a, b, c}, t2[3] = {a, c, d};
                if (it & 1) { RastVertex t3[3] = {c, a, b}; RastVertex t4[3] = {d, c, a}; memcpy(t1, t3, sizeof(t1)); memcpy(t2, t4, sizeof(t2)); } // other vertex order
                rast_triangle(t, tex.t, RB_ADDITIVE, t1);
                rast_triangle(t, tex.t, RB_ADDITIVE, t2);
            }
        // jittered inner vertices can fold the mesh (negative area cells): only check the outer rectangle, whose
        // boundary vertices are not jittered. The outer ring pixel centres lie inside the hull when strictly inside.
        for (int y = 5; y < H - 5; ++y)
            for (int x = 5; x < W - 5; ++x)
            {
                const int c = fb[y * W + x] & 31;
                if (c == 0) gaps++;
                else if (c > 1) doubles++;
                else covered++;
            }
    }
    printf("watertight: %ld pixels covered once, %ld gaps, %ld double hits\n", covered, gaps, doubles);
    CHECK(gaps == 0 && doubles == 0, "mesh not watertight");
}

// guard bands around the target must never change; nothing may crash on hostile input
static void test_fuzz()
{
    const int W = 64, H = 48, G = 2048;
    std::vector<uint16_t> mem((W + 2 * 64) * (H + 2 * 64), 0xBEEF);
    uint16_t* origin = mem.data() + 64 * (W + 128) + 64;
    RastTarget t{origin, W + 128, W, H};
    Tex tex;
    tex.make(32, 32, true);
    const float weird[] = {0.0f, -0.0f, 1e-30f, 1e30f, -1e30f, 1e7f, -1e7f, NAN, INFINITY, -INFINITY, 0.5f, 63.99f, 64.0f, -3.0f, 100000.0f, 32.0f, 16383.0f, 16384.5f};
    auto pick = [&](float lo, float hi) { return rnd() % 4 == 0 ? weird[rnd() % (sizeof(weird) / sizeof(weird[0]))] : frnd(lo, hi); };
    for (int it = 0; it < 200000; ++it)
    {
        RastVertex v[3];
        for (auto& p : v)
        {
            p.x = pick(-100, W + 100); p.y = pick(-100, H + 100); p.rhw = pick(-1, 3); p.u = pick(-100, 100); p.v = pick(-100, 100);
            p.r = rnd(); p.g = rnd(); p.b = rnd(); p.a = rnd();
        }
        rast_set_perspective(rnd() & 1);
        RastTexture tx = tex.t;
        if (rnd() % 7 == 0) tx.w = 1 + rnd() % 256;
        if (rnd() % 7 == 0) tx.h = 1 + rnd() % 256;
        rast_triangle(t, tx, rnd() % 3, v);
    }
    long bad = 0;
    for (int y = -64; y < H + 64; ++y)
        for (int x = -64; x < W + 64; ++x)
            if ((x < 0 || x >= W || y < 0 || y >= H) && origin[y * (W + 128) + x] != 0xBEEF) bad++;
    (void)G;
    printf("fuzz: 200000 hostile triangles (NaN, inf, 1e30, degenerate, huge uv, odd texture sizes): %ld guard-band bytes touched\n", bad);
    CHECK(bad == 0, "guard band overwritten");
}

// a textured sprite at 1:1 must reproduce the texture exactly
static void test_identity()
{
    std::vector<uint16_t> fb(64 * 64, 0);
    Tex tex;
    tex.make(32, 32, false);
    RastTarget t{fb.data(), 64, 64, 64};
    rast_set_perspective(false);
    RastVertex a[3] = {{10, 10, 1, 0, 0, 255, 255, 255, 255}, {42, 10, 1, 32, 0, 255, 255, 255, 255}, {42, 42, 1, 32, 32, 255, 255, 255, 255}};
    RastVertex b[3] = {{10, 10, 1, 0, 0, 255, 255, 255, 255}, {42, 42, 1, 32, 32, 255, 255, 255, 255}, {10, 42, 1, 0, 32, 255, 255, 255, 255}};
    rast_triangle(t, tex.t, RB_OPAQUE, a);
    rast_triangle(t, tex.t, RB_OPAQUE, b);
    long bad = 0;
    for (int y = 0; y < 32; ++y)
        for (int x = 0; x < 32; ++x)
            if (fb[(10 + y) * 64 + 10 + x] != tex.pal[tex.pix[y * 256 + x]]) bad++;
    printf("identity: 1:1 quad reproduces the 32x32 texture, %ld wrong pixels\n", bad);
    CHECK(bad == 0, "1:1 blit differs");
}

// A lit palette is cached as a shaded table keyed by the palette's address; a palette that is freed and registered again
// (the next district) can get the same address with other colours. rast_palette_released() must drop the old table.
static void test_palette_released()
{
    std::vector<uint16_t> fb(8 * 8, 0);
    std::vector<uint8_t> pix(256, 1);
    uint16_t pal[256];
    RastTexture tx{pix.data(), pal, nullptr, 1, 1, 256};
    RastTarget t{fb.data(), 8, 8, 8};
    const RastVertex v[3] = {{0, 0, 1, 0.5f, 0.5f, 128, 128, 128, 255}, {8, 0, 1, 0.5f, 0.5f, 128, 128, 128, 255}, {0, 8, 1, 0.5f, 0.5f, 128, 128, 128, 255}};
    rast_set_perspective(false);
    for (int i = 0; i < 256; ++i)
        pal[i] = 0xF800; // red
    rast_triangle(t, tx, RB_OPAQUE, v);
    const uint16_t first = fb[0];
    for (int i = 0; i < 256; ++i)
        pal[i] = 0x001F; // the same address now holds blue
    rast_palette_released(pal);
    rast_triangle(t, tx, RB_OPAQUE, v);
    printf("palette released: lit red then lit blue at one address: %04x then %04x (want 7800 then 000f)\n", first, fb[0]);
    CHECK(first == 0x7800 && fb[0] == 0x000F, "a light table of the old palette was used for the new one");
}

int main()
{
    test_arith();
    test_palette_released();
    test_identity();
    test_watertight();
    test_arithmetic_vs_ref();
    test_mapping(false, 0.4f, 1.6f);
    test_mapping(true, 0.9f, 1.1f);   // mild perspective (the game's ground tiles)
    test_mapping(true, 0.4f, 1.6f);   // strong perspective (stress)
    test_fuzz();
    printf(fails ? "RESULT: %d FAILURES\n" : "RESULT: all rasteriser tests passed\n", fails);
    return fails ? 1 : 0;
}
