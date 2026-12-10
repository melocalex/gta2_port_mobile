// Draw-list vertex/command formats (kept identical to gta2-browser's render/frame.h, MIT, (c) 2026 M1sterMo, so a
// recorded draw list can be replayed through the software rasteriser) plus the present/clear hooks of the video driver.
#pragma once
#include <stdint.h>

enum : uint32_t
{
    kBlendOpaque = 0, // texture alpha 0 is discarded (palette colour 0)
    kBlendAlpha = 1,  // src-alpha / one-minus-src-alpha, alpha modulated by diffuse
    kBlendAdditive = 2
};

// 24 bytes. x/y in the game's 640x480 reference space; w is the reciprocal-W the game supplies.
struct FrameVertex
{
    float x, y, w, u, v;
    uint32_t rgba; // little-endian R,G,B,A bytes
};

// 40 bytes. kind 0 = triangles, kind 1 = clear (colour + rect).
struct FrameCommand
{
    uint32_t kind, texture, blend, first, count, colour;
    int32_t rect[4];
};

extern "C" {
void gta2_frame_clear(uint8_t r, uint8_t g, uint8_t b, int32_t left, int32_t top, int32_t right, int32_t bottom);
void gta2_frame_present();
}
