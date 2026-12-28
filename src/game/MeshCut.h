#pragma once

// Whole-body slicing, the geometry (docs/MESH-CUT.md; the owner, 2026-12-22: "complete mesh slicing ... allowing
// to bambo slice enemies into other little meshes"): a skinned triangle body split by a plane, and its pieces
// split again, and again.
//
//   Body body;  BuildBody(meshes, joints, options, &scratch, &body, &why);   // once a body, on a worker
//   CutReport r;  Cut(&body, pieceId, plane, palette, options, &scratch, &r); // each stroke, on a worker
//
//   - A BODY is several meshes (skin, armour, cloth, hair) in one bind space, each a pool of vertices that only
//     ever grows, plus one pool of our own for the cut faces (body.capMesh). A PIECE is a list of triangles into
//     those pools, so a cut uploads only the new vertices and the new pieces' indices; Extract() makes a piece's
//     mesh stand alone.
//   - The cut is made in the POSED space, exactly: a new vertex is put on the plane, on the posed edge, and its bind
//     place is solved back through its own blended matrix, so it is on the plane in this pose and skins like its
//     neighbours in the next.
//   - Vertices at one place (texture seams, submesh borders, two meshes meeting) are one WELD: every decision is
//     made once per weld, every shared edge split once, so there are no cracks.
//   - Closed cut lines are capped, holes and all (a constrained Delaunay triangulation on whole numbers); open
//     ones are left open, and the report says so, line by line.
//   - What is still one part stays one piece: triangles that share welds, then loose shells (a plate over the skin)
//     by where they touched in the bind pose. Two solid parts the blade separated never stay one piece.
//
// Metres, Z up or not (nothing here cares), column vectors: posed = M * bind. Counter-clockwise faces outwards.
// Pure: no Windows, D3D or game code (mesh_cut_selftest). Nothing here is thread-safe: a Body belongs to one thread
// at a time, each worker has its own Scratch. The same input gives the same output, bit for bit.

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstring>
#include <utility>
#include <vector>

// Windows' rpcndr.h makes `small` a type; out of the way for this file alone.
#pragma push_macro("small")
#undef small

namespace tsv::meshcut {

inline constexpr int kMaxInfluences = 8;
inline constexpr int kMaxLanes = 32;
inline constexpr uint32_t kNone = 0xFFFFFFFFu;

struct V3 {
    float x = 0.0f, y = 0.0f, z = 0.0f;
};
inline V3 operator+(V3 a, V3 b) { return {a.x + b.x, a.y + b.y, a.z + b.z}; }
inline V3 operator-(V3 a, V3 b) { return {a.x - b.x, a.y - b.y, a.z - b.z}; }
inline V3 operator*(V3 a, float s) { return {a.x * s, a.y * s, a.z * s}; }
inline float Dot(V3 a, V3 b) { return a.x * b.x + a.y * b.y + a.z * b.z; }
inline V3 Cross(V3 a, V3 b) { return {a.y * b.z - a.z * b.y, a.z * b.x - a.x * b.z, a.x * b.y - a.y * b.x}; }
inline float Len(V3 a) { return std::sqrt(Dot(a, a)); }
inline bool Finite(V3 a) { return std::isfinite(a.x) && std::isfinite(a.y) && std::isfinite(a.z); }

// A joint's matrix: posed = m * (bind, 1). The palette is pose x inverse(rest), as a skinning shader's.
struct M34 {
    float m[3][4] = {{1, 0, 0, 0}, {0, 1, 0, 0}, {0, 0, 1, 0}};
};

// What a new vertex gets from its edge's two ends.
enum class Rule : uint8_t {
    Lerp,       // UVs, colours, blend weights
    Direction,  // 3 lanes: lerped, then made unit length again (normals, tangents)
    Nearest,    // the nearer end's (a tangent's handedness, an index)
};
struct Lane {
    int count = 1;
    Rule rule = Rule::Lerp;
};

struct SubmeshView {
    uint32_t firstIndex = 0, indexCount = 0;
    uint32_t material = 0;  // the caller's own number, kept
};

// One of the body's meshes, as the caller has it. Strides in bytes.
struct MeshView {
    const void* positions = nullptr;  // float3, bind pose
    uint32_t positionStride = 12;
    uint32_t vertexCount = 0;
    const void* joints = nullptr;  // uint16 x influences
    uint32_t jointStride = 8;
    const void* weights = nullptr;  // float x influences (they need not sum to one)
    uint32_t weightStride = 16;
    int influences = 4;  // 1..8
    const void* attributes = nullptr;  // float x the lanes' counts
    uint32_t attributeStride = 0;
    const Lane* lanes = nullptr;
    int laneCount = 0;
    const void* indices = nullptr;
    int indexBytes = 2;  // 2 or 4
    uint32_t indexCount = 0;
    const SubmeshView* submeshes = nullptr;
    int submeshCount = 0;
    bool clockwise = false;  // its faces are clockwise seen from outside (stored turned; Extract turns them back)
};

struct Options {
    float snap = 1.0e-4f;        // a vertex this near the plane is on it (no sliver beside it)
    float weld = 1.0e-4f;        // vertices this near in the bind pose are one place
    float touch = 0.03f;         // a loose shell this near another in the bind pose rests on it
    float joinGap = 0.003f;      // cut lines whose ends are this near are one line
    float closeGap = 0.15f;      // the widest gap an almost closed line is closed across (a robe's front) ...
    float closeShare = 0.15f;    // ... and no more than this share of its length; a wide one only when the line is
                                 // a body's round outline and the way across meets none of it
    bool core = false;           // one face for a whole body, out to its outermost lines, whether each of them closes
                                 // or not (coat, shirt and trousers one inside the other): see Bodies. Off: only
                                 // what closes by itself is filled.
    float bridge = 0.025f;       // with `core`: an opening up to twice this wide is closed over (a coat's front); up to
                                 // four times, where the lines would else close nothing (a front and a back plate)
    float cell = 0.006f;         // and the spacing its outline is looked for with (it then runs along the lines)
    // With `core`: which part of the body a place in the plane (posed) is of. A face does not reach from one into
    // another (two thighs in one skirt: a face for each leg). Null: all one. See CutReport::capPart.
    uint32_t (*partAt)(void*, V3) = nullptr;
    // And whether it is in the body at all. The space between a skirt and the leg in it is not: where no line is within
    // `bridge` of it, the face ends at the leg. Null: whatever the lines go round is the body.
    bool (*inBody)(void*, V3) = nullptr;
    // How far it is outside what is flesh for certain (m; under 0: in it). There is a face there whatever the lines leave
    // open: a coat cut lengthwise has no shoulders to close it over. Null: nothing is certain.
    float (*fleshAt)(void*, V3) = nullptr;
    void* partArg = nullptr;     // for all three
    bool sides = false;          // the caller finds the pieces: one child above, one below, nothing put together,
                                 // dropped or measured
    float reach = 0.20f;         // a part no blade parted from the piece, too loose to touch it, still belongs to it
                                 // within this when they follow a joint in common
    float capSpacing = 0.03f;    // the widest spacing of the points inside a cap
    float lattice = 0.0f;        // over 0: those points lie on a square lattice of this (of its half or its quarter
                                 // in a small cap) in the plane's own metres (kCapU, kCapV)
    float crumbSize = 0.025f;    // a part whose longest side is under this is a crumb
    float crumbArea = 6.0e-4f;   // or whose surface is under this (m2)
    float litterArea = 0.015f;   // a loose sheet (no volume) under this that rests on nothing is dropped
    float sheet = 0.002f;        // the thickness an open sheet is given for its mass
    int influences = 0;          // the most joints a new vertex keeps: 0 = as its mesh has
    int maxPieces = 48;          // in one body
    uint32_t maxTriangles = 400000;  // in one body
    // Asked between the stages of a cut; true gives it up and leaves the body as it was (Status::Cancelled).
    bool (*cancelled)(void*) = nullptr;
    void* cancelledArg = nullptr;
};

struct Plane {
    V3 point;   // posed space
    V3 normal;  // need not be unit
};

enum class Status : uint8_t {
    Cut,            // done: the piece is gone, its children are in
    Missed,         // the plane does not cross the piece
    Grazed,         // one side would only be crumbs: nothing changed
    TooManyPieces,  // Options::maxPieces
    TooManyTriangles,
    BadInput,       // NaN, a palette too short, no such piece
    Cancelled,
};
inline const char* StatusName(Status s) {
    switch (s) {
        case Status::Cut: return "cut";
        case Status::Missed: return "missed";
        case Status::Grazed: return "grazed";
        case Status::TooManyPieces: return "too many pieces";
        case Status::TooManyTriangles: return "too many triangles";
        case Status::BadInput: return "bad input";
        case Status::Cancelled: return "cancelled";
    }
    return "?";
}

// What was done with a line the plane drew through the surface.
enum class Fate : uint8_t {
    Capped,       // closed, filled
    CappedGap,    // nearly closed (Options::closeGap): filled across the gap
    Hole,         // the inner border of a capped one
    Wrapper,      // closed, around another body part and with nothing between them: a sleeve, a collar; left open
    LeftOpen,     // does not close: a plate, a cloth, a hair card
    InsideOut,    // closed, but faces inwards with nothing around it (a lining alone); left open
    TooSmall,     // closed, under 0.1 cm2
    Failed,       // the triangulation gave up; left open
    Core,         // no line of the mesh: a body's face, out to its outermost lines (Options::core)
    Covered,      // a line, open or not, that such a face reaches: nothing to see beside it
};
inline constexpr int kFates = 10;
inline const char* FateName(Fate f) {
    static const char* const n[] = {"capped", "capped over a gap", "hole", "wrapper", "left open",
                                    "inside out", "too small", "failed", "body", "under a body's face"};
    return n[static_cast<int>(f)];
}

struct LoopReport {
    Fate fate = Fate::LeftOpen;
    uint32_t mesh = 0, material = 0;  // of its first edge
    int edges = 0;
    float length = 0.0f, area = 0.0f;  // m, m2 (signed: a hole's is negative)
    float gap = 0.0f;                  // m, from its end to its start (0: closed)
    int crossings = 0;                 // where the line crosses itself (a body folded into itself): the parts it goes
                                       // round the right way are filled, and the skin's edge there has a cap edge's
                                       // corner on it (no gap to see, but not closed by the book)
    V3 centre;                         // posed
};

struct Range {
    uint32_t mesh = 0, submesh = 0;
    uint32_t firstIndex = 0, indexCount = 0;  // in Piece::index
};

struct JointShare {
    uint16_t joint = 0;
    float share = 0.0f;  // of the piece's surface
    float kept = 0.0f;   // of the joint's own surface on the whole body: 1 = all of it is here
    V3 centre;           // of that surface, posed as at the cut
};

struct Piece {
    uint32_t id = 0, parent = kNone;
    int generation = 0;  // cuts since the whole body
    std::vector<uint32_t> index;  // three a triangle, into the range's mesh's vertices
    std::vector<Range> ranges;    // by mesh, then submesh; a cut face's are body.capMesh's
    // As posed at the cut that made it (BuildBody: the bind pose).
    V3 lo, hi;
    float area = 0.0f;       // m2, the caps too
    float volume = 0.0f;     // m3
    V3 centre;               // of mass, at one density
    float inertia[6] = {};   // xx yy zz xy xz yz about `centre`, for a density of 1 kg/m3
    bool exact = false;      // the surface is closed: the numbers are the solid's own. Else estimated (MassOf)
    std::vector<JointShare> joints;  // the largest first; under 0.2% left out
};

struct CutReport {
    Status status = Status::BadInput;
    const char* why = "";
    std::vector<LoopReport> loops;
    std::vector<uint32_t> above, below;  // the children's ids: on the normal's side, and on the other
    uint32_t capTriangles = 0;           // a side
    float capArea = 0.0f;                // a side, m2
    int merged = 0, dropped = 0;         // crumbs
    float droppedVolume = 0.0f, droppedArea = 0.0f;
    uint32_t newVertices = 0, newWelds = 0;
    int solved = 0, rigid = 0;  // new places solved through the blended matrix, or its strongest joint's alone
    // Of each vertex this cut added to body.capMesh: Options::partAt's part of the body's face it is in, kNone for
    // any other.
    std::vector<uint32_t> capPart;
};

// The lanes of the cut faces' own vertices (body.capMesh). Its submesh 0: flesh; 1: the edge of a thin shell (cloth
// or plate with a lining).
enum CapLane { kCapNormal = 0, kCapU = 3, kCapV = 4, kCapEdge = 5, kCapDepth = 6, kCapOwn = 7, kCapLanes = 13 };
//   normal: bind space, as every normal; U V: metres in the plane, one frame for the whole cut;
//   edge: metres from the cut's outline (0 on it); depth: edge over the deepest point's (0..1);
//   own: six for the caller to fill after the cut (kCapUnset in a new face): a later cut through the face lerps them.
inline constexpr float kCapUnset = -1.0e6f;
inline constexpr uint32_t kCapFlesh = 0, kCapShell = 1;

struct Mesh {
    int influences = 4, laneFloats = 0;
    std::vector<Lane> lanes;
    std::vector<float> position;   // 3 a vertex
    std::vector<uint16_t> joint;   // influences a vertex
    std::vector<float> weight;     // influences a vertex, sum 1
    std::vector<float> attribute;  // laneFloats a vertex
    std::vector<uint32_t> weld;    // the vertex's place
    std::vector<uint32_t> material;  // by submesh
    uint32_t sourceVertices = 0;     // the caller's own; those after it are new
    uint32_t firstSub = 0;           // its submeshes' first number in the whole body
    bool clockwise = false;
    uint32_t Vertices() const { return static_cast<uint32_t>(weld.size()); }
};

struct Weld {
    V3 p;  // bind
    uint16_t j[kMaxInfluences] = {};
    float w[kMaxInfluences] = {};
    int n = 0;
    float area = 0.0f;                  // its share of the surface around it
    uint32_t near_[2] = {kNone, kNone};  // the places of other shells it rests on
    uint8_t kin[2] = {0, 0};             // they follow a joint in common
};

struct Body {
    std::vector<Mesh> meshes;  // the caller's, in order, then capMesh
    uint32_t capMesh = 0;
    std::vector<Weld> welds;
    std::vector<Piece> pieces;  // the living ones, in no order that matters
    std::vector<float> jointArea;  // each joint's surface on the whole body
    uint32_t joints = 0, nextId = 0, subs = 0;
    int cuts = 0;
    int degenerate = 0;   // the input's triangles with no surface, left out
    int unweighted = 0;   // the input's vertices with no weight: joint 0's
    int shells = 0;       // the input's loose parts
    uint32_t Triangles() const {
        size_t n = 0;
        for (const Piece& p : pieces) n += p.index.size() / 3;
        return static_cast<uint32_t>(n);
    }
    const Piece* Find(uint32_t id) const {
        for (const Piece& p : pieces) {
            if (p.id == id) return &p;
        }
        return nullptr;
    }
};

// --- Small tools ------------------------------------------------------------------------------------------------

// The memory a list has taken, used or not.
template <typename T>
inline size_t Held(const std::vector<T>& v) {
    return v.capacity() * sizeof(T);
}
inline size_t Held(const Body& b) {
    size_t n = Held(b.meshes) + Held(b.welds) + Held(b.pieces) + Held(b.jointArea);
    for (const Mesh& m : b.meshes) {
        n += Held(m.lanes) + Held(m.position) + Held(m.joint) + Held(m.weight) + Held(m.attribute) + Held(m.weld) + Held(m.material);
    }
    for (const Piece& p : b.pieces) n += Held(p.index) + Held(p.ranges) + Held(p.joints);
    return n;
}

namespace detail {

struct D3 {
    double x = 0.0, y = 0.0, z = 0.0;
};

// A map from 64-bit keys to 32-bit values, emptied in no time between cuts.
class Map64 {
public:
    void Begin(size_t expect) {
        size_t want = 64;
        while (want < expect * 2) want *= 2;
        if (want > key_.size()) {
            key_.assign(want, 0);
            value_.assign(want, 0);
            stamp_.assign(want, 0);
            now_ = 0;
        }
        if (++now_ == 0) {
            std::fill(stamp_.begin(), stamp_.end(), 0u);
            now_ = 1;
        }
        size_ = 0;
    }
    // The key's value, made kNone when it is new. The pointer holds until the next call.
    uint32_t* At(uint64_t key) {
        if ((size_ + 1) * 2 > key_.size()) Grow();
        const size_t mask = key_.size() - 1;
        size_t i = Mix(key) & mask;
        while (stamp_[i] == now_) {
            if (key_[i] == key) return &value_[i];
            i = (i + 1) & mask;
        }
        stamp_[i] = now_;
        key_[i] = key;
        value_[i] = kNone;
        ++size_;
        return &value_[i];
    }
    uint32_t Find(uint64_t key) const {
        if (key_.empty()) return kNone;
        const size_t mask = key_.size() - 1;
        size_t i = Mix(key) & mask;
        while (stamp_[i] == now_) {
            if (key_[i] == key) return value_[i];
            i = (i + 1) & mask;
        }
        return kNone;
    }
    size_t Bytes() const { return Held(key_) + Held(value_) + Held(stamp_); }

private:
    static size_t Mix(uint64_t k) {
        k ^= k >> 33;
        k *= 0xff51afd7ed558ccdULL;
        k ^= k >> 33;
        k *= 0xc4ceb9fe1a85ec53ULL;
        k ^= k >> 33;
        return static_cast<size_t>(k);
    }
    void Grow() {
        std::vector<uint64_t> k;
        std::vector<uint32_t> v, s;
        k.swap(key_);
        v.swap(value_);
        s.swap(stamp_);
        const size_t want = std::max<size_t>(64, k.size() * 2);
        key_.assign(want, 0);
        value_.assign(want, 0);
        stamp_.assign(want, 0);
        const uint32_t was = now_;
        now_ = 1;
        size_ = 0;
        for (size_t i = 0; i < k.size(); ++i) {
            if (s[i] == was) *At(k[i]) = v[i];
        }
    }
    std::vector<uint64_t> key_;
    std::vector<uint32_t> value_, stamp_;
    uint32_t now_ = 0;
    size_t size_ = 0;
};

inline uint64_t Pair(uint32_t a, uint32_t b) { return (static_cast<uint64_t>(a) << 32) | b; }

// Union-find, the smaller number the root (so the answer does not depend on the order).
struct Sets {
    std::vector<uint32_t> up;
    void Reset(size_t n) {
        up.resize(n);
        for (size_t i = 0; i < n; ++i) up[i] = static_cast<uint32_t>(i);
    }
    uint32_t Add() {
        up.push_back(static_cast<uint32_t>(up.size()));
        return up.back();
    }
    uint32_t Find(uint32_t a) {
        while (up[a] != a) {
            up[a] = up[up[a]];
            a = up[a];
        }
        return a;
    }
    void Join(uint32_t a, uint32_t b) {
        a = Find(a);
        b = Find(b);
        if (a < b) up[b] = a;
        else up[a] = b;
    }
};

inline V3 ApplyPoint(const M34& a, V3 p) {
    return {a.m[0][0] * p.x + a.m[0][1] * p.y + a.m[0][2] * p.z + a.m[0][3],
            a.m[1][0] * p.x + a.m[1][1] * p.y + a.m[1][2] * p.z + a.m[1][3],
            a.m[2][0] * p.x + a.m[2][1] * p.y + a.m[2][2] * p.z + a.m[2][3]};
}

inline M34 Blend(const uint16_t* j, const float* w, int n, const M34* pal) {
    M34 r;
    for (auto& row : r.m) {
        for (float& v : row) v = 0.0f;
    }
    for (int k = 0; k < n; ++k) {
        const M34& a = pal[j[k]];
        for (int i = 0; i < 3; ++i) {
            for (int c = 0; c < 4; ++c) r.m[i][c] += w[k] * a.m[i][c];
        }
    }
    return r;
}

// The bind place that `a` puts at `posed`. False when `a` is close to flat (a joint twisted half round blends
// to nothing).
inline bool Unpose(const M34& a, V3 posed, V3* out) {
    const auto& m = a.m;
    const double c00 = static_cast<double>(m[1][1]) * m[2][2] - static_cast<double>(m[1][2]) * m[2][1];
    const double c01 = static_cast<double>(m[1][2]) * m[2][0] - static_cast<double>(m[1][0]) * m[2][2];
    const double c02 = static_cast<double>(m[1][0]) * m[2][1] - static_cast<double>(m[1][1]) * m[2][0];
    const double det = m[0][0] * c00 + m[0][1] * c01 + m[0][2] * c02;
    if (!(std::fabs(det) > 0.05)) return false;
    const double k = 1.0 / det;
    const double x = static_cast<double>(posed.x) - m[0][3], y = static_cast<double>(posed.y) - m[1][3],
                 z = static_cast<double>(posed.z) - m[2][3];
    const double i01 = static_cast<double>(m[0][2]) * m[2][1] - static_cast<double>(m[0][1]) * m[2][2];
    const double i02 = static_cast<double>(m[0][1]) * m[1][2] - static_cast<double>(m[0][2]) * m[1][1];
    const double i11 = static_cast<double>(m[0][0]) * m[2][2] - static_cast<double>(m[0][2]) * m[2][0];
    const double i12 = static_cast<double>(m[0][2]) * m[1][0] - static_cast<double>(m[0][0]) * m[1][2];
    const double i21 = static_cast<double>(m[0][1]) * m[2][0] - static_cast<double>(m[0][0]) * m[2][1];
    const double i22 = static_cast<double>(m[0][0]) * m[1][1] - static_cast<double>(m[0][1]) * m[1][0];
    out->x = static_cast<float>((c00 * x + i01 * y + i02 * z) * k);
    out->y = static_cast<float>((c01 * x + i11 * y + i12 * z) * k);
    out->z = static_cast<float>((c02 * x + i21 * y + i22 * z) * k);
    return Finite(*out);
}

// The `most` strongest joints of a list (repeats added together), their weights made to sum to one.
inline int Strongest(uint16_t* j, float* w, int n, int most) {
    int m = 0;
    for (int i = 0; i < n; ++i) {
        if (!(w[i] > 0.0f)) continue;
        int k = 0;
        while (k < m && j[k] != j[i]) ++k;
        if (k < m) {
            w[k] += w[i];
        } else {
            const uint16_t jj = j[i];
            const float ww = w[i];
            j[m] = jj;
            w[m] = ww;
            ++m;
        }
    }
    for (int i = 1; i < m; ++i) {  // by weight, then number
        const uint16_t jj = j[i];
        const float ww = w[i];
        int k = i;
        while (k > 0 && (w[k - 1] < ww || (w[k - 1] == ww && j[k - 1] > jj))) {
            j[k] = j[k - 1];
            w[k] = w[k - 1];
            --k;
        }
        j[k] = jj;
        w[k] = ww;
    }
    m = std::min(m, most);
    double s = 0.0;
    for (int i = 0; i < m; ++i) s += w[i];
    if (!(s > 0.0)) {
        j[0] = 0;
        w[0] = 1.0f;
        return 1;
    }
    for (int i = 0; i < m; ++i) w[i] = static_cast<float>(w[i] / s);
    return m;
}

// --- The constrained Delaunay triangulation of a cap --------------------------------------------------------------
//
// Points one by one (Lawson: the triangle around it split, edges flipped until Delaunay), then the outline's edges
// by flipping what crosses them (Sloan 1993); an edge that crosses another outline edge is split where they meet.
// Whole-number coordinates, so which side a point is on is never in doubt. Then each triangle's winding number,
// from outside inwards: over 0 is inside.

struct Pt {
    int64_t x = 0, y = 0;
};

class Cdt {
public:
    struct Tri {
        int v[3];
        int n[3];      // the neighbour across from v[i]
        int16_t w[3];  // the outline's passes along that edge, this triangle on their left
        bool c[3];     // an outline edge
    };
    std::vector<Pt> p;       // 0..2: the frame
    std::vector<Tri> t;
    std::vector<int> wind;

