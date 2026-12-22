#pragma once

// Whole-body slicing, how a piece is drawn (docs/MESH-SLICING.md "2026-12-22: really split, in the
// game's own draws"): the pure part. No Windows, D3D or game code (slice_pieces_selftest,
// slice_pieces_gpu_selftest).
//
// A body is many PARTS (the game's: one mesh, one material, one draw). Cut into N pieces, each part
// is still ONE draw: its mesh is replaced by one of ours, in the game's own vertex layout, that holds
// every piece's triangles, and each vertex's joints are renumbered into ONE palette that has a block of
// rows for every piece. So the pieces move apart by their rows alone, in every pass the game draws him in
// (the G-buffer, the shadows, the velocity's last frame), for both eyes, with his own materials. The
// number of draws does not grow with the number of pieces.
//
//   RawMesh    a part's mesh as the game has it in memory: its streams, byte for byte, and its indices
//   Decoded    the same for the geometry code: places in metres, joints, weights, lanes to interpolate
//   CutMesh    THE INTERFACE, in: what the geometry hands back: new vertices, and each piece's triangles
//   RowTable   which row of the palette is which piece's joint
//   Packed     the mesh to give to the game: the same streams, new vertices added, joints renumbered
//   FillRows   THE INTERFACE, in, every frame: each piece's joints' matrices (PoseFn)
//
// Units: bind places and new vertices in metres (as MeshCut.h); the palette's rows are the game's own:
// centimetres, three rows of four floats, posed_i = row_i.xyz . bind + row_i.w.

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstdlib>
#include <cstring>
#include <unordered_map>
#include <utility>
#include <vector>

