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

// The shading's and the depth's polish (fix/gadget-polish): the vertices' metal, the light's colour
// and share, the fist, the finger bones (render/GadgetShade.h, game/HandDepth.h).
#define TSV_GADGET_SHADE 1
// The own kunai (kKunaiOwn) and the copied look (Placed::copy).
#define TSV_GADGET_COPY 1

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
// 0 and the paper from Z -4.2 to 4.2, tied with a red cord. The mod's own until the game's scroll is
// found; a file's shape 5 replaces it.
//
// kArrowHeld (multi_hold.txt, game/MultiHold.h): a whole arrow held between the fingers, its 0
// where the fingers hold it, its nock at +Z 6 (toward the wrist), the fletching from there to
// -7.5, the shaft forward to -66 and its steel head to -71. The mod's own shape, built here.
//
// Both arrows look like the game's own (the owner, 2026-12-16: "Multi arrows need to be the same
// arrow mesh"; bout 358 at 22:42 shows the game's nocked arrow beside the extra ones): a
// black-lacquered shaft, a gold band behind the head and another in front of the fletching, a
// rust-red shaft under the fletching, three white feathers barred in grey (each vane drawn from
// both sides) and a dark nock (ArrowLook). Not the game's mesh: no game file is needed.
//
// kOccluderFinger (game/CameraProbe.cpp, the owner 2026-12-16: "Kunai Z depth buffer needs to be
// implemented"): a finger bone of a hand that holds something, never seen (the tube's shape). Its
// depth hides what lies behind the finger, the handle in the fist, the kunai behind the fingers.
// Unlike the stand-ins of his arms and torso it is drawn with the game's depth too: the game's
// image of the hand is of the pose it was rendered for and the game's depth test lets a mesh show
// up to its bias (3 cm) behind it, more than a finger is thick.
//
// kKunaiOwn (the owner, 2026-12-16 ~15:35, on the lit renders: "Give kunai your darker model with
// rough metal"): the mod's own kunai, kept beside the file's (kKunai is the file's when the file
// has it). Every kunai the mod draws (worn, held, the multi-hold fan, lying) is drawn with it
// unless torso_gadgets.txt says `kunai_model game` (render/GadgetMesh.h UseOwnKunai).
//
// kDeadBody (spirit_creator.txt `body`, game/DeadSamurai.h; docs/SPIRIT-CREATOR.md stage B): the dead
// samurai lying on the shore at the spirit start. No vertices are built here: the game's own lying
// samurai body is read from the player's install at runtime and handed over with SetRuntimeShape.
// Not drawn until then. Its 0 is the middle of its box on the ground (z 0 its lowest point), cm.
enum Shape { kGourd = 0, kKunai, kSticky, kSmoke, kKunaiWorn, kScroll, kOccluderBall,
             kOccluderTube, kCollarCap, kArrowShaft, kArrowHeld, kOccluderFinger, kKunaiOwn, kDeadBody,
             kShapes };

// The shapes whose vertices come at runtime (SetRuntimeShape), not from Build or a models file.
inline bool IsRuntimeShape(int shape) { return shape == kDeadBody; }
// At most this many vertices (three a triangle) in a runtime shape (64 bytes each: 38 MB).
inline constexpr uint32_t kMostRuntimeVertices = 3u * 200000u;

// The shape a kunai is drawn with: the mod's own (`own`), or the file's (kKunai, kKunaiWorn).
inline int KunaiShape(int shape, bool own) {
    return own && (shape == kKunai || shape == kKunaiWorn) ? kKunaiOwn : shape;
}

