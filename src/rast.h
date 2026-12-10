// Software rasteriser for the GTA2 draw list (original code for this port).
//
// Target: RGB565 framebuffer. Input: pre-transformed screen-space triangles with reciprocal-W, 8-bit paletted
// textures (palette index 0 = transparent) or direct RGB565 images, three blend modes, painter's order (no z buffer).
// Pixel centres are at +0.5; a pixel is covered when its centre lies inside the triangle, left/top inclusive,
// right/bottom exclusive (watertight between triangles that share an edge).
// The per-pixel loops are integer only (16.16 texture steps, 8-bit light factors, packed RGB565 blends); floats are
// used per triangle and per scanline for setup, and per 16-pixel chunk for perspective correction.
#pragma once
#include <stdint.h>

enum RastBlend
{
    RB_OPAQUE = 0,   // palette index 0 is discarded
    RB_ALPHA = 1,    // dst = src * a + dst * (1 - a), a = vertex alpha (32 levels)
    RB_ADDITIVE = 2  // dst = min(dst + src, max) per channel
};

struct RastTexture
{
    const uint8_t* pix;      // paletted: 8-bit indices, rows `pitch` (= 256) bytes apart; or null for rgb16
    const uint16_t* pal;     // paletted: 256 RGB565 entries (index 0 never drawn)
    const uint16_t* rgb16;   // direct 565 image (menu backgrounds); null for paletted
    int w, h;                // texels
    int pitch;               // paletted: must be 256; rgb16: pixels per row
};

struct RastVertex
{
    float x, y;       // target pixels
    float rhw;        // reciprocal W (1/z), > 0; only used when perspective correction is on
    float u, v;       // texels
    uint8_t r, g, b, a;
};

struct RastTarget
{
    uint16_t* px;
    int pitch; // pixels
    int w, h;
};

struct RastStats
{
    uint64_t tris, trisDrawn, trisRejected, spans, pixels, lutBuilds, lutHits, gouraudTris, persTris;
};
extern RastStats gRastStats;

// Texture mapping: false = affine, true = perspective correct (piecewise affine over 16 pixels).
void rast_set_perspective(bool on);
bool rast_perspective();
void rast_set_disabled(bool off); // measurement aid (GTA2PORT_NORAST=1)
// The light tables of lit palettes are cached by the palette's address. Call this before a palette's memory is freed or
// overwritten (gbh_RegisterPalette, gbh_FreePalette): the next palette that malloc places at the same address (the next
// district) must not be drawn with the colours of the old one.
void rast_palette_released(const uint16_t* pal);

void rast_fill_rect(const RastTarget& t, uint16_t colour565, int l, int top, int r, int bottom);
void rast_triangle(const RastTarget& t, const RastTexture& tex, int blend, const RastVertex v[3]);

// Slow, simple, float-and-double reference with the same coverage and arithmetic rules (tests only).
void rast_triangle_ref(const RastTarget& t, const RastTexture& tex, int blend, const RastVertex v[3], bool perspective);

inline uint16_t rast_rgb(int r, int g, int b)
{
    return static_cast<uint16_t>(((r >> 3) << 11) | ((g >> 2) << 5) | (b >> 3));
}