namespace tsv::slicedraw {

// ---------------------------------------------------------------------- the game's streams

// The formats in a skinned mesh's streams (over all 12,251 skinned meshes of the always loaded package).
inline constexpr uint32_t kPos16 = 3252492;     // 3 x s16, x scale / 32767 + offset
inline constexpr uint32_t kPos32 = 3254029;     // 3 x f32
inline constexpr uint32_t kUnit10 = 3252233;    // 10:10:10 unorm, x 2 - 1: the normal, then the tangent(s)
inline constexpr uint32_t kUvHalf = 2205445;    // 2 x half
inline constexpr uint32_t kBytes4 = 11640842;   // 4 x u8 unorm: a colour; as the last stream, the weights
inline constexpr uint32_t kJoints16 = 11642124; // 4 x s16: joints; -1 none, under -1 a simulated particle

inline constexpr int kMostStreams = 16;
inline constexpr uint32_t kMostVertices = 65535;  // the game's indices are 16 bits
inline constexpr int kRowFloats = 12;
inline constexpr int kRowBytes = 48;

// One entry of a mesh's stream table, as the game keeps it ([mesh+0x60], 24 bytes each).
struct StreamEntry {
    uint64_t data = 0;  // where its first value is
    uint32_t format = 0, stride = 0, count = 0, pad = 0;
};
static_assert(sizeof(StreamEntry) == 24);

struct Stream {
    uint32_t format = 0;
    int block = 0;        // which interleaved block it is in
    uint32_t offset = 0;  // its place in the block's vertex
};
struct Block {
    uint32_t stride = 0;
    uint64_t data = 0;  // in the game's memory (the reader's)
    std::vector<uint8_t> bytes;
};

struct RawMesh {
    float offset[3] = {};  // cm
    float scale = 1.0f;    // cm
    uint32_t vertices = 0;
    int skinFirst = 0;     // the streams before it are the input assembler's; it is the joints, then the weights
    std::vector<Stream> streams;
    std::vector<Block> blocks;
    std::vector<uint16_t> index;
};

inline uint32_t FormatBytes(uint32_t f) {
    switch (f) {
        case kPos16: return 6;
        case kPos32: return 12;
        case kJoints16: return 8;
        case kUnit10: case kUvHalf: case kBytes4: return 4;
    }
    return 0;  // not one this code reads: copied from the nearest vertex
}

// The streams put in blocks by the game's own rule (+0x9D3180): a stream whose data starts inside the first
// vertex of the last block opened is in that block; any other opens one. `skinFirst`: [mesh+0x9E], `total`:
// [mesh+0x9F]. False (`why`) for a mesh this code cannot split.
inline bool PlanStreams(const StreamEntry* table, int count, int skinFirst, int total, RawMesh* out, const char** why) {
    if (count <= 0 || count > kMostStreams || total != count || skinFirst < 1 || skinFirst + 2 != count) {
        return (*why = "its streams are not input streams, then joints and weights", false);
    }
    const uint32_t n = table[0].count;
    if (n < 3 || n > kMostVertices) return (*why = "its vertex count", false);
    out->vertices = n;
    out->skinFirst = skinFirst;
    out->streams.clear();
    out->blocks.clear();
    for (int i = 0; i < count; ++i) {
        const StreamEntry& e = table[i];
        if (e.count != n || !e.data || e.stride == 0 || e.stride > 256) return (*why = "a stream's size", false);
        bool open = out->blocks.empty();
        if (!open) {
            const Block& b = out->blocks.back();
            open = e.data < b.data || e.data >= b.data + b.stride;
            if (!open && e.stride != b.stride) return (*why = "an interleaved stream's stride", false);
        }
        if (open) out->blocks.push_back({e.stride, e.data, {}});
        const Block& b = out->blocks.back();
        Stream s;
        s.format = e.format;
        s.block = static_cast<int>(out->blocks.size()) - 1;
        s.offset = static_cast<uint32_t>(e.data - b.data);
        if (s.offset + FormatBytes(s.format) > b.stride) return (*why = "a stream runs past its vertex", false);
        out->streams.push_back(s);
    }
    const uint32_t p = out->streams[0].format;
    if (p != kPos16 && p != kPos32) return (*why = "its first stream is not a position", false);
    if (out->streams[static_cast<size_t>(skinFirst)].format != kJoints16 ||
        out->streams[static_cast<size_t>(skinFirst) + 1].format != kBytes4) {
        return (*why = "its joints or weights are in a format this code does not know", false);
    }
    return true;
}

namespace detail {
inline float Half(uint16_t h) {
    const uint32_t s = static_cast<uint32_t>(h & 0x8000u) << 16, e = (h >> 10) & 31u, m = h & 1023u;
    if (e == 0) {
        const float v = std::ldexp(static_cast<float>(m), -24);
        return s ? -v : v;
    }
    const uint32_t bits = s | (e == 31 ? 0x7F800000u | (m << 13) : ((e + 112u) << 23) | (m << 13));
    float f;
    std::memcpy(&f, &bits, 4);
    return f;
}
inline uint16_t ToHalf(float f) {
    uint32_t x;
    std::memcpy(&x, &f, 4);
    const uint16_t s = static_cast<uint16_t>((x >> 16) & 0x8000u);
    const float a = std::fabs(f);
    if (!(a < 65504.0f)) return static_cast<uint16_t>(s | 0x7BFFu);  // the largest (NaN too)
    if (a < 6.103515625e-5f) return static_cast<uint16_t>(s | static_cast<uint16_t>(std::lround(std::ldexp(a, 24))));
    std::memcpy(&x, &a, 4);
    x += 0x1000u;  // to the nearest
    return static_cast<uint16_t>(s | static_cast<uint16_t>(((x >> 23) - 112u) << 10) | static_cast<uint16_t>((x >> 13) & 1023u));
}
template <typename T>
T Get(const uint8_t* p) {
    T v;
    std::memcpy(&v, p, sizeof(T));
    return v;
}
template <typename T>
void Put(uint8_t* p, T v) {
    std::memcpy(p, &v, sizeof(T));
}
}  // namespace detail

inline const uint8_t* At(const RawMesh& m, const Stream& s, uint32_t v) {
    const Block& b = m.blocks[static_cast<size_t>(s.block)];
    return b.bytes.data() + static_cast<size_t>(v) * b.stride + s.offset;
}

// ---------------------------------------------------------------------- for the geometry code

// What a new vertex interpolates, one array of floats (MeshCut.h's lanes: kLaneRules says how each is made).
inline constexpr int kLaneFrom = 0;    // the source vertex it is nearest (Nearest): its bytes are the start
inline constexpr int kLaneUnit = 1;    // up to three unit vectors, 3 floats each (Direction)
inline constexpr int kLaneUv = 10;     // Lerp
inline constexpr int kLaneColour = 12; // Lerp
inline constexpr int kLaneFloats = 16;

struct Decoded {
    std::vector<float> position;  // 3 a vertex, metres, bind space
    std::vector<int16_t> rawJoint;  // 4 a vertex, as the game has them
    std::vector<uint16_t> joint;  // 4 a vertex: his skeleton's only (Rebind)
    std::vector<float> weight;    // 4 a vertex, sum 1
    std::vector<float> lane;      // kLaneFloats a vertex
    int units = 0;                // unit vectors it has
    bool uv = false, colour = false;
    int simulated = 0;            // vertices with a simulated particle in them
    int bad = 0;                  // joints past his skeleton
    uint32_t Vertices() const { return static_cast<uint32_t>(position.size() / 3); }
};

inline void DecodePlace(const RawMesh& m, uint32_t v, float out[3]) {
    const uint8_t* p = At(m, m.streams[0], v);
    for (int k = 0; k < 3; ++k) {
        const float cm = m.streams[0].format == kPos16
                             ? static_cast<float>(detail::Get<int16_t>(p + 2 * k)) / 32767.0f * m.scale + m.offset[k]
                             : detail::Get<float>(p + 4 * k);
        out[k] = (std::isfinite(cm) ? cm : 0.0f) * 0.01f;
    }
}

// The streams as numbers. Joints under -1 (the game's simulated cloth and hair) are left for Rebind.
inline void Decode(const RawMesh& m, int joints, Decoded* d) {
    const uint32_t n = m.vertices;
    d->position.resize(size_t{3} * n);
    d->rawJoint.resize(size_t{4} * n);
    d->joint.assign(size_t{4} * n, 0);
    d->weight.assign(size_t{4} * n, 0.0f);
    d->lane.assign(static_cast<size_t>(kLaneFloats) * n, 0.0f);
    d->units = 0;
    d->uv = d->colour = false;
    d->simulated = d->bad = 0;
    const Stream& js = m.streams[static_cast<size_t>(m.skinFirst)];
    const Stream& ws = m.streams[static_cast<size_t>(m.skinFirst) + 1];
    for (uint32_t v = 0; v < n; ++v) {
        DecodePlace(m, v, &d->position[size_t{3} * v]);
        d->lane[static_cast<size_t>(kLaneFloats) * v + kLaneFrom] = static_cast<float>(v);
        const uint8_t* jp = At(m, js, v);
        const uint8_t* wp = At(m, ws, v);
        float w[4] = {1.0f, 0.0f, 0.0f, 0.0f};
        bool sim = false;
        for (int k = 0; k < 4; ++k) {
            const int16_t j = detail::Get<int16_t>(jp + 2 * k);
            if (k > 0) {
                w[k] = static_cast<float>(wp[k - 1]) / 255.0f;  // the shader's: joint 0 has what the others leave
                w[0] -= w[k];
            }
            d->rawJoint[size_t{4} * v + k] = j;
            if (j < -1) sim = true;
            if (j >= 0) {
                if (j < joints) d->joint[size_t{4} * v + k] = static_cast<uint16_t>(j);
                else ++d->bad;
            }
        }
        if (w[0] < 0.0f) w[0] = 0.0f;
        for (int k = 0; k < 4; ++k) d->weight[size_t{4} * v + k] = d->rawJoint[size_t{4} * v + k] == -1 ? 0.0f : w[k];
        if (sim) ++d->simulated;
    }
    for (int i = 1; i < m.skinFirst; ++i) {
        const Stream& s = m.streams[static_cast<size_t>(i)];
        const bool unit = s.format == kUnit10 && d->units < 3;
        const bool uv = s.format == kUvHalf && !d->uv;
        const bool colour = s.format == kBytes4 && !d->colour;
        if (!unit && !uv && !colour) continue;
        const int at = unit ? kLaneUnit + 3 * d->units : uv ? kLaneUv : kLaneColour;
        for (uint32_t v = 0; v < n; ++v) {
            const uint8_t* p = At(m, s, v);
            float* l = &d->lane[static_cast<size_t>(kLaneFloats) * v + at];
            if (unit) {
                const uint32_t w = detail::Get<uint32_t>(p);
                for (int k = 0; k < 3; ++k) l[k] = static_cast<float>((w >> (10 * k)) & 1023u) / 1023.0f * 2.0f - 1.0f;
            } else if (uv) {
                for (int k = 0; k < 2; ++k) l[k] = detail::Half(detail::Get<uint16_t>(p + 2 * k));
            } else {
                for (int k = 0; k < 4; ++k) l[k] = static_cast<float>(p[k]) / 255.0f;
            }
        }
        if (unit) ++d->units;
        d->uv = d->uv || uv;
        d->colour = d->colour || colour;
    }
}

// His simulated cloth and hair (joints under -1) read rows only the GPU writes, so a piece could not carry
// them: each particle takes the joints of the skeleton's vertex nearest the middle of its own vertices in the
// bind pose, over the whole body. The cloth then hangs as authored, stiff on the limb it lies on. Every
// vertex's weights then sum to one. Returns the particles bound; `lost` gets those with nothing to bind to.
inline int Rebind(std::vector<Decoded>* parts, int* lost) {
    struct Seat {
        float p[3];
        uint32_t part, v;
    };
    std::vector<Seat> seats;
    size_t clean = 0;
    for (const Decoded& d : *parts) clean += d.Vertices();
    const uint32_t step = static_cast<uint32_t>(clean / 48000 + 1);
    // By cells of 4 cm, so a particle looks at the skin around it only.
    constexpr float kCell = 0.04f;
    constexpr int kFar = 6;  // cells: 24 cm; farther, every seat is looked at
    std::unordered_map<uint64_t, std::vector<uint32_t>> cells;
    const auto cell = [](float x) { return static_cast<int>(std::floor(x / kCell)); };
    const auto keyOf = [](int x, int y, int z) {
        return (static_cast<uint64_t>(x & 0x1FFFFF) << 42) | (static_cast<uint64_t>(y & 0x1FFFFF) << 21) | static_cast<uint64_t>(z & 0x1FFFFF);
    };
    for (size_t i = 0; i < parts->size(); ++i) {
        const Decoded& d = (*parts)[i];
        for (uint32_t v = 0; v < d.Vertices(); v += step) {
            bool ok = true;
            for (int k = 0; k < 4; ++k) ok = ok && (d.rawJoint[size_t{4} * v + k] >= -1);
            if (!ok) continue;
            const float* p = &d.position[size_t{3} * v];
            cells[keyOf(cell(p[0]), cell(p[1]), cell(p[2]))].push_back(static_cast<uint32_t>(seats.size()));
            seats.push_back({{p[0], p[1], p[2]}, static_cast<uint32_t>(i), v});
        }
    }
    int bound = 0;
    *lost = 0;
    for (Decoded& d : *parts) {
        if (d.simulated > 0) {
            struct Sum {
                double p[3] = {}, w = 0.0;
                int seat = -1;
            };
            std::unordered_map<int, Sum> particle;
            const uint32_t n = d.Vertices();
            for (uint32_t v = 0; v < n; ++v) {
                for (int k = 0; k < 4; ++k) {
                    const int j = d.rawJoint[size_t{4} * v + k];
                    if (j >= -1) continue;
                    Sum& s = particle[j];
                    const double w = d.weight[size_t{4} * v + k] + 1.0e-6;
                    for (int c = 0; c < 3; ++c) s.p[c] += w * d.position[size_t{3} * v + c];
                    s.w += w;
                }
            }
            for (auto& it : particle) {
                Sum& s = it.second;
                double best = 1.0e30;
                const float mid[3] = {static_cast<float>(s.p[0] / s.w), static_cast<float>(s.p[1] / s.w), static_cast<float>(s.p[2] / s.w)};
                const auto look = [&](uint32_t q) {
                    double e = 0.0;
                    for (int c = 0; c < 3; ++c) {
                        const double x = mid[c] - seats[q].p[c];
                        e += x * x;
                    }
                    if (e < best) {
                        best = e;
                        s.seat = static_cast<int>(q);
                    }
                };
                const int at[3] = {cell(mid[0]), cell(mid[1]), cell(mid[2])};
                for (int r = 0; r <= kFar; ++r) {
                    // One found: nothing past the shell already looked at plus one can be nearer.
                    if (s.seat >= 0 && best <= static_cast<double>((r - 1) * kCell) * static_cast<double>((r - 1) * kCell)) break;
                    for (int x = -r; x <= r; ++x) {
                        for (int y = -r; y <= r; ++y) {
                            const bool shell = std::abs(x) == r || std::abs(y) == r;
                            for (int z = -r; z <= r; z += shell || r == 0 ? 1 : 2 * r) {
                                const auto c = cells.find(keyOf(at[0] + x, at[1] + y, at[2] + z));
                                if (c == cells.end()) continue;
                                for (const uint32_t q : c->second) look(q);
                            }
                        }
                    }
                }
                if (s.seat < 0) {
                    for (uint32_t q = 0; q < seats.size(); ++q) look(q);
                }
                ++(s.seat >= 0 ? bound : *lost);
            }
            for (uint32_t v = 0; v < n; ++v) {
                bool sim = false;
                for (int k = 0; k < 4; ++k) sim = sim || d.rawJoint[size_t{4} * v + k] < -1;
                if (!sim) continue;
                uint16_t j[16];
                float w[16];
                int m = 0;
                const auto add = [&](uint16_t joint, float weight) {
                    if (weight <= 0.0f) return;
                    for (int q = 0; q < m; ++q) {
                        if (j[q] == joint) {
                            w[q] += weight;
                            return;
                        }
                    }
                    j[m] = joint;
                    w[m++] = weight;
                };
                for (int k = 0; k < 4; ++k) {
                    const int raw = d.rawJoint[size_t{4} * v + k];
                    const float weight = d.weight[size_t{4} * v + k];
                    if (raw >= 0) add(d.joint[size_t{4} * v + k], weight);
                    if (raw >= -1) continue;
                    const int seat = particle[raw].seat;
                    if (seat < 0) {
                        add(0, weight);
                        continue;
                    }
                    const Seat& s = seats[static_cast<size_t>(seat)];
                    const Decoded& from = (*parts)[s.part];
                    for (int q = 0; q < 4; ++q) add(from.joint[size_t{4} * s.v + q], weight * from.weight[size_t{4} * s.v + q]);
                }
                for (int k = 0; k < 4; ++k) {  // the four strongest
                    int most = -1;
                    for (int q = 0; q < m; ++q) {
                        if (w[q] > 0.0f && (most < 0 || w[q] > w[most])) most = q;
                    }
                    d.joint[size_t{4} * v + k] = most >= 0 ? j[most] : 0;
                    d.weight[size_t{4} * v + k] = most >= 0 ? w[most] : 0.0f;
                    if (most >= 0) w[most] = 0.0f;
                }
            }
        }
        for (uint32_t v = 0; v < d.Vertices(); ++v) {
            float* w = &d.weight[size_t{4} * v];
            const float sum = w[0] + w[1] + w[2] + w[3];
            if (sum > 1.0e-6f) {
                for (int k = 0; k < 4; ++k) w[k] /= sum;
            } else {
                w[0] = 1.0f;
            }
        }
    }
    return bound;
}

// ---------------------------------------------------------------------- the interface: a cut comes in

// A vertex the cut made. `lane` as Decoded's (kLaneFrom: the part's own vertex whose bytes it starts from).
struct NewVertex {
    float position[3] = {};  // metres, bind space
    uint16_t joint[4] = {};
    float weight[4] = {1.0f, 0.0f, 0.0f, 0.0f};
    float lane[kLaneFloats] = {};
};

// One part after every cut so far: vertices [0, the part's own count) are its own, then `added`. Each living
// piece with triangles here has a list; an index may be in more than one piece's.
struct CutMesh {
    struct Piece {
        uint32_t id = 0;
        std::vector<uint32_t> index;  // three a triangle
    };
    std::vector<NewVertex> added;
    std::vector<Piece> pieces;
};

inline CutMesh Whole(const RawMesh& m, uint32_t id) {
    CutMesh c;
    c.pieces.push_back({id, {}});
    c.pieces[0].index.assign(m.index.begin(), m.index.end());
    return c;
}

// ---------------------------------------------------------------------- the palette's rows

// Each living piece's joints and where its block of rows starts. A piece's block does not move while it
// lives, so the parts a cut does not touch keep their meshes.
class RowTable {
public:
    struct Blk {
        uint32_t piece = 0;
        int32_t base = 0;
        std::vector<uint16_t> joint;  // ascending: row base + k is joint[k]
    };
    explicit RowTable(int32_t most = 4096) : most_(most) {}

