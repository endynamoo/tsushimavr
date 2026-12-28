#pragma once

// Whole-body slicing, the draw: the game's side (docs/MESH-SLICING.md "2026-12-22: really split, in the game's own
// draws"; the pure part, and the two interfaces, in render/SlicePieces.h).
//
// How the game draws one part of a man [static, build v1053.9.1110.1020; the calls also in draw_trace_4.log]:
//   - A draw record (0x80 bytes) names a binding (+0x10), a part (+0x18, 0x20 bytes: its mesh +0, its material +8)
//     and an override (+0x20: streams a compute job skinned before). The two skinned draw loops (sites A +0x647341
//     and B +0xAAFC74, HeadwearGame.cpp's hooks) bind the material, the palette (+0xAAD940) and call +0xAAE0C0.
//   - +0xAAE0C0 binds the MESH's streams (+0x68, a Holder of 0x20 bytes each; +0x9C of them are vertex buffers), its
//     index buffer (+0x78, 16-bit), and calls DrawIndexedInstanced(+0x98 indices, 1, start, 0, 0) at once, on this
//     thread, on this command list. The joints and weights (+0x9E, the last two streams) are read by the vertex
//     shader from the descriptor heap at SV_VertexID.
//   - The mesh is 0xB0 bytes the shaders' constants are also read from: +0x18 its triangles (24 bits; 0 while it is
//     not streamed in: both loops then skip it), +0x20/+0x2C its box, +0x38 the places' offset, +0x44 their scale,
//     +0x4D its detail class, +0x50 its key, +0x58 its indices IN CPU MEMORY, +0x60 its stream table (24 bytes each:
//     data IN CPU MEMORY, format, stride, count), +0x70 how many.
//   - +0x9D3180(mesh) is the game's own maker: every stream and the index buffer from that CPU memory, uploaded with
//     the frame's copies. The file it streams stays mapped while that detail class is loaded.
//
// So a part cut into pieces is a mesh of ours: a copy of the game's 0xB0 bytes with our streams in its table, made by
// the game's own maker. At the two sites the record's part is swapped for ours, on this thread's copy of the record,
// and the palette binder takes the body's palette of pieces (Decap.h's way: a buffer of our own, two of them, the
// last for the motion vectors). Nothing of the game's is written. No hook is added: Headwear's two sites and Decap's
// size, fill and palette hooks call in here, each one atomic load while no body is cut.

#include <atomic>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <memory>
#include <utility>
#include <vector>

#include "render/SlicePieces.h"

