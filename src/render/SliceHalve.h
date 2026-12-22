#pragma once

// The smallest cutter there is, for the render track's own proof (docs/MESH-SLICING.md "The live proof") and
// its tests: one piece split in two by a plane, each closed cut line filled with a fan. The real one is the
// geometry track's (src/game/MeshCut.h): it welds, keeps loose parts apart, fills holes and odd outlines.
// Both hand SlicePieces.h the same CutMesh. Pure.

#include <cmath>
#include <cstdint>
#include <unordered_map>
#include <vector>

#include "render/SlicePieces.h"

namespace tsv::slicedraw {

struct HalveReport {
    int triangles = 0;  // of the piece, before
    int split = 0;      // triangles the plane crossed
    int above = 0, below = 0;
    int loops = 0, open = 0, capTriangles = 0;
    bool cut() const { return above > 0 && below > 0; }
};

// Posed: a vertex by the rows (cm, absolute) of its joints.
inline void Posed(const float* rows, const uint16_t* j, const float* w, const float metres[3], float out[3]) {
    out[0] = out[1] = out[2] = 0.0f;
    for (int k = 0; k < 4; ++k) {
        if (w[k] <= 0.0f) continue;
        const float* r = rows + static_cast<size_t>(j[k]) * kRowFloats;
        for (int i = 0; i < 3; ++i) {
            out[i] += w[k] * (r[i * 4] * metres[0] * 100.0f + r[i * 4 + 1] * metres[1] * 100.0f +
                              r[i * 4 + 2] * metres[2] * 100.0f + r[i * 4 + 3]);
        }
    }
}

// Piece `id` of every part split by the plane through `point` (world, cm) with the unit `normal`: what is on the
// normal's side becomes piece `aboveId`, the rest `belowId`. `rows`: that piece's joints as posed now (by joint,
// not by block). Nothing changes when one side would be empty.
inline HalveReport Halve(const std::vector<Decoded>& parts, std::vector<CutMesh>* cuts, uint32_t id, uint32_t aboveId,
                         uint32_t belowId, const float point[3], const float normal[3], const float* rows, bool caps) {
    HalveReport rep;
    struct Segment {
        uint32_t part, a, b;  // new vertices, in the order the above side's polygon has them
        uint32_t wa, wb;
        bool used = false;
    };
    std::vector<Segment> segments;
    struct Place {
        float p[3];
    };
    std::vector<Place> welds;
    std::unordered_map<uint64_t, uint32_t> weldOf;
    const auto weld = [&](const float p[3]) {
        uint64_t key = 0;
        for (int k = 0; k < 3; ++k) {
            key = (key << 21) | (static_cast<uint64_t>(std::llround((p[k] - point[k]) * 1000.0f)) & 0x1FFFFFu);  // 0.001 cm
        }
        const auto it = weldOf.emplace(key, static_cast<uint32_t>(welds.size()));
        if (it.second) welds.push_back({{p[0], p[1], p[2]}});
        return it.first->second;
    };
    std::vector<CutMesh> next = *cuts;
    for (size_t i = 0; i < parts.size() && i < next.size(); ++i) {
        const Decoded& d = parts[i];
        CutMesh& c = next[i];
        const uint32_t own = d.Vertices();
        size_t at = c.pieces.size();
        for (size_t p = 0; p < c.pieces.size(); ++p) {
            if (c.pieces[p].id == id) at = p;
        }
        if (at == c.pieces.size()) continue;
        const std::vector<uint32_t> index = std::move(c.pieces[at].index);
        c.pieces.erase(c.pieces.begin() + static_cast<std::ptrdiff_t>(at));
        std::vector<float> side(own + c.added.size(), 0.0f);
        std::vector<uint8_t> known(side.size(), 0);
        const auto vertex = [&](uint32_t v) {
            NewVertex n;
            if (v >= own) return c.added[v - own];
            for (int k = 0; k < 3; ++k) n.position[k] = d.position[size_t{3} * v + k];
            for (int k = 0; k < 4; ++k) {
                n.joint[k] = d.joint[size_t{4} * v + k];
                n.weight[k] = d.weight[size_t{4} * v + k];
            }
            std::memcpy(n.lane, &d.lane[static_cast<size_t>(kLaneFloats) * v], sizeof(n.lane));
            return n;
        };
        const auto where = [&](uint32_t v) {
            if (v >= known.size() || !known[v]) {
                float p[3];
                const NewVertex n = vertex(v);
                Posed(rows, n.joint, n.weight, n.position, p);
                float s = 0.0f;
                for (int k = 0; k < 3; ++k) s += normal[k] * (p[k] - point[k]);
                if (v >= known.size()) return s;
                side[v] = s;
                known[v] = 1;
            }
            return side[v];
        };
        std::unordered_map<uint64_t, uint32_t> edge;
        const auto between = [&](uint32_t a, uint32_t b) {
            if (a > b) std::swap(a, b);
            const auto it = edge.find((static_cast<uint64_t>(a) << 32) | b);
            if (it != edge.end()) return it->second;
            const float sa = where(a), sb = where(b);
            const float t = std::fabs(sa - sb) > 1.0e-9f ? sa / (sa - sb) : 0.5f;
            const NewVertex va = vertex(a), vb = vertex(b);
            NewVertex n;
            for (int k = 0; k < 3; ++k) n.position[k] = va.position[k] + t * (vb.position[k] - va.position[k]);
            for (int k = 0; k < kLaneFloats; ++k) n.lane[k] = va.lane[k] + t * (vb.lane[k] - va.lane[k]);
            n.lane[kLaneFrom] = (t < 0.5f ? va : vb).lane[kLaneFrom];
            uint16_t j[8];
            float w[8];
            int m = 0;
            for (int k = 0; k < 8; ++k) {
                const NewVertex& v = k < 4 ? va : vb;
                const float x = v.weight[k & 3] * (k < 4 ? 1.0f - t : t);
                if (x <= 0.0f) continue;
                int q = 0;
                while (q < m && j[q] != v.joint[k & 3]) ++q;
                if (q == m) {
                    j[m] = v.joint[k & 3];
                    w[m++] = 0.0f;
                }
                w[q] += x;
            }
            float sum = 0.0f;
            for (int k = 0; k < 4; ++k) {
                int most = -1;
                for (int q = 0; q < m; ++q) {
                    if (w[q] > 0.0f && (most < 0 || w[q] > w[most])) most = q;
                }
                n.joint[k] = most >= 0 ? j[most] : 0;
                n.weight[k] = most >= 0 ? w[most] : 0.0f;
                if (most >= 0) w[most] = 0.0f;
                sum += n.weight[k];
            }
            for (float& x : n.weight) x = sum > 0.0f ? x / sum : 0.0f;
            const uint32_t made = own + static_cast<uint32_t>(c.added.size());
            c.added.push_back(n);
            edge.emplace((static_cast<uint64_t>(a) << 32) | b, made);
            return made;
        };
        CutMesh::Piece up{aboveId, {}}, down{belowId, {}};
        for (size_t t = 0; t + 2 < index.size(); t += 3) {
            ++rep.triangles;
            const uint32_t v[3] = {index[t], index[t + 1], index[t + 2]};
            const bool s[3] = {where(v[0]) >= 0.0f, where(v[1]) >= 0.0f, where(v[2]) >= 0.0f};
            if (s[0] == s[1] && s[1] == s[2]) {
                auto& to = s[0] ? up.index : down.index;
                to.insert(to.end(), v, v + 3);
                continue;
            }
            ++rep.split;
            const int one = s[0] == s[1] ? 2 : s[1] == s[2] ? 0 : 1;  // the vertex alone on its side
            const uint32_t a = v[one], b = v[(one + 1) % 3], e = v[(one + 2) % 3];
            const uint32_t ab = between(a, b), ae = between(a, e);
            auto& alone = s[one] ? up.index : down.index;
            auto& two = s[one] ? down.index : up.index;
            const uint32_t t1[3] = {a, ab, ae}, t2[6] = {ab, b, e, ab, e, ae};
            alone.insert(alone.end(), t1, t1 + 3);
            two.insert(two.end(), t2, t2 + 6);
            float pa[3], pb[3];
            const NewVertex na = c.added[ab - own], nb = c.added[ae - own];
            Posed(rows, na.joint, na.weight, na.position, pa);
            Posed(rows, nb.joint, nb.weight, nb.position, pb);
            Segment g{static_cast<uint32_t>(i), s[one] ? ab : ae, s[one] ? ae : ab, 0, 0};
            g.wa = weld(s[one] ? pa : pb);
            g.wb = weld(s[one] ? pb : pa);
            if (g.wa != g.wb) segments.push_back(g);
        }
        rep.above += static_cast<int>(up.index.size() / 3);
        rep.below += static_cast<int>(down.index.size() / 3);
        if (!up.index.empty()) c.pieces.push_back(std::move(up));
        if (!down.index.empty()) c.pieces.push_back(std::move(down));
    }
    if (!rep.cut()) return rep;
    if (caps) {
        std::unordered_multimap<uint32_t, uint32_t> from;
        for (uint32_t k = 0; k < segments.size(); ++k) from.emplace(segments[k].wa, k);
        for (uint32_t k = 0; k < segments.size(); ++k) {
            if (segments[k].used) continue;
            std::vector<uint32_t> loop;
            uint32_t at = k;
            bool closed = false;
            while (!segments[at].used) {
                segments[at].used = true;
                loop.push_back(at);
                if (segments[at].wb == segments[k].wa) {
                    closed = true;
                    break;
                }
                bool found = false;
                const auto range = from.equal_range(segments[at].wb);
                for (auto it = range.first; it != range.second && !found; ++it) {
                    if (segments[it->second].used) continue;
                    at = it->second;
                    found = true;
                }
                if (!found) break;
            }
            if (!closed || loop.size() < 3) {
                ++rep.open;
                continue;
            }
            ++rep.loops;
            // The fan: in the first edge's part, both sides, its middle the outline's mean.
            const uint32_t part = segments[loop[0]].part;
            const uint32_t own = parts[part].Vertices();
            CutMesh& c = next[part];
            NewVertex middle;
            std::unordered_map<uint32_t, float> share;
            for (int q = 0; q < kLaneFloats; ++q) middle.lane[q] = 0.0f;
            const float f = 1.0f / static_cast<float>(loop.size());
            const auto of = [&](uint32_t s, bool a) {
                const Segment& g = segments[s];
                return next[g.part].added[(a ? g.a : g.b) - parts[g.part].Vertices()];
            };
            for (const uint32_t s : loop) {
                const NewVertex n = of(s, true);
                for (int q = 0; q < 3; ++q) middle.position[q] += f * n.position[q];
                for (int q = 0; q < kLaneFloats; ++q) middle.lane[q] += f * n.lane[q];
                for (int q = 0; q < 4; ++q) share[n.joint[q]] += f * n.weight[q];
            }
            float sum = 0.0f;
            for (int q = 0; q < 4; ++q) {
                auto most = share.end();
                for (auto it = share.begin(); it != share.end(); ++it) {
                    if (it->second > 0.0f && (most == share.end() || it->second > most->second)) most = it;
                }
                middle.joint[q] = most != share.end() ? static_cast<uint16_t>(most->first) : 0;
                middle.weight[q] = most != share.end() ? most->second : 0.0f;
                if (most != share.end()) most->second = 0.0f;
                sum += middle.weight[q];
            }
            for (float& x : middle.weight) x = sum > 0.0f ? x / sum : 0.0f;
            for (int sideOf = 0; sideOf < 2; ++sideOf) {
                const bool above = sideOf == 0;
                CutMesh::Piece* piece = nullptr;
                for (CutMesh::Piece& p : c.pieces) {
                    if (p.id == (above ? aboveId : belowId)) piece = &p;
                }
                if (!piece) continue;
                // The face's normal in the bind space: the plane's by the middle's own blended turn, back.
                float n[3] = {};
                for (int q = 0; q < 4; ++q) {
                    const float* r = rows + static_cast<size_t>(middle.joint[q]) * kRowFloats;
                    for (int x = 0; x < 3; ++x) {
                        n[x] += middle.weight[q] * (above ? -1.0f : 1.0f) * (r[x] * normal[0] + r[4 + x] * normal[1] + r[8 + x] * normal[2]);
                    }
                }
                const auto put = [&](NewVertex v) {
                    std::memcpy(v.lane + kLaneUnit, n, sizeof(n));
                    v.lane[kLaneFrom] = std::fmin(std::fmax(std::floor(v.lane[kLaneFrom]), 0.0f), static_cast<float>(own - 1));
                    c.added.push_back(v);
                    return own + static_cast<uint32_t>(c.added.size()) - 1;
                };
                const uint32_t centre = put(middle);
                std::vector<uint32_t> rim;
                for (const uint32_t s : loop) rim.push_back(put(of(s, true)));
                for (size_t q = 0; q < rim.size(); ++q) {
                    const uint32_t a = rim[q], b = rim[(q + 1) % rim.size()];
                    const uint32_t tri[3] = {above ? b : a, above ? a : b, centre};
                    piece->index.insert(piece->index.end(), tri, tri + 3);
                    ++rep.capTriangles;
                }
            }
        }
    }
    *cuts = std::move(next);
    return rep;
}

}  // namespace tsv::slicedraw