    const std::vector<Blk>& blocks() const { return blocks_; }
    int32_t end() const { return end_; }  // rows to upload: [0, end)
    int32_t most() const { return most_; }

    // The pieces no longer there leave; a new piece may take their rows (Add).
    void Keep(const std::vector<uint32_t>& living) {
        blocks_.erase(std::remove_if(blocks_.begin(), blocks_.end(),
                                     [&](const Blk& b) { return std::find(living.begin(), living.end(), b.piece) == living.end(); }),
                      blocks_.end());
        end_ = 0;
        for (const Blk& b : blocks_) end_ = std::max(end_, b.base + static_cast<int32_t>(b.joint.size()));
    }
    // A new piece's block, its joints ascending with none twice. False when the palette is full.
    bool Add(uint32_t piece, std::vector<uint16_t> joint) {
        const int32_t n = static_cast<int32_t>(joint.size());
        if (n == 0 || Find(piece)) return false;
        // The first room between two blocks, or after the last (a body cut again and again leaves holes).
        std::vector<std::pair<int32_t, int32_t>> taken;
        for (const Blk& b : blocks_) taken.push_back({b.base, b.base + static_cast<int32_t>(b.joint.size())});
        std::sort(taken.begin(), taken.end());
        int32_t base = 0;
        for (const auto& t : taken) {
            if (t.first - base >= n) break;
            base = std::max(base, t.second);
        }
        if (base + n > most_) return false;
        blocks_.push_back({piece, base, std::move(joint)});
        end_ = std::max(end_, base + n);
        return true;
    }
    const Blk* Find(uint32_t piece) const {
        for (const Blk& b : blocks_) {
            if (b.piece == piece) return &b;
        }
        return nullptr;
    }
    // -1: not a joint of that piece.
    static int32_t Row(const Blk& b, uint16_t joint) {
        const auto it = std::lower_bound(b.joint.begin(), b.joint.end(), joint);
        return it != b.joint.end() && *it == joint ? b.base + static_cast<int32_t>(it - b.joint.begin()) : -1;
    }

private:
    std::vector<Blk> blocks_;
    int32_t most_ = 0, end_ = 0;
};

// The joints piece `id` uses over all the parts (ascending).
inline std::vector<uint16_t> JointsOf(uint32_t id, const std::vector<Decoded>& parts, const std::vector<CutMesh>& cuts) {
    std::vector<uint8_t> used(65536, 0);
    for (size_t i = 0; i < parts.size() && i < cuts.size(); ++i) {
        const uint32_t own = parts[i].Vertices();
        for (const CutMesh::Piece& p : cuts[i].pieces) {
            if (p.id != id) continue;
            for (const uint32_t v : p.index) {
                const uint16_t* j = v < own ? &parts[i].joint[size_t{4} * v] : cuts[i].added[v - own].joint;
                const float* w = v < own ? &parts[i].weight[size_t{4} * v] : cuts[i].added[v - own].weight;
                for (int k = 0; k < 4; ++k) {
                    if (w[k] > 0.0f) used[j[k]] = 1;
                }
            }
        }
    }
    std::vector<uint16_t> out;
    for (size_t j = 0; j < used.size(); ++j) {
        if (used[j]) out.push_back(static_cast<uint16_t>(j));
    }
    return out;
}

// ---------------------------------------------------------------------- the mesh for the game

struct Packed {
    std::vector<Stream> streams;  // as the source's
    std::vector<Block> blocks;
    std::vector<uint16_t> index;
    uint32_t vertices = 0;
    int clamped = 0;    // new vertices outside the part's 16-bit box, put on its side
    uint32_t added = 0; // vertices more than the source's
    size_t Bytes() const {
        size_t n = index.size() * 2;
        for (const Block& b : blocks) n += b.bytes.size();
        return n;
    }
};

// The part as cut, in the game's layout: every living piece's triangles, one after the other. A source vertex
// keeps its bytes but for its joints (and weights, when they were rebound); a vertex two pieces use is there
// twice. False (`why`): too many vertices, or a piece with no block of rows.
inline bool Pack(const RawMesh& m, const Decoded& d, const CutMesh& c, const RowTable& rows, Packed* out, const char** why) {
    const uint32_t own = m.vertices, all = own + static_cast<uint32_t>(c.added.size());
    out->streams = m.streams;
    out->blocks.clear();
    for (const Block& b : m.blocks) out->blocks.push_back({b.stride, 0, {}});
    out->index.clear();
    out->clamped = 0;
    std::vector<uint32_t> source;        // each output vertex's
    std::vector<uint32_t> owner;         // and its block of rows
    std::vector<uint32_t> to(all, 0), stamp(all, 0);
    uint32_t mark = 0;
    std::vector<const RowTable::Blk*> blk;
    for (const CutMesh::Piece& p : c.pieces) {
        if (p.index.empty()) continue;
        const RowTable::Blk* b = rows.Find(p.id);
        if (!b) return (*why = "a piece has no rows", false);
        blk.push_back(b);
        ++mark;
        for (const uint32_t v : p.index) {
            if (v >= all) return (*why = "an index past the vertices", false);
            if (stamp[v] != mark) {
                stamp[v] = mark;
                to[v] = static_cast<uint32_t>(source.size());
                source.push_back(v);
                owner.push_back(static_cast<uint32_t>(blk.size()) - 1);
            }
            if (to[v] >= kMostVertices) return (*why = "more vertices than 16-bit indices reach", false);
            out->index.push_back(static_cast<uint16_t>(to[v]));
        }
    }
    const uint32_t n = static_cast<uint32_t>(source.size());
    out->vertices = n;
    out->added = n > own ? n - own : 0;
    for (size_t b = 0; b < m.blocks.size(); ++b) {
        const uint32_t stride = m.blocks[b].stride;
        out->blocks[b].bytes.resize(static_cast<size_t>(n) * stride);
        uint8_t* to8 = out->blocks[b].bytes.data();
        const uint8_t* from8 = m.blocks[b].bytes.data();
        for (uint32_t i = 0; i < n; ++i) {
            uint32_t v = source[i];
            if (v >= own) {
                const float near_ = c.added[v - own].lane[kLaneFrom];
                v = near_ >= 0.0f && near_ < static_cast<float>(own) ? static_cast<uint32_t>(near_) : 0;
            }
            std::memcpy(to8 + static_cast<size_t>(i) * stride, from8 + static_cast<size_t>(v) * stride, stride);
        }
    }
    const auto at = [&](size_t stream, uint32_t i) {
        const Stream& s = out->streams[stream];
        Block& b = out->blocks[static_cast<size_t>(s.block)];
        return b.bytes.data() + static_cast<size_t>(i) * b.stride + s.offset;
    };
    for (uint32_t i = 0; i < n; ++i) {
        const uint32_t v = source[i];
        const NewVertex* a = v >= own ? &c.added[v - own] : nullptr;
        const uint16_t* j = a ? a->joint : &d.joint[size_t{4} * v];
        const float* w = a ? a->weight : &d.weight[size_t{4} * v];
        // Joints: the piece's rows, the strongest first (the shader gives it what the others leave).
        int order[4] = {0, 1, 2, 3};
        std::sort(order, order + 4, [&](int x, int y) { return w[x] != w[y] ? w[x] > w[y] : x < y; });
        const RowTable::Blk& b = *blk[owner[i]];
        const int32_t first = RowTable::Row(b, j[order[0]]);
        if (first < 0) return (*why = "a vertex's joint has no row in its piece", false);
        int16_t id[4] = {static_cast<int16_t>(first), 0, 0, 0};
        uint8_t q[4] = {0, 0, 0, 0};
        int left = 255;
        for (int k = 1; k < 4; ++k) {
            const int32_t row = w[order[k]] > 0.0f ? RowTable::Row(b, j[order[k]]) : -1;
            int u = row >= 0 ? static_cast<int>(std::lround(w[order[k]] * 255.0f)) : 0;
            u = std::clamp(u, 0, left);
            left -= u;
            q[k - 1] = static_cast<uint8_t>(u);
            id[k] = static_cast<int16_t>(row >= 0 && u > 0 ? row : first);
        }
        std::memcpy(at(static_cast<size_t>(m.skinFirst), i), id, 8);
        std::memcpy(at(static_cast<size_t>(m.skinFirst) + 1, i), q, 4);
        if (!a) continue;
        uint8_t* p = at(0, i);
        for (int k = 0; k < 3; ++k) {
            const float cm = a->position[k] * 100.0f;
            if (m.streams[0].format == kPos32) {
                detail::Put(p + 4 * k, cm);
                continue;
            }
            const float s = m.scale != 0.0f ? (cm - m.offset[k]) / m.scale * 32767.0f : 0.0f;
            const float in = std::isfinite(s) ? std::clamp(s, -32767.0f, 32767.0f) : 0.0f;
            if (std::fabs(in - s) > 1.0f) ++out->clamped;
            detail::Put(p + 2 * k, static_cast<int16_t>(std::lround(in)));
        }
        int units = 0;
        bool uv = false, colour = false;
        for (int s = 1; s < m.skinFirst; ++s) {
            const uint32_t f = m.streams[static_cast<size_t>(s)].format;
            uint8_t* to8 = at(static_cast<size_t>(s), i);
            if (f == kUnit10 && units < 3) {
                const float* l = a->lane + kLaneUnit + 3 * units++;
                const float len = std::sqrt(l[0] * l[0] + l[1] * l[1] + l[2] * l[2]);
                if (!(len > 1.0e-6f)) continue;  // the nearest vertex's
                uint32_t bits = detail::Get<uint32_t>(to8) & 0xC0000000u;
                for (int k = 0; k < 3; ++k) {
                    const float x = std::clamp(l[k] / len * 0.5f + 0.5f, 0.0f, 1.0f);
                    bits |= static_cast<uint32_t>(std::lround(x * 1023.0f)) << (10 * k);
                }
                detail::Put(to8, bits);
            } else if (f == kUvHalf && !uv) {
                uv = true;
                for (int k = 0; k < 2; ++k) detail::Put(to8 + 2 * k, detail::ToHalf(a->lane[kLaneUv + k]));
            } else if (f == kBytes4 && !colour) {
                colour = true;
                for (int k = 0; k < 4; ++k) {
                    to8[k] = static_cast<uint8_t>(std::lround(std::clamp(a->lane[kLaneColour + k], 0.0f, 1.0f) * 255.0f));
                }
            }
        }
    }
    return true;
}

// ---------------------------------------------------------------------- the interface: every frame

// A piece's rows this frame, asked on the game's bone worker: `out` gets `n` rows (12 floats each, cm, the
// WORLD's place, not the camera's) for `joint[0..n)`, each the joint's world matrix in that piece x its
// inverse bind. `his`: his skeleton's own rows this frame, absolute, `hisJoints` of them, for a piece that
// follows his body. False: the piece keeps its last rows. No locks, no allocation.
using PoseFn = bool (*)(void* context, uint32_t piece, const uint16_t* joint, int n, const float* his, int hisJoints,
                        float* out);

// Every block's rows into `now` (absolute, table.end() rows; what a block had is kept when its pose is not
// given). Returns the blocks that kept theirs.
inline int FillRows(const RowTable& table, PoseFn pose, void* context, const float* his, int hisJoints, float* now) {
    int kept = 0;
    for (const RowTable::Blk& b : table.blocks()) {
        float* at = now + static_cast<size_t>(b.base) * kRowFloats;
        const int n = static_cast<int>(b.joint.size());
        if (!pose || !pose(context, b.piece, b.joint.data(), n, his, hisJoints, at)) ++kept;
    }
    return kept;
}

// The absolute rows relative to the camera at `cam`, as the shaders read them. False: a value is not finite.
inline bool Relative(const float* rows, int32_t n, const float cam[3], float* out) {
    float sum = 0.0f;
    for (int32_t r = 0; r < n; ++r) {
        const float* a = rows + static_cast<size_t>(r) * kRowFloats;
        float* o = out + static_cast<size_t>(r) * kRowFloats;
        for (int i = 0; i < 3; ++i) {
            for (int k = 0; k < 3; ++k) o[i * 4 + k] = a[i * 4 + k];
            o[i * 4 + 3] = a[i * 4 + 3] - cam[i];
            sum += o[i * 4] + o[i * 4 + 1] + o[i * 4 + 2] + o[i * 4 + 3];
        }
    }
    return std::isfinite(sum);
}

// After a cut the new pieces' blocks are at new rows. Where each was drawn last frame is its parent's rows
// then: `last` (absolute) by the new table from the old one's, so the motion vectors do not jump at the cut.
// `parentOf(piece)`: the piece it was cut from; asked again for one that is new itself.
template <typename ParentOf>
void CarryRows(const RowTable& before, const float* old, const RowTable& after, ParentOf&& parentOf, float* last) {
    for (const RowTable::Blk& b : after.blocks()) {
        const RowTable::Blk* p = before.Find(b.piece);
        uint32_t up = b.piece;
        for (int k = 0; k < 64 && !p; ++k) p = before.Find(up = parentOf(up));
        for (size_t k = 0; k < b.joint.size(); ++k) {
            const int32_t from = p ? RowTable::Row(*p, b.joint[k]) : -1;
            float* to = last + (static_cast<size_t>(b.base) + k) * kRowFloats;
            if (from >= 0) std::memcpy(to, old + static_cast<size_t>(from) * kRowFloats, kRowBytes);
            else std::memset(to, 0, kRowBytes);  // cannot be: a child's joints are its parent's
        }
    }
}

}  // namespace tsv::slicedraw