// torso_gadgets.txt `kunai_model own|game` for every painter (render/GadgetMesh.cpp; declared here,
// with no D3D12, for the game side that sets it).
void UseOwnKunai(bool own);
bool OwnKunai();
inline constexpr int kFirstOccluder = kOccluderBall;  // a file's shapes from here are skipped
// Depth only, never seen: drawn with alpha 0 into the meshes' own depth.
inline bool IsOccluder(int shape) {
    return shape == kOccluderBall || shape == kOccluderTube || shape == kOccluderFinger;
}
// The stand-in shapes of his arms and torso: left out where the game's depth is used
// (game_depth.txt occluders=auto), which has his real arms and armour.
inline bool IsStandIn(int shape) { return shape == kOccluderBall || shape == kOccluderTube; }

struct Vertex {
    float p[3];   // cm
    float n[3];   // unit, out of the surface
    float uv[2];  // where its part's texture is sampled (wrapping); 0 on a part with none
    float c[3];   // colour, 0 to 1: its part's colour where the texture is not drawn
    float m;      // 0 to 1: how much of it is bare metal (the shader's shine; render/GadgetShade.h);
                  // kGroundShade (-1): a vertex of a shape's shade on the game's ground (MeshOcclusion.h);
                  // on a baked vertex (o xyz unit) no metal: the share of the sky its back side sees
    // Its occlusion, baked once on the CPU (render/MeshOcclusion.h: the dead samurai): xyz the bent normal
    // (unit, the way it is most open to the sky), w the share of the sky that reaches it (1 open). The
    // default (0, 0, 0, 1) is none: the gadgets are shaded and cut by their facing as before. A baked
    // vertex (xyz unit) is drawn two-sided, its ambient light times w and the sun's only within its
    // open cone around xyz (gadget_mesh.hlsl).
    float o[4] = {0.0f, 0.0f, 0.0f, 1.0f};
};
// Vertex::m of the shade a baked shape casts on the game's ground (MeshOcclusion.h GroundShade): drawn
// as black over the game's image, its alpha the light the shape takes from the ground there.
inline constexpr float kGroundShade = -1.0f;

struct Range {
    uint32_t first = 0;
    uint32_t count = 0;  // vertices, three a triangle
};

// A runtime shape's vertices (IsRuntimeShape; three a triangle, no texture), for every painter: each
// copies a new set to the GPU at its next Draw (render/GadgetMesh.cpp; declared here, with no D3D12,
// for the game side that reads them). Empty: none (not drawn). False: not a runtime shape, or too many.
// Any thread.
bool SetRuntimeShape(int shape, const std::vector<Vertex>& vertices);
// How many of its vertices the headset's painter has on the GPU (0: none yet, or none given). Any thread.
uint32_t RuntimeShapeOnGpu(int shape);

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
    // A runtime shape's part only (RuntimeModel): its texture's alpha cuts it (hair: below half, the
    // game's image shows through). The file's parts never.
    bool cutout = false;
};

inline constexpr int kMostTextures = 16;  // in a file
inline constexpr int kMostParts = 16;     // of a shape
inline constexpr uint32_t kLargestTexture = 4096;

// A runtime shape's texture (the dead samurai's: game/HeroBody.h): block-compressed as the game stores
// it (`dxgi` a DXGI_FORMAT, BC1/BC3/BC4/BC5/BC7, read as UNORM: drawn as stored, sRGB-encoded as the
// vertices' colours are), `levels` mip levels, largest first, one after another in `data`.
struct RuntimeTexture {
    uint32_t dxgi = 0;
    uint32_t blockBytes = 0;  // 8 or 16
    uint32_t width = 0, height = 0, levels = 0;
    std::vector<uint8_t> data;
};
// A runtime shape whole: its vertices (three a triangle), its parts (Part::first and count in them,
// Part::texture in `textures` or kNoTexture) and their textures.
struct RuntimeModel {
    std::vector<Vertex> vertices;
    std::vector<Part> parts;
    std::vector<RuntimeTexture> textures;
};
inline constexpr int kMostRuntimeTextures = 64;
// The same as SetRuntimeShape with parts and textures (render/GadgetMesh.cpp). False: not a runtime
// shape, too many vertices or textures, a part out of range. Any thread.
bool SetRuntimeModel(int shape, RuntimeModel model);
// How many of its textures the headset's painter has on the GPU, ready to sample. Any thread.
uint32_t RuntimeTexturesOnGpu(int shape);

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

