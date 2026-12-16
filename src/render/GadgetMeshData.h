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
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <utility>
#include <vector>

namespace tsv::gadgetmesh {

// kKunaiWorn: the kunai on his chest strap (the game's bound pair when it is loaded; else the
// one kunai, as kKunai).
//
// kOccluderBall and kOccluderTube (a ball of radius 1, a closed tube of radius 1 from Z 0 to 1,
// scaled by a Placed's axes) are never seen: Jin's own arms, hands and body, drawn first with
// alpha 0 into the meshes' depth, so his body hides a gadget behind it (the owner, bout 115:
// "it needs to draw itself with the correct Z-depth"; the game's own depth is for the beta).
// They are always the ones built here: a file's shapes of those ids are skipped.
//
// kCollarCap (a dark ball of radius 1, scaled flat by a Placed's axes) is seen: it covers Jin's
// neck opening while his head is hidden (game/CollarCap.h, collar.txt). Built here too.
//
// kArrowShaft (an arrow standing in the quiver: its Z 0 deep in it, the fletching from 16 to 24,
// the nock to 25) is seen: as many as Jin has arrows, in the mouth of his quiver
// (game/QuiverMesh.h, quiver_mesh.txt). The mod's own shape, built here; after the occluders,
// so a file's shapes never replace it.
//
// kScroll (map_scroll.txt, game/MapScroll.h): a rolled paper scroll on wooden rods, its middle at
// 0 and the paper from Z -7 to 7, tied with a red cord. The mod's own until the game's scroll is
// found; a file's shape 5 replaces it.
//
// kArrowHeld (multi_hold.txt, game/MultiHold.h): a whole arrow held between the fingers, its 0
// where the fingers hold it, its nock at +Z 6 (toward the wrist), the fletching from there to
// -6, the shaft forward to -66 and its steel head to -71. The mod's own shape, built here.
enum Shape { kGourd = 0, kKunai, kSticky, kSmoke, kKunaiWorn, kScroll, kOccluderBall,
             kOccluderTube, kCollarCap, kArrowShaft, kArrowHeld, kShapes };
inline constexpr int kFirstOccluder = kOccluderBall;  // a file's shapes from here are skipped
inline bool IsOccluder(int shape) { return shape == kOccluderBall || shape == kOccluderTube; }

struct Vertex {
    float p[3];   // cm
    float n[3];   // unit, out of the surface
    float uv[2];  // where its part's texture is sampled (wrapping); 0 on a part with none
    float c[3];   // colour, 0 to 1: its part's colour where the texture is not drawn
};

struct Range {
    uint32_t first = 0;
    uint32_t count = 0;  // vertices, three a triangle
};

// A texture of the game's (assets/gadget_models.bin version 2): RGBA, 8 bits a channel, the
// colour sRGB-encoded as the game's image is (the shader draws it into that image with no
// conversion, as it does the vertices' colours), and its mip levels made offline from linear
// light (tools/gadget_models.py).
struct Texture {
    uint32_t width = 0;
    uint32_t height = 0;
    uint32_t levels = 0;
    std::vector<uint8_t> texels;  // every level, largest first, rows top (V 0) to bottom
};

inline uint32_t LevelSize(uint32_t size, uint32_t level) {
    const uint32_t s = level < 32 ? size >> level : 0;
    return s > 0 ? s : 1;
}

// Where a texture's level starts in Texture::texels, in bytes.
inline size_t LevelOffset(const Texture& texture, uint32_t level) {
    size_t at = 0;
    for (uint32_t l = 0; l < level; ++l) {
        at += static_cast<size_t>(LevelSize(texture.width, l)) * LevelSize(texture.height, l) * 4;
    }
    return at;
}

// The number of levels down to 1 x 1.
inline uint32_t FullChain(uint32_t width, uint32_t height) {
    uint32_t levels = 1;
    for (uint32_t s = width > height ? width : height; s > 1; s >>= 1) {
        ++levels;
    }
    return levels;
}

// One draw of a shape: its vertices, and the texture they are painted with.
inline constexpr int kNoTexture = -1;
struct Part {
    uint32_t first = 0;
    uint32_t count = 0;         // vertices, three a triangle
    int texture = kNoTexture;   // in Models::textures; kNoTexture: the vertices' colours
};

inline constexpr int kMostTextures = 16;  // in a file
inline constexpr int kMostParts = 16;     // of a shape
inline constexpr uint32_t kLargestTexture = 4096;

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
    // The map scroll: aged paper rolled round a rod whose dark ends stand out past it, with
    // a red cord tied round the middle.
    {
        ranges[kScroll].first = static_cast<uint32_t>(out->size());
        const float paper[3] = {0.80f, 0.72f, 0.55f};
        const float edge[3] = {0.62f, 0.50f, 0.34f};
        const float rod[3] = {0.20f, 0.12f, 0.07f};
        const float cord[3] = {0.55f, 0.10f, 0.08f};
        const Ring rings[] = {
            {0.0f, -8.4f, {rod[0], rod[1], rod[2]}},    {0.75f, -8.3f, {rod[0], rod[1], rod[2]}},
            {0.75f, -7.0f, {rod[0], rod[1], rod[2]}},   {1.55f, -7.0f, {edge[0], edge[1], edge[2]}},
            {1.65f, -6.6f, {paper[0], paper[1], paper[2]}},
            {1.65f, 6.6f, {paper[0], paper[1], paper[2]}},
            {1.55f, 7.0f, {edge[0], edge[1], edge[2]}}, {0.75f, 7.0f, {rod[0], rod[1], rod[2]}},
            {0.75f, 8.3f, {rod[0], rod[1], rod[2]}},    {0.0f, 8.4f, {rod[0], rod[1], rod[2]}},
        };
        Lathe(rings, static_cast<int>(sizeof(rings) / sizeof(rings[0])), 16, out);
        Torus(1.68f, 0.22f, -0.6f, 18, 6, cord, out);
        Torus(1.68f, 0.22f, 0.6f, 18, 6, cord, out);
        ranges[kScroll].count = static_cast<uint32_t>(out->size()) - ranges[kScroll].first;
    }
    // The occluders: never seen, only their depth.
    {
        const float none[3] = {0.0f, 0.0f, 0.0f};
        ranges[kOccluderBall].first = static_cast<uint32_t>(out->size());
        Sphere(1.0f, 0.0f, 12, 8, none, out);
        ranges[kOccluderBall].count =
            static_cast<uint32_t>(out->size()) - ranges[kOccluderBall].first;
        ranges[kOccluderTube].first = static_cast<uint32_t>(out->size());
        Cylinder(1.0f, 0.0f, 1.0f, 12, none, out);
        ranges[kOccluderTube].count =
            static_cast<uint32_t>(out->size()) - ranges[kOccluderTube].first;
    }
    // The collar's cap: the dark cloth under his armour.
    {
        const float cloth[3] = {0.09f, 0.09f, 0.11f};
        ranges[kCollarCap].first = static_cast<uint32_t>(out->size());
        Sphere(1.0f, 0.0f, 20, 10, cloth, out);
        ranges[kCollarCap].count = static_cast<uint32_t>(out->size()) - ranges[kCollarCap].first;
    }
    // An arrow in the quiver: a bamboo shaft, three grey-white vanes and a dark nock.
    {
        const float shaft[3] = {0.62f, 0.52f, 0.34f};
        const float feather[3] = {0.80f, 0.78f, 0.72f};
        const float nock[3] = {0.12f, 0.10f, 0.09f};
        ranges[kArrowShaft].first = static_cast<uint32_t>(out->size());
        Cylinder(0.45f, 0.0f, 24.0f, 8, shaft, out);
        Cylinder(0.52f, 24.0f, 25.0f, 8, nock, out);
        // Each vane a flat quad out from the shaft (drawn from both sides: no culling).
        for (int v = 0; v < 3; ++v) {
            const float a = 2.0f * kPi * static_cast<float>(v) / 3.0f;
            const float d[3] = {std::cos(a), std::sin(a), 0.0f};
            const float n[3] = {-d[1], d[0], 0.0f};
            const float p0[3] = {0.45f * d[0], 0.45f * d[1], 16.0f};
            const float p1[3] = {0.45f * d[0], 0.45f * d[1], 23.6f};
            const float p2[3] = {1.6f * d[0], 1.6f * d[1], 22.8f};
            const float p3[3] = {1.1f * d[0], 1.1f * d[1], 17.2f};
            Push(out, p0, n, feather);
            Push(out, p1, n, feather);
            Push(out, p2, n, feather);
            Push(out, p0, n, feather);
            Push(out, p2, n, feather);
            Push(out, p3, n, feather);
        }
        ranges[kArrowShaft].count =
            static_cast<uint32_t>(out->size()) - ranges[kArrowShaft].first;
    }
    // A whole arrow held between the fingers (multi_hold.txt): the shaft, a steel head forward,
    // the vanes behind the fingers and the nock toward the wrist.
    {
        const float shaft[3] = {0.62f, 0.52f, 0.34f};
        const float feather[3] = {0.80f, 0.78f, 0.72f};
        const float nock[3] = {0.12f, 0.10f, 0.09f};
        const float steel[3] = {0.55f, 0.56f, 0.60f};
        ranges[kArrowHeld].first = static_cast<uint32_t>(out->size());
        Cylinder(0.45f, -66.0f, 5.0f, 8, shaft, out);
        Cylinder(0.52f, 5.0f, 6.0f, 8, nock, out);
        const Ring head[] = {{0.0f, -71.0f, {steel[0], steel[1], steel[2]}},
                             {0.95f, -67.5f, {steel[0], steel[1], steel[2]}},
                             {0.5f, -66.0f, {steel[0], steel[1], steel[2]}},
                             {0.0f, -65.9f, {steel[0], steel[1], steel[2]}}};
        Lathe(head, 4, 8, out);
        for (int v = 0; v < 3; ++v) {
            const float a = 2.0f * kPi * static_cast<float>(v) / 3.0f;
            const float d[3] = {std::cos(a), std::sin(a), 0.0f};
            const float n[3] = {-d[1], d[0], 0.0f};
            const float p0[3] = {0.45f * d[0], 0.45f * d[1], -6.0f};
            const float p1[3] = {0.45f * d[0], 0.45f * d[1], 4.6f};
            const float p2[3] = {1.6f * d[0], 1.6f * d[1], 3.6f};
            const float p3[3] = {1.1f * d[0], 1.1f * d[1], -4.8f};
            Push(out, p0, n, feather);
            Push(out, p1, n, feather);
            Push(out, p2, n, feather);
            Push(out, p0, n, feather);
            Push(out, p2, n, feather);
            Push(out, p3, n, feather);
        }
        ranges[kArrowHeld].count = static_cast<uint32_t>(out->size()) - ranges[kArrowHeld].first;
    }
}