    void Begin() {
        p.clear();
        t.clear();
        of_.clear();
        const int64_t far_ = int64_t{1} << 28;
        p.push_back({-far_, -far_});
        p.push_back({far_, -far_});
        p.push_back({0, far_});
        of_.assign(3, 0);
        t.push_back({{0, 1, 2}, {-1, -1, -1}, {0, 0, 0}, {false, false, false}});
        last_ = 0;
        crossings = 0;
    }
    int crossings = 0;  // outline edges that crossed another

    static int64_t Orient(const Pt& a, const Pt& b, const Pt& c) {
        return (b.x - a.x) * (c.y - a.y) - (b.y - a.y) * (c.x - a.x);
    }

    // The point's number (the one already there when it is the same place), or -1.
    int Point(Pt q) {
        int at = Locate(q);
        if (at < 0) return -1;
        int edge = -1;
        for (int i = 0; i < 3; ++i) {
            const Pt& a = p[t[at].v[i]];
            if (a.x == q.x && a.y == q.y) return t[at].v[i];
        }
        for (int i = 0; i < 3; ++i) {
            if (Orient(p[t[at].v[(i + 1) % 3]], p[t[at].v[(i + 2) % 3]], q) == 0) edge = i;
        }
        const int id = static_cast<int>(p.size());
        p.push_back(q);
        of_.push_back(at);
        if (edge < 0) SplitTri(at, id);
        else if (!SplitEdge(at, edge, id)) return -1;
        Settle();
        return id;
    }

    // The outline's edge from a to b, passed `w` times (net). False when it could not be made.
    bool Edge(int a, int b, int w) {
        todo_.clear();
        todo_.push_back({a, b});
        int guard = 0;
        while (!todo_.empty()) {
            if (++guard > 4000) return false;
            const auto e = todo_.back();
            todo_.pop_back();
            if (e.first != e.second && !Straight(e.first, e.second, w)) return false;
        }
        return true;
    }

    bool Winding() {
        wind.assign(t.size(), INT32_MIN);
        stack_.clear();
        for (int i = 0; i < static_cast<int>(t.size()); ++i) {
            if (t[i].v[0] < 3 || t[i].v[1] < 3 || t[i].v[2] < 3) {
                wind[i] = 0;
                stack_.push_back(i);
            }
        }
        while (!stack_.empty()) {
            const int i = stack_.back();
            stack_.pop_back();
            for (int k = 0; k < 3; ++k) {
                const int o = t[i].n[k];
                if (o < 0 || wind[o] != INT32_MIN) continue;
                wind[o] = wind[i] - t[i].w[k];
                stack_.push_back(o);
            }
        }
        return true;
    }

private:
    std::vector<int> of_;  // a triangle of each point
    std::vector<int> stack_;
    std::vector<std::pair<int, int>> check_, todo_, cross_, fresh_;
    int last_ = 0;

    int Slot(int tri, int v) const { return t[tri].v[0] == v ? 0 : t[tri].v[1] == v ? 1 : 2; }
    int Across(int tri, int from) const { return t[tri].n[0] == from ? 0 : t[tri].n[1] == from ? 1 : 2; }
    void Point_(int tri) {
        for (int k = 0; k < 3; ++k) of_[t[tri].v[k]] = tri;
    }
    void Meet(int a, int was, int now) {
        if (a >= 0) t[a].n[Across(a, was)] = now;
    }

    int Locate(Pt q) {
        int at = last_ < static_cast<int>(t.size()) ? last_ : 0;
        for (int step = 0; step < 4 * static_cast<int>(t.size()) + 16; ++step) {
            int go = -1;
            for (int k = 0; k < 3 && go < 0; ++k) {
                const int i = (k + step) % 3;  // turning the first edge asked breaks a walk in circles
                if (Orient(p[t[at].v[(i + 1) % 3]], p[t[at].v[(i + 2) % 3]], q) < 0) go = i;
            }
            if (go < 0) return last_ = at;
            at = t[at].n[go];
            if (at < 0) return -1;
        }
        return -1;
    }

    void SplitTri(int a, int id) {
        const Tri o = t[a];
        const int b = static_cast<int>(t.size()), c = b + 1;
        // a: id, v1, v2 (across from v0); b: id, v2, v0; c: id, v0, v1.
        t[a] = {{id, o.v[1], o.v[2]}, {o.n[0], b, c}, {o.w[0], 0, 0}, {o.c[0], false, false}};
        t.push_back({{id, o.v[2], o.v[0]}, {o.n[1], c, a}, {o.w[1], 0, 0}, {o.c[1], false, false}});
        t.push_back({{id, o.v[0], o.v[1]}, {o.n[2], a, b}, {o.w[2], 0, 0}, {o.c[2], false, false}});
        Meet(o.n[1], a, b);
        Meet(o.n[2], a, c);
        Point_(a);
        Point_(b);
        Point_(c);
        check_.push_back({a, id});
        check_.push_back({b, id});
        check_.push_back({c, id});
    }

    // The edge across from t[a].v[i] split at `id` (on it, or beside it by the rounding).
    bool SplitEdge(int a, int i, int id) {
        const int o = t[a].n[i];
        if (o < 0) return false;
        const Tri A = t[a], B = t[o];
        const int j = Across(o, a);
        const int top = A.v[i], r = A.v[(i + 1) % 3], l = A.v[(i + 2) % 3], bot = B.v[j];
        // A: top r l; B: bot l r. Four: top r id, top id l, bot l id, bot id r, each the right way round.
        const Pt q = p[id];
        if (Orient(p[top], p[r], q) <= 0 || Orient(p[top], q, p[l]) <= 0 || Orient(p[bot], p[l], q) <= 0 ||
            Orient(p[bot], q, p[r]) <= 0) {
            return false;
        }
        const int a2 = static_cast<int>(t.size()), o2 = a2 + 1;
        const int nRight = A.n[(i + 2) % 3], nLeft = A.n[(i + 1) % 3];  // across from l: (top, r); from r: (l, top)
        const int mLeft = B.n[(j + 2) % 3], mRight = B.n[(j + 1) % 3];  // across from r: (bot, l); from l: (r, bot)
        const int16_t w = A.w[i], wR = A.w[(i + 2) % 3], wL = A.w[(i + 1) % 3], uL = B.w[(j + 2) % 3], uR = B.w[(j + 1) % 3];
        const bool c = A.c[i], cR = A.c[(i + 2) % 3], cL = A.c[(i + 1) % 3], dL = B.c[(j + 2) % 3], dR = B.c[(j + 1) % 3];
        const int16_t back = static_cast<int16_t>(-w);
        t[a] = {{top, r, id}, {o2, a2, nRight}, {w, 0, wR}, {c, false, cR}};
        t[o] = {{bot, l, id}, {a2, o2, mLeft}, {back, 0, uL}, {c, false, dL}};
        t.push_back({{top, id, l}, {o, nLeft, a}, {w, wL, 0}, {c, cL, false}});
        t.push_back({{bot, id, r}, {a, mRight, o}, {back, uR, 0}, {c, dR, false}});
        Meet(nLeft, a, a2);
        Meet(mRight, o, o2);
        Point_(a);
        Point_(o);
        Point_(a2);
        Point_(o2);
        // The outer edges are each across from `id`.
        for (int k : {a, o, a2, o2}) check_.push_back({k, id});
        return true;
    }

    // The edge across from t[a].v[i] turned: a gets (v, r, q), its neighbour (v, q, l). False when it cannot be.
    bool Flip(int a, int i) {
        const int o = t[a].n[i];
        if (o < 0 || t[a].c[i]) return false;
        const Tri A = t[a], B = t[o];
        const int j = Across(o, a);
        const int v = A.v[i], r = A.v[(i + 1) % 3], l = A.v[(i + 2) % 3], q = B.v[j];
        if (Orient(p[v], p[r], p[q]) <= 0 || Orient(p[v], p[q], p[l]) <= 0) return false;
        const int nR = (i + 2) % 3, nL = (i + 1) % 3;  // in A: across from l is (v, r); from r is (l, v)
        const int mL = (j + 2) % 3, mR = (j + 1) % 3;  // in B (q, l, r): across from r is (q, l); from l is (r, q)
        t[a] = {{v, r, q}, {B.n[mR], o, A.n[nR]}, {B.w[mR], 0, A.w[nR]}, {B.c[mR], false, A.c[nR]}};
        t[o] = {{v, q, l}, {B.n[mL], A.n[nL], a}, {B.w[mL], A.w[nL], 0}, {B.c[mL], A.c[nL], false}};
        Meet(B.n[mR], o, a);
        Meet(A.n[nL], a, o);
        Point_(a);
        Point_(o);
        return true;
    }

    bool InCircle(int a, int b, int c, int d) const {
        const double ax = static_cast<double>(p[a].x - p[d].x), ay = static_cast<double>(p[a].y - p[d].y);
        const double bx = static_cast<double>(p[b].x - p[d].x), by = static_cast<double>(p[b].y - p[d].y);
        const double cx = static_cast<double>(p[c].x - p[d].x), cy = static_cast<double>(p[c].y - p[d].y);
        const double al = ax * ax + ay * ay, bl = bx * bx + by * by, cl = cx * cx + cy * cy;
        const double x = al * (bx * cy - by * cx), y = bl * (ax * cy - ay * cx), z = cl * (ax * by - ay * bx);
        // Clearly inside only: a tie must not flip for ever.
        return x - y + z > 1.0e-9 * (std::fabs(x) + std::fabs(y) + std::fabs(z));
    }

    void Settle() {
        int guard = 0;
        while (!check_.empty() && ++guard < 100000) {
            const auto e = check_.back();
            check_.pop_back();
            const int a = e.first;
            if (t[a].v[0] != e.second && t[a].v[1] != e.second && t[a].v[2] != e.second) continue;
            const int i = Slot(a, e.second), o = t[a].n[i];
            if (o < 0 || t[a].c[i]) continue;
            const int q = t[o].v[Across(o, a)];
            if (!InCircle(t[a].v[0], t[a].v[1], t[a].v[2], q)) continue;
            if (Flip(a, i)) {
                check_.push_back({a, e.second});
                check_.push_back({o, e.second});
            }
        }
        check_.clear();
    }

    // The triangle with the edge a -> b (b after a, round it), or -1; `slot`: the corner across from it.
    int WithEdge(int a, int b, int* slot) const {
        const int first = of_[a];
        int at = first;
        for (int guard = 0; at >= 0 && guard < 100000; ++guard) {
            const int i = Slot(at, a);
            if (t[at].v[(i + 1) % 3] == b) {
                *slot = (i + 2) % 3;
                return at;
            }
            at = t[at].n[(i + 1) % 3];
            if (at == first) return -1;
        }
        // A corner of the frame: its triangles do not go all the way round. The rest of them, the other way.
        at = first;
        for (int guard = 0; at >= 0 && guard < 100000; ++guard) {
            const int i = Slot(at, a);
            if (t[at].v[(i + 1) % 3] == b) {
                *slot = (i + 2) % 3;
                return at;
            }
            at = t[at].n[(i + 2) % 3];
        }
        return -1;
    }

    void Mark(int tri, int slot, int w) {
        t[tri].c[slot] = true;
        t[tri].w[slot] = static_cast<int16_t>(t[tri].w[slot] + w);
        const int o = t[tri].n[slot];
        if (o >= 0) {
            const int j = Across(o, tri);
            t[o].c[j] = true;
            t[o].w[j] = static_cast<int16_t>(t[o].w[j] - w);
        }
    }

    bool Straight(int a, int b, int w) {
        int slot = 0;
        int e = WithEdge(a, b, &slot);
        if (e >= 0) return Mark(e, slot, w), true;
        // The triangle round a that the line leaves through.
        const Pt A = p[a], B = p[b];
        const int first = of_[a];
        int at = first, r = -1, l = -1;
        for (int guard = 0; guard < 100000; ++guard) {
            const int i = Slot(at, a), v1 = t[at].v[(i + 1) % 3], v2 = t[at].v[(i + 2) % 3];
            const int64_t o1 = Orient(A, p[v1], B), o2 = Orient(A, p[v2], B);
            if (o1 == 0 && (p[v1].x - A.x) * (B.x - A.x) + (p[v1].y - A.y) * (B.y - A.y) > 0) {
                todo_.push_back({v1, b});  // straight through a point
                todo_.push_back({a, v1});
                return true;
            }
            if (o1 > 0 && o2 < 0) {
                r = v1;
                l = v2;
                break;
            }
            at = t[at].n[(i + 1) % 3];
            if (at < 0 || at == first) return false;
        }
        if (r < 0) return false;
        cross_.clear();
        fresh_.clear();
        int to = b;
        for (int guard = 0;; ++guard) {
            if (guard > 100000) return false;
            const int i = 3 - Slot(at, r) - Slot(at, l);
            if (t[at].c[i]) return Crossing(at, i, r, l, a, b);
            cross_.push_back({r, l});
            const int o = t[at].n[i];
            if (o < 0) return false;
            const int v = t[o].v[Across(o, at)];
            at = o;
            if (v == b) break;
            const int64_t s = Orient(A, B, p[v]);
            if (s == 0) {
                to = v;
                break;
            }
            if (s > 0) l = v;
            else r = v;
        }
        // Flip until nothing crosses a -> to.
        const Pt T = p[to];
        size_t head = 0;
        for (int guard = 0; head < cross_.size(); ++guard) {
            if (guard > 200000) return false;
            const auto c = cross_[head++];
            int s = 0;
            const int x = WithEdge(c.first, c.second, &s);
            if (x < 0) return false;
            const int o = t[x].n[s];
            const int v = t[x].v[s], q = t[o].v[Across(o, x)];
            if (!Flip(x, s)) {
                cross_.push_back(c);
                continue;
            }
            const int64_t sv = Orient(A, T, p[v]), sq = Orient(A, T, p[q]);
            if (v != a && v != to && q != a && q != to && ((sv > 0 && sq < 0) || (sv < 0 && sq > 0))) {
                cross_.push_back(sv < 0 ? std::make_pair(v, q) : std::make_pair(q, v));
            } else {
                fresh_.push_back({v, q});
            }
        }
        e = WithEdge(a, to, &slot);
        if (e < 0) return false;
        Mark(e, slot, w);
        // The triangles the flips left, better shaped again.
        for (const auto& f : fresh_) {
            int s = 0;
            const int x = WithEdge(f.first, f.second, &s);
            if (x < 0 || t[x].c[s] || t[x].n[s] < 0) continue;
            const int o = t[x].n[s];
            if (InCircle(t[x].v[0], t[x].v[1], t[x].v[2], t[o].v[Across(o, x)])) Flip(x, s);
        }
        if (to != b) todo_.push_back({to, b});
        return true;
    }

    // a -> b meets the outline edge r - l: a point where they cross, on both.
    bool Crossing(int at, int slot, int r, int l, int a, int b) {
        if (++crossings > 200) return false;
        const Pt A = p[a], B = p[b], R = p[r], L = p[l];
        const double d1 = static_cast<double>(Orient(A, B, L)), d2 = static_cast<double>(Orient(A, B, R));
        const double u = d1 / (d1 - d2);  // from L to R
        Pt q{L.x + std::llround(u * static_cast<double>(R.x - L.x)), L.y + std::llround(u * static_cast<double>(R.y - L.y))};
        const bool atL = q.x == L.x && q.y == L.y, atR = q.x == R.x && q.y == R.y;
        int id;
        if (atL || atR) {
            id = atL ? l : r;
        } else {
            id = static_cast<int>(p.size());
            p.push_back(q);
            of_.push_back(at);
            if (!SplitEdge(at, slot, id)) {
                p.pop_back();
                of_.pop_back();
                id = u < 0.5 ? l : r;
            } else {
                Settle();
            }
        }
        if (id == a || id == b) return false;
        todo_.push_back({id, b});
        todo_.push_back({a, id});
        return true;
    }
};

}  // namespace detail

// --- A piece's mass ---------------------------------------------------------------------------------------------
//
// For a closed surface the integral of x_i n_j over it is volume x identity (the divergence theorem), so that matrix
// both measures a shell and says whether it is closed, with no search for its open edges. A closed one: the exact
// integrals over its triangles' tetrahedra. A body in open armour: a coarse grid whose cell is inside when it lies
// between the first and last surface along at least two of the three axes; sleeves and collars do not leak it.

namespace detail {

inline bool ClosedShell(const double m[3][3], double surface, double* volume) {
    const double v = (m[0][0] + m[1][1] + m[2][2]) / 3.0;
    *volume = v;
    if (!(v > 0.0) || !(surface > 0.0)) return false;
    double off = 0.0;
    for (int i = 0; i < 3; ++i) {
        for (int k = 0; k < 3; ++k) off = std::max(off, std::fabs(m[i][k] - (i == k ? v : 0.0)));
    }
    return off < 0.02 * v;
}

struct MassSum {
    double v = 0.0, x[3] = {}, xx[6] = {};  // second moments xx yy zz xy xz yz
    void Tetra(const D3& a, const D3& b, const D3& c) {  // with the origin
        const double d = a.x * (b.y * c.z - b.z * c.y) + a.y * (b.z * c.x - b.x * c.z) + a.z * (b.x * c.y - b.y * c.x);
        const double s[3] = {a.x + b.x + c.x, a.y + b.y + c.y, a.z + b.z + c.z};
        v += d / 6.0;
        for (int i = 0; i < 3; ++i) x[i] += d * s[i] / 24.0;
        const double A[3] = {a.x, a.y, a.z}, B[3] = {b.x, b.y, b.z}, C[3] = {c.x, c.y, c.z};
        static constexpr int I[6] = {0, 1, 2, 0, 0, 1}, J[6] = {0, 1, 2, 1, 2, 2};
        for (int k = 0; k < 6; ++k) {
            const int i = I[k], j = J[k];
            xx[k] += d * (s[i] * s[j] + A[i] * A[j] + B[i] * B[j] + C[i] * C[j]) / 120.0;
        }
    }
    void Mass(double m, const double p[3], double own) {  // a lump, `own`: its own second moment on each axis
        v += m;
        for (int i = 0; i < 3; ++i) x[i] += m * p[i];
        static constexpr int I[6] = {0, 1, 2, 0, 0, 1}, J[6] = {0, 1, 2, 1, 2, 2};
        for (int k = 0; k < 6; ++k) xx[k] += m * (p[I[k]] * p[J[k]] + (k < 3 ? own : 0.0));
    }
};

// One loose shell of a piece, summed.
struct ShellSum {
    double m[3][3] = {}, surface = 0.0;
    MassSum mass;
    double at[3] = {};
};

}  // namespace detail

// --- The scratch ------------------------------------------------------------------------------------------------

struct Scratch {
    struct Loop {
        uint32_t first = 0, count = 0;  // in loopEdge
        bool closed = false;
        uint32_t end = 0, start = 0;    // places, of an open one
        double area = 0.0, length = 0.0;
        float gap = 0.0f;
        uint32_t origin = 0;
        int parent = -1;  // a hole's, or the loop this one lies in
        Fate fate = Fate::LeftOpen;
        float lo[2], hi[2];
        int crossings = 0;
    };
    struct CEdge {
        uint32_t a, b, sub;
    };
    struct SideEdge {
        uint32_t lo, hi, sub;
        int8_t dir;  // +1: lo -> hi
        uint8_t side;
    };
    struct Shell {
        uint32_t origin = 0;
        double area = 0.0;  // of its places (the contacts' measure)
        double m[3][3] = {};  // the integral of x n over it: volume x identity when closed
        double surface = 0.0;
        bool capped = false, closed = false;
        uint32_t piece = kNone;
        float lo[3], hi[3];
        int triangles = 0;
    };
    struct Contact {
        uint32_t a, b;
        double ab = 0.0, ba = 0.0;
        float strength = 0.0f;
    };