namespace tsv::slicedraw {

// --- What the code reads of the game's (rules only, slice_pieces_selftest) -----------------------------

inline constexpr uintptr_t kMeshSize = 0xB0;
inline constexpr uintptr_t kMeshTriangles = 0x18;  // the low 24 bits
inline constexpr uintptr_t kMeshFlags = 0x1C;      // 0x8000: not streamed in
inline constexpr uintptr_t kMeshBox = 0x20, kMeshOffset = 0x38, kMeshScale = 0x44, kMeshClass = 0x4D, kMeshKeyAt = 0x50;
inline constexpr uintptr_t kMeshIndices = 0x58, kMeshTable = 0x60, kMeshHolders = 0x68, kMeshStreams = 0x70;
inline constexpr uintptr_t kMeshIndexHolder = 0x78, kMeshIndexCount = 0x98;
// Where its streams' kinds end: +0x9C the vertex buffers, +0x9E (up to there: what a compute job makes the normals of a
// wounded or a talking face from), +0x9F the joints and weights, +0xA0 the face's shapes. Most have the first and third only.
inline constexpr uintptr_t kMeshInputs = 0x9C, kMeshSkinFirst = 0x9E, kMeshSkinEnd = 0x9F, kMeshLastEnd = 0xA0;
inline constexpr uintptr_t kRecordSize = 0x80, kRecordPart = 0x18, kRecordOverride = 0x20;
inline constexpr uintptr_t kPartSize = 0x20, kPartFlags = 0x10;  // bit 0: hidden

// The maker (+0x9D3180), and in it the call that lets a holder go (+0x7E23A0). Its bytes, once in .text.
inline constexpr uint32_t kMakerRva = 0x9D3180;
inline constexpr char kMakerPattern[] =
    "48 89 5C 24 08 48 89 6C 24 10 48 89 74 24 18 48 89 7C 24 20 41 54 41 56 41 57 48 83 EC 30 8B 71 70 33 ED 48 8B D9 "
    "8B FD 85 F6 74 53";
inline constexpr uint32_t kLetGoAt = 0x60;  // from the maker's start
inline constexpr char kLetGoCall[] = "48 8B 4B 68 48 03 CF E8";

// One part's facts from its mesh's 0xB0 bytes, before its data is copied.
struct MeshFacts {
    float offset[3] = {};
    float scale = 0.0f;
    uint32_t triangles = 0, indices = 0, streams = 0;
    int cls = 0, inputs = 0, skinFirst = 0, skinEnd = 0;
    uint64_t key = 0, indexData = 0, table = 0;
};
inline MeshFacts ReadFacts(const uint8_t mesh[kMeshSize]) {
    MeshFacts f;
    const auto get = [&](uintptr_t at, auto* to) { std::memcpy(to, mesh + at, sizeof(*to)); };
    get(kMeshOffset, &f.offset);
    get(kMeshScale, &f.scale);
    get(kMeshTriangles, &f.triangles);
    f.triangles &= 0xFFFFFFu;
    get(kMeshIndexCount, &f.indices);
    get(kMeshStreams, &f.streams);
    f.cls = mesh[kMeshClass];
    f.inputs = mesh[kMeshInputs];
    f.skinFirst = mesh[kMeshSkinFirst];
    f.skinEnd = mesh[kMeshSkinEnd];
    get(kMeshKeyAt, &f.key);
    get(kMeshIndices, &f.indexData);
    get(kMeshTable, &f.table);
    return f;
}
// Why this mesh cannot be cut now, or null.
inline const char* WhyNot(const MeshFacts& f) {
    if (f.triangles == 0) return "not streamed in";
    if (f.skinEnd <= f.skinFirst) return "not skinned";
    if (f.indexData < 0x10000 || f.table < 0x10000) return "no data in CPU memory";
    if (f.indices < 3 || f.indices % 3 || f.indices > 3000000 || f.triangles != f.indices / 3) return "its index count";
    if (f.streams < 3 || f.streams > static_cast<uint32_t>(kMostStreams)) return "its stream count";
    if (f.inputs < 1 || f.inputs > f.skinFirst || f.skinEnd != f.skinFirst + 2 || f.skinEnd > static_cast<int>(f.streams)) return "its streams' order";
    if (!std::isfinite(f.offset[0] + f.offset[1] + f.offset[2] + f.scale) || f.scale <= 0.0f) return "its scale";
    return nullptr;
}

// The streams a draw reads, moved together: the vertex buffers, then the joints and weights. The binder (+0xAAD940) takes
// nothing else of the mesh; the others are a face's (its lips' shapes, its normals made anew), and the skin of every
// Mongol's head and neck has them: until 2026-12-28 it was left out for that and hung whole beside the pieces. Returns how
// many there are; the joints are at that less two.
inline int OurStreams(StreamEntry* table, const MeshFacts& f) {
    table[f.inputs] = table[f.skinFirst];
    table[f.inputs + 1] = table[f.skinFirst + 1];
    return f.inputs + 2;
}

// The game's mesh bytes made ours: our stream table, holders and counts, and an EMPTY index holder (the copy still
// has the game's own, which the maker would let go).
inline void MakeOurs(uint8_t mesh[kMeshSize], const Packed& p, const void* table, void* holders, const uint8_t emptyHolder[0x20]) {
    const auto put = [&](uintptr_t at, auto v) { std::memcpy(mesh + at, &v, sizeof(v)); };
    const uint32_t indices = static_cast<uint32_t>(p.index.size());
    uint32_t word = 0;
    std::memcpy(&word, mesh + kMeshTriangles, 4);
    put(kMeshTriangles, (word & 0xFF000000u) | ((indices / 3) & 0xFFFFFFu));
    std::memcpy(&word, mesh + kMeshFlags, 4);
    put(kMeshFlags, word & ~0x8000u);
    put(kMeshIndices, reinterpret_cast<uint64_t>(p.index.data()));
    put(kMeshTable, reinterpret_cast<uint64_t>(table));
    put(kMeshHolders, reinterpret_cast<uint64_t>(holders));
    std::memcpy(mesh + kMeshIndexHolder, emptyHolder, 0x20);
    put(kMeshIndexCount, indices);
    const uint8_t streams = static_cast<uint8_t>(p.streams.size()), inputs = static_cast<uint8_t>(streams - 2);
    put(kMeshStreams, static_cast<uint32_t>(streams));
    for (uintptr_t at = kMeshInputs; at < kMeshSkinEnd; ++at) put(at, inputs);
    put(kMeshSkinEnd, streams);
    put(kMeshLastEnd, streams);
}
// The mesh's box, in shares of its scale about its offset: all a place in it can be. His gore's own box is an elbow's.
inline void WholeBox(uint8_t mesh[kMeshSize]) {
    const float box[6] = {-1.0f, -1.0f, -1.0f, 1.0f, 1.0f, 1.0f};
    std::memcpy(mesh + kMeshBox, box, sizeof(box));
}
inline void FillTable(const Packed& p, StreamEntry* table) {
    for (size_t i = 0; i < p.streams.size(); ++i) {
        const Stream& s = p.streams[i];
        const Block& b = p.blocks[static_cast<size_t>(s.block)];
        table[i] = {reinterpret_cast<uint64_t>(b.bytes.data()) + s.offset, s.format, b.stride, p.vertices, 0};
    }
}

// --- The interface to the rest of slicing ----------------------------------------------------------

// What a cut is made from, on the worker: the body's parts as the geometry code wants them. `part[i]` is the
// game's part of parts[i] and cuts[i]; every detail class that is loaded is there (the same body again, coarser).
struct Body {
    std::vector<int> part;
    std::vector<int> cls;
    std::vector<RawMesh> raw;
    std::vector<Decoded> parts;
    std::vector<CutMesh> cuts;     // as cut so far
    std::vector<uint32_t> living;  // the pieces' ids; at first {0}
    std::vector<uint8_t> gore;     // by part: his own gore, hidden until his first cut (Use::gore). None of its triangles is
                                   // drawn: the cutter puts the flesh of the cut faces there
    std::shared_ptr<void> made;    // what ReadyFn made of it, until PrepareFn takes it
    int joints = 0;
};
// The cutter, on the worker thread, never the game's: changes `cuts` and `living`. `rows`: `piece`'s joints as it lies
// now, by joint (12 floats each, cm, the world's), for the piece the cut is for. False: nothing is changed.
using CutFn = bool (*)(void* context, Body& body, uint32_t piece, const float* rows, char* why, size_t size);
// The piece a new one was cut from (for the motion vectors of the frame of the cut).
using ParentFn = uint32_t (*)(void* context, uint32_t piece);

using WaitsFn = bool (*)(void* context);
// On the worker, for one who still lives (Ready): what PrepareFn will need of his copied meshes alone.
using ReadyFn = std::shared_ptr<void> (*)(Body& body);

// Open: on the worker, once, when his meshes are copied. False: he is not cut.
using PrepareFn = bool (*)(void* context, Body& body, const float* rows, char* why, size_t size);

// What the draw keeps of a cut's (the memory its bytes are in).
inline size_t Held(const Body& b) {
    const auto of = [](const auto& v) { return v.capacity() * sizeof(v[0]); };
    size_t n = of(b.raw) + of(b.parts) + of(b.cuts) + of(b.part) + of(b.cls) + of(b.living) + of(b.gore);
    for (const RawMesh& r : b.raw) {
        n += of(r.index) + of(r.streams) + of(r.blocks);
        for (const Block& k : r.blocks) n += of(k.bytes);
    }
    for (const Decoded& d : b.parts) n += of(d.position) + of(d.rawJoint) + of(d.joint) + of(d.weight) + of(d.lane);
    for (const CutMesh& c : b.cuts) {
        n += of(c.added) + of(c.pieces);
        for (const auto& p : c.pieces) n += of(p.index);
    }
    return n;
}

// Someone may still read what a Use's `context` points at. One is counted for each copy of the Use there is: the slot's
// own (from Open or Cut to Drop), each job's (from Post until it has run or was thrown away) and the worker's while it
// runs one. So its owner frees it when `count` is 0 again, and no clock is asked.
class Hold {
public:
    Hold() = default;
    explicit Hold(std::atomic<int>* count) : count_(count) { Take(); }
    Hold(const Hold& o) : count_(o.count_) { Take(); }
    Hold(Hold&& o) noexcept : count_(o.count_) { o.count_ = nullptr; }
    Hold& operator=(Hold o) noexcept {
        std::swap(count_, o.count_);
        return *this;
    }
    ~Hold() {
        if (count_) count_->fetch_sub(1, std::memory_order_acq_rel);
    }

private:
    void Take() {
        if (count_) count_->fetch_add(1, std::memory_order_acq_rel);
    }
    std::atomic<int>* count_ = nullptr;
};

struct Use {
    PrepareFn prepare = nullptr;
    CutFn cut = nullptr;
    PoseFn pose = nullptr;      // SlicePieces.h: every frame, on the game's bone worker
    ParentFn parent = nullptr;
    WaitsFn waits = nullptr;    // asked on the worker when he is prepared: true, a cut waits, and it is made in the same job
    void* context = nullptr;    // stays good as long as `hold` counts
    int gore[2] = {0, 0};       // the parts [from, to) of his gore, copied though they are hidden (Body::gore)
    Hold hold;
};

// The camera update (the game's thread), all of these. `person` is cut for the first time, or again (`piece`: which).
// False with `why`: he is drawn as he is. A cut is on screen 2 to 4 frames later; until then he is drawn as before.
bool Cut(uintptr_t person, uint32_t piece, const Use& use, char* why, size_t size);
inline constexpr uint32_t kAnyPiece = ~0u;  // the cutter knows itself which, and how it lies: its `rows` say nothing
// His meshes are copied and prepared now, for a cut that may come (the game lets go of them as it likes); he is drawn
// as he is until then. Cut comes after, once Look says `ready`.
// Again before his first cut, when some of his were not streamed in then (State::missing: the neck stump the game shows in
// the moment his head comes off): all of it anew, and Cut waits for it as it did for the first.
bool Open(uintptr_t person, const Use& use, char* why, size_t size);
// He may die soon (the blade comes at him, or has hurt him): his meshes are copied and made ready now, on the worker, while
// he lives. Only the worker has them: he is drawn as he is, no hook knows him, and nothing of ours reads him when he is gone.
// Open takes them when he still shows the same; what he shows no more is left out (Body::part -1), what is new is
// State::missing. Two men at most, for 20 s. False: he is ready, or was asked for lately, or he cannot be.
bool Ready(uintptr_t person, const int gore[2], ReadyFn make);
bool MayReady(uintptr_t person);  // Ready would ask the worker: one look, no lock
struct State {
    bool there = false;   // he has a place here; gone when he left, or his first cut or the opening was refused
    bool ready = false;   // Cut may be called
    bool on = false;      // his pieces are drawn
    int refusals = 0;     // of later cuts (his pieces stay as they were)
    bool settled = false;
    int missing = 0;      // shown parts that were not streamed in when he was opened: they hang whole beside his pieces
    size_t cpu = 0, gpu = 0;  // bytes: his meshes and rows with us; the meshes and palettes made for him
};
State Look(uintptr_t person);
// He takes no more cuts: he stays drawn in his pieces, each on its rows, and his meshes' CPU memory is given back.
// False: a cut of his is still on its way, or none is on the screen.
bool Settle(uintptr_t person);
inline constexpr int kMostDrawn = 8;  // men with a place here at once
// Freed on the worker, not in the frame (at once when there is no worker).
void Discard(std::shared_ptr<void> what);
// He is drawn whole again from the next frame, and what was made for him is let go when no frame reads it.
void Drop(uintptr_t person, const char* why);
bool Sliced(uintptr_t person);
// The game takes him out of the world now (+0x698720, DebugTools.cpp's hook), on any thread: nothing of his is drawn or
// written by us from here on. No lock is waited for: the game's mesh maker runs under ours (OnSize). Step does the rest.
void Leave(uintptr_t person);

// --- The game's side -----------------------------------------------------------------------------------

struct ProofWords {
    bool on = false;
    int pieces = 2;           // `halves <n>`: level cuts, evenly between his knees and neck; 2: one at `height`
    float height = 110.0f;    // cm above his feet
    float apart = 30.0f;      // cm between two pieces
    bool caps = true;
    float seconds = 0.0f;     // 0: as long as he is there
};
void Configure(const ProofWords& words);  // slice.txt (SliceProbe.cpp Init), before Install
void Enable();                            // slice.txt `kill`: the same hooks, for SliceKillGame.h
bool Wanted();
void Install(uintptr_t base);
void Remove();
// A killing blow (SliceProbe.cpp NoteBlow): with `halves`, the proof cuts him.
void NoteKill(uintptr_t person, const char* archetype);
void Step(uint64_t now);

inline constexpr int kSiteA = 0, kSiteB = 1;
// The two draw sites (any render thread), for a record that is drawn: what it draws instead.
enum class Swap : uint8_t { None, Mesh, Empty };
struct Swapped {
    uintptr_t record = 0, part = 0, mesh = 0;  // this thread's copies, good until its next record
};
bool Active();  // one atomic load
Swap OnSite(uintptr_t record, Swapped* out);
// Site B's two copies on the stack ([rbp-0x70] the part, [rsp+0x78] the mesh) changed to ours, once they are seen to
// be the ones in the registers. False (nothing written): he is drawn as he is.
bool SiteBKeeps(uintptr_t rbp, uintptr_t rsp, uintptr_t part, uintptr_t mesh, const Swapped& to);

// Decap's hooks. `binding`'s palette was made for a new frame.
void OnSize(uintptr_t binding, uintptr_t person);
// His rows for the frame: `n` of them, relative to the camera.
void OnFill(uintptr_t binding, uintptr_t rows, int32_t n, const float cam[3]);
// The palette's index for this draw, when its part is one of ours. `last`: the last frame's. `pass`: Headwear's.
bool PaletteOf(uintptr_t part, bool last, uint32_t* index);
// The part of the game's that ours stands for (0: not ours).
uintptr_t PartBehind(uintptr_t part);

}  // namespace tsv::slicedraw
