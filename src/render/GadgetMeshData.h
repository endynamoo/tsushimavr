#pragma once

// The torso gadgets' own meshes (the owner, 2026-12-03: "make sure our gadgets have meshes
// visible", "they should attach to the hand naturally"): a gourd, a kunai, a sticky bomb and a
// smoke bomb, built here from a few numbers, in cm. No game code, so it can be tested on its
// own (gadget_mesh_selftest).
//
// Each shape's +Z is the axis a fist closes around, and its 0 is where the fist is: the
// gourd's waist, the kunai's handle, a bomb's middle. In the hand, that axis goes where the
// katana's hilt goes (render/GadgetMesh.h, HeldPlace), so a gadget sits in Jin's fist as the
// sword does.

#include <cmath>
#include <cstdint>
#include <cstring>
#include <vector>

namespace tsv::gadgetmesh {

// kKunaiWorn: the kunai on his chest strap (the game's bound pair when it is loaded; else the
// one kunai, as kKunai).
enum Shape { kGourd = 0, kKunai, kSticky, kSmoke, kKunaiWorn, kShapes };

struct Vertex {
    float p[3];  // cm
    float n[3];  // unit, out of the surface
    float c[3];  // colour, 0 to 1
};

struct Range {
    uint32_t first = 0;
    uint32_t count = 0;  // vertices, three a triangle
};

namespace detail {

inline constexpr float kPi = 3.14159265f;

inline void Push(std::vector<Vertex>* out, const float p[3], const float n[3], const float c[3]) {
    Vertex v{};
    for (int k = 0; k < 3; ++k) {
        v.p[k] = p[k];
        v.n[k] = n[k];
        v.c[k] = c[k];
    }
    out->push_back(v);
}

inline void Normalize(float v[3]) {
    const float l = std::sqrt(v[0] * v[0] + v[1] * v[1] + v[2] * v[2]);
    if (l > 1.0e-6f) {
        v[0] /= l;
        v[1] /= l;
        v[2] /= l;
    }
}

struct Ring {
    float r;     // cm from the axis
    float z;     // cm along it
    float c[3];  // its colour
};

// Turns a profile (bottom to top) around Z. Smooth normals from the profile's slope.
inline void Lathe(const Ring* rings, int count, int segments, std::vector<Vertex>* out) {
    std::vector<float> nr(count), nz(count);
    for (int i = 0; i < count; ++i) {
        const int a = i > 0 ? i - 1 : i;
        const int b = i < count - 1 ? i + 1 : i;
        const float dr = rings[b].r - rings[a].r;
        const float dz = rings[b].z - rings[a].z;
        float n[3] = {dz, 0.0f, -dr};  // the slope turned outward
        Normalize(n);
        nr[i] = n[0];
        nz[i] = n[2];
    }
    for (int i = 0; i + 1 < count; ++i) {
        for (int s = 0; s < segments; ++s) {
            const float a0 = 2.0f * kPi * static_cast<float>(s) / static_cast<float>(segments);
            const float a1 = 2.0f * kPi * static_cast<float>(s + 1) / static_cast<float>(segments);
            const float c0 = std::cos(a0), s0 = std::sin(a0), c1 = std::cos(a1), s1 = std::sin(a1);
            const Ring& lo = rings[i];
            const Ring& hi = rings[i + 1];
            const float p00[3] = {lo.r * c0, lo.r * s0, lo.z};
            const float p01[3] = {lo.r * c1, lo.r * s1, lo.z};
            const float p10[3] = {hi.r * c0, hi.r * s0, hi.z};
            const float p11[3] = {hi.r * c1, hi.r * s1, hi.z};
            const float n00[3] = {nr[i] * c0, nr[i] * s0, nz[i]};
            const float n01[3] = {nr[i] * c1, nr[i] * s1, nz[i]};
            const float n10[3] = {nr[i + 1] * c0, nr[i + 1] * s0, nz[i + 1]};
            const float n11[3] = {nr[i + 1] * c1, nr[i + 1] * s1, nz[i + 1]};
            if (lo.r > 1.0e-4f) {
                Push(out, p00, n00, lo.c);
                Push(out, p01, n01, lo.c);
                Push(out, p11, n11, hi.c);
            }
            if (hi.r > 1.0e-4f) {
                Push(out, p00, n00, lo.c);
                Push(out, p11, n11, hi.c);
                Push(out, p10, n10, hi.c);
            }
        }
    }
}

inline void Sphere(float radius, float lift, int segments, int rows, const float c[3],
                   std::vector<Vertex>* out) {
    std::vector<Ring> rings;
    for (int i = 0; i <= rows; ++i) {
        const float a = kPi * (static_cast<float>(i) / static_cast<float>(rows) - 0.5f);
        rings.push_back({radius * std::cos(a), lift + radius * std::sin(a), {c[0], c[1], c[2]}});
    }
    rings.front().r = 0.0f;
    rings.back().r = 0.0f;
    Lathe(rings.data(), static_cast<int>(rings.size()), segments, out);
}

inline void Cylinder(float radius, float z0, float z1, int segments, const float c[3],
                     std::vector<Vertex>* out) {
    const Ring rings[] = {{0.0f, z0, {c[0], c[1], c[2]}},
                          {radius, z0, {c[0], c[1], c[2]}},
                          {radius, z1, {c[0], c[1], c[2]}},
                          {0.0f, z1, {c[0], c[1], c[2]}}};
    Lathe(rings, 4, segments, out);
}

// A ring in the XZ plane around (0, 0, z): the kunai's pommel.
inline void Torus(float major, float minor, float z, int around, int tube, const float c[3],
                  std::vector<Vertex>* out) {
    const auto point = [&](int i, int j, float p[3], float n[3]) {
        const float a = 2.0f * kPi * static_cast<float>(i) / static_cast<float>(around);
        const float b = 2.0f * kPi * static_cast<float>(j) / static_cast<float>(tube);
        const float ca = std::cos(a), sa = std::sin(a), cb = std::cos(b), sb = std::sin(b);
        n[0] = ca * cb;
        n[1] = sb;
        n[2] = sa * cb;
        p[0] = (major + minor * cb) * ca;
        p[1] = minor * sb;
        p[2] = z + (major + minor * cb) * sa;
    };
    for (int i = 0; i < around; ++i) {
        for (int j = 0; j < tube; ++j) {
            float p[4][3], n[4][3];
            point(i, j, p[0], n[0]);
            point(i + 1, j, p[1], n[1]);
            point(i + 1, j + 1, p[2], n[2]);
            point(i, j + 1, p[3], n[3]);
            Push(out, p[0], n[0], c);
            Push(out, p[1], n[1], c);
            Push(out, p[2], n[2], c);
            Push(out, p[0], n[0], c);
            Push(out, p[2], n[2], c);
            Push(out, p[3], n[3], c);
        }
    }
}

// The kunai's blade: a flat diamond, `width` across and a quarter of that thick, from `z0`
// to its point. Flat faces.
inline void Blade(const float (*shape)[2], int count, const float c[3], std::vector<Vertex>* out) {
    // shape[i] = {z, half width}; the last one is the point (width 0).
    for (int i = 0; i + 1 < count; ++i) {
        const float z0 = shape[i][0], w0 = shape[i][1], t0 = 0.25f * w0;
        const float z1 = shape[i + 1][0], w1 = shape[i + 1][1], t1 = 0.25f * w1;
        // Four faces: (+x,+y), (-x,+y), (-x,-y), (+x,-y).
        for (int q = 0; q < 4; ++q) {
            const float sx = (q == 0 || q == 3) ? 1.0f : -1.0f;
            const float sy = (q == 0 || q == 1) ? 1.0f : -1.0f;
            const float a0[3] = {sx * w0, 0.0f, z0}, b0[3] = {0.0f, sy * t0, z0};
            const float a1[3] = {sx * w1, 0.0f, z1}, b1[3] = {0.0f, sy * t1, z1};
            // The face's normal: across the edge and the side.
            const float e1[3] = {b0[0] - a0[0], b0[1] - a0[1], b0[2] - a0[2]};
            const float e2[3] = {a1[0] - a0[0], a1[1] - a0[1], a1[2] - a0[2]};
            float n[3] = {e1[1] * e2[2] - e1[2] * e2[1], e1[2] * e2[0] - e1[0] * e2[2],
                          e1[0] * e2[1] - e1[1] * e2[0]};
            Normalize(n);
            // Outward: the same side as the face's middle.
            const float mid[3] = {sx * w0, sy * t0, 0.0f};
            if (n[0] * mid[0] + n[1] * mid[1] < 0.0f) {
                n[0] = -n[0];
                n[1] = -n[1];
                n[2] = -n[2];
            }
            Push(out, a0, n, c);
            Push(out, b0, n, c);
            Push(out, a1, n, c);
            if (w1 > 1.0e-4f) {
                Push(out, b0, n, c);
                Push(out, b1, n, c);
                Push(out, a1, n, c);
            }
        }
    }
}

}  // namespace detail

// All four shapes, one after another in `out`.
inline void Build(std::vector<Vertex>* out, Range ranges[kShapes]) {
    using namespace detail;
    out->clear();
    // The gourd: a big bulb below the waist (where the fist goes), a small one above, a
    // neck and a wooden stopper; a red cord round the waist.
    {
        ranges[kGourd].first = static_cast<uint32_t>(out->size());
        const float body[3] = {0.66f, 0.48f, 0.24f};
        const float cord[3] = {0.50f, 0.13f, 0.08f};
        const float wood[3] = {0.30f, 0.18f, 0.10f};
        const Ring rings[] = {
            {0.0f, -11.2f, {body[0], body[1], body[2]}}, {2.6f, -10.8f, {body[0], body[1], body[2]}},
            {4.4f, -9.6f, {body[0], body[1], body[2]}},  {5.2f, -7.6f, {body[0], body[1], body[2]}},
            {5.2f, -5.6f, {body[0], body[1], body[2]}},  {4.5f, -3.6f, {body[0], body[1], body[2]}},
            {3.1f, -1.8f, {body[0], body[1], body[2]}},  {2.5f, -0.7f, {cord[0], cord[1], cord[2]}},
            {2.5f, 0.7f, {cord[0], cord[1], cord[2]}},   {3.0f, 1.6f, {body[0], body[1], body[2]}},
            {3.5f, 3.0f, {body[0], body[1], body[2]}},   {3.6f, 4.6f, {body[0], body[1], body[2]}},
            {3.0f, 6.0f, {body[0], body[1], body[2]}},   {1.8f, 7.0f, {body[0], body[1], body[2]}},
            {1.3f, 7.6f, {body[0], body[1], body[2]}},   {1.3f, 9.0f, {body[0], body[1], body[2]}},
            {1.7f, 9.2f, {wood[0], wood[1], wood[2]}},   {1.7f, 10.8f, {wood[0], wood[1], wood[2]}},
            {1.2f, 11.3f, {wood[0], wood[1], wood[2]}},  {0.0f, 11.4f, {wood[0], wood[1], wood[2]}},
        };
        Lathe(rings, static_cast<int>(sizeof(rings) / sizeof(rings[0])), 18, out);
        ranges[kGourd].count = static_cast<uint32_t>(out->size()) - ranges[kGourd].first;
    }
    // The kunai: a cord-wrapped handle in the fist, a ring below it, the blade above.
    {
        ranges[kKunai].first = static_cast<uint32_t>(out->size());
        const float wrap[3] = {0.16f, 0.14f, 0.13f};
        const float steel[3] = {0.70f, 0.72f, 0.76f};
        Cylinder(0.85f, -4.5f, 4.5f, 10, wrap, out);
        Torus(1.5f, 0.35f, -6.3f, 14, 6, steel, out);
        const float blade[][2] = {{4.5f, 0.9f}, {7.0f, 1.5f}, {10.0f, 1.4f}, {16.5f, 0.0f}};
        Blade(blade, 4, steel, out);
        ranges[kKunai].count = static_cast<uint32_t>(out->size()) - ranges[kKunai].first;
    }
    // The sticky bomb: a dark ball with a fuse.
    {
        ranges[kSticky].first = static_cast<uint32_t>(out->size());
        const float dark[3] = {0.22f, 0.22f, 0.25f};
        const float fuse[3] = {0.60f, 0.48f, 0.30f};
        Sphere(3.3f, 0.0f, 16, 10, dark, out);
        Cylinder(0.4f, 3.0f, 4.8f, 8, fuse, out);
        ranges[kSticky].count = static_cast<uint32_t>(out->size()) - ranges[kSticky].first;
    }
    // The smoke bomb: a pale clay ball with a cork.
    {
        ranges[kSmoke].first = static_cast<uint32_t>(out->size());
        const float clay[3] = {0.82f, 0.78f, 0.70f};
        const float cork[3] = {0.45f, 0.30f, 0.17f};
        Sphere(3.3f, 0.0f, 16, 10, clay, out);
        Cylinder(1.0f, 2.9f, 4.1f, 10, cork, out);
        ranges[kSmoke].count = static_cast<uint32_t>(out->size()) - ranges[kSmoke].first;
    }
    // Worn, the kunai is the same one until the game's pair is loaded.
    {
        ranges[kKunaiWorn].first = static_cast<uint32_t>(out->size());
        const Range kunai = ranges[kKunai];
        for (uint32_t i = 0; i < kunai.count; ++i) {
            out->push_back((*out)[kunai.first + i]);
        }
        ranges[kKunaiWorn].count = kunai.count;
    }
}

// The game's own models (assets/gadget_models.bin, made by tools/gadget_models.py from the
// game's meshes): b"TGMS", version 1, a count, then per shape its id, its vertex count and
// that many vertices of 9 floats, three a triangle. False, and nothing taken, when the file is
// not that. A shape may be missing; an unknown id is skipped.
inline bool ParseModels(const uint8_t* data, size_t size, std::vector<Vertex> models[kShapes],
                        bool got[kShapes]) {
    for (int s = 0; s < kShapes; ++s) {
        models[s].clear();
        got[s] = false;
    }
    const auto u32 = [&](size_t at, uint32_t* v) {
        if (at + 4 > size) {
            return false;
        }
        std::memcpy(v, data + at, 4);
        return true;
    };
    uint32_t version = 0, count = 0;
    if (!data || size < 12 || std::memcmp(data, "TGMS", 4) != 0 || !u32(4, &version) ||
        version != 1 || !u32(8, &count) || count > 64) {
        return false;
    }
    size_t at = 12;
    for (uint32_t i = 0; i < count; ++i) {
        uint32_t id = 0, vertices = 0;
        if (!u32(at, &id) || !u32(at + 4, &vertices) || vertices % 3 != 0 ||
            vertices > 200000) {
            return false;
        }
        at += 8;
        const size_t bytes = static_cast<size_t>(vertices) * 9 * sizeof(float);
        if (at + bytes > size) {
            return false;
        }
        if (id < static_cast<uint32_t>(kShapes)) {
            std::vector<Vertex>& out = models[id];
            out.resize(vertices);
            for (uint32_t v = 0; v < vertices; ++v) {
                float f[9];
                std::memcpy(f, data + at + static_cast<size_t>(v) * 36, 36);
                for (int k = 0; k < 3; ++k) {
                    out[v].p[k] = f[k];
                    out[v].n[k] = f[3 + k];
                    out[v].c[k] = f[6 + k] < 0.0f ? 0.0f : (f[6 + k] > 1.0f ? 1.0f : f[6 + k]);
                }
                for (float x : f) {
                    if (!std::isfinite(x)) {
                        return false;
                    }
                }
            }
            got[id] = vertices > 0;
        }
        at += bytes;
    }
    return true;
}

// Our shapes, with each one the game's file has in its place.
inline void Compose(const std::vector<Vertex>& built, const Range builtRanges[kShapes],
                    const std::vector<Vertex> models[kShapes], const bool got[kShapes],
                    std::vector<Vertex>* out, Range ranges[kShapes]) {
    out->clear();
    for (int s = 0; s < kShapes; ++s) {
        ranges[s].first = static_cast<uint32_t>(out->size());
        if (got[s]) {
            out->insert(out->end(), models[s].begin(), models[s].end());
        } else {
            const Range r = builtRanges[s];
            out->insert(out->end(), built.begin() + r.first, built.begin() + r.first + r.count);
        }
        ranges[s].count = static_cast<uint32_t>(out->size()) - ranges[s].first;
    }
}

// A shape in the world: its 0 at `origin` and its X, Y, Z along `x`, `y`, `z` (unit,
// at right angles; game world, cm).
struct Placed {
    int shape = -1;
    float origin[3] = {};
    float x[3] = {1.0f, 0.0f, 0.0f};
    float y[3] = {0.0f, 1.0f, 0.0f};
    float z[3] = {0.0f, 0.0f, 1.0f};
};

// What the shader gets for one shape in one image.
struct Instance {
    int shape = -1;
    float row[4][4] = {};  // clip = (row . (p, 1)) for p in the shape's space
    float eye[4] = {};     // the eye, in the shape's space
    float light[4] = {};   // toward the light, in the shape's space; w: the ambient share
    float tint[4] = {1.0f, 1.0f, 1.0f, 1.0f};
};

inline constexpr int kMostShown = 6;
struct Shown {
    int count = 0;
    Instance item[kMostShown];
};

inline constexpr float kNearCm = 3.0f;  // nearer to the eye than this is not drawn

inline float Dot(const float a[3], const float b[3]) {
    return a[0] * b[0] + a[1] * b[1] + a[2] * b[2];
}

// For an image drawn with `camera` (rows forward, left, up and position; game world, cm) and
// the half-angle tangents of its frustum, as glow::Project: the image's x is -left/(forward
// tanH) and y is up/(forward tanV). False when it cannot be shown.
inline bool Project(const Placed& placed, const float camera[16], float tanH, float tanV,
                    float brightness, Instance* out) {
    if (placed.shape < 0 || placed.shape >= kShapes || !(tanH > 0.01f) || !(tanV > 0.01f)) {
        return false;
    }
    const float* forward = camera;
    const float* left = camera + 4;
    const float* up = camera + 8;
    const float* at = camera + 12;
    float a[4][3];
    float b[4] = {0.0f, 0.0f, -kNearCm, 0.0f};
    for (int k = 0; k < 3; ++k) {
        a[0][k] = -left[k] / tanH;
        a[1][k] = up[k] / tanV;
        a[2][k] = forward[k];
        a[3][k] = forward[k];
    }
    const float from[3] = {placed.origin[0] - at[0], placed.origin[1] - at[1],
                           placed.origin[2] - at[2]};
    for (int r = 0; r < 4; ++r) {
        out->row[r][0] = Dot(a[r], placed.x);
        out->row[r][1] = Dot(a[r], placed.y);
        out->row[r][2] = Dot(a[r], placed.z);
        out->row[r][3] = Dot(a[r], from) + b[r];
        for (float v : out->row[r]) {
            if (!std::isfinite(v)) {
                return false;
            }
        }
    }
    // The eye in the shape's space, and a light from above and a little from the eye.
    const float back[3] = {-from[0], -from[1], -from[2]};
    out->eye[0] = Dot(back, placed.x);
    out->eye[1] = Dot(back, placed.y);
    out->eye[2] = Dot(back, placed.z);
    out->eye[3] = 0.0f;
    float light[3] = {0.0f, 0.0f, 1.0f};
    for (int k = 0; k < 3; ++k) {
        light[k] = 0.8f * light[k] - 0.5f * forward[k];
    }
    detail::Normalize(light);
    out->light[0] = Dot(light, placed.x);
    out->light[1] = Dot(light, placed.y);
    out->light[2] = Dot(light, placed.z);
    out->light[3] = 0.45f;
    const float bright = std::fmax(0.2f, std::fmin(1.2f, brightness));
    out->tint[0] = out->tint[1] = out->tint[2] = bright;
    out->tint[3] = 1.0f;
    out->shape = placed.shape;
    return true;
}

}  // namespace tsv::gadgetmesh