    std::vector<uint32_t> localOf, localStamp;
    uint32_t stamp = 0;
    std::vector<uint32_t> global;
    std::vector<V3> posed;
    std::vector<float> dist;
    std::vector<int8_t> sign;
    std::vector<M34> palette;
    detail::Sets before, side[2];
    std::vector<uint32_t> tri[2], triSub[2];
    detail::Map64 edgeWeld, edgeVertex, contactOf, grid;
    std::vector<SideEdge> onPlane;
    std::vector<CEdge> contour, loopEdge;
    std::vector<uint32_t> outFirst, outEdge, degree;
    std::vector<uint8_t> used;
    std::vector<float> uv;  // 2 a local place
    std::vector<Loop> loops;
    std::vector<uint32_t> order;
    detail::Cdt cdt;
    std::vector<uint32_t> cdtPlace;
    std::vector<uint32_t> capVertex[2];
    std::vector<float> capEdge;
    std::vector<float> jointAcc;
    std::vector<uint32_t> jointHit;
    std::vector<uint32_t> shellOf[2];
    std::vector<Shell> shells[2];
    std::vector<Contact> contacts;
    std::vector<double> acc;
    std::vector<uint32_t> count, next;
    std::vector<uint8_t> flag;
    std::vector<float> depth[3];
    std::vector<detail::ShellSum> sums;
    std::vector<uint32_t> mark, subMesh, sumOf;
    std::vector<float> share;
    std::vector<uint64_t> touched;
    // Bodies': by cell of the plane.
    std::vector<float> wall, inside, field;
    std::vector<uint32_t> wallEdge, partOf;
    std::vector<uint8_t> state;

    // All of it but `cdt`'s, which is a cap's (a few KB).
    size_t Bytes() const {
        size_t n = Held(localOf) + Held(localStamp) + Held(global) + Held(posed) + Held(dist) + Held(sign) + Held(palette) +
                   Held(before.up) + Held(onPlane) + Held(contour) + Held(loopEdge) + Held(outFirst) + Held(outEdge) + Held(degree) +
                   Held(used) + Held(uv) + Held(loops) + Held(order) + Held(cdtPlace) + Held(capEdge) + Held(jointAcc) + Held(jointHit) +
                   Held(contacts) + Held(acc) + Held(count) + Held(next) + Held(flag) + Held(sums) + Held(mark) + Held(subMesh) +
                   Held(sumOf) + Held(share) + Held(touched) + Held(wall) + Held(inside) + Held(field) + Held(wallEdge) + Held(partOf) +
                   Held(state);
        for (int k = 0; k < 2; ++k) {
            n += Held(side[k].up) + Held(tri[k]) + Held(triSub[k]) + Held(capVertex[k]) + Held(shellOf[k]) + Held(shells[k]);
        }
        for (const auto& d : depth) n += Held(d);
        for (const detail::Map64* m : {&edgeWeld, &edgeVertex, &contactOf, &grid}) n += m->Bytes();
        return n;
    }
};

// --- The build --------------------------------------------------------------------------------------------------

namespace detail {

template <typename T>
inline T Read(const void* base, uint64_t at) {
    T v;
    std::memcpy(&v, static_cast<const uint8_t*>(base) + at, sizeof(T));
    return v;
}

inline uint64_t CellKey(int64_t x, int64_t y, int64_t z) {
    return (static_cast<uint64_t>(x & 0x1FFFFF) << 42) | (static_cast<uint64_t>(y & 0x1FFFFF) << 21) |
           static_cast<uint64_t>(z & 0x1FFFFF);
}

inline bool Kin(const Weld& a, const Weld& b) {
    float s = 0.0f;
    for (int i = 0; i < a.n; ++i) {
        for (int k = 0; k < b.n; ++k) {
            if (a.j[i] == b.j[k]) s += std::min(a.w[i], b.w[k]);
        }
    }
    return s > 0.1f;
}

// Where each place rests on another loose shell (Weld::near_): the nearest one, and the nearest of the largest
// shell in reach (a hair card's neighbours are cards; the head under them is what they hang on). One sample a
// centimetre and shell, so a dense face costs no more than a plain back.
inline void Touches(Body* body, const std::vector<uint32_t>& shell, const std::vector<double>& shellArea, float reach,
                    Scratch* s) {
    struct Sample {
        V3 p;
        uint32_t weld, next;
    };
    std::vector<Sample> samples;
    const float fine = 1.0f / 0.01f, cell = 1.0f / reach;
    s->edgeWeld.Begin(body->welds.size() * 2);
    s->grid.Begin(body->welds.size() / 4 + 64);
    const auto add = [&](V3 p, uint32_t w) {
        const uint64_t k = CellKey(static_cast<int64_t>(std::floor(p.x * fine)), static_cast<int64_t>(std::floor(p.y * fine)),
                                   static_cast<int64_t>(std::floor(p.z * fine)));
        uint32_t* have = s->edgeWeld.At(k ^ (static_cast<uint64_t>(shell[w]) * 0x9E3779B97F4A7C15ULL));
        if (*have != kNone) return;
        *have = w;
        uint32_t* head = s->grid.At(CellKey(static_cast<int64_t>(std::floor(p.x * cell)),
                                            static_cast<int64_t>(std::floor(p.y * cell)),
                                            static_cast<int64_t>(std::floor(p.z * cell))));
        samples.push_back({p, w, *head});
        *head = static_cast<uint32_t>(samples.size() - 1);
    };
    // The large shells first; of the small (a thousand hair cards on one head) a centimetre holds three, no more.
    const auto large = [&](uint32_t w) { return shellArea[shell[w]] > 2.0e-3; };
    s->contactOf.Begin(1024);
    for (uint32_t w = 0; w < body->welds.size(); ++w) {
        if (body->welds[w].area > 0.0f && large(w)) add(body->welds[w].p, w);
    }
    for (uint32_t w = 0; w < body->welds.size(); ++w) {
        if (!(body->welds[w].area > 0.0f) || large(w)) continue;
        const V3 p = body->welds[w].p;
        uint32_t* n = s->contactOf.At(CellKey(static_cast<int64_t>(std::floor(p.x * fine)), static_cast<int64_t>(std::floor(p.y * fine)),
                                              static_cast<int64_t>(std::floor(p.z * fine))));
        *n = *n == kNone ? 1 : *n + 1;
        if (*n <= 3) add(p, w);
    }
    // A large triangle's middle too (a plate of two triangles over a chest).
    for (const Piece& p : body->pieces) {
        for (const Range& r : p.ranges) {
            const Mesh& m = body->meshes[r.mesh];
            for (uint32_t i = 0; i < r.indexCount; i += 3) {
                const uint32_t w[3] = {m.weld[p.index[r.firstIndex + i]], m.weld[p.index[r.firstIndex + i + 1]],
                                       m.weld[p.index[r.firstIndex + i + 2]]};
                const V3 a = body->welds[w[0]].p, b = body->welds[w[1]].p, c = body->welds[w[2]].p;
                const float longest = std::sqrt(std::max({Dot(b - a, b - a), Dot(c - b, c - b), Dot(a - c, a - c)}));
                if (longest < 0.025f) continue;
                const int n = std::min(40, static_cast<int>(longest / 0.0125f) + 1);
                for (int u = 0; u <= n; ++u) {
                    for (int v = 0; u + v <= n; ++v) {
                        const float fu = static_cast<float>(u) / n, fv = static_cast<float>(v) / n, fw = 1.0f - fu - fv;
                        const int corner = fw >= fu && fw >= fv ? 0 : fu >= fv ? 1 : 2;
                        add(a * fw + b * fu + c * fv, w[corner]);
                    }
                }
            }
        }
    }
    for (uint32_t w = 0; w < body->welds.size(); ++w) {
        Weld& W = body->welds[w];
        const int64_t cx = static_cast<int64_t>(std::floor(W.p.x * cell)), cy = static_cast<int64_t>(std::floor(W.p.y * cell)),
                      cz = static_cast<int64_t>(std::floor(W.p.z * cell));
        float best = 1e30f, bestBig = 1e30f;
        double big = shellArea[shell[w]];
        for (int64_t z = cz - 1; z <= cz + 1; ++z) {
            for (int64_t y = cy - 1; y <= cy + 1; ++y) {
                for (int64_t x = cx - 1; x <= cx + 1; ++x) {
                    for (uint32_t i = s->grid.Find(CellKey(x, y, z)); i != kNone; i = samples[i].next) {
                        const uint32_t o = samples[i].weld;
                        if (shell[o] == shell[w]) continue;
                        const V3 d = samples[i].p - W.p;
                        const float dd = Dot(d, d);
                        if (dd > reach * reach) continue;
                        if (dd < best) {
                            best = dd;
                            W.near_[0] = o;
                        }
                        const double a = shellArea[shell[o]];
                        if (a > big || (a == big && W.near_[1] != kNone && dd < bestBig && shell[W.near_[1]] == shell[o])) {
                            big = a;
                            bestBig = dd;
                            W.near_[1] = o;
                        }
                    }
                }
            }
        }
        for (int k = 0; k < 2; ++k) W.kin[k] = W.near_[k] != kNone && Kin(W, body->welds[W.near_[k]]);
    }
}

void Measure(const Body& body, const V3* posedOf, const uint32_t* localOf, V3 origin, const Options& o, Sets* sets,
             Scratch* s, Piece* p);

}  // namespace detail

// The body from the caller's meshes: checked, copied, its places welded, its loose shells' touches found; one piece,
// the whole of it. False (`why`) on anything that is not a mesh, and `out` is then empty.
inline bool BuildBody(const MeshView* views, int count, uint32_t joints, const Options& o, Scratch* s, Body* out,
                      const char** why) {
    *out = Body{};
    const auto refuse = [&](const char* w) {
        *out = Body{};
        *why = w;
        return false;
    };
    if (!views || count < 1 || count > 256) return refuse("no meshes");
    if (joints < 1 || joints > 65535) return refuse("no joints");
    if (!(o.weld > 0.0f) || !(o.snap > 0.0f) || !(o.touch > 0.0f)) return refuse("the options are not usable");
    Body& b = *out;
    b.joints = joints;
    b.jointArea.assign(joints, 0.0f);
    Piece whole;
    const float cell = 1.0f / (4.0f * o.weld);
    size_t vertices = 0, indices = 0;
    for (int i = 0; i < count; ++i) {
        vertices += views[i].vertexCount;
        indices += views[i].indexCount;
    }
    if (indices / 3 > o.maxTriangles) return refuse("more triangles than the limit");
    if (vertices > 4u * static_cast<size_t>(o.maxTriangles)) return refuse("more vertices than the limit");
    b.welds.reserve(vertices + vertices / 4 + 1024);
    std::vector<uint32_t> nextWeld;
    nextWeld.reserve(vertices);
    s->grid.Begin(vertices);
    whole.index.reserve(indices);
    for (int i = 0; i < count; ++i) {
        const MeshView& v = views[i];
        if (!v.positions || !v.joints || !v.weights || !v.indices || v.vertexCount == 0 || v.indexCount == 0) {
            return refuse("a mesh has a stream missing");
        }
        if (v.influences < 1 || v.influences > kMaxInfluences) return refuse("a mesh has too many joints a vertex");
        if (v.indexBytes != 2 && v.indexBytes != 4) return refuse("a mesh's indices are neither 16 nor 32 bits");
        if (v.laneCount < 0 || (v.laneCount > 0 && (!v.lanes || !v.attributes))) return refuse("a mesh's lanes are missing");
        Mesh m;
        m.influences = v.influences;
        m.clockwise = v.clockwise;
        for (int k = 0; k < v.laneCount; ++k) {
            if (v.lanes[k].count < 1 || v.lanes[k].count > 16 || (v.lanes[k].rule == Rule::Direction && v.lanes[k].count != 3)) {
                return refuse("a lane is not usable");
            }
            m.lanes.push_back(v.lanes[k]);
            m.laneFloats += v.lanes[k].count;
        }
        if (m.laneFloats > kMaxLanes) return refuse("too many lanes");
        m.sourceVertices = v.vertexCount;
        m.firstSub = b.subs;
        const size_t room = v.vertexCount + v.vertexCount / 4 + 256;
        m.position.reserve(room * 3);
        m.joint.reserve(room * m.influences);
        m.weight.reserve(room * m.influences);
        m.attribute.reserve(room * m.laneFloats);
        m.weld.reserve(room);
        for (uint32_t k = 0; k < v.vertexCount; ++k) {
            const V3 p = detail::Read<V3>(v.positions, static_cast<uint64_t>(k) * v.positionStride);
            if (!Finite(p) || std::max({std::fabs(p.x), std::fabs(p.y), std::fabs(p.z)}) > 100.0f) {
                return refuse("a vertex is not a place within 100 m");
            }
            uint16_t j[kMaxInfluences] = {};
            float w[kMaxInfluences] = {};
            double sum = 0.0;
            for (int q = 0; q < v.influences; ++q) {
                j[q] = detail::Read<uint16_t>(v.joints, static_cast<uint64_t>(k) * v.jointStride + 2u * q);
                w[q] = detail::Read<float>(v.weights, static_cast<uint64_t>(k) * v.weightStride + 4u * q);
                if (!std::isfinite(w[q]) || w[q] < -0.01f || w[q] > 1.0e6f) return refuse("a weight is not a weight");
                w[q] = std::max(0.0f, w[q]);
                if (w[q] > 0.0f && j[q] >= joints) return refuse("a vertex follows a joint past the last");
                sum += w[q];
            }
            if (!(sum > 0.0)) ++b.unweighted;
            const int n = detail::Strongest(j, w, v.influences, v.influences);
            for (int q = n; q < v.influences; ++q) {
                j[q] = 0;
                w[q] = 0.0f;
            }
            m.position.insert(m.position.end(), {p.x, p.y, p.z});
            m.joint.insert(m.joint.end(), j, j + v.influences);
            m.weight.insert(m.weight.end(), w, w + v.influences);
            for (int q = 0; q < m.laneFloats; ++q) {
                const float a = detail::Read<float>(v.attributes, static_cast<uint64_t>(k) * v.attributeStride + 4u * q);
                if (!std::isfinite(a)) return refuse("an attribute is not a number");
                m.attribute.push_back(a);
            }
            // Its place: an earlier vertex within the weld distance that follows about the same joints.
            const float gx = p.x * cell, gy = p.y * cell, gz = p.z * cell;
            const int64_t ix = static_cast<int64_t>(std::floor(gx)), iy = static_cast<int64_t>(std::floor(gy)),
                          iz = static_cast<int64_t>(std::floor(gz));
            const int64_t dx = gx - ix < 0.5f ? -1 : 1, dy = gy - iy < 0.5f ? -1 : 1, dz = gz - iz < 0.5f ? -1 : 1;
            uint32_t at = kNone;
            for (int c = 0; c < 8 && at == kNone; ++c) {
                const uint64_t key = detail::CellKey(ix + (c & 1 ? dx : 0), iy + (c & 2 ? dy : 0), iz + (c & 4 ? dz : 0));
                for (uint32_t q = s->grid.Find(key); q != kNone; q = nextWeld[q]) {
                    const Weld& W = b.welds[q];
                    const V3 d = W.p - p;
                    if (Dot(d, d) > o.weld * o.weld) continue;
                    float common = 0.0f;
                    for (int e = 0; e < W.n; ++e) {
                        for (int f = 0; f < n; ++f) common += W.j[e] == j[f] ? std::min(W.w[e], w[f]) : 0.0f;
                    }
                    if (common < 0.9f) continue;
                    at = q;
                    break;
                }
            }
            if (at == kNone) {
                Weld W;
                W.p = p;
                W.n = n;
                for (int q = 0; q < n; ++q) {
                    W.j[q] = j[q];
                    W.w[q] = w[q];
                }
                at = static_cast<uint32_t>(b.welds.size());
                b.welds.push_back(W);
                uint32_t* head = s->grid.At(detail::CellKey(ix, iy, iz));
                nextWeld.push_back(*head);
                *head = at;
            }
            m.weld.push_back(at);
        }
        // Its triangles, submesh by submesh; one with two corners at one place has no surface.
        SubmeshView all{0, v.indexCount, 0};
        const SubmeshView* subs = v.submeshCount > 0 ? v.submeshes : &all;
        const int subCount = v.submeshCount > 0 ? v.submeshCount : 1;
        if (!subs || subCount > 4096) return refuse("a mesh's submeshes are missing");
        for (int q = 0; q < subCount; ++q) {
            const SubmeshView& u = subs[q];
            if (u.firstIndex > v.indexCount || u.indexCount > v.indexCount - u.firstIndex || u.indexCount % 3) {
                return refuse("a submesh runs past the indices");
            }
            Range r{static_cast<uint32_t>(i), static_cast<uint32_t>(q), static_cast<uint32_t>(whole.index.size()), 0};
            for (uint32_t k = 0; k < u.indexCount; k += 3) {
                uint32_t t[3];
                for (int e = 0; e < 3; ++e) {
                    const uint64_t n = static_cast<uint64_t>(u.firstIndex) + k + e;
                    t[e] = v.indexBytes == 2 ? detail::Read<uint16_t>(v.indices, n * 2) : detail::Read<uint32_t>(v.indices, n * 4);
                    if (t[e] >= v.vertexCount) return refuse("an index points past the vertices");
                }
                if (v.clockwise) std::swap(t[1], t[2]);
                const uint32_t w0 = m.weld[t[0]], w1 = m.weld[t[1]], w2 = m.weld[t[2]];
                if (w0 == w1 || w1 == w2 || w2 == w0) {
                    ++b.degenerate;
                    continue;
                }
                whole.index.insert(whole.index.end(), t, t + 3);
                const float a = 0.5f * Len(Cross(b.welds[w1].p - b.welds[w0].p, b.welds[w2].p - b.welds[w0].p)) / 3.0f;
                for (uint32_t w : {w0, w1, w2}) {
                    b.welds[w].area += a;
                    for (int e = 0; e < b.welds[w].n; ++e) b.jointArea[b.welds[w].j[e]] += a * b.welds[w].w[e];
                }
            }
            r.indexCount = static_cast<uint32_t>(whole.index.size()) - r.firstIndex;
            if (r.indexCount) whole.ranges.push_back(r);
            m.material.push_back(u.material);
        }
        b.subs += static_cast<uint32_t>(subCount);
        b.meshes.push_back(std::move(m));
    }
    if (whole.index.empty()) return refuse("no triangle has a surface");
    Mesh cap;
    cap.influences = o.influences > 0 ? std::min(o.influences, kMaxInfluences) : 4;
    cap.laneFloats = kCapLanes;
    cap.lanes = {{3, Rule::Direction}, {2, Rule::Lerp}, {2, Rule::Lerp}, {6, Rule::Lerp}};
    cap.material = {kCapFlesh, kCapShell};
    cap.firstSub = b.subs;
    b.capMesh = static_cast<uint32_t>(b.meshes.size());
    b.subs += 2;
    b.meshes.push_back(std::move(cap));
    b.pieces.push_back(std::move(whole));
    Piece& p = b.pieces.back();
    p.id = b.nextId++;
    // The loose shells, and what they rest on.
    s->before.Reset(b.welds.size());
    for (const Range& r : p.ranges) {
        const Mesh& m = b.meshes[r.mesh];
        for (uint32_t k = 0; k < r.indexCount; k += 3) {
            const uint32_t w0 = m.weld[p.index[r.firstIndex + k]];
            s->before.Join(w0, m.weld[p.index[r.firstIndex + k + 1]]);
            s->before.Join(w0, m.weld[p.index[r.firstIndex + k + 2]]);
        }
    }
    std::vector<uint32_t> shell(b.welds.size());
    std::vector<double> shellArea(b.welds.size(), 0.0);
    for (uint32_t w = 0; w < b.welds.size(); ++w) {
        shell[w] = s->before.Find(w);
        shellArea[shell[w]] += b.welds[w].area;
        b.shells += shell[w] == w && b.welds[w].area > 0.0f;
    }
    *why = "";
    if (o.sides) return true;  // which shell rests on which, and what the whole weighs, is not asked then
    detail::Touches(&b, shell, shellArea, o.touch, s);
    // Its numbers, in the bind pose.
    s->posed.resize(b.welds.size());
    for (size_t w = 0; w < b.welds.size(); ++w) s->posed[w] = b.welds[w].p;
    detail::Measure(b, s->posed.data(), nullptr, V3{}, o, &s->before, s, &p);
    *why = "";
    return true;
}

// --- Measuring a piece -------------------------------------------------------------------------------------------

namespace detail {

// Bounds, surface, mass and joints of a piece. posedOf[localOf[weld]] (or posedOf[weld]) is each place, less `origin`.
inline void Measure(const Body& body, const V3* posedOf, const uint32_t* localOf, V3 origin, const Options& o,
                    Sets* sets, Scratch* s, Piece* p) {
    const auto place = [&](uint32_t weld) { return posedOf[localOf ? localOf[weld] : weld]; };
    float lo[3] = {1e30f, 1e30f, 1e30f}, hi[3] = {-1e30f, -1e30f, -1e30f};
    s->jointAcc.assign(static_cast<size_t>(body.joints) * 4, 0.0f);
    s->jointHit.clear();
    // By place: its shell's number in `sums` (at the shell's root), and its share of the skin.
    const size_t places = sets->up.size();
    s->sumOf.assign(places, kNone);
    s->share.assign(places, 0.0f);
    s->touched.clear();
    double surface = 0.0, skin = 0.0;
    // First the box: the integrals are taken about its middle.
    for (const Range& r : p->ranges) {
        const Mesh& m = body.meshes[r.mesh];
        for (uint32_t i = 0; i < r.indexCount; ++i) {
            const V3 q = place(m.weld[p->index[r.firstIndex + i]]);
            const float c[3] = {q.x, q.y, q.z};
            for (int k = 0; k < 3; ++k) {
                lo[k] = std::min(lo[k], c[k]);
                hi[k] = std::max(hi[k], c[k]);
            }
        }
    }
    const V3 mid{0.5f * (lo[0] + hi[0]), 0.5f * (lo[1] + hi[1]), 0.5f * (lo[2] + hi[2])};
    // Shell by shell: `sets` joins the localOf numbers (or the welds) of each.
    std::vector<ShellSum>& sums = s->sums;
    sums.clear();
    for (const Range& r : p->ranges) {
        const Mesh& m = body.meshes[r.mesh];
        const bool cap = r.mesh == body.capMesh;
        for (uint32_t i = 0; i < r.indexCount; i += 3) {
            uint32_t w[3], l[3];
            V3 q[3];
            for (int k = 0; k < 3; ++k) {
                w[k] = m.weld[p->index[r.firstIndex + i + k]];
                l[k] = localOf ? localOf[w[k]] : w[k];
                q[k] = posedOf[l[k]] - mid;
            }
            const V3 n = Cross(q[1] - q[0], q[2] - q[0]) * 0.5f;
            const float a = Len(n);
            surface += a;
            uint32_t* at = &s->sumOf[sets->Find(l[0])];
            if (*at == kNone) {
                *at = static_cast<uint32_t>(sums.size());
                sums.emplace_back();
            }
            ShellSum& S = sums[*at];
            S.surface += a;
            const double c[3] = {(static_cast<double>(q[0].x) + q[1].x + q[2].x) / 3.0, (static_cast<double>(q[0].y) + q[1].y + q[2].y) / 3.0,
                                 (static_cast<double>(q[0].z) + q[1].z + q[2].z) / 3.0};
            const double nn[3] = {n.x, n.y, n.z};
            for (int e = 0; e < 3; ++e) {
                S.at[e] += c[e] * a;
                for (int f = 0; f < 3; ++f) S.m[e][f] += c[e] * nn[f];
            }
            S.mass.Tetra({q[0].x, q[0].y, q[0].z}, {q[1].x, q[1].y, q[1].z}, {q[2].x, q[2].y, q[2].z});
            if (cap) continue;
            const float share = a / 3.0f;
            if (!(share > 0.0f)) continue;
            skin += a;
            for (int k = 0; k < 3; ++k) {
                if (s->share[l[k]] == 0.0f) s->touched.push_back(Pair(w[k], l[k]));
                s->share[l[k]] += share;
            }
        }
    }
    for (uint64_t t : s->touched) {
        const Weld& W = body.welds[static_cast<uint32_t>(t >> 32)];
        const uint32_t l = static_cast<uint32_t>(t);
        const V3 q = posedOf[l] - mid;
        for (int e = 0; e < W.n; ++e) {
            const float f = s->share[l] * W.w[e];
            if (!(f > 0.0f)) continue;
            float* acc = &s->jointAcc[static_cast<size_t>(W.j[e]) * 4];
            if (acc[0] == 0.0f) s->jointHit.push_back(W.j[e]);
            acc[0] += f;
            acc[1] += f * q.x;
            acc[2] += f * q.y;
            acc[3] += f * q.z;
        }
    }
    p->area = static_cast<float>(surface);
    // Mass: the closed shells' own; the open ones as sheets, unless they are most of the surface.
    MassSum sum;
    double closed = 0.0, openSurface = 0.0;
    for (ShellSum& S : sums) {
        double v = 0.0;
        if (ClosedShell(S.m, S.surface, &v)) {
            closed += v;
            sum.v += S.mass.v;
            for (int k = 0; k < 3; ++k) sum.x[k] += S.mass.x[k];
            for (int k = 0; k < 6; ++k) sum.xx[k] += S.mass.xx[k];
        } else if (S.surface > 0.0) {
            openSurface += S.surface;
            const double at[3] = {S.at[0] / S.surface, S.at[1] / S.surface, S.at[2] / S.surface};
            sum.Mass(S.surface * o.sheet, at, S.surface / 12.0);
        }
    }
    p->exact = openSurface < 1.0e-3 * surface;
    if (openSurface > 0.6 * surface || (openSurface > 0.15 * surface && closed < 1.0e-3)) {
        const float side = std::max({hi[0] - lo[0], hi[1] - lo[1], hi[2] - lo[2]});
        const float cell = std::max(0.008f, side / 44.0f);
        int n[3];
        for (int k = 0; k < 3; ++k) n[k] = std::max(1, static_cast<int>(std::ceil((hi[k] - lo[k]) / cell)));
        static constexpr int U[3] = {1, 0, 0}, V[3] = {2, 2, 1};
        for (int k = 0; k < 3; ++k) {
            s->depth[k].assign(static_cast<size_t>(n[U[k]]) * n[V[k]] * 2, 1e30f);
        }
        const auto mark = [&](V3 q) {
            const float c[3] = {q.x - lo[0], q.y - lo[1], q.z - lo[2]};
            int g[3];
            for (int k = 0; k < 3; ++k) g[k] = std::clamp(static_cast<int>(c[k] / cell), 0, n[k] - 1);
            for (int k = 0; k < 3; ++k) {
                float* d = &s->depth[k][(static_cast<size_t>(g[V[k]]) * n[U[k]] + g[U[k]]) * 2];
                d[0] = std::min(d[0], c[k]);
                d[1] = std::min(d[1], -c[k]);
            }
        };
        for (const Range& r : p->ranges) {
            const Mesh& m = body.meshes[r.mesh];
            for (uint32_t i = 0; i < r.indexCount; i += 3) {
                const V3 a = place(m.weld[p->index[r.firstIndex + i]]), b = place(m.weld[p->index[r.firstIndex + i + 1]]),
                         c = place(m.weld[p->index[r.firstIndex + i + 2]]);
                const float longest = std::sqrt(std::max({Dot(b - a, b - a), Dot(c - b, c - b), Dot(a - c, a - c)}));
                if (longest < 0.7f * cell) {
                    mark((a + b + c) * (1.0f / 3.0f));
                    continue;
                }
                const int k = std::min(64, static_cast<int>(longest / (0.7f * cell)) + 1);
                for (int u = 0; u <= k; ++u) {
                    for (int v = 0; u + v <= k; ++v) {
                        const float fu = static_cast<float>(u) / k, fv = static_cast<float>(v) / k;
                        mark(a * (1.0f - fu - fv) + b * fu + c * fv);
                    }
                }
            }
        }
        MassSum grid, deep;
        const double cellV = static_cast<double>(cell) * cell * cell;
        for (int z = 0; z < n[2]; ++z) {
            for (int y = 0; y < n[1]; ++y) {
                for (int x = 0; x < n[0]; ++x) {
                    const float c[3] = {(x + 0.5f) * cell, (y + 0.5f) * cell, (z + 0.5f) * cell};
                    const float* dx = &s->depth[0][(static_cast<size_t>(z) * n[1] + y) * 2];
                    const float* dy = &s->depth[1][(static_cast<size_t>(z) * n[0] + x) * 2];
                    const float* dz = &s->depth[2][(static_cast<size_t>(y) * n[0] + x) * 2];
                    const int votes = (c[0] >= dx[0] && c[0] <= -dx[1]) + (c[1] >= dy[0] && c[1] <= -dy[1]) +
                                      (c[2] >= dz[0] && c[2] <= -dz[1]);
                    if (votes < 2) continue;
                    const double at[3] = {c[0] + lo[0] - mid.x, c[1] + lo[1] - mid.y, c[2] + lo[2] - mid.z};
                    grid.Mass(cellV, at, static_cast<double>(cell) * cell / 12.0);
                    if (votes == 3) deep.Mass(cellV, at, static_cast<double>(cell) * cell / 12.0);
                }
            }
        }
        // Between the surfaces on all three axes where that is most of it (an arm bent beside the body adds none), and
        // on two where it is not (a body open at the neck and the waist).
        if (deep.v > 0.5 * grid.v) grid = deep;
        if (grid.v > 2.0 * closed && grid.v > sum.v) sum = grid;
    }
    if (!(sum.v > 1.0e-12)) sum.v = 1.0e-12;
    p->volume = static_cast<float>(sum.v);
    double c[3];
    for (int k = 0; k < 3; ++k) c[k] = sum.x[k] / sum.v;
    const double sx = sum.xx[0] - sum.v * c[0] * c[0], sy = sum.xx[1] - sum.v * c[1] * c[1], sz = sum.xx[2] - sum.v * c[2] * c[2];
    p->inertia[0] = static_cast<float>(sy + sz);
    p->inertia[1] = static_cast<float>(sx + sz);
    p->inertia[2] = static_cast<float>(sx + sy);
    p->inertia[3] = static_cast<float>(-(sum.xx[3] - sum.v * c[0] * c[1]));
    p->inertia[4] = static_cast<float>(-(sum.xx[4] - sum.v * c[0] * c[2]));
    p->inertia[5] = static_cast<float>(-(sum.xx[5] - sum.v * c[1] * c[2]));
    p->centre = V3{static_cast<float>(c[0]), static_cast<float>(c[1]), static_cast<float>(c[2])} + mid + origin;
    p->lo = V3{lo[0], lo[1], lo[2]} + origin;
    p->hi = V3{hi[0], hi[1], hi[2]} + origin;
    p->joints.clear();
    std::sort(s->jointHit.begin(), s->jointHit.end());
    for (uint32_t j : s->jointHit) {
        const float* a = &s->jointAcc[static_cast<size_t>(j) * 4];
        if (!(a[0] > 0.002 * skin)) continue;
        JointShare q;
        q.joint = static_cast<uint16_t>(j);
        q.share = static_cast<float>(a[0] / skin);
        q.kept = body.jointArea[j] > 0.0f ? std::min(1.0f, a[0] / body.jointArea[j]) : 1.0f;
        q.centre = V3{a[1] / a[0], a[2] / a[0], a[3] / a[0]} + mid + origin;
        p->joints.push_back(q);
    }
    std::stable_sort(p->joints.begin(), p->joints.end(), [](const JointShare& a, const JointShare& b) { return a.share > b.share; });
}

}  // namespace detail

// --- The cut ----------------------------------------------------------------------------------------------------

namespace detail {

class Cutter {
public:
    Cutter(Body* b, const Options& o, Scratch* s, CutReport* r) : b_(*b), o_(o), s_(*s), r_(*r) {}