// From `from` to the end of `out`: metal `m` (0 to 1).
inline void SetMetal(std::vector<Vertex>* out, size_t from, float m) {
    for (size_t i = from; i < out->size(); ++i) {
        (*out)[i].m = m;
    }
}

// A flat quad p0 p1 p2 p3 seen from both sides (the shader shows a face only from the side its
// normal is on): two triangles each way, the normal `n` and its opposite.
inline void TwoSided(const float p0[3], const float p1[3], const float p2[3], const float p3[3],
                     const float n[3], const float c[3], std::vector<Vertex>* out) {
    const float back[3] = {-n[0], -n[1], -n[2]};
    Push(out, p0, n, c);
    Push(out, p1, n, c);
    Push(out, p2, n, c);
    Push(out, p0, n, c);
    Push(out, p2, n, c);
    Push(out, p3, n, c);
    Push(out, p0, back, c);
    Push(out, p2, back, c);
    Push(out, p1, back, c);
    Push(out, p0, back, c);
    Push(out, p3, back, c);
    Push(out, p2, back, c);
}

// The game's arrow as it looks (bout 358): its colours, sRGB-encoded as the vertices' are.
struct ArrowLook {
    float lacquer[3] = {0.10f, 0.08f, 0.07f};  // the shaft, black lacquer
    float gold[3] = {0.80f, 0.58f, 0.22f};     // its bands
    float rust[3] = {0.52f, 0.25f, 0.11f};     // the shaft under the fletching
    float white[3] = {0.86f, 0.85f, 0.81f};    // the feathers
    float bar[3] = {0.40f, 0.38f, 0.36f};      // their grey bars
    float nock[3] = {0.09f, 0.07f, 0.06f};
    float steel[3] = {0.62f, 0.64f, 0.68f};
};