// The game's own models (assets/gadget_models.bin, made by tools/gadget_models.py from the
// game's meshes and textures). Little-endian: b"TGMS", the version (1 or 2), then
//
// - version 1: the number of shapes; per shape its id (Shape), its vertex count and that many
//   vertices of 9 floats (position in cm, normal, colour), three a triangle. Each shape is one
//   part with no texture.
// - version 2: the number of textures, the number of shapes; per texture its width, height and
//   number of mip levels (1 to the full chain; sides of 1 to kLargestTexture), then its levels,
//   largest first, each LevelSize(width) x LevelSize(height) texels of 4 bytes (RGBA, the
//   colour sRGB-encoded; rows from the top, where V is 0); per shape its id and its number of
//   parts (1 to kMostParts), and per part its texture (an index into the textures, or
//   0xFFFFFFFF for none), its vertex count and that many vertices of 11 floats (position in
//   cm, normal, UV, colour), three a triangle. A textured part's colour is what it shows when
//   its texture cannot be drawn. The file ends there.
//
// False, and nothing taken, when the file is not that. A shape may be missing; an unknown id
// is skipped.
struct Models {
    uint32_t version = 0;
    std::vector<Vertex> vertices[kShapes];
    std::vector<Part> parts[kShapes];  // Part::first counts in vertices[shape]
    bool got[kShapes] = {};
    std::vector<Texture> textures;
};