    Status Run(uint32_t id, const Plane& plane, const M34* palette, uint32_t joints) {
        size_t at = 0;
        while (at < b_.pieces.size() && b_.pieces[at].id != id) ++at;
        if (at == b_.pieces.size()) return Say(Status::BadInput, "no such piece");
        const float l = Len(plane.normal);
        if (!Finite(plane.point) || !Finite(plane.normal) || !(l > 1.0e-6f) || !std::isfinite(l)) {
            return Say(Status::BadInput, "the plane is not a plane");
        }
        if (!palette || joints < b_.joints) return Say(Status::BadInput, "the palette is short of joints");
        n_ = plane.normal * (1.0f / l);
        at_ = plane.point;
        // The palette about the plane's point: the sums below stay small wherever in the world he lies.
        s_.palette.assign(palette, palette + b_.joints);
        for (M34& m : s_.palette) {
            for (const auto& row : m.m) {
                for (float v : row) {
                    if (!std::isfinite(v)) return Say(Status::BadInput, "the palette has a number that is not one");
                }
            }
            m.m[0][3] -= at_.x;
            m.m[1][3] -= at_.y;
            m.m[2][3] -= at_.z;
        }
        const V3 a = std::fabs(n_.x) < 0.57f ? V3{1, 0, 0} : std::fabs(n_.y) < 0.57f ? V3{0, 1, 0} : V3{0, 0, 1};
        u_ = Cross(a, n_);
        u_ = u_ * (1.0f / Len(u_));
        v_ = Cross(n_, u_);
        Piece& piece = b_.pieces[at];
        if (!Places(piece)) return Say(Status::Missed, "the plane does not cross the piece");
        // From here vertices are added: a refusal takes them back.
        const size_t welds = b_.welds.size();
        firstNew_ = static_cast<uint32_t>(welds);
        std::vector<uint32_t>& had = s_.mark;
        had.clear();
        for (const Mesh& m : b_.meshes) had.push_back(m.Vertices());
        firstCap_ = had[b_.capMesh];
        Status st = Split(piece);
        if (st == Status::Cut) st = Contour();
        if (st == Status::Cut) st = Caps();
        if (st == Status::Cut) st = o_.sides ? Sides(at) : Parts(at);
        if (st != Status::Cut) {
            b_.welds.resize(welds);
            for (size_t i = 0; i < b_.meshes.size(); ++i) {
                Mesh& m = b_.meshes[i];
                m.weld.resize(had[i]);
                m.position.resize(static_cast<size_t>(had[i]) * 3);
                m.joint.resize(static_cast<size_t>(had[i]) * m.influences);
                m.weight.resize(static_cast<size_t>(had[i]) * m.influences);
                m.attribute.resize(static_cast<size_t>(had[i]) * m.laneFloats);
            }
            return st;
        }
        for (size_t i = 0; i < b_.meshes.size(); ++i) r_.newVertices += b_.meshes[i].Vertices() - had[i];
        r_.newWelds = static_cast<uint32_t>(b_.welds.size() - welds);
        ++b_.cuts;
        return Say(Status::Cut, "");
    }

private:
    Body& b_;
    const Options& o_;
    Scratch& s_;
    CutReport& r_;
    V3 n_, at_, u_, v_;
    uint32_t firstNew_ = 0;       // the first weld this cut made: those before it are not touched (a refusal)
    uint32_t firstCap_ = 0;       // and the first vertex of the cut faces' mesh
    float touchLength_ = 0.005f;  // a new place's share of the surface: this much of its cut line's width

    Status Say(Status st, const char* why) {
        r_.status = st;
        r_.why = why;
        return st;
    }
    bool Stop() const { return o_.cancelled && o_.cancelled(o_.cancelledArg); }

    uint32_t Local(uint32_t weld, V3 posed, float dist, int8_t sign) {
        const uint32_t i = static_cast<uint32_t>(s_.global.size());
        if (weld >= s_.localOf.size()) {
            s_.localOf.resize(weld + weld / 4 + 256, 0);
            s_.localStamp.resize(s_.localOf.size(), 0);
        }
        s_.localOf[weld] = i;
        s_.localStamp[weld] = s_.stamp;
        s_.global.push_back(weld);
        s_.posed.push_back(posed);
        s_.dist.push_back(dist);
        s_.sign.push_back(sign);
        s_.before.Add();
        return i;
    }
    uint32_t LocalOf(uint32_t weld) const {
        return weld < s_.localOf.size() && s_.localStamp[weld] == s_.stamp ? s_.localOf[weld] : kNone;
    }

    // The piece's places posed and put to their side. False when they are all on one.
    bool Places(const Piece& piece) {
        if (s_.localOf.size() < b_.welds.size()) {
            s_.localOf.resize(b_.welds.size() + b_.welds.size() / 4 + 256, 0);
            s_.localStamp.resize(s_.localOf.size(), 0);
        }
        if (++s_.stamp == 0) {
            std::fill(s_.localStamp.begin(), s_.localStamp.end(), 0u);
            s_.stamp = 1;
        }
        s_.global.clear();
        s_.posed.clear();
        s_.dist.clear();
        s_.sign.clear();
        s_.before.up.clear();
        bool any[3] = {};
        for (const Range& r : piece.ranges) {
            const Mesh& m = b_.meshes[r.mesh];
            for (uint32_t i = 0; i < r.indexCount; ++i) {
                const uint32_t w = m.weld[piece.index[r.firstIndex + i]];
                if (s_.localStamp[w] == s_.stamp) continue;
                const Weld& W = b_.welds[w];
                const V3 p = ApplyPoint(Blend(W.j, W.w, W.n, s_.palette.data()), W.p);
                const float d = Dot(p, n_);
                const int8_t sign = d > o_.snap ? 1 : d < -o_.snap ? -1 : 0;
                any[sign + 1] = true;
                Local(w, p, d, sign);
            }
        }
        return any[0] && any[2];
    }

    // Where the edge between two places meets the plane: a place of its own, made once.
    uint32_t CutPlace(uint32_t a, uint32_t b, float* t) {
        const uint32_t lo = std::min(a, b), hi = std::max(a, b);
        *t = s_.dist[lo] / (s_.dist[lo] - s_.dist[hi]);
        uint32_t* have = s_.edgeWeld.At(Pair(lo, hi));
        if (*have != kNone) return *have;
        V3 p = s_.posed[lo] * (1.0f - *t) + s_.posed[hi] * *t;
        p = p - n_ * Dot(p, n_);
        const Weld &A = b_.welds[s_.global[lo]], &B = b_.welds[s_.global[hi]];
        uint16_t j[2 * kMaxInfluences];
        float w[2 * kMaxInfluences];
        int n = 0;
        for (int k = 0; k < A.n; ++k, ++n) {
            j[n] = A.j[k];
            w[n] = A.w[k] * (1.0f - *t);
        }
        for (int k = 0; k < B.n; ++k, ++n) {
            j[n] = B.j[k];
            w[n] = B.w[k] * *t;
        }
        const uint32_t under = b_.welds[s_.global[*t < 0.5f ? lo : hi]].near_[0];
        const uint8_t kin = b_.welds[s_.global[*t < 0.5f ? lo : hi]].kin[0];
        const V3 plain = A.p * (1.0f - *t) + B.p * *t;
        const float edge = Len(A.p - B.p);
        const int most = o_.influences > 0 ? std::min(o_.influences, kMaxInfluences) : std::max({A.n, B.n, 4});
        const uint32_t weld = AddWeld(j, w, n, most, p, &plain, edge);
        b_.welds[weld].near_[1] = under;
        b_.welds[weld].kin[1] = kin;
        const uint32_t l = Local(weld, p, 0.0f, 0);
        s_.before.Join(l, lo);
        *s_.edgeWeld.At(Pair(lo, hi)) = l;
        return l;
    }

    // A new place that is at `posed` now, following the strongest `most` of the joints given. `plain`: where its
    // bind place would be by the edge alone; an answer far from it (a badly twisted joint) is not taken.
    uint32_t AddWeld(uint16_t* j, float* w, int n, int most, V3 posed, const V3* plain, float edge) {
        Weld W;
        n = Strongest(j, w, n, std::min(most, kMaxInfluences));
        const auto good = [&](V3 q) { return !plain || Len(q - *plain) < 0.02f + 0.5f * edge; };
        V3 q;
        if (Unpose(Blend(j, w, n, s_.palette.data()), posed, &q) && good(q)) {
            ++r_.solved;
        } else {
            n = 1;
            w[0] = 1.0f;
            ++r_.rigid;
            if (!Unpose(s_.palette[j[0]], posed, &q)) q = plain ? *plain : V3{};
        }
        W.p = q;
        W.n = n;
        for (int k = 0; k < n; ++k) {
            W.j[k] = j[k];
            W.w[k] = w[k];
        }
        b_.welds.push_back(W);
        return static_cast<uint32_t>(b_.welds.size() - 1);
    }