// Three barred vanes round the shaft (radius `r`) from `z0` to `z1` along Z, reaching out to
// `reach` from the axis; `bars` grey bars, each feather drawn from both sides.
inline void Vanes(float r, float z0, float z1, float reach, int bars, std::vector<Vertex>* out) {
    const ArrowLook look;
    const int bands = 2 * bars + 1;  // white, grey, white, ...
    for (int v = 0; v < 3; ++v) {
        const float a = 2.0f * kPi * static_cast<float>(v) / 3.0f + kPi / 6.0f;
        const float d[3] = {std::cos(a), std::sin(a), 0.0f};
        const float n[3] = {-d[1], d[0], 0.0f};
        for (int b = 0; b < bands; ++b) {
            const float u0 = static_cast<float>(b) / bands, u1 = static_cast<float>(b + 1) / bands;
            const float za = z0 + (z1 - z0) * u0, zb = z0 + (z1 - z0) * u1;
            // The feather's edge: low at the front (z0), full height toward the back, a little
            // cut in at the very back.
            const auto height = [&](float u) {
                const float rise = u < 0.25f ? u / 0.25f : 1.0f;
                return r + (reach - r) * (u > 0.92f ? 0.85f : rise * (0.55f + 0.45f * u));
            };
            const float ha = height(u0), hb = height(u1);
            const float p0[3] = {r * d[0], r * d[1], za};
            const float p1[3] = {r * d[0], r * d[1], zb};
            const float p2[3] = {hb * d[0], hb * d[1], zb};
            const float p3[3] = {ha * d[0], ha * d[1], za};
            TwoSided(p0, p1, p2, p3, n, b % 2 == 1 ? look.bar : look.white, out);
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
        const size_t metal = out->size();
        Torus(1.5f, 0.35f, -6.3f, 14, 6, steel, out);
        const float blade[][2] = {{4.5f, 0.9f}, {7.0f, 1.5f}, {10.0f, 1.4f}, {16.5f, 0.0f}};
        Blade(blade, 4, steel, out);
        SetMetal(out, metal, 1.0f);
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
        constexpr float k = 0.6f;  // of the first one, 17 cm (the owner, 2026-12-17: smaller); MapScroll.h kScale
        const Ring rings[] = {
            {0.0f * k, -8.4f * k, {rod[0], rod[1], rod[2]}},    {0.75f * k, -8.3f * k, {rod[0], rod[1], rod[2]}},
            {0.75f * k, -7.0f * k, {rod[0], rod[1], rod[2]}},   {1.55f * k, -7.0f * k, {edge[0], edge[1], edge[2]}},
            {1.65f * k, -6.6f * k, {paper[0], paper[1], paper[2]}},
            {1.65f * k, 6.6f * k, {paper[0], paper[1], paper[2]}},
            {1.55f * k, 7.0f * k, {edge[0], edge[1], edge[2]}}, {0.75f * k, 7.0f * k, {rod[0], rod[1], rod[2]}},
            {0.75f * k, 8.3f * k, {rod[0], rod[1], rod[2]}},    {0.0f * k, 8.4f * k, {rod[0], rod[1], rod[2]}},
        };
        Lathe(rings, static_cast<int>(sizeof(rings) / sizeof(rings[0])), 16, out);
        Torus(1.68f * k, 0.22f * k, -0.6f * k, 18, 6, cord, out);
        Torus(1.68f * k, 0.22f * k, 0.6f * k, 18, 6, cord, out);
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
    // An arrow in the quiver, as the game's look (ArrowLook): the lacquered shaft from deep in
    // the quiver, a gold band, the rust-red shaft under three barred feathers, and the nock.
    {
        const ArrowLook look;
        ranges[kArrowShaft].first = static_cast<uint32_t>(out->size());
        Cylinder(0.45f, 0.0f, 14.6f, 8, look.lacquer, out);
        Cylinder(0.50f, 14.6f, 15.6f, 8, look.gold, out);
        Cylinder(0.45f, 15.6f, 24.0f, 8, look.rust, out);
        Cylinder(0.52f, 24.0f, 25.0f, 8, look.nock, out);
        Vanes(0.45f, 16.0f, 23.6f, 1.75f, 3, out);
        ranges[kArrowShaft].count =
            static_cast<uint32_t>(out->size()) - ranges[kArrowShaft].first;
    }
    // A whole arrow held between the fingers (multi_hold.txt), as the game's look: the steel
    // head forward, a gold band behind it, the lacquered shaft, a gold band, the rust-red shaft
    // under the barred feathers behind the fingers, and the nock toward the wrist.
    {
        const ArrowLook look;
        ranges[kArrowHeld].first = static_cast<uint32_t>(out->size());
        Cylinder(0.45f, -64.4f, -9.4f, 8, look.lacquer, out);
        Cylinder(0.50f, -66.0f, -64.4f, 8, look.gold, out);
        Cylinder(0.50f, -9.4f, -8.0f, 8, look.gold, out);
        Cylinder(0.45f, -8.0f, 4.8f, 8, look.rust, out);
        Cylinder(0.52f, 4.8f, 6.0f, 8, look.nock, out);
        const size_t metal = out->size();
        // A slim four-sided point, flattened a little like the game's.
        const Ring head[] = {{0.0f, -71.0f, {look.steel[0], look.steel[1], look.steel[2]}},
                             {0.75f, -68.2f, {look.steel[0], look.steel[1], look.steel[2]}},
                             {0.55f, -66.6f, {look.steel[0], look.steel[1], look.steel[2]}},
                             {0.42f, -66.0f, {look.steel[0], look.steel[1], look.steel[2]}},
                             {0.0f, -65.9f, {look.steel[0], look.steel[1], look.steel[2]}}};
        Lathe(head, 5, 4, out);
        SetMetal(out, metal, 1.0f);
        Vanes(0.45f, -7.5f, 3.8f, 2.0f, 4, out);
        ranges[kArrowHeld].count = static_cast<uint32_t>(out->size()) - ranges[kArrowHeld].first;
    }
    // A finger bone of a holding hand: depth only, the tube's shape (radius 1, Z 0 to 1).
    {
        const float none[3] = {0.0f, 0.0f, 0.0f};
        ranges[kOccluderFinger].first = static_cast<uint32_t>(out->size());
        Cylinder(1.0f, 0.0f, 1.0f, 10, none, out);
        ranges[kOccluderFinger].count =
            static_cast<uint32_t>(out->size()) - ranges[kOccluderFinger].first;
    }
    // The mod's own kunai again, never replaced by a file's (kKunaiOwn).
    {
        ranges[kKunaiOwn].first = static_cast<uint32_t>(out->size());
        const Range kunai = ranges[kKunai];
        for (uint32_t i = 0; i < kunai.count; ++i) {
            out->push_back((*out)[kunai.first + i]);
        }
        ranges[kKunaiOwn].count = kunai.count;
    }
    // The runtime shapes (IsRuntimeShape: the dead samurai): none built here, their range empty at the end.
    ranges[kDeadBody].first = static_cast<uint32_t>(out->size());
    ranges[kDeadBody].count = 0;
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

// How much of a file's vertex is bare metal, from its colour (the file says nothing of it; its
// colours are its texture's, averaged: tools/gadget_models.py): grey (little saturation) and not
// dark is steel; the kunai's cord wrap and the strap are dark or coloured. Only the kunai have
// metal; the gourd, its rope and the wood none.
inline float Smooth(float a, float b, float x) {
    float t = (x - a) / (b - a);
    t = t < 0.0f ? 0.0f : (t > 1.0f ? 1.0f : t);
    return t * t * (3.0f - 2.0f * t);
}
inline float MetalFromColour(const float c[3]) {
    const float most = std::fmax(c[0], std::fmax(c[1], c[2]));
    const float least = std::fmin(c[0], std::fmin(c[1], c[2]));
    if (!(most > 1.0e-4f)) return 0.0f;
    const float saturation = (most - least) / most;
    const float luma = 0.2126f * c[0] + 0.7152f * c[1] + 0.0722f * c[2];
    return Smooth(0.24f, 0.12f, saturation) * Smooth(0.16f, 0.30f, luma);
}
// A file's kunai: metal by its colour, and its blade (above the fist's handle, +Z 4.6 cm on)
// all metal, whatever its colour (a dark blade is still steel).
inline float FileMetal(int shape, const Vertex& v) {
    if (shape != kKunai && shape != kKunaiWorn) return 0.0f;
    const float byColour = MetalFromColour(v.c);
    return shape == kKunai && v.p[2] > 4.6f ? 1.0f : byColour;
}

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
            for (size_t v = base; v < out->vertices.size(); ++v) {
                out->vertices[v].m = FileMetal(s, out->vertices[v]);
            }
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
    // The fist that holds it (game world, cm): its middle and radius, 0 when it is not in a hand.
    // Its shade on the shape (render/GadgetShade.h FistOcclusion, FistShadow).
    float fist[4] = {0.0f, 0.0f, 0.0f, 0.0f};
    // A shape that copies its look from the same shape the game draws beside it (multi_hold.txt's
    // extra arrows, beside the game's nocked one: arrow_match): xyz the step from the game's shape
    // to this one (each of its points less this is the same point of the game's; its own space,
    // cm), w the share copied (0 none).
    float copy[4] = {0.0f, 0.0f, 0.0f, 0.0f};
    // Its own game-depth bias (render/GameDepth.h): how far behind the game's surface its pixels still
    // show, x cm plus y cm a metre from the eye; x below 0: game_depth.txt's (12 cm, for the gadgets
    // on his own arms). A shape lying in the world (the dead samurai) takes a few cm: grass, stones and
    // the ground in front of it hide it.
    float depthBias[2] = {-1.0f, 0.0f};
};

// The game's sun or moon for the shading (render/SceneLight.h, render/GadgetShade.h): toward it
// (game world, unit), its colour (luminance 1) and its share of the light where the shape is.
struct SunLight {
    float toward[3] = {0.0f, 0.0f, 1.0f};
    float colour[3] = {1.0f, 1.0f, 1.0f};
    float share = 0.55f;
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
    // The light's colour (luminance 1) and its share of the scene's light (w), SunLight's.
    float sun[4] = {1.0f, 1.0f, 1.0f, 0.55f};
    // The fist in the shape's space: its middle and radius (0: not held).
    float fist[4] = {0.0f, 0.0f, 0.0f, 0.0f};
    // Placed::copy as it is (the shape's own space).
    float copy[4] = {0.0f, 0.0f, 0.0f, 0.0f};
    // Placed::depthBias at its distance (cm), below 0: game_depth.txt's.
    float depthBias = -1.0f;
};

// Up to 6 gadgets, 14 of his body's occluders, the collar's cap and the quiver's arrows
// (quiver_mesh.txt: at most 12, game/QuiverMesh.h kMostArrows; 6 by default), then the gear
// pickups on the ground and in the hands (gear.txt, game/GearGame.h kMostMeshes: 8); the
// kunai and arrows held between the fingers (multi_hold.txt: 2 more kunai, 3 arrows); the
// finger bones of a holding hand (kOccluderFinger: 15 a hand); and Tsukumo's spirit kunai
// (game/Tsukumo.h kMostKunai: 7, in the ring or flying); the dead samurai (kDeadBody: 1).
inline constexpr int kMostShown = 73;  // (kKunaiOwn draws in a kunai's place: no more)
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

// Whether a ball (`centre`, `radius` cm; game world) may be seen in an image drawn with `camera`
// (as Project's) and its half-angle tangents: false when it lies wholly behind the near plane or
// wholly outside one of the four sides of the view, so a big shape off to the side (the dead
// samurai: 213 000 vertices) is not sent to the GPU for that image. Not a number: false.
inline bool SphereInView(const float centre[3], float radius, const float camera[16], float tanH, float tanV) {
    const float* forward = camera;
    const float* left = camera + 4;
    const float* up = camera + 8;
    const float* at = camera + 12;
    const float from[3] = {centre[0] - at[0], centre[1] - at[1], centre[2] - at[2]};
    const float ahead = Dot(forward, from), side = -Dot(left, from), high = Dot(up, from);
    if (!std::isfinite(ahead + side + high + radius) || !(tanH > 0.01f) || !(tanV > 0.01f)) return false;
    if (ahead < kNearCm - radius) return false;
    // A side plane through the eye with its inward normal (forward t - side) / sqrt(1 + t^2): the
    // ball is out when its middle is more than `radius` beyond it.
    const float h = std::sqrt(1.0f + tanH * tanH), v = std::sqrt(1.0f + tanV * tanV);
    if ((ahead * tanH - side) / h < -radius || (ahead * tanH + side) / h < -radius) return false;
    if ((ahead * tanV - high) / v < -radius || (ahead * tanV + high) / v < -radius) return false;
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
// `sun` (null: white, the default share): the game's light's colour and share; its direction
// is `towardLight`'s.
inline bool Project(const Placed& placed, const float camera[16], float tanH, float tanV,
                    float brightness, Instance* out, const float* towardLight = nullptr,
                    const float* lightCamera = nullptr, const SunLight* sun = nullptr) {
    if (placed.shape < 0 || placed.shape >= kShapes || !(tanH > 0.01f) || !(tanV > 0.01f)) {
        return false;
    }
    const float* forward = camera;
    const float* left = camera + 4;
    const float* up = camera + 8;
    const float* at = camera + 12;
    // Reverse-Z (the meshes' own depth: cleared to 0, nearer is more): z = kNearCm, w = the distance
    // along the view, so z / w = kNearCm / w, 1 at the near plane and toward 0 far off, where a float
    // is finest (a body 60 m off keeps its layers of armour and cloth apart; the old 1 - kNearCm / w
    // was a third of a cm coarse at 40 m).
    float a[4][3];
    float b[4] = {0.0f, 0.0f, kNearCm, 0.0f};
    for (int k = 0; k < 3; ++k) {
        a[0][k] = -left[k] / tanH;
        a[1][k] = up[k] / tanV;
        a[2][k] = 0.0f;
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
    // The eye in the shape's space (a scaled shape's axes are longer or shorter than 1: a point
    // is along each by its dot over the axis's length squared), and a light from above and a
    // little from the eye.
    const float back[3] = {-from[0], -from[1], -from[2]};
    const float* axes[3] = {placed.x, placed.y, placed.z};
    float length2[3];
    for (int a = 0; a < 3; ++a) {
        length2[a] = Dot(axes[a], axes[a]);
        if (!(length2[a] > 1.0e-8f) || !std::isfinite(length2[a])) {
            return false;
        }
        out->eye[a] = Dot(back, axes[a]) / length2[a];
    }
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
    // A direction: along each axis by its dot over the axis's length (the shader normalises).
    for (int a = 0; a < 3; ++a) {
        out->light[a] = Dot(light, axes[a]) / std::sqrt(length2[a]);
    }
    out->light[3] = 0.45f;
    // The light's colour and share (render/GadgetShade.h).
    for (int k = 0; k < 3; ++k) {
        const float c = sun ? sun->colour[k] : 1.0f;
        out->sun[k] = std::isfinite(c) && c > 0.0f ? std::fmin(c, 3.0f) : 1.0f;
    }
    const float share = sun ? sun->share : 0.55f;
    out->sun[3] = std::isfinite(share) ? std::fmin(1.0f, std::fmax(0.0f, share)) : 0.55f;
    // The fist, in the shape's space (its radius over the shape's mean scale).
    out->fist[0] = out->fist[1] = out->fist[2] = out->fist[3] = 0.0f;
    if (std::isfinite(placed.fist[3]) && placed.fist[3] > 0.0f) {
        const float d[3] = {placed.fist[0] - placed.origin[0], placed.fist[1] - placed.origin[1],
                            placed.fist[2] - placed.origin[2]};
        const float scale = (std::sqrt(length2[0]) + std::sqrt(length2[1]) + std::sqrt(length2[2])) / 3.0f;
        for (int a = 0; a < 3; ++a) {
            out->fist[a] = Dot(d, axes[a]) / length2[a];
        }
        out->fist[3] = placed.fist[3] / scale;
        if (!std::isfinite(out->fist[0] + out->fist[1] + out->fist[2] + out->fist[3])) {
            out->fist[0] = out->fist[1] = out->fist[2] = out->fist[3] = 0.0f;
        }
    }
    // The copy, as given (a share within 0..1; none when not a number).
    for (int k = 0; k < 4; ++k) out->copy[k] = placed.copy[k];
    if (!std::isfinite(out->copy[0] + out->copy[1] + out->copy[2] + out->copy[3])) {
        out->copy[0] = out->copy[1] = out->copy[2] = out->copy[3] = 0.0f;
    }
    out->copy[3] = std::fmin(1.0f, std::fmax(0.0f, out->copy[3]));
    // Its own depth bias at its distance (its origin's), or game_depth.txt's.
    out->depthBias = -1.0f;
    if (std::isfinite(placed.depthBias[0]) && placed.depthBias[0] >= 0.0f) {
        const float metres = std::sqrt(Dot(from, from)) / 100.0f;
        const float per = std::isfinite(placed.depthBias[1]) ? std::fmax(0.0f, placed.depthBias[1]) : 0.0f;
        out->depthBias = std::fmin(100.0f, placed.depthBias[0] + per * metres);
    }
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