namespace detail {

struct Reader {
    const uint8_t* data = nullptr;
    size_t size = 0;
    size_t at = 0;

    size_t Left() const { return at <= size ? size - at : 0; }

    bool U32(uint32_t* v) {
        if (Left() < 4) {
            return false;
        }
        std::memcpy(v, data + at, 4);
        at += 4;
        return true;
    }
};

// `count` vertices of `floats` floats each (9 without a UV, 11 with one) into `out`, or past
// them when `out` is null.
inline bool ReadVertices(Reader* r, uint32_t count, int floats, std::vector<Vertex>* out) {
    const size_t stride = static_cast<size_t>(floats) * sizeof(float);
    const size_t bytes = static_cast<size_t>(count) * stride;
    if (r->Left() < bytes) {
        return false;
    }
    if (out) {
        const size_t base = out->size();
        out->resize(base + count);
        for (uint32_t v = 0; v < count; ++v) {
            float f[11] = {};
            std::memcpy(f, r->data + r->at + v * stride, stride);
            for (int k = 0; k < floats; ++k) {
                if (!std::isfinite(f[k])) {
                    return false;
                }
            }
            Vertex& x = (*out)[base + v];
            const float* c = f + floats - 3;
            for (int k = 0; k < 3; ++k) {
                x.p[k] = f[k];
                x.n[k] = f[3 + k];
                x.c[k] = c[k] < 0.0f ? 0.0f : (c[k] > 1.0f ? 1.0f : c[k]);
            }
            x.uv[0] = floats == 11 ? f[6] : 0.0f;
            x.uv[1] = floats == 11 ? f[7] : 0.0f;
        }
    }
    r->at += bytes;
    return true;
}

}  // namespace detail