    // A vertex of mesh m at a place, skinned as the place is; its lanes are the caller's to add.
    uint32_t AddVertex(Mesh& m, uint32_t weld) {
        const Weld& W = b_.welds[weld];
        uint16_t j[kMaxInfluences];
        float w[kMaxInfluences];
        std::memcpy(j, W.j, sizeof(j));
        std::memcpy(w, W.w, sizeof(w));
        const int n = Strongest(j, w, W.n, m.influences);
        for (int k = n; k < m.influences; ++k) {
            j[k] = 0;
            w[k] = 0.0f;
        }
        m.position.insert(m.position.end(), {W.p.x, W.p.y, W.p.z});
        m.joint.insert(m.joint.end(), j, j + m.influences);
        m.weight.insert(m.weight.end(), w, w + m.influences);
        m.weld.push_back(weld);
        return m.Vertices() - 1;
    }

    uint32_t CutVertex(uint32_t mesh, uint32_t va, uint32_t la, uint32_t vb, uint32_t lb) {
        if (la > lb) {
            std::swap(va, vb);
            std::swap(la, lb);
        }
        float t = 0.0f;
        const uint32_t l = CutPlace(la, lb, &t);
        // (The table is emptied from mesh to mesh: a pair of vertices is only unique inside one.)
        uint32_t* have = s_.edgeVertex.At(Pair(va, vb));
        if (*have != kNone) return *have;
        Mesh& m = b_.meshes[mesh];
        const uint32_t v = AddVertex(m, s_.global[l]);
        m.attribute.resize(m.attribute.size() + m.laneFloats);
        float* out = m.attribute.data() + static_cast<size_t>(v) * m.laneFloats;
        const float *A = m.attribute.data() + static_cast<size_t>(va) * m.laneFloats,
                    *B = m.attribute.data() + static_cast<size_t>(vb) * m.laneFloats;
        int f = 0;
        for (const Lane& lane : m.lanes) {
            for (int k = 0; k < lane.count; ++k) {
                out[f + k] = lane.rule == Rule::Nearest ? (t < 0.5f ? A : B)[f + k] : A[f + k] * (1.0f - t) + B[f + k] * t;
            }
            if (lane.rule == Rule::Direction) {
                const float n = std::sqrt(out[f] * out[f] + out[f + 1] * out[f + 1] + out[f + 2] * out[f + 2]);
                for (int k = 0; k < 3; ++k) out[f + k] = n > 1.0e-4f ? out[f + k] / n : (t < 0.5f ? A : B)[f + k];
            }
            f += lane.count;
        }
        *s_.edgeVertex.At(Pair(va, vb)) = v;
        return v;
    }

    void Give(int side, uint32_t sub, const uint32_t v[3], const uint32_t l[3]) {
        s_.tri[side].insert(s_.tri[side].end(), v, v + 3);
        s_.triSub[side].push_back(sub);
        for (int k = 0; k < 3; ++k) {
            const uint32_t a = l[k], b = l[(k + 1) % 3];
            if (s_.sign[a] || s_.sign[b]) continue;
            s_.onPlane.push_back({std::min(a, b), std::max(a, b), sub, static_cast<int8_t>(a < b ? 1 : -1),
                                  static_cast<uint8_t>(side)});
        }
    }

    // side 0: below the plane, 1: above.
    Status Split(const Piece& piece) {
        for (int k = 0; k < 2; ++k) {
            s_.tri[k].clear();
            s_.triSub[k].clear();
            s_.tri[k].reserve(piece.index.size() + 4096);
            s_.triSub[k].reserve(piece.index.size() / 3 + 1366);
        }
        s_.onPlane.clear();
        s_.edgeWeld.Begin(2048);
        uint32_t mesh = kNone;
        for (const Range& r : piece.ranges) {
            if (r.mesh != mesh) s_.edgeVertex.Begin(2048);
            mesh = r.mesh;
            const uint32_t sub = b_.meshes[r.mesh].firstSub + r.submesh;
            for (uint32_t i = 0; i < r.indexCount; i += 3) {
                uint32_t v[3], l[3];
                int up = 0, down = 0;
                for (int k = 0; k < 3; ++k) {
                    v[k] = piece.index[r.firstIndex + i + k];
                    l[k] = s_.localOf[b_.meshes[r.mesh].weld[v[k]]];
                    up += s_.sign[l[k]] > 0;
                    down += s_.sign[l[k]] < 0;
                }
                s_.before.Join(l[0], l[1]);
                s_.before.Join(l[0], l[2]);
                if (!down && !up) {
                    // In the plane: the solid is behind its face.
                    const V3 n = Cross(s_.posed[l[1]] - s_.posed[l[0]], s_.posed[l[2]] - s_.posed[l[0]]);
                    Give(Dot(n, n_) > 0.0f ? 0 : 1, sub, v, l);
                    continue;
                }
                if (!down || !up) {
                    Give(up ? 1 : 0, sub, v, l);
                    continue;
                }
                // Turned so that corner 0 is the one alone on its side, or the one in the plane.
                const bool one = up + down == 2;
                int first = 0;
                for (int k = 0; k < 3; ++k) {
                    const int8_t s = s_.sign[l[k]];
                    if (one ? s == 0 : (up == 1 ? s > 0 : s < 0)) first = k;
                }
                const uint32_t V[3] = {v[first], v[(first + 1) % 3], v[(first + 2) % 3]};
                const uint32_t L[3] = {l[first], l[(first + 1) % 3], l[(first + 2) % 3]};
                if (one) {
                    const uint32_t x = CutVertex(r.mesh, V[1], L[1], V[2], L[2]);
                    const uint32_t lx = s_.localOf[b_.meshes[r.mesh].weld[x]];
                    const int side1 = s_.sign[L[1]] > 0;
                    const uint32_t p[3] = {V[0], V[1], x}, lp[3] = {L[0], L[1], lx};
                    const uint32_t q[3] = {V[0], x, V[2]}, lq[3] = {L[0], lx, L[2]};
                    Give(side1, sub, p, lp);
                    Give(1 - side1, sub, q, lq);
                    continue;
                }
                const uint32_t x = CutVertex(r.mesh, V[0], L[0], V[1], L[1]);
                const uint32_t y = CutVertex(r.mesh, V[2], L[2], V[0], L[0]);
                const uint32_t lx = s_.localOf[b_.meshes[r.mesh].weld[x]], ly = s_.localOf[b_.meshes[r.mesh].weld[y]];
                const int alone = up == 1 ? 1 : 0;
                const uint32_t p[3] = {V[0], x, y}, lp[3] = {L[0], lx, ly};
                Give(alone, sub, p, lp);
                // The quad x V1 V2 y, along its shorter diagonal.
                const V3 d1 = s_.posed[lx] - s_.posed[L[2]], d2 = s_.posed[L[1]] - s_.posed[ly];
                if (Dot(d1, d1) <= Dot(d2, d2)) {
                    const uint32_t q[3] = {x, V[1], V[2]}, lq[3] = {lx, L[1], L[2]};
                    const uint32_t t[3] = {x, V[2], y}, lt[3] = {lx, L[2], ly};
                    Give(1 - alone, sub, q, lq);
                    Give(1 - alone, sub, t, lt);
                } else {
                    const uint32_t q[3] = {x, V[1], y}, lq[3] = {lx, L[1], ly};
                    const uint32_t t[3] = {V[1], V[2], y}, lt[3] = {L[1], L[2], ly};
                    Give(1 - alone, sub, q, lq);
                    Give(1 - alone, sub, t, lt);
                }
            }
        }
        if (Stop()) return Say(Status::Cancelled, "");
        return Status::Cut;
    }

    // --- The lines the plane drew ----------------------------------------------------------------------------

    float U(uint32_t l) const { return s_.uv[2 * static_cast<size_t>(l)]; }
    float V(uint32_t l) const { return s_.uv[2 * static_cast<size_t>(l) + 1]; }

    // The edge from `at` to go on with after `from` -> `at`: the sharpest turn to the left (the solid is on the
    // left, so where two bodies touch in a point each keeps its own line).
    uint32_t Onward(uint32_t from, uint32_t at) const {
        uint32_t best = kNone;
        double most = -10.0;
        for (uint32_t k = s_.outFirst[at]; k < s_.outFirst[at + 1]; ++k) {
            const uint32_t e = s_.outEdge[k];
            if (s_.used[e]) continue;
            double turn = 0.0;
            if (from != kNone) {
                const double ax = U(at) - U(from), ay = V(at) - V(from);
                const double bx = U(s_.contour[e].b) - U(at), by = V(s_.contour[e].b) - V(at);
                turn = std::atan2(ax * by - ay * bx, ax * bx + ay * by);
                if (turn > 3.1415) turn = -4.0;  // straight back
            }
            if (turn > most) {
                most = turn;
                best = e;
            }
        }
        return best;
    }

    void Close(Scratch::Loop* q) const {
        double area = 0.0, length = 0.0;
        q->lo[0] = q->lo[1] = 1e30f;
        q->hi[0] = q->hi[1] = -1e30f;
        const uint32_t o = s_.loopEdge[q->first].a;
        for (uint32_t k = 0; k < q->count; ++k) {
            const auto& e = s_.loopEdge[q->first + k];
            const double ax = U(e.a) - U(o), ay = V(e.a) - V(o), bx = U(e.b) - U(o), by = V(e.b) - V(o);
            area += 0.5 * (ax * by - ay * bx);
            length += std::sqrt((bx - ax) * (bx - ax) + (by - ay) * (by - ay));
            for (uint32_t p : {e.a, e.b}) {
                q->lo[0] = std::min(q->lo[0], U(p));
                q->hi[0] = std::max(q->hi[0], U(p));
                q->lo[1] = std::min(q->lo[1], V(p));
                q->hi[1] = std::max(q->hi[1], V(p));
            }
        }
        q->area = area;
        q->length = length;
    }

    Status Contour() {
        // The cut's edges: those the upper side is left with and the lower side is left with, the other way. An
        // edge inside one side (used both ways) and a border the mesh always had are neither.
        std::sort(s_.onPlane.begin(), s_.onPlane.end(), [](const Scratch::SideEdge& a, const Scratch::SideEdge& b) {
            if (a.lo != b.lo) return a.lo < b.lo;
            if (a.hi != b.hi) return a.hi < b.hi;
            return a.side > b.side || (a.side == b.side && (a.dir > b.dir || (a.dir == b.dir && a.sub < b.sub)));
        });
        s_.contour.clear();
        for (size_t i = 0; i < s_.onPlane.size();) {
            size_t k = i;
            int net[2] = {0, 0};
            for (; k < s_.onPlane.size() && s_.onPlane[k].lo == s_.onPlane[i].lo && s_.onPlane[k].hi == s_.onPlane[i].hi; ++k) {
                net[s_.onPlane[k].side] += s_.onPlane[k].dir;
            }
            const auto& e = s_.onPlane[i];
            if (net[1] > 0 && net[0] < 0) s_.contour.push_back({e.lo, e.hi, e.sub});
            if (net[1] < 0 && net[0] > 0) s_.contour.push_back({e.hi, e.lo, e.sub});
            i = k;
        }
        const uint32_t places = static_cast<uint32_t>(s_.global.size());
        s_.uv.assign(static_cast<size_t>(places) * 2, 0.0f);
        s_.outFirst.assign(places + 2, 0);
        s_.degree.assign(places, 0);
        for (const auto& e : s_.contour) {
            for (uint32_t p : {e.a, e.b}) {
                s_.uv[2 * static_cast<size_t>(p)] = Dot(s_.posed[p], u_);
                s_.uv[2 * static_cast<size_t>(p) + 1] = Dot(s_.posed[p], v_);
            }
            ++s_.outFirst[e.a + 1];
            ++s_.degree[e.b];
        }
        for (uint32_t p = 0; p < places; ++p) s_.outFirst[p + 1] += s_.outFirst[p];
        s_.outEdge.resize(s_.contour.size());
        s_.next.assign(s_.outFirst.begin(), s_.outFirst.begin() + places);
        for (uint32_t e = 0; e < s_.contour.size(); ++e) s_.outEdge[s_.next[s_.contour[e].a]++] = e;
        s_.used.assign(s_.contour.size(), 0);
        s_.loops.clear();
        s_.loopEdge.clear();
        const auto walk = [&](uint32_t e, bool open) {
            Scratch::Loop q;
            q.first = static_cast<uint32_t>(s_.loopEdge.size());
            q.start = s_.contour[e].a;
            while (e != kNone) {
                s_.used[e] = 1;
                s_.loopEdge.push_back(s_.contour[e]);
                q.end = s_.contour[e].b;
                if (!open && q.end == q.start) break;
                e = Onward(s_.contour[e].a, q.end);
            }
            q.count = static_cast<uint32_t>(s_.loopEdge.size()) - q.first;
            q.closed = q.end == q.start;
            q.origin = s_.before.Find(q.start);
            s_.loops.push_back(q);
        };
        for (uint32_t p = 0; p < places; ++p) {  // the open ones first, each from a place more leave than reach
            const uint32_t out = s_.outFirst[p + 1] - s_.outFirst[p];
            for (uint32_t k = s_.degree[p]; k < out; ++k) {
                const uint32_t e = Onward(kNone, p);
                if (e != kNone) walk(e, true);
            }
        }
        for (uint32_t e = 0; e < s_.contour.size(); ++e) {
            if (!s_.used[e]) walk(e, false);
        }
        JoinOpen();
        if (!o_.sides) NewPlaces();
        if (Stop()) return Say(Status::Cancelled, "");
        return Status::Cut;
    }

    // The straight way from a to b meets no edge of the line (its own ends aside).
    bool Clear(const Scratch::Loop& q, uint32_t a, uint32_t b) const {
        const auto turn = [&](uint32_t i, uint32_t j, uint32_t k) {
            return (static_cast<double>(U(j)) - U(i)) * (static_cast<double>(V(k)) - V(i)) -
                   (static_cast<double>(V(j)) - V(i)) * (static_cast<double>(U(k)) - U(i));
        };
        for (uint32_t k = 0; k < q.count; ++k) {
            const auto e = s_.loopEdge[q.first + k];
            if (e.a == a || e.b == a || e.a == b || e.b == b) continue;
            if ((turn(a, b, e.a) > 0.0) != (turn(a, b, e.b) > 0.0) && (turn(e.a, e.b, a) > 0.0) != (turn(e.a, e.b, b) > 0.0)) return false;
        }
        return true;
    }

    // Open lines whose ends meet and run on in one direction (two meshes that should share their border) made one;
    // then one that almost closes on itself, closed.
    void JoinOpen() {
        struct Link {
            float d;
            uint32_t from, to;
        };
        std::vector<Link> links;
        std::vector<uint32_t> open;
        for (uint32_t i = 0; i < s_.loops.size(); ++i) {
            if (!s_.loops[i].closed) open.push_back(i);
        }
        if (open.empty()) return;
        const auto along = [&](const Scratch::CEdge& e, float d[2]) {
            d[0] = U(e.b) - U(e.a);
            d[1] = V(e.b) - V(e.a);
            const float n = std::sqrt(d[0] * d[0] + d[1] * d[1]);
            if (n > 0.0f) {
                d[0] /= n;
                d[1] /= n;
            }
        };
        if (open.size() <= 1500) {
            for (uint32_t i : open) {
                for (uint32_t k : open) {
                    const auto &a = s_.loops[i], &b = s_.loops[k];
                    const float x = U(b.start) - U(a.end), y = V(b.start) - V(a.end), d = std::sqrt(x * x + y * y);
                    if (d > o_.joinGap) continue;
                    float p[2], q[2];
                    along(s_.loopEdge[a.first + a.count - 1], p);
                    along(s_.loopEdge[b.first], q);
                    if (i != k && p[0] * q[0] + p[1] * q[1] < 0.3f) continue;
                    links.push_back({d, i, k});
                }
            }
        }
        std::sort(links.begin(), links.end(), [](const Link& a, const Link& b) {
            return a.d != b.d ? a.d < b.d : a.from != b.from ? a.from < b.from : a.to < b.to;
        });
        std::vector<uint32_t> to(s_.loops.size(), kNone);
        std::vector<uint8_t> reached(s_.loops.size(), 0), done(s_.loops.size(), 0);
        for (const Link& l : links) {
            if (to[l.from] != kNone || reached[l.to]) continue;
            to[l.from] = l.to;
            reached[l.to] = 1;
        }
        std::vector<Scratch::Loop> all;
        for (const auto& q : s_.loops) {
            if (q.closed) all.push_back(q);
        }
        const auto chain = [&](uint32_t i) {
            Scratch::Loop q = s_.loops[i];
            q.first = static_cast<uint32_t>(s_.loopEdge.size());
            const uint32_t start = q.start;
            uint32_t end = kNone;
            while (i != kNone && !done[i]) {
                done[i] = 1;
                const auto c = s_.loops[i];
                if (end != kNone && end != c.start) s_.loopEdge.push_back({end, c.start, kNone});
                for (uint32_t k = 0; k < c.count; ++k) {
                    const auto e = s_.loopEdge[c.first + k];
                    s_.loopEdge.push_back(e);
                }
                s_.before.Join(c.start, start);
                end = c.end;
                i = to[i];
            }
            q.end = end;
            q.count = static_cast<uint32_t>(s_.loopEdge.size()) - q.first;
            const float x = U(start) - U(end), y = V(start) - V(end);
            q.gap = std::sqrt(x * x + y * y);
            Close(&q);
            // Closed when the way back is short, and the result is a body's outline, not a folded sheet's.
            const float allowed = std::min(o_.closeGap, static_cast<float>(o_.closeShare * q.length));
            const float round = static_cast<float>(12.566 * std::fabs(q.area) / std::max(1e-12, (q.length + q.gap) * (q.length + q.gap)));
            const bool wide = q.gap > 0.04f;
            if (q.gap <= std::max(o_.joinGap, allowed) && q.count >= 3 && round > (wide ? 0.35f : 0.15f) && std::fabs(q.area) > 1.0e-4 &&
                (!wide || Clear(q, end, start))) {
                if (start != end) s_.loopEdge.push_back({end, start, kNone});
                ++q.count;
                if (start == end) --q.count;
                q.closed = true;
            }
            all.push_back(q);
        };
        for (uint32_t i : open) {
            if (!reached[i]) chain(i);
        }
        for (uint32_t i : open) {
            if (!done[i]) chain(i);
        }
        s_.loops.swap(all);
        for (auto& q : s_.loops) q.origin = s_.before.Find(q.start);
    }

    // The new places get a share of the surface and, from the same cut line's neighbours, what they rest on: a thin
    // slice has no other places, and its sleeve must still know its arm.
    void NewPlaces() {
        const float cell = 1.0f / o_.touch;
        s_.grid.Begin(s_.contour.size() + 64);
        s_.next.assign(s_.global.size(), kNone);
        s_.order.clear();
        const auto key = [&](V3 p, int x, int y, int z) {
            return CellKey(static_cast<int64_t>(std::floor(p.x * cell)) + x, static_cast<int64_t>(std::floor(p.y * cell)) + y,
                           static_cast<int64_t>(std::floor(p.z * cell)) + z);
        };
        for (const auto& e : s_.contour) {
            const float l = Len(s_.posed[e.a] - s_.posed[e.b]);
            for (uint32_t p : {e.a, e.b}) {
                if (s_.global[p] >= firstNew_) b_.welds[s_.global[p]].area += 0.5f * l * touchLength_;
            }
            // Each place once: as an edge's start (an open line's last place is nobody's start, and is not missed).
            if (s_.next[e.a] != kNone) continue;
            uint32_t* head = s_.grid.At(key(b_.welds[s_.global[e.a]].p, 0, 0, 0));
            s_.next[e.a] = *head == kNone ? kNone - 1 : *head;
            *head = e.a;
            s_.order.push_back(e.a);
        }
        for (uint32_t p : s_.order) {
            if (s_.global[p] < firstNew_) continue;
            Weld& W = b_.welds[s_.global[p]];
            const uint32_t own = s_.before.Find(p);
            float best = o_.touch * o_.touch;
            int looked = 0;
            for (int c = 0; c < 27; ++c) {
                for (uint32_t q = s_.grid.Find(key(W.p, c % 3 - 1, c / 3 % 3 - 1, c / 9 - 1)); q < kNone - 1; q = s_.next[q]) {
                    if (++looked > 3000) break;
                    const V3 d = b_.welds[s_.global[q]].p - W.p;
                    const float dd = Dot(d, d);
                    if (dd >= best || s_.before.Find(q) == own) continue;
                    best = dd;
                    W.near_[0] = s_.global[q];
                }
            }
            if (W.near_[0] != kNone) W.kin[0] = Kin(W, b_.welds[W.near_[0]]);
        }
    }

    // --- The caps --------------------------------------------------------------------------------------------

