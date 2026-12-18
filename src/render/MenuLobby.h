#pragma once

// The VR main menu's lobby in 3D (the owner, 2026-12-18: "Increase the fidelty of the vr main menu
// lobby, make 2d Assests 3d"; after the first pass in the headset: "it just needs actual pass and
// polish"): the mod's own place in the style of a spirit realm, drawn by shaders/menu_lobby.hlsl
// into the realm's projection layer (xr/MenuRealmLayer.cpp) with a depth buffer and MSAA, so
// every piece sits at its depth in both eyes. docs/VR-MAIN-MENU.md 3.2.1 (the first pass) and
// 3.2.2 (the art pass) have the design.
//   - the sky: black overhead, a deep red glow low over the horizon with slow mist in it, the
//     pillar's halo, and a red eclipse high ahead;
//   - the mask: an original onryō face in relief before the eclipse, over the panel's torii
//     (ivory, a heavy scowling brow, empty glowing eyes, tears of red ink, fangs, a glowing
//     crack, two horns), lit from one side and below;
//   - the panel's torii: round lacquered posts on stone feet, a black frame with gold corners
//     round the menu panel (which stays a quad layer with its text), the tie beam and its
//     wedges, a tablet, two upturned lintels, and a shimenawa rope with tassels and shide; the
//     lasers' hits light it where they land;
//   - the ground: earth (dark, red in patches, wet in places) with low swells far out and two
//     ridges at the horizon; a stone dais under the player (its top at the real floor, the
//     ground 18 cm below it) with an ink ensō; stepping stones to the pillar, on the right, and
//     through a row of torii going off into the haze, on the left; six stone lanterns, lit;
//     boulders; a plinth and a ring of standing stones round the pillar; glossy ink pools;
//     written sheets lying about; and the shadow of everything that stands, away from the pillar;
//   - the flakes: curled, written sheets and ink scraps tumbling up round the player
//     (instanced, lit, the paper glowing through when a light is behind it);
//   - the pillar: three nested cylinders of light with bands rising, its glow on the ground,
//     and the lanterns' halos;
//   - the embers: small glowing shards rising round the pillar and drifting round the player.
// Made to cost little (the owner, 2026-12-18: "if we can fake and bake let's do that. No reason to
// tax anyones system on this"): the light is worked out once a vertex (the shader's VSMain), so
// the meshes are fine where the light changes (the ground near the lanterns and the pillar, the
// dais), a pixel only takes that colour and a few marks, the occlusion is baked into the props,
// the shadows are meshes, the halos and the eclipse are meshes added to the image, and the
// whole static scene (ground, mask, sky) is one draw: five draws an eye, no texture, no
// full-screen pass.
// The look: black, a deep red, and bright accents (the pillar's white-hot core, the eclipse's
// rim, the lanterns' amber, the mask's ivory, a cold blue rim on edges). The light is the
// pillar (a line of red light), the lanterns (small and warm), the sky's glow and that rim;
// glossy things mirror the sky and the pillar; distance fades into the sky behind.
//
// The simple shapes are made here from a few numbers and hashes; the modelled props (boulders,
// standing stones, the lantern, the gates' torii, the rope) are made in Blender by
// tools/lobby_assets/lobby_assets.py and kept as the mod's own vertex data in
// render/MenuLobbyAssets.h, so the build never needs Blender. No game files anywhere.
// tools/lobby_preview draws all of it with this very shader into PNGs, to judge it without the
// headset.
//
// Switch: main_menu.txt (game/VrMainMenu.h) words: `lobby 3d|flat` (3d with no line: the flat
// realm of before with `flat`), `lobby_density <0..3>` (the flakes and embers, 1 by default,
// 0 none), `lobby_msaa 1|2|4|8` (2 by default).
//
// The pure part (no D3D, no OpenXR): tested by vr_main_menu_selftest.

#include <cmath>
#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <initializer_list>
#include <string>
#include <vector>

#include "render/MenuLobbyAssets.h"
#include "render/MenuRealm.h"

// The lobby's draws as a list (StepAt): xr/MenuRealmLayer.cpp and tools/lobby_preview both walk it.
#define TSV_LOBBY_STEPS 1