inline bool ParseModels(const uint8_t* data, size_t size, Models* out) {
    if (!data || !out || size < 12 || std::memcmp(data, "TGMS", 4) != 0) {
        return false;
    }
    detail::Reader r{data, size, 4};
    uint32_t version = 0, textures = 0, shapes = 0;
    if (!r.U32(&version) || (version != 1 && version != 2) ||
        (version == 2 && (!r.U32(&textures) || textures > kMostTextures)) ||
        !r.U32(&shapes) || shapes > 64) {
        return false;
    }
    Models m;
    m.version = version;
    for (uint32_t t = 0; t < textures; ++t) {
        Texture texture;
        if (!r.U32(&texture.width) || !r.U32(&texture.height) || !r.U32(&texture.levels) ||
            texture.width == 0 || texture.height == 0 || texture.width > kLargestTexture ||
            texture.height > kLargestTexture || texture.levels == 0 ||
            texture.levels > FullChain(texture.width, texture.height)) {
            return false;
        }
        const size_t bytes = LevelOffset(texture, texture.levels);
        if (r.Left() < bytes) {
            return false;
        }
        texture.texels.assign(data + r.at, data + r.at + bytes);
        r.at += bytes;
        m.textures.push_back(std::move(texture));
    }
    for (uint32_t s = 0; s < shapes; ++s) {
        uint32_t id = 0, parts = 1;
        if (!r.U32(&id) || (version == 2 && (!r.U32(&parts) || parts == 0 ||
                                             parts > static_cast<uint32_t>(kMostParts)))) {
            return false;
        }
        const bool known = id < static_cast<uint32_t>(kFirstOccluder);
        std::vector<Vertex> vertices;
        std::vector<Part> list;
        uint32_t total = 0;
        for (uint32_t p = 0; p < parts; ++p) {
            uint32_t texture = 0xFFFFFFFFu, count = 0;
            if ((version == 2 && !r.U32(&texture)) || !r.U32(&count) || count % 3 != 0 ||
                count > 200000 - total || (texture != 0xFFFFFFFFu && texture >= textures)) {
                return false;
            }
            Part part;
            part.first = total;
            part.count = count;
            part.texture = texture == 0xFFFFFFFFu ? kNoTexture : static_cast<int>(texture);
            if (!detail::ReadVertices(&r, count, version == 2 ? 11 : 9,
                                      known ? &vertices : nullptr)) {
                return false;
            }
            total += count;
            if (count > 0) {
                list.push_back(part);
            }
        }
        if (known) {
            m.vertices[id] = std::move(vertices);
            m.parts[id] = std::move(list);
            m.got[id] = total > 0;
        }
    }
    // Version 2 says how long each piece is, so anything after the last one means a length
    // was wrong.
    if (version == 2 && r.at != size) {
        return false;
    }
    *out = std::move(m);
    return true;
}

