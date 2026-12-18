#pragma once

// The VR main menu's lobby in 3D (the owner, 2026-12-18: "Increase the fidelty of the vr main menu
// lobby, make 2d Assests 3d"): the realm of render/MenuRealm.h with real geometry in it, drawn by
// shaders/menu_lobby.hlsl into the realm's own projection layer (xr/MenuRealmLayer.cpp) with a
// depth buffer and MSAA, so every piece sits at its depth in both eyes:
//   - the ground: a stone dais under the player (its top at the real floor, the ground 18 cm
//     below it) with an ink ensō on it, rocks, a circle of standing stones round the pillar's
//     plinth, glossy ink pools that mirror the pillar, and paper sheets lying about;
//   - the mask: an original onryō face in relief high in the sky behind the pillar (ivory,
//     scowling brow, empty glowing eyes, tears of red ink, a glowing crack, two horns);
//   - the panel's torii: lacquered posts from the floor, a black frame round the menu panel
//     (which stays a quad layer with its text), the tie beam and the upturned lintel; the
//     lasers' hits light it where they land;
//   - the flakes: curled paper and ink scraps tumbling up round the player (instanced, lit, the
//     paper glowing through when the pillar is behind it), instead of the shader's flat rings;
//   - the pillar: three nested cylinders of light with bands rising, and its glow on the ground;
//   - the embers: small glowing shards rising round the pillar and drifting round the player.
// One light: the pillar's red (a line light, its reflection in the ink and the lacquer), a cold
// rim from above the pillar's side, and the hemisphere's faint red. Every vertex is made here
// from a few numbers and hashes (no game files, no Blender needed; tools could swap a part for
// an export later): the gadget meshes' way (render/GadgetMeshData.h).
//
// Switch: main_menu.txt (game/VrMainMenu.h) words: `lobby 3d|flat` (3d with no line: the flat
// realm of before with `flat`), `lobby_density <0..3>` (the flakes and embers, 1 by default,
// 0 none), `lobby_msaa 1|2|4|8` (4 by default).
//
// The pure part (no D3D, no OpenXR): tested by vr_main_menu_selftest.

#include <cmath>
#include <cstdint>
#include <cstdio>
#include <string>
#include <vector>

#include "render/MenuRealm.h"

