#pragma once

// The dead samurai's light, baked once on the CPU (the owner, bout 407: "It looks unshaded"). The mod
// draws him itself (render/GadgetMesh.h), over the game's image, so none of the game's own shading
// reaches him: no shadow map, no ambient occlusion, no contact with the ground. Lit by the sun and the
// image's light alone (gadget_mesh.hlsl), a body lying on its back faces the sky almost everywhere and
// came out evenly lit, flat. He never moves once he has fallen, so what each point of him can see of
// the sky is worked out once, when he is read:
//
//   - a grid of 2 cm cells over him and the ground under him (the ground's rays, FallenRagdoll.h
//     Field), the cells his triangles pass through and those under the ground solid;
//   - from each vertex (each one once: the painter's list repeats them three a triangle), 32 rays over
//     the half of the sky its normal faces, cosine-weighted, each marched 40 cm through the grid;
//   - Vertex::o: w the share of them that got out (a near hit counts more than a far one), xyz the
//     mean way they got out (the bent normal); Vertex::m the same share for its back side (a thin plate
//     or a sleeve is seen from both: drawn two-sided). The shader takes the light from the sides times w and
//     lets the sun in only within the cone w is open around xyz (a bent cone): the crook of an arm,
//     the folds of the cloth and the side he lies on stay dark, whatever the sun's way.
//
// And his shade on the game's ground (GroundShade): a sheet of vertices on the ground around him (the
// same ground), each baked the same way against him alone, drawn black over the game's image by the
// light he takes from the ground there (Vertex::m kGroundShade), fading to nothing at its rim.
//
// Pure: no game, Windows or D3D code (gadget_mesh_selftest: the bake; the shader's use, on the device).

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <functional>
#include <unordered_map>
#include <vector>

#include "render/GadgetMeshData.h"

namespace tsv::meshocclusion {

namespace gm = tsv::gadgetmesh;

inline constexpr float kCellCm = 2.0f;      // the grid's cell
inline constexpr float kReachCm = 40.0f;    // each ray this long
inline constexpr int kRays = 32;            // a vertex's rays
inline constexpr size_t kMostCells = 8u << 20;  // 8 M cells (bytes) at most: else not baked
inline constexpr float kShadeRimCm = 45.0f;     // the ground's shade reaches this far past him
inline constexpr float kShadeStepCm = 8.0f;     // its vertices this far apart
inline constexpr float kShadeLiftCm = 1.5f;     // over the ground
inline constexpr float kDeepOpen = 0.35f;       // a vertex seeing less of the sky than this: deep shade

// The ground's height (z) at (x, y), the shape's own space, cm. Empty: no ground.
using Ground = std::function<float(float x, float y)>;

struct Stats {
    bool ok = false;
    const char* why = "";
    int unique = 0;           // vertices baked (each place and normal once)
    int cells[3] = {};        // the grid
    float meanOpen = 1.0f;    // the mean share of the sky, over the unique vertices
    float deepShare = 0.0f;   // the share of them under kDeepOpen
    int shadeVertices = 0;    // GroundShade's
    float shadeMost = 0.0f;   // its darkest (1 - the share of the sky at its darkest vertex)
};

namespace detail {

inline float Dot3(const float a[3], const float b[3]) { return a[0] * b[0] + a[1] * b[1] + a[2] * b[2]; }

// Two ways at right angles to a unit `n` (Duff et al. 2017, "Building an Orthonormal Basis, Revisited").
inline void Basis(const float n[3], float t[3], float b[3]) {
    const float s = n[2] >= 0.0f ? 1.0f : -1.0f;
    const float a = -1.0f / (s + n[2]);
    const float c = n[0] * n[1] * a;
    t[0] = 1.0f + s * n[0] * n[0] * a;
    t[1] = s * c;
    t[2] = -s * n[0];
    b[0] = c;
    b[1] = s + n[1] * n[1] * a;
    b[2] = -n[1];
}

// kRays ways over the half sky around +Z, cosine-weighted (Hammersley: an even spread, the same each run).
struct Rays {
    float d[kRays][3];
    Rays() {
        for (int i = 0; i < kRays; ++i) {
            uint32_t bits = static_cast<uint32_t>(i);
            bits = (bits << 16) | (bits >> 16);
            bits = ((bits & 0x55555555u) << 1) | ((bits & 0xAAAAAAAAu) >> 1);
            bits = ((bits & 0x33333333u) << 2) | ((bits & 0xCCCCCCCCu) >> 2);
            bits = ((bits & 0x0F0F0F0Fu) << 4) | ((bits & 0xF0F0F0F0u) >> 4);
            bits = ((bits & 0x00FF00FFu) << 8) | ((bits & 0xFF00FF00u) >> 8);
            const float u = (static_cast<float>(i) + 0.5f) / kRays;
            const float v = static_cast<float>(bits) * 2.3283064e-10f;
            const float r = std::sqrt(u), a = 6.2831853f * v;
            d[i][0] = r * std::cos(a);
            d[i][1] = r * std::sin(a);
            d[i][2] = std::sqrt(std::max(0.0f, 1.0f - u));
        }
    }
};

// The grid: bit 1 the shape's own triangles, bit 2 the ground.
struct Grid {
    float lo[3] = {};
    int n[3] = {};
    std::vector<uint8_t> cell;

