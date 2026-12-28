#pragma once

// What a player would see INTO on a cut body, for slicing's tests: its pieces drawn on the CPU with a z-buffer, each
// triangle from both sides. Where the nearest surface is one seen from behind, there is a hole: the game draws no back
// of a coat, so the eye goes through it. Counted from in front of the cut face and from the sides; a picture too (.ppm), the
// backs in magenta. Made-up bodies only.

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <string>
#include <vector>

#include "game/Ragdoll.h"

namespace holes {

using tsv::ragdoll::Cross;
using tsv::ragdoll::Dot;
using tsv::ragdoll::Unit;
using tsv::ragdoll::V3;
using tsv::ragdoll::Vec3;

struct Tri {
    Vec3 p[3];  // counter-clockwise from outside
    uint8_t rgb[3] = {150, 160, 176};
};
struct Seen {
    int covered = 0, into = 0;  // pixels
    float Share() const { return covered ? static_cast<float>(into) / static_cast<float>(covered) : 0.0f; }
};
struct Picture {
    int size = 0;
    std::vector<uint8_t> rgb;
};

// Along `look`, `centre` in the middle, `half` (m) to each side.
inline Seen Look(const std::vector<Tri>& tris, Vec3 look, Vec3 centre, float half, int size = 200, Picture* out = nullptr) {
    look = Unit(look, V3(1, 0, 0));
    const Vec3 right = Unit(Cross(look, std::fabs(look.z) < 0.95f ? V3(0, 0, 1) : V3(1, 0, 0)), V3(1, 0, 0)), up = Cross(right, look);
    const float scale = 0.5f * static_cast<float>(size) / half, middle = 0.5f * static_cast<float>(size);
    const size_t n = static_cast<size_t>(size) * static_cast<size_t>(size);
    std::vector<float> depth(n, 1e30f);
    std::vector<uint8_t> kind(n, 0);
    if (out) out->size = size, out->rgb.assign(n * 3, 236);
    const Vec3 light = Unit(look * -1.0f + up * 0.7f + right * 0.4f, V3(0, 0, 1));
    for (const Tri& t : tris) {
        float x[3], y[3], d[3];
        for (int k = 0; k < 3; ++k) {
            const Vec3 v = t.p[k] - centre;
            x[k] = middle + Dot(v, right) * scale;
            y[k] = middle - Dot(v, up) * scale;
            d[k] = Dot(v, look);
        }
        const float area = (x[1] - x[0]) * (y[2] - y[0]) - (x[2] - x[0]) * (y[1] - y[0]);
        if (area == 0.0f) continue;
        const Vec3 normal = Unit(Cross(t.p[1] - t.p[0], t.p[2] - t.p[0]), V3(0, 0, 1));
        const bool back = Dot(normal, look) > 0.0f;
        const float shade = 0.45f + 0.55f * std::fabs(Dot(normal, light));
        const int x0 = std::max(0, static_cast<int>(std::min({x[0], x[1], x[2]}))), x1 = std::min(size - 1, static_cast<int>(std::max({x[0], x[1], x[2]})) + 1);
        const int y0 = std::max(0, static_cast<int>(std::min({y[0], y[1], y[2]}))), y1 = std::min(size - 1, static_cast<int>(std::max({y[0], y[1], y[2]})) + 1);
        for (int py = y0; py <= y1; ++py) {
            for (int px = x0; px <= x1; ++px) {
                const float cx = static_cast<float>(px) + 0.5f, cy = static_cast<float>(py) + 0.5f;
                const float b = ((cx - x[0]) * (y[2] - y[0]) - (x[2] - x[0]) * (cy - y[0])) / area;
                const float c = ((x[1] - x[0]) * (cy - y[0]) - (cx - x[0]) * (y[1] - y[0])) / area, a = 1.0f - b - c;
                if (a < 0.0f || b < 0.0f || c < 0.0f) continue;
                const float at = a * d[0] + b * d[1] + c * d[2];
                const size_t i = static_cast<size_t>(py) * static_cast<size_t>(size) + static_cast<size_t>(px);
                if (at >= depth[i] - (back ? 0.0005f : -0.0002f)) continue;  // of two at one depth the front is seen
                depth[i] = at;
                kind[i] = back ? 2 : 1;
                if (!out) continue;
                for (int k = 0; k < 3; ++k) {
                    out->rgb[i * 3 + static_cast<size_t>(k)] =
                        static_cast<uint8_t>(std::min(255.0f, back ? (k == 1 ? 0.0f : 255.0f) * shade : static_cast<float>(t.rgb[k]) * shade * 1.1f));
                }
            }
        }
    }
    Seen s;
    for (const uint8_t k : kind) s.covered += k != 0, s.into += k == 2;
    return s;
}

// A cut face of the plane (its normal out of the piece) from in front of it, from 26 and from 52 degrees beside that.
inline Seen LookAtFace(const std::vector<Tri>& piece, Vec3 point, Vec3 out, std::vector<Picture>* pictures = nullptr) {
    Vec3 lo = V3(1e9f, 1e9f, 1e9f), hi = lo * -1.0f;
    int on = 0;
    for (const Tri& t : piece) {
        for (const Vec3& p : t.p) {
            if (std::fabs(Dot(p - point, out)) > 0.002f) continue;
            lo = V3(std::min(lo.x, p.x), std::min(lo.y, p.y), std::min(lo.z, p.z));
            hi = V3(std::max(hi.x, p.x), std::max(hi.y, p.y), std::max(hi.z, p.z));
            ++on;
        }
    }
    Seen all;
    if (on < 3) return all;
    const Vec3 a = tsv::ragdoll::Perpendicular(out), b = Cross(out, a);
    for (int v = 0; v < 5; ++v) {
        const float beside = v == 0 ? 0.0f : v < 3 ? 0.45f : 0.9f;
        const Vec3 look = out * -std::cos(beside) + (v % 2 ? a : b) * (v > 2 ? -std::sin(beside) : std::sin(beside));
        Picture p;
        const Seen s = Look(piece, look, (lo + hi) * 0.5f, std::max(0.04f, 0.6f * tsv::ragdoll::Length(hi - lo)), pictures ? 320 : 200, pictures ? &p : nullptr);
        all.covered += s.covered;
        all.into += s.into;
        if (pictures) pictures->push_back(std::move(p));
    }
    return all;
}

// Pictures side by side, as many a row as `across`.
inline bool Save(const std::string& path, const std::vector<Picture>& p, int across) {
    if (p.empty()) return false;
    const int s = p[0].size, rows = (static_cast<int>(p.size()) + across - 1) / across;
    std::vector<uint8_t> all(static_cast<size_t>(s) * across * s * rows * 3, 255);
    for (size_t i = 0; i < p.size(); ++i) {
        const size_t ox = i % static_cast<size_t>(across) * s, oy = i / static_cast<size_t>(across) * s;
        for (int y = 0; y < s; ++y) {
            std::copy_n(&p[i].rgb[static_cast<size_t>(y) * s * 3], static_cast<size_t>(s) * 3, &all[((oy + y) * s * across + ox) * 3]);
        }
    }
    FILE* f = std::fopen(path.c_str(), "wb");
    if (!f) return false;
    std::fprintf(f, "P6\n%d %d\n255\n", s * across, s * rows);
    std::fwrite(all.data(), 1, all.size(), f);
    std::fclose(f);
    return true;
}

}  // namespace holes