    bool Inside(const Scratch::Loop& q, float x, float y) const {
        if (x < q.lo[0] || x > q.hi[0] || y < q.lo[1] || y > q.hi[1]) return false;
        int w = 0;
        for (uint32_t k = 0; k < q.count; ++k) {
            const auto& e = s_.loopEdge[q.first + k];
            const float ay = V(e.a), by = V(e.b);
            if ((ay <= y) == (by <= y)) continue;
            const double t = (static_cast<double>(y) - ay) / (static_cast<double>(by) - ay);
            const double cx = U(e.a) + t * (static_cast<double>(U(e.b)) - U(e.a));
            if (cx > x) w += by > ay ? 1 : -1;
        }
        return w != 0;
    }
    // Most of `a`'s places lie in `b`.
    bool Within(const Scratch::Loop& a, const Scratch::Loop& b) const {
        if (a.lo[0] > b.hi[0] || a.hi[0] < b.lo[0] || a.lo[1] > b.hi[1] || a.hi[1] < b.lo[1]) return false;
        int in = 0;
        const uint32_t n = std::min<uint32_t>(a.count, 9);
        for (uint32_t k = 0; k < n; ++k) {
            const auto& e = s_.loopEdge[a.first + static_cast<uint32_t>(static_cast<uint64_t>(k) * a.count / n)];
            in += Inside(b, 0.5f * (U(e.a) + U(e.b)), 0.5f * (V(e.a) + V(e.b)));
        }
        return in * 2 > static_cast<int>(n);
    }

    // The loose shell a line was cut from closes on itself (before the cut).
    bool ClosedOrigin(uint32_t origin) {
        for (size_t i = 0; i + 1 < s_.count.size(); i += 2) {
            if (s_.count[i] == origin) return s_.count[i + 1] != 0;
        }
        double m[3][3] = {}, surface = 0.0;
        for (int side = 0; side < 2; ++side) {
            for (size_t i = 0; i < s_.triSub[side].size(); ++i) {
                const Mesh& mesh = b_.meshes[s_.subMesh[s_.triSub[side][i]]];
                uint32_t l[3];
                for (int k = 0; k < 3; ++k) l[k] = s_.localOf[mesh.weld[s_.tri[side][3 * i + k]]];
                if (s_.before.Find(l[0]) != origin) continue;
                const V3 a = s_.posed[l[0]], b = s_.posed[l[1]], c = s_.posed[l[2]];
                const V3 n = Cross(b - a, c - a) * 0.5f, x = (a + b + c) * (1.0f / 3.0f);
                const double X[3] = {x.x, x.y, x.z}, N[3] = {n.x, n.y, n.z};
                for (int e = 0; e < 3; ++e) {
                    for (int f = 0; f < 3; ++f) m[e][f] += X[e] * N[f];
                }
                surface += Len(n);
            }
        }
        double v = 0.0;
        const bool closed = ClosedShell(m, surface, &v);
        s_.count.push_back(origin);
        s_.count.push_back(closed);
        return closed;
    }

    static constexpr double kLeastCap = 1.0e-8;  // m2: under it there is nothing to see or to leak

    Status Caps() {
        s_.subMesh.clear();
        for (uint32_t i = 0; i < b_.meshes.size(); ++i) {
            for (size_t k = 0; k < b_.meshes[i].material.size(); ++k) s_.subMesh.push_back(i);
        }
        s_.count.clear();
        for (int k = 0; k < 2; ++k) {
            s_.side[k].Reset(s_.global.size());
            for (size_t i = 0; i < s_.triSub[k].size(); ++i) {
                const Mesh& m = b_.meshes[s_.subMesh[s_.triSub[k][i]]];
                const uint32_t a = s_.localOf[m.weld[s_.tri[k][3 * i]]];
                s_.side[k].Join(a, s_.localOf[m.weld[s_.tri[k][3 * i + 1]]]);
                s_.side[k].Join(a, s_.localOf[m.weld[s_.tri[k][3 * i + 2]]]);
            }
        }
        auto& loops = s_.loops;
        std::vector<uint32_t>& outer = s_.order;
        outer.clear();
        for (uint32_t i = 0; i < loops.size(); ++i) {
            auto& q = loops[i];
            Close(&q);
            q.parent = -1;
            if (!q.closed) {
                q.fate = Fate::LeftOpen;
            } else if (std::fabs(q.area) < kLeastCap) {
                q.fate = Fate::TooSmall;
            } else if (q.area > 0.0) {
                q.fate = q.gap > 0.0f ? Fate::CappedGap : Fate::Capped;
                outer.push_back(i);
            } else {
                q.fate = Fate::Hole;
            }
        }
        if (o_.core) {
            Bodies(&outer);
            if (Stop()) return Say(Status::Cancelled, "");
        }
        std::sort(outer.begin(), outer.end(), [&](uint32_t a, uint32_t b) {
            return loops[a].area != loops[b].area ? loops[a].area < loops[b].area : a < b;
        });
        // Each hole to the smallest outline round it: its own shell's, or else any.
        for (auto& q : loops) {
            if (q.fate != Fate::Hole) continue;
            int any = -1;
            for (uint32_t i : outer) {
                if (loops[i].area < -q.area * 0.999 || !Within(q, loops[i])) continue;
                if (loops[i].origin == q.origin) {
                    q.parent = static_cast<int>(i);
                    break;
                }
                if (any < 0) any = static_cast<int>(i);
            }
            if (q.parent < 0) q.parent = any;
            if (q.parent < 0) q.fate = Fate::InsideOut;
        }
        // From the smallest outwards: one around another body part, in the same solid stuff's place, is a sleeve
        // (unless it is a solid of its own that the other sinks into: an upper arm in a chest).
        const auto inRegion = [&](uint32_t a, uint32_t in) {
            if (!Within(loops[a], loops[in])) return false;
            for (const auto& h : loops) {
                if (h.fate == Fate::Hole && h.parent == static_cast<int>(in) && Within(loops[a], h)) return false;
            }
            return true;
        };
        for (size_t i = 0; i < outer.size(); ++i) {
            auto& q = loops[outer[i]];
            double net = q.area, held = 0.0;
            for (const auto& h : loops) {
                if (h.fate == Fate::Hole && h.parent == static_cast<int>(outer[i])) net += h.area;
            }
            for (size_t k = i; k-- > 0;) {
                auto& in = loops[outer[k]];
                if ((in.fate != Fate::Capped && in.fate != Fate::CappedGap) || in.area < 1.0e-5 || in.parent >= 0) continue;
                if (!inRegion(outer[k], outer[i])) continue;
                held += in.area;
                in.parent = static_cast<int>(outer[i]);
            }
            if (held > 0.15 * net && !ClosedOrigin(q.origin)) {
                q.fate = Fate::Wrapper;
                for (uint32_t k = 0; k < i; ++k) {
                    if (loops[outer[k]].parent == static_cast<int>(outer[i])) loops[outer[k]].parent = -1;
                }
                for (auto& h : loops) {
                    if (h.fate == Fate::Hole && h.parent == static_cast<int>(outer[i])) h.fate = Fate::Wrapper;
                }
            }
        }
        for (uint32_t i : outer) {
            auto& q = loops[i];
            if (q.fate != Fate::Capped && q.fate != Fate::CappedGap) continue;
            if (!Fill(i)) {
                q.fate = Fate::Failed;
                for (auto& h : loops) {
                    if (h.fate == Fate::Hole && h.parent == static_cast<int>(i)) h.fate = Fate::Failed;
                }
            }
            if (Stop()) return Say(Status::Cancelled, "");
        }
        r_.capPart.resize(b_.meshes[b_.capMesh].Vertices() - firstCap_, kNone);
        for (const auto& q : loops) {
            LoopReport l;
            l.fate = q.fate;
            l.edges = static_cast<int>(q.count);
            l.length = static_cast<float>(q.length);
            l.area = static_cast<float>(q.area);
            l.gap = q.gap;
            l.crossings = q.crossings;
            const uint32_t sub = s_.loopEdge[q.first].sub;
            if (q.fate == Fate::Core) {
                l.mesh = b_.capMesh;
            } else if (sub != kNone) {
                l.mesh = s_.subMesh[sub];
                l.material = b_.meshes[l.mesh].material[sub - b_.meshes[l.mesh].firstSub];
            }
            l.centre = u_ * (0.5f * (q.lo[0] + q.hi[0])) + v_ * (0.5f * (q.lo[1] + q.hi[1])) + at_;
            r_.loops.push_back(l);
        }
        return Status::Cut;
    }

    // One face for a whole body (Options::core). A dressed man of a game has no skin where it cannot be seen, and what
    // covers him is open sheets one inside the other: coat, belt, shirt, trousers. A plane through him draws a dozen
    // lines and few of them close. What a player sees as a hole is the space BETWEEN them, so the face is not looked for
    // line by line: it is everything a ball of Options::bridge cannot reach from outside the lines, on a grid.
    //   1. each cell's distance to the lines, and the nearest edge;
    //   2. the outside, flooded from the rim through cells farther than the ball's radius from every line;
    //   3. the body: what is farther than that radius from the outside. Its border runs along the outermost lines, and
    //      over an opening as the ball would lie in it. A lone sheet comes out with no thickness and is dropped;
    //   4. the border (marching squares) is put back on the lines themselves, vertex by vertex: no gap beside it.
    // An outline that is one closed line of the mesh is that line, filled as it is: watertight by the book.
    struct GridPoint {
        float x = 0.0f, y = 0.0f;
        uint32_t edge = kNone;  // of loopEdge: it lies on that (kNone: in an opening, or between two parts)
        float t = 0.0f;
    };
    void Bodies(std::vector<uint32_t>* outer) {
        auto& loops = s_.loops;
        const uint32_t count = static_cast<uint32_t>(loops.size());
        std::vector<uint8_t> asIs(count, 0), covered(count, 0);
        std::vector<uint32_t> use;
        for (uint32_t i = 0; i < count; ++i) {
            // A solid of its own beside him (a shoulder's pad, a scabbard) is no outline of his: it is filled by itself.
            const auto& q = loops[i];
            uint32_t in = 0, all = 0;
            for (uint32_t k = 0; o_.inBody && q.closed && q.area > 0.0 && k < q.count; k += q.count / 24 + 1, ++all) {
                in += o_.inBody(o_.partArg, s_.posed[s_.loopEdge[q.first + k].a] + at_) ? 1 : 0;
            }
            if (in * 4 >= all) use.push_back(i);
        }
        BodiesOf(use, o_.bridge, count, &asIs, &covered);
        use.clear();
        for (uint32_t i = 0; i < count; ++i) {
            const Fate f = loops[i].fate;
            if (!asIs[i] && !covered[i] && loops[i].length > 0.05 && (f == Fate::LeftOpen || f == Fate::InsideOut || (f == Fate::Hole && loops[i].parent < 0))) use.push_back(i);
        }
        BodiesOf(use, 2.0f * o_.bridge, count, &asIs, &covered);
        outer->erase(std::remove_if(outer->begin(), outer->end(), [&](uint32_t i) { return asIs[i] || covered[i]; }), outer->end());
    }
    void BodiesOf(const std::vector<uint32_t>& use, float bridge, uint32_t count, std::vector<uint8_t>* asIs, std::vector<uint8_t>* under) {
        auto& loops = s_.loops;
        if (use.empty()) return;
        std::vector<uint8_t>& covered = *under;
        const size_t had = bodies_.size();
        float lo[2] = {1e30f, 1e30f}, hi[2] = {-1e30f, -1e30f};
        for (const uint32_t i : use) {
            const auto& q = loops[i];
            for (int k = 0; k < 2; ++k) {
                lo[k] = std::min(lo[k], q.lo[k]);
                hi[k] = std::max(hi[k], q.hi[k]);
            }
        }
        if (!(hi[0] - lo[0] < 20.0f) || !(hi[1] - lo[1] < 20.0f)) return;
        float h = o_.cell;
        const auto cellsAt = [&](float c) { return static_cast<double>((hi[0] - lo[0] + 2.0f * bridge) / c + 8.0f) * ((hi[1] - lo[1] + 2.0f * bridge) / c + 8.0f); };
        while (cellsAt(h) > 120000.0) h *= 1.2f;
        const float ball = std::max(bridge, 1.6f * h), pad = ball + 3.0f * h;
        const float ox = lo[0] - pad, oy = lo[1] - pad;
        const int nx = static_cast<int>((hi[0] - lo[0] + 2.0f * pad) / h) + 2, ny = static_cast<int>((hi[1] - lo[1] + 2.0f * pad) / h) + 2;
        const size_t n = static_cast<size_t>(nx) * ny;
        const auto X = [&](size_t c) { return ox + static_cast<float>(c % nx) * h; };
        const auto Y = [&](size_t c) { return oy + static_cast<float>(c / nx) * h; };
        const auto around = [&](float x0, float y0, float x1, float y1, float reach, auto&& f) {
            const int ax = std::max(0, static_cast<int>(std::ceil((std::min(x0, x1) - reach - ox) / h))), bx = std::min(nx - 1, static_cast<int>((std::max(x0, x1) + reach - ox) / h));
            const int ay = std::max(0, static_cast<int>(std::ceil((std::min(y0, y1) - reach - oy) / h))), by = std::min(ny - 1, static_cast<int>((std::max(y0, y1) + reach - oy) / h));
            for (int y = ay; y <= by; ++y) {
                for (int x = ax; x <= bx; ++x) f(static_cast<size_t>(y) * nx + x);
            }
        };
        // 1.
        constexpr float kFar = 1e30f;
        s_.wall.assign(n, kFar);
        s_.wallEdge.assign(n, kNone);
        for (const uint32_t i : use) {
            const auto& q = loops[i];
            for (uint32_t k = 0; k < q.count; ++k) {
                const auto& e = s_.loopEdge[q.first + k];
                const float ax = U(e.a), ay = V(e.a), bx = U(e.b), by = V(e.b), dx = bx - ax, dy = by - ay, l = dx * dx + dy * dy;
                around(ax, ay, bx, by, ball + 1.5f * h, [&](size_t c) {
                    const float px = X(c) - ax, py = Y(c) - ay, t = l > 0.0f ? std::clamp((px * dx + py * dy) / l, 0.0f, 1.0f) : 0.0f;
                    const float ex = px - dx * t, ey = py - dy * t, d = ex * ex + ey * ey;
                    if (d < s_.wall[c]) {
                        s_.wall[c] = d;
                        s_.wallEdge[c] = q.first + k;
                    }
                });
            }
        }
        for (float& d : s_.wall) d = d < kFar ? std::sqrt(d) : ball + 1.5f * h;
        for (size_t c = 0; o_.fleshAt && c < n; ++c) {
            if (s_.wall[c] > 0.0f) s_.wall[c] = std::min(s_.wall[c], std::max(0.0f, o_.fleshAt(o_.partArg, u_ * X(c) + v_ * Y(c) + at_)));
        }
        // 2.
        std::vector<uint8_t>& out = s_.state;
        out.assign(n, 0);
        std::vector<uint32_t>& stack = s_.next;  // (nobody's between Contour and Fill)
        const int step[4] = {1, -1, nx, -nx};
        const auto flood = [&](uint32_t from) {
            if (out[from] || s_.wall[from] <= ball) return;
            stack.assign(1, from);
            out[from] = 1;
            while (!stack.empty()) {
                const uint32_t c = stack.back();
                stack.pop_back();
                const int x = static_cast<int>(c % nx), y = static_cast<int>(c / nx);
                const bool can[4] = {x + 1 < nx, x > 0, y + 1 < ny, y > 0};
                for (int k = 0; k < 4; ++k) {
                    const uint32_t o = c + step[k];
                    if (!can[k] || out[o] || s_.wall[o] <= ball) continue;
                    out[o] = 1;
                    stack.push_back(o);
                }
            }
        };
        flood(0);
        for (uint32_t c = 0; o_.inBody && c < n; ++c) {
            if (!out[c] && s_.wall[c] > ball && !o_.inBody(o_.partArg, u_ * X(c) + v_ * Y(c) + at_)) flood(c);
        }
        const auto rimOf = [&](size_t c, auto&& in) {  // a cell of a set with a neighbour that is not
            const int x = static_cast<int>(c % nx), y = static_cast<int>(c / nx);
            return (x + 1 < nx && !in(c + 1)) || (x > 0 && !in(c - 1)) || (y + 1 < ny && !in(c + nx)) || (y > 0 && !in(c - nx));
        };
        // 3. `inside`: how deep in the body a cell is, m; under 0 outside.
        std::vector<float>& in = s_.inside;
        in.assign(n, kFar);
        for (size_t c = 0; c < n; ++c) {
            if (!out[c] || !rimOf(c, [&](size_t o) { return out[o] != 0; })) continue;
            const float past = s_.wall[c] - ball, x = X(c), y = Y(c);
            around(x, y, x, y, ball + 2.5f * h, [&](size_t o) {
                const float dx = X(o) - x, dy = Y(o) - y;
                in[o] = std::min(in[o], std::sqrt(dx * dx + dy * dy) - past);
            });
        }
        for (size_t c = 0; c < n; ++c) in[c] = out[c] ? -h : in[c] >= kFar ? ball : std::clamp(in[c] - ball, -h, ball);
        // Nothing thinner than twice this is a body; what was a body before that keeps its edges.
        constexpr float kHalf = 0.004f;
        std::vector<float>& f = s_.field;
        f.assign(n, kFar);
        for (size_t c = 0; c < n; ++c) {
            if (in[c] <= kHalf || !rimOf(c, [&](size_t o) { return in[o] > kHalf; })) continue;
            const float past = in[c] - kHalf, x = X(c), y = Y(c);
            around(x, y, x, y, 2.0f * kHalf + 1.5f * h, [&](size_t o) {
                const float dx = X(o) - x, dy = Y(o) - y;
                f[o] = std::min(f[o], std::sqrt(dx * dx + dy * dy) - past);
            });
        }
        bool any = false;
        for (size_t c = 0; c < n; ++c) {
            f[c] = in[c] > kHalf ? in[c] : f[c] >= kFar ? -h : std::max(-h, std::min(in[c], 2.0f * kHalf - f[c]));
            any = any || f[c] > 0.0f;
        }
        if (!any) return;
        // Which part of him each cell is of.
        std::vector<uint32_t>& part = s_.partOf;
        part.assign(o_.partAt ? n : 0, kNone);
        std::vector<uint32_t> kinds;
        for (size_t c = 0; c < part.size(); ++c) {
            if (!(f[c] > 0.0f)) continue;
            part[c] = o_.partAt(o_.partArg, u_ * X(c) + v_ * Y(c) + at_);
            if (std::find(kinds.begin(), kinds.end(), part[c]) == kinds.end()) kinds.push_back(part[c]);
        }
        if (kinds.empty()) kinds.push_back(kNone);
        std::sort(kinds.begin(), kinds.end());
        // 4.
        std::vector<uint64_t> starts;
        std::vector<GridPoint> line;
        bool filled = false;
        for (const uint32_t kind : kinds) {
            const auto of = [&](size_t c) { return f[c] > 0.0f && (part.empty() || part[c] == kind); };
            starts.clear();
            s_.edgeVertex.Begin(1024);  // a crossing (its cell and direction) to the next one
            for (int y = 0; y + 1 < ny; ++y) {
                for (int x = 0; x + 1 < nx; ++x) {
                    const size_t c = static_cast<size_t>(y) * nx + x, at[4] = {c, c + 1, c + nx + 1, c + nx};
                    const int code = (of(at[0]) ? 1 : 0) | (of(at[1]) ? 2 : 0) | (of(at[2]) ? 4 : 0) | (of(at[3]) ? 8 : 0);
                    if (code == 0 || code == 15) continue;
                    // The square's sides: below, right, above, left. The body stays on the left of each step.
                    const uint64_t side[4] = {c * 2, (c + 1) * 2 + 1, (c + nx) * 2, c * 2 + 1};
                    const auto go = [&](int a, int b) {
                        *s_.edgeVertex.At(side[a] + 1) = static_cast<uint32_t>(side[b]);
                        starts.push_back(side[a]);
                    };
                    switch (code) {
                        case 1: go(0, 3); break;
                        case 2: go(1, 0); break;
                        case 3: go(1, 3); break;
                        case 4: go(2, 1); break;
                        case 6: go(2, 0); break;
                        case 7: go(2, 3); break;
                        case 8: go(3, 2); break;
                        case 9: go(0, 2); break;
                        case 11: go(1, 2); break;
                        case 12: go(3, 1); break;
                        case 13: go(0, 1); break;
                        case 14: go(3, 0); break;
                        case 5: go(0, 3), go(2, 1); break;   // (two corners across: apart)
                        case 10: go(1, 0), go(3, 2); break;
                    }
                }
            }
            for (const uint64_t start : starts) {
                line.clear();
                uint64_t at = start;
                for (size_t guard = 0; guard <= starts.size(); ++guard) {
                    uint32_t* to = s_.edgeVertex.At(at + 1);
                    if (*to == kNone) break;
                    const size_t a = static_cast<size_t>(at / 2), b = a + (at & 1 ? static_cast<size_t>(nx) : 1u);
                    const bool seam = f[a] > 0.0f && f[b] > 0.0f;
                    const float t = seam ? 0.5f : std::clamp(f[a] / (f[a] - f[b]), 0.0f, 1.0f);
                    GridPoint p;
                    p.x = X(a) + (X(b) - X(a)) * t;
                    p.y = Y(a) + (Y(b) - Y(a)) * t;
                    if (!seam) OnLine(&p, s_.wallEdge[a], s_.wallEdge[b], 1.4f * h);
                    line.push_back(p);
                    const uint64_t next = *to;
                    *to = kNone;
                    at = next;
                }
                if (line.size() < 4) continue;
                double area = 0.0;
                for (size_t i = 0; i < line.size(); ++i) {
                    const GridPoint &a = line[i], &b = line[(i + 1) % line.size()];
                    area += 0.5 * ((static_cast<double>(a.x) - line[0].x) * (static_cast<double>(b.y) - line[0].y) -
                                   (static_cast<double>(a.y) - line[0].y) * (static_cast<double>(b.x) - line[0].x));
                }
                if (area < 1.5e-4) continue;  // (one the other way round is a hole in it: filled)
                bool holds = false;           // one that is filled already
                for (size_t i = 0; i < had && !holds; ++i) {
                    const auto& q = loops[bodies_[i].first];
                    holds = Around(line, U(q.start), V(q.start)) || Around(line, 0.5f * (q.lo[0] + q.hi[0]), 0.5f * (q.lo[1] + q.hi[1]));
                }
                if (!holds) filled = Body(line, area, count, kind, h, asIs) || filled;
            }
        }
        if (!filled) return;
        // The lines it reaches: nothing of them is open to see.
        for (uint32_t i = 0; i < count; ++i) {
            const auto& q = loops[i];
            double all = 0.0, reached = 0.0;
            for (uint32_t k = 0; k < q.count; ++k) {
                const auto& e = s_.loopEdge[q.first + k];
                const float mx = 0.5f * (U(e.a) + U(e.b)), my = 0.5f * (V(e.a) + V(e.b));
                const int gx = static_cast<int>(std::floor((mx - ox) / h + 0.5f)), gy = static_cast<int>(std::floor((my - oy) / h + 0.5f));
                const bool on = gx >= 0 && gx < nx && gy >= 0 && gy < ny;
                const size_t c = on ? static_cast<size_t>(gy) * nx + static_cast<size_t>(gx) : 0;
                const double l = std::hypot(static_cast<double>(U(e.b)) - U(e.a), static_cast<double>(V(e.b)) - V(e.a));
                all += l;
                reached += on && f[c] > -0.8f * h ? l : 0.0;
            }
            if ((*asIs)[i] || covered[i] || !(reached > 0.6 * all)) continue;
            covered[i] = 1;
            loops[i].fate = Fate::Covered;
            if (o_.sides) continue;
            // What a body's face holds stays together.
            const auto& e = s_.loopEdge[q.first + q.count / 2];
            for (const auto& b : bodies_) {
                if (bodies_.size() > 1 && &b != &bodies_.back() && !Inside(loops[b.first], 0.5f * (U(e.a) + U(e.b)), 0.5f * (V(e.a) + V(e.b)))) continue;
                for (int k = 0; k < 2; ++k) s_.side[k].Join(q.start, b.second);
                break;
            }
        }
    }
    // The place is inside a border found on the grid.
    static bool Around(const std::vector<GridPoint>& line, float x, float y) {
        bool in = false;
        for (size_t i = 0, k = line.size() - 1; i < line.size(); k = i++) {
            const GridPoint &a = line[i], &b = line[k];
            if ((a.y > y) != (b.y > y) && x < (b.x - a.x) * (y - a.y) / (b.y - a.y) + a.x) in = !in;
        }
        return in;
    }
    // The nearest place on one of two edges, when it is within `most`.
    void OnLine(GridPoint* p, uint32_t e0, uint32_t e1, float most) const {
        float best = most * most;
        const float x = p->x, y = p->y;
        for (const uint32_t e : {e0, e1}) {
            if (e == kNone) continue;
            const auto& q = s_.loopEdge[e];
            const float ax = U(q.a), ay = V(q.a), dx = U(q.b) - ax, dy = V(q.b) - ay, l = dx * dx + dy * dy;
            const float t = l > 0.0f ? std::clamp(((x - ax) * dx + (y - ay) * dy) / l, 0.0f, 1.0f) : 0.0f;
            const float qx = ax + dx * t, qy = ay + dy * t, d = (qx - x) * (qx - x) + (qy - y) * (qy - y);
            if (d >= best) continue;
            best = d;
            p->x = qx;
            p->y = qy;
            p->edge = e;
            p->t = t;
        }
    }
    // One border found on the grid, made an outline of the mesh's own places where it runs along a line, and filled.
    bool Body(const std::vector<GridPoint>& line, double area, uint32_t count, uint32_t kind, float h, std::vector<uint8_t>* asIs) {
        auto& loops = s_.loops;
        const auto loopOf = [&](uint32_t e) {
            for (uint32_t i = 0; i < count; ++i) {
                if (e >= loops[i].first && e < loops[i].first + loops[i].count) return i;
            }
            return kNone;
        };
        const size_t n = line.size();
        std::vector<uint32_t> on(n, kNone);
        for (size_t i = 0; i < n; ++i) {
            if (line[i].edge != kNone) on[i] = i && line[i].edge == line[i - 1].edge ? on[i - 1] : loopOf(line[i].edge);
        }
        const uint32_t firstVertex = b_.meshes[b_.capMesh].Vertices();
        const auto done = [&](uint32_t loop, uint32_t start) {
            r_.capPart.resize(b_.meshes[b_.capMesh].Vertices() - firstCap_, kNone);
            for (size_t v = firstVertex - firstCap_; v < r_.capPart.size(); ++v) r_.capPart[v] = kind;
            bodies_.push_back({loop, start});
        };
        // One closed line all the way round.
        const uint32_t one = on[0];
        if (one != kNone && loops[one].closed && loops[one].area > 0.0 && std::fabs(loops[one].area - area) < 0.06 * area + 1.0e-4 && !(*asIs)[one] &&
            std::all_of(on.begin(), on.end(), [&](uint32_t i) { return i == one; })) {
            if (Fill(one)) {
                (*asIs)[one] = 1;
                done(one, loops[one].start);
                return true;
            }
        }
        // Else stretch by stretch: along a line its own places; elsewhere places of our own.
        std::vector<uint32_t> places, few;
        for (size_t i = 0; i < n; i += n / 40 + 1) {
            if (line[i].edge != kNone) few.push_back(s_.loopEdge[line[i].edge].a);
        }
        if (few.empty()) return false;
        const auto put = [&](uint32_t p) {
            if (places.empty() || (places.back() != p && places.front() != p)) places.push_back(p);
        };
        const auto own = [&](const GridPoint& p) {
            if (p.edge == kNone) return put(InnerPlace(few, p.x, p.y, kNone));
            const auto& e = s_.loopEdge[p.edge];
            const float l = std::hypot(U(e.b) - U(e.a), V(e.b) - V(e.a));
            if (p.t * l < 0.0015f) return put(e.a);
            if ((1.0f - p.t) * l < 0.0015f) return put(e.b);
            put(InnerPlace({e.a, e.b}, p.x, p.y, kNone));
        };
        const auto along = [&](size_t i, size_t k) {  // how far it is along the line from one point to the next, in edges
            const auto& q = loops[on[i]];
            int d = static_cast<int>(line[k].edge) - static_cast<int>(line[i].edge);
            if (q.closed && std::abs(d) * 2 > static_cast<int>(q.count)) d += d > 0 ? -static_cast<int>(q.count) : static_cast<int>(q.count);
            return d;
        };
        float since = 1e9f;  // from the last place of our own in an opening
        for (size_t i = 0; i < n; ++i) {
            const size_t k = (i + 1) % n, was = (i + n - 1) % n;
            const float next = std::hypot(line[k].x - line[i].x, line[k].y - line[i].y);
            if (line[i].edge == kNone) {
                const bool end = line[k].edge != kNone || line[was].edge != kNone;
                if (end || since > 1.4f * h) own(line[i]), since = 0.0f;
                since += next;
                continue;
            }
            since = 1e9f;
            const bool same = on[i] == on[k] && line[k].edge != kNone;
            const int d = same ? along(i, k) : 0;
            if (!same || on[was] != on[i] || line[was].edge == kNone) own(line[i]);  // the stretch's end
            if (!same || d == 0) continue;
            const auto& q = loops[on[i]];
            // The line's own corners between the two: not when it goes a long way round (a fold the ball passes by).
            float way = 0.0f;
            const auto corner = [&](int j) {  // the j-th place passed
                const int e = static_cast<int>(line[i].edge - q.first) + (d > 0 ? j : -j), m = static_cast<int>(q.count);
                const auto& edge = s_.loopEdge[q.first + static_cast<uint32_t>(((e % m) + m) % m)];
                return d > 0 ? edge.b : edge.a;
            };
            float px = line[i].x, py = line[i].y;
            for (int j = 0; j < std::abs(d); ++j) {
                const uint32_t p = corner(j);
                way += std::hypot(U(p) - px, V(p) - py);
                px = U(p);
                py = V(p);
            }
            way += std::hypot(line[k].x - px, line[k].y - py);
            if (way > 2.5f * next + 0.012f) {
                own(line[i]);
                own(line[k]);
                continue;
            }
            for (int j = 0; j < std::abs(d); ++j) put(corner(j));
        }
        if (places.size() < 3) return false;
        Scratch::Loop q;
        q.first = static_cast<uint32_t>(s_.loopEdge.size());
        q.count = static_cast<uint32_t>(places.size());
        q.closed = true;
        q.start = q.end = places[0];
        q.origin = s_.before.Find(places[0]);
        for (size_t i = 0; i < places.size(); ++i) s_.loopEdge.push_back({places[i], places[(i + 1) % places.size()], kNone});
        Close(&q);
        q.fate = Fate::Core;
        loops.push_back(q);
        if (!(q.area > 0.0) || !Fill(static_cast<uint32_t>(loops.size() - 1))) {
            loops.back().fate = Fate::Failed;
            return false;
        }
        done(static_cast<uint32_t>(loops.size() - 1), places[0]);
        return true;
    }
    std::vector<std::pair<uint32_t, uint32_t>> bodies_;  // each body's face: its outline, and a place of it

