#pragma once

// A tiny offline picture maker for mesh_cut_selftest (docs/MESH-CUT.md): triangles in, a .bmp out. One light from
// over the shoulder, a z-buffer, four samples a pixel. Nothing of the game: the made-up man, or (for the scratch
// folder only) what --install read.

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <vector>

#include "game/MeshCut.h"

namespace picture {

using tsv::meshcut::V3;

struct Tri {
    V3 p[3];
    uint8_t rgb[3][3];
};

// Looks along +y at the triangles (x right, z up), fitted to the frame; `turn` degrees about z and `tilt` down.
inline bool Write(const char* path, const std::vector<Tri>& tris, int width, int height, float turn, float tilt) {
    if (tris.empty()) return false;
    const float a = turn * 0.0174533f, b = tilt * 0.0174533f;
    const float ca = std::cos(a), sa = std::sin(a), cb = std::cos(b), sb = std::sin(b);
    const auto view = [&](V3 p) {  // x right, y down the view, z up
        const float x = ca * p.x + sa * p.y, y = -sa * p.x + ca * p.y;
        return V3{x, cb * y - sb * p.z, sb * y + cb * p.z};
    };
    float lo[2] = {1e30f, 1e30f}, hi[2] = {-1e30f, -1e30f};
    for (const Tri& t : tris) {
        for (V3 p : t.p) {
            const V3 v = view(p);
            lo[0] = std::min(lo[0], v.x);
            hi[0] = std::max(hi[0], v.x);
            lo[1] = std::min(lo[1], v.z);
            hi[1] = std::max(hi[1], v.z);
        }
    }
    const int W = width * 2, H = height * 2;
    const float scale = 0.94f * std::min(W / std::max(1e-3f, hi[0] - lo[0]), H / std::max(1e-3f, hi[1] - lo[1]));
    const float mx = 0.5f * (lo[0] + hi[0]), mz = 0.5f * (lo[1] + hi[1]);
    std::vector<float> depth(static_cast<size_t>(W) * H, 1e30f);
    std::vector<uint8_t> rgb(static_cast<size_t>(W) * H * 3, 246);
    const V3 light{-0.45f, -0.70f, 0.55f};
    for (const Tri& t : tris) {
        V3 v[3];
        float sx[3], sy[3];
        for (int k = 0; k < 3; ++k) {
            v[k] = view(t.p[k]);
            sx[k] = (v[k].x - mx) * scale + 0.5f * W;
            sy[k] = 0.5f * H - (v[k].z - mz) * scale;
        }
        V3 n = Cross(v[1] - v[0], v[2] - v[0]);
        const float l = Len(n);
        if (!(l > 0.0f)) continue;
        n = n * (1.0f / l);
        const bool back = n.y > 0.0f;  // seen from behind: an open sheet's inside
        if (back) n = n * -1.0f;
        const float shade = (0.38f + 0.68f * std::max(0.0f, Dot(n, light))) * (back ? 0.55f : 1.0f);
        const float area = (sx[1] - sx[0]) * (sy[2] - sy[0]) - (sx[2] - sx[0]) * (sy[1] - sy[0]);
        if (area == 0.0f) continue;
        const int x0 = std::max(0, static_cast<int>(std::min({sx[0], sx[1], sx[2]}))), x1 = std::min(W - 1, static_cast<int>(std::max({sx[0], sx[1], sx[2]})) + 1);
        const int y0 = std::max(0, static_cast<int>(std::min({sy[0], sy[1], sy[2]}))), y1 = std::min(H - 1, static_cast<int>(std::max({sy[0], sy[1], sy[2]})) + 1);
        for (int y = y0; y <= y1; ++y) {
            for (int x = x0; x <= x1; ++x) {
                const float px = x + 0.5f, py = y + 0.5f;
                const float w1 = ((px - sx[0]) * (sy[2] - sy[0]) - (sx[2] - sx[0]) * (py - sy[0])) / area;
                const float w2 = ((sx[1] - sx[0]) * (py - sy[0]) - (px - sx[0]) * (sy[1] - sy[0])) / area;
                const float w0 = 1.0f - w1 - w2;
                if (w0 < 0.0f || w1 < 0.0f || w2 < 0.0f) continue;
                const float d = w0 * v[0].y + w1 * v[1].y + w2 * v[2].y;
                const size_t at = static_cast<size_t>(y) * W + x;
                if (d >= depth[at]) continue;
                depth[at] = d;
                for (int k = 0; k < 3; ++k) {
                    const float c = (w0 * t.rgb[0][k] + w1 * t.rgb[1][k] + w2 * t.rgb[2][k]) * shade;
                    rgb[at * 3 + k] = static_cast<uint8_t>(std::clamp(c, 0.0f, 255.0f));
                }
            }
        }
    }
    FILE* f = std::fopen(path, "wb");
    if (!f) return false;
    const uint32_t row = (static_cast<uint32_t>(width) * 3 + 3) & ~3u, size = 54 + row * height;
    uint8_t head[54] = {'B', 'M'};
    const auto put = [&](int at, uint32_t v) {
        for (int k = 0; k < 4; ++k) head[at + k] = static_cast<uint8_t>(v >> (8 * k));
    };
    put(2, size);
    put(10, 54);
    put(14, 40);
    put(18, static_cast<uint32_t>(width));
    put(22, static_cast<uint32_t>(height));
    head[26] = 1;
    head[28] = 24;
    put(34, row * height);
    std::fwrite(head, 1, 54, f);
    std::vector<uint8_t> line(row, 0);
    for (int y = height - 1; y >= 0; --y) {
        for (int x = 0; x < width; ++x) {
            for (int k = 0; k < 3; ++k) {
                int s = 0;
                for (int q = 0; q < 4; ++q) s += rgb[((static_cast<size_t>(y) * 2 + q / 2) * W + x * 2 + q % 2) * 3 + k];
                line[x * 3 + 2 - k] = static_cast<uint8_t>(s / 4);
            }
        }
        std::fwrite(line.data(), 1, row, f);
    }
    std::fclose(f);
    return true;
}

}  // namespace picture
