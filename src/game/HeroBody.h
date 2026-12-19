#pragma once

// The dead samurai's own look (docs/SPIRIT-CREATOR.md stage C; the owner, 2026-12-18: "it should be
// correctly textured we already have Jins addresses"): Jin's own model, read from the player's install
// at runtime (never copied into the repo), posed lying dead and textured with the game's own colour
// textures, for the mod's painter (render/GadgetMeshData.h kDeadBody).
//
//   - /hero.xpps (gapack_misc_h.psarc, a "KCAP" package): his skeleton (655 joints: each its rest
//     rotation, place and scale under its parent), every mesh's record (where its streams are, its
//     position scale and offset) and its material (its textures by name hash).
//   - /meshes/<mesh>.xmesh (gapack_meshes.psarc, "SMBS"): the meshes' indices and streams
//     (game/ItemModel.h ParseXmesh): positions, normals, UVs, four joints a vertex and their weights.
//   - /bitmaps/<name>.sps (gapack_bitmaps_*.psarc, "XTBS"): the textures, block-compressed with their
//     whole mip chain, uploaded to the GPU as they are.
// The places of all three are in game/HeroBodyIndex.h (tools/hero_body/hero_body_index.py).
//
// The pose: his rest pose (arms out) with the arms lowered to his sides, the head turned to one side,
// the legs a little apart; skinned on the CPU once (each vertex by its four joints), then laid on its
// back on the ground.
//
// The layouts (our own reading of the player's files, 2026-12-18; the facts cross-checked against the
// public description in the MIT "Ghost of Tsushima Toolkit for Blender" by Dave349234: no code of it is
// used): see each parser below. Pure: no Windows, D3D or game code (hero_body_selftest).

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <cstring>
#include <functional>
#include <string>
#include <unordered_map>
#include <vector>

#include "game/ItemModel.h"
#include "render/GadgetMeshData.h"