    int Index(float x, float y, float z) const {
        const int i = static_cast<int>(std::floor((x - lo[0]) / kCellCm));
        const int j = static_cast<int>(std::floor((y - lo[1]) / kCellCm));
        const int k = static_cast<int>(std::floor((z - lo[2]) / kCellCm));
        if (i < 0 || j < 0 || k < 0 || i >= n[0] || j >= n[1] || k >= n[2]) return -1;
        return (k * n[1] + j) * n[0] + i;
    }
    // What is at a point (0 nothing, or outside the grid: below it, the ground when `ground`).
    uint8_t At(float x, float y, float z, uint8_t belowGrid) const {
        if (z < lo[2]) return belowGrid;
        const int at = Index(x, y, z);
        return at < 0 ? 0 : cell[static_cast<size_t>(at)];
    }
    void Mark(const float p[3], uint8_t bit) {
        const int at = Index(p[0], p[1], p[2]);
        if (at >= 0) cell[static_cast<size_t>(at)] |= bit;
    }
};

inline bool MakeGrid(const std::vector<gm::Vertex>& v, const Ground& ground, const float extra[2][2], Grid* g,
                     const char** why) {
    float lo[3] = {1e30f, 1e30f, 1e30f}, hi[3] = {-1e30f, -1e30f, -1e30f};
    for (const gm::Vertex& x : v) {
        for (int k = 0; k < 3; ++k) {
            lo[k] = std::min(lo[k], x.p[k]);
            hi[k] = std::max(hi[k], x.p[k]);
        }
    }
    if (!(lo[0] <= hi[0]) || !std::isfinite(lo[0] + lo[1] + lo[2] + hi[0] + hi[1] + hi[2])) {
        return (*why = "no vertices, or not numbers", false);
    }
    // Room for the rays all round (and the ground's shade), the ground under it all.
    for (int k = 0; k < 2; ++k) {
        lo[k] = std::min(lo[k], extra[k][0]) - kReachCm;
        hi[k] = std::max(hi[k], extra[k][1]) + kReachCm;
    }
    float groundLo = lo[2];
    if (ground) {
        for (float x = lo[0]; x <= hi[0]; x += 4.0f * kCellCm) {
            for (float y = lo[1]; y <= hi[1]; y += 4.0f * kCellCm) {
                const float h = ground(x, y);
                if (std::isfinite(h)) groundLo = std::min(groundLo, h);
            }
        }
    }
    lo[2] = std::min(lo[2], groundLo) - 2.0f * kCellCm;
    hi[2] += kReachCm;
    for (int k = 0; k < 3; ++k) {
        g->lo[k] = lo[k];
        g->n[k] = static_cast<int>(std::ceil((hi[k] - lo[k]) / kCellCm)) + 1;
    }
    const size_t cells = static_cast<size_t>(g->n[0]) * g->n[1] * g->n[2];
    if (cells > kMostCells) return (*why = "too big for the grid", false);
    g->cell.assign(cells, 0);
    // The ground: every cell whose middle is under it.
    if (ground) {
        for (int j = 0; j < g->n[1]; ++j) {
            for (int i = 0; i < g->n[0]; ++i) {
                const float x = g->lo[0] + (i + 0.5f) * kCellCm, y = g->lo[1] + (j + 0.5f) * kCellCm;
                const float h = ground(x, y);
                if (!std::isfinite(h)) continue;
                for (int k = 0; k < g->n[2]; ++k) {
                    if (g->lo[2] + (k + 0.5f) * kCellCm >= h) break;
                    g->cell[(static_cast<size_t>(k) * g->n[1] + j) * g->n[0] + i] |= 2;
                }
            }
        }
    }
    // The triangles: points over each, half a cell apart.
    for (size_t t = 0; t + 2 < v.size(); t += 3) {
        const float* a = v[t].p;
        const float* b = v[t + 1].p;
        const float* c = v[t + 2].p;
        float most = 0.0f;
        for (int k = 0; k < 3; ++k) {
            most = std::max({most, std::fabs(b[k] - a[k]), std::fabs(c[k] - a[k]), std::fabs(c[k] - b[k])});
        }
        const int steps = std::min(200, std::max(1, static_cast<int>(std::ceil(most / (0.5f * kCellCm)))));
        for (int i = 0; i <= steps; ++i) {
            for (int j = 0; i + j <= steps; ++j) {
                const float u = static_cast<float>(i) / steps, w = static_cast<float>(j) / steps;
                const float p[3] = {a[0] + (b[0] - a[0]) * u + (c[0] - a[0]) * w,
                                    a[1] + (b[1] - a[1]) * u + (c[1] - a[1]) * w,
                                    a[2] + (b[2] - a[2]) * u + (c[2] - a[2]) * w};
                g->Mark(p, 1);
            }
        }
    }
    return true;
}

// One point's sky: `open` the share (near hits weigh more), `bent` the mean way out (unit). `solid`:
// the bits that stop a ray; below the grid the ground stops it when `solid` has bit 2.
inline void Sky(const Grid& g, const Rays& rays, const float p[3], const float n[3], uint8_t solid, float* open,
                float bent[3]) {
    float t[3], b[3];
    Basis(n, t, b);
    float sum[3] = {}, seen = 0.0f;
    const float start = 1.0f * kCellCm, step = 0.5f * kCellCm;
    const uint8_t below = static_cast<uint8_t>(solid & 2);
    for (int r = 0; r < kRays; ++r) {
        const float* l = rays.d[r];
        const float d[3] = {t[0] * l[0] + b[0] * l[1] + n[0] * l[2], t[1] * l[0] + b[1] * l[1] + n[1] * l[2],
                            t[2] * l[0] + b[2] * l[1] + n[2] * l[2]};
        // From a cell off the surface (its own cell is solid), along the ray.
        const float o[3] = {p[0] + n[0] * start, p[1] + n[1] * start, p[2] + n[2] * start};
        float through = 1.0f;
        for (float s = 0.5f * kCellCm; s <= kReachCm; s += step) {
            if (g.At(o[0] + d[0] * s, o[1] + d[1] * s, o[2] + d[2] * s, below) & solid) {
                const float f = s / kReachCm;
                through = f;  // a near hit blocks all of the ray, a far one less
                break;
            }
        }
        seen += through;
        for (int k = 0; k < 3; ++k) sum[k] += d[k] * through;
    }
    *open = seen / kRays;
    const float len = std::sqrt(Dot3(sum, sum));
    for (int k = 0; k < 3; ++k) bent[k] = len > 1e-3f ? sum[k] / len : n[k];
}

}  // namespace detail

// Bakes Vertex::o of `vertices` (three a triangle; the shape's own space, Z up) against themselves and
// `ground`. When `shade` is given, also his shade on the ground (GroundShade's sheet, three a triangle)
// into it. False (Stats::why) when nothing could be baked: the vertices keep o (0, 0, 0, 1), unbaked.
inline bool Bake(std::vector<gm::Vertex>* vertices, const Ground& ground, std::vector<gm::Vertex>* shade,
                 Stats* stats) {
    *stats = Stats{};
    if (!vertices || vertices->empty() || vertices->size() % 3 != 0) {
        stats->why = "no triangles";
        return false;
    }
    // The shade's sheet: over his footprint and kShadeRimCm past it.
    float foot[2][2] = {{1e30f, -1e30f}, {1e30f, -1e30f}};
    for (const gm::Vertex& x : *vertices) {
        for (int k = 0; k < 2; ++k) {
            foot[k][0] = std::min(foot[k][0], x.p[k]);
            foot[k][1] = std::max(foot[k][1], x.p[k]);
        }
    }
    const float sheet[2][2] = {{foot[0][0] - kShadeRimCm, foot[0][1] + kShadeRimCm},
                               {foot[1][0] - kShadeRimCm, foot[1][1] + kShadeRimCm}};
    detail::Grid g;
    if (!detail::MakeGrid(*vertices, ground, shade && ground ? sheet : foot, &g, &stats->why)) return false;
    for (int k = 0; k < 3; ++k) stats->cells[k] = g.n[k];
    static const detail::Rays rays;
    // Each place and normal once (the list repeats them, three a triangle).
    std::unordered_map<uint64_t, uint32_t> seen;
    seen.reserve(vertices->size() / 3);
    std::vector<uint32_t> first;
    first.reserve(vertices->size() / 3);
    double openSum = 0.0;
    int deep = 0;
    for (gm::Vertex& v : *vertices) {
        uint64_t key = 1469598103934665603ull;
        const auto mix = [&key](float f) {
            key ^= static_cast<uint64_t>(static_cast<int64_t>(std::lround(f)));
            key *= 1099511628211ull;
        };
        for (int k = 0; k < 3; ++k) mix(v.p[k] * 100.0f);
        for (int k = 0; k < 3; ++k) mix(v.n[k] * 1000.0f);
        const auto it = seen.find(key);
        if (it != seen.end()) {
            const gm::Vertex& same = (*vertices)[first[it->second]];
            for (int k = 0; k < 4; ++k) v.o[k] = same.o[k];
            v.m = same.m;
            continue;
        }
        const size_t at = static_cast<size_t>(&v - vertices->data());
        seen.emplace(key, static_cast<uint32_t>(first.size()));
        first.push_back(static_cast<uint32_t>(at));
        float n[3] = {v.n[0], v.n[1], v.n[2]};
        const float l = std::sqrt(detail::Dot3(n, n));
        if (!(l > 1e-4f)) {
            n[0] = n[1] = 0.0f;
            n[2] = 1.0f;
        } else {
            for (float& c : n) c /= l;
        }
        float open = 1.0f, bent[3];
        detail::Sky(g, rays, v.p, n, ground ? 3 : 1, &open, bent);
        for (int k = 0; k < 3; ++k) v.o[k] = bent[k];
        v.o[3] = open;
        // Its back side's sky (a thin plate's or a sleeve's inside), in Vertex::m: a baked shape has no
        // bare metal (the shader reads m as this for it).
        const float back[3] = {-n[0], -n[1], -n[2]};
        float openBack = 1.0f, bentBack[3];
        detail::Sky(g, rays, v.p, back, ground ? 3 : 1, &openBack, bentBack);
        v.m = openBack;
        openSum += open;
        deep += open < kDeepOpen;
    }
    stats->unique = static_cast<int>(first.size());
    stats->meanOpen = first.empty() ? 1.0f : static_cast<float>(openSum / first.size());
    stats->deepShare = first.empty() ? 0.0f : static_cast<float>(deep) / first.size();
    // The shade on the ground: a sheet on it, each vertex's sky against him alone (not the ground it
    // lies on), its rim open (none: no edge shows). Up its slope's normal.
    if (shade && ground) {
        shade->clear();
        const int nx = static_cast<int>(std::ceil((sheet[0][1] - sheet[0][0]) / kShadeStepCm)) + 1;
        const int ny = static_cast<int>(std::ceil((sheet[1][1] - sheet[1][0]) / kShadeStepCm)) + 1;
        std::vector<gm::Vertex> grid(static_cast<size_t>(nx) * ny);
        for (int j = 0; j < ny; ++j) {
            for (int i = 0; i < nx; ++i) {
                gm::Vertex& v = grid[static_cast<size_t>(j) * nx + i];
                const float x = sheet[0][0] + i * kShadeStepCm, y = sheet[1][0] + j * kShadeStepCm;
                const float h = ground(x, y);
                const float hx = ground(x + 5.0f, y) - ground(x - 5.0f, y);
                const float hy = ground(x, y + 5.0f) - ground(x, y - 5.0f);
                float n[3] = {-hx / 10.0f, -hy / 10.0f, 1.0f};
                const float l = std::sqrt(detail::Dot3(n, n));
                for (float& c : n) c /= l;
                v.p[0] = x;
                v.p[1] = y;
                v.p[2] = (std::isfinite(h) ? h : 0.0f) + kShadeLiftCm;
                for (int k = 0; k < 3; ++k) v.n[k] = n[k];
                v.m = gm::kGroundShade;
                float open = 1.0f, bent[3];
                detail::Sky(g, rays, v.p, n, 1, &open, bent);
                // To nothing at the rim: open and up there.
                const float edge = std::min({static_cast<float>(i), static_cast<float>(j),
                                             static_cast<float>(nx - 1 - i), static_cast<float>(ny - 1 - j)});
                const float keep = std::min(1.0f, edge / 2.0f);
                open = 1.0f - keep * (1.0f - open);
                float b[3];
                for (int k = 0; k < 3; ++k) b[k] = n[k] + keep * (bent[k] - n[k]);
                const float bl = std::sqrt(detail::Dot3(b, b));
                for (int k = 0; k < 3; ++k) v.o[k] = bl > 1e-4f ? b[k] / bl : n[k];
                v.o[3] = open;
                stats->shadeMost = std::max(stats->shadeMost, 1.0f - open);
            }
        }
        for (int j = 0; j + 1 < ny; ++j) {
            for (int i = 0; i + 1 < nx; ++i) {
                const gm::Vertex& a = grid[static_cast<size_t>(j) * nx + i];
                const gm::Vertex& b = grid[static_cast<size_t>(j) * nx + i + 1];
                const gm::Vertex& c = grid[static_cast<size_t>(j + 1) * nx + i];
                const gm::Vertex& d = grid[static_cast<size_t>(j + 1) * nx + i + 1];
                // A cell all open is left out (most of the sheet: nothing to darken).
                if (a.o[3] > 0.999f && b.o[3] > 0.999f && c.o[3] > 0.999f && d.o[3] > 0.999f) continue;
                for (const gm::Vertex* q : {&a, &b, &d, &a, &d, &c}) shade->push_back(*q);
            }
        }
        stats->shadeVertices = static_cast<int>(shade->size());
    }
    stats->ok = true;
    return true;
}

}  // namespace tsv::meshocclusion