namespace tsv::menulobby {

// --- The switch words ------------------------------------------------------------------------

struct Settings {
    bool on = true;        // `lobby 3d` (the default) or `lobby flat`
    float density = 1.0f; // `lobby_density`, 0..3
    int msaa = 2;          // `lobby_msaa`, 1, 2, 4 or 8
};

namespace detail {
inline std::string Lower(std::string s) {
    for (char& c : s) {
        if (c >= 'A' && c <= 'Z') c = static_cast<char>(c - 'A' + 'a');
    }
    return s;
}
inline std::string Trim(const std::string& s) {
    size_t a = 0, b = s.size();
    while (a < b && (s[a] == ' ' || s[a] == '\t' || s[a] == '\r')) ++a;
    while (b > a && (s[b - 1] == ' ' || s[b - 1] == '\t' || s[b - 1] == '\r')) --b;
    return s.substr(a, b - a);
}
// `key value` on one line: the value, or false.
inline bool Word(const std::string& line, const char* key, std::string* value) {
    const std::string k(key);
    if (line.rfind(k, 0) != 0 || line.size() <= k.size() || (line[k.size()] != ' ' && line[k.size()] != '\t')) {
        return false;
    }
    *value = Trim(line.substr(k.size()));
    return true;
}
}  // namespace detail

// main_menu.txt's text ('#' starts a comment; the last line of a word wins; a bad value is
// ignored and the default stays).
inline Settings FromText(const std::string& text) {
    Settings s;
    size_t from = 0;
    while (from <= text.size()) {
        size_t to = text.find('\n', from);
        if (to == std::string::npos) to = text.size();
        std::string line = text.substr(from, to - from);
        from = to + 1;
        const size_t hash = line.find('#');
        if (hash != std::string::npos) line.resize(hash);
        line = detail::Lower(detail::Trim(line));
        std::string value;
        if (detail::Word(line, "lobby", &value)) {
            if (value == "3d" || value == "on") s.on = true;
            if (value == "flat" || value == "2d" || value == "off") s.on = false;
        } else if (detail::Word(line, "lobby_density", &value)) {
            char* end = nullptr;
            const float d = std::strtof(value.c_str(), &end);
            if (end != value.c_str() && std::isfinite(d)) s.density = d < 0.0f ? 0.0f : d > 3.0f ? 3.0f : d;
        } else if (detail::Word(line, "lobby_msaa", &value)) {
            const int m = std::atoi(value.c_str());
            if (m == 1 || m == 2 || m == 4 || m == 8) s.msaa = m;
        }
    }
    return s;
}

// --- The places ------------------------------------------------------------------------------
//
// The lobby's space: x right of the menu's heading, y up from the real floor (the dais' top),
// -z ahead. What the player sees from the dais (the art pass, docs/VR-MAIN-MENU.md 3.2.2):
//   - ahead: the menu's panel in its small torii, and over its lintel the mask, before a red
//     eclipse (nothing crosses the mask's face: the pillar moved out of the middle);
//   - to the right (38 degrees): the pillar of light, stepping stones and two pairs of lanterns
//     leading to its plinth and its ring of standing stones;
//   - to the left (38 degrees): a row of torii going off into the haze, a pair of lanterns
//     before the first;
//   - all round: boulders, ink pools, written sheets on the ground, two ridges at the horizon.

inline constexpr float kDrop = 0.18f;         // m: the ground under the dais' top
inline constexpr float kPillarRight = 17.0f;  // m right of the menu's spot
inline constexpr float kPillarAhead = 22.0f;  // m ahead of it (its line light, its mesh, its halo)
inline constexpr float kPillarHeight = 60.0f;
// The mask: high over the panel's torii, looking down at the menu's spot.
inline constexpr float kMaskAhead = 95.0f;
inline constexpr float kMaskHigh = 72.5f;
inline constexpr float kMaskScale = 17.0f;
inline constexpr float kMaskTilt = 0.50f;       // radians, its top away (it looks down)
inline constexpr float kEclipseRadius = 0.27f;  // radians: the ring behind the mask (a mesh, added to the image)
// The mask's own light (not the pillar's place: a key from the right and below, so the face has
// a lit side and a dark one), in the lobby's space (the shader has the same numbers written out;
// the selftest reads them there).
inline constexpr float kMaskLightRight = 150.0f, kMaskLightAhead = 70.0f;
inline constexpr float kEyeHeight = 1.65f;  // the eyes the composition is made for
inline constexpr float kHaze = 55.0f;       // m: the haze's length (1 - exp(-distance / kHaze))
inline constexpr float kSkyRadius = 250.0f;
// The lanterns (shaders/menu_lobby.hlsl PSMain has the same numbers; the selftest reads them
// there): along the way to the pillar at kLanternNear and kLanternFar m, kLanternAside m each
// side; a pair before the first gate.
inline constexpr float kLanternNear = 5.0f, kLanternFar = 11.0f, kLanternAside = 1.3f;
inline constexpr float kGateLantern = 7.5f, kGateLanternAside = 1.9f;
inline constexpr float kLanternFlame = 1.13f;  // m over the ground
inline constexpr int kLanterns = 6;
// The panel's torii: its rope's half span at the panel's usual width (tools/lobby_assets/lobby_assets.py
// ROPE_HALF) and how far outside the panel's edge the posts stand.
inline constexpr float kRopeHalf = 0.595f;
inline constexpr float kPostOut = 0.115f;

// Lantern `i`'s place on the ground (x, z).
inline void LanternAt(int i, float* x, float* z) {
    const float length = std::sqrt(kPillarRight * kPillarRight + kPillarAhead * kPillarAhead);
    const float ux = kPillarRight / length, uz = -kPillarAhead / length;  // toward the pillar
    const float sx = -uz, sz = ux;                                         // beside that way
    const float gx = -ux, gz = uz;                                         // toward the gates (mirrored in the heading)
    const float hx = -gz, hz = gx;
    switch (i) {
        case 0: *x = ux * kLanternNear + sx * kLanternAside, *z = uz * kLanternNear + sz * kLanternAside; break;
        case 1: *x = ux * kLanternNear - sx * kLanternAside, *z = uz * kLanternNear - sz * kLanternAside; break;
        case 2: *x = ux * kLanternFar + sx * kLanternAside, *z = uz * kLanternFar + sz * kLanternAside; break;
        case 3: *x = ux * kLanternFar - sx * kLanternAside, *z = uz * kLanternFar - sz * kLanternAside; break;
        case 4: *x = gx * kGateLantern + hx * kGateLanternAside, *z = gz * kGateLantern + hz * kGateLanternAside; break;
        default: *x = gx * kGateLantern - hx * kGateLanternAside, *z = gz * kGateLantern - hz * kGateLanternAside; break;
    }
}

// The gates: `i`'s place on the ground and the way their row runs (unit).
inline constexpr int kGates = 6;
inline void GateAt(int i, float* x, float* z, float* wayX, float* wayZ) {
    static constexpr float kAlong[kGates] = {11.0f, 17.5f, 25.0f, 33.5f, 43.0f, 53.5f};
    const float length = std::sqrt(kPillarRight * kPillarRight + kPillarAhead * kPillarAhead);
    *wayX = -kPillarRight / length;
    *wayZ = -kPillarAhead / length;
    const float s = kAlong[i < 0 ? 0 : i >= kGates ? kGates - 1 : i];
    *x = *wayX * s;
    *z = *wayZ * s;
}

// --- The budget ------------------------------------------------------------------------------

inline constexpr uint32_t kMostFlakes = 660;
inline constexpr uint32_t kMostEmbers = 420;
inline constexpr uint32_t kFlakesAtOne = 220;
inline constexpr uint32_t kEmbersAtOne = 140;
// The most triangles one eye draws (everything at density 3); the selftest holds the mesh to it.
inline constexpr uint32_t kTriangleBudget = 165000;

inline uint32_t Flakes(float density) {
    const float n = std::round(static_cast<float>(kFlakesAtOne) * (density > 0.0f ? density : 0.0f));
    return n > static_cast<float>(kMostFlakes) ? kMostFlakes : static_cast<uint32_t>(n);
}
inline uint32_t Embers(float density) {
    const float n = std::round(static_cast<float>(kEmbersAtOne) * (density > 0.0f ? density : 0.0f));
    return n > static_cast<float>(kMostEmbers) ? kMostEmbers : static_cast<uint32_t>(n);
}

// --- The mesh --------------------------------------------------------------------------------

// A vertex's material (the shader's kStone ..: its colour's pattern, or what the draw does with it).
enum Material : int {
    kPlain = 0,  // its colour as it is (lacquer, gold, ink, straw)
    kStone,      // mottled and speckled
    kPaper,      // a sheet of paper (its writing is mesh: build::Sheet)
    kEarth,      // the ground: dark soil, red patches, wet places
    kSkyDome,    // the dome: the sky along the eye's ray
    kRidge,      // the far ridges: hazed less, so their dark outline stays
    kSoft,       // a glowing ball, soft at its edge (a lantern's halo)
    kIvory,      // the mask's face: u, v the signed distances to its crack and the crack's branch; crazed
    kLacquer,    // lacquered wood: grain streaks, worn lighter patches
    kStraw,      // the rope: fibre
    kInk,        // an ink pool: ripples in what it mirrors
    kMist,       // the realm's ground mist (glowing draw): drifting wisps from two noises (2026-12-18)
    kRay,        // a ray from the eclipse (glowing draw): its pulse's phase in u
    kWisp,       // a spirit wisp (glowing draw): it drifts and bobs, its phase in u
};

// One vertex (64 bytes; the shader's VSIn). Ground, mask, flake, sky, pillar and ember parts are
// in the lobby's own space. The frame's are the panel's: `extra` x, y say where on the panel
// (-1..1 of its half width and height; y below -5: at the real floor) and `p` is the offset
// from there in m (x right, y up, z toward the player).
struct Vertex {
    float p[3];
    float n[3];
    float c[3];      // the colour (lit parts: what the surface reflects; glowing parts: the light)
    float extra[4];  // x, y: the frame's place on the panel (static: x 1 for the mask's pieces, which have their
                     // own light); z: glow (below 0: that much in the pillar's shadow); w: gloss (glowing:
                     // the bands' phase)
    float uvm[3];    // u, v, material
};
static_assert(sizeof(Vertex) == 16 * sizeof(float));

// (kGround, kMask and kSky follow each other: the static scene, one draw.)
enum Part : int { kGround = 0, kMask, kSky, kFrame, kFlake, kPillar, kEmber, kParts };
inline const char* PartName(int part) {
    static const char* const kNames[kParts] = {"ground", "mask", "sky", "frame", "flake", "pillar", "ember"};
    return part >= 0 && part < kParts ? kNames[part] : "?";
}

struct Range {
    uint32_t first = 0, count = 0;  // vertices (a triangle list)
};

struct Mesh {
    std::vector<Vertex> v;
    Range part[kParts];
    uint32_t Triangles(int p) const { return p >= 0 && p < kParts ? part[p].count / 3 : 0; }
    // One eye's triangles with `flakes` and `embers` instances (the frame counted).
    uint32_t TrianglesAnEye(uint32_t flakes, uint32_t embers) const {
        return Triangles(kGround) + Triangles(kMask) + Triangles(kFrame) + Triangles(kSky) + Triangles(kPillar) +
               Triangles(kFlake) * flakes + Triangles(kEmber) * embers;
    }
};

namespace build {

struct V3 {
    float x = 0, y = 0, z = 0;
};
inline V3 Add(V3 a, V3 b) { return {a.x + b.x, a.y + b.y, a.z + b.z}; }
inline V3 Sub(V3 a, V3 b) { return {a.x - b.x, a.y - b.y, a.z - b.z}; }
inline V3 Mul(V3 a, float s) { return {a.x * s, a.y * s, a.z * s}; }
inline V3 Cross(V3 a, V3 b) { return {a.y * b.z - a.z * b.y, a.z * b.x - a.x * b.z, a.x * b.y - a.y * b.x}; }
inline float Dot(V3 a, V3 b) { return a.x * b.x + a.y * b.y + a.z * b.z; }
inline V3 Unit(V3 a) {
    const float l = std::sqrt(Dot(a, a));
    return l > 1.0e-9f ? Mul(a, 1.0f / l) : V3{0.0f, 1.0f, 0.0f};
}
inline float Smooth(float e0, float e1, float x) {
    float t = (x - e0) / (e1 - e0);
    t = t < 0.0f ? 0.0f : t > 1.0f ? 1.0f : t;
    return t * t * (3.0f - 2.0f * t);
}
inline float Bell(float x, float width) { return std::exp(-(x / width) * (x / width)); }

// A fixed hash (0..1): the same lobby every launch and on every PC.
inline float Hash(float a, float b = 0.0f) {
    const float s = std::sin(a * 127.1f + b * 311.7f) * 43758.5453f;
    return s - std::floor(s);
}

struct Look {
    V3 colour;
    float glow = 0.0f;
    float gloss = 0.0f;
    float ax = 0.0f, ay = 0.0f;  // the frame's place on the panel
    float material = kPlain;
    float u = 0.0f, v = 0.0f;
};
inline Look Of(V3 colour, float gloss, float material = kPlain, float glow = 0.0f) {
    Look k;
    k.colour = colour;
    k.gloss = gloss;
    k.material = material;
    k.glow = glow;
    return k;
}

inline Vertex Make(V3 p, V3 n, const Look& k) {
    Vertex v{};
    v.p[0] = p.x, v.p[1] = p.y, v.p[2] = p.z;
    v.n[0] = n.x, v.n[1] = n.y, v.n[2] = n.z;
    v.c[0] = k.colour.x, v.c[1] = k.colour.y, v.c[2] = k.colour.z;
    v.extra[0] = k.ax, v.extra[1] = k.ay, v.extra[2] = k.glow, v.extra[3] = k.gloss;
    v.uvm[0] = k.u, v.uvm[1] = k.v, v.uvm[2] = k.material;
    return v;
}

// A flat-shaded triangle (its face's normal by the winding).
inline void Tri(std::vector<Vertex>* out, V3 a, V3 b, V3 c, const Look& k) {
    const V3 n = Unit(Cross(Sub(b, a), Sub(c, a)));
    out->push_back(Make(a, n, k));
    out->push_back(Make(b, n, k));
    out->push_back(Make(c, n, k));
}
// A smooth triangle (the normals given).
inline void TriN(std::vector<Vertex>* out, V3 a, V3 na, V3 b, V3 nb, V3 c, V3 nc, const Look& k) {
    out->push_back(Make(a, na, k));
    out->push_back(Make(b, nb, k));
    out->push_back(Make(c, nc, k));
}
inline void Quad(std::vector<Vertex>* out, V3 a, V3 b, V3 c, V3 d, const Look& k) {
    Tri(out, a, b, c, k);
    Tri(out, a, c, d, k);
}

// The ground's height at (x, z): level (-kDrop) round the dais, the pillar and along the gates'
// way; low swells further out (never under -kDrop).
inline float GroundHeight(float x, float z) {
    const float r = std::sqrt(x * x + z * z);
    float a = Smooth(14.0f, 45.0f, r);
    a *= Smooth(8.0f, 18.0f, std::hypot(x - kPillarRight, z + kPillarAhead));
    float gx, gz, wx, wz;
    GateAt(0, &gx, &gz, &wx, &wz);
    const float along = x * wx + z * wz;
    if (along > 0.0f) a *= Smooth(3.5f, 10.0f, std::fabs(x * wz - z * wx));
    const float h = 0.55f * std::sin(x * 0.11f + 1.3f) * std::sin(z * 0.093f + 0.4f) + 0.3f * std::sin(x * 0.23f + z * 0.17f) +
                    0.18f * std::sin(x * 0.41f - z * 0.37f + 2.0f);
    return -kDrop + a * (h + 1.03f) * 0.75f;
}
inline V3 GroundNormal(float x, float z) {
    const float e = 0.25f;
    return Unit(V3{GroundHeight(x - e, z) - GroundHeight(x + e, z), 2.0f * e, GroundHeight(x, z - e) - GroundHeight(x, z + e)});
}

// A solid of revolution about the upright through `centre`: `count` points (radius, height over
// the centre) from the bottom up or the top down; each band's normal from its slope, turned
// outward (smooth round, a crisp edge between bands). A radius of 0 closes it.
inline void Revolve(std::vector<Vertex>* out, V3 centre, const float (*profile)[2], int count, int segments, const Look& k) {
    for (int i = 0; i + 1 < count; ++i) {
        const float r0 = profile[i][0], y0 = profile[i][1], r1 = profile[i + 1][0], y1 = profile[i + 1][1];
        const float dr = r1 - r0, dy = y1 - y0;
        const float len = std::sqrt(dr * dr + dy * dy);
        if (len < 1.0e-7f) continue;
        float nr = dy / len, ny = -dr / len;
        // Outward: away from the axis; a flat band (a top) faces up.
        if (nr < -1.0e-4f || (std::fabs(nr) <= 1.0e-4f && ny < 0.0f)) nr = -nr, ny = -ny;
        for (int j = 0; j < segments; ++j) {
            const float b0 = 6.2831853f * static_cast<float>(j) / segments, b1 = 6.2831853f * static_cast<float>(j + 1) / segments;
            const V3 d0{std::cos(b0), 0.0f, std::sin(b0)}, d1{std::cos(b1), 0.0f, std::sin(b1)};
            const V3 n0 = Unit(V3{d0.x * nr, ny, d0.z * nr}), n1 = Unit(V3{d1.x * nr, ny, d1.z * nr});
            const V3 a = Add(centre, V3{d0.x * r0, y0, d0.z * r0}), b = Add(centre, V3{d1.x * r0, y0, d1.z * r0});
            const V3 c = Add(centre, V3{d1.x * r1, y1, d1.z * r1}), d = Add(centre, V3{d0.x * r1, y1, d0.z * r1});
            if (r0 > 1.0e-6f) TriN(out, a, n0, c, n1, b, n1, k);
            if (r1 > 1.0e-6f) TriN(out, a, n0, d, n0, c, n1, k);
        }
    }
}

// --- Stone relief (2026-12-18, the owner: "generative mesh manipulation to make it tesselated and
// then baked in, like a fancy bump map") ---
// The flat stone tops (the stepping stones, the dais, the plinth) are made of rings of vertices
// instead of one fan, each raised or sunk by a fixed noise (worn hollows and lumps), its normal
// taken from that surface and its colour darker in the hollows: the per-vertex light (VSMain)
// then shades the relief, once a vertex, nothing more a pixel. The relief fades to nothing at
// the outline, so the top still meets its chamfer exactly.

// Smooth value noise in the plane, 0..1, the same on every PC (Hash at the cells' corners).
inline float ValueNoise(float x, float z) {
    const float ix = std::floor(x), iz = std::floor(z);
    float fx = x - ix, fz = z - iz;
    fx = fx * fx * (3.0f - 2.0f * fx);
    fz = fz * fz * (3.0f - 2.0f * fz);
    const float a = Hash(ix, iz), b = Hash(ix + 1.0f, iz), c = Hash(ix, iz + 1.0f), d = Hash(ix + 1.0f, iz + 1.0f);
    return a + (b - a) * fx + (c - a) * fz + (a - b - c + d) * fx * fz;
}

// Worn stone's relief at (x, z), m: broad hollows, then lumps, then grain; about -amp .. +amp.
inline float StoneRelief(float x, float z, float seed, float amp) {
    const float h = 0.55f * (ValueNoise(x * 3.1f + seed, z * 3.1f - seed) - 0.5f) +
                    0.30f * (ValueNoise(x * 7.3f - seed * 1.7f, z * 7.3f + seed) - 0.5f) +
                    0.15f * (ValueNoise(x * 17.0f + seed * 2.1f, z * 17.0f - seed * 0.6f) - 0.5f);
    return 2.0f * amp * h;
}

// A stone top with relief: the outline `edge` (n points round `middle`, all at `middle`'s height,
// in order round it), each edge split `split` times, filled with `rings` rings of vertices.
inline void ReliefTop(std::vector<Vertex>* out, V3 middle, const V3* edge, int n, int split, int rings, float amp,
                      float seed, const Look& k) {
    const int around = n * split;
    std::vector<V3> p(static_cast<size_t>((rings + 1) * around)), nm(p.size());
    std::vector<float> shade(p.size());
    auto outline = [&](int m) {
        const int i = m / split, j = (i + 1) % n;
        const float t = static_cast<float>(m % split) / split;
        return Add(edge[i], Mul(Sub(edge[j], edge[i]), t));
    };
    constexpr float kStep = 0.01f;  // m: the normal's finite difference
    for (int r = 0; r <= rings; ++r) {
        const float f = static_cast<float>(r) / rings;
        const float fade = 1.0f - Smooth(0.78f, 1.0f, f);  // nothing at the outline
        for (int m = 0; m < around; ++m) {
            const V3 o = outline(m);
            const float x = middle.x + (o.x - middle.x) * f, z = middle.z + (o.z - middle.z) * f;
            const float rel = StoneRelief(x, z, seed, amp) * fade;
            const size_t at = static_cast<size_t>(r * around + m);
            p[at] = V3{x, middle.y + rel, z};
            const float dx = (StoneRelief(x + kStep, z, seed, amp) - StoneRelief(x - kStep, z, seed, amp)) * fade / (2.0f * kStep);
            const float dz = (StoneRelief(x, z + kStep, seed, amp) - StoneRelief(x, z - kStep, seed, amp)) * fade / (2.0f * kStep);
            nm[at] = Unit(V3{-dx, 1.0f, -dz});
            const float depth = amp > 0.0f ? rel / amp : 0.0f;
            shade[at] = 1.0f + 0.32f * (depth < -1.0f ? -1.0f : depth > 1.0f ? 1.0f : depth);  // hollows darker
        }
    }
    auto put = [&](size_t at) {
        Look kk = k;
        kk.colour = Mul(k.colour, shade[at]);
        out->push_back(Make(p[at], nm[at], kk));
    };
    const float mid = StoneRelief(middle.x, middle.z, seed, amp);
    Look km = k;
    const float md = amp > 0.0f ? mid / amp : 0.0f;
    km.colour = Mul(k.colour, 1.0f + 0.32f * (md < -1.0f ? -1.0f : md > 1.0f ? 1.0f : md));
    const V3 centre{middle.x, middle.y + mid, middle.z};
    const float cdx = (StoneRelief(middle.x + kStep, middle.z, seed, amp) - StoneRelief(middle.x - kStep, middle.z, seed, amp)) / (2.0f * kStep);
    const float cdz = (StoneRelief(middle.x, middle.z + kStep, seed, amp) - StoneRelief(middle.x, middle.z - kStep, seed, amp)) / (2.0f * kStep);
    const V3 cn = Unit(V3{-cdx, 1.0f, -cdz});
    for (int m = 0; m < around; ++m) {
        const int m1 = (m + 1) % around;
        // The middle's fan (ring 0 is the middle itself: its points coincide).
        out->push_back(Make(centre, cn, km));
        put(static_cast<size_t>(1 * around + m1));
        put(static_cast<size_t>(1 * around + m));
        for (int r = 1; r < rings; ++r) {
            const size_t a = static_cast<size_t>(r * around + m), b = static_cast<size_t>(r * around + m1);
            const size_t c = static_cast<size_t>((r + 1) * around + m1), d = static_cast<size_t>((r + 1) * around + m);
            put(a), put(c), put(d);
            put(a), put(b), put(c);
        }
    }
}

// A round stone top with relief (radius `radius` at `centre`'s height).
inline void ReliefDisc(std::vector<Vertex>* out, V3 centre, float radius, int sides, int rings, float amp, float seed,
                       const Look& k) {
    std::vector<V3> edge(static_cast<size_t>(sides));
    for (int i = 0; i < sides; ++i) {
        const float a = 6.2831853f * static_cast<float>(i) / sides;
        edge[static_cast<size_t>(i)] = V3{centre.x + std::cos(a) * radius, centre.y, centre.z + std::sin(a) * radius};
    }
    ReliefTop(out, centre, edge.data(), sides, 1, rings, amp, seed, k);
}

// One of the modelled props (render/MenuLobbyAssets.h), standing at `at`, its +x turned to
// (cos turn, sin turn) on the ground, sized by `size`; each of its material slots a look. Its
// baked occlusion darkens its colour (not what glows).
inline void Prop(std::vector<Vertex>* out, const assets::Asset& a, V3 at, float turn, V3 size, const Look* slots, int count) {
    const float c = std::cos(turn), s = std::sin(turn);
    for (uint32_t i = 0; i < a.indices; ++i) {
        const float* f = a.v + static_cast<size_t>(a.i[i]) * assets::kFloats;
        const V3 p{f[0] * size.x, f[1] * size.y, f[2] * size.z};
        const V3 n = Unit(V3{f[3] / size.x, f[4] / size.y, f[5] / size.z});
        int slot = static_cast<int>(f[7]);
        slot = slot < 0 ? 0 : slot >= count ? count - 1 : slot;
        Look k = slots[slot];
        if (k.glow <= 0.0f) k.colour = Mul(k.colour, 0.22f + 0.78f * f[6]);
        out->push_back(Make(Add(at, V3{p.x * c - p.z * s, p.y, p.x * s + p.z * c}), V3{n.x * c - n.z * s, n.y, n.x * s + n.z * c}, k));
    }
}

// The scrap: a curled sheet 1 x 1 (x across, y along), curling toward +z, its torn edge
// jittered; smooth normals. `flat`: lying on the ground (y up), `size` across and `size * tall`
// along. `writing` above 0: written on, on its +z side (its upper side when lying): two columns
// of four signs, each a few brush strokes (thin where they start, full where they end), and on
// some a red seal: thin pieces of mesh just over the sheet (no texture, nothing for a pixel to
// work out). Signs of no script: marks that read as writing from a step away; `writing` picks them.
inline void Sheet(std::vector<Vertex>* out, V3 at, float size, float turn, bool flat, float seed, Look k, float writing = 0.0f,
                  float tall = 1.0f) {
    constexpr int kX = 4, kY = 3;
    const float c = std::cos(turn), s = std::sin(turn);
    const float curl = flat ? 0.35f + 0.5f * Hash(seed, 77.0f) : 0.9f;  // z = curl * x^2: curling up at its sides
    // The sheet's point at (x, y) (-0.5..0.5), `lift` off its surface, and its normal there.
    auto place = [&](float x, float y, float torn, float lift, V3* n) {
        const float wave = flat ? 0.05f * std::sin(y * 5.0f + seed) : 0.0f;
        V3 nn = Unit(V3{-2.0f * curl * x, 0.0f, 1.0f});
        V3 q = Add(V3{x + torn, (y - torn * 0.5f) * tall, curl * x * x + wave}, Mul(nn, lift));
        if (flat) {
            // On the ground: x stays across, y goes along -z, the curl up.
            q = V3{q.x, q.z * 0.6f, -q.y};
            nn = Unit(V3{nn.x, nn.z, -nn.y});
            q = V3{q.x * c - q.z * s, q.y, q.x * s + q.z * c};
            nn = V3{nn.x * c - nn.z * s, nn.y, nn.x * s + nn.z * c};
        }
        *n = nn;
        return Add(Mul(q, size), at);
    };
    V3 p[kY + 1][kX + 1], n[kY + 1][kX + 1];
    for (int iy = 0; iy <= kY; ++iy) {
        for (int ix = 0; ix <= kX; ++ix) {
            const float torn = (ix == 0 || ix == kX || iy == 0 || iy == kY)
                                   ? 0.08f * (Hash(seed + static_cast<float>(ix), static_cast<float>(iy)) - 0.5f)
                                   : 0.0f;
            p[iy][ix] = place(static_cast<float>(ix) / kX - 0.5f, static_cast<float>(iy) / kY - 0.5f, torn, 0.0f, &n[iy][ix]);
        }
    }
    for (int iy = 0; iy < kY; ++iy) {
        for (int ix = 0; ix < kX; ++ix) {
            TriN(out, p[iy][ix], n[iy][ix], p[iy][ix + 1], n[iy][ix + 1], p[iy + 1][ix + 1], n[iy + 1][ix + 1], k);
            TriN(out, p[iy][ix], n[iy][ix], p[iy + 1][ix + 1], n[iy + 1][ix + 1], p[iy + 1][ix], n[iy + 1][ix], k);
        }
    }
    if (writing <= 0.0f) return;
    const float lift = 0.012f;
    const Look ink = Of(V3{0.02f, 0.012f, 0.012f}, 0.0f);
    // A quad on the sheet from (x0, y0), `w0` wide, to (x1, y1), `w1` wide.
    auto stroke = [&](float x0, float y0, float w0, float x1, float y1, float w1, const Look& look) {
        float dx = x1 - x0, dy = y1 - y0;
        const float len = std::sqrt(dx * dx + dy * dy);
        if (len < 1.0e-5f) return;
        dx /= len, dy /= len;
        V3 na, nb, nc, nd;
        const V3 a = place(x0 + dy * w0, y0 - dx * w0, 0.0f, lift, &na), b = place(x0 - dy * w0, y0 + dx * w0, 0.0f, lift, &nb);
        const V3 cc = place(x1 - dy * w1, y1 + dx * w1, 0.0f, lift, &nc), d = place(x1 + dy * w1, y1 - dx * w1, 0.0f, lift, &nd);
        TriN(out, a, na, b, nb, cc, nc, look);
        TriN(out, a, na, cc, nc, d, nd, look);
    };
    for (int column = 0; column < 2; ++column) {
        for (int row = 0; row < 4; ++row) {
            const float key = writing * 31.0f + static_cast<float>(column) * 7.0f + static_cast<float>(row) * 13.0f;
            if (Hash(key, 15.7f) < 0.12f) continue;  // a gap in the column
            if (!flat && row == 3) continue;         // (a flying scrap: fewer strokes, there are hundreds)
            const float r1 = Hash(key, 0.1f), r2 = Hash(key, 1.3f), r3 = Hash(key, 2.9f), r4 = Hash(key, 4.7f), r5 = Hash(key, 6.1f),
                        r6 = Hash(key, 8.3f);
            // The sign's cell on the sheet: (u, v) 0..1 in it, v down.
            const float cw = 0.33f, ch = 0.19f, cx = -0.37f + 0.40f * static_cast<float>(column), cy = 0.42f - 0.215f * static_cast<float>(row);
            auto mark = [&](float u0, float v0, float u1, float v1) {
                stroke(cx + u0 * cw, cy - v0 * ch, 0.014f, cx + u1 * cw, cy - v1 * ch, 0.030f, ink);
            };
            const float y0 = 0.2f + 0.5f * r2;
            mark(0.12f + 0.2f * r1, y0, 0.9f - 0.2f * r3, y0 + 0.12f * (r4 - 0.5f));           // across
            const float x1 = 0.3f + 0.4f * r5;
            mark(x1, 0.1f + 0.15f * r6, x1 + 0.14f * (r2 - 0.5f), 0.9f - 0.2f * r1);           // down
            if (flat && r4 > 0.3f) mark(0.5f + 0.25f * r3, 0.3f + 0.3f * r1, 0.12f + 0.25f * r6, 0.82f + 0.1f * r2);  // a sweep to the left
        }
    }
    if (Hash(writing, 3.7f) > 0.45f) {
        const Look seal = Of(V3{0.55f, 0.035f, 0.02f}, 0.0f);
        stroke(-0.30f, -0.34f, 0.065f, -0.17f, -0.34f, 0.065f, seal);
    }
}

// A flat ring in y (radii r0..r1, from angle a0 to a1), its normal up.
inline void Ring(std::vector<Vertex>* out, V3 centre, float r0, float r1, float a0, float a1, int segments,
                 const Look& k, float (*width)(float) = nullptr) {
    const V3 up{0.0f, 1.0f, 0.0f};
    for (int i = 0; i < segments; ++i) {
        const float t0 = static_cast<float>(i) / segments, t1 = static_cast<float>(i + 1) / segments;
        const float b0 = a0 + (a1 - a0) * t0, b1 = a0 + (a1 - a0) * t1;
        const float w0 = width ? width(t0) : 1.0f, w1 = width ? width(t1) : 1.0f;
        const float m = 0.5f * (r0 + r1), h = 0.5f * (r1 - r0);
        const V3 i0 = Add(centre, V3{std::cos(b0) * (m - h * w0), 0.0f, std::sin(b0) * (m - h * w0)});
        const V3 o0 = Add(centre, V3{std::cos(b0) * (m + h * w0), 0.0f, std::sin(b0) * (m + h * w0)});
        const V3 i1 = Add(centre, V3{std::cos(b1) * (m - h * w1), 0.0f, std::sin(b1) * (m - h * w1)});
        const V3 o1 = Add(centre, V3{std::cos(b1) * (m + h * w1), 0.0f, std::sin(b1) * (m + h * w1)});
        TriN(out, i0, up, o0, up, o1, up, k);
        TriN(out, i0, up, o1, up, i1, up, k);
    }
}

// An upright cylinder's side (radius r, y0..y1 over `centre`, open), smooth.
inline void Tube(std::vector<Vertex>* out, V3 centre, float r, float y0, float y1, int segments, const Look& k) {
    for (int i = 0; i < segments; ++i) {
        const float b0 = 6.2831853f * static_cast<float>(i) / segments;
        const float b1 = 6.2831853f * static_cast<float>(i + 1) / segments;
        const V3 n0{std::cos(b0), 0.0f, std::sin(b0)}, n1{std::cos(b1), 0.0f, std::sin(b1)};
        const V3 a = Add(centre, V3{n0.x * r, y0, n0.z * r}), b = Add(centre, V3{n1.x * r, y0, n1.z * r});
        const V3 c = Add(centre, V3{n1.x * r, y1, n1.z * r}), d = Add(centre, V3{n0.x * r, y1, n0.z * r});
        TriN(out, a, n0, b, n1, c, n1, k);
        TriN(out, a, n0, c, n1, d, n0, k);
    }
}

// A disc in y facing up, its glow from `centreGlow` at the middle to `edgeGlow` at the rim.
inline void Disc(std::vector<Vertex>* out, V3 centre, float r, int segments, Look k, float centreGlow, float edgeGlow,
                 float seed = -1.0f) {
    const V3 up{0.0f, 1.0f, 0.0f};
    Look mid = k, rim = k;
    mid.glow = centreGlow;
    rim.glow = edgeGlow;
    for (int i = 0; i < segments; ++i) {
        const float b0 = 6.2831853f * static_cast<float>(i) / segments;
        const float b1 = 6.2831853f * static_cast<float>(i + 1) / segments;
        // `seed`: an ink pool's soft, uneven outline (waves round it).
        auto blob = [&](float b) {
            if (seed < 0.0f) return 1.0f;
            const float p1 = 6.2831853f * Hash(seed, 1.0f), p2 = 6.2831853f * Hash(seed, 2.0f);
            const float p3 = 6.2831853f * Hash(seed, 3.0f), p4 = 6.2831853f * Hash(seed, 4.0f);
            return 1.0f + 0.24f * std::sin(2.0f * b + p1) + 0.14f * std::sin(3.0f * b + p2) + 0.08f * std::sin(5.0f * b + p3) +
                   0.04f * std::sin(9.0f * b + p4);
        };
        const float j0 = blob(b0), j1 = blob(b1);
        out->push_back(Make(centre, up, mid));
        out->push_back(Make(Add(centre, V3{std::cos(b1) * r * j1, 0.0f, std::sin(b1) * r * j1}), up, rim));
        out->push_back(Make(Add(centre, V3{std::cos(b0) * r * j0, 0.0f, std::sin(b0) * r * j0}), up, rim));
    }
}

// An ink pool: a disc in y with a soft, uneven outline (waves round it), in rings (what it
// mirrors is worked out at its vertices).
inline void Pool(std::vector<Vertex>* out, V3 centre, float r, int segments, int rings, const Look& k, float seed) {
    const V3 up{0.0f, 1.0f, 0.0f};
    const float p1 = 6.2831853f * Hash(seed, 1.0f), p2 = 6.2831853f * Hash(seed, 2.0f);
    const float p3 = 6.2831853f * Hash(seed, 3.0f), p4 = 6.2831853f * Hash(seed, 4.0f);
    auto at = [&](int ring, int j) {
        const float b = 6.2831853f * static_cast<float>(j) / segments;
        const float blob = 1.0f + 0.24f * std::sin(2.0f * b + p1) + 0.14f * std::sin(3.0f * b + p2) + 0.08f * std::sin(5.0f * b + p3) +
                           0.04f * std::sin(9.0f * b + p4);
        const float d = r * blob * static_cast<float>(ring) / rings;
        return Add(centre, V3{std::cos(b) * d, 0.0f, std::sin(b) * d});
    };
    for (int ring = 0; ring < rings; ++ring) {
        for (int j = 0; j < segments; ++j) {
            if (ring > 0) TriN(out, at(ring, j), up, at(ring + 1, j + 1), up, at(ring, j + 1), up, k);
            TriN(out, at(ring, j), up, at(ring + 1, j), up, at(ring + 1, j + 1), up, k);
        }
    }
}

// A ball (radius r), smooth.
inline void Ball(std::vector<Vertex>* out, V3 centre, float r, int lat, int lon, const Look& k) {
    auto at = [&](int i, int j, V3* n) {
        const float a = 3.14159265f * static_cast<float>(i) / lat, b = 6.2831853f * static_cast<float>(j) / lon;
        *n = V3{std::sin(a) * std::cos(b), std::cos(a), std::sin(a) * std::sin(b)};
        return Add(centre, Mul(*n, r));
    };
    for (int i = 0; i < lat; ++i) {
        for (int j = 0; j < lon; ++j) {
            V3 n00, n01, n10, n11;
            const V3 p00 = at(i, j, &n00), p01 = at(i, j + 1, &n01), p10 = at(i + 1, j, &n10), p11 = at(i + 1, j + 1, &n11);
            if (i > 0) TriN(out, p00, n00, p01, n01, p11, n11, k);
            if (i + 1 < lat) TriN(out, p00, n00, p11, n11, p10, n10, k);
        }
    }
}

// --- The parts ---

inline float EnsoWidth(float t) {
    // A brush ring: thick where it starts, thin and dry where it ends.
    return 0.35f + 0.9f * std::sin(3.14159265f * std::sqrt(t)) * (1.0f - 0.45f * t);
}

// The shadow a standing thing at (x, z) throws on the ground, away from the pillar: a strip of
// the ground's own surface just over it, dark in its middle (the shader takes that much of the
// pillar's light from it), soft at its edges, fading along its length.
inline void Shadow(std::vector<Vertex>* out, float x, float z, float halfWidth, float length, float strength) {
    const float dx = x - kPillarRight, dz = z + kPillarAhead;
    const float d = std::sqrt(dx * dx + dz * dz);
    if (d < 0.5f) return;
    const float ax = dx / d, az = dz / d, sx = -az, sz = ax;
    static constexpr float kAlong[] = {-0.05f, 0.0f, 0.12f, 0.3f, 0.55f, 0.8f, 1.0f};
    static constexpr float kAcross[] = {-1.55f, -0.7f, 0.7f, 1.55f};
    constexpr int kRows = sizeof(kAlong) / sizeof(kAlong[0]);
    V3 p[kRows][4];
    float dark[kRows][4];
    for (int i = 0; i < kRows; ++i) {
        const float t = kAlong[i];
        const float w = halfWidth * (1.0f + 0.5f * (t > 0.0f ? t : 0.0f));
        const float along = t * length;
        const float s = t < 0.0f ? 0.0f : strength * std::pow(1.0f - t, 1.4f);
        for (int j = 0; j < 4; ++j) {
            const float px = x + ax * along + sx * w * kAcross[j], pz = z + az * along + sz * w * kAcross[j];
            const float r = std::sqrt(px * px + pz * pz);
            p[i][j] = V3{px, GroundHeight(px, pz) + 0.007f + 0.0005f * r, pz};
            dark[i][j] = (j == 0 || j == 3) ? 0.0f : s;
        }
    }
    const V3 up{0.0f, 1.0f, 0.0f};
    Look k = Of(V3{0.0f, 0.0f, 0.0f}, 0.0f, kEarth);
    auto put = [&](int i, int j) {
        k.glow = -dark[i][j];
        out->push_back(Make(p[i][j], up, k));
    };
    for (int i = 0; i + 1 < kRows; ++i) {
        for (int j = 0; j < 3; ++j) {
            put(i, j), put(i + 1, j), put(i + 1, j + 1);
            put(i, j), put(i + 1, j + 1), put(i, j + 1);
        }
    }
}

// A stepping stone: an uneven slab, its top worn (ReliefTop), its edge chamfered.
inline constexpr float kSlabRelief = 0.012f;  // m: the stepping stones' hollows and lumps
inline constexpr float kDaisRelief = 0.002f;  // m: the dais' top is the real floor: barely
inline constexpr float kPlinthRelief = 0.008f;
inline void Slab(std::vector<Vertex>* out, float x, float z, float radius, float seed, const Look& k) {
    constexpr int kSides = 14;
    const float g = GroundHeight(x, z);
    V3 top[kSides], edge[kSides], foot[kSides];
    const float p1 = 6.2831853f * Hash(seed, 91.0f), p2 = 6.2831853f * Hash(seed, 92.0f);
    const float turn = 6.2831853f * Hash(seed, 93.0f), wide = 0.8f + 0.5f * Hash(seed, 94.0f);
    for (int i = 0; i < kSides; ++i) {
        const float a = 6.2831853f * (static_cast<float>(i) + 0.3f * Hash(seed, static_cast<float>(i))) / kSides;
        // A rounded, lopsided outline, longer one way.
        const float r = radius * (1.0f + 0.13f * std::sin(2.0f * a + p1) + 0.08f * std::sin(3.0f * a + p2) +
                                  0.06f * (Hash(seed + 3.0f, static_cast<float>(i)) - 0.5f));
        const float lx = std::cos(a) * r * wide, lz = std::sin(a) * r / wide;
        const V3 d{lx * std::cos(turn) - lz * std::sin(turn), 0.0f, lx * std::sin(turn) + lz * std::cos(turn)};
        top[i] = V3{x + d.x * 0.90f, g + 0.03f, z + d.z * 0.90f};
        edge[i] = V3{x + d.x, g + 0.019f, z + d.z};
        foot[i] = V3{x + d.x * 1.02f, g - 0.01f, z + d.z * 1.02f};
    }
    const V3 middle{x, g + 0.03f, z};
    // Worn hollows, lit a vertex: full detail near the dais, a few rings further out (the relief
    // is a centimetre: past ~12 m it is under a pixel), a fan past 25 m.
    const float fromSpot = std::sqrt(x * x + z * z);  // (not `far`: a Windows macro)
    const int split = fromSpot < 10.0f ? 2 : 1, rings = fromSpot < 10.0f ? 3 : fromSpot < 20.0f ? 2 : 1;
    ReliefTop(out, middle, top, kSides, split, rings, kSlabRelief, seed * 0.37f, k);
    for (int i = 0; i < kSides; ++i) {
        const int j = (i + 1) % kSides;
        Quad(out, top[i], edge[i], edge[j], top[j], k);
        Quad(out, edge[i], foot[i], foot[j], edge[j], k);
    }
}

// Whether a rock, a pool or a sheet may lie at (x, z): not on the dais, the plinth, the two
// ways or a lantern (`margin` m kept from each).
inline bool Free(float x, float z, float margin) {
    if (std::sqrt(x * x + z * z) < 2.6f + margin) return false;
    if (std::hypot(x - kPillarRight, z + kPillarAhead) < 5.6f + margin) return false;
    const float length = std::sqrt(kPillarRight * kPillarRight + kPillarAhead * kPillarAhead);
    const float ux = kPillarRight / length, uz = -kPillarAhead / length;
    const float alongP = x * ux + z * uz;
    if (alongP > 0.0f && alongP < length && std::fabs(x * uz - z * ux) < 1.0f + margin) return false;
    const float alongG = x * -ux + z * uz;
    if (alongG > 0.0f && alongG < 62.0f && std::fabs(x * uz + z * ux) < 2.9f + margin) return false;
    for (int i = 0; i < kLanterns; ++i) {
        float lx, lz;
        LanternAt(i, &lx, &lz);
        if (std::hypot(x - lx, z - lz) < 0.6f + margin) return false;
    }
    return true;
}

inline void Ground(std::vector<Vertex>* out) {
    const float g = -kDrop;  // the ground round the dais
    const V3 pillar{kPillarRight, g, -kPillarAhead};
    const float wayLength = std::sqrt(kPillarRight * kPillarRight + kPillarAhead * kPillarAhead);
    const float ux = kPillarRight / wayLength, uz = -kPillarAhead / wayLength;

    // The earth: rings round the menu's spot, close together near it, out to the haze's end.
    {
        // (The light is worked out at the vertices: 40 cm apart out past the lanterns, 1 m apart
        // out past the pillar and the first gates, then wider and wider.)
        float kRadii[96];
        int kRings = 0;
        for (float r = 1.2f; r < 13.9f; r += 0.4f) kRadii[kRings++] = r;
        for (float r = 14.0f; r < 46.5f; r += 1.0f) kRadii[kRings++] = r;
        for (float r : {50.0f, 55.0f, 61.0f, 70.0f, 82.0f, 98.0f, 120.0f, 150.0f, 185.0f, 225.0f}) kRadii[kRings++] = r;
        constexpr int kAround = 128;  // (160 until the realm's atmosphere took its triangles: 2026-12-18)
        const Look earth = Of(V3{0.05f, 0.03f, 0.028f}, 0.05f, kEarth);
        auto at = [&](int i, int j, V3* n) {
            const float a = 6.2831853f * static_cast<float>(j) / kAround;
            const float x = std::cos(a) * kRadii[i], z = std::sin(a) * kRadii[i];
            *n = GroundNormal(x, z);
            return V3{x, GroundHeight(x, z), z};
        };
        for (int i = 0; i + 1 < kRings; ++i) {
            for (int j = 0; j < kAround; ++j) {
                V3 n00, n01, n10, n11;
                const V3 p00 = at(i, j, &n00), p01 = at(i, j + 1, &n01), p10 = at(i + 1, j, &n10), p11 = at(i + 1, j + 1, &n11);
                TriN(out, p00, n00, p11, n11, p01, n01, earth);
                TriN(out, p00, n00, p10, n10, p11, n11, earth);
            }
        }
    }
    // Two ridges at the horizon: dark outlines, the further one paler in the haze.
    for (int ridge = 0; ridge < 2; ++ridge) {
        const float radius = ridge == 0 ? 120.0f : 190.0f;
        const float low = ridge == 0 ? 2.0f : 6.0f, high = ridge == 0 ? 15.0f : 30.0f;
        constexpr int kAround = 240;
        const Look rock = Of(V3{0.010f, 0.007f, 0.008f}, 0.0f, kRidge);
        auto top = [&](int j) {
            const float a = 6.2831853f * static_cast<float>(j % kAround) / kAround;
            const float s = static_cast<float>(ridge) * 2.3f;
            const float h = 0.42f * std::fabs(std::sin(3.0f * a + 1.0f + s)) + 0.27f * std::fabs(std::sin(7.0f * a + 2.0f + s)) +
                            0.18f * std::fabs(std::sin(17.0f * a + s)) + 0.13f * Hash(static_cast<float>(j % kAround), 60.0f + s);
            return V3{std::cos(a) * radius, low + (high - low) * h * h, std::sin(a) * radius};
        };
        for (int j = 0; j < kAround; ++j) {
            const V3 t0 = top(j), t1 = top(j + 1);
            const V3 b0{t0.x * 1.02f, g - 1.0f, t0.z * 1.02f}, b1{t1.x * 1.02f, g - 1.0f, t1.z * 1.02f};
            const V3 n0 = Unit(V3{-t0.x, radius * 0.5f, -t0.z}), n1 = Unit(V3{-t1.x, radius * 0.5f, -t1.z});
            TriN(out, b0, n0, t0, n0, t1, n1, rock);
            TriN(out, b0, n0, t1, n1, b1, n1, rock);
        }
    }
    // The dais: its top at the real floor (y 0), a chamfer, a lower step, down to the ground.
    {
        const Look stone = Of(V3{0.20f, 0.18f, 0.165f}, 0.12f, kStone);
        static constexpr float kProfile[][2] = {{1.93f, 0.0f},
                                                {1.97f, -0.012f}, {2.0f, -0.04f},   {2.0f, -0.085f},  {2.40f, -0.085f},
                                                {2.44f, -0.1f}, {2.46f, -0.125f}, {2.47f, -kDrop - 0.02f}};
        ReliefDisc(out, V3{0.0f, 0.0f, 0.0f}, 1.93f, 40, 10, kDaisRelief, 7.7f, stone);  // the top: the real floor, barely worn
        Revolve(out, V3{0.0f, 0.0f, 0.0f}, kProfile, sizeof(kProfile) / sizeof(kProfile[0]), 64, stone);
        // A groove's dark line near the rim, and the ensō (black, glossy: the pillar shows in it),
        // just over the top's relief (at most kDaisRelief up).
        Ring(out, V3{0.0f, kDaisRelief + 0.0015f, 0.0f}, 1.80f, 1.83f, 0.0f, 6.2831853f, 64, Of(V3{0.03f, 0.025f, 0.024f}, 0.2f));
        Ring(out, V3{0.0f, kDaisRelief + 0.0025f, 0.0f}, 1.16f, 1.40f, 1.9f, 1.9f + 6.0f, 72, Of(V3{0.012f, 0.006f, 0.006f}, 0.9f), EnsoWidth);
    }
    // The ways: stepping stones to the pillar's plinth, and through the gates.
    {
        const Look slab = Of(V3{0.17f, 0.155f, 0.145f}, 0.1f, kStone);
        int n = 0;
        for (float s = 2.95f; s < wayLength - 3.0f; s += 0.78f, ++n) {
            const float aside = 0.16f * (Hash(static_cast<float>(n), 71.0f) - 0.5f) + ((n & 1) ? 0.13f : -0.13f);
            Slab(out, ux * s - uz * aside, uz * s + ux * aside, 0.27f + 0.09f * Hash(static_cast<float>(n), 72.0f),
                 100.0f + static_cast<float>(n), slab);
        }
        for (float s = 2.95f; s < 58.0f; s += 0.82f + 0.012f * s, ++n) {
            const float aside = 0.2f * (Hash(static_cast<float>(n), 73.0f) - 0.5f) + ((n & 1) ? 0.15f : -0.15f);
            Slab(out, -ux * s - uz * aside, uz * s - ux * aside, 0.30f + 0.12f * Hash(static_cast<float>(n), 74.0f),
                 300.0f + static_cast<float>(n), slab);
        }
    }
    // The pillar's plinth (two steps) and its ring of standing stones.
    {
        const Look plinth = Of(V3{0.19f, 0.17f, 0.16f}, 0.15f, kStone);
        static constexpr float kProfile[][2] = {{2.75f, -0.02f}, {2.75f, 0.13f}, {2.70f, 0.16f}, {2.25f, 0.16f},
                                                {2.25f, 0.30f},  {2.20f, 0.33f}};
        Revolve(out, pillar, kProfile, sizeof(kProfile) / sizeof(kProfile[0]), 48, plinth);
        ReliefDisc(out, V3{pillar.x, pillar.y + 0.33f, pillar.z}, 2.20f, 32, 6, kPlinthRelief, 3.3f, plinth);
        const Look stone = Of(V3{0.15f, 0.135f, 0.13f}, 0.1f, kStone);
        const float wayAngle = std::atan2(-uz, -ux);  // the way in, from the menu's spot, stays open
        for (int i = 0; i < 9; ++i) {
            const float a = 6.2831853f * (static_cast<float>(i) + 0.3f * Hash(static_cast<float>(i), 9.0f)) / 9.0f;
            if (std::fabs(std::remainder(a - wayAngle, 6.2831853f)) < 0.34f) continue;
            const float h = 2.0f + 1.7f * Hash(static_cast<float>(i), 11.0f);
            const float x = pillar.x + std::cos(a) * 4.6f, z = pillar.z + std::sin(a) * 4.6f;
            Prop(out, (i & 1) ? assets::kMenhirA : assets::kMenhirB, V3{x, g - 0.03f, z},
                 a + 1.5707963f + 0.5f * (Hash(static_cast<float>(i), 12.0f) - 0.5f),
                 V3{1.9f + 0.6f * Hash(static_cast<float>(i), 13.0f), h, 1.9f}, &stone, 1);
            Shadow(out, x, z, 0.36f, 9.0f + 2.0f * h, 0.85f);
        }
    }
    // The lanterns.
    {
        const Look slots[2] = {Of(V3{0.21f, 0.20f, 0.185f}, 0.1f, kStone), Of(V3{1.0f, 0.52f, 0.17f}, 0.0f, kPlain, 1.25f)};
        for (int i = 0; i < kLanterns; ++i) {
            float x, z;
            LanternAt(i, &x, &z);
            Prop(out, assets::kLantern, V3{x, GroundHeight(x, z) - 0.01f, z}, 0.4f * static_cast<float>(i), V3{1.0f, 1.0f, 1.0f},
                 slots, 2);
            Shadow(out, x, z, 0.26f, 5.5f, 0.6f);
        }
    }
    // The gates: a row of torii going off to the left, each a little larger than the last.
    {
        const Look slots[4] = {Of(V3{0.46f, 0.032f, 0.018f}, 0.55f, kLacquer), Of(V3{0.022f, 0.016f, 0.015f}, 0.8f, kLacquer),
                               Of(V3{0.17f, 0.155f, 0.145f}, 0.1f, kStone), Of(V3{0.62f, 0.40f, 0.13f}, 0.9f)};
        for (int i = 0; i < kGates; ++i) {
            float x, z, wx, wz;
            GateAt(i, &x, &z, &wx, &wz);
            const float size = 1.0f + 0.05f * static_cast<float>(i);
            const float turn = std::atan2(wx, -wz);  // the gate's +x across the way: the way turned a quarter
            Prop(out, assets::kTorii, V3{x, GroundHeight(x, z) - 0.02f, z}, turn, V3{size, size, size}, slots, 4);
            const float px = std::cos(turn) * 1.75f * size, pz = std::sin(turn) * 1.75f * size;
            Shadow(out, x + px, z + pz, 0.2f * size, 13.0f, 0.8f);
            Shadow(out, x - px, z - pz, 0.2f * size, 13.0f, 0.8f);
        }
    }
    // Rocks: the modelled boulders, the near ones whole, the far ones their lighter cut.
    {
        const Look rock = Of(V3{0.17f, 0.155f, 0.145f}, 0.08f, kStone);
        static const assets::Asset* const kNear[3] = {&assets::kBoulderA, &assets::kBoulderB, &assets::kBoulderC};
        static const assets::Asset* const kFar[3] = {&assets::kBoulderALow, &assets::kBoulderBLow, &assets::kBoulderCLow};
        int placed = 0;
        for (int i = 0; placed < 54 && i < 400; ++i) {
            const float a = 6.2831853f * Hash(static_cast<float>(i), 1.0f);
            const float r = 3.4f + 44.0f * Hash(static_cast<float>(i), 2.0f) * Hash(static_cast<float>(i), 5.0f);
            const float x = std::cos(a) * r, z = std::sin(a) * r;
            const float s = (0.22f + 0.75f * Hash(static_cast<float>(i), 3.0f) * Hash(static_cast<float>(i), 6.0f)) * (0.8f + r / 28.0f);
            if (!Free(x, z, s * 1.3f)) continue;
            const int kind = static_cast<int>(Hash(static_cast<float>(i), 4.0f) * 2.999f);
            const float squash = 0.75f + 0.5f * Hash(static_cast<float>(i), 7.0f);
            Prop(out, r < 10.0f ? *kNear[kind] : *kFar[kind], V3{x, GroundHeight(x, z) - 0.03f * s, z},
                 6.2831853f * Hash(static_cast<float>(i), 8.0f), V3{s, s * squash, s}, &rock, 1);
            Shadow(out, x, z, 0.75f * s, 2.0f + 5.5f * s, 0.75f);
            ++placed;
        }
    }
    // Ink pools: black mirrors on the ground (over the shadows' strips).
    {
        const Look ink = Of(V3{0.008f, 0.004f, 0.004f}, 1.0f, kInk);
        int placed = 0;
        for (int i = 0; placed < 11 && i < 200; ++i) {
            const float a = 6.2831853f * Hash(static_cast<float>(i), 21.0f);
            const float r = 3.6f + 19.0f * Hash(static_cast<float>(i), 22.0f);
            const float size = 0.7f + 1.7f * Hash(static_cast<float>(i), 23.0f);
            const float x = std::cos(a) * r, z = std::sin(a) * r;
            if (!Free(x, z, size * 0.9f) || GroundHeight(x, z) > g + 0.001f) continue;
            Pool(out, V3{x, g + 0.016f + 0.0005f * r, z}, size, 40, 5, ink, 30.0f + static_cast<float>(i));
            ++placed;
        }
    }
    // Written sheets lying about (some dyed red, some long strips).
    {
        int placed = 0;
        for (int i = 0; placed < 120 && i < 600; ++i) {
            const float a = 6.2831853f * Hash(static_cast<float>(i), 31.0f);
            const float r = 2.7f + 15.0f * Hash(static_cast<float>(i), 32.0f) * Hash(static_cast<float>(i), 36.0f);
            const float x = std::cos(a) * r, z = std::sin(a) * r;
            if (!Free(x, z, -0.25f)) continue;
            const bool red = Hash(static_cast<float>(i), 34.0f) > 0.84f;
            const bool strip = Hash(static_cast<float>(i), 37.0f) > 0.7f;
            const Look paper = Of(red ? V3{0.50f, 0.06f, 0.04f} : V3{0.74f, 0.68f, 0.56f}, 0.04f, kPaper);  // (kPaper: for the tests' count)
            const float size = (strip ? 0.11f : 0.17f) + 0.12f * Hash(static_cast<float>(i), 33.0f);
            Sheet(out, V3{x, GroundHeight(x, z) + 0.022f, z}, size, 6.2831853f * Hash(static_cast<float>(i), 35.0f), true,
                  50.0f + static_cast<float>(i), paper, static_cast<float>(1 + i % 57), strip ? 2.4f : 1.3f);
            ++placed;
        }
    }
}

// The mask's outline at angle `a` (u right, v up; the face 1.56 wide, the chin pointed).
inline void MaskEdge(float a, float* u, float* v) {
    const float c = std::cos(a), s = std::sin(a);
    const float jaw = s < 0.0f ? 1.0f + 0.34f * s : 1.0f;    // narrower toward the chin
    const float chin = s < 0.0f ? 1.14f : 1.0f;             // the chin longer
    const float cheek = 1.0f + 0.08f * std::exp(-((s + 0.1f) * (s + 0.1f)) / 0.02f);  // the cheekbones flare
    *u = 0.78f * c * jaw * cheek;
    *v = 1.05f * s * chin + 0.05f;
}

// The distance from (u, v) to the segment (ax, ay)-(bx, by).
inline float ToSegment(float u, float v, float ax, float ay, float bx, float by) {
    const float dx = bx - ax, dy = by - ay;
    float t = ((u - ax) * dx + (v - ay) * dy) / (dx * dx + dy * dy);
    t = t < 0.0f ? 0.0f : t > 1.0f ? 1.0f : t;
    return std::hypot(ax + dx * t - u, ay + dy * t - v);
}

// The distance from (u, v) to a line of `count` points, signed by the side it is on (so that,
// carried by the vertices, it crosses 0 exactly on the line).
inline float ToLineSigned(float u, float v, const float (*line)[2], int count) {
    float best = 1.0e9f, sign = 1.0f;
    for (int i = 0; i + 1 < count; ++i) {
        const float d = ToSegment(u, v, line[i][0], line[i][1], line[i + 1][0], line[i + 1][1]);
        if (d < best) {
            best = d;
            const float cross = (line[i + 1][0] - line[i][0]) * (v - line[i][1]) - (line[i + 1][1] - line[i][1]) * (u - line[i][0]);
            sign = cross < 0.0f ? -1.0f : 1.0f;
        }
    }
    return best * sign;
}

// The mask's crack: down the left of the face, through the eye, from over its top to under its
// jaw (`seam`: the signed distance to it, above 0 on the face's middle side), and a branch from
// it across the cheek to the edge (`branch`; it counts only where seam is below 0). Its top passes
// between the horns, clear of the left one's root (2026-12-18), so the root's bone stays whole.
inline void MaskCrack(float u, float v, float* seam, float* branch) {
    static constexpr float kSeam[][2] = {{-0.09f, 1.30f}, {-0.14f, 0.64f},  {-0.19f, 0.40f},   {-0.33f, 0.12f},
                                         {-0.27f, -0.18f}, {-0.40f, -0.45f}, {-0.345f, -0.80f}, {-0.36f, -1.30f}};
    static constexpr float kBranch[][2] = {{0.2f, 0.37f}, {-0.33f, 0.12f}, {-0.47f, 0.07f}, {-0.60f, -0.05f}, {-1.0f, -0.2f}};
    *seam = ToLineSigned(u, v, kSeam, sizeof(kSeam) / sizeof(kSeam[0]));
    *branch = ToLineSigned(u, v, kBranch, sizeof(kBranch) / sizeof(kBranch[0]));
}

// The horns' roots on the forehead (the right one; the left mirrored) and the bone swelling
// round each, which the horn grows out of (MaskHeight raises it; Mask's horns start inside it).
// 2026-12-18 (the owner: "the mask horns need sculpting to connect them to the forehead").
inline constexpr float kHornU = 0.35f, kHornV = 0.69f;
inline constexpr float kHornSwell = 0.055f, kHornSwellWide = 0.13f;

// The swelling at (|u|, v): a mound round the root, drawn out toward the brow's outer end, so the
// bone runs up from the scowl into the horn.
inline float MaskHornSwell(float au, float v) {
    const float mound = Bell(std::hypot(au - kHornU, v - kHornV), kHornSwellWide);
    const float ridge = Bell(ToSegment(au, v, kHornU, kHornV, 0.52f, 0.40f), 0.07f);
    return kHornSwell * std::fmax(mound, 0.45f * ridge);
}

// The relief (toward the viewer) at (u, v) inside the outline, `rho` 0 at the middle .. 1 at
// the edge; `glow` how much it glows (eyes, mouth, crack), `colour` its paint.
inline float MaskHeight(float u, float v, float rho, float* glow, V3* colour) {
    const float au = std::fabs(u);
    float h = 0.34f * std::sqrt(std::fmax(1.0f - rho * rho, 0.0f));
    // The horns' roots: the bone swelling (fading at the outline, so the edge stays thin).
    h += MaskHornSwell(au, v) * Smooth(1.0f, 0.9f, rho);
    // The forehead's boss, and furrows across it.
    h += 0.05f * Bell(u, 0.35f) * Bell(v - 0.62f, 0.25f);
    // (The furrows smooth out over the horns' bone swelling.)
    const float rooted = Bell(std::hypot(au - kHornU, v - kHornV), 0.22f);
    h += 0.014f * std::sin(v * 52.0f + 3.0f * au) * Smooth(0.42f, 0.5f, v) * Smooth(0.9f, 0.8f, v) * Bell(u, 0.38f) * (1.0f - rooted);
    // The brow: a heavy scowl, its inner ends low and knotted over the nose.
    const float browV = 0.20f + 0.34f * au - 0.14f * au * au;
    const float brow = Bell(v - browV, 0.065f) * Smooth(0.72f, 0.56f, au);
    h += 0.14f * brow;
    h += 0.06f * Bell(u, 0.07f) * Bell(v - 0.23f, 0.085f);
    // The eyes: slanted, deep, empty.
    const float eu = au - 0.31f, ev = v - 0.055f - 0.40f * (au - 0.31f);
    const float eye = std::exp(-std::pow(eu / 0.15f, 2.0f) - std::pow(ev / 0.058f, 2.0f));
    h -= 0.25f * eye;
    // The nose: its bridge widening down to the wings.
    const float bridge = Smooth(0.22f, 0.05f, v) * Smooth(-0.47f, -0.36f, v);
    h += 0.15f * Bell(u, 0.06f + 0.05f * Smooth(0.1f, -0.4f, v)) * bridge * (0.5f + 0.5f * Smooth(0.15f, -0.35f, v));
    h += 0.065f * Bell(au - 0.115f, 0.06f) * Bell(v + 0.37f, 0.05f);
    // The cheekbones, and the creases from the nose's wings down round the mouth.
    h += 0.09f * Bell(au - 0.46f, 0.15f) * Bell(v + 0.10f, 0.12f);
    h -= 0.04f * Bell(ToSegment(au, v, 0.17f, -0.36f, 0.46f, -0.74f), 0.025f);
    // The mouth: a wide grimace open on its teeth, its corners pulled down; fangs.
    const float mv = v + 0.60f + 0.24f * u * u;
    const float mouth = std::exp(-std::pow(u / 0.37f, 4.0f) - std::pow(mv / 0.062f, 2.0f));
    h -= 0.17f * mouth;
    h += 0.05f * std::exp(-std::pow(u / 0.42f, 4.0f)) * (Bell(mv - 0.095f, 0.03f) + Bell(mv + 0.095f, 0.03f));
    const float teeth = std::pow(std::fabs(std::sin(u * 40.0f)), 0.6f) * std::exp(-std::pow(u / 0.31f, 4.0f)) * Bell(mv, 0.04f);
    const float fang = Bell(au - 0.235f, 0.03f) * Bell(mv - 0.005f, 0.06f);
    h += 0.085f * teeth + 0.07f * fang;
    // The chin's boss.
    h += 0.06f * Bell(u, 0.17f) * Bell(v + 0.88f, 0.10f);
    // The crack's groove (MaskCrack has its line; the shader draws its glow).
    float seam, branch;
    MaskCrack(u, v, &seam, &branch);
    h -= 0.035f * Bell(std::fmin(std::fabs(seam), seam > 0.0f ? 1.0f : std::fabs(branch)), 0.02f);
    // The paint: old ivory, stained; the sockets and the mouth dark; tears of red ink under the
    // eyes; the lips dark red; the teeth pale.
    const float stain = 0.80f + 0.2f * (0.5f + 0.5f * std::sin(u * 9.0f + 1.7f * std::sin(v * 7.0f))) * (0.6f + 0.4f * std::sin(v * 13.0f + u * 5.0f));
    V3 c = Mul(V3{0.82f, 0.76f, 0.63f}, stain);
    const float tear = Bell(au - 0.31f, 0.032f) * (v < 0.0f && v > -0.58f ? 1.0f : 0.0f) * (1.0f - std::fmin(1.0f, -v / 0.62f)) *
                       (0.75f + 0.25f * std::sin(v * 40.0f));
    const float lips = std::exp(-std::pow(u / 0.41f, 4.0f)) * Bell(mv, 0.105f);
    const float dark = std::fmin(1.0f, eye * 1.7f + mouth * 1.2f * (1.0f - std::fmin(1.0f, 1.4f * teeth + fang)));
    const float red = std::fmin(1.0f, tear * 1.2f + lips * 0.85f * (1.0f - std::fmin(1.0f, 1.6f * teeth + 1.3f * fang)));
    c = Add(Mul(c, (1.0f - dark) * (1.0f - red)), Add(Mul(V3{0.02f, 0.006f, 0.005f}, dark), Mul(V3{0.42f, 0.028f, 0.018f}, red * (1.0f - dark))));
    const float lit = std::fmin(1.0f, 1.5f * std::fmax(0.0f, eye - 0.38f));
    c = Add(Mul(c, 1.0f - lit), Mul(V3{1.0f, 0.17f, 0.045f}, lit));
    *colour = c;
    *glow = lit * 0.9f;
    return h;
}

// The mask: a polar grid over its outline (so its edge is smooth), a skirt for its thickness,
// and two horns; facing +z, tilted to look down, `scale` m to one unit, its middle at `at`.
// Its hollows are darkened (the relief's curvature, as occlusion).
inline void Mask(std::vector<Vertex>* out, V3 at, float scale, float tilt) {
    constexpr int kAround = 160, kRings = 56;
    const float ct = std::cos(tilt), st = std::sin(tilt);
    auto place = [&](V3 q) {  // the mask's unit space to the lobby's: tilted about x, scaled, moved
        const V3 r{q.x, q.y * ct - q.z * st, q.y * st + q.z * ct};
        return Add(Mul(r, scale), at);
    };
    auto turn = [&](V3 n) { return Unit(V3{n.x, n.y * ct - n.z * st, n.y * st + n.z * ct}); };
    // rho for any point: its share of the way to the outline (the face's own steps use it too).
    auto rhoAt = [](float u, float v) {
        float ex, ey;
        MaskEdge(std::atan2(v - 0.05f, u), &ex, &ey);
        const float len = std::sqrt(ex * ex + (ey - 0.05f) * (ey - 0.05f));
        return len > 1.0e-6f ? std::sqrt(u * u + (v - 0.05f) * (v - 0.05f)) / len : 0.0f;
    };
    auto heightAt = [&](float u, float v) {
        float g = 0.0f;
        V3 c;
        return MaskHeight(u, v, std::fmin(rhoAt(u, v), 1.0f), &g, &c);
    };
    // The face at (u, v): its point and normal in the mask's unit space, and its look.
    auto surface = [&](float u, float v, float rho, V3* q, V3* n, Look* k) {
        float glow = 0.0f;
        V3 colour;
        const float h = MaskHeight(u, v, rho, &glow, &colour);
        // The normal from the relief's slope (a small step each way).
        const float e = 0.004f;
        const float dx = (heightAt(u + e, v) - heightAt(u - e, v)) / (2.0f * e);
        const float dy = (heightAt(u, v + e) - heightAt(u, v - e)) / (2.0f * e);
        // The hollows: where the relief lies under its surroundings (a wider step).
        const float w = 0.035f;
        const float hollow =
            rho < 0.93f ? (heightAt(u + w, v) + heightAt(u - w, v) + heightAt(u, v + w) + heightAt(u, v - w)) * 0.25f - h : 0.0f;
        float open = 1.0f - 9.0f * hollow;
        open = open < 0.35f ? 0.35f : open > 1.12f ? 1.12f : open;
        *q = V3{u, v, h};
        *n = Unit(V3{-dx, -dy, 1.0f});
        *k = Of(glow > 0.02f ? colour : Mul(colour, open), 0.3f, kIvory, glow);
        k->ax = 1.0f;  // the mask's own light
        MaskCrack(u, v, &k->u, &k->v);
    };
    auto sample = [&](float a, float rho, V3* p, V3* n, Look* k) {
        float eu, ev;
        MaskEdge(a, &eu, &ev);
        V3 q, m;
        surface(eu * rho, (ev - 0.05f) * rho + 0.05f, rho, &q, &m, k);
        *p = place(q);
        *n = turn(m);
    };
    for (int j = 0; j < kAround; ++j) {
        const float a0 = 6.2831853f * static_cast<float>(j) / kAround;
        const float a1 = 6.2831853f * static_cast<float>(j + 1) / kAround;
        for (int i = 0; i < kRings; ++i) {
            const float r0 = static_cast<float>(i) / kRings, r1 = static_cast<float>(i + 1) / kRings;
            V3 p00, n00, p01, n01, p10, n10, p11, n11;
            Look k00, k01, k10, k11;
            sample(a0, r0, &p00, &n00, &k00);
            sample(a1, r0, &p01, &n01, &k01);
            sample(a0, r1, &p10, &n10, &k10);
            sample(a1, r1, &p11, &n11, &k11);
            if (i > 0) {
                out->push_back(Make(p00, n00, k00));
                out->push_back(Make(p11, n11, k11));
                out->push_back(Make(p01, n01, k01));
            }
            out->push_back(Make(p00, n00, k00));
            out->push_back(Make(p10, n10, k10));
            out->push_back(Make(p11, n11, k11));
        }
        // The skirt: the edge bent back, its thickness against the sky.
        float u0, v0, u1, v1;
        MaskEdge(a0, &u0, &v0);
        MaskEdge(a1, &u1, &v1);
        Look edge = Of(V3{0.34f, 0.30f, 0.24f}, 0.2f);
        edge.ax = 1.0f;
        Quad(out, place(V3{u0, v0, 0.0f}), place(V3{u1, v1, 0.0f}), place(V3{u1 * 0.95f, v1 * 0.95f, -0.17f}),
             place(V3{u0 * 0.95f, v0 * 0.95f, -0.17f}), edge);
    }
    // The horns: curved, tapering, ridged, grown out of the forehead's bone (2026-12-18, the
    // owner: "the mask horns need sculpting to connect them to the forehead"). Each runs along a
    // spine from inside the head (t below 0: it dives back steeply) out through its root to the
    // tip (t 1). Each line along it (one of kRound round it) is followed down to where it meets
    // the face (found on the heightfield, MaskHeight with the bone swelling); a fillet then
    // carries it out over the face and down onto it (a curve from the horn's side, along it, to
    // a point on the face a little way out, along the face), taking the face's point, normal and
    // paint there: no open end, no seam, the bone flowing up into the horn. A fillet that would
    // reach the outline is narrower (no sliver past the brow's edge).
    for (int side = -1; side <= 1; side += 2) {
        constexpr int kAlong = 18, kFillet = 6, kRound = 14, kRings = kFillet + kAlong;
        const float s = static_cast<float>(side);
        const float z0 = heightAt(kHornU, kHornV);
        auto spine = [&](float t) {
            const float bend = t < 0.0f ? 1.6f : 0.45f;
            return V3{s * (kHornU + 0.30f * t + 0.26f * t * t), kHornV + 0.80f * t - 0.10f * t * t * t, z0 - 0.03f + 0.24f * t - bend * t * t};
        };
        auto radius = [&](float t) {
            const float tt = t < 1.0f ? t : 1.0f;
            const float ridge = 1.0f + 0.06f * std::sin(tt * 6.2831853f / 0.13f) * Smooth(0.08f, 0.24f, tt) * Smooth(0.98f, 0.8f, tt);
            return (0.118f * std::pow(1.0f - tt, 0.8f) + 0.004f) * ridge;
        };
        // Line `j` at t, and (when asked) the tube's normal there.
        auto line = [&](int j, float t, V3* normal) {
            const V3 c = spine(t);
            const V3 step = Sub(spine(t + 0.01f), spine(t - 0.01f));
            const V3 axis = Unit(step);
            const V3 side1 = Unit(Cross(axis, V3{0.0f, 0.0f, 1.0f}));
            const V3 side2 = Cross(side1, axis);
            const float b = 6.2831853f * static_cast<float>(j) / kRound;
            const V3 d = Add(Mul(side1, std::cos(b)), Mul(side2, std::sin(b)));
            if (normal) {  // leaning up the horn as it narrows (the radius' slope)
                const float slope = (radius(t + 0.01f) - radius(t - 0.01f)) / std::sqrt(Dot(step, step));
                *normal = Unit(Sub(d, Mul(axis, slope)));
            }
            return Add(c, Mul(d, radius(t)));
        };
        auto above = [&](V3 q) { return q.z - heightAt(q.x, q.y); };
        // Where a line meets the face: the first crossing down from the free horn.
        auto meet = [&](int j) {
            float lo = 0.6f;
            while (lo > -0.8f && above(line(j, lo, nullptr)) > 0.0f) lo -= 0.01f;
            float hi = lo + 0.01f;
            for (int k = 0; k < 24; ++k) {
                const float mid = 0.5f * (lo + hi);
                (above(line(j, mid, nullptr)) > 0.0f ? hi : lo) = mid;
            }
            return hi;
        };
        // The spine's own crossing (the root's middle on the face).
        float lo = 0.6f;
        while (lo > -0.8f && above(spine(lo)) > 0.0f) lo -= 0.01f;
        const V3 middle = spine(lo + 0.005f);
        // Each line: where it meets the face, the fillet's foot out on the face (as far as the
        // outline allows, then evened round the ring), and where the fillet leaves the horn.
        constexpr float kWide = 0.05f, kUp = 0.10f;  // the fillet out on the face; up the horn (in t)
        float meetT[kRound], wide[kRound];
        V3 out1[kRound];
        for (int j = 0; j < kRound; ++j) {
            meetT[j] = meet(j);
            const V3 f = line(j, meetT[j], nullptr);
            V3 o = Sub(f, middle);
            o.z = 0.0f;
            out1[j] = Unit(o);
            wide[j] = kWide;
            for (int tries = 0; tries < 10 && rhoAt(f.x + out1[j].x * wide[j], f.y + out1[j].y * wide[j]) > 0.95f; ++tries) wide[j] *= 0.75f;
        }
        float even[kRound];
        for (int j = 0; j < kRound; ++j) {
            const float a = wide[(j + kRound - 1) % kRound], b = wide[j], c = wide[(j + 1) % kRound];
            even[j] = 0.25f * std::fmin(a, b) + 0.5f * b + 0.25f * std::fmin(c, b);
        }
        struct Ring {
            V3 p, n;
            Look k;
            bool face;  // lying (hidden) under the face: keeps the face's crack
        };
        Ring ring[kRings + 1][kRound + 1];
        const V3 horn0{0.50f, 0.36f, 0.20f};
        for (int j = 0; j <= kRound; ++j) {
            const int jj = j % kRound;
            // The fillet: B on the face (its tangent toward the horn), A on the horn's side (its
            // tangent up the horn), a cubic between them. Where it would dip under the face it
            // lies under it (hidden); where it rises, the face's normal and paint turn
            // into the horn's with its height over the face.
            const V3 f = line(jj, meetT[jj], nullptr);
            const float bu = f.x + out1[jj].x * even[jj], bv = f.y + out1[jj].y * even[jj];
            V3 footQ, footN;
            Look footK;
            surface(bu, bv, std::fmin(rhoAt(bu, bv), 1.0f), &footQ, &footN, &footK);
            const float tA = meetT[jj] + kUp;
            V3 nA;
            const V3 A = line(jj, tA, &nA);
            const V3 upA = Unit(Sub(line(jj, tA + 0.01f, nullptr), line(jj, tA - 0.01f, nullptr)));
            V3 toward = Sub(f, footQ);
            toward = Unit(Sub(toward, Mul(footN, Dot(toward, footN))));  // along the face
            const float span = std::sqrt(Dot(Sub(A, footQ), Sub(A, footQ)));
            const V3 m0 = Mul(toward, 0.7f * span), m1 = Mul(upA, 0.9f * span);
            for (int i = 0; i <= kRings; ++i) {
                V3 q, n;
                float along;  // 0 at the fillet's foot .. 1 at the tip
                if (i <= kFillet) {
                    const float a = static_cast<float>(i) / kFillet, a2 = a * a, a3 = a2 * a;
                    q = Add(Add(Mul(footQ, 2 * a3 - 3 * a2 + 1), Mul(m0, a3 - 2 * a2 + a)), Add(Mul(A, -2 * a3 + 3 * a2), Mul(m1, a3 - a2)));
                    n = Unit(Add(Mul(footN, 1.0f - Smooth(0.0f, 1.0f, a)), Mul(nA, Smooth(0.0f, 1.0f, a))));
                    along = 0.0f;
                } else {
                    const float a = static_cast<float>(i - kFillet) / kAlong;
                    const float t = tA + (1.0f - tA) * std::pow(a, 1.25f);
                    q = line(jj, t, &n);
                    along = a;
                }
                // The face under it: what lies on it or close over it looks like the face (its
                // normal, paint and crazing); what rises turns into horn with its height.
                V3 faceQ, faceN;
                Look faceK;
                const float rho = rhoAt(q.x, q.y);
                surface(q.x, q.y, std::fmin(rho, 1.0f), &faceQ, &faceN, &faceK);
                const float lift = rho < 1.0f ? q.z - faceQ.z : 1.0f;
                bool onFace = false;
                // Close over the face it lies under it instead, hidden (deep enough for the depth
                // buffer's steps at that distance, about 0.017 m: 0.008 is 0.14 m).
                if (lift < 0.01f && i < kFillet) q.z = faceQ.z - 0.008f, onFace = true;
                const float w = i == kRings ? 1.0f : Smooth(0.01f, 0.07f, lift);
                n = Unit(Add(Mul(faceN, 1.0f - w), Mul(n, w)));
                const float tint = w * (0.35f + 0.65f * Smooth(0.0f, 0.35f, along));
                const V3 horn = Mul(horn0, 1.0f - 0.75f * along);
                Look k = Of(Add(Mul(faceK.colour, 1.0f - tint), Mul(horn, tint)), 0.3f + 0.25f * tint, kIvory);
                k.u = faceK.u, k.v = faceK.v;
                k.ax = 1.0f;
                ring[i][j] = Ring{place(q), turn(n), k, onFace};
            }
        }
        // Each triangle: the face's crack only on the part lying on the face (it runs under
        // the horn's root and stops); none on the horn.
        auto put = [&](const Ring& a, const Ring& b, const Ring& c) {
            const bool face = a.face && b.face && c.face;
            for (const Ring* r : {&a, &b, &c}) {
                Look k = r->k;
                if (!face) k.u = 1.0f, k.v = 1.0f;
                out->push_back(Make(r->p, r->n, k));
            }
        };
        for (int i = 0; i < kRings; ++i) {
            for (int j = 0; j < kRound; ++j) {
                put(ring[i][j], ring[i][j + 1], ring[i + 1][j + 1]);
                put(ring[i][j], ring[i + 1][j + 1], ring[i + 1][j]);
            }
        }
    }
}

// --- The panel's torii (in the panel's space: an anchor on the panel, an offset in m) ---

// A box: x from (ax0, x0) to (ax1, x1), y from (ay0, y0) to (ay1, y1) (an anchor -1..1 of the
// panel's half size, and m from there), z from z0 to z1 (m, +z toward the player). An anchor y
// of kFloor puts that side at the real floor.
inline constexpr float kFloor = -9.0f;
inline void FrameBox(std::vector<Vertex>* out, float ax0, float x0, float ax1, float x1, float ay0, float y0, float ay1,
                     float y1, float z0, float z1, Look k) {
    struct C {
        float ax, ay, x, y, z;
    };
    auto corner = [&](int ix, int iy, int iz) { return C{ix ? ax1 : ax0, iy ? ay1 : ay0, ix ? x1 : x0, iy ? y1 : y0, iz ? z1 : z0}; };
    auto put = [&](const C& c, V3 n) {
        Look l = k;
        l.ax = c.ax;
        l.ay = c.ay;
        out->push_back(Make(V3{c.x, c.y, c.z}, n, l));
    };
    auto face = [&](C a, C b, C c, C d, V3 n) {
        put(a, n), put(b, n), put(c, n);
        put(a, n), put(c, n), put(d, n);
    };
    const C c000 = corner(0, 0, 0), c100 = corner(1, 0, 0), c110 = corner(1, 1, 0), c010 = corner(0, 1, 0);
    const C c001 = corner(0, 0, 1), c101 = corner(1, 0, 1), c111 = corner(1, 1, 1), c011 = corner(0, 1, 1);
    face(c001, c101, c111, c011, V3{0, 0, 1});    // front
    face(c100, c000, c010, c110, V3{0, 0, -1});   // back
    face(c000, c001, c011, c010, V3{-1, 0, 0});   // left
    face(c101, c100, c110, c111, V3{1, 0, 0});    // right
    face(c011, c111, c110, c010, V3{0, 1, 0});    // top
    face(c000, c100, c101, c001, V3{0, -1, 0});   // bottom
}

// An upright round piece at the panel's side `ax` (-1 or 1), its axis `cx` m outside the edge
// and `cz` m toward the player: points (radius, height, the height's anchor) from the bottom up.
struct FramePoint {
    float r, y, ay;
};
inline void FrameRevolve(std::vector<Vertex>* out, float ax, float cx, float cz, const FramePoint* profile, int count,
                         int segments, Look k) {
    k.ax = ax;
    for (int i = 0; i + 1 < count; ++i) {
        const FramePoint& p0 = profile[i];
        const FramePoint& p1 = profile[i + 1];
        float nr = 1.0f, ny = 0.0f;  // a band between two anchors (the post's shaft): upright
        if (p0.ay == p1.ay) {
            const float dr = p1.r - p0.r, dy = p1.y - p0.y;
            const float len = std::sqrt(dr * dr + dy * dy);
            if (len < 1.0e-7f) continue;
            nr = dy / len, ny = -dr / len;
            if (nr < -1.0e-4f) nr = -nr, ny = -ny;
        }
        for (int j = 0; j < segments; ++j) {
            const float b0 = 6.2831853f * static_cast<float>(j) / segments, b1 = 6.2831853f * static_cast<float>(j + 1) / segments;
            const float c0 = std::cos(b0), s0 = std::sin(b0), c1 = std::cos(b1), s1 = std::sin(b1);
            const V3 n0 = Unit(V3{c0 * nr, ny, s0 * nr}), n1 = Unit(V3{c1 * nr, ny, s1 * nr});
            auto put = [&](const FramePoint& p, float c, float s, V3 n) {
                k.ay = p.ay;
                out->push_back(Make(V3{cx + c * p.r, p.y, cz + s * p.r}, n, k));
            };
            put(p0, c0, s0, n0), put(p1, c1, s1, n1), put(p0, c1, s1, n1);
            put(p0, c0, s0, n0), put(p1, c0, s0, n0), put(p1, c1, s1, n1);
        }
    }
}

// A lintel: `shape` (points (z, y), z toward the player, y up from `y0` m over the panel's top)
// swept along the panel's width and `over` m past each edge, rising `rise` m toward its ends,
// its top reaching `slant` m further out than its underside. Flat faces, closed ends.
inline void FrameSweep(std::vector<Vertex>* out, float over, float y0, const float (*shape)[2], int points, float rise,
                       float slant, int pieces, Look k) {
    float tall = 1.0e-6f;
    for (int i = 0; i < points; ++i) tall = std::fmax(tall, shape[i][1]);
    struct C {
        float ax, x, y, z;
    };
    auto at = [&](int piece, int point) {
        const float t = -1.0f + 2.0f * static_cast<float>(piece) / pieces;
        const float e = std::fabs(t);
        return C{t, t * (over + slant * (shape[point][1] / tall) * std::pow(e, 8.0f)), y0 + shape[point][1] + rise * std::pow(e, 2.6f),
                 shape[point][0]};
    };
    // Its normals as it stands at the panel's usual half width.
    auto where = [&](const C& c) { return V3{c.ax * (kRopeHalf - kPostOut) + c.x, c.y, c.z}; };
    auto put = [&](const C& c, V3 n) {
        k.ax = c.ax;
        k.ay = 1.0f;
        out->push_back(Make(V3{c.x, c.y, c.z}, n, k));
    };
    for (int piece = 0; piece < pieces; ++piece) {
        for (int point = 0; point < points; ++point) {
            const int next = (point + 1) % points;
            const C a = at(piece, point), b = at(piece + 1, point), c = at(piece + 1, next), d = at(piece, next);
            V3 n = Unit(Cross(Sub(where(b), where(a)), Sub(where(d), where(a))));
            // Outward: away from the shape's middle.
            float mz = 0.0f, my = 0.0f;
            for (int i = 0; i < points; ++i) mz += shape[i][0] / points, my += shape[i][1] / points;
            if (n.z * (shape[point][0] + shape[next][0] - 2.0f * mz) + n.y * (shape[point][1] + shape[next][1] - 2.0f * my) < 0.0f) {
                n = Mul(n, -1.0f);
            }
            put(a, n), put(b, n), put(c, n);
            put(a, n), put(c, n), put(d, n);
        }
    }
    for (int end = 0; end < 2; ++end) {
        const V3 n{end ? 1.0f : -1.0f, 0.0f, 0.0f};
        for (int point = 1; point + 1 < points; ++point) {
            put(at(end ? pieces : 0, 0), n), put(at(end ? pieces : 0, point), n), put(at(end ? pieces : 0, point + 1), n);
        }
    }
}

// The torii round the panel: round red posts on stone feet with black sleeves and caps, the
// black frame round the panel's edge (just outside it: the panel's quad covers its own
// rectangle) with a gold bead and gold corners, the red tie beam with its black wedges, a gold
// tablet over the middle, the red under-lintel and the black lintel with its upturned ends, and
// the shimenawa hung before the tie beam, its tassels and shide over the frame's top bar.
// Nothing of it hangs into the panel's rectangle.
inline void Frame(std::vector<Vertex>* out) {
    const Look black = Of(V3{0.025f, 0.018f, 0.016f}, 0.85f, kLacquer);
    const Look red = Of(V3{0.46f, 0.034f, 0.02f}, 0.7f, kLacquer);
    const Look gold = Of(V3{0.62f, 0.40f, 0.13f}, 0.9f);
    const Look stone = Of(V3{0.20f, 0.185f, 0.17f}, 0.1f, kStone);
    const float m = 0.018f, w = 0.045f;  // the frame: its gap from the panel and its width
    const float zb = -0.035f, zf = 0.008f;
    // The frame's four bars, each in pieces along its length (the light is a vertex's: a laser's
    // small light on a bar shows between its ends).
    constexpr int kPieces = 14;
    for (int i = 0; i < kPieces; ++i) {
        const float a0 = -1.0f + 2.0f * static_cast<float>(i) / kPieces, a1 = -1.0f + 2.0f * static_cast<float>(i + 1) / kPieces;
        const float e0 = i == 0 ? -m - w : 0.0f, e1 = i + 1 == kPieces ? m + w : 0.0f;  // the corners, past the edges
        FrameBox(out, a0, e0, a1, e1, 1, m, 1, m + w, zb, zf, black);      // top
        FrameBox(out, a0, e0, a1, e1, -1, -m - w, -1, -m, zb, zf, black);  // bottom
        const float f0 = i == 0 ? -m : 0.0f, f1 = i + 1 == kPieces ? m : 0.0f;
        FrameBox(out, -1, -m - w, -1, -m, a0, f0, a1, f1, zb, zf, black);  // left
        FrameBox(out, 1, m, 1, m + w, a0, f0, a1, f1, zb, zf, black);      // right
    }
    // A thin gold bead on the frame's face, all round.
    const float b0 = m + w * 0.42f, b1 = m + w * 0.56f;
    FrameBox(out, -1, -b1, 1, b1, 1, b0, 1, b1, zf, zf + 0.003f, gold);
    FrameBox(out, -1, -b1, 1, b1, -1, -b1, -1, -b0, zf, zf + 0.003f, gold);
    FrameBox(out, -1, -b1, -1, -b0, -1, -b0, 1, b0, zf, zf + 0.003f, gold);
    FrameBox(out, 1, b0, 1, b1, -1, -b0, 1, b0, zf, zf + 0.003f, gold);
    // Gold corner plates.
    for (int sx = -1; sx <= 1; sx += 2) {
        for (int sy = -1; sy <= 1; sy += 2) {
            const float fx = static_cast<float>(sx), fy = static_cast<float>(sy);
            const float xa = fx * (m + w + 0.002f), xb = fx * (m + w - 0.075f), xc = fx * (m - 0.002f);
            const float ya = fy * (m + w + 0.002f), yb = fy * (m + w - 0.075f), yc = fy * (m - 0.002f);
            // Along the top or bottom bar, and along the side bar.
            FrameBox(out, fx, std::fmin(xa, xb), fx, std::fmax(xa, xb), fy, std::fmin(ya, yc), fy, std::fmax(ya, yc), zf, zf + 0.0045f,
                     gold);
            FrameBox(out, fx, std::fmin(xa, xc), fx, std::fmax(xa, xc), fy, std::fmin(yb, yc), fy, std::fmax(yb, yc), zf, zf + 0.0045f,
                     gold);
        }
    }
    // The posts.
    const float top = 0.24f;  // the under-lintel's underside over the panel's top
    const float pz = -0.025f;
    for (int s = -1; s <= 1; s += 2) {
        const float side = static_cast<float>(s);
        const FramePoint foot[] = {{0.088f, 0.0f, kFloor}, {0.088f, 0.028f, kFloor}, {0.078f, 0.042f, kFloor}, {0.060f, 0.075f, kFloor},
                                   {0.049f, 0.085f, kFloor}};
        FrameRevolve(out, side, side * kPostOut, pz, foot, 5, 20, stone);
        const FramePoint sleeve[] = {{0.047f, 0.08f, kFloor}, {0.0475f, 0.26f, kFloor}, {0.0415f, 0.262f, kFloor}};
        FrameRevolve(out, side, side * kPostOut, pz, sleeve, 3, 20, black);
        const FramePoint shaft[] = {{0.0415f, 0.255f, kFloor}, {0.036f, top, 1.0f}};
        FrameRevolve(out, side, side * kPostOut, pz, shaft, 2, 20, red);
        const FramePoint cap[] = {{0.036f, top - 0.03f, 1.0f}, {0.052f, top - 0.026f, 1.0f}, {0.052f, top - 0.004f, 1.0f},
                                  {0.036f, top, 1.0f}};
        FrameRevolve(out, side, side * kPostOut, pz, cap, 4, 20, black);
        // The tie beam's wedges, each side of the post.
        for (int o = -1; o <= 1; o += 2) {
            const float x = side * kPostOut + static_cast<float>(o) * 0.052f;
            FrameBox(out, side, x - 0.007f, side, x + 0.007f, 1, 0.098f, 1, 0.162f, -0.052f, 0.002f, black);
        }
    }
    // The tie beam (nuki), through the posts.
    FrameBox(out, -1, -kPostOut - 0.105f, 1, kPostOut + 0.105f, 1, 0.105f, 1, 0.155f, -0.045f, -0.005f, red);
    // The strut and its tablet (gold, a black field).
    FrameBox(out, 0, -0.012f, 0, 0.012f, 1, 0.155f, 1, top, -0.04f, -0.012f, red);
    FrameBox(out, 0, -0.052f, 0, 0.052f, 1, 0.160f, 1, top - 0.006f, -0.012f, -0.003f, gold);
    FrameBox(out, 0, -0.044f, 0, 0.044f, 1, 0.168f, 1, top - 0.014f, -0.003f, -0.001f, black);
    // The lintels.
    static constexpr float kUnder[][2] = {{pz - 0.036f, 0.0f}, {pz + 0.036f, 0.0f}, {pz + 0.036f, 0.045f}, {pz - 0.036f, 0.045f}};
    FrameSweep(out, kPostOut + 0.13f, top, kUnder, 4, 0.03f, 0.0f, 20, red);
    static constexpr float kOver[][2] = {{pz - 0.047f, 0.0f}, {pz + 0.047f, 0.0f}, {pz + 0.058f, 0.05f}, {pz, 0.068f}, {pz - 0.058f, 0.05f}};
    FrameSweep(out, kPostOut + 0.20f, top + 0.045f, kOver, 5, 0.055f, 0.03f, 20, black);
    // The rope (render/MenuLobbyAssets.h kRope: x along its span, y its hang, z toward the
    // player): its span follows the panel's width, its ends at the posts.
    {
        const Look slots[2] = {Of(V3{0.62f, 0.49f, 0.28f}, 0.05f, kStraw), Of(V3{0.88f, 0.85f, 0.78f}, 0.02f, kPaper)};
        const assets::Asset& a = assets::kRope;
        for (uint32_t i = 0; i < a.indices; ++i) {
            const float* f = a.v + static_cast<size_t>(a.i[i]) * assets::kFloats;
            float t = f[0] / kRopeHalf;
            t = t < -1.0f ? -1.0f : t > 1.0f ? 1.0f : t;
            int slot = static_cast<int>(f[7]);
            Look k = slots[slot < 0 ? 0 : slot > 1 ? 1 : slot];
            if (slot == 0) k.colour = Mul(k.colour, 0.3f + 0.7f * f[6]);  // (the thin shide shadow themselves too much)
            k.ax = t;
            k.ay = 1.0f;
            out->push_back(Make(V3{t * kPostOut, 0.155f + f[1], 0.021f + f[2]}, Unit(V3{f[3], f[4], f[5]}), k));
        }
    }
}

// The flake: one curled, written scrap 1 x 1 at the origin (the shader places, turns and sizes
// each: the same signs on every scrap, turned and mirrored; an ink scrap is all black).
inline void Flake(std::vector<Vertex>* out) {
    Sheet(out, V3{}, 1.0f, 0.0f, false, 7.0f, Of(V3{0.78f, 0.71f, 0.59f}, 0.05f, kPaper), 3.0f);
}

// The sky: a dome round the menu's spot, its rows close together low over the horizon, where
// its glow is (the shader gives each vertex the sky's colour along the eye's ray to it).
inline void Sky(std::vector<Vertex>* out) {
    static constexpr float kRows[] = {-90.0f, -35.0f, -12.0f, -5.0f, -1.5f, 0.0f, 1.5f, 3.5f, 6.0f, 9.0f, 13.0f, 18.0f, 26.0f, 38.0f, 58.0f, 90.0f};
    constexpr int kCount = sizeof(kRows) / sizeof(kRows[0]), kAround = 64;
    const Look k = Of(V3{0.0f, 0.0f, 0.0f}, 0.0f, kSkyDome);
    auto at = [&](int i, int j, V3* n) {
        const float e = kRows[i] * 0.0174532925f, a = 6.2831853f * static_cast<float>(j) / kAround;
        const V3 d{std::cos(e) * std::cos(a), std::sin(e), std::cos(e) * std::sin(a)};
        *n = Mul(d, -1.0f);
        return Mul(d, kSkyRadius);
    };
    for (int i = 0; i + 1 < kCount; ++i) {
        for (int j = 0; j < kAround; ++j) {
            V3 n00, n01, n10, n11;
            const V3 p00 = at(i, j, &n00), p01 = at(i, j + 1, &n01), p10 = at(i + 1, j, &n10), p11 = at(i + 1, j + 1, &n11);
            if (i > 0) TriN(out, p00, n00, p01, n01, p11, n11, k);
            if (i + 2 < kCount) TriN(out, p00, n00, p11, n11, p10, n10, k);
        }
    }
}

// An upright cylinder of soft light: `glow` at its foot, none at its top.
inline void HaloTube(std::vector<Vertex>* out, V3 centre, float r, float y0, float y1, int segments, V3 colour, float glow) {
    const Look foot = Of(colour, 0.0f, kSoft, glow), top = Of(colour, 0.0f, kSoft, 0.0f);
    for (int i = 0; i < segments; ++i) {
        const float b0 = 6.2831853f * static_cast<float>(i) / segments, b1 = 6.2831853f * static_cast<float>(i + 1) / segments;
        const V3 n0{std::cos(b0), 0.0f, std::sin(b0)}, n1{std::cos(b1), 0.0f, std::sin(b1)};
        const V3 a = Add(centre, V3{n0.x * r, y0, n0.z * r}), b = Add(centre, V3{n1.x * r, y0, n1.z * r});
        const V3 c = Add(centre, V3{n1.x * r, y1, n1.z * r}), d = Add(centre, V3{n0.x * r, y1, n0.z * r});
        out->push_back(Make(a, n0, foot)), out->push_back(Make(b, n1, foot)), out->push_back(Make(c, n1, top));
        out->push_back(Make(a, n0, foot)), out->push_back(Make(c, n1, top)), out->push_back(Make(d, n0, top));
    }
}

// --- The realm's atmosphere (2026-12-18, the owner: "add shaders to the lobby that give it more of a
// realm atmosphere"): all in the glowing draw, made once; what moves, moves in the shader. ---

// The ground mist: a flat sheet `over` m above the ground, in rings out from the dais to the
// haze, its glow faded in at the dais and out at its far edge; the shader cuts it into drifting
// wisps (kMist: two noises sliding at their own speeds).
inline void Mist(std::vector<Vertex>* out, float over, float glow, float seed) {
    static constexpr float kR[] = {2.7f, 3.6f, 5.0f, 7.5f, 11.0f, 16.0f, 23.0f, 32.0f};
    static constexpr float kFade[] = {0.0f, 0.55f, 1.0f, 1.0f, 0.9f, 0.6f, 0.3f, 0.0f};
    constexpr int kRings = sizeof(kR) / sizeof(kR[0]), kAround = 64;
    const V3 up{0.0f, 1.0f, 0.0f};
    auto put = [&](int i, int j) {
        const float a = 6.2831853f * static_cast<float>(j) / kAround;
        Look k = Of(V3{0.85f, 0.20f, 0.12f}, 0.0f, kMist, glow * kFade[i]);
        k.u = seed;
        out->push_back(Make(V3{std::cos(a) * kR[i], -kDrop + over, std::sin(a) * kR[i]}, up, k));
    };
    for (int i = 0; i + 1 < kRings; ++i) {
        for (int j = 0; j < kAround; ++j) {
            put(i, j), put(i + 1, j), put(i + 1, j + 1);
            put(i, j), put(i + 1, j + 1), put(i, j + 1);
        }
    }
}

// Spirit wisps: small soft lights hanging in the air round the dais, each drifting and bobbing
// on its own (kWisp, its phase in u), pale against the red.
inline void Wisps(std::vector<Vertex>* out) {
    constexpr int kCount = 14;
    for (int i = 0; i < kCount; ++i) {
        const float fi = static_cast<float>(i);
        const float a = 6.2831853f * (fi + 0.5f * Hash(fi, 41.0f)) / kCount;
        const float r = 3.2f + 9.0f * Hash(fi, 42.0f);
        const float x = std::cos(a) * r, z = std::sin(a) * r;
        if (!Free(x, z, 0.3f)) continue;
        const float y = GroundHeight(x, z) + 0.7f + 2.2f * Hash(fi, 43.0f);
        Look k = Of(V3{1.0f, 0.62f, 0.50f}, 0.0f, kWisp, 0.16f + 0.10f * Hash(fi, 44.0f));
        k.u = Hash(fi, 45.0f);
        Ball(out, V3{x, y, z}, 0.22f + 0.14f * Hash(fi, 46.0f), 6, 8, k);
    }
}

// The glowing pieces, added to the image (one draw):
//   - the pillar: three nested open cylinders of light (the core near white, then red, then a
//     dim veil), each one's bands out of step (extra.w), and a wide soft one, its halo;
//   - its glow on its plinth;
//   - the lanterns' halos;
//   - the eclipse behind the mask: rings far along the eyes' line to the mask (a thin bright
//     rim, a corona falling off outside it, dark inside), beyond the mask, inside the dome.
inline void Pillar(std::vector<Vertex>* out) {
    const V3 at{kPillarRight, 0.0f, -kPillarAhead};
    Look core{{1.0f, 0.62f, 0.44f}, 1.7f, 0.7f};
    Look mid{{1.0f, 0.13f, 0.05f}, 0.9f, 2.1f};
    Look veil{{0.7f, 0.06f, 0.025f}, 0.36f, 4.2f};
    Tube(out, at, 0.20f, -kDrop, kPillarHeight, 24, core);
    Tube(out, at, 0.62f, -kDrop, kPillarHeight, 28, mid);
    Tube(out, at, 1.55f, -kDrop, kPillarHeight, 28, veil);
    HaloTube(out, at, 5.5f, -kDrop, kPillarHeight + 10.0f, 32, V3{1.0f, 0.15f, 0.055f}, 0.075f);
    const Look warm{{1.0f, 0.2f, 0.07f}, 0.0f, 0.0f};
    Disc(out, Add(at, V3{0.0f, -kDrop + 0.334f + kPlinthRelief, 0.0f}), 2.2f, 32, warm, 0.9f, 0.25f);  // over the top's relief
    for (int i = 0; i < kLanterns; ++i) {
        float x, z;
        LanternAt(i, &x, &z);
        Ball(out, V3{x, GroundHeight(x, z) + kLanternFlame, z}, 0.58f, 10, 16, Of(V3{1.0f, 0.46f, 0.15f}, 0.0f, kSoft, 0.22f));
    }
    // The realm's atmosphere: two sheets of ground mist (shin and knee high), the wisps.
    Mist(out, 0.16f, 0.13f, 0.0f);
    Mist(out, 0.62f, 0.07f, 7.3f);
    Wisps(out);
    // The eclipse.
    {
        const V3 eyes{0.0f, kEyeHeight, 0.0f};
        const V3 dir = Unit(V3{0.0f, kMaskHigh - kEyeHeight, -kMaskAhead});
        const V3 e1{1.0f, 0.0f, 0.0f}, e2 = Cross(dir, e1);
        // Its light by how far outside its rim (in radii; inside below 0): the rim, a corona, a wide faint glow.
        auto light = [](float x) {
            const float outside = x > 0.0f ? x : 0.0f, inside = x < 0.0f ? std::exp(x * 60.0f) : 1.0f;
            return 1.2f * Bell(x, 0.0075f) + (0.17f * std::exp(-outside * 9.0f) + 0.04f * std::exp(-outside * 2.6f)) * inside;
        };
        static constexpr float kAt[] = {-0.10f, -0.05f, -0.025f, -0.012f, -0.006f, 0.0f, 0.006f, 0.012f, 0.025f, 0.045f,
                                        0.075f, 0.11f,  0.16f,   0.22f,   0.30f,   0.40f, 0.52f};
        constexpr int kCount = sizeof(kAt) / sizeof(kAt[0]), kAround = 128;
        float kStops[kCount][2];
        for (int i = 0; i < kCount; ++i) {
            kStops[i][0] = kAt[i];
            const float g = light(kAt[i]) - light(kAt[kCount - 1]);
            kStops[i][1] = (i == 0 || i + 1 == kCount || g < 0.0f) ? 0.0f : g;
        }
        const V3 n = Mul(dir, -1.0f);
        auto put = [&](int stop, int j) {
            const float a = kEclipseRadius * (1.0f + kStops[stop][0]), b = 6.2831853f * static_cast<float>(j) / kAround;
            const V3 d = Add(Mul(dir, std::cos(a)), Mul(Add(Mul(e1, std::cos(b)), Mul(e2, std::sin(b))), std::sin(a)));
            out->push_back(Make(Add(eyes, Mul(d, kSkyRadius - 15.0f)), n, Of(V3{1.0f, 0.13f, 0.05f}, 0.0f, kSkyDome, kStops[stop][1])));
        };
        for (int stop = 0; stop + 1 < kCount; ++stop) {
            for (int j = 0; j < kAround; ++j) {
                put(stop, j), put(stop + 1, j), put(stop + 1, j + 1);
                put(stop, j), put(stop + 1, j + 1), put(stop, j + 1);
            }
        }
        // Rays out of the eclipse (crepuscular, on the dome): thin, tapering, each pulsing on its
        // own (kRay, its phase in u); bright along its middle, nothing at its sides and its tip.
        constexpr int kRays = 18, kSteps = 6;
        auto onDome = [&](float a, float b) {
            const V3 d = Add(Mul(dir, std::cos(a)), Mul(Add(Mul(e1, std::cos(b)), Mul(e2, std::sin(b))), std::sin(a)));
            return Add(eyes, Mul(d, kSkyRadius - 16.0f));
        };
        for (int r = 0; r < kRays; ++r) {
            const float fr = static_cast<float>(r);
            const float b = 6.2831853f * (fr + 0.6f * (Hash(fr, 51.0f) - 0.5f)) / kRays;
            const float length = kEclipseRadius * (1.2f + 1.6f * Hash(fr, 52.0f));
            const float width = 0.010f + 0.018f * Hash(fr, 53.0f);  // radians either side
            Look k = Of(V3{1.0f, 0.24f, 0.09f}, 0.0f, kRay, 0.0f);
            k.u = Hash(fr, 54.0f);
            const float g0 = 0.05f + 0.05f * Hash(fr, 55.0f);
            for (int s2 = 0; s2 < kSteps; ++s2) {
                const float t0 = static_cast<float>(s2) / kSteps, t1 = static_cast<float>(s2 + 1) / kSteps;
                const float a0 = kEclipseRadius * 1.03f + length * t0, a1 = kEclipseRadius * 1.03f + length * t1;
                const float w0 = width * (1.0f - 0.7f * t0) / std::sin(a0), w1 = width * (1.0f - 0.7f * t1) / std::sin(a1);
                Look c0 = k, c1 = k, edge = k;
                c0.glow = g0 * (1.0f - t0) * (1.0f - t0);
                c1.glow = g0 * (1.0f - t1) * (1.0f - t1);
                edge.glow = 0.0f;
                const V3 m0 = onDome(a0, b), m1 = onDome(a1, b);
                const V3 l0 = onDome(a0, b - w0), l1 = onDome(a1, b - w1), r0 = onDome(a0, b + w0), r1 = onDome(a1, b + w1);
                out->push_back(Make(l0, n, edge)), out->push_back(Make(m0, n, c0)), out->push_back(Make(m1, n, c1));
                out->push_back(Make(l0, n, edge)), out->push_back(Make(m1, n, c1)), out->push_back(Make(l1, n, edge));
                out->push_back(Make(m0, n, c0)), out->push_back(Make(r0, n, edge)), out->push_back(Make(r1, n, edge));
                out->push_back(Make(m0, n, c0)), out->push_back(Make(r1, n, edge)), out->push_back(Make(m1, n, c1));
            }
        }
    }
}

// The ember: a small octahedron, glowing.
inline void Ember(std::vector<Vertex>* out) {
    const Look k{{1.0f, 0.42f, 0.14f}, 1.0f, 0.0f};
    const V3 px{1, 0, 0}, nx{-1, 0, 0}, py{0, 1.6f, 0}, ny{0, -1.6f, 0}, pz{0, 0, 1}, nz{0, 0, -1};
    Tri(out, py, px, pz, k), Tri(out, py, pz, nx, k), Tri(out, py, nx, nz, k), Tri(out, py, nz, px, k);
    Tri(out, ny, pz, px, k), Tri(out, ny, nx, pz, k), Tri(out, ny, nz, nx, k), Tri(out, ny, px, nz, k);
}

}  // namespace build

inline Mesh Build() {
    Mesh m;
    m.v.reserve(160000);
    auto part = [&](int p, auto&& make) {
        m.part[p].first = static_cast<uint32_t>(m.v.size());
        make(&m.v);
        m.part[p].count = static_cast<uint32_t>(m.v.size()) - m.part[p].first;
    };
    part(kGround, [](std::vector<Vertex>* o) { build::Ground(o); });
    part(kMask, [](std::vector<Vertex>* o) {
        build::Mask(o, build::V3{0.0f, kMaskHigh, -kMaskAhead}, kMaskScale, kMaskTilt);
    });
    part(kSky, [](std::vector<Vertex>* o) { build::Sky(o); });
    part(kFrame, [](std::vector<Vertex>* o) { build::Frame(o); });
    part(kFlake, [](std::vector<Vertex>* o) { build::Flake(o); });
    part(kPillar, [](std::vector<Vertex>* o) { build::Pillar(o); });
    part(kEmber, [](std::vector<Vertex>* o) { build::Ember(o); });
    return m;
}

// --- The camera: one eye's view and projection (D3D: depth 0 near .. 1 far) -----------------

inline constexpr float kNear = 0.05f;
inline constexpr float kFar = 300.0f;

// Rows of world -> clip for an eye at `position`, turned by `orientation` (x, y, z, w; it looks
// along its -Z), with its fov's tangents (tanLeft and tanDown below 0), as XrView gives them.
inline void ViewProjection(const float position[3], const float orientation[4], float tanLeft, float tanRight,
                           float tanUp, float tanDown, float out[16]) {
    float q[4] = {orientation[0], orientation[1], orientation[2], orientation[3]};
    const float n = std::sqrt(q[0] * q[0] + q[1] * q[1] + q[2] * q[2] + q[3] * q[3]);
    if (n > 1.0e-6f) {
        for (float& v : q) v /= n;
    } else {
        q[0] = q[1] = q[2] = 0.0f, q[3] = 1.0f;
    }
    static constexpr float kX[3] = {1, 0, 0}, kY[3] = {0, 1, 0}, kZ[3] = {0, 0, 1};
    float r[3], u[3], b[3];
    menurealm::Rotate(q, kX, r);
    menurealm::Rotate(q, kY, u);
    menurealm::Rotate(q, kZ, b);
    // View: the rows are the eye's axes; the translation -axis . position.
    const float view[3][4] = {
        {r[0], r[1], r[2], -(r[0] * position[0] + r[1] * position[1] + r[2] * position[2])},
        {u[0], u[1], u[2], -(u[0] * position[0] + u[1] * position[1] + u[2] * position[2])},
        {b[0], b[1], b[2], -(b[0] * position[0] + b[1] * position[1] + b[2] * position[2])},
    };
    const float w = tanRight - tanLeft, h = tanUp - tanDown;
    const float sx = std::fabs(w) > 1.0e-6f ? 2.0f / w : 1.0f, sy = std::fabs(h) > 1.0e-6f ? 2.0f / h : 1.0f;
    const float ox = std::fabs(w) > 1.0e-6f ? (tanRight + tanLeft) / w : 0.0f;
    const float oy = std::fabs(h) > 1.0e-6f ? (tanUp + tanDown) / h : 0.0f;
    const float a = -kFar / (kFar - kNear), c = -kFar * kNear / (kFar - kNear);
    // Projection rows on view space (x, y, z, 1).
    const float proj[4][4] = {{sx, 0.0f, ox, 0.0f}, {0.0f, sy, oy, 0.0f}, {0.0f, 0.0f, a, c}, {0.0f, 0.0f, -1.0f, 0.0f}};
    for (int i = 0; i < 4; ++i) {
        for (int j = 0; j < 4; ++j) {
            float s = 0.0f;
            for (int k = 0; k < 3; ++k) s += proj[i][k] * view[k][j];
            if (j == 3) s += proj[i][3];
            out[i * 4 + j] = s;
        }
    }
}

// clip = m * (p, 1).
inline void Transform(const float m[16], const float p[3], float clip[4]) {
    for (int i = 0; i < 4; ++i) clip[i] = m[i * 4] * p[0] + m[i * 4 + 1] * p[1] + m[i * 4 + 2] * p[2] + m[i * 4 + 3];
}

// --- The draw constants (shaders/menu_lobby.hlsl's cbuffer: 15 float4) -----------------------

inline constexpr unsigned kConstants = 60;
struct Constants {
    float viewProj[16];                            // c0..c3: world -> clip rows
    float eye[3], time;                            // c4
    float anchorX, anchorZ, forwardX, forwardZ;    // c5: the lobby's place and heading
    float floorY, drop, pillarX, pillarZ;          // c6: the draw's line light (the mask has its own)
    float panelCentre[3], panelHalfW;              // c7
    float panelRight[3], panelHalfH;               // c8
    float panelUp[3], frame;                       // c9: frame 1 for the panel's draw
    float flake, ember, spare0, additive;          // c10: the instanced kinds; 1 for glowing draws
    float hit0[3], hit0On;                         // c11: the lasers' hits (lights on the frame)
    float hit1[3], hit1On;                         // c12
    float glow, fog, spare1, spare2;               // c13: the pillar's strength; the haze (1 / m)
    float translucent, spare3, spare4, spare5;     // c14: paper lit through
};
static_assert(sizeof(Constants) == kConstants * sizeof(float));

// The lobby's point (x right of the heading, y up from the floor, -z ahead) in the world: the
// shader's Local2World.
inline void LocalToWorld(const Constants& c, const float l[3], float w[3]) {
    w[0] = c.anchorX - c.forwardZ * l[0] - c.forwardX * l[2];
    w[1] = c.floorY + l[1];
    w[2] = c.anchorZ + c.forwardX * l[0] - c.forwardZ * l[2];
}

// The eye's part of the constants, the same for every draw of that eye.
inline Constants EyeConstants(const float position[3], const float orientation[4], float tanLeft, float tanRight,
                              float tanUp, float tanDown, float floorY, const menurealm::Anchor& anchor, float time,
                              float glow) {
    Constants c{};
    ViewProjection(position, orientation, tanLeft, tanRight, tanUp, tanDown, c.viewProj);
    for (int i = 0; i < 3; ++i) c.eye[i] = position[i];
    c.time = time;
    c.anchorX = anchor.x;
    c.anchorZ = anchor.z;
    c.forwardX = anchor.forwardX;
    c.forwardZ = anchor.forwardZ;
    c.floorY = floorY;
    c.drop = kDrop;
    c.pillarX = anchor.x - anchor.forwardZ * kPillarRight + anchor.forwardX * kPillarAhead;
    c.pillarZ = anchor.z + anchor.forwardX * kPillarRight + anchor.forwardZ * kPillarAhead;
    c.panelUp[1] = 1.0f;
    c.panelRight[0] = 1.0f;
    c.glow = glow;
    c.fog = 1.0f / kHaze;
    return c;
}

// The lobby's draws for one eye, in order: the static scene (the ground, the mask and the sky:
// three parts that follow each other, one draw; the sky last in it, only where nothing else
// is), the panel's torii, the scraps, then the glowing ones, added. `i` 0..kSteps-1; a step with
// no instances is not drawn (the frame without the panel).
inline constexpr int kSteps = 5;
inline constexpr uint32_t kDrawsAnEye = kSteps;  // static, frame, flakes, glow, embers
struct Step {
    Range range;
    uint32_t instances = 0;
    bool additive = false;
    Constants constants{};
};
inline Step StepAt(int i, const Mesh& mesh, const Constants& eye, bool panel, uint32_t flakes, uint32_t embers) {
    Step s;
    s.constants = eye;
    Constants& k = s.constants;
    switch (i) {
        case 0:
            s.range.first = mesh.part[kGround].first;
            s.range.count = mesh.part[kGround].count + mesh.part[kMask].count + mesh.part[kSky].count;
            s.instances = 1;
            break;
        case 1:
            s.range = mesh.part[kFrame], s.instances = panel ? 1 : 0;
            k.frame = 1.0f;
            break;
        case 2:
            s.range = mesh.part[kFlake], s.instances = flakes;
            k.flake = 1.0f;
            k.translucent = 1.0f;
            break;
        case 3:
            s.range = mesh.part[kPillar], s.instances = 1, s.additive = true;
            k.additive = 1.0f;
            break;
        default:
            s.range = mesh.part[kEmber], s.instances = embers, s.additive = true;
            k.additive = 1.0f;
            k.ember = 1.0f;
            break;
    }
    return s;
}

// Lantern `i`'s place in the world, as the shader finds it from the constants (the selftest
// holds it to LanternAt).
inline void LanternWorld(const Constants& c, int i, float* x, float* z) {
    float ux = c.pillarX - c.anchorX, uz = c.pillarZ - c.anchorZ;
    const float length = std::sqrt(ux * ux + uz * uz);
    ux /= length, uz /= length;
    const float sx = -uz, sz = ux;
    const float along = 2.0f * (ux * c.forwardX + uz * c.forwardZ);
    const float gx = along * c.forwardX - ux, gz = along * c.forwardZ - uz;
    const float hx = -gz, hz = gx;
    const bool gate = i >= 4;
    const float s = gate ? kGateLantern : (i >= 2 ? kLanternFar : kLanternNear);
    const float aside = (gate ? kGateLanternAside : kLanternAside) * ((i & 1) ? -1.0f : 1.0f);
    *x = c.anchorX + (gate ? gx : ux) * s + (gate ? hx : sx) * aside;
    *z = c.anchorZ + (gate ? gz : uz) * s + (gate ? hz : sz) * aside;
}

// The panel's quad (its pose and size, as the quad layer gets them) into the frame's constants.
inline void SetPanel(Constants* c, const float position[3], const float orientation[4], const float size[2]) {
    static constexpr float kX[3] = {1, 0, 0}, kY[3] = {0, 1, 0};
    for (int i = 0; i < 3; ++i) c->panelCentre[i] = position[i];
    menurealm::Rotate(orientation, kX, c->panelRight);
    menurealm::Rotate(orientation, kY, c->panelUp);
    c->panelHalfW = 0.5f * size[0];
    c->panelHalfH = 0.5f * size[1];
}

// Where a laser's quad (game/VrMainMenuGame.cpp Lasers: its middle, its turn whose +Y runs
// along the ray, its length in size[1]) ends, when that end is on the panel (within 2 cm of
// its plane and inside its rectangle plus 5 cm): the hit, else false.
inline bool LaserHit(const float panelPos[3], const float panelQ[4], const float panelSize[2], const float laserPos[3],
                     const float laserQ[4], const float laserSize[2], float hit[3]) {
    static constexpr float kX[3] = {1, 0, 0}, kY[3] = {0, 1, 0}, kZ[3] = {0, 0, 1};
    float along[3];
    menurealm::Rotate(laserQ, kY, along);
    for (int i = 0; i < 3; ++i) hit[i] = laserPos[i] + along[i] * 0.5f * laserSize[1];
    float r[3], u[3], n[3];
    menurealm::Rotate(panelQ, kX, r);
    menurealm::Rotate(panelQ, kY, u);
    menurealm::Rotate(panelQ, kZ, n);
    float d[3];
    for (int i = 0; i < 3; ++i) d[i] = hit[i] - panelPos[i];
    const float x = d[0] * r[0] + d[1] * r[1] + d[2] * r[2];
    const float y = d[0] * u[0] + d[1] * u[1] + d[2] * u[2];
    const float z = d[0] * n[0] + d[1] * n[1] + d[2] * n[2];
    return std::isfinite(x) && std::isfinite(y) && std::isfinite(z) && std::fabs(z) < 0.02f &&
           std::fabs(x) < 0.5f * panelSize[0] + 0.05f && std::fabs(y) < 0.5f * panelSize[1] + 0.05f;
}

// The log's line for the mesh.
inline std::string Describe(const Mesh& m, uint32_t flakes, uint32_t embers, int msaa, uint32_t width, uint32_t height) {
    char line[400];
    std::snprintf(line, sizeof(line),
                  "%u triangles an eye in %u draws, lit a vertex (static: ground %u, mask %u, sky %u; frame %u; flakes "
                  "%u x %u; glow %u; embers %u x %u), %zu vertices (%zu KB), MSAA %dx at %ux%u",
                  m.TrianglesAnEye(flakes, embers), kDrawsAnEye, m.Triangles(kGround), m.Triangles(kMask),
                  m.Triangles(kSky), m.Triangles(kFrame), flakes, m.Triangles(kFlake), m.Triangles(kPillar), embers,
                  m.Triangles(kEmber),
                  m.v.size(), m.v.size() * sizeof(Vertex) / 1024, msaa, width, height);
    return line;
}

}  // namespace tsv::menulobby
