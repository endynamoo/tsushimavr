#pragma once

// Inventory v2 (docs/INVENTORY-3D.md; the owner, 2026-12-18: "inventory and equipment v2 now with 3d
// models instead of the same kunai for everything" and "It would be nice just to directly draw the
// model from the game model you get too, so it's all cohesive and unified"): an item's own game
// mesh, read from the player's own install at runtime (never copied into the repo or shipped), made
// into a small triangle model the menu draws (game/ItemInk.h).
//
// Pure: no Windows, D3D or game code; item_model_selftest. The archive reads are ItemModelGame.cpp's
// (classbank::Dsar, the same DSAR/PSARC reader as the class efforts' bank).
//
// The formats (our own reading of the player's files, 2026-12-18; the layout cross-checked against
// the public description in the MIT "Ghost of Tsushima Toolkit for Blender" by Dave349234: no code of
// it is used):
//   .xmesh ("SMBS"): u64 at 24 the buffers' start; u32 at 40 the submesh count; per submesh, from 44:
//     {u64 mesh hash, u32 index offset, u16 lod (high byte the detail class: lower is finer), u8
//     stream count n, u32 stream offset x n}; offsets from the buffers' start; u16 indices.
//   The submesh's record (in whatever package the game keeps it: game/ItemModelIndex.h says where):
//     at hash-24 {f32 offset x y z, f32 scale}; the hash; u64 at +32 the attribute count (== n); u32
//     at +72 the index count; the attribute table right after it at +96: 24 bytes each {u64, u32
//     format, u32 stride, u32 count, u32}. Attribute k is stream k of the submesh.
//   Formats: 3252492 position, 3 x s16 snorm (x scale + offset); 3254029 position, 3 x f32;
//   3252233 normal (then tangent), 10:10:10:2 unorm (x 2 - 1); 2205445 uv, 2 x f16.
// Units: the game's centimetres. Up is +Z (the masks' and helmets' records put them at head height).

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstring>
#include <vector>