namespace tsv::menulobby {

inline constexpr float kDrop = menurealm::kLobbyDrop;  // m: the ground under the dais' top
inline constexpr float kPillarAhead = menurealm::kPillarAhead;
inline constexpr float kPillarHeight = 60.0f;

// --- The switch words ------------------------------------------------------------------------

struct Settings {
    bool on = true;        // `lobby 3d` (the default) or `lobby flat`
    float density = 1.0f; // `lobby_density`, 0..3
    int msaa = 4;          // `lobby_msaa`, 1, 2, 4 or 8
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

// --- The budget ------------------------------------------------------------------------------

inline constexpr uint32_t kMostFlakes = 660;
inline constexpr uint32_t kMostEmbers = 420;
inline constexpr uint32_t kFlakesAtOne = 220;
inline constexpr uint32_t kEmbersAtOne = 140;
// The most triangles one eye draws (everything at density 3); the selftest holds the mesh to it.
inline constexpr uint32_t kTriangleBudget = 32000;
inline constexpr uint32_t kDrawsAnEye = 6;  // ground, mask, frame, flakes, pillar, embers

inline uint32_t Flakes(float density) {
    const float n = std::round(static_cast<float>(kFlakesAtOne) * (density > 0.0f ? density : 0.0f));
    return n > static_cast<float>(kMostFlakes) ? kMostFlakes : static_cast<uint32_t>(n);
}
inline uint32_t Embers(float density) {
    const float n = std::round(static_cast<float>(kEmbersAtOne) * (density > 0.0f ? density : 0.0f));
    return n > static_cast<float>(kMostEmbers) ? kMostEmbers : static_cast<uint32_t>(n);
}

// --- The mesh --------------------------------------------------------------------------------

// One vertex (52 bytes; the shader's VSIn). Ground, mask, flake, pillar and ember parts are in
// the lobby's own space: x right of the menu's heading, y up from the real floor (the dais'
// top), -z ahead (the pillar at z -25). The frame's are the panel's: `extra` x, y say where on
// the panel (-1..1 of its half width and height; y below -5: at the real floor) and `p` is the
// offset from there in m (x right, y up, z toward the player).
struct Vertex {
    float p[3];
    float n[3];
    float c[3];      // the colour (lit parts: what the surface reflects; glowing parts: the light)
    float extra[4];  // x, y: the frame's place on the panel; z: glow; w: gloss (glowing: the bands' phase)
};
static_assert(sizeof(Vertex) == 13 * sizeof(float));

enum Part : int { kGround = 0, kMask, kFrame, kFlake, kPillar, kEmber, kParts };
inline const char* PartName(int part) {
    static const char* const kNames[kParts] = {"ground", "mask", "frame", "flake", "pillar", "ember"};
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
        return Triangles(kGround) + Triangles(kMask) + Triangles(kFrame) + Triangles(kPillar) +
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
};

inline Vertex Make(V3 p, V3 n, const Look& k) {
    Vertex v{};
    v.p[0] = p.x, v.p[1] = p.y, v.p[2] = p.z;
    v.n[0] = n.x, v.n[1] = n.y, v.n[2] = n.z;
    v.c[0] = k.colour.x, v.c[1] = k.colour.y, v.c[2] = k.colour.z;
    v.extra[0] = k.ax, v.extra[1] = k.ay, v.extra[2] = k.glow, v.extra[3] = k.gloss;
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

// A rock: a jittered ellipsoid, flat-shaded (chiselled), its base cut at the ground (y `base`).
inline void Rock(std::vector<Vertex>* out, V3 at, V3 size, float seed, float base, const Look& k) {
    constexpr int kLat = 4, kLon = 7;
    V3 ring[kLat + 1][kLon];
    for (int i = 0; i <= kLat; ++i) {
        const float a = 3.14159265f * static_cast<float>(i) / kLat;  // 0 top .. pi bottom
        for (int j = 0; j < kLon; ++j) {
            const float b = 6.2831853f * (static_cast<float>(j) + 0.37f * Hash(seed, static_cast<float>(i))) / kLon;
            const float jitter = 0.78f + 0.44f * Hash(seed + static_cast<float>(i) * 3.1f, static_cast<float>(j) * 1.7f);
            V3 p{std::sin(a) * std::cos(b) * size.x * jitter, std::cos(a) * size.y * jitter,
                 std::sin(a) * std::sin(b) * size.z * jitter};
            p = Add(p, at);
            if (p.y < base) p.y = base;
            ring[i][j] = p;
        }
    }
    for (int i = 0; i < kLat; ++i) {
        for (int j = 0; j < kLon; ++j) {
            const int j1 = (j + 1) % kLon;
            if (i == 0) {
                Tri(out, ring[0][j], ring[1][j1], ring[1][j], k);  // the top's points meet
            } else if (i == kLat - 1) {
                Tri(out, ring[i][j], ring[i][j1], ring[i + 1][j], k);
            } else {
                Quad(out, ring[i][j], ring[i][j1], ring[i + 1][j1], ring[i + 1][j], k);
            }
        }
    }
}

// The scrap: a curled sheet 1 x 1 (x across, y along), curling toward +z, its torn edge
// jittered; 16 triangles, smooth normals. `flat`: lying on the ground (y up), scaled by `size`.
inline void Sheet(std::vector<Vertex>* out, V3 at, float size, float turn, bool flat, float seed, const Look& k) {
    constexpr int kX = 4, kY = 2;
    V3 p[kY + 1][kX + 1], n[kY + 1][kX + 1];
    const float c = std::cos(turn), s = std::sin(turn);
    for (int iy = 0; iy <= kY; ++iy) {
        for (int ix = 0; ix <= kX; ++ix) {
            const float x = static_cast<float>(ix) / kX - 0.5f;
            const float y = static_cast<float>(iy) / kY - 0.5f;
            const float torn = (ix == 0 || ix == kX || iy == 0 || iy == kY)
                                   ? 0.10f * (Hash(seed + static_cast<float>(ix), static_cast<float>(iy)) - 0.5f)
                                   : 0.0f;
            const float curl = 0.9f;  // z = curl * x^2: a sheet curling up at its sides
            V3 q{x + torn, y - torn * 0.5f, curl * x * x};
            V3 nn = Unit(V3{-2.0f * curl * x, 0.0f, 1.0f});
            if (flat) {
                // On the ground: x stays across, y goes along -z, the curl up.
                q = V3{q.x, q.z * 0.6f, -q.y};
                nn = Unit(V3{nn.x, nn.z, -nn.y});
            }
            if (flat) {
                const V3 r{q.x * c - q.z * s, q.y, q.x * s + q.z * c};
                const V3 rn{nn.x * c - nn.z * s, nn.y, nn.x * s + nn.z * c};
                q = r;
                nn = rn;
            }
            p[iy][ix] = Add(Mul(q, size), at);
            n[iy][ix] = nn;
        }
    }
    for (int iy = 0; iy < kY; ++iy) {
        for (int ix = 0; ix < kX; ++ix) {
            TriN(out, p[iy][ix], n[iy][ix], p[iy][ix + 1], n[iy][ix + 1], p[iy + 1][ix + 1], n[iy + 1][ix + 1], k);
            TriN(out, p[iy][ix], n[iy][ix], p[iy + 1][ix + 1], n[iy + 1][ix + 1], p[iy + 1][ix], n[iy + 1][ix], k);
        }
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
        // `seed`: an ink pool's soft, uneven outline (three waves round it).
        auto blob = [&](float b) {
            if (seed < 0.0f) return 1.0f;
            const float p1 = 6.2831853f * Hash(seed, 1.0f), p2 = 6.2831853f * Hash(seed, 2.0f);
            const float p3 = 6.2831853f * Hash(seed, 3.0f);
            return 1.0f + 0.22f * std::sin(2.0f * b + p1) + 0.12f * std::sin(3.0f * b + p2) + 0.06f * std::sin(5.0f * b + p3);
        };
        const float j0 = blob(b0), j1 = blob(b1);
        out->push_back(Make(centre, up, mid));
        out->push_back(Make(Add(centre, V3{std::cos(b1) * r * j1, 0.0f, std::sin(b1) * r * j1}), up, rim));
        out->push_back(Make(Add(centre, V3{std::cos(b0) * r * j0, 0.0f, std::sin(b0) * r * j0}), up, rim));
    }
}

// --- The parts ---

inline float EnsoWidth(float t) {
    // A brush ring: thick where it starts, thin and dry where it ends.
    return 0.35f + 0.9f * std::sin(3.14159265f * std::sqrt(t)) * (1.0f - 0.45f * t);
}

inline void Ground(std::vector<Vertex>* out) {
    const float g = -kDrop;  // the ground
    // The dais: its top at the real floor (y 0), a chamfer, its side down to the ground.
    const Look stone{{0.105f, 0.085f, 0.078f}, 0.0f, 0.15f};
    const Look stoneSide{{0.075f, 0.06f, 0.055f}, 0.0f, 0.08f};
    constexpr int kSeg = 32;
    constexpr float kR = 2.0f;
    for (int i = 0; i < kSeg; ++i) {
        const float b0 = 6.2831853f * static_cast<float>(i) / kSeg, b1 = 6.2831853f * static_cast<float>(i + 1) / kSeg;
        const V3 d0{std::cos(b0), 0.0f, std::sin(b0)}, d1{std::cos(b1), 0.0f, std::sin(b1)};
        const V3 top0 = Mul(d0, kR - 0.05f), top1 = Mul(d1, kR - 0.05f);
        const V3 up{0.0f, 1.0f, 0.0f};
        TriN(out, V3{0.0f, 0.0f, 0.0f}, up, top1, up, top0, up, stone);
        const V3 e0 = Add(Mul(d0, kR), V3{0.0f, -0.04f, 0.0f}), e1 = Add(Mul(d1, kR), V3{0.0f, -0.04f, 0.0f});
        Quad(out, top0, top1, e1, e0, stone);
        const V3 f0 = Add(Mul(d0, kR + 0.02f), V3{0.0f, g, 0.0f}), f1 = Add(Mul(d1, kR + 0.02f), V3{0.0f, g, 0.0f});
        Quad(out, e0, e1, f1, f0, stoneSide);
    }
    // The ensō on the dais (black, glossy: the pillar shows in it).
    Ring(out, V3{0.0f, 0.003f, 0.0f}, 1.22f, 1.42f, 1.9f, 1.9f + 6.0f, 48, Look{{0.012f, 0.006f, 0.006f}, 0.0f, 0.9f},
         EnsoWidth);
    // Rocks scattered on the ground, not in the way of the pillar.
    const Look rock{{0.09f, 0.07f, 0.065f}, 0.0f, 0.1f};
    int placed = 0;
    for (int i = 0; placed < 36 && i < 200; ++i) {
        const float a = 6.2831853f * Hash(static_cast<float>(i), 1.0f);
        const float r = 3.2f + 26.0f * Hash(static_cast<float>(i), 2.0f) * Hash(static_cast<float>(i), 5.0f) + 1.0f;
        const V3 at{std::cos(a) * r, g, std::sin(a) * r};
        // Ahead (the pillar's way, -z): leave a lane 3 m wide clear.
        if (at.z < 0.0f && std::fabs(at.x) < 1.5f + 0.06f * -at.z) continue;
        const float s = 0.18f + 0.6f * Hash(static_cast<float>(i), 3.0f) * (0.4f + r / 30.0f);
        Rock(out, at, V3{s * 1.3f, s * 0.7f, s}, static_cast<float>(i) + 0.5f, g - 0.02f, rock);
        ++placed;
    }
    // The pillar's plinth and its circle of standing stones.
    const V3 pillar{0.0f, g, -kPillarAhead};
    const Look plinth{{0.11f, 0.09f, 0.085f}, 0.0f, 0.2f};
    Tube(out, pillar, 2.3f, 0.0f, 0.28f, 24, plinth);
    Disc(out, Add(pillar, V3{0.0f, 0.28f, 0.0f}), 2.3f, 24, plinth, 0.0f, 0.0f);
    for (int i = 0; i < 9; ++i) {
        const float a = 6.2831853f * (static_cast<float>(i) + 0.3f * Hash(static_cast<float>(i), 9.0f)) / 9.0f;
        if (std::fabs(std::remainder(a - 1.5707963f, 6.2831853f)) < 0.3f) continue;  // the side facing the player
        const float h = 1.6f + 1.4f * Hash(static_cast<float>(i), 11.0f);
        Rock(out, Add(pillar, V3{std::cos(a) * 4.6f, h * 0.45f, std::sin(a) * 4.6f}), V3{0.42f, h * 0.62f, 0.32f},
             40.0f + static_cast<float>(i), g - 0.02f, rock);
    }
    // Ink pools: black mirrors on the ground.
    const Look ink{{0.008f, 0.004f, 0.004f}, 0.0f, 1.0f};
    for (int i = 0; i < 12; ++i) {
        const float a = 6.2831853f * Hash(static_cast<float>(i), 21.0f);
        const float r = 3.0f + 17.0f * Hash(static_cast<float>(i), 22.0f);
        Disc(out, V3{std::cos(a) * r, g + 0.004f, std::sin(a) * r}, 0.6f + 1.6f * Hash(static_cast<float>(i), 23.0f), 24,
             ink, 0.0f, 0.0f, 30.0f + static_cast<float>(i));
    }
    // Paper sheets lying about.
    for (int i = 0; i < 48; ++i) {
        const float a = 6.2831853f * Hash(static_cast<float>(i), 31.0f);
        const float r = 2.3f + 12.0f * Hash(static_cast<float>(i), 32.0f);
        const bool red = Hash(static_cast<float>(i), 34.0f) > 0.8f;
        const Look paper{red ? V3{0.62f, 0.10f, 0.07f} : V3{0.78f, 0.70f, 0.58f}, 0.0f, 0.05f};
        Sheet(out, V3{std::cos(a) * r, g + 0.012f, std::sin(a) * r}, 0.16f + 0.14f * Hash(static_cast<float>(i), 33.0f),
              6.2831853f * Hash(static_cast<float>(i), 35.0f), true, 50.0f + static_cast<float>(i), paper);
    }
}

// The mask's outline at angle `a` (u right, v up; the face 1.56 wide, the chin pointed).
inline void MaskEdge(float a, float* u, float* v) {
    const float c = std::cos(a), s = std::sin(a);
    const float jaw = s < 0.0f ? 1.0f + 0.32f * s : 1.0f;    // narrower toward the chin
    const float chin = s < 0.0f ? 1.14f : 1.0f;             // the chin longer
    const float cheek = 1.0f + 0.07f * std::exp(-((s + 0.1f) * (s + 0.1f)) / 0.02f);  // the cheekbones flare
    *u = 0.78f * c * jaw * cheek;
    *v = 1.05f * s * chin + 0.05f;
}

// The relief (toward the viewer) at (u, v) inside the outline, `rho` 0 at the middle .. 1 at
// the edge; `glow` how much it glows (eyes, mouth, crack), `colour` its paint.
inline float MaskHeight(float u, float v, float rho, float* glow, V3* colour) {
    const float au = std::fabs(u);
    float h = 0.30f * std::sqrt(std::fmax(1.0f - rho * rho, 0.0f));
    // The brow: a scowl, its inner ends low.
    const float browV = 0.24f + 0.22f * au;
    h += 0.10f * std::exp(-std::pow((v - browV) / 0.075f, 2.0f)) * (au < 0.66f ? 1.0f : 0.0f);
    // The eyes: slanted, deep, empty.
    const float eu = au - 0.30f, ev = v - 0.08f - 0.35f * (au - 0.30f);
    const float eye = std::exp(-std::pow(eu / 0.13f, 2.0f) - std::pow(ev / 0.055f, 2.0f));
    h -= 0.20f * eye;
    // The nose and its nostrils.
    h += 0.12f * std::exp(-std::pow(u / 0.075f, 2.0f)) * (v < 0.15f && v > -0.42f ? 1.0f : 0.0f) *
         std::fmin(1.0f, (0.15f - v) / 0.15f);
    h += 0.05f * std::exp(-std::pow((au - 0.10f) / 0.06f, 2.0f) - std::pow((v + 0.36f) / 0.05f, 2.0f));
    // The cheekbones.
    h += 0.07f * std::exp(-std::pow((au - 0.43f) / 0.14f, 2.0f) - std::pow((v + 0.08f) / 0.11f, 2.0f));
    // The mouth: a slot turned down at its corners, teeth in it.
    const float mv = v + 0.62f + 0.15f * u * u;
    const float mouth = std::exp(-std::pow(u / 0.30f, 4.0f) - std::pow(mv / 0.045f, 2.0f));
    h -= 0.16f * mouth;
    h += 0.04f * std::fmax(0.0f, std::sin(u * 38.0f)) * std::exp(-std::pow(u / 0.26f, 4.0f) - std::pow(mv / 0.03f, 2.0f));
    // Furrows on the forehead.
    h += 0.012f * std::sin(v * 55.0f) * (v > 0.45f && v < 0.85f ? 1.0f : 0.0f) * std::exp(-std::pow(u / 0.4f, 2.0f));
    // The crack: down the left of the face, through the eye.
    static constexpr float kCrack[][2] = {{-0.16f, 1.10f}, {-0.25f, 0.64f}, {-0.19f, 0.40f}, {-0.33f, 0.12f},
                                          {-0.27f, -0.18f}, {-0.40f, -0.45f}, {-0.36f, -0.80f}};
    float nearest = 1.0e9f;
    for (size_t i = 0; i + 1 < sizeof(kCrack) / sizeof(kCrack[0]); ++i) {
        const float ax = kCrack[i][0], ay = kCrack[i][1], bx = kCrack[i + 1][0], by = kCrack[i + 1][1];
        const float dx = bx - ax, dy = by - ay;
        float t = ((u - ax) * dx + (v - ay) * dy) / (dx * dx + dy * dy);
        t = t < 0.0f ? 0.0f : t > 1.0f ? 1.0f : t;
        const float px = ax + dx * t - u, py = ay + dy * t - v;
        nearest = std::fmin(nearest, std::sqrt(px * px + py * py));
    }
    const float crack = std::exp(-std::pow(nearest / 0.022f, 2.0f));
    h -= 0.035f * crack;
    // The paint: ivory, the sockets and the mouth dark, tears of red ink under the eyes.
    V3 c{0.62f, 0.57f, 0.48f};
    const float tear = std::exp(-std::pow((au - 0.30f) / 0.035f, 2.0f)) * (v < 0.02f && v > -0.55f ? 1.0f : 0.0f) *
                       (1.0f - std::fmin(1.0f, (0.02f - v) / 0.6f));
    const float lips = std::exp(-std::pow(u / 0.34f, 4.0f) - std::pow(mv / 0.08f, 2.0f));
    const float dark = std::fmin(1.0f, eye * 1.6f + mouth * 1.4f);
    const float red = std::fmin(1.0f, tear * 1.2f + lips * 0.8f);
    c = Add(Mul(c, (1.0f - dark) * (1.0f - red)), Add(Mul(V3{0.02f, 0.005f, 0.005f}, dark), Mul(V3{0.45f, 0.03f, 0.02f}, red * (1.0f - dark))));
    *colour = c;
    *glow = std::fmin(1.0f, 1.3f * std::fmax(0.0f, eye - 0.35f) + 0.6f * std::fmax(0.0f, mouth - 0.4f) + 0.9f * crack);
    return h;
}

// The mask: a polar grid over its outline (so its edge is smooth), a skirt for its thickness,
// and two horns; facing +z, tilted to look down, `scale` m to one unit, its middle at `at`.
inline void Mask(std::vector<Vertex>* out, V3 at, float scale, float tilt) {
    constexpr int kAround = 96, kRings = 30;
    const float ct = std::cos(tilt), st = std::sin(tilt);
    auto place = [&](V3 q) {  // the mask's unit space to the lobby's: tilted about x, scaled, moved
        const V3 r{q.x, q.y * ct - q.z * st, q.y * st + q.z * ct};
        return Add(Mul(r, scale), at);
    };
    auto turn = [&](V3 n) { return Unit(V3{n.x, n.y * ct - n.z * st, n.y * st + n.z * ct}); };
    auto sample = [&](float a, float rho, V3* p, V3* n, Look* k) {
        float eu, ev;
        MaskEdge(a, &eu, &ev);
        const float u = eu * rho, v = (ev - 0.05f) * rho + 0.05f;
        float glow = 0.0f;
        V3 colour;
        const float h = MaskHeight(u, v, rho, &glow, &colour);
        // The normal from the relief's slope (a small step each way).
        const float e = 0.004f;
        float g2 = 0.0f;
        V3 c2;
        auto at2 = [&](float du, float dv) {
            // rho for the moved point: its ellipse distance, near enough for the slope
            const float uu = u + du, vv = v + dv;
            float ex, ey;
            MaskEdge(std::atan2(vv - 0.05f, uu), &ex, &ey);
            const float len = std::sqrt(ex * ex + (ey - 0.05f) * (ey - 0.05f));
            const float r2 = len > 1.0e-6f ? std::sqrt(uu * uu + (vv - 0.05f) * (vv - 0.05f)) / len : 0.0f;
            return MaskHeight(uu, vv, std::fmin(r2, 1.0f), &g2, &c2);
        };
        const float dx = (at2(e, 0.0f) - at2(-e, 0.0f)) / (2.0f * e);
        const float dy = (at2(0.0f, e) - at2(0.0f, -e)) / (2.0f * e);
        *p = place(V3{u, v, h});
        *n = turn(Unit(V3{-dx, -dy, 1.0f}));
        *k = Look{colour, glow, 0.35f};
    };
    for (int j = 0; j < kAround; ++j) {
        const float a0 = 6.2831853f * static_cast<float>(j) / kAround;
        const float a1 = 6.2831853f * static_cast<float>(j + 1) / kAround;
        for (int i = 0; i < kRings; ++i) {
            // Rings closer together toward the edge, where the shape changes most.
            const float r0 = std::sqrt(static_cast<float>(i) / kRings), r1 = std::sqrt(static_cast<float>(i + 1) / kRings);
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
        const Look edge{{0.30f, 0.26f, 0.21f}, 0.0f, 0.2f};
        Quad(out, place(V3{u0, v0, 0.0f}), place(V3{u1, v1, 0.0f}), place(V3{u1 * 0.96f, v1 * 0.96f, -0.12f}),
             place(V3{u0 * 0.96f, v0 * 0.96f, -0.12f}), edge);
    }
    // The horns: curved, tapering cones from the forehead.
    const Look horn{{0.16f, 0.05f, 0.04f}, 0.0f, 0.6f};
    for (int side = -1; side <= 1; side += 2) {
        constexpr int kAlong = 10, kRound = 8;
        auto spine = [&](float t, float* r) {
            *r = 0.11f * (1.0f - t) + 0.004f;
            const float s = static_cast<float>(side);
            return V3{s * (0.40f + 0.30f * t + 0.25f * t * t), 0.78f + 0.62f * t - 0.05f * t * t * t, 0.12f - 0.25f * t};
        };
        for (int i = 0; i < kAlong; ++i) {
            float ra, rb;
            const V3 ca = spine(static_cast<float>(i) / kAlong, &ra), cb = spine(static_cast<float>(i + 1) / kAlong, &rb);
            const V3 axis = Unit(Sub(cb, ca));
            const V3 side1 = Unit(Cross(axis, V3{0.0f, 0.0f, 1.0f}));
            const V3 side2 = Cross(side1, axis);
            for (int j = 0; j < kRound; ++j) {
                const float b0 = 6.2831853f * static_cast<float>(j) / kRound, b1 = 6.2831853f * static_cast<float>(j + 1) / kRound;
                const V3 d0 = Add(Mul(side1, std::cos(b0)), Mul(side2, std::sin(b0)));
                const V3 d1 = Add(Mul(side1, std::cos(b1)), Mul(side2, std::sin(b1)));
                const V3 a = place(Add(ca, Mul(d0, ra))), b = place(Add(ca, Mul(d1, ra)));
                const V3 c = place(Add(cb, Mul(d1, rb))), d = place(Add(cb, Mul(d0, rb)));
                TriN(out, a, turn(d0), b, turn(d1), c, turn(d1), horn);
                TriN(out, a, turn(d0), c, turn(d1), d, turn(d0), horn);
            }
        }
    }
}

// A box in the panel's space: x from (ax0, x0) to (ax1, x1), y from (ay0, y0) to (ay1, y1)
// (an anchor -1..1 of the panel's half size, and m from there), z from z0 to z1 (m, +z toward
// the player). An anchor y of kFloor puts that side at the real floor.
inline constexpr float kFloor = -9.0f;
inline void FrameBox(std::vector<Vertex>* out, float ax0, float x0, float ax1, float x1, float ay0, float y0, float ay1,
                     float y1, float z0, float z1, Look k, float lift0 = 0.0f, float lift1 = 0.0f) {
    // Eight corners; each keeps its own anchors (in extra) and offsets (in p). `lift0/1` raise the
    // x0 and x1 ends, top and bottom (the lintel's upturn).
    struct C {
        float ax, ay, x, y, z;
    };
    auto corner = [&](int ix, int iy, int iz) {
        return C{ix ? ax1 : ax0, iy ? ay1 : ay0, ix ? x1 : x0, (iy ? y1 : y0) + (ix ? lift1 : lift0), iz ? z1 : z0};
    };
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

// The torii round the panel: two red posts from the floor, the black frame round the panel's
// edge (just outside it: the panel's quad covers its own rectangle), the red tie beam over it,
// and the black lintel with its upturned ends.
inline void Frame(std::vector<Vertex>* out) {
    const Look black{{0.025f, 0.018f, 0.016f}, 0.0f, 0.85f};
    const Look red{{0.42f, 0.035f, 0.02f}, 0.0f, 0.75f};
    const Look gold{{0.55f, 0.36f, 0.12f}, 0.0f, 0.9f};
    const float m = 0.018f, w = 0.045f;  // the frame: its gap from the panel and its width
    const float zb = -0.035f, zf = 0.008f;
    // The frame's four bars.
    FrameBox(out, -1, -m - w, 1, m + w, 1, m, 1, m + w, zb, zf, black);      // top
    FrameBox(out, -1, -m - w, 1, m + w, -1, -m - w, -1, -m, zb, zf, black);  // bottom
    FrameBox(out, -1, -m - w, -1, -m, -1, -m, 1, m, zb, zf, black);          // left
    FrameBox(out, 1, m, 1, m + w, -1, -m, 1, m, zb, zf, black);              // right
    // A thin gold bead on the frame's face.
    FrameBox(out, -1, -m - w * 0.55f, 1, m + w * 0.55f, 1, m + w * 0.4f, 1, m + w * 0.55f, zf, zf + 0.004f, gold);
    FrameBox(out, -1, -m - w * 0.55f, 1, m + w * 0.55f, -1, -m - w * 0.55f, -1, -m - w * 0.4f, zf, zf + 0.004f, gold);
    // The posts: from the floor to above the panel, beside the frame.
    const float px = m + w + 0.05f, pw = 0.075f;
    const float top = m + w + 0.18f;  // the lintel's underside over the panel's top (low: the mask is above it)
    FrameBox(out, -1, -px - pw, -1, -px, kFloor, 0.0f, 1, top, -0.07f, 0.005f, red);
    FrameBox(out, 1, px, 1, px + pw, kFloor, 0.0f, 1, top, -0.07f, 0.005f, red);
    // The posts' black feet.
    FrameBox(out, -1, -px - pw - 0.012f, -1, -px + 0.012f, kFloor, 0.0f, kFloor, 0.16f, -0.082f, 0.017f, black);
    FrameBox(out, 1, px - 0.012f, 1, px + pw + 0.012f, kFloor, 0.0f, kFloor, 0.16f, -0.082f, 0.017f, black);
    // The tie beam (nuki) over the frame, through the posts.
    FrameBox(out, -1, -px - pw - 0.09f, 1, px + pw + 0.09f, 1, m + w + 0.06f, 1, m + w + 0.11f, -0.055f, -0.01f, red);
    // The lintel: a red under-beam and the black top, upturned at its ends.
    const float lx = px + pw + 0.20f;
    FrameBox(out, -1, -lx + 0.04f, 1, lx - 0.04f, 1, top, 1, top + 0.05f, -0.075f, 0.01f, red);
    constexpr int kPieces = 8;
    auto lift = [](float t) {
        const float e = std::fabs(2.0f * t - 1.0f);
        return 0.075f * e * e * e;
    };
    for (int i = 0; i < kPieces; ++i) {
        const float t0 = static_cast<float>(i) / kPieces, t1 = static_cast<float>(i + 1) / kPieces;
        // Along the lintel: the anchor from -1 to 1 (the panel's width) and the overhang from
        // -lx to lx, so its ends stand lx beyond the panel's edges whatever its size.
        FrameBox(out, -1.0f + 2.0f * t0, -lx + 2.0f * lx * t0, -1.0f + 2.0f * t1, -lx + 2.0f * lx * t1, 1, top + 0.05f,
                 1, top + 0.12f, -0.09f, 0.02f, black, lift(t0), lift(t1));
    }
}

// The flake: one curled scrap 1 x 1 at the origin (the shader places, turns and sizes each).
inline void Flake(std::vector<Vertex>* out) {
    Sheet(out, V3{}, 1.0f, 0.0f, false, 7.0f, Look{{0.80f, 0.72f, 0.60f}, 0.0f, 0.05f});
}

// The pillar: three nested open cylinders of light (the core near white, then red, then a dim
// veil), and its glow on the ground. Each layer's bands are out of step (extra.w).
inline void Pillar(std::vector<Vertex>* out) {
    const V3 at{0.0f, 0.0f, -kPillarAhead};
    Look core{{1.0f, 0.55f, 0.38f}, 1.6f, 0.7f};
    Look mid{{1.0f, 0.13f, 0.05f}, 0.9f, 2.1f};
    Look veil{{0.7f, 0.06f, 0.025f}, 0.38f, 4.2f};
    Tube(out, at, 0.22f, -kDrop, kPillarHeight, 20, core);
    Tube(out, at, 0.60f, -kDrop, kPillarHeight, 24, mid);
    Tube(out, at, 1.50f, -kDrop, kPillarHeight, 24, veil);
    // Its glow on the plinth's top, and on the ground round it (the plinth and the stones hide
    // what is under them).
    const Look warm{{1.0f, 0.18f, 0.06f}, 0.0f, 0.0f};
    Disc(out, Add(at, V3{0.0f, -kDrop + 0.285f, 0.0f}), 2.3f, 24, warm, 0.8f, 0.35f);
    Disc(out, Add(at, V3{0.0f, -kDrop + 0.01f, 0.0f}), 6.5f, 24, warm, 0.5f, 0.0f);
}

// The ember: a small octahedron, glowing.
inline void Ember(std::vector<Vertex>* out) {
    const Look k{{1.0f, 0.42f, 0.14f}, 1.0f, 0.0f};
    const V3 px{1, 0, 0}, nx{-1, 0, 0}, py{0, 1.6f, 0}, ny{0, -1.6f, 0}, pz{0, 0, 1}, nz{0, 0, -1};
    Tri(out, py, px, pz, k), Tri(out, py, pz, nx, k), Tri(out, py, nx, nz, k), Tri(out, py, nz, px, k);
    Tri(out, ny, pz, px, k), Tri(out, ny, nx, pz, k), Tri(out, ny, nz, nx, k), Tri(out, ny, px, nz, k);
}

}  // namespace build

// The mask's place: high behind the pillar, looking down at the menu's spot.
inline constexpr float kMaskAhead = 95.0f;
inline constexpr float kMaskHigh = 62.0f;  // its middle about 33 degrees up from the menu's spot
inline constexpr float kMaskScale = 12.0f;
inline constexpr float kMaskTilt = 0.21f;  // radians, its top away (it looks down)

inline Mesh Build() {
    Mesh m;
    m.v.reserve(40000);
    auto part = [&](int p, auto&& make) {
        m.part[p].first = static_cast<uint32_t>(m.v.size());
        make(&m.v);
        m.part[p].count = static_cast<uint32_t>(m.v.size()) - m.part[p].first;
    };
    part(kGround, [](std::vector<Vertex>* o) { build::Ground(o); });
    part(kMask, [](std::vector<Vertex>* o) {
        build::Mask(o, build::V3{0.0f, kMaskHigh, -kMaskAhead}, kMaskScale, kMaskTilt);
    });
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
    float floorY, drop, pillarX, pillarZ;          // c6
    float panelCentre[3], panelHalfW;              // c7
    float panelRight[3], panelHalfH;               // c8
    float panelUp[3], frame;                       // c9: frame 1 for the panel's draw
    float flake, ember, unused0, additive;         // c10: the instanced kinds; 1 for glowing draws
    float hit0[3], hit0On;                         // c11: the lasers' hits (lights on the frame)
    float hit1[3], hit1On;                         // c12
    float glow, fog, rim, bands;                   // c13
    float light, ambient, translucent, unused1;    // c14
};
static_assert(sizeof(Constants) == kConstants * sizeof(float));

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
    c.pillarX = anchor.x + anchor.forwardX * kPillarAhead;
    c.pillarZ = anchor.z + anchor.forwardZ * kPillarAhead;
    c.panelUp[1] = 1.0f;
    c.panelRight[0] = 1.0f;
    c.glow = glow;
    c.fog = 1.0f / menurealm::kHorizon;
    c.rim = 1.0f;
    c.light = 1.0f;
    c.ambient = 1.0f;
    return c;
}

// The lobby's point (x right of the heading, y up from the floor, -z ahead) in the world: the
// shader's Local2World.
inline void LocalToWorld(const Constants& c, const float l[3], float w[3]) {
    w[0] = c.anchorX - c.forwardZ * l[0] - c.forwardX * l[2];
    w[1] = c.floorY + l[1];
    w[2] = c.anchorZ + c.forwardX * l[0] - c.forwardZ * l[2];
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
                  "%u triangles an eye in %u draws (ground %u, mask %u, frame %u, flakes %u x %u, pillar %u, embers "
                  "%u x %u), %zu vertices (%zu KB), MSAA %dx at %ux%u",
                  m.TrianglesAnEye(flakes, embers), kDrawsAnEye, m.Triangles(kGround), m.Triangles(kMask),
                  m.Triangles(kFrame), flakes, m.Triangles(kFlake), m.Triangles(kPillar), embers, m.Triangles(kEmber),
                  m.v.size(), m.v.size() * sizeof(Vertex) / 1024, msaa, width, height);
    return line;
}

}  // namespace tsv::menulobby
