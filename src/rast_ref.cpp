// Trivially slow reference for the rasteriser (tests only): double precision, edge functions with the top-left rule,
// barycentric interpolation, per-channel integer blends. It shares no code with rast.cpp except the published
// arithmetic of the light factor, which is restated here channel by channel.
#include "rast.h"

#include <math.h>
#include <stdint.h>

namespace
{
double edge_fn(double ax, double ay, double bx, double by, double px, double py)
{
    return (bx - ax) * (py - ay) - (by - ay) * (px - ax);
}
// top-left rule for a triangle with positive area in a y-down space: left edge goes up, top edge goes right
bool owns_tie(double ax, double ay, double bx, double by)
{
    const double dx = bx - ax, dy = by - ay;
    return dy < 0 || (dy == 0 && dx > 0);
}
int ch_alpha(int s, int d, int a32)
{
    return (s * a32 + d * (32 - a32)) >> 5;
}
}

void rast_triangle_ref(const RastTarget& T, const RastTexture& tex, int blend, const RastVertex vin[3], bool perspective)
{
    RastVertex v[3] = {vin[0], vin[1], vin[2]};
    double area = edge_fn(v[0].x, v[0].y, v[1].x, v[1].y, v[2].x, v[2].y);
    if (!(fabs(area) > 1e-7))
    {
        return;
    }
    if (area < 0)
    {
        const RastVertex t = v[1];
        v[1] = v[2];
        v[2] = t;
        area = -area;
    }
    const bool own01 = owns_tie(v[0].x, v[0].y, v[1].x, v[1].y);
    const bool own12 = owns_tie(v[1].x, v[1].y, v[2].x, v[2].y);
    const bool own20 = owns_tie(v[2].x, v[2].y, v[0].x, v[0].y);
    const bool direct = tex.rgb16 != nullptr;
    const bool flat = v[0].r == v[1].r && v[1].r == v[2].r && v[0].g == v[1].g && v[1].g == v[2].g && v[0].b == v[1].b && v[1].b == v[2].b;
    const bool usePersp = perspective && v[0].rhw > 0 && v[1].rhw > 0 && v[2].rhw > 0;
    const int a32 = ((v[0].a + v[1].a + v[2].a) / 3 + 4) >> 3;
    for (int py = 0; py < T.h; ++py)
    {
        for (int px = 0; px < T.w; ++px)
        {
            const double cx = px + 0.5, cy = py + 0.5;
            const double w0 = edge_fn(v[1].x, v[1].y, v[2].x, v[2].y, cx, cy); // weight of v0
            const double w1 = edge_fn(v[2].x, v[2].y, v[0].x, v[0].y, cx, cy); // weight of v1
            const double w2 = edge_fn(v[0].x, v[0].y, v[1].x, v[1].y, cx, cy); // weight of v2
            if (!((w0 > 0 || (w0 == 0 && own12)) && (w1 > 0 || (w1 == 0 && own20)) && (w2 > 0 || (w2 == 0 && own01))))
            {
                continue;
            }
            double l0 = w0 / area, l1 = w1 / area, l2 = w2 / area;
            double u, vv;
            if (usePersp)
            {
                const double q0 = l0 * v[0].rhw, q1 = l1 * v[1].rhw, q2 = l2 * v[2].rhw;
                const double qs = q0 + q1 + q2;
                u = (q0 * v[0].u + q1 * v[1].u + q2 * v[2].u) / qs;
                vv = (q0 * v[0].v + q1 * v[1].v + q2 * v[2].v) / qs;
            }
            else
            {
                u = l0 * v[0].u + l1 * v[1].u + l2 * v[2].u;
                vv = l0 * v[0].v + l1 * v[1].v + l2 * v[2].v;
            }
            int tu = static_cast<int>(floor(u)), tv = static_cast<int>(floor(vv));
            tu = tu < 0 ? 0 : tu > tex.w - 1 ? tex.w - 1 : tu;
            tv = tv < 0 ? 0 : tv > tex.h - 1 ? tex.h - 1 : tv;
            uint32_t c;
            if (!direct)
            {
                const int idx = tex.pix[tv * 256 + tu];
                if (idx == 0)
                {
                    continue;
                }
                c = tex.pal[idx];
            }
            else
            {
                c = tex.rgb16[tv * tex.pitch + tu];
            }
            // light: white = unchanged; flat tint only for paletted textures (as the fast path); gouraud per pixel
            if (!(flat && (direct || (v[0].r == 255 && v[0].g == 255 && v[0].b == 255))))
            {
                double fr, fg, fb;
                if (flat)
                {
                    fr = v[0].r, fg = v[0].g, fb = v[0].b;
                }
                else
                {
                    fr = l0 * v[0].r + l1 * v[1].r + l2 * v[2].r;
                    fg = l0 * v[0].g + l1 * v[1].g + l2 * v[2].g;
                    fb = l0 * v[0].b + l1 * v[1].b + l2 * v[2].b;
                }
                const int ir = static_cast<int>(fr < 0 ? 0 : fr > 255 ? 255 : floor(fr));
                const int ig = static_cast<int>(fg < 0 ? 0 : fg > 255 ? 255 : floor(fg));
                const int ib = static_cast<int>(fb < 0 ? 0 : fb > 255 ? 255 : floor(fb));
                const int r5 = ((c >> 11) * (ir + 1)) >> 8, g6 = (((c >> 5) & 63) * (ig + 1)) >> 8, b5 = ((c & 31) * (ib + 1)) >> 8;
                c = static_cast<uint32_t>((r5 << 11) | (g6 << 5) | b5);
            }
            uint16_t& d = T.px[py * T.pitch + px];
            if (blend == RB_OPAQUE)
            {
                d = static_cast<uint16_t>(c);
            }
            else if (blend == RB_ALPHA)
            {
                const int r = ch_alpha(c >> 11, d >> 11, a32), g = ch_alpha((c >> 5) & 63, (d >> 5) & 63, a32), b = ch_alpha(c & 31, d & 31, a32);
                d = static_cast<uint16_t>((r << 11) | (g << 5) | b);
            }
            else
            {
                int r = (c >> 11) + (d >> 11), g = ((c >> 5) & 63) + ((d >> 5) & 63), b = (c & 31) + (d & 31);
                r = r > 31 ? 31 : r;
                g = g > 63 ? 63 : g;
                b = b > 31 ? 31 : b;
                d = static_cast<uint16_t>((r << 11) | (g << 5) | b);
            }
        }
    }
}