namespace tsv::itemmodel {

inline constexpr uint32_t kPosition16 = 3252492;
inline constexpr uint32_t kPosition32 = 3254029;
inline constexpr uint32_t kNormal10 = 3252233;
inline constexpr uint32_t kUvHalf = 2205445;

inline constexpr int kMostStreams = 16;
inline constexpr size_t kRecordBefore = 24;                             // the record starts this far before its hash
inline constexpr size_t kRecordBytes = kRecordBefore + 96 + 24 * kMostStreams;  // read this much for one
inline constexpr uint32_t kMostVerticesPerSub = 65536;                 // u16 indices
inline constexpr uint32_t kMostIndicesPerSub = 3u * 400000u;

// The model's budget in the menu (game/ItemInk.h draws it on the CPU): the finest detail class
// with at most kMostTriangles, else the coarsest one there is.
inline constexpr int kMostTriangles = 9000;

struct Sub {
    uint64_t hash = 0;
    uint32_t indexOffset = 0;
    uint16_t lod = 0;
    int streams = 0;
    uint32_t stream[kMostStreams] = {};
    int Class() const { return lod >> 8; }
};

struct Attr {
    uint32_t format = 0, stride = 0, count = 0;
};

struct Record {
    uint64_t hash = 0;
    float offset[3] = {};
    float scale = 1.0f;
    uint32_t indices = 0;
    int attrs = 0;
    Attr attr[kMostStreams];
};

namespace detail {
inline uint32_t U32(const uint8_t* p) {
    uint32_t v;
    std::memcpy(&v, p, 4);
    return v;
}
inline uint64_t U64(const uint8_t* p) {
    uint64_t v;
    std::memcpy(&v, p, 8);
    return v;
}
inline float F32(const uint8_t* p) {
    float v;
    std::memcpy(&v, p, 4);
    return v;
}
inline float Half(uint16_t h) {
    const uint32_t s = (h >> 15) & 1u, e = (h >> 10) & 31u, m = h & 1023u;
    float v;
    if (e == 0) v = std::ldexp(static_cast<float>(m), -24);
    else if (e == 31) v = m ? NAN : INFINITY;
    else v = std::ldexp(static_cast<float>(m | 1024u), static_cast<int>(e) - 25);
    return s ? -v : v;
}
}  // namespace detail

// The submeshes of an .xmesh. False (with `why`) when it is not one this code knows.
inline bool ParseXmesh(const uint8_t* x, size_t n, uint64_t* buffers, std::vector<Sub>* out, const char** why) {
    out->clear();
    if (n < 44 || std::memcmp(x, "SMBS", 4) != 0) return (*why = "not an SMBS mesh", false);
    *buffers = detail::U64(x + 24);
    const uint32_t count = detail::U32(x + 40);
    if (*buffers >= n || count == 0 || count > 512) return (*why = "the mesh's header is not what this code knows", false);
    size_t p = 44;
    for (uint32_t i = 0; i < count; ++i) {
        if (p + 15 > n) return (*why = "the submesh table runs past the file", false);
        Sub s;
        s.hash = detail::U64(x + p);
        s.indexOffset = detail::U32(x + p + 8);
        std::memcpy(&s.lod, x + p + 12, 2);
        s.streams = x[p + 14];
        if (s.streams <= 0 || s.streams > kMostStreams || p + 15 + 4u * s.streams > n)
            return (*why = "a submesh's streams are not what this code knows", false);
        for (int k = 0; k < s.streams; ++k) s.stream[k] = detail::U32(x + p + 15 + 4 * k);
        p += 15 + 4u * static_cast<size_t>(s.streams);
        out->push_back(s);
    }
    return true;
}

// The record of submesh `hash` with `streams` streams, from `at` (kRecordBefore bytes before the
// hash; `n` bytes there). Every number checked: false (with `why`) on anything unexpected.
inline bool ParseRecord(const uint8_t* at, size_t n, uint64_t hash, int streams, Record* out, const char** why) {
    if (n < kRecordBefore + 96 + 24u * static_cast<size_t>(streams > 0 ? streams : 1))
        return (*why = "the record is cut short", false);
    const uint8_t* h = at + kRecordBefore;
    if (detail::U64(h) != hash) return (*why = "the record's hash is not the submesh's (the install changed?)", false);
    Record r;
    r.hash = hash;
    for (int k = 0; k < 3; ++k) r.offset[k] = detail::F32(at + 4 * k);
    r.scale = detail::F32(at + 12);
    const uint64_t attrs = detail::U64(h + 32);
    r.indices = detail::U32(h + 72);
    if (!std::isfinite(r.scale) || !(r.scale > 0.0f) || r.scale > 1.0e5f || !std::isfinite(r.offset[0]) ||
        !std::isfinite(r.offset[1]) || !std::isfinite(r.offset[2]))
        return (*why = "the record's scale or offset is not a number this code expects", false);
    if (attrs != static_cast<uint64_t>(streams) || streams <= 0 || streams > kMostStreams)
        return (*why = "the record's attribute count is not the submesh's stream count", false);
    if (r.indices == 0 || r.indices % 3 != 0 || r.indices > kMostIndicesPerSub)
        return (*why = "the record's index count is not whole triangles", false);
    r.attrs = streams;
    for (int k = 0; k < streams; ++k) {
        const uint8_t* a = h + 96 + 24 * k;
        r.attr[k].format = detail::U32(a + 8);
        r.attr[k].stride = detail::U32(a + 12);
        r.attr[k].count = detail::U32(a + 16);
        if (r.attr[k].stride == 0 || r.attr[k].stride > 64 || r.attr[k].count != r.attr[0].count)
            return (*why = "an attribute's stride or count is not what this code expects", false);
    }
    if (r.attr[0].format != kPosition16 && r.attr[0].format != kPosition32)
        return (*why = "the record's first attribute is not a position", false);
    if (r.attr[0].count == 0 || r.attr[0].count > kMostVerticesPerSub)
        return (*why = "the record's vertex count is not what this code expects", false);
    *out = r;
    return true;
}

// A model: triangles over shared vertices (cm, the game's axes), normals unit.
struct Model {
    std::vector<float> p;          // xyz
    std::vector<float> n;          // xyz
    std::vector<uint32_t> index;   // three a triangle
    float lo[3] = {1e30f, 1e30f, 1e30f}, hi[3] = {-1e30f, -1e30f, -1e30f};
    int Vertices() const { return static_cast<int>(p.size() / 3); }
    int Triangles() const { return static_cast<int>(index.size() / 3); }
    bool Empty() const { return index.empty(); }
};

// Submesh `s` of the mesh `x` (`n` bytes; its buffers from `buffers`) with record `r`, added to
// `model`. False (with `why`) when a stream or index runs past the file or points past the vertices.
inline bool AddSub(const uint8_t* x, size_t n, uint64_t buffers, const Sub& s, const Record& r, Model* model,
                   const char** why) {
    if (s.streams != r.attrs) return (*why = "the record is not this submesh's", false);
    const uint32_t count = r.attr[0].count;
    const auto fits = [&](uint64_t start, uint64_t bytes) { return start <= n && bytes <= n - start; };
    int pos = -1, nrm = -1;
    for (int k = 0; k < r.attrs; ++k) {
        if (pos < 0 && (r.attr[k].format == kPosition16 || r.attr[k].format == kPosition32)) pos = k;
        if (nrm < 0 && r.attr[k].format == kNormal10) nrm = k;
    }
    const uint64_t ps = buffers + s.stream[pos];
    const uint32_t pstride = r.attr[pos].stride;
    const uint32_t psize = r.attr[pos].format == kPosition16 ? 6u : 12u;
    if (pstride < psize || !fits(ps, static_cast<uint64_t>(count - 1) * pstride + psize))
        return (*why = "the positions run past the file", false);
    if (nrm >= 0 && (r.attr[nrm].stride < 4 ||
                     !fits(buffers + s.stream[nrm], static_cast<uint64_t>(count - 1) * r.attr[nrm].stride + 4)))
        nrm = -1;  // no normals: they are made from the faces
    const uint64_t is = buffers + s.indexOffset;
    if (!fits(is, static_cast<uint64_t>(r.indices) * 2u)) return (*why = "the indices run past the file", false);
    const uint32_t base = static_cast<uint32_t>(model->p.size() / 3);
    model->p.reserve(model->p.size() + count * 3u);
    model->n.reserve(model->n.size() + count * 3u);
    for (uint32_t v = 0; v < count; ++v) {
        const uint8_t* q = x + ps + static_cast<uint64_t>(v) * pstride;
        float xyz[3];
        if (r.attr[pos].format == kPosition16) {
            for (int k = 0; k < 3; ++k) {
                int16_t i16;
                std::memcpy(&i16, q + 2 * k, 2);
                xyz[k] = static_cast<float>(i16) / 32767.0f * r.scale + r.offset[k];
            }
        } else {
            for (int k = 0; k < 3; ++k) xyz[k] = detail::F32(q + 4 * k);
        }
        for (int k = 0; k < 3; ++k) {
            if (!std::isfinite(xyz[k])) xyz[k] = 0.0f;
            model->p.push_back(xyz[k]);
            model->lo[k] = std::min(model->lo[k], xyz[k]);
            model->hi[k] = std::max(model->hi[k], xyz[k]);
        }
        float nn[3] = {0.0f, 0.0f, 0.0f};
        if (nrm >= 0) {
            const uint32_t w = detail::U32(x + buffers + s.stream[nrm] + static_cast<uint64_t>(v) * r.attr[nrm].stride);
            for (int k = 0; k < 3; ++k) nn[k] = static_cast<float>((w >> (10 * k)) & 1023u) / 1023.0f * 2.0f - 1.0f;
            const float l = std::sqrt(nn[0] * nn[0] + nn[1] * nn[1] + nn[2] * nn[2]);
            if (l > 1e-4f) {
                for (float& c : nn) c /= l;
            }
        }
        model->n.insert(model->n.end(), nn, nn + 3);
    }
    model->index.reserve(model->index.size() + r.indices);
    for (uint32_t i = 0; i < r.indices; i += 3) {
        uint16_t t[3];
        std::memcpy(t, x + is + 2u * i, 6);
        if (t[0] >= count || t[1] >= count || t[2] >= count) return (*why = "an index points past the vertices", false);
        if (t[0] == t[1] || t[1] == t[2] || t[0] == t[2]) continue;  // degenerate
        for (int k = 0; k < 3; ++k) model->index.push_back(base + t[k]);
    }
    if (nrm < 0) {  // face normals summed onto the vertices
        for (size_t i = 0; i + 2 < model->index.size(); i += 3) {
            const uint32_t a = model->index[i], b = model->index[i + 1], c = model->index[i + 2];
            if (a < base) continue;
            const float* pa = &model->p[3 * a];
            const float* pb = &model->p[3 * b];
            const float* pc = &model->p[3 * c];
            const float e1[3] = {pb[0] - pa[0], pb[1] - pa[1], pb[2] - pa[2]};
            const float e2[3] = {pc[0] - pa[0], pc[1] - pa[1], pc[2] - pa[2]};
            const float f[3] = {e1[1] * e2[2] - e1[2] * e2[1], e1[2] * e2[0] - e1[0] * e2[2], e1[0] * e2[1] - e1[1] * e2[0]};
            for (const uint32_t v : {a, b, c}) {
                for (int k = 0; k < 3; ++k) model->n[3 * v + k] += f[k];
            }
        }
        for (uint32_t v = base; v < base + count; ++v) {
            float* nn = &model->n[3 * v];
            const float l = std::sqrt(nn[0] * nn[0] + nn[1] * nn[1] + nn[2] * nn[2]);
            if (l > 1e-6f) {
                for (int k = 0; k < 3; ++k) nn[k] /= l;
            }
        }
    }
    return true;
}

// The detail class to draw: given each submesh's class and triangles, the finest class whose
// triangles together are at most `most`, else the coarsest class (-1: none).
struct ClassTris {
    int cls = 0;
    int tris = 0;
};
inline int ChooseClass(const std::vector<ClassTris>& subs, int most) {
    std::vector<ClassTris> sums;
    for (const ClassTris& s : subs) {
        auto it = std::find_if(sums.begin(), sums.end(), [&](const ClassTris& c) { return c.cls == s.cls; });
        if (it == sums.end()) sums.push_back(s);
        else it->tris += s.tris;
    }
    if (sums.empty()) return -1;
    std::sort(sums.begin(), sums.end(), [](const ClassTris& a, const ClassTris& b) { return a.cls < b.cls; });
    for (const ClassTris& c : sums) {
        if (c.tris <= most) return c.cls;
    }
    return sums.back().cls;
}

// --- How it is shown ---------------------------------------------------------------------------------

// The pose the menu draws a model in: its middle, the axis it turns about (drawn up), the axis it is
// seen along at turn 0 (toward the eye), and its radius (half the box's diagonal), all from the box
// and the normals, so a blade lies along its length, a mask shows its face.
struct Pose {
    float centre[3] = {};
    float up[3] = {0.0f, 0.0f, 1.0f};
    float toward[3] = {1.0f, 0.0f, 0.0f};  // from the model to the eye
    float radius = 1.0f;
    bool lying = false;  // a long thing (a blade, a bow, a spear): drawn along the picture's diagonal
};

// Head gear (helmets, masks) sits on the hero's head in his model space, facing his forward (+x; z up:
// GearDrop.h's "forward x, left y, up z"): seen from the front, upright, not by the box.
inline Pose HeadPose(const Model& m) {
    Pose pose;
    if (m.Empty()) return pose;
    float ext[3];
    for (int k = 0; k < 3; ++k) {
        pose.centre[k] = 0.5f * (m.lo[k] + m.hi[k]);
        ext[k] = m.hi[k] - m.lo[k];
    }
    pose.radius = 0.5f * std::sqrt(ext[0] * ext[0] + ext[1] * ext[1] + ext[2] * ext[2]);
    if (!(pose.radius > 1e-3f)) pose.radius = 1.0f;
    return pose;  // toward +x, up +z, not lying (the defaults)
}

inline Pose PoseOf(const Model& m) {
    Pose pose;
    if (m.Empty()) return pose;
    float ext[3];
    for (int k = 0; k < 3; ++k) {
        pose.centre[k] = 0.5f * (m.lo[k] + m.hi[k]);
        ext[k] = m.hi[k] - m.lo[k];
    }
    pose.radius = 0.5f * std::sqrt(ext[0] * ext[0] + ext[1] * ext[1] + ext[2] * ext[2]);
    if (!(pose.radius > 1e-3f)) pose.radius = 1.0f;
    int longest = 0, shortest = 0;
    for (int k = 1; k < 3; ++k) {
        if (ext[k] > ext[longest]) longest = k;
        if (ext[k] < ext[shortest]) shortest = k;
    }
    if (longest == shortest) shortest = (longest + 1) % 3;
    const float second = ext[3 - longest - shortest];
    pose.lying = ext[longest] > 2.2f * second;
    // Seen along the thinnest axis (a blade's flat, a mask's face); on its side whose surface faces
    // out the most (area-weighted normals): a mask's front, not its inside.
    double side = 0.0;
    for (size_t i = 0; i + 2 < m.index.size(); i += 3) {
        const float* a = &m.p[3 * m.index[i]];
        const float* b = &m.p[3 * m.index[i + 1]];
        const float* c = &m.p[3 * m.index[i + 2]];
        const float e1[3] = {b[0] - a[0], b[1] - a[1], b[2] - a[2]};
        const float e2[3] = {c[0] - a[0], c[1] - a[1], c[2] - a[2]};
        const float f[3] = {e1[1] * e2[2] - e1[2] * e2[1], e1[2] * e2[0] - e1[0] * e2[2], e1[0] * e2[1] - e1[1] * e2[0]};
        side += f[shortest];
    }
    for (int k = 0; k < 3; ++k) {
        pose.toward[k] = k == shortest ? (side >= 0.0 ? 1.0f : -1.0f) : 0.0f;
    }
    // Up: a long thing's length (it turns about it, lying along the diagonal); else the world's up
    // unless that is the axis it is seen along (then the longest).
    int upAxis = pose.lying ? longest : 2;
    if (upAxis == shortest) upAxis = longest;
    for (int k = 0; k < 3; ++k) pose.up[k] = k == upAxis ? 1.0f : 0.0f;
    return pose;
}

}  // namespace tsv::itemmodel