// The shapes as drawn: ours, with each one the game's file has in its place. Each shape's
// vertices are one after another (ranges), and so are its draws (partRanges, in parts; a
// Part's first counts in vertices). One of our shapes is one part with no texture.
struct Composed {
    std::vector<Vertex> vertices;
    Range ranges[kShapes];
    std::vector<Part> parts;
    Range partRanges[kShapes];  // first and count in parts
};

inline void Compose(const std::vector<Vertex>& built, const Range builtRanges[kShapes],
                    const Models& models, Composed* out) {
    out->vertices.clear();
    out->parts.clear();
    for (int s = 0; s < kShapes; ++s) {
        const uint32_t base = static_cast<uint32_t>(out->vertices.size());
        out->ranges[s].first = base;
        out->partRanges[s].first = static_cast<uint32_t>(out->parts.size());
        if (models.got[s]) {
            out->vertices.insert(out->vertices.end(), models.vertices[s].begin(),
                                 models.vertices[s].end());
            for (Part part : models.parts[s]) {
                part.first += base;
                out->parts.push_back(part);
            }
        } else {
            const Range r = builtRanges[s];
            out->vertices.insert(out->vertices.end(), built.begin() + r.first,
                                 built.begin() + r.first + r.count);
            if (r.count > 0) {
                Part part;
                part.first = base;
                part.count = r.count;
                out->parts.push_back(part);
            }
        }
        out->ranges[s].count = static_cast<uint32_t>(out->vertices.size()) - base;
        out->partRanges[s].count =
            static_cast<uint32_t>(out->parts.size()) - out->partRanges[s].first;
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
    // Its colour over the shading, 1 none: a gear pickup's rarity (game/Gear.h RarityTint).
    float tint[3] = {1.0f, 1.0f, 1.0f};
};

// What the shader gets for one shape in one image.
struct Instance {
    int shape = -1;
    float row[4][4] = {};  // clip = (row . (p, 1)) for p in the shape's space
    float eye[4] = {};     // the eye, in the shape's space
    float light[4] = {};   // toward the light, in the shape's space; w: the ambient share
    float tint[4] = {1.0f, 1.0f, 1.0f, 1.0f};
    // Where its light is read in the game's image (0..1 across and down; docs/GADGET-RENDER-PLAN.md
    // section 7): xy in this image's own, zw in the image of the light camera (Project's
    // `lightCamera`: native stereo's left eye, so both eyes read one place of one image and are
    // lit the same). The same four numbers without a light camera.
    float spot[4] = {0.5f, 0.5f, 0.5f, 0.5f};
};

// Up to 6 gadgets, 14 of his body's occluders, the collar's cap and the quiver's arrows
// (quiver_mesh.txt: at most 12, game/QuiverMesh.h kMostArrows; 6 by default), then the gear
// pickups on the ground and in the hands (gear.txt, game/GearGame.h kMostMeshes: 8); and the
// kunai and arrows held between the fingers (multi_hold.txt: 2 more kunai, 3 arrows); and Tsukumo's
// spirit kunai (game/Tsukumo.h kMostKunai: 7, in the ring or flying).
inline constexpr int kMostShown = 56;
struct Shown {
    int count = 0;
    Instance item[kMostShown];
};

inline constexpr float kNearCm = 3.0f;  // nearer to the eye than this is not drawn

inline float Dot(const float a[3], const float b[3]) {
    return a[0] * b[0] + a[1] * b[1] + a[2] * b[2];
}

// Where a world point is in an image drawn with `camera` (as Project's), 0..1 across (left to
// right) and down (top to bottom), clamped to the image. A point nearer than kNearCm along the
// view (or behind it) has no place: false, and the middle (0.5, 0.5).
inline bool ImageSpot(const float point[3], const float camera[16], float tanH, float tanV,
                      float uv[2]) {
    uv[0] = uv[1] = 0.5f;
    const float* forward = camera;
    const float* left = camera + 4;
    const float* up = camera + 8;
    const float* at = camera + 12;
    const float from[3] = {point[0] - at[0], point[1] - at[1], point[2] - at[2]};
    const float ahead = Dot(forward, from);
    if (!(ahead >= kNearCm) || !(tanH > 0.01f) || !(tanV > 0.01f)) {
        return false;
    }
    const float x = -Dot(left, from) / (ahead * tanH);
    const float y = Dot(up, from) / (ahead * tanV);
    if (!std::isfinite(x) || !std::isfinite(y)) {
        return false;
    }
    uv[0] = std::fmin(1.0f, std::fmax(0.0f, 0.5f + 0.5f * x));
    uv[1] = std::fmin(1.0f, std::fmax(0.0f, 0.5f - 0.5f * y));
    return true;
}

// For an image drawn with `camera` (rows forward, left, up and position; game world, cm) and
// the half-angle tangents of its frustum, as glow::Project: the image's x is -left/(forward
// tanH) and y is up/(forward tanV). False when it cannot be shown.
// `towardLight` (game world, unit; render/SceneLight.h): the game's own sun or moon; null for
// the fixed light from above and a little from the eye.
// `lightCamera` (same tangents): the camera of the image its light is read from (Instance
// spot zw), when that is another image's (native stereo's right eye reads the left one's);
// null: this one's.
inline bool Project(const Placed& placed, const float camera[16], float tanH, float tanV,
                    float brightness, Instance* out, const float* towardLight = nullptr,
                    const float* lightCamera = nullptr) {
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
    if (towardLight) {
        for (int k = 0; k < 3; ++k) {
            light[k] = towardLight[k];
        }
    } else {
        for (int k = 0; k < 3; ++k) {
            light[k] = 0.8f * light[k] - 0.5f * forward[k];
        }
    }
    detail::Normalize(light);
    out->light[0] = Dot(light, placed.x);
    out->light[1] = Dot(light, placed.y);
    out->light[2] = Dot(light, placed.z);
    out->light[3] = 0.45f;
    const float bright = std::fmax(0.2f, std::fmin(1.2f, brightness));
    for (int k = 0; k < 3; ++k) {
        const float t = placed.tint[k];
        out->tint[k] = bright * (std::isfinite(t) && t >= 0.0f && t <= 4.0f ? t : 1.0f);
    }
    out->tint[3] = IsOccluder(placed.shape) ? 0.0f : 1.0f;  // depth only: the image stays
    // Its light is read around its origin (one place for all of it, so what lies behind it in
    // the image does not show through as light and shade on it).
    ImageSpot(placed.origin, camera, tanH, tanV, out->spot);
    if (lightCamera) {
        ImageSpot(placed.origin, lightCamera, tanH, tanV, out->spot + 2);
    } else {
        out->spot[2] = out->spot[0];
        out->spot[3] = out->spot[1];
    }
    out->shape = placed.shape;
    return true;
}

}  // namespace tsv::gadgetmesh