    // One outline and its holes, filled on both sides.
    bool Fill(uint32_t outline) {
        auto& loops = s_.loops;
        std::vector<uint32_t> own{outline};
        double area = loops[outline].area, around = loops[outline].length;
        for (uint32_t i = 0; i < loops.size(); ++i) {
            if (loops[i].fate == Fate::Hole && loops[i].parent == static_cast<int>(outline)) {
                own.push_back(i);
                area += loops[i].area;
                around += loops[i].length;
            }
        }
        if (!(area > 0.0)) return false;
        // The outline its depth is measured from: its own, or the solid's it lies in.
        std::vector<uint32_t> rim = own;
        int top = static_cast<int>(outline);
        while (loops[top].parent >= 0) top = loops[top].parent;
        if (top != static_cast<int>(outline)) {
            rim.assign(1, static_cast<uint32_t>(top));
            for (uint32_t i = 0; i < loops.size(); ++i) {
                if (loops[i].fate == Fate::Hole && loops[i].parent == top) rim.push_back(i);
            }
        }
        const auto& L = loops[outline];
        const float mx = 0.5f * (L.lo[0] + L.hi[0]), my = 0.5f * (L.lo[1] + L.hi[1]);
        const float half = std::max({L.hi[0] - L.lo[0], L.hi[1] - L.lo[1], 1.0e-4f});
        double scale = 1.0;
        while (scale * 2.0 * half < 16777216.0) scale *= 2.0;
        const auto pt = [&](float x, float y) {
            return Pt{std::llround((static_cast<double>(x) - mx) * scale), std::llround((static_cast<double>(y) - my) * scale)};
        };
        Cdt& c = s_.cdt;
        c.Begin();
        s_.cdtPlace.assign(3, kNone);
        s_.capEdge.assign(3, 0.0f);
        s_.next.resize(s_.global.size());
        for (uint32_t i : own) {
            for (uint32_t k = 0; k < loops[i].count; ++k) {
                const uint32_t p = s_.loopEdge[loops[i].first + k].a;
                const int id = c.Point(pt(U(p), V(p)));
                if (id < 3) return false;
                if (static_cast<size_t>(id) >= s_.cdtPlace.size()) {
                    s_.cdtPlace.push_back(p);
                    s_.capEdge.push_back(EdgeDistance(rim, own, U(p), V(p)));
                }
                s_.next[p] = static_cast<uint32_t>(id);
            }
        }
        // Points inside, so the depth has somewhere to rise to: a triangular grid, clear of the outline.
        float h = std::min(static_cast<float>(std::sqrt(area / 120.0)), static_cast<float>(1.5 * area / std::max(1e-9, around)));
        h = std::clamp(h, 0.003f, std::max(0.003f, o_.capSpacing));
        const float w = L.hi[0] - L.lo[0], t = L.hi[1] - L.lo[1];
        while (w * t / (h * h * 0.866f) > 4000.0f) h *= 1.3f;
        const bool square = o_.lattice > 0.0f;
        if (square) h = o_.lattice * (area > 0.04 ? 1.0f : area > 0.008 ? 0.5f : 0.25f);
        while (square && w * t / (h * h) > 4000.0f) h *= 2.0f;
        const int rows = static_cast<int>(t / (h * (square ? 1.0f : 0.866f))) + 2, cols = static_cast<int>(w / h) + 2;
        for (int y = 0; y <= rows; ++y) {
            for (int x = 0; x <= cols; ++x) {
                const float px = square ? (std::ceil(L.lo[0] / h) + static_cast<float>(x)) * h : L.lo[0] + (static_cast<float>(x) - (y & 1 ? 0.25f : 0.75f)) * h;
                const float py = square ? (std::ceil(L.lo[1] / h) + static_cast<float>(y)) * h : L.lo[1] + (y + 0.31f) * h * 0.866f;
                if (px >= L.hi[0] || py >= L.hi[1]) continue;
                bool in = Inside(L, px, py);
                for (size_t k = 1; k < own.size() && in; ++k) in = !Inside(loops[own[k]], px, py);
                if (!in) continue;
                const float d = EdgeDistance(own, own, px, py);
                if (d < (square ? 0.2f : 0.4f) * h) continue;
                const int id = c.Point(pt(px, py));
                if (id < 3) return false;
                if (static_cast<size_t>(id) >= s_.cdtPlace.size()) {
                    s_.cdtPlace.push_back(kNone);
                    s_.capEdge.push_back(&rim == &own || top == static_cast<int>(outline) ? d : EdgeDistance(rim, own, px, py));
                }
            }
        }
        for (uint32_t i : own) {
            for (uint32_t k = 0; k < loops[i].count; ++k) {
                const auto& e = s_.loopEdge[loops[i].first + k];
                if (!c.Edge(static_cast<int>(s_.next[e.a]), static_cast<int>(s_.next[e.b]), 1)) return false;
            }
        }
        c.Winding();
        loops[outline].crossings = c.crossings;
        // A place for every point that is not one yet (the grid's, and where the outline crossed itself).
        std::vector<uint32_t> rimPlace;
        const size_t step = std::max<size_t>(1, loops[outline].count / 48 + 1);
        for (uint32_t i : own) {
            for (uint32_t k = 0; k < loops[i].count; k += static_cast<uint32_t>(step)) {
                rimPlace.push_back(s_.loopEdge[loops[i].first + k].a);
            }
        }
        float deepest = 1.0e-6f;
        for (size_t i = 3; i < c.p.size(); ++i) {
            if (i >= s_.cdtPlace.size()) {
                s_.cdtPlace.push_back(kNone);
                s_.capEdge.push_back(0.0f);
            }
            deepest = std::max(deepest, s_.capEdge[i]);
        }
        const double width = 2.0 * area / std::max(1e-9, around);
        const uint32_t kind = width < (own.size() > 1 ? 0.008 : 0.004) ? kCapShell : kCapFlesh;
        Mesh& cap = b_.meshes[b_.capMesh];
        for (int k = 0; k < 2; ++k) s_.capVertex[k].assign(c.p.size(), kNone);
        const auto vertex = [&](int side, int i) {
            uint32_t& v = s_.capVertex[side][i];
            if (v != kNone) return v;
            if (s_.cdtPlace[i] == kNone) {
                const float x = static_cast<float>(static_cast<double>(c.p[i].x) / scale + mx),
                            y = static_cast<float>(static_cast<double>(c.p[i].y) / scale + my);
                s_.cdtPlace[i] = InnerPlace(rimPlace, x, y, loops[outline].start);
            }
            const uint32_t l = s_.cdtPlace[i];
            v = AddVertex(cap, s_.global[l]);
            const Weld& W = b_.welds[s_.global[l]];
            const M34 m = Blend(W.j, W.w, W.n, s_.palette.data());
            const V3 n = side == 0 ? n_ : n_ * -1.0f;
            V3 bn{m.m[0][0] * n.x + m.m[1][0] * n.y + m.m[2][0] * n.z, m.m[0][1] * n.x + m.m[1][1] * n.y + m.m[2][1] * n.z,
                  m.m[0][2] * n.x + m.m[1][2] * n.y + m.m[2][2] * n.z};
            const float len = Len(bn);
            bn = len > 1.0e-6f ? bn * (1.0f / len) : n;
            const float e = s_.capEdge[i];
            cap.attribute.insert(cap.attribute.end(), {bn.x, bn.y, bn.z, Dot(s_.posed[l], u_), Dot(s_.posed[l], v_), e, e / deepest, kCapUnset, kCapUnset,
                                                       kCapUnset, kCapUnset, kCapUnset, kCapUnset});
            return v;
        };
        double filled = 0.0;
        for (size_t i = 0; i < c.t.size(); ++i) {
            if (c.wind[i] == INT32_MIN || c.wind[i] <= 0) continue;
            const auto& q = c.t[i];
            if (q.v[0] < 3 || q.v[1] < 3 || q.v[2] < 3) continue;
            for (int side = 0; side < 2; ++side) {
                const int e1 = side == 0 ? 1 : 2, e2 = 3 - e1;
                const uint32_t v[3] = {vertex(side, q.v[0]), vertex(side, q.v[e1]), vertex(side, q.v[e2])};
                s_.tri[side].insert(s_.tri[side].end(), v, v + 3);
                s_.triSub[side].push_back(cap.firstSub + kind);
                const uint32_t a = s_.cdtPlace[q.v[0]];
                s_.side[side].Join(a, s_.cdtPlace[q.v[1]]);
                s_.side[side].Join(a, s_.cdtPlace[q.v[2]]);
            }
            filled += 0.5 * static_cast<double>(Cdt::Orient(c.p[q.v[0]], c.p[q.v[1]], c.p[q.v[2]])) / (scale * scale);
            ++r_.capTriangles;
        }
        r_.capArea += static_cast<float>(filled);
        return filled > 0.0;
    }

    float EdgeDistance(const std::vector<uint32_t>& rim, const std::vector<uint32_t>& own, float x, float y) const {
        (void)own;
        float best = 1e30f;
        for (uint32_t i : rim) {
            const auto& q = s_.loops[i];
            for (uint32_t k = 0; k < q.count; ++k) {
                const auto& e = s_.loopEdge[q.first + k];
                const float ax = U(e.a), ay = V(e.a), bx = U(e.b) - ax, by = V(e.b) - ay, px = x - ax, py = y - ay;
                const float l = bx * bx + by * by, t = l > 0.0f ? std::clamp((px * bx + py * by) / l, 0.0f, 1.0f) : 0.0f;
                const float dx = px - bx * t, dy = py - by * t;
                best = std::min(best, dx * dx + dy * dy);
            }
        }
        return std::sqrt(best);
    }

    // A place inside a cap: its joints from the outline around it, the nearer the more.
    uint32_t InnerPlace(const std::vector<uint32_t>& rim, float x, float y, uint32_t with) {
        const V3 posed = u_ * x + v_ * y;
        if (s_.jointAcc.size() < b_.joints) s_.jointAcc.resize(b_.joints);
        s_.jointHit.clear();
        for (uint32_t r : rim) {
            const float dx = U(r) - x, dy = V(r) - y, f = 1.0f / (dx * dx + dy * dy + 1.0e-7f);
            const Weld& W = b_.welds[s_.global[r]];
            for (int k = 0; k < W.n; ++k) {
                bool had = false;
                for (uint32_t h : s_.jointHit) had = had || h == W.j[k];
                if (!had) {
                    s_.jointHit.push_back(W.j[k]);
                    s_.jointAcc[W.j[k]] = 0.0f;
                }
                s_.jointAcc[W.j[k]] += f * W.w[k];
            }
        }
        std::sort(s_.jointHit.begin(), s_.jointHit.end(), [&](uint32_t a, uint32_t b) {
            return s_.jointAcc[a] != s_.jointAcc[b] ? s_.jointAcc[a] > s_.jointAcc[b] : a < b;
        });
        uint16_t j[kMaxInfluences];
        float w[kMaxInfluences];
        const int n = static_cast<int>(std::min<size_t>(s_.jointHit.size(), kMaxInfluences));
        for (int k = 0; k < n; ++k) {
            j[k] = static_cast<uint16_t>(s_.jointHit[k]);
            w[k] = s_.jointAcc[j[k]];
        }
        const uint32_t weld = AddWeld(j, w, n, b_.meshes[b_.capMesh].influences, posed, nullptr, 0.0f);
        const uint32_t l = Local(weld, posed, 0.0f, 0);
        if (with != kNone) s_.before.Join(l, with);
        s_.side[0].Add();
        s_.side[1].Add();
        s_.uv.push_back(x);
        s_.uv.push_back(y);
        return l;
    }

