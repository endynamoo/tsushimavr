// Whole-body slicing's draw: the game's side (SliceDraw.h has how the game draws a part and what is swapped;
// docs/MESH-SLICING.md the decision and the live proof's steps).
//
// Threads:
//   - the camera update (the game's thread): Cut, Drop, Step, NoteKill;
//   - our worker (one, below normal): copies his meshes from the game's memory, cuts, packs;
//   - the render threads: OnSize (once a frame for him: makes our meshes with the game's maker, a slice of a frame at
//     a time, and turns a finished cut on), OnSite and PaletteOf (each of his draws), OnFill (his rows are ready).
// A draw reads the slot's `live` layout, which never changes once it is there; the one before it stays for a second
// after it is replaced, then its buffers are let go with the game's own call, which waits for the GPU itself.
#include "game/SliceDraw.h"

#include <windows.h>

#include <atomic>
#include <condition_variable>
#include <cstdio>
#include <memory>
#include <mutex>
#include <thread>

#include "common/Log.h"
#include "core/SigScan.h"
#include "game/DeathProbe.h"  // the person's offsets
#include "game/DecapGame.h"   // the palette's buffers, the flying head's parts
#include "game/HeadwearGame.h"
#include "render/SliceHalve.h"

namespace tsv::slicedraw {
namespace {

using decap::Holder;
constexpr const char* kName = "slice draw";
constexpr uintptr_t kModel = 0x2E8, kJointCount = 0x280, kOwner = 0x68, kFrame = 0x18, kParts = 0x70;
constexpr uintptr_t kResource = 0x48, kBinding = 0x10;
constexpr int kSlots = kMostDrawn;
constexpr int kMostRows = 4096;
constexpr int kMostJoints = decap::kMostPaletteJoints;
constexpr uint32_t kMostBodyVertices = 1500000;
constexpr uint64_t kKeepMs = 1000;    // an old layout is let go this long after the last draw could read it
constexpr uint64_t kNoRowsMs = 1500;  // no rows of his this long after a cut: he is not drawn, given up
constexpr uint64_t kNoRowsOpenMs = 10000;  // nor this long after he was opened: the player may look away
constexpr double kMakeMs = 0.35;      // a frame's share for making our meshes
constexpr uint64_t kSayMs = 700;      // after it is on: the summary
constexpr int kNotCut = -1, kEmpty = -2;

uintptr_t g_base = 0;
using MakerFn = void(__fastcall*)(void* mesh);
using LetGoFn = void(__fastcall*)(Holder* holder);
MakerFn g_maker = nullptr;
LetGoFn g_letGo = nullptr;
std::atomic<bool> g_ready{false}, g_faulted{false};
std::atomic<int> g_active{0};
ProofWords g_words;
bool g_real = false;  // slice.txt `kill` (SliceKillGame.h)

// No C++ objects in these: they must not need unwinding.
bool Read(uintptr_t at, void* out, size_t size) {
    if (at < 0x10000) return false;
    __try {
        std::memcpy(out, reinterpret_cast<const void*>(at), size);
        return true;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
}
template <typename T>
bool ReadValue(uintptr_t at, T* out) {
    return Read(at, out, sizeof(T));
}
bool CallMaker(void* mesh) {
    __try {
        g_maker(mesh);
        return true;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
}
bool CallLetGo(Holder* h) {
    __try {
        g_letGo(h);
        return true;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
}

double Ms() {
    static const double period = [] {
        LARGE_INTEGER f{};
        QueryPerformanceFrequency(&f);
        return 1000.0 / static_cast<double>(f.QuadPart);
    }();
    LARGE_INTEGER now{};
    QueryPerformanceCounter(&now);
    return static_cast<double>(now.QuadPart) * period;
}

// --- What is drawn -------------------------------------------------------------------------------------

// One part as cut: the mesh the game draws.
struct GameMesh {
    alignas(16) uint8_t mesh[kMeshSize + 0x10] = {};  // the game's own bytes, ours put in by MakeOurs
    Holder holders[kMostStreams];
    StreamEntry table[kMostStreams];
    Packed packed;  // its memory is given back once the maker has copied it
    size_t bytes = 0;  // of its streams and indices
    std::atomic<bool> made{false};  // by the game's maker, whose copies are done in that frame:
    std::atomic<uint32_t> madeFrame{0};  // a draw may take it from the next one on
};

struct Layout {
    std::vector<std::shared_ptr<GameMesh>> meshes;
    std::vector<int> order;  // which is made after which: those of the parts he is drawn with now first ...
    size_t first = 0;        // ... this many, and the cut is on; the other detail classes follow in the next frames
    std::vector<int> of;  // by the game's part: an index in `meshes`, kNotCut or kEmpty
    RowTable rows{kMostRows};
    int pieces = 0;
};

struct Slot {
    // The hooks' keys: `binding` is published last and cleared first.
    std::atomic<uintptr_t> binding{0};
    std::atomic<bool> left{false};  // Leave: the slot is not free until Step has seen it
    uintptr_t person = 0;
    int32_t joints = 0;
    std::atomic<Layout*> live{nullptr};
    std::atomic<uint32_t> sizedFrame{0xFFFFFFFFu};
    std::atomic<int> now{0};
    std::atomic<bool> filled[2] = {};
    Holder own[2];  // the pieces' palette, this frame's and the last's; kept for the slot's next man
    bool made = false;

    std::atomic<uint32_t> sized{0}, fills{0}, drawn{0}, empty{0}, whole{0}, main{0}, shadow{0}, other{0}, keptRows{0};
    std::atomic<uint32_t> wholeParts[8] = {};  // the first parts drawn uncut beside the pieces (index + 1)
    std::atomic<uint64_t> seen[(decap::kMostParts + 63) / 64] = {};  // the parts drawn since his last cut was asked

    std::mutex lock;  // all below
    std::shared_ptr<Layout> liveOwned, pending;
    std::shared_ptr<Layout> fresh;  // the layout before, for the first frame of the new one
    std::atomic<bool> turned{false};  // the new layout was turned on this frame: the last palette is written too
    size_t making = 0;
    uint32_t madeFrame = 0;
    double makeMs = 0.0, makeMost = 0.0;
    struct Old {
        std::shared_ptr<Layout> layout;
        uint64_t since = 0;
    };
    std::vector<Old> old;
    std::vector<float> his, hisLast, rows, rowsNext, upload;  // absolute (upload: relative)
    bool hisKnown = false;
    float camera[3] = {}, cameraLast[3] = {};
    Use use;
    bool wantRows = false, busy = false;
    bool opening = false, prepared = false;  // Open
    bool held = false;     // from Start to Free
    bool settled = false;  // Settle: no more cuts
    size_t cpu = 0;        // bytes of `body`, also while the worker has it
    int refusals = 0;
    int missing = 0;       // State::missing
    uint32_t turn = 0;  // this man's, of the slot's
    uint32_t piece = 0;
    uint64_t asked = 0, turnedOn = 0, taken = 0;
    bool said = false;
    std::vector<float> cutRows;  // the piece's joints, as it lay when the cut was asked
    std::unique_ptr<Body> body;  // the worker's own between cuts
    char refused[200] = "";
    float feet = 0.0f;
};
Slot g_slots[kSlots];

int SlotOf(uintptr_t binding) {
    for (int i = 0; i < kSlots; ++i) {
        if (binding && g_slots[i].binding.load(std::memory_order_acquire) == binding) return i;
    }
    return -1;
}
int SlotOfPerson(uintptr_t person) {
    for (int i = 0; i < kSlots; ++i) {
        if (person && g_slots[i].binding.load(std::memory_order_acquire) && g_slots[i].person == person) return i;
    }
    return -1;
}

void Retire(Slot& s, std::shared_ptr<Layout> layout) {
    if (layout) s.old.push_back({std::move(layout), GetTickCount64()});
}

// --- The worker ----------------------------------------------------------------------------------------

struct Job {
    int slot = -1;  // -1: only to free `trash`, or `ready`
    uintptr_t binding = 0;
    uint32_t turn = 0;
    Hold hold;      // the man of the Use, from here until the job has run or was thrown away
    std::shared_ptr<void> trash;
    ReadyFn ready = nullptr;  // one who lives: `person`, `binding`
    uintptr_t person = 0;
    int joints = 0, gore[2] = {0, 0};
    bool tidy = false;        // throw away who was ready too long
};
std::mutex g_jobLock;
std::condition_variable g_jobWake;
std::vector<Job> g_jobs;
bool g_stop = false;
std::thread g_worker;

void Post(Job job) {
    {
        std::lock_guard guard(g_jobLock);
        g_jobs.push_back(std::move(job));
    }
    g_jobWake.notify_one();
}

struct Tally {
    const char* why[12] = {};
    int count[12] = {};
    void Add(const char* w) {
        for (int i = 0; i < 12; ++i) {
            if (!why[i]) why[i] = w;
            if (std::strcmp(why[i], w) != 0) continue;
            ++count[i];
            return;
        }
    }
    void Print(char* out, size_t size) const {
        int used = 0;
        out[0] = '\0';
        for (int i = 0; i < 12 && why[i] && used >= 0 && used < static_cast<int>(size); ++i) {
            used += std::snprintf(out + used, size - static_cast<size_t>(used), "%s%s %d", i ? ", " : "", why[i], count[i]);
        }
    }
};

// His parts, copied from the game's memory: every one that is shown and streamed in, each detail class. The mesh is
// read again after its data: one that changed meanwhile (streamed out) is left out.
bool Snapshot(uintptr_t binding, int joints, const int gore[2], Body* b, std::vector<std::vector<uint8_t>>* heads, int* missing, char* text, size_t size) {
    uintptr_t parts = 0, resource = 0;
    int32_t count = 0;
    if (!ReadValue(binding + kParts, &parts) || !ReadValue(binding + kResource, &resource) ||
        !ReadValue(resource + 8, &count) || count <= 0 || count > decap::kMostParts) {
        std::snprintf(text, size, "his parts are not read");
        return false;
    }
    Tally no;
    int hidden = 0, none = 0, classes[4] = {}, taken = 0, gores = 0;
    uint64_t vertices = 0, bytes = 0;
    for (int p = 0; p < count; ++p) {
        uint8_t part[kPartSize];
        uintptr_t mesh = 0;
        if (!Read(parts + static_cast<uintptr_t>(p) * kPartSize, part, sizeof(part))) continue;
        std::memcpy(&mesh, part, 8);
        if (mesh < 0x10000) {
            ++none;
            continue;
        }
        const bool isGore = p >= gore[0] && p < gore[1];
        if ((part[kPartFlags] & 1) && !isGore) {
            ++hidden;
            continue;
        }
        if (decap::fragment::PartTaken(binding, p)) {
            ++taken;
            continue;
        }
        std::vector<uint8_t> head(kMeshSize), again(kMeshSize);
        if (!Read(mesh, head.data(), kMeshSize)) {
            no.Add("its mesh is not read");
            continue;
        }
        const MeshFacts f = ReadFacts(head.data());
        const char* why = WhyNot(f);
        *missing += f.triangles == 0 && !isGore ? 1 : 0;
        RawMesh raw;
        StreamEntry table[kMostStreams];
        if (!why && !Read(f.table, table, f.streams * sizeof(StreamEntry))) why = "its stream table is not read";
        if (!why) {
            const int ours = OurStreams(table, f);
            PlanStreams(table, ours, ours - 2, ours, &raw, &why);
        }
        if (!why && vertices + raw.vertices > kMostBodyVertices) why = "his meshes are too many";
        for (Block& k : raw.blocks) {
            if (why) break;
            k.bytes.resize(static_cast<size_t>(raw.vertices) * k.stride);
            if (!Read(k.data, k.bytes.data(), k.bytes.size())) why = "its vertices are not in CPU memory";
            bytes += k.bytes.size();
        }
        if (!why) {
            raw.index.resize(f.indices);
            if (!Read(f.indexData, raw.index.data(), raw.index.size() * 2)) why = "its indices are not in CPU memory";
        }
        if (!why && (!Read(mesh, again.data(), kMeshSize) || std::memcmp(head.data(), again.data(), kMeshSize) != 0)) {
            why = "it changed while it was read";
        }
        for (size_t i = 0; i < raw.index.size() && !why; ++i) {
            if (raw.index[i] >= raw.vertices) why = "an index past its vertices";
        }
        if (why) {
            no.Add(why);
            continue;
        }
        std::memcpy(raw.offset, f.offset, sizeof(raw.offset));
        raw.scale = f.scale;
        Decoded d;
        Decode(raw, joints, &d);
        if (d.bad > 0) {
            no.Add("a joint past his skeleton");
            continue;
        }
        vertices += raw.vertices;
        ++classes[f.cls < 3 ? f.cls : 3];
        b->part.push_back(p);
        b->cls.push_back(f.cls);
        b->cuts.push_back(isGore ? CutMesh{} : Whole(raw, 0));
        b->gore.push_back(isGore ? 1 : 0);
        gores += isGore ? 1 : 0;
        b->raw.push_back(std::move(raw));
        b->parts.push_back(std::move(d));
        heads->push_back(std::move(head));
    }
    b->living = {0};
    b->joints = joints;
    int simulated = 0;
    for (const Decoded& d : b->parts) simulated += d.simulated;
    int lost = 0;
    const int bound = Rebind(&b->parts, &lost);
    char refused[400];
    no.Print(refused, sizeof(refused));
    std::snprintf(text, size,
                  "%d of his %d parts copied from CPU memory (classes 0/1/2/more: %d/%d/%d/%d), %llu vertices, %.1f MB; "
                  "%d simulated vertices (%d particles bound to the skeleton, %d to nothing); left out: %d hidden, %d with "
                  "no mesh, %d the flying head's%s%s; %d part(s) of his own gore for the faces",
                  static_cast<int>(b->parts.size()), count, classes[0], classes[1], classes[2], classes[3],
                  static_cast<unsigned long long>(vertices), static_cast<double>(bytes) / 1048576.0, simulated, bound, lost,
                  hidden, none, taken, refused[0] ? ", " : "", refused, gores);
    return static_cast<int>(b->parts.size()) > gores;
}

bool SameCut(const CutMesh& a, const CutMesh& b) {
    if (a.added.size() != b.added.size() || a.pieces.size() != b.pieces.size()) return false;
    for (size_t i = 0; i < a.pieces.size(); ++i) {
        if (a.pieces[i].id != b.pieces[i].id || a.pieces[i].index != b.pieces[i].index) return false;
    }
    return true;
}

// The heads (the game's 0xB0 bytes) of each body's parts, by slot: the worker's.
std::vector<std::vector<uint8_t>> g_heads[kSlots];

// Those made ready while they live (Ready): the worker's own, whatever becomes of them.
struct Kept {
    uintptr_t person = 0, binding = 0;
    int joints = 0;
    uint64_t since = 0;
    std::unique_ptr<Body> body;
    std::vector<std::vector<uint8_t>> heads;
};
constexpr uint64_t kReadyMs = 20000;
Kept g_kept[2];
std::atomic<int> g_keptCount{0};
std::atomic<bool> g_readying{false};  // a job of theirs waits or runs
void CountKept() {
    int n = 0;
    for (const Kept& k : g_kept) n += k.body ? 1 : 0;
    g_keptCount.store(n, std::memory_order_relaxed);
}
void Tidy() {
    const uint64_t now = GetTickCount64();
    for (Kept& k : g_kept) {
        if (k.body && now - k.since > kReadyMs) k = Kept{};
    }
    CountKept();
}
void MakeReady(const Job& job) {
    Tidy();
    const double t0 = Ms();
    Kept* to = &g_kept[0];
    for (Kept& k : g_kept) {
        if (k.body && k.binding == job.binding) {
            to = &k;
            break;
        }
        if (!k.body || (to->body && k.since < to->since)) to = &k;
    }
    *to = Kept{};
    auto body = std::make_unique<Body>();
    std::vector<std::vector<uint8_t>> heads;
    char text[900] = "";
    int missing = 0;
    if (Snapshot(job.binding, job.joints, job.gore, body.get(), &heads, &missing, text, sizeof(text))) {
        const double t1 = Ms();
        body->made = job.ready(*body);
        if (body->made) {
            Log("%s: %llX is made READY for a cut while he lives: %d parts, %.1f MB of his meshes (copied in %.1f ms, prepared in %.1f ms on the "
                "worker)",
                kName, static_cast<unsigned long long>(job.person), static_cast<int>(body->parts.size()), static_cast<double>(Held(*body)) / 1048576.0,
                t1 - t0, Ms() - t1);
            to->person = job.person;
            to->binding = job.binding;
            to->joints = job.joints;
            to->since = GetTickCount64();
            to->body = std::move(body);
            to->heads = std::move(heads);
        }
    }
    CountKept();
}
// What was made ready of him, when he still shows it: the same meshes at the same places. Null: he is copied now.
std::unique_ptr<Body> TakeReady(uintptr_t person, uintptr_t binding, int joints, const int gore[2], std::vector<std::vector<uint8_t>>* heads, int* missing,
                                char* text, size_t size) {
    Tidy();
    for (Kept& k : g_kept) {
        if (!k.body || k.binding != binding || k.person != person || k.joints != joints) continue;
        Kept kept = std::move(k);
        k = Kept{};
        CountKept();
        uintptr_t parts = 0, resource = 0;
        int32_t count = 0;
        if (!ReadValue(binding + kParts, &parts) || !ReadValue(binding + kResource, &resource) || !ReadValue(resource + 8, &count) || count <= 0 ||
            count > decap::kMostParts) {
            return nullptr;
        }
        std::vector<int> of(static_cast<size_t>(count), -1);
        std::vector<uint8_t> still(kept.body->part.size(), 0);
        for (size_t i = 0; i < kept.body->part.size(); ++i) {
            if (kept.body->part[i] < count) of[static_cast<size_t>(kept.body->part[i])] = static_cast<int>(i);
        }
        int same = 0, fresh = 0, gone = 0;
        for (int p = 0; p < count; ++p) {
            uint8_t part[kPartSize], head[kMeshSize];
            uintptr_t mesh = 0;
            if (!Read(parts + static_cast<uintptr_t>(p) * kPartSize, part, sizeof(part))) return nullptr;
            std::memcpy(&mesh, part, 8);
            const bool isGore = p >= gore[0] && p < gore[1];
            if (mesh < 0x10000 || ((part[kPartFlags] & 1) && !isGore) || decap::fragment::PartTaken(binding, p) || !Read(mesh, head, kMeshSize)) continue;
            const MeshFacts now = ReadFacts(head);
            const int i = of[static_cast<size_t>(p)];
            if (i >= 0) {
                const MeshFacts was = ReadFacts(kept.heads[static_cast<size_t>(i)].data());
                if (now.key == was.key && now.table == was.table && now.indexData == was.indexData && now.indices == was.indices &&
                    now.triangles == was.triangles && now.streams == was.streams && (kept.body->gore[static_cast<size_t>(i)] != 0) == isGore) {
                    std::memcpy(kept.heads[static_cast<size_t>(i)].data(), head, kMeshSize);
                    still[static_cast<size_t>(i)] = 1;
                    ++same;
                    continue;
                }
            }
            if (isGore) return nullptr;  // his faces want it
            if (now.triangles == 0 || !WhyNot(now)) ++fresh;
        }
        if (same == 0 || fresh * 4 > same) return nullptr;
        for (size_t i = 0; i < still.size(); ++i) {
            if (still[i]) continue;
            kept.body->part[i] = -1;
            kept.body->cuts[i] = CutMesh{};
            ++gone;
        }
        *heads = std::move(kept.heads);
        *missing = fresh;
        std::snprintf(text, size, "was made ready %.1f s ago: %d parts as they were, %d he shows no more, %d new", static_cast<double>(GetTickCount64() - kept.since) / 1000.0,
                      same, gone, fresh);
        return std::move(kept.body);
    }
    return nullptr;
}

void Run(const Job& job) {
    Slot& s = g_slots[job.slot];
    std::unique_ptr<Body> body;
    std::shared_ptr<Layout> before;
    std::vector<float> rows;
    Use use;
    uint32_t piece = 0;
    int joints = 0;
    unsigned long long person = 0;
    bool opening = false;
    // Under s.lock: he is there still, and it is this man (a slot, and a binding's address, are used again).
    const auto still = [&] { return s.binding.load(std::memory_order_acquire) == job.binding && s.turn == job.turn; };
    const auto stillNow = [&] {
        std::lock_guard guard(s.lock);
        return still();
    };
    {
        std::lock_guard guard(s.lock);
        if (!still() || !s.busy) return;
        opening = s.opening;
        body = std::move(s.body);
        before = s.liveOwned;
        rows = s.cutRows;
        use = s.use;
        piece = s.piece;
        joints = s.joints;
        person = static_cast<unsigned long long>(s.person);
    }
    const auto refuse = [&](const char* why) {
        std::lock_guard guard(s.lock);
        if (!still()) return;
        s.body = std::move(body);
        s.busy = false;
        ++s.refusals;
        std::snprintf(s.refused, sizeof(s.refused), "%s", why);
    };
    const double t0 = Ms();
    char text[900] = "";
    if (!body) {
        g_heads[job.slot].clear();
        int missing = 0;
        body = TakeReady(static_cast<uintptr_t>(person), job.binding, joints, use.gore, &g_heads[job.slot], &missing, text, sizeof(text));
        bool ok = body != nullptr;
        if (!body) {
            body = std::make_unique<Body>();
            ok = Snapshot(job.binding, joints, use.gore, body.get(), &g_heads[job.slot], &missing, text, sizeof(text));
        }
        Log("%s: %llX %s%s (%.1f ms on the worker)", kName, person,
            ok ? "" : "NOT cut: ", text, Ms() - t0);
        if (!ok) {
            body.reset();
            return refuse("none of his parts could be copied");
        }
        std::lock_guard guard(s.lock);
        if (still()) s.missing = missing;
    }
    // The copy may take long (460 ms once): he may have left meanwhile. His Man is there all the same (`use.hold`).
    if (!stillNow()) return;
    if (opening) {
        const double t = Ms();
        char why[200] = "";
        if (use.prepare && !use.prepare(use.context, *body, rows.data(), why, sizeof(why))) {
            return refuse(why[0] ? why : "his meshes could not be prepared");
        }
        const size_t cpu = Held(*body);
        Log("%s: %llX is OPEN for a cut: %s (%.1f ms on the worker)", kName, person, why, Ms() - t);
        const bool waits = use.waits && use.waits(use.context);
        std::lock_guard guard(s.lock);
        if (!still()) return;
        s.cpu = cpu;
        s.opening = false;
        s.prepared = true;
        if (!waits) {
            s.body = std::move(body);
            s.busy = false;
            return;
        }
        // The stroke that killed him waits already: on with it.
    }
    const double t1 = Ms();
    const std::vector<CutMesh> was = body->cuts;
    const std::vector<uint32_t> wasLiving = body->living;
    char why[200] = "";
    if (!stillNow()) return;
    if (!use.cut || !use.cut(use.context, *body, piece, rows.data(), why, sizeof(why))) {
        body->cuts = was;
        body->living = wasLiving;
        return refuse(why[0] ? why : "the cut was refused");
    }
    const double t2 = Ms();
    auto next = std::make_shared<Layout>();
    next->pieces = static_cast<int>(body->living.size());
    if (before) next->rows = before->rows;
    next->rows.Keep(body->living);
    const char* no = nullptr;
    for (const uint32_t id : body->living) {
        if (next->rows.Find(id)) continue;
        if (!next->rows.Add(id, JointsOf(id, body->parts, body->cuts))) no = "the palette has no room for another piece (or it has no triangles)";
    }
    int most = 0;
    for (const int p : body->part) most = p > most ? p : most;
    next->of.assign(static_cast<size_t>(most) + 1, kNotCut);
    size_t made = 0, bytes = 0;
    uint32_t vertices = 0, added = 0;
    int clamped = 0;
    for (size_t i = 0; i < body->parts.size() && !no; ++i) {
        const int part = body->part[i];
        if (part < 0) continue;  // he shows it no more (TakeReady)
        const int had = before && part < static_cast<int>(before->of.size()) ? before->of[static_cast<size_t>(part)] : kNotCut;
        if (had >= 0 && SameCut(was[i], body->cuts[i])) {
            next->of[static_cast<size_t>(part)] = static_cast<int>(next->meshes.size());
            next->meshes.push_back(before->meshes[static_cast<size_t>(had)]);
            continue;
        }
        auto m = std::make_shared<GameMesh>();
        if (!Pack(body->raw[i], body->parts[i], body->cuts[i], next->rows, &m->packed, &no)) break;
        if (m->packed.index.empty()) {
            next->of[static_cast<size_t>(part)] = kEmpty;
            continue;
        }
        std::memcpy(m->mesh, g_heads[job.slot][i].data(), kMeshSize);
        const Holder none;
        uint8_t emptyHolder[0x20];
        std::memcpy(emptyHolder, &none, sizeof(emptyHolder));
        FillTable(m->packed, m->table);
        MakeOurs(m->mesh, m->packed, m->table, m->holders, emptyHolder);
        if (body->gore[i]) WholeBox(m->mesh);
        m->bytes = m->packed.Bytes();
        bytes += m->bytes;
        vertices += m->packed.vertices;
        added += m->packed.added;
        clamped += m->packed.clamped;
        ++made;
        next->of[static_cast<size_t>(part)] = static_cast<int>(next->meshes.size());
        next->meshes.push_back(std::move(m));
    }
    if (no) {
        body->cuts = was;
        body->living = wasLiving;
        return refuse(no);
    }
    // A man is drawn in one detail class, two with his shadow: theirs are made first, and he is in pieces some frames
    // sooner. His gore was hidden until now, so its parts go with the class he is seen in.
    std::vector<uint8_t> now(next->meshes.size(), 0);
    std::vector<int> seenClass;
    const auto seen = [&](int part) { return part >= 0 && (s.seen[part >> 6].load(std::memory_order_relaxed) >> (part & 63)) & 1; };
    for (size_t i = 0; i < body->parts.size(); ++i) {
        if (seen(body->part[i]) && std::find(seenClass.begin(), seenClass.end(), body->cls[i]) == seenClass.end()) seenClass.push_back(body->cls[i]);
    }
    for (size_t i = 0; i < body->parts.size(); ++i) {
        const int at = body->part[i] >= 0 ? next->of[static_cast<size_t>(body->part[i])] : kNotCut;
        if (at < 0) continue;
        now[static_cast<size_t>(at)] = seenClass.empty() || std::find(seenClass.begin(), seenClass.end(), body->cls[i]) != seenClass.end();
    }
    for (const int turn : {1, 0}) {
        for (size_t i = 0; i < now.size(); ++i) {
            if (now[i] == turn) next->order.push_back(static_cast<int>(i));
        }
        if (turn == 1) next->first = next->order.size();
    }
    Log("%s: %llX cut into %d pieces: %s; cut %.1f ms, packed %.1f ms (the worker's): %d parts to make (%.1f MB, %u vertices, %u "
        "more than his own, %d put back in their box), %d kept, %d rows of the palette; the %d he is drawn with first",
        kName, person, next->pieces, why, t2 - t1, Ms() - t2, static_cast<int>(made),
        static_cast<double>(bytes) / 1048576.0, vertices, added, clamped, static_cast<int>(next->meshes.size() - made),
        next->rows.end(), static_cast<int>(next->first));
    const size_t cpu = Held(*body);
    std::lock_guard guard(s.lock);
    if (!still()) return;
    s.cpu = cpu;
    s.body = std::move(body);
    s.pending = std::move(next);
    s.making = 0;
    s.makeMs = s.makeMost = 0.0;
}

void Worker() {
    SetThreadPriority(GetCurrentThread(), THREAD_PRIORITY_BELOW_NORMAL);
    for (;;) {
        Job job;
        {
            std::unique_lock lock(g_jobLock);
            g_jobWake.wait(lock, [] { return g_stop || !g_jobs.empty(); });
            if (g_stop) return;
            // The dead first: one who still lives can wait.
            auto next = std::find_if(g_jobs.begin(), g_jobs.end(), [](const Job& j) { return !j.ready; });
            if (next == g_jobs.end()) next = g_jobs.begin();
            job = std::move(*next);
            g_jobs.erase(next);
        }
        try {
            if (job.ready) {
                MakeReady(job);
                g_readying.store(false, std::memory_order_release);
            }
            if (job.tidy) Tidy();
            if (job.slot < 0) continue;  // its trash goes with it
            Run(job);
        } catch (...) {  // no memory
            g_faulted.store(true, std::memory_order_relaxed);
        }
    }
}

// --- The proof (slice.txt `halves`) ---------------------------------------------------------------------

bool ProofCut(void*, Body& b, uint32_t, const float* rows, char* why, size_t size) {
    // His feet: the lowest of his joints as posed.
    float feet = 1.0e30f, top = -1.0e30f;
    for (size_t i = 0; i < b.parts.size(); ++i) {
        const Decoded& d = b.parts[i];
        for (uint32_t v = 0; v < d.Vertices(); v += 7) {
            float p[3];
            Posed(rows, &d.joint[size_t{4} * v], &d.weight[size_t{4} * v], &d.position[size_t{3} * v], p);
            if (!std::isfinite(p[2])) continue;
            feet = std::fmin(feet, p[2]);
            top = std::fmax(top, p[2]);
        }
    }
    const int cuts = g_words.pieces - 1;
    int used = 0, loops = 0, open = 0;
    uint32_t id = 0;
    for (int k = 0; k < cuts; ++k) {
        const float h = cuts == 1 ? g_words.height : 45.0f + (k + 1) * (150.0f - 45.0f) / static_cast<float>(cuts + 1);
        const float at[3] = {0.0f, 0.0f, feet + h}, up[3] = {0.0f, 0.0f, 1.0f};
        const HalveReport r = Halve(b.parts, &b.cuts, id, id + 1, id, at, up, rows, g_words.caps);
        if (!r.cut()) continue;
        loops += r.loops;
        open += r.open;
        b.living.push_back(++id);
        if (used >= 0 && used < static_cast<int>(size)) {
            used += std::snprintf(why + used, size - static_cast<size_t>(used), "%s%.0f cm", used ? ", " : "level at ", h);
        }
    }
    if (id == 0) {
        std::snprintf(why, size, "no plane crossed him (he is %.0f cm high as he stands or lies)", top - feet);
        return false;
    }
    if (used >= 0 && used < static_cast<int>(size)) {
        std::snprintf(why + used, size - static_cast<size_t>(used), " above his feet (he is %.0f cm high now), %d lines closed, %d open",
                      top - feet, loops, open);
    }
    return true;
}
// Every piece follows his own body, lifted by its number times `apart`.
bool ProofPose(void*, uint32_t piece, const uint16_t* joint, int n, const float* his, int hisJoints, float* out) {
    const float up = static_cast<float>(piece) * g_words.apart;
    for (int k = 0; k < n; ++k) {
        if (joint[k] >= hisJoints) return false;
        std::memcpy(out + static_cast<size_t>(k) * kRowFloats, his + static_cast<size_t>(joint[k]) * kRowFloats, kRowBytes);
        out[static_cast<size_t>(k) * kRowFloats + 11] += up;
    }
    return true;
}
uint32_t ProofParent(void*, uint32_t piece) { return piece > 0 ? piece - 1 : 0; }

// This thread's record, its part and what they stand for (OnSite to the palette's hooks).
struct Drawing {
    alignas(16) uint8_t record[kRecordSize];
    alignas(16) uint8_t part[kPartSize];
    uintptr_t behind = 0, binding = 0;
    int slot = -1;
};
thread_local Drawing t_drawing;

}  // namespace

// --- Public ------------------------------------------------------------------------------------------

void Configure(const ProofWords& words) { g_words = words; }
void Enable() { g_real = true; }
bool Wanted() { return g_words.on || g_real; }
bool Active() { return g_active.load(std::memory_order_relaxed) > 0; }

void Install(uintptr_t base) {
    g_base = base;
    if (!Wanted()) return;
    IMAGE_DOS_HEADER dos{};
    IMAGE_NT_HEADERS64 nt{};
    uint32_t begin = 0, size = 0, image = 0;
    if (ReadValue(base, &dos) && ReadValue(base + static_cast<uintptr_t>(dos.e_lfanew), &nt)) {
        image = nt.OptionalHeader.SizeOfImage;
        const uintptr_t first = base + static_cast<uintptr_t>(dos.e_lfanew) + offsetof(IMAGE_NT_HEADERS64, OptionalHeader) +
                                nt.FileHeader.SizeOfOptionalHeader;
        for (int k = 0; k < nt.FileHeader.NumberOfSections; ++k) {
            IMAGE_SECTION_HEADER sec{};
            if (ReadValue(first + static_cast<uintptr_t>(k) * sizeof(sec), &sec) && std::memcmp(sec.Name, ".text", 6) == 0) {
                begin = sec.VirtualAddress;
                size = sec.Misc.VirtualSize;
            }
        }
    }
    uint32_t maker = 0;
    if (image > kMakerRva + 0x200 && decap::PatternAt(reinterpret_cast<const uint8_t*>(base + kMakerRva), kMakerPattern)) {
        maker = kMakerRva;
    } else if (size) {
        sigs::Pattern p;
        size_t where[2] = {};
        if (sigs::Parse(kMakerPattern, p) &&
            sigs::FindAll(reinterpret_cast<const uint8_t*>(base + begin), size, p, where, 1) == 1) {
            maker = begin + static_cast<uint32_t>(where[0]);
        }
    }
    const auto fetch = [&](uint32_t rva, size_t n) -> const uint8_t* {
        return static_cast<uint64_t>(rva) + n <= image ? reinterpret_cast<const uint8_t*>(base + rva) : nullptr;
    };
    const uint32_t letGo = maker ? decap::CallTarget(fetch, maker + kLetGoAt, kLetGoCall) : 0;
    g_maker = maker ? reinterpret_cast<MakerFn>(base + maker) : nullptr;
    g_letGo = letGo ? reinterpret_cast<LetGoFn>(base + letGo) : nullptr;
    const bool ok = maker && letGo && decap::fragment::PaletteReady();
    if (ok) {
        g_stop = false;
        g_worker = std::thread(Worker);
    }
    g_ready.store(ok, std::memory_order_release);
    char what[120] = "slice.txt `kill`: a man killed by the player's blade is cut where it goes through him";
    if (g_words.on) {
        std::snprintf(what, sizeof(what), "slice.txt `halves`: the next enemy a blade kills is drawn as %d pieces, %.0f cm apart",
                      g_words.pieces, g_words.apart);
    }
    Log("%s: %s: the game's mesh maker +0x%X, its let-go +0x%X, the palettes' hooks %s; %s", kName,
        ok ? "ready" : "NOT ready (nothing is cut)", maker, letGo, decap::fragment::PaletteReady() ? "made" : "NOT made", what);
}

void Remove() {
    g_ready.store(false, std::memory_order_release);
    for (Slot& s : g_slots) {
        if (s.binding.exchange(0, std::memory_order_acq_rel)) g_active.fetch_sub(1, std::memory_order_relaxed);
    }
    if (g_worker.joinable()) {
        {
            std::lock_guard guard(g_jobLock);
            g_stop = true;
        }
        g_jobWake.notify_all();
        g_worker.join();
    }
    std::vector<Job> left;  // thrown away
    {
        std::lock_guard guard(g_jobLock);
        left.swap(g_jobs);
    }
    for (Kept& k : g_kept) k = Kept{};
    CountKept();
}

void Discard(std::shared_ptr<void> what) {
    if (!what || !g_worker.joinable()) return;
    Job job;
    job.trash = std::move(what);
    Post(std::move(job));
}

bool Sliced(uintptr_t person) { return SlotOfPerson(person) >= 0; }

namespace {
bool Start(uintptr_t person, uint32_t piece, const Use& use, bool opening, char* why, size_t size) {
    const auto refuse = [&](const char* w) {
        std::snprintf(why, size, "%s", w);
        return false;
    };
    if (!g_ready.load(std::memory_order_acquire)) return refuse("the game's calls were not found");
    if (g_faulted.load(std::memory_order_relaxed)) return refuse("a fault earlier: no more cuts until the game restarts");
    int i = SlotOfPerson(person);
    if (i >= 0) {  // again
        Slot& s = g_slots[i];
        std::lock_guard guard(s.lock);
        if (opening && (s.liveOwned || !s.prepared || s.missing == 0)) return refuse("he is open already");
        if (s.settled) return refuse("he has settled: no more cuts");
        if (s.busy || s.pending || s.fresh || (!s.liveOwned && !s.prepared)) return refuse("his last cut is not on yet");
        if (piece == kAnyPiece) {
            s.cutRows.assign(static_cast<size_t>(s.joints) * kRowFloats, 0.0f);
        } else if (!s.liveOwned) {  // the first cut of a man opened before
            if (piece != 0) return refuse("no such piece");
            s.cutRows.assign(s.his.begin(), s.his.begin() + static_cast<std::ptrdiff_t>(s.joints) * kRowFloats);
        } else {
            const RowTable::Blk* b = s.liveOwned->rows.Find(piece);
            if (!b) return refuse("no such piece");
            s.cutRows.assign(static_cast<size_t>(s.joints) * kRowFloats, 0.0f);
            for (size_t k = 0; k < b->joint.size(); ++k) {
                if (b->joint[k] >= s.joints) continue;
                std::memcpy(&s.cutRows[static_cast<size_t>(b->joint[k]) * kRowFloats],
                            &s.rows[(static_cast<size_t>(b->base) + k) * kRowFloats], kRowBytes);
            }
        }
        if (opening) {  // all of it anew; the old copy is freed on the worker
            Discard(std::shared_ptr<Body>(std::move(s.body)));
            s.opening = true;
            s.prepared = false;
            s.cpu = 0;
        }
        s.use = use;
        s.piece = piece;
        s.busy = true;
        s.asked = GetTickCount64();
        for (auto& w : s.seen) w.store(0, std::memory_order_relaxed);
        Post({i, s.binding.load(std::memory_order_relaxed), s.turn, s.use.hold, nullptr});
        return true;
    }
    uintptr_t binding = 0, owner = 0;
    int32_t withRoot = 0;
    if (!ReadValue(person + kModel, &binding) || binding < 0x10000 || !ReadValue(binding + kOwner, &owner) || owner != person) {
        return refuse("his render model's owner is not him");
    }
    if (!ReadValue(person + kJointCount, &withRoot) || withRoot < 2 || withRoot - 1 > kMostJoints) {
        return refuse("his joint count is not read");
    }
    const auto taken = [](const Slot& s) { return s.binding.load(std::memory_order_acquire) || s.left.load(std::memory_order_acquire); };
    for (i = 0; i < kSlots && taken(g_slots[i]); ++i) {
    }
    if (i == kSlots) return refuse("eight bodies are cut already");
    Slot& s = g_slots[i];
    {
        std::lock_guard guard(s.lock);
        s.person = person;
        s.joints = withRoot - 1;
        s.live.store(nullptr, std::memory_order_relaxed);
        s.liveOwned.reset();
        s.pending.reset();
        s.fresh.reset();
        s.turned.store(false, std::memory_order_relaxed);
        s.hisKnown = s.said = false;
        s.body.reset();
        s.his.assign(static_cast<size_t>(kMostJoints) * kRowFloats, 0.0f);
        s.hisLast = s.his;
        s.rows.assign(static_cast<size_t>(kMostRows) * kRowFloats, 0.0f);
        s.rowsNext = s.upload = s.rows;
        s.use = use;
        s.piece = piece;
        s.wantRows = true;
        s.busy = true;
        s.opening = opening;
        s.prepared = s.settled = false;
        s.held = true;
        s.cpu = 0;
        s.refusals = s.missing = 0;
        ++s.turn;
        s.asked = s.taken = GetTickCount64();
        s.turnedOn = 0;
        s.refused[0] = '\0';
        for (auto* c : {&s.sized, &s.fills, &s.drawn, &s.empty, &s.whole, &s.main, &s.shadow, &s.other, &s.keptRows}) {
            c->store(0, std::memory_order_relaxed);
        }
        for (auto& c : s.wholeParts) c.store(0, std::memory_order_relaxed);
        for (auto& w : s.seen) w.store(0, std::memory_order_relaxed);
        for (auto& f : s.filled) f.store(false, std::memory_order_relaxed);
        s.sizedFrame.store(0xFFFFFFFFu, std::memory_order_relaxed);
    }
    s.binding.store(binding, std::memory_order_release);
    g_active.fetch_add(1, std::memory_order_relaxed);
    return true;
}
}  // namespace

namespace {
struct Asked {
    uintptr_t person = 0;
    uint64_t at = 0;
};
Asked g_asked[8];  // the camera's
int g_askedNext = 0;
uint64_t g_readyAt = 0;
}  // namespace
bool MayReady(uintptr_t person) {
    if (!g_ready.load(std::memory_order_acquire) || g_faulted.load(std::memory_order_relaxed) || g_readying.load(std::memory_order_acquire)) return false;
    const uint64_t now = GetTickCount64();
    if (now - g_readyAt < 250 || SlotOfPerson(person) >= 0) return false;
    for (const Asked& a : g_asked) {
        if (a.person == person && now - a.at < kReadyMs / 2) return false;
    }
    return true;
}
bool Ready(uintptr_t person, const int gore[2], ReadyFn make) {
    if (!MayReady(person)) return false;
    Job job;
    uintptr_t owner = 0;
    int32_t withRoot = 0;
    if (!ReadValue(person + kModel, &job.binding) || job.binding < 0x10000 || !ReadValue(job.binding + kOwner, &owner) || owner != person ||
        !ReadValue(person + kJointCount, &withRoot) || withRoot < 2 || withRoot - 1 > kMostJoints) {
        return false;
    }
    g_readyAt = GetTickCount64();
    g_asked[g_askedNext] = {person, g_readyAt};
    g_askedNext = (g_askedNext + 1) % 8;
    job.ready = make;
    job.person = person;
    job.joints = withRoot - 1;
    job.gore[0] = gore[0];
    job.gore[1] = gore[1];
    g_readying.store(true, std::memory_order_release);
    Post(std::move(job));
    return true;
}

bool Cut(uintptr_t person, uint32_t piece, const Use& use, char* why, size_t size) {
    return Start(person, piece, use, false, why, size);
}
bool Open(uintptr_t person, const Use& use, char* why, size_t size) { return Start(person, 0, use, true, why, size); }
State Look(uintptr_t person) {
    State st;
    const int i = SlotOfPerson(person);
    if (i < 0) return st;
    Slot& s = g_slots[i];
    std::lock_guard guard(s.lock);
    st.there = true;
    st.on = s.liveOwned != nullptr;
    st.ready = !s.settled && !s.busy && !s.pending && !s.fresh && (s.liveOwned || s.prepared);
    st.refusals = s.refusals;
    st.settled = s.settled;
    st.missing = s.missing;
    const auto of = [](const std::vector<float>& v) { return v.capacity() * sizeof(float); };
    st.cpu = s.cpu + of(s.his) + of(s.hisLast) + of(s.rows) + of(s.rowsNext) + of(s.upload) + of(s.cutRows);
    if (s.liveOwned) {
        for (const auto& m : s.liveOwned->meshes) st.gpu += m->bytes;
    }
    if (s.made) st.gpu += size_t{2} * kMostRows * kRowBytes;
    return st;
}
bool Settle(uintptr_t person) {
    const int i = SlotOfPerson(person);
    if (i < 0) return false;
    Slot& s = g_slots[i];
    std::shared_ptr<void> body;
    {
        std::lock_guard guard(s.lock);
        if (s.settled || s.busy || s.pending || s.fresh || !s.liveOwned) return false;
        s.settled = true;
        s.prepared = false;
        s.cpu = 0;
        std::vector<float>().swap(s.cutRows);
        body = std::shared_ptr<Body>(std::move(s.body));
    }
    Discard(std::move(body));
    return true;
}

namespace {
void Free(int i, const char* why) {
    Slot& s = g_slots[i];
    if (s.binding.exchange(0, std::memory_order_acq_rel)) g_active.fetch_sub(1, std::memory_order_relaxed);
    std::lock_guard guard(s.lock);
    if (!s.held) return;  // Leave came while he was let go: he is told already
    s.held = false;
    s.use = Use{};  // every reader of it has the lock and asked for his binding first
    s.live.store(nullptr, std::memory_order_release);
    Retire(s, std::move(s.liveOwned));
    Retire(s, std::move(s.pending));
    Retire(s, std::move(s.fresh));
    if (s.body) Discard(std::shared_ptr<Body>(std::move(s.body)));
    s.cpu = 0;
    s.busy = s.wantRows = s.opening = s.prepared = s.settled = false;
    Log("%s: %llX no longer cut: %s (%.1f s; %u frames, %u with his rows, %u draws of pieces: main %u, shadows %u, other %u; %u "
        "draws of uncut parts)",
        kName, static_cast<unsigned long long>(s.person), why, static_cast<double>(GetTickCount64() - s.taken) / 1000.0,
        s.sized.load(), s.fills.load(), s.drawn.load(), s.main.load(), s.shadow.load(), s.other.load(), s.whole.load());
}
}  // namespace

void Drop(uintptr_t person, const char* why) {
    const int i = SlotOfPerson(person);
    if (i >= 0) return Free(i, why);
    for (int k = 0; k < kSlots; ++k) {  // the game took him since the last Step (Leave)
        Slot& s = g_slots[k];
        if (!s.left.load(std::memory_order_acquire) || s.binding.load(std::memory_order_acquire) || s.person != person) continue;
        Free(k, why);
        s.left.store(false, std::memory_order_release);
    }
}

void Leave(uintptr_t person) {
    if (!Active()) return;
    for (Slot& s : g_slots) {
        uintptr_t binding = s.binding.load(std::memory_order_acquire);
        if (!binding || s.person != person) continue;
        s.left.store(true, std::memory_order_release);  // first: the slot never looks free between the two
        if (s.binding.compare_exchange_strong(binding, 0, std::memory_order_acq_rel)) g_active.fetch_sub(1, std::memory_order_relaxed);
    }
}

void NoteKill(uintptr_t person, const char* archetype) {
    if (!g_words.on || !person || Sliced(person)) return;
    Use use;
    use.cut = ProofCut;
    use.pose = ProofPose;
    use.parent = ProofParent;
    char why[160] = "";
    const bool ok = Cut(person, 0, use, why, sizeof(why));
    Log("%s: %llX (%s) killed: %s%s", kName, static_cast<unsigned long long>(person), archetype ? archetype : "?",
        ok ? "to be cut as soon as his pose is read" : "NOT cut: ", why);
}

void Step(uint64_t now) {
    if (!Wanted()) return;
    static uint64_t tidied = 0;
    if (g_keptCount.load(std::memory_order_relaxed) > 0 && now - tidied > 5000) {
        tidied = now;
        Job job;
        job.tidy = true;
        Post(std::move(job));
    }
    for (int i = 0; i < kSlots; ++i) {
        Slot& s = g_slots[i];
        // What nothing draws any more is let go: the holders one by one, with the game's own call.
        std::vector<std::shared_ptr<Layout>> done;
        {
            std::lock_guard guard(s.lock);
            for (size_t k = 0; k < s.old.size();) {
                if (now < s.old[k].since + kKeepMs || g_faulted.load(std::memory_order_relaxed)) {
                    ++k;
                    continue;
                }
                done.push_back(std::move(s.old[k].layout));
                s.old.erase(s.old.begin() + static_cast<std::ptrdiff_t>(k));
            }
        }
        for (auto& layout : done) {
            for (auto& m : layout->meshes) {
                // Another layout draws it too (or our worker has that one still): the last of them lets it go.
                if (m.use_count() > 1 || !m->made.load(std::memory_order_acquire)) continue;
                bool ok = true;
                for (size_t h = 0; h < m->packed.streams.size() && ok; ++h) ok = CallLetGo(&m->holders[h]);
                ok = ok && CallLetGo(reinterpret_cast<Holder*>(m->mesh + kMeshIndexHolder));
                m->made.store(false, std::memory_order_release);
                if (!ok) g_faulted.store(true, std::memory_order_relaxed);
            }
            layout.reset();
        }
        const uintptr_t binding = s.binding.load(std::memory_order_acquire);
        if (!binding && s.left.load(std::memory_order_acquire)) {
            Free(i, "the game took him out of the world (its own notice)");
            s.left.store(false, std::memory_order_release);
            continue;
        }
        if (!binding) continue;
        uintptr_t model = 0, owner = 0;
        if (!ReadValue(s.person + kModel, &model) || model != binding || !ReadValue(binding + kOwner, &owner) || owner != s.person) {
            Free(i, "he left the world");
            continue;
        }
        if (g_faulted.load(std::memory_order_relaxed)) {
            Free(i, "a FAULT in a call of the game's or a copy: he is drawn whole, and nobody is cut until the game restarts");
            continue;
        }
        char refused[200] = "";
        bool on = false, say = false, waiting = false;
        double makeMs = 0.0, makeMost = 0.0;
        int pieces = 0, rows = 0, meshes = 0;
        uint64_t took = 0;
        {
            std::lock_guard guard(s.lock);
            std::memcpy(refused, s.refused, sizeof(refused));
            s.refused[0] = '\0';
            on = s.liveOwned != nullptr;
            waiting = s.wantRows && now > s.asked + (s.opening ? kNoRowsOpenMs : kNoRowsMs);
            if (on && !s.said && s.turnedOn && now > s.turnedOn + kSayMs) {
                s.said = say = true;
                pieces = s.liveOwned->pieces;
                rows = s.liveOwned->rows.end();
                meshes = static_cast<int>(s.liveOwned->meshes.size());
                took = s.turnedOn - s.asked;
                makeMs = s.makeMs;
                makeMost = s.makeMost;
            }
        }
        if (refused[0]) {
            Log("%s: %llX the cut was refused: %s", kName, static_cast<unsigned long long>(s.person), refused);
            if (!on) Free(i, "his first cut was refused: he is drawn whole");
            continue;
        }
        if (waiting) {
            Free(i, "no rows of his came in time (he is not drawn, or his rows are filled by another path)");
            continue;
        }
        if (say) {
            char parts[120] = "";
            int used = 0;
            for (const auto& p : s.wholeParts) {
                const uint32_t v = p.load(std::memory_order_relaxed);
                if (v && used >= 0 && used < static_cast<int>(sizeof(parts))) {
                    used += std::snprintf(parts + used, sizeof(parts) - static_cast<size_t>(used), " %u", v - 1);
                }
            }
            const uint32_t main = s.main.load(), shadow = s.shadow.load(), whole = s.whole.load();
            Log("%s: %llX DRAWN AS %d PIECES, %llu ms after the cut was asked: %d meshes made by the game in %.2f ms (the most in a frame "
                "%.2f), %d rows; %u draws: main view %u, shadows %u, other %u%s; %u draws left out (nothing of the part is left); "
                "uncut beside them: %u%s%s; %u frames, %u with his rows, %u pieces' rows kept",
                kName, static_cast<unsigned long long>(s.person), pieces, static_cast<unsigned long long>(took), meshes, makeMs,
                makeMost, rows, s.drawn.load(), main, shadow, s.other.load(),
                main == 0 ? " (NONE IN THE MAIN VIEW: look whether he is in sight)" : "", s.empty.load(), whole,
                whole ? ": parts" : "", parts, s.sized.load(), s.fills.load(), s.keptRows.load());
        }
        if (g_words.seconds > 0.0f && on && now > s.turnedOn + static_cast<uint64_t>(g_words.seconds * 1000.0f)) {
            Free(i, "`seconds` is up: he is drawn whole again");
        }
    }
}

// --- The render threads --------------------------------------------------------------------------------

Swap OnSite(uintptr_t record, Swapped* out) {
    uintptr_t binding = 0, parts = 0, part = 0;
    uint32_t frame = 0;
    if (!ReadValue(record + kBinding, &binding)) return Swap::None;
    const int i = SlotOf(binding);
    if (i < 0) return Swap::None;
    Slot& s = g_slots[i];
    if (!ReadValue(binding + kParts, &parts) || !ReadValue(record + kRecordPart, &part) || part < parts ||
        (part - parts) % kPartSize != 0) {
        return Swap::None;
    }
    const uintptr_t index = (part - parts) / kPartSize;
    if (index < static_cast<uintptr_t>(decap::kMostParts)) {
        auto& word = s.seen[index >> 6];
        const uint64_t bit = uint64_t{1} << (index & 63);
        if (!(word.load(std::memory_order_relaxed) & bit)) word.fetch_or(bit, std::memory_order_relaxed);
    }
    const Layout* layout = s.live.load(std::memory_order_acquire);
    if (!layout || !ReadValue(binding + kFrame, &frame) ||
        !decap::DrawTakesOwn(frame, s.sizedFrame.load(std::memory_order_acquire))) {
        return Swap::None;
    }
    const int to = index < layout->of.size() ? layout->of[index] : kNotCut;
    if (to == kEmpty) {
        s.empty.fetch_add(1, std::memory_order_relaxed);
        return Swap::Empty;
    }
    const GameMesh* own = to >= 0 ? layout->meshes[static_cast<size_t>(to)].get() : nullptr;
    // (Not made yet: a detail class he was not drawn in when he was cut. Whole for a frame or two.)
    if (!own || !own->made.load(std::memory_order_acquire) || own->madeFrame.load(std::memory_order_relaxed) == frame) {
        s.whole.fetch_add(1, std::memory_order_relaxed);
        const uint32_t id = static_cast<uint32_t>(index) + 1;
        for (auto& w : s.wholeParts) {
            uint32_t none = 0;
            if (w.load(std::memory_order_relaxed) == id || w.compare_exchange_strong(none, id, std::memory_order_relaxed) || none == id) break;
        }
        return Swap::None;
    }
    Drawing& d = t_drawing;
    if (!Read(record, d.record, kRecordSize) || !Read(part, d.part, kPartSize)) return Swap::None;
    const uintptr_t mesh = reinterpret_cast<uintptr_t>(own->mesh);
    const uintptr_t ours = reinterpret_cast<uintptr_t>(d.part), none = 0;
    std::memcpy(d.part, &mesh, 8);
    std::memcpy(d.record + kRecordPart, &ours, 8);
    std::memcpy(d.record + kRecordOverride, &none, 8);  // his cloth's own streams: ours has every vertex skinned
    d.behind = part;
    d.binding = binding;
    d.slot = i;
    out->record = reinterpret_cast<uintptr_t>(d.record);
    out->part = ours;
    out->mesh = mesh;
    return Swap::Mesh;
}

bool SiteBKeeps(uintptr_t rbp, uintptr_t rsp, uintptr_t part, uintptr_t mesh, const Swapped& to) {
    uintptr_t keptPart = 0, keptMesh = 0;
    if (!ReadValue(rbp - 0x70, &keptPart) || !ReadValue(rsp + 0x78, &keptMesh) || keptPart != part || keptMesh != mesh) {
        t_drawing.slot = -1;
        return false;
    }
    *reinterpret_cast<uintptr_t*>(rbp - 0x70) = to.part;
    *reinterpret_cast<uintptr_t*>(rsp + 0x78) = to.mesh;
    return true;
}

uintptr_t PartBehind(uintptr_t part) {
    return part && part == reinterpret_cast<uintptr_t>(t_drawing.part) ? t_drawing.behind : 0;
}

bool PaletteOf(uintptr_t part, bool last, uint32_t* index) {
    const Drawing& d = t_drawing;
    if (part != reinterpret_cast<uintptr_t>(d.part) || d.slot < 0) return false;
    Slot& s = g_slots[d.slot];
    const int now = s.now.load(std::memory_order_acquire);
    // The last frame's palette is this frame's until the pieces have one (a frame he was not drawn in).
    const bool hasLast = s.turned.load(std::memory_order_acquire) || s.filled[1 - now].load(std::memory_order_acquire);
    *index = static_cast<uint32_t>(s.own[last && hasLast ? 1 - now : now].srv);
    if (!last) {
        s.drawn.fetch_add(1, std::memory_order_relaxed);
        const int pass = headwear::SitePass(d.binding, d.behind);
        (pass == 1 ? s.main : pass == 2 ? s.shadow : s.other).fetch_add(1, std::memory_order_relaxed);
    }
    return true;
}

void OnSize(uintptr_t binding, uintptr_t person) {
    const int i = SlotOf(binding);
    if (i < 0) return;
    Slot& s = g_slots[i];
    uint32_t frame = 0;
    if (person != s.person || g_faulted.load(std::memory_order_relaxed) || !ReadValue(binding + kFrame, &frame)) return;
    std::lock_guard guard(s.lock);
    if (s.binding.load(std::memory_order_relaxed) != binding) return;
    if (!s.made) {
        for (Holder& h : s.own) {
            if (!decap::fragment::MakePalette(&h, kMostRows)) {
                g_faulted.store(true, std::memory_order_relaxed);
                return;
            }
        }
        s.made = true;
    }
    // Our meshes, made by the game's maker, a slice of the frame at a time: those the cut waits for, then the others.
    const auto make = [&](Layout& l, size_t until) {
        const double start = Ms();
        while (s.making < until && Ms() - start < kMakeMs) {
            GameMesh& m = *l.meshes[static_cast<size_t>(l.order[s.making++])];
            if (m.made.load(std::memory_order_relaxed)) continue;
            bool ok = CallMaker(m.mesh);
            const auto* index = reinterpret_cast<const Holder*>(m.mesh + kMeshIndexHolder);
            ok = ok && index->buffer >= 0x10000;
            for (size_t h = 0; h < m.packed.streams.size() && ok; ++h) ok = m.holders[h].buffer >= 0x10000;
            // The joints' and weights' places in the descriptor heap, before two threads can ask at once.
            for (size_t h = m.packed.streams.size() - 2; h < m.packed.streams.size() && ok; ++h) {
                decap::fragment::PaletteIndex(&m.holders[h]);
            }
            if (!ok) {
                g_faulted.store(true, std::memory_order_relaxed);
                return false;
            }
            m.madeFrame.store(frame, std::memory_order_relaxed);
            m.made.store(true, std::memory_order_release);
            for (Block& b : m.packed.blocks) std::vector<uint8_t>().swap(b.bytes);
            std::vector<uint16_t>().swap(m.packed.index);
        }
        const double ms = Ms() - start;
        s.makeMs += ms;
        s.makeMost = std::fmax(s.makeMost, ms);
        s.madeFrame = frame;
        return true;
    };
    if (s.pending && s.making < s.pending->first) {
        if (!make(*s.pending, s.pending->first)) return;
    } else if (s.pending && frame != s.madeFrame) {
        // All it waits for made in an earlier frame: the cut is on from here.
        Retire(s, std::move(s.fresh));
        s.fresh = std::move(s.liveOwned);
        s.liveOwned = std::move(s.pending);
        s.live.store(s.liveOwned.get(), std::memory_order_release);
        s.turned.store(true, std::memory_order_release);
        s.busy = false;
        s.turnedOn = GetTickCount64();
        s.said = false;
    } else if (!s.pending && s.liveOwned && s.making < s.liveOwned->order.size()) {
        if (!make(*s.liveOwned, s.liveOwned->order.size())) return;
    }
    if (!s.liveOwned) return;
    const int next = 1 - s.now.load(std::memory_order_relaxed);
    s.filled[next].store(false, std::memory_order_relaxed);
    s.now.store(next, std::memory_order_release);
    s.sizedFrame.store(frame, std::memory_order_release);
    s.sized.fetch_add(1, std::memory_order_relaxed);
}

void OnFill(uintptr_t binding, uintptr_t rows, int32_t n, const float cam[3]) {
    const int i = SlotOf(binding);
    if (i < 0) return;
    Slot& s = g_slots[i];
    std::lock_guard guard(s.lock);
    if (s.binding.load(std::memory_order_relaxed) != binding || n < s.joints || !std::isfinite(cam[0] + cam[1] + cam[2])) return;
    const size_t bytes = static_cast<size_t>(s.joints) * kRowBytes;
    if (!Read(rows, s.upload.data(), bytes)) return;
    s.his.swap(s.hisLast);
    decap::Absolute(s.upload.data(), s.joints, cam, s.his.data());
    if (!s.hisKnown) s.hisLast = s.his;
    s.hisKnown = true;
    std::memcpy(s.cameraLast, s.camera, sizeof(s.camera));
    std::memcpy(s.camera, cam, sizeof(s.camera));
    if (s.wantRows) {
        s.wantRows = false;
        s.cutRows.assign(s.his.begin(), s.his.begin() + static_cast<std::ptrdiff_t>(s.joints) * kRowFloats);
        Post({i, binding, s.turn, s.use.hold, nullptr});
    }
    if (!s.liveOwned || s.sizedFrame.load(std::memory_order_relaxed) == 0xFFFFFFFFu) return;
    const RowTable& table = s.liveOwned->rows;
    const int now = s.now.load(std::memory_order_acquire);
    const auto upload = [&](const float* from, const float* camera, int which) {
        if (!Relative(from, table.end(), camera, s.upload.data())) return false;
        return decap::fragment::UploadRows(s.upload.data(), static_cast<uint32_t>(table.end()) * kRowBytes, s.own[which]);
    };
    if (s.turned.load(std::memory_order_relaxed)) {
        // The cut's first frame: where each new piece was drawn last frame, by its parent's rows then.
        const ParentFn parent = s.use.parent;
        void* const context = s.use.context;
        const auto parentOf = [&](uint32_t p) { return parent ? parent(context, p) : 0u; };
        if (s.fresh) {
            CarryRows(s.fresh->rows, s.rows.data(), table, parentOf, s.rowsNext.data());
        } else {  // from his own body: piece 0 was every joint of his
            for (const RowTable::Blk& b : table.blocks()) {
                for (size_t k = 0; k < b.joint.size(); ++k) {
                    std::memcpy(&s.rowsNext[(static_cast<size_t>(b.base) + k) * kRowFloats],
                                &s.hisLast[static_cast<size_t>(b.joint[k]) * kRowFloats], kRowBytes);
                }
            }
        }
        s.rows.swap(s.rowsNext);
        s.filled[1 - now].store(upload(s.rows.data(), s.cameraLast, 1 - now), std::memory_order_release);
        Retire(s, std::move(s.fresh));
        s.fresh.reset();
        s.turned.store(false, std::memory_order_release);
    }
    s.keptRows.fetch_add(static_cast<uint32_t>(FillRows(table, s.use.pose, s.use.context, s.his.data(), s.joints, s.rows.data())),
                         std::memory_order_relaxed);
    if (!upload(s.rows.data(), cam, now)) {
        g_faulted.store(true, std::memory_order_relaxed);
        return;
    }
    s.filled[now].store(true, std::memory_order_release);
    s.fills.fetch_add(1, std::memory_order_relaxed);
}

}  // namespace tsv::slicedraw