namespace tsv::herobody {

namespace gm = tsv::gadgetmesh;

inline constexpr uint32_t kBoneIds = 11642124;   // 4 x s16: the joints (-1: none)
inline constexpr uint32_t kBoneWeights = 11640842;  // 4 x u8: the weights of joints 1..3 (joint 0: the rest)
inline constexpr uint64_t kAssetTypes[2] = {8120115085854712779ULL, 8121310221017043393ULL};
inline constexpr int kMostJoints = 1024;
inline constexpr int kMostTriangles = 90000;     // the whole body's budget (each mesh's finest class within its share)

// The game's name hash (+0x4E0870; Appearance.h NameHash).
inline uint64_t NameHash(const std::string& s) {
    uint64_t h = 0;
    for (char c : s) {
        if (c >= 'A' && c <= 'Z') c = static_cast<char>(c - 'A' + 'a');
        h = h * 101 + static_cast<uint8_t>(c);
    }
    return h;
}

// --- Small matrices: column vectors, m[row][col], the translation in column 3 ---------------------------

struct M4 {
    float m[4][4] = {{1, 0, 0, 0}, {0, 1, 0, 0}, {0, 0, 1, 0}, {0, 0, 0, 1}};
};

inline M4 Mul(const M4& a, const M4& b) {
    M4 r;
    for (int i = 0; i < 4; ++i) {
        for (int j = 0; j < 4; ++j) {
            float s = 0.0f;
            for (int k = 0; k < 4; ++k) s += a.m[i][k] * b.m[k][j];
            r.m[i][j] = s;
        }
    }
    return r;
}

// An affine matrix's inverse (the 3 x 3 part by its cofactors); identity when it is singular.
inline M4 Inverse(const M4& a) {
    const auto& m = a.m;
    const float c00 = m[1][1] * m[2][2] - m[1][2] * m[2][1], c01 = m[1][2] * m[2][0] - m[1][0] * m[2][2],
                c02 = m[1][0] * m[2][1] - m[1][1] * m[2][0];
    const float det = m[0][0] * c00 + m[0][1] * c01 + m[0][2] * c02;
    M4 r;
    if (!(std::fabs(det) > 1.0e-12f)) return r;
    const float k = 1.0f / det;
    r.m[0][0] = c00 * k;
    r.m[0][1] = (m[0][2] * m[2][1] - m[0][1] * m[2][2]) * k;
    r.m[0][2] = (m[0][1] * m[1][2] - m[0][2] * m[1][1]) * k;
    r.m[1][0] = c01 * k;
    r.m[1][1] = (m[0][0] * m[2][2] - m[0][2] * m[2][0]) * k;
    r.m[1][2] = (m[0][2] * m[1][0] - m[0][0] * m[1][2]) * k;
    r.m[2][0] = c02 * k;
    r.m[2][1] = (m[0][1] * m[2][0] - m[0][0] * m[2][1]) * k;
    r.m[2][2] = (m[0][0] * m[1][1] - m[0][1] * m[1][0]) * k;
    for (int i = 0; i < 3; ++i) {
        r.m[i][3] = -(r.m[i][0] * m[0][3] + r.m[i][1] * m[1][3] + r.m[i][2] * m[2][3]);
    }
    return r;
}

// A rotation of `angle` radians about `axis` (unit) through `at`.
inline M4 TurnAbout(const float axis[3], float angle, const float at[3]) {
    const float c = std::cos(angle), s = std::sin(angle), t = 1.0f - c;
    const float x = axis[0], y = axis[1], z = axis[2];
    M4 r;
    r.m[0][0] = t * x * x + c;
    r.m[0][1] = t * x * y - s * z;
    r.m[0][2] = t * x * z + s * y;
    r.m[1][0] = t * x * y + s * z;
    r.m[1][1] = t * y * y + c;
    r.m[1][2] = t * y * z - s * x;
    r.m[2][0] = t * x * z - s * y;
    r.m[2][1] = t * y * z + s * x;
    r.m[2][2] = t * z * z + c;
    for (int i = 0; i < 3; ++i) {
        r.m[i][3] = at[i] - (r.m[i][0] * at[0] + r.m[i][1] * at[1] + r.m[i][2] * at[2]);
    }
    return r;
}

inline void Apply(const M4& a, const float p[3], float w, float out[3]) {
    for (int i = 0; i < 3; ++i) out[i] = a.m[i][0] * p[0] + a.m[i][1] * p[1] + a.m[i][2] * p[2] + a.m[i][3] * w;
}

// --- The package --------------------------------------------------------------------------------------

struct Joint {
    float rot[4] = {0, 0, 0, 1};  // x y z w
    float pos[3] = {};
    float scale[3] = {1, 1, 1};
    int parent = -1;
};

struct Attr {
    uint32_t format = 0, stride = 0, count = 0;
};

struct Record {
    float offset[3] = {};
    float scale = 1.0f;
    uint32_t indices = 0;
    std::vector<Attr> attrs;
    uint64_t colour = 0;  // its material's colour texture (its name hash), 0: none known
};

struct Package {
    std::vector<Joint> joints;
    std::unordered_map<uint64_t, Record> records;  // by the submesh's hash
    int materials = 0, coloured = 0;
};

namespace detail {
struct Bytes {
    const uint8_t* b;
    size_t n;
    bool ok = true;
    template <typename T>
    T Get(uint64_t at) {
        T v{};
        if (at > n || sizeof(T) > n - at) {
            ok = false;
            return v;
        }
        std::memcpy(&v, b + at, sizeof(T));
        return v;
    }
};
}  // namespace detail

// The package's asset (one per package: Jin's), from the chunk list's " DIC" entries of the two asset
// types. Layout, from the asset's head (the entry's offset - 16, then + 64): +128 the meshes' pointer
// list and count; +296 the model group (+40 its materials' pointer list, +48 their count, one per mesh in
// the meshes' order); +336 the skeleton info. A mesh: +56 the position offset (3 x f32) and scale, +80
// its hash, +96 its attribute table, +112 the attribute count, +152 the index count; the table 24 bytes
// each {u64, format, stride, count, u32}. A material: +48 its textures' list (32 bytes each, the name
// hash first), +56 their count. The skeleton info: +16 the skeleton ("60SE": +16 the joint count, +24 a
// relative offset to the joints, 48 bytes each: rotation xyzw, place xyzw, scale xyzw), +32 and +40 the
// parent list's start and end ({u16 joint, s16 parent | 0x8000 flag; 0x7FFF none}).
// `isColour(hash)`: the texture is a colour (diffuse) one the index knows.
inline bool ParsePackage(const uint8_t* data, size_t size, const std::function<bool(uint64_t)>& isColour,
                         Package* out, const char** why) {
    detail::Bytes b{data, size};
    *out = Package{};
    if (size < 64 || std::memcmp(data, "KCAP", 4) != 0) return (*why = "not a KCAP package", false);
    const uint64_t pkg = b.Get<uint32_t>(24), start = b.Get<uint32_t>(40);
    const uint32_t entries = b.Get<uint32_t>(pkg + 8);
    uint64_t head = 0;
    for (uint32_t e = 0; e < entries && e < 4096 && !head && b.ok; ++e) {
        const uint64_t at = pkg + 48 + 40ull * e;
        if (b.Get<uint32_t>(at) != 2) continue;
        const uint64_t sz = b.Get<uint32_t>(at + 4), off = b.Get<uint32_t>(at + 8);
        uint64_t p = start + off;
        const uint64_t end = std::min<uint64_t>(p + sz, size);
        while (p + 8 <= end && b.ok && !head) {
            const uint32_t csz = b.Get<uint32_t>(p + 4);
            if (std::memcmp(data + p, " DIC", 4) == 0) {
                const uint32_t n = b.Get<uint32_t>(p + 8);
                for (uint32_t k = 0; k < n && k < 100000 && b.ok; ++k) {
                    const uint64_t eoff = b.Get<uint64_t>(p + 16 + 16ull * k), eh = b.Get<uint64_t>(p + 24 + 16ull * k);
                    if (eh == kAssetTypes[0] || eh == kAssetTypes[1]) {
                        head = start + eoff - 16 + 64;
                        break;
                    }
                }
            }
            p += 8 + static_cast<uint64_t>(csz);
        }
    }
    if (!head || !b.ok) return (*why = "the package's asset was not found", false);
    // The meshes and their materials.
    const uint64_t meshesAt = b.Get<uint64_t>(head + 128), meshCount = b.Get<uint64_t>(head + 136);
    const uint64_t group = b.Get<uint64_t>(head + 296);
    if (!b.ok || meshCount == 0 || meshCount > 100000) return (*why = "the asset's mesh list is not what this code knows", false);
    const uint64_t matsAt = group ? b.Get<uint64_t>(start + group + 40) : 0;
    const uint64_t matCount = group ? b.Get<uint64_t>(start + group + 48) : 0;
    for (uint64_t i = 0; i < meshCount && b.ok; ++i) {
        const uint64_t m = start + b.Get<uint64_t>(start + meshesAt + 8 * i);
        Record r;
        for (int k = 0; k < 3; ++k) r.offset[k] = b.Get<float>(m + 56 + 4 * k);
        r.scale = b.Get<float>(m + 68);
        const uint64_t hash = b.Get<uint64_t>(m + 80);
        const uint64_t attrsAt = b.Get<uint64_t>(m + 96), attrCount = b.Get<uint64_t>(m + 112);
        r.indices = b.Get<uint32_t>(m + 152);
        if (attrCount == 0 || attrCount > static_cast<uint64_t>(itemmodel::kMostStreams)) continue;
        for (uint64_t k = 0; k < attrCount; ++k) {
            const uint64_t a = start + attrsAt + 24 * k;
            r.attrs.push_back({b.Get<uint32_t>(a + 8), b.Get<uint32_t>(a + 12), b.Get<uint32_t>(a + 16)});
        }
        if (i < matCount) {
            const uint64_t mat = b.Get<uint64_t>(start + matsAt + 8 * i);
            if (mat) {
                ++out->materials;
                const uint64_t texAt = b.Get<uint64_t>(start + mat + 48), texCount = b.Get<uint64_t>(start + mat + 56);
                for (uint64_t t = 0; t < texCount && t < 64 && b.ok; ++t) {
                    const uint64_t h = b.Get<uint64_t>(start + texAt + 32 * t);
                    if (isColour && isColour(h)) {
                        r.colour = h;
                        ++out->coloured;
                        break;
                    }
                }
            }
        }
        if (b.ok) out->records[hash] = std::move(r);
    }
    // The skeleton.
    const uint64_t info = b.Get<uint64_t>(head + 336);
    if (!info || !b.ok) return (*why = "the asset has no skeleton", false);
    const uint64_t skel = start + b.Get<uint64_t>(start + info + 16);
    const uint64_t parentsFrom = b.Get<uint64_t>(start + info + 32), parentsTo = b.Get<uint64_t>(start + info + 40);
    if (skel + 28 > size || std::memcmp(data + skel, "60SE", 4) != 0) return (*why = "the skeleton is not a 60SE", false);
    const uint32_t joints = b.Get<uint16_t>(skel + 16);
    const uint64_t jointsAt = skel + 24 + static_cast<int64_t>(b.Get<int32_t>(skel + 24));
    if (joints == 0 || joints > kMostJoints || !b.ok) return (*why = "the skeleton's joint count is not what this code knows", false);
    out->joints.resize(joints);
    for (uint32_t j = 0; j < joints; ++j) {
        Joint& J = out->joints[j];
        for (int k = 0; k < 4; ++k) J.rot[k] = b.Get<float>(jointsAt + 48ull * j + 4 * k);
        for (int k = 0; k < 3; ++k) J.pos[k] = b.Get<float>(jointsAt + 48ull * j + 16 + 4 * k);
        for (int k = 0; k < 3; ++k) J.scale[k] = b.Get<float>(jointsAt + 48ull * j + 32 + 4 * k);
    }
    for (uint64_t q = parentsFrom; q + 4 <= parentsTo && b.ok; q += 4) {
        const uint16_t j = b.Get<uint16_t>(start + q);
        const int parent = b.Get<int16_t>(start + q + 2) & 0x7FFF;
        if (j < joints) out->joints[j].parent = parent == 0x7FFF || parent >= static_cast<int>(joints) ? -1 : parent;
    }
    if (!b.ok) return (*why = "the package runs short", false);
    for (uint32_t j = 0; j < joints; ++j) {
        if (out->joints[j].parent >= static_cast<int>(j)) return (*why = "a joint's parent is not before it", false);
    }
    return true;
}

// Each joint's rest place in the model (its parents' and its own rotation, place and scale).
inline std::vector<M4> RestPose(const std::vector<Joint>& joints) {
    std::vector<M4> out(joints.size());
    for (size_t j = 0; j < joints.size(); ++j) {
        const Joint& J = joints[j];
        const float x = J.rot[0], y = J.rot[1], z = J.rot[2], w = J.rot[3];
        M4 l;
        const float r[3][3] = {{1 - 2 * (y * y + z * z), 2 * (x * y - z * w), 2 * (x * z + y * w)},
                               {2 * (x * y + z * w), 1 - 2 * (x * x + z * z), 2 * (y * z - x * w)},
                               {2 * (x * z - y * w), 2 * (y * z + x * w), 1 - 2 * (x * x + y * y)}};
        for (int i = 0; i < 3; ++i) {
            for (int k = 0; k < 3; ++k) l.m[i][k] = r[i][k] * J.scale[k];
            l.m[i][3] = J.pos[i];
        }
        out[j] = J.parent >= 0 ? Mul(out[J.parent], l) : l;
    }
    return out;
}

// --- The dead pose ---------------------------------------------------------------------------------------

// Jin's joints the pose turns (Appearance.h kRoles: his own numbers).
inline constexpr int kHead = 17, kLeftArm = 499, kRightArm = 546, kLeftHip = 595, kRightHip = 616, kNeck = 12;

struct Turn {
    int joint;
    float axis[3];  // the model's (forward x, left y, up z)
    float degrees;
};
// The arms down to his sides (they rest straight out), a little away from the body; the head fallen to
// his right; the legs a little apart.
inline constexpr Turn kDeadTurns[] = {
    {kLeftArm, {1, 0, 0}, -72.0f}, {kRightArm, {1, 0, 0}, 72.0f}, {kNeck, {1, 0, 0}, 14.0f},
    {kHead, {0, 0, 1}, -28.0f},    {kLeftHip, {1, 0, 0}, -7.0f},  {kRightHip, {1, 0, 0}, 7.0f},
};

// The rest pose with the turns: each turns its joint and all under it about the joint's place.
inline std::vector<M4> DeadPose(const std::vector<Joint>& joints, const std::vector<M4>& rest) {
    std::vector<M4> pose = rest;
    std::vector<std::vector<int>> children(joints.size());
    for (size_t j = 0; j < joints.size(); ++j) {
        if (joints[j].parent >= 0) children[joints[j].parent].push_back(static_cast<int>(j));
    }
    for (const Turn& t : kDeadTurns) {
        if (t.joint < 0 || t.joint >= static_cast<int>(joints.size())) continue;
        const float at[3] = {pose[t.joint].m[0][3], pose[t.joint].m[1][3], pose[t.joint].m[2][3]};
        const M4 d = TurnAbout(t.axis, t.degrees * 3.14159265f / 180.0f, at);
        std::vector<int> stack{t.joint};
        while (!stack.empty()) {
            const int k = stack.back();
            stack.pop_back();
            pose[k] = Mul(d, pose[k]);
            stack.insert(stack.end(), children[k].begin(), children[k].end());
        }
    }
    return pose;
}

// --- A mesh, skinned --------------------------------------------------------------------------------------

// One drawn part: its vertices (three a triangle: the model's space, lying on its back) and the colour
// texture of its material (0: none known).
struct Part {
    std::vector<gm::Vertex> vertices;
    uint64_t colour = 0;
};

struct MeshInfo {
    int cls = -1, parts = 0, triangles = 0, unskinned = 0;
    int cloth = 0;  // cloth joints that follow a joint of the skeleton (SkinMesh with `rest`)
};

// Lying on its back: the model's up (z) along +y (away), its forward (x) up (the face to the sky), its
// left (y) along +x: a rotation.
inline void Lay(const float p[3], float out[3]) {
    out[0] = p[1];
    out[1] = p[2];
    out[2] = p[0];
}

// The finest detail class of the mesh with at most `most` triangles (else its coarsest), skinned by `skin`
// (each joint's pose times its rest's inverse), laid down, into `out` (one part a submesh). False (`why`)
// when the mesh is not one this code knows; a submesh with no record is left out.
// The cloth's own joints (a vertex's joint id under -1: the hair's strands, the armour's hanging plates and
// cords, which the game moves itself; -1 is none): with `rest` (each joint's rest place), each follows the
// joint nearest the middle of its vertices in the rest pose, of the skeleton's joints its submesh's own
// vertices use; a submesh of cloth only follows one joint, rigidly, the nearest of all. Without `rest`, the
// root (it stays as at rest).
inline bool SkinMesh(const uint8_t* x, size_t n, const Package& pkg, const std::vector<M4>& skin, int most,
                     std::vector<Part>* out, MeshInfo* info, const char** why, const std::vector<M4>* rest = nullptr) {
    uint64_t buffers = 0;
    std::vector<itemmodel::Sub> subs;
    if (!itemmodel::ParseXmesh(x, n, &buffers, &subs, why)) return false;
    std::vector<itemmodel::ClassTris> sizes;
    for (const auto& s : subs) {
        auto it = pkg.records.find(s.hash);
        if (it != pkg.records.end()) sizes.push_back({s.Class(), static_cast<int>(it->second.indices / 3)});
    }
    info->cls = itemmodel::ChooseClass(sizes, most);
    if (info->cls < 0) return (*why = "no submesh has a record in the package", false);
    const auto fits = [&](uint64_t at, uint64_t bytes) { return at <= n && bytes <= n - at; };
    // Each submesh's cloth joints: the joint each follows, their vertices' weighted sums and weights, and the
    // skeleton's joints the submesh's vertices use.
    std::vector<std::unordered_map<int, int>> cloth(subs.size());
    std::vector<std::unordered_map<int, std::array<double, 4>>> clothAt(subs.size());
    std::vector<std::vector<int>> uses(subs.size());
    size_t sub = 0;
    const auto jointOf = [&](int id, bool first) {
        if (id >= 0) return static_cast<int>(id);
        if (id <= -2) {
            auto it = cloth[sub].find(id);
            if (it != cloth[sub].end()) return it->second;
        }
        return first ? 0 : -1;
    };
    // The joint nearest `at` (of `among`, or of all but those at the origin when it is empty).
    const auto nearest = [&](const double at[3], const std::vector<int>& among) {
        int best = -1;
        double bestD = 1e30;
        const size_t n = among.empty() ? std::min(rest->size(), skin.size()) : among.size();
        for (size_t k = 0; k < n; ++k) {
            const int j = among.empty() ? static_cast<int>(k) : among[k];
            if (j < 0 || j >= static_cast<int>(rest->size()) || j >= static_cast<int>(skin.size())) continue;
            const auto& m = (*rest)[j].m;
            if (among.empty() && m[0][3] * m[0][3] + m[1][3] * m[1][3] + m[2][3] * m[2][3] < 1.0f) continue;
            const double d = (m[0][3] - at[0]) * (m[0][3] - at[0]) + (m[1][3] - at[1]) * (m[1][3] - at[1]) +
                             (m[2][3] - at[2]) * (m[2][3] - at[2]);
            if (d < bestD) {
                bestD = d;
                best = j;
            }
        }
        return best;
    };
    for (int pass = rest ? 0 : 1; pass < 2; ++pass) {
        if (pass == 1 && rest) {
            for (size_t k = 0; k < subs.size(); ++k) {
                if (clothAt[k].empty()) continue;
                if (!uses[k].empty()) {
                    // Each cloth joint: the nearest of the joints the submesh's own vertices use (a strap of the
                    // boots follows its own leg, a strand of hair the head).
                    for (const auto& c : clothAt[k]) {
                        if (!(c.second[3] > 0.0)) continue;
                        const double at[3] = {c.second[0] / c.second[3], c.second[1] / c.second[3], c.second[2] / c.second[3]};
                        cloth[k][c.first] = nearest(at, uses[k]);
                    }
                } else {
                    // A submesh of cloth only (a hanging plate): all of it the joint nearest its middle, rigidly.
                    double sum[4] = {};
                    for (const auto& c : clothAt[k]) {
                        for (int i = 0; i < 4; ++i) sum[i] += c.second[i];
                    }
                    if (!(sum[3] > 0.0)) continue;
                    const double at[3] = {sum[0] / sum[3], sum[1] / sum[3], sum[2] / sum[3]};
                    const int j = nearest(at, {});
                    for (const auto& c : clothAt[k]) cloth[k][c.first] = j;
                }
                info->cloth += static_cast<int>(cloth[k].size());
            }
        }
        for (sub = 0; sub < subs.size(); ++sub) {
            const auto& s = subs[sub];
            auto it = pkg.records.find(s.hash);
            if (s.Class() != info->cls || it == pkg.records.end()) continue;
            const Record& r = it->second;
            if (static_cast<int>(r.attrs.size()) != s.streams || r.indices == 0 || r.indices % 3) continue;
            int pos = -1, nrm = -1, uv = -1, ids = -1, wts = -1;
            for (int k = 0; k < s.streams; ++k) {
                const uint32_t f = r.attrs[k].format;
                if (pos < 0 && (f == itemmodel::kPosition16 || f == itemmodel::kPosition32)) pos = k;
                if (nrm < 0 && f == itemmodel::kNormal10) nrm = k;
                if (uv < 0 && f == itemmodel::kUvHalf) uv = k;
                if (f == kBoneIds) ids = k;
                if (f == kBoneWeights) wts = k;
            }
            if (pos < 0) continue;
            const uint32_t count = r.attrs[pos].count;
            if (count == 0 || count > itemmodel::kMostVerticesPerSub) continue;
            const auto streamOk = [&](int k, uint32_t bytes) {
                return k >= 0 && r.attrs[k].stride >= bytes && r.attrs[k].count == count &&
                       fits(buffers + s.stream[k], static_cast<uint64_t>(count - 1) * r.attrs[k].stride + bytes);
            };
            if (!streamOk(pos, r.attrs[pos].format == itemmodel::kPosition16 ? 6u : 12u)) continue;
            if (!fits(buffers + s.indexOffset, static_cast<uint64_t>(r.indices) * 2u)) continue;
            const bool hasN = streamOk(nrm, 4), hasUv = streamOk(uv, 4), hasSkin = streamOk(ids, 8) && streamOk(wts, 4);
            std::vector<gm::Vertex> v(count);
            for (uint32_t i = 0; i < count; ++i) {
                const uint8_t* q = x + buffers + s.stream[pos] + static_cast<uint64_t>(i) * r.attrs[pos].stride;
                float p[3];
                for (int k = 0; k < 3; ++k) {
                    if (r.attrs[pos].format == itemmodel::kPosition16) {
                        int16_t c;
                        std::memcpy(&c, q + 2 * k, 2);
                        p[k] = static_cast<float>(c) / 32767.0f * r.scale + r.offset[k];
                    } else {
                        std::memcpy(&p[k], q + 4 * k, 4);
                    }
                    if (!std::isfinite(p[k])) p[k] = 0.0f;
                }
                if (pass == 0) {
                    // Where each cloth joint's vertices are.
                    if (hasSkin) {
                        int16_t id[4];
                        uint8_t wb[4];
                        std::memcpy(id, x + buffers + s.stream[ids] + static_cast<uint64_t>(i) * r.attrs[ids].stride, 8);
                        std::memcpy(wb, x + buffers + s.stream[wts] + static_cast<uint64_t>(i) * r.attrs[wts].stride, 4);
                        const float w1 = id[1] != -1 ? wb[0] : 0.0f, w2 = id[2] != -1 ? wb[1] : 0.0f,
                                    w3 = id[3] != -1 ? wb[2] : 0.0f;
                        const float w[4] = {std::max(0.0f, 255.0f - (w1 + w2 + w3)), w1, w2, w3};
                        for (int k = 0; k < 4; ++k) {
                            if (w[k] <= 0.0f) continue;
                            if (id[k] >= 0) {
                                if (std::find(uses[sub].begin(), uses[sub].end(), id[k]) == uses[sub].end()) {
                                    uses[sub].push_back(id[k]);
                                }
                                continue;
                            }
                            if (id[k] > -2) continue;
                            auto& a = clothAt[sub][id[k]];
                            for (int c = 0; c < 3; ++c) a[c] += static_cast<double>(p[c]) * w[k];
                            a[3] += w[k];
                        }
                    }
                    continue;
                }
                float nn[3] = {0.0f, 0.0f, 1.0f};
                if (hasN) {
                    uint32_t w;
                    std::memcpy(&w, x + buffers + s.stream[nrm] + static_cast<uint64_t>(i) * r.attrs[nrm].stride, 4);
                    for (int k = 0; k < 3; ++k) nn[k] = static_cast<float>((w >> (10 * k)) & 1023u) / 1023.0f * 2.0f - 1.0f;
                }
                float uvs[2] = {0.0f, 0.0f};
                if (hasUv) {
                    uint16_t h[2];
                    std::memcpy(h, x + buffers + s.stream[uv] + static_cast<uint64_t>(i) * r.attrs[uv].stride, 4);
                    uvs[0] = itemmodel::detail::Half(h[0]);
                    uvs[1] = itemmodel::detail::Half(h[1]);
                    if (!std::isfinite(uvs[0]) || !std::isfinite(uvs[1])) uvs[0] = uvs[1] = 0.0f;
                }
                float sp[3] = {p[0], p[1], p[2]}, sn[3] = {nn[0], nn[1], nn[2]};
                if (hasSkin) {
                    int16_t id[4];
                    uint8_t wb[4];
                    std::memcpy(id, x + buffers + s.stream[ids] + static_cast<uint64_t>(i) * r.attrs[ids].stride, 8);
                    std::memcpy(wb, x + buffers + s.stream[wts] + static_cast<uint64_t>(i) * r.attrs[wts].stride, 4);
                    const int jt[4] = {jointOf(id[0], true), jointOf(id[1], false), jointOf(id[2], false), jointOf(id[3], false)};
                    float w[4] = {0.0f, jt[1] >= 0 ? wb[0] : 0.0f, jt[2] >= 0 ? wb[1] : 0.0f, jt[3] >= 0 ? wb[2] : 0.0f};
                    w[0] = std::max(0.0f, 255.0f - (w[1] + w[2] + w[3]));
                    const float total = w[0] + w[1] + w[2] + w[3];
                    float accP[3] = {}, accN[3] = {};
                    float used = 0.0f;
                    for (int k = 0; k < 4; ++k) {
                        const int j = jt[k];
                        if (w[k] <= 0.0f || j < 0 || j >= static_cast<int>(skin.size())) continue;
                        float a[3], b2[3];
                        Apply(skin[j], p, 1.0f, a);
                        Apply(skin[j], nn, 0.0f, b2);
                        const float f = w[k] / (total > 0.0f ? total : 1.0f);
                        for (int c = 0; c < 3; ++c) {
                            accP[c] += f * a[c];
                            accN[c] += f * b2[c];
                        }
                        used += f;
                    }
                    if (used > 0.5f) {
                        for (int c = 0; c < 3; ++c) {
                            sp[c] = accP[c] / used;
                            sn[c] = accN[c];
                        }
                    } else {
                        ++info->unskinned;
                    }
                } else {
                    ++info->unskinned;
                }
                const float l = std::sqrt(sn[0] * sn[0] + sn[1] * sn[1] + sn[2] * sn[2]);
                if (l > 1.0e-6f) {
                    for (float& c : sn) c /= l;
                }
                Lay(sp, v[i].p);
                Lay(sn, v[i].n);
                v[i].uv[0] = uvs[0];
                v[i].uv[1] = uvs[1];
                v[i].c[0] = v[i].c[1] = v[i].c[2] = 0.35f;  // until the texture is on the GPU
                v[i].m = 0.0f;
            }
            if (pass == 0) continue;
            Part part;
            part.colour = r.colour;
            part.vertices.reserve(r.indices);
            for (uint32_t t = 0; t < r.indices; t += 3) {
                uint16_t tri[3];
                std::memcpy(tri, x + buffers + s.indexOffset + 2u * t, 6);
                if (tri[0] >= count || tri[1] >= count || tri[2] >= count) return (*why = "an index points past the vertices", false);
                if (tri[0] == tri[1] || tri[1] == tri[2] || tri[0] == tri[2]) continue;
                for (int k = 0; k < 3; ++k) part.vertices.push_back(v[tri[k]]);
            }
            info->triangles += static_cast<int>(part.vertices.size() / 3);
            ++info->parts;
            out->push_back(std::move(part));
        }
    }
    return true;
}

// Every part's vertices moved so the body's box is in the middle across and along, its lowest point at
// z 0, its longest side along X (a quarter turn about Z when it was Y). The box's sides into `extent`.
inline void Centre(std::vector<Part>* parts, float extent[3], bool* turned) {
    float lo[3] = {1e30f, 1e30f, 1e30f}, hi[3] = {-1e30f, -1e30f, -1e30f};
    for (const Part& p : *parts) {
        for (const gm::Vertex& v : p.vertices) {
            for (int k = 0; k < 3; ++k) {
                lo[k] = std::min(lo[k], v.p[k]);
                hi[k] = std::max(hi[k], v.p[k]);
            }
        }
    }
    if (lo[0] > hi[0]) {
        extent[0] = extent[1] = extent[2] = 0.0f;
        *turned = false;
        return;
    }
    const float mid[2] = {0.5f * (lo[0] + hi[0]), 0.5f * (lo[1] + hi[1])};
    *turned = hi[1] - lo[1] > hi[0] - lo[0];
    for (Part& p : *parts) {
        for (gm::Vertex& v : p.vertices) {
            const float x = v.p[0] - mid[0], y = v.p[1] - mid[1];
            v.p[0] = *turned ? y : x;
            v.p[1] = *turned ? -x : y;
            v.p[2] -= lo[2];
            const float nx = v.n[0], ny = v.n[1];
            v.n[0] = *turned ? ny : nx;
            v.n[1] = *turned ? -nx : ny;
        }
    }
    extent[0] = *turned ? hi[1] - lo[1] : hi[0] - lo[0];
    extent[1] = *turned ? hi[0] - lo[0] : hi[1] - lo[1];
    extent[2] = hi[2] - lo[2];
}

// --- A texture (.sps) --------------------------------------------------------------------------------------

// The header ("XTBS"): u32 at 24 the texels' start; a u32 name length at 32, the name, then 20 bytes, the
// format (u32), the width and height (u16 each). The texels: the whole mip chain, largest first.
struct Texture {
    uint32_t dxgi = 0;   // DXGI_FORMAT
    uint32_t blockBytes = 0;
    uint32_t width = 0, height = 0, levels = 0;
    uint64_t start = 0, bytes = 0;  // the chain's place in the file
};

// The game's formats to DXGI's (the colour textures are BC1, BC3 or BC7; read as UNORM: the painter
// draws the stored, sRGB-encoded values as they are).
inline bool Format(uint32_t game, uint32_t* dxgi, uint32_t* blockBytes) {
    switch (game) {
        case 251725312: *dxgi = 71; *blockBytes = 8; return true;    // BC1_UNORM
        case 251725824: *dxgi = 77; *blockBytes = 16; return true;   // BC3_UNORM
        case 251661824: case 251727360: *dxgi = 98; *blockBytes = 16; return true;  // BC7_UNORM
        case 251660544: case 251791616: case 251726080: *dxgi = 80; *blockBytes = 8; return true;  // BC4
        case 251660800: case 251923200: *dxgi = 83; *blockBytes = 16; return true;  // BC5
        default: return false;
    }
}

inline uint64_t LevelBytes(uint32_t w, uint32_t h, uint32_t level, uint32_t block) {
    const uint32_t lw = std::max(1u, w >> level), lh = std::max(1u, h >> level);
    return static_cast<uint64_t>((lw + 3) / 4) * ((lh + 3) / 4) * block;
}

// The header of a texture file of `size` bytes (`head`: its first bytes, at least 128). As many mip levels
// as the file holds whole (at least the largest). False (`why`) when it is not one this code knows.
inline bool ParseTexture(const uint8_t* head, size_t headBytes, uint64_t size, Texture* out, const char** why) {
    if (headBytes < 64 || std::memcmp(head, "XTBS", 4) != 0) return (*why = "not an XTBS texture", false);
    uint32_t start = 0, nameLength = 0;
    std::memcpy(&start, head + 24, 4);
    std::memcpy(&nameLength, head + 32, 4);
    const uint64_t at = 36ull + nameLength + 20;
    if (nameLength > 512 || at + 8 > headBytes) return (*why = "the texture's header is cut short", false);
    uint32_t game = 0;
    uint16_t w = 0, h = 0;
    std::memcpy(&game, head + at, 4);
    std::memcpy(&w, head + at + 4, 2);
    std::memcpy(&h, head + at + 6, 2);
    Texture t;
    if (!Format(game, &t.dxgi, &t.blockBytes)) return (*why = "the texture's format is not one this code knows", false);
    if (w == 0 || h == 0 || w > 8192 || h > 8192 || start >= size) return (*why = "the texture's size is not what this code knows", false);
    t.width = w;
    t.height = h;
    t.start = start;
    uint64_t total = 0;
    for (uint32_t l = 0; l < 16; ++l) {
        const uint64_t b = LevelBytes(w, h, l, t.blockBytes);
        if (start + total + b > size) break;
        total += b;
        t.levels = l + 1;
        if ((w >> l) <= 1 && (h >> l) <= 1) break;
    }
    if (t.levels == 0) return (*why = "the texture's texels run past the file", false);
    t.bytes = total;
    *out = t;
    return true;
}

}  // namespace tsv::herobody