    // --- The parts -------------------------------------------------------------------------------------------

    // Options::sides: what is above and what is below, one child each.
    Status Sides(size_t pieceAt) {
        if (s_.triSub[0].empty() || s_.triSub[1].empty()) return Say(Status::Grazed, "all of it is on one side");
        const size_t whole = b_.Triangles() - b_.pieces[pieceAt].index.size() / 3 + s_.triSub[0].size() + s_.triSub[1].size();
        if (whole > o_.maxTriangles) return Say(Status::TooManyTriangles, "the body's triangles are at their limit");
        const uint32_t parent = b_.pieces[pieceAt].id;
        const int generation = b_.pieces[pieceAt].generation + 1;
        b_.pieces.erase(b_.pieces.begin() + static_cast<std::ptrdiff_t>(pieceAt));
        for (int side = 1; side >= 0; --side) {
            Piece p;
            p.parent = parent;
            p.generation = generation;
            s_.count.assign(b_.subs, 0);
            for (const uint32_t sub : s_.triSub[side]) s_.count[sub] += 3;
            uint32_t n = 0;
            for (uint32_t q = 0; q < b_.subs; ++q) {
                const uint32_t c = s_.count[q];
                if (c) p.ranges.push_back({s_.subMesh[q], q - b_.meshes[s_.subMesh[q]].firstSub, n, c});
                s_.count[q] = n;
                n += c;
            }
            p.index.resize(n);
            for (size_t i = 0; i < s_.triSub[side].size(); ++i) {
                uint32_t& at = s_.count[s_.triSub[side][i]];
                std::memcpy(&p.index[at], &s_.tri[side][3 * i], 12);
                at += 3;
            }
            p.id = b_.nextId++;
            (side ? r_.above : r_.below).push_back(p.id);
            b_.pieces.push_back(std::move(p));
        }
        return Status::Cut;
    }

    Status Parts(size_t pieceAt) {
        struct Kept {
            int side;
            uint32_t cluster;
            double surface;
        };
        std::vector<Kept> kept;
        std::vector<uint32_t> pieceOf[2];  // by shell: its number in `kept`, or kNone
        for (int side = 0; side < 2; ++side) {
            const size_t first = kept.size();
            Shells(side);
            Rest(side);
            auto& shells = s_.shells[side];
            Sets sets;
            sets.Reset(shells.size());
            Cluster(side, &sets);
            Gather(side, &sets);
            // Each cluster's size; the crumbs to what they rest on, or away.
            struct Size {
                double surface = 0.0, volume = 0.0;
                float lo[3] = {1e30f, 1e30f, 1e30f}, hi[3] = {-1e30f, -1e30f, -1e30f};
                bool solid = false, small = false;
            };
            const auto sizes = [&] {
                std::vector<Size> z(shells.size());
                for (uint32_t i = 0; i < shells.size(); ++i) {
                    Size& q = z[sets.Find(i)];
                    const auto& h = shells[i];
                    q.surface += h.surface;
                    double v = 0.0;
                    const bool closed = ClosedShell(h.m, h.surface, &v);
                    q.volume += closed ? v : h.surface * o_.sheet;
                    q.solid = q.solid || h.capped || closed;
                    for (int k = 0; k < 3; ++k) {
                        q.lo[k] = std::min(q.lo[k], h.lo[k]);
                        q.hi[k] = std::max(q.hi[k], h.hi[k]);
                    }
                }
                for (Size& q : z) {
                    const float longest = std::max({q.hi[0] - q.lo[0], q.hi[1] - q.lo[1], q.hi[2] - q.lo[2]});
                    q.small = longest < o_.crumbSize || q.surface < o_.crumbArea || (!q.solid && q.surface < o_.litterArea);
                }
                return z;
            };
            std::vector<Size> z = sizes();
            std::vector<double> best(shells.size(), 0.0);
            std::vector<uint32_t> to(shells.size(), kNone);
            for (const auto& c : s_.contacts) {
                const uint32_t a = sets.Find(c.a), b = sets.Find(c.b);
                if (a == b || z[a].small == z[b].small) continue;
                const uint32_t crumb = z[a].small ? a : b, big = crumb == a ? b : a;
                if (c.ab + c.ba > best[crumb]) {
                    best[crumb] = c.ab + c.ba;
                    to[crumb] = big;
                }
            }
            std::vector<uint8_t> gone(shells.size(), 0);
            for (uint32_t i = 0; i < shells.size(); ++i) {
                if (sets.Find(i) != i || !z[i].small) continue;
                if (to[i] != kNone) {
                    ++r_.merged;
                } else {
                    gone[i] = 1;
                    ++r_.dropped;
                    r_.droppedVolume += static_cast<float>(z[i].volume);
                    r_.droppedArea += static_cast<float>(z[i].surface);
                }
            }
            std::vector<uint32_t> root(shells.size());
            for (uint32_t i = 0; i < shells.size(); ++i) {
                const uint32_t q = sets.Find(i);
                root[i] = gone[q] ? kNone : to[q] != kNone && z[q].small ? sets.Find(to[q]) : q;
            }
            pieceOf[side].assign(shells.size(), kNone);
            std::vector<uint32_t> number(shells.size(), kNone);
            for (uint32_t i = 0; i < shells.size(); ++i) {
                if (root[i] == kNone) continue;
                if (number[root[i]] == kNone) {
                    number[root[i]] = static_cast<uint32_t>(kept.size());
                    kept.push_back({side, root[i], 0.0});
                }
                kept[number[root[i]]].surface += shells[i].surface;
                pieceOf[side][i] = number[root[i]];
            }
            if (kept.size() == first) return Say(Status::Grazed, "one side would only be crumbs");
        }
        if (b_.pieces.size() - 1 + kept.size() > static_cast<size_t>(std::max(1, o_.maxPieces))) {
            return Say(Status::TooManyPieces, "the body's pieces are at their limit");
        }
        const size_t whole = b_.Triangles() - b_.pieces[pieceAt].index.size() / 3 + s_.triSub[0].size() + s_.triSub[1].size();
        if (whole > o_.maxTriangles) return Say(Status::TooManyTriangles, "the body's triangles are at their limit");
        if (Stop()) return Say(Status::Cancelled, "");
        // Every piece's triangles, submesh by submesh.
        const uint32_t subs = b_.subs;
        s_.count.assign(kept.size() * subs + 1, 0);
        const auto pieceOfTri = [&](int side, size_t i) {
            return pieceOf[side][s_.shellOf[side][i]];
        };
        for (int side = 0; side < 2; ++side) {
            for (size_t i = 0; i < s_.triSub[side].size(); ++i) {
                const uint32_t p = pieceOfTri(side, i);
                if (p != kNone) s_.count[p * subs + s_.triSub[side][i]] += 3;
            }
        }
        const Piece was = Piece{b_.pieces[pieceAt].id, 0, b_.pieces[pieceAt].generation, {}, {}, {}, {}, 0, 0, {}, {}, false, {}};
        std::vector<Piece> made(kept.size());
        s_.next.assign(kept.size() * subs, 0);
        for (size_t p = 0; p < kept.size(); ++p) {
            uint32_t n = 0;
            for (uint32_t q = 0; q < subs; ++q) {
                const uint32_t c = s_.count[p * subs + q];
                s_.next[p * subs + q] = n;
                if (c) made[p].ranges.push_back({s_.subMesh[q], q - b_.meshes[s_.subMesh[q]].firstSub, n, c});
                n += c;
            }
            made[p].index.resize(n);
            made[p].parent = was.id;
            made[p].generation = was.generation + 1;
        }
        for (int side = 0; side < 2; ++side) {
            for (size_t i = 0; i < s_.triSub[side].size(); ++i) {
                const uint32_t p = pieceOfTri(side, i);
                if (p == kNone) continue;
                uint32_t& at = s_.next[p * subs + s_.triSub[side][i]];
                std::memcpy(&made[p].index[at], &s_.tri[side][3 * i], 12);
                at += 3;
            }
        }
        for (size_t p = 0; p < kept.size(); ++p) {
            Measure(b_, s_.posed.data(), s_.localOf.data(), at_, o_, &s_.side[kept[p].side], &s_, &made[p]);
        }
        // The largest first on each side, so the first child is the body and the rest what came off it.
        std::vector<uint32_t> order(kept.size());
        for (uint32_t i = 0; i < order.size(); ++i) order[i] = i;
        std::stable_sort(order.begin(), order.end(), [&](uint32_t a, uint32_t b) {
            return kept[a].side != kept[b].side ? kept[a].side > kept[b].side : made[a].volume > made[b].volume;
        });
        b_.pieces.erase(b_.pieces.begin() + static_cast<std::ptrdiff_t>(pieceAt));
        for (uint32_t i : order) {
            made[i].id = b_.nextId++;
            (kept[i].side ? r_.above : r_.below).push_back(made[i].id);
            b_.pieces.push_back(std::move(made[i]));
        }
        return Status::Cut;
    }

    // The loose shells of a side: what its triangles join, caps included.
    void Shells(int side) {
        auto& shells = s_.shells[side];
        shells.clear();
        s_.shellOf[side].resize(s_.triSub[side].size());
        s_.flag.assign(s_.global.size(), 0);
        // Each place's shell, by its root's number.
        s_.next.assign(s_.global.size(), kNone);
        for (size_t i = 0; i < s_.triSub[side].size(); ++i) {
            const uint32_t mi = s_.subMesh[s_.triSub[side][i]];
            const Mesh& m = b_.meshes[mi];
            uint32_t l[3];
            for (int k = 0; k < 3; ++k) l[k] = s_.localOf[m.weld[s_.tri[side][3 * i + k]]];
            uint32_t& number = s_.next[s_.side[side].Find(l[0])];
            if (number == kNone) {
                number = static_cast<uint32_t>(shells.size());
                Scratch::Shell h;
                h.origin = s_.before.Find(l[0]);
                for (int k = 0; k < 3; ++k) {
                    h.lo[k] = 1e30f;
                    h.hi[k] = -1e30f;
                }
                shells.push_back(h);
            }
            s_.shellOf[side][i] = number;
            auto& h = shells[number];
            ++h.triangles;
            h.capped = h.capped || mi == b_.capMesh;
            const V3 a = s_.posed[l[0]], b = s_.posed[l[1]], c = s_.posed[l[2]];
            const V3 n = Cross(b - a, c - a) * 0.5f, x = (a + b + c) * (1.0f / 3.0f);
            const double X[3] = {x.x, x.y, x.z}, N[3] = {n.x, n.y, n.z};
            for (int e = 0; e < 3; ++e) {
                for (int f = 0; f < 3; ++f) h.m[e][f] += X[e] * N[f];
            }
            h.surface += Len(n);
            for (uint32_t q : l) {
                const V3 p = s_.posed[q];
                const float P[3] = {p.x, p.y, p.z};
                for (int k = 0; k < 3; ++k) {
                    h.lo[k] = std::min(h.lo[k], P[k]);
                    h.hi[k] = std::max(h.hi[k], P[k]);
                }
                if (!s_.flag[q]) {
                    s_.flag[q] = 1;
                    h.area += b_.welds[s_.global[q]].area;
                }
            }
        }
    }

    // Which shells of a side rest on which (Weld::near_, where both ends are still here).
    void Rest(int side) {
        s_.contacts.clear();
        s_.contactOf.Begin(1024);
        const auto shell = [&](uint32_t l) { return s_.flag[l] ? s_.next[s_.side[side].Find(l)] : kNone; };
        for (uint32_t l = 0; l < s_.global.size(); ++l) {
            const uint32_t a = shell(l);
            if (a == kNone) continue;
            const Weld& W = b_.welds[s_.global[l]];
            uint32_t last = kNone;
            for (int k = 0; k < 2; ++k) {
                if (W.near_[k] == kNone) continue;
                const uint32_t o = LocalOf(W.near_[k]);
                if (o == kNone) continue;
                const uint32_t b = shell(o);
                if (b == kNone || b == a || b == last) continue;
                last = b;
                uint32_t* at = s_.contactOf.At(Pair(std::min(a, b), std::max(a, b)));
                if (*at == kNone) {
                    *at = static_cast<uint32_t>(s_.contacts.size());
                    s_.contacts.push_back({std::min(a, b), std::max(a, b)});
                }
                auto& c = s_.contacts[*at];
                (a < b ? c.ab : c.ba) += static_cast<double>(W.area) * (W.kin[k] ? 1.0 : 0.25);
            }
        }
        for (auto& c : s_.contacts) {
            const auto& sh = s_.shells[side];
            c.strength = static_cast<float>(std::max(c.ab / std::max(1e-12, sh[c.a].area), c.ba / std::max(1e-12, sh[c.b].area)));
        }
        std::sort(s_.contacts.begin(), s_.contacts.end(), [](const Scratch::Contact& a, const Scratch::Contact& b) {
            return a.strength != b.strength ? a.strength > b.strength : a.a != b.a ? a.a < b.a : a.b < b.b;
        });
    }

    // A limb or a trunk, not a crumb and not a lined cloth (closed too, but nowhere 6 mm thick).
    bool Solid(const Scratch::Shell& h) const {
        const float longest = std::max({h.hi[0] - h.lo[0], h.hi[1] - h.lo[1], h.hi[2] - h.lo[2]});
        if (longest < o_.crumbSize || h.surface < o_.crumbArea) return false;
        double v = 0.0;
        if (!ClosedShell(h.m, h.surface, &v) && !h.capped) return false;
        for (int k = 0; k < 3; ++k) v = std::max(v, h.m[k][k]);  // (one open at an end shows it on the other axes)
        return v > 0.003 * h.surface;
    }

    // What is left loose, though no blade parted it (a hanging plate, a pouch, a boot whose trousers end above it):
    // to the nearest part within Options::reach that follows a joint of its own. Two solid parts of one shell are
    // never brought together here either; two rags of one skirt are, at less than half that distance.
    void Gather(int side, Sets* sets) {
        const auto& sh = s_.shells[side];
        std::vector<uint32_t> roots;
        std::vector<double> surface(sh.size(), 0.0);
        for (uint32_t i = 0; i < sh.size(); ++i) {
            if (sets->Find(i) == i) roots.push_back(i);
            surface[sets->Find(i)] += sh[i].surface;
        }
        if (roots.size() < 2 || roots.size() > 400) return;
        std::vector<std::vector<uint32_t>> origins(sh.size()), some(sh.size());
        for (uint32_t i = 0; i < sh.size(); ++i) origins[sets->Find(i)].push_back(i);
        std::vector<uint8_t> solid(sh.size()), asked;  // asked, by part: 1 a stranger, 2 a rag of the same, 3 a solid one
        for (uint32_t i = 0; i < sh.size(); ++i) solid[i] = Solid(sh[i]);
        struct At {
            V3 p;
            uint32_t weld, shell;
        };
        std::vector<At> field;
        std::vector<uint32_t> seen(sh.size(), 0);
        for (uint32_t l = 0; l < s_.global.size(); ++l) {
            if (!s_.flag[l]) continue;
            const uint32_t h = s_.next[s_.side[side].Find(l)], c = sets->Find(h);
            // Thinned: every part's own first dozen, then one in sixteen.
            const uint32_t n = seen[c]++;
            const uint32_t every = std::max(1u, static_cast<uint32_t>(s_.global.size()) / 2000u);
            if (n >= 12 && n % every) continue;
            const uint32_t w = s_.global[l];
            field.push_back({b_.welds[w].p, w, h});
        }
        for (uint32_t k = 0; k < field.size(); ++k) some[sets->Find(field[k].shell)].push_back(k);
        std::stable_sort(roots.begin(), roots.end(), [&](uint32_t a, uint32_t b) { return surface[a] < surface[b]; });
        roots.pop_back();  // the largest is what the others belong to
        for (uint32_t root : roots) {
            if (sets->Find(root) != root) continue;
            const std::vector<uint32_t>& own = some[root];
            asked.assign(sh.size(), 0);
            const size_t step = own.size() / 16 + 1;
            float best = o_.reach * o_.reach;
            uint32_t to = kNone;
            for (size_t k = 0; k < own.size(); k += step) {
                const At& a = field[own[k]];
                for (const At& b : field) {
                    const V3 d = a.p - b.p;
                    const float dd = Dot(d, d);
                    if (dd >= best) continue;
                    const uint32_t c = sets->Find(b.shell);
                    if (c == root || !Kin(b_.welds[a.weld], b_.welds[b.weld])) continue;
                    if (!asked[c]) {
                        asked[c] = 1;
                        for (uint32_t x : origins[root]) {
                            for (uint32_t y : origins[c]) {
                                if (sh[x].origin == sh[y].origin) asked[c] = std::max<uint8_t>(asked[c], solid[x] && solid[y] ? 3 : 2);
                            }
                        }
                    }
                    if (asked[c] == 3 || (asked[c] == 2 && dd > 0.16f * o_.reach * o_.reach)) continue;
                    best = dd;
                    to = c;
                }
            }
            if (to == kNone) continue;
            const uint32_t keep = std::min(root, to), other = std::max(root, to);
            sets->Join(root, to);
            origins[keep].insert(origins[keep].end(), origins[other].begin(), origins[other].end());
            some[keep].insert(some[keep].end(), some[other].begin(), some[other].end());
        }
    }

    // Shells into pieces, the firmest touch first. Two solid parts of what was one shell were separated by the blade:
    // no third (a skirt round both legs) brings them together again.
    void Cluster(int side, Sets* sets) {
        const auto& sh = s_.shells[side];
        std::vector<std::vector<uint32_t>> origins(sh.size());
        for (uint32_t i = 0; i < sh.size(); ++i) {
            if (Solid(sh[i])) origins[i].push_back(sh[i].origin);
        }
        for (const auto& c : s_.contacts) {
            if (c.strength < 0.10f && std::max(c.ab, c.ba) < 1.0e-3) continue;
            const uint32_t a = sets->Find(c.a), b = sets->Find(c.b);
            if (a == b) continue;
            bool apart = false;
            for (uint32_t x : origins[a]) {
                for (uint32_t y : origins[b]) apart = apart || x == y;
            }
            if (apart) continue;
            const uint32_t keep = std::min(a, b), other = std::max(a, b);
            sets->Join(a, b);
            origins[keep].insert(origins[keep].end(), origins[other].begin(), origins[other].end());
        }
    }
};

}  // namespace detail

// Cuts the living piece `id` by `plane`, in the pose `palette` puts it in now (`joints` of them, at least the
// body's). On Status::Cut the piece is gone from body->pieces and its children are at the end of it; on anything
// else the body is as it was. For a worker thread: some milliseconds (docs/MESH-CUT.md has the numbers).
inline Status Cut(Body* body, uint32_t id, const Plane& plane, const M34* palette, uint32_t joints, const Options& o,
                  Scratch* s, CutReport* r) {
    *r = CutReport{};
    return detail::Cutter(body, o, s, r).Run(id, plane, palette, joints);
}

// Lets a piece go (its owner's lifetime is over). Its vertices stay in the pools: a body dies as one.
inline bool Drop(Body* body, uint32_t id) {
    for (size_t i = 0; i < body->pieces.size(); ++i) {
        if (body->pieces[i].id != id) continue;
        body->pieces.erase(body->pieces.begin() + static_cast<std::ptrdiff_t>(i));
        return true;
    }
    return false;
}

// One of a piece's meshes alone: only its own vertices, numbered from 0, its faces turned as the caller's were.
struct Extracted {
    std::vector<uint32_t> source;  // each vertex's number in body.meshes[mesh]: copy its streams from there
    std::vector<uint32_t> index;
    std::vector<Range> ranges;  // in `index`
};
inline void Extract(const Body& body, const Piece& piece, uint32_t mesh, Extracted* out) {
    out->source.clear();
    out->index.clear();
    out->ranges.clear();
    for (const Range& r : piece.ranges) {
        if (r.mesh != mesh) continue;
        out->ranges.push_back({r.mesh, r.submesh, static_cast<uint32_t>(out->index.size()), r.indexCount});
        out->index.insert(out->index.end(), piece.index.begin() + r.firstIndex, piece.index.begin() + r.firstIndex + r.indexCount);
    }
    out->source = out->index;
    std::sort(out->source.begin(), out->source.end());
    out->source.erase(std::unique(out->source.begin(), out->source.end()), out->source.end());
    for (uint32_t& i : out->index) {
        i = static_cast<uint32_t>(std::lower_bound(out->source.begin(), out->source.end(), i) - out->source.begin());
    }
    if (body.meshes[mesh].clockwise) {
        for (size_t i = 0; i + 2 < out->index.size(); i += 3) std::swap(out->index[i + 1], out->index[i + 2]);
    }
}

// Where a vertex is under a palette (as a skinning shader puts it).
inline V3 Pose(const Mesh& m, uint32_t v, const M34* palette) {
    const float* p = &m.position[static_cast<size_t>(v) * 3];
    return detail::ApplyPoint(detail::Blend(&m.joint[static_cast<size_t>(v) * m.influences],
                                            &m.weight[static_cast<size_t>(v) * m.influences], m.influences, palette),
                              V3{p[0], p[1], p[2]});
}

}  // namespace tsv::meshcut

#pragma pop_macro("small")
