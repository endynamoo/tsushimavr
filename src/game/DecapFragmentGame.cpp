// `head_fly fragment` (flying-head, 2026-12-14): the clean stump and a flying head. The rules and the
// game's skinning, as read from the exe, are in Decap.h "The head's own palette"; docs/DECAPITATION.md
// "The flying head's own palette" has the research.
//
// The head has a palette of its own (two buffers, this frame's and the last's, made once a slot with
// the game's own code): his L rows as at the cut, moved by the flight, then G rigid rows for his
// simulated gear. Until bout 368 it was a copy inside his own palette that the draws' start pointed
// at; the shader ignores the start for a skeleton's vertex, so nothing ever flew (Decap.h ShaderRow).
//
// Seven mid hooks, made once at the start when each site's bytes are where they should be (else none):
//   size  (+0x59F93B)  his palette is made for this frame: the head's two buffers change places;
//   fill  (+0x59EFC8, +0x59F352)  the head's rows, moved by the flight, relative to this frame's
//         camera, uploaded into its buffer with the game's +0x5063C0;
//   draw  (+0xAADA10)  which part this is; a part of his simulated gear takes start L;
//   palette (+0xAADA34), last palette (+0xAADA6C)  a part of his head reads the head's buffers;
//   job   (+0x778CD5)  the same for the skinning job.
// Each hook costs one atomic load unless a head flies. The camera update checks that each head is
// drawn from its palette (else it is hidden on his body, as `clean`), logs its landing and rest, and
// frees its slot when he is gone.
#include "game/DecapGame.h"

#include <windows.h>

#include <atomic>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <mutex>

#include "common/Log.h"
#include "core/PerfHook.h"
#include "core/SigScan.h"
#include "game/BlockHit.h"     // GameTimeScale
#include "game/DeathProbe.h"   // the person's offsets
#include "game/HeadwearGame.h"  // SitePass: the main view's draws told from the shadows'
#include "game/Dismember.h"    // kHeadJoint, HeadKindOf
#include "game/OniMasks.h"     // MaskGroupName (the log)
#include "game/RagdollDrive.h" // Clock
#include "game/SliceDraw.h"    // whole-body slicing: the pieces' palette by the same hooks
#include "safetyhook.hpp"

namespace tsv::decap::fragment {
namespace {

using deathprobe::kPalette;  // [person+0x278]: his world matrices, joint i at entry i + 1

constexpr uintptr_t kJointCount = 0x280;   // [person+0x280]: his joints with the root (the workers')
constexpr uintptr_t kModel = 0x2E8;        // [person+0x2E8]: his render model, the draws' binding
constexpr uintptr_t kDef = 0x2F8;          // [person+0x2F8]: his model's definition
constexpr uintptr_t kDefSkin = 0x660;      // [[def+0x660]+0xA8]: his joints' inverse binds, 0x30 each
constexpr uintptr_t kInverseBinds = 0xA8;
constexpr uintptr_t kInverseBindSize = 0x30;
constexpr uintptr_t kOwner = 0x68;         // [binding+0x68]: the person
constexpr uintptr_t kPalettes = 0x8;       // [binding+8]: this frame's palette ([it] the rows)
constexpr uintptr_t kPaletteHolder = 0x8;  // [palette+8]: its buffer's holder (Decap.h Holder)
constexpr uintptr_t kHolderIndex = 0x14;   // [holder+0x14]: the buffer's index in the descriptor heap
constexpr uintptr_t kFrame = 0x18;         // [binding+0x18]: the frame its palette was made for (+0x59F8FE)
constexpr uintptr_t kParts = 0x70;         // [binding+0x70]: his parts, 0x20 bytes each
constexpr uintptr_t kResource = 0x48;      // [[binding+0x48]+8]: how many
constexpr uintptr_t kRecords = 0x78;       // [binding+0x78]: his skin records, 0xD0 bytes each
constexpr uintptr_t kPartSize = 0x20;
constexpr uintptr_t kPartRecord = 0x16;    // int16
constexpr uintptr_t kRecordSize = 0xD0;
constexpr uintptr_t kRecordJoints = 0x10;  // [[record+0x10]]: int32
constexpr uintptr_t kRecordSkinned = 0x18;
constexpr uintptr_t kRecordStart = 0x9C;
constexpr uintptr_t kMeshKey = 0x50;           // [part] the mesh; its 64-bit key at +0x50
constexpr uint32_t kBinderRetA = 0x6473E8;     // after site A's `call +0xAAD940` (+0x6473E3)
constexpr uint32_t kBinderRetB = 0xAAFD37;     // after site B's (+0xAAFD32)
constexpr uintptr_t kBinderReturn = 0x98;      // [rbp+0x98] in the binder: its return address

constexpr int kSlots = 8;
constexpr int kMostGearGroups = 16;     // a head's groups with simulated gear, kept for a hide after all
// His gear's state (the slot's `gearState`): none, waiting for the check at the first copy, drawn
// rigid on the flying skull, or refused (hidden on his body after all).
constexpr int kCapNone = 0, kCapHead = 1, kCapBody = 2;  // a cap's use (Slot::Cap)
constexpr int kGearNone = 0, kGearPending = 1, kGearRigid = 2, kGearRefused = 3;
constexpr float kStall = 0.25f;         // s of wall time with no frame: the clock stands (a pause)
constexpr uint64_t kFirstFillMs = 500;  // no copy written this soon after the cut: hidden instead
constexpr uint64_t kFirstDrawMs = 500;  // no part drawn from it this soon after the first copy: hidden
constexpr uint64_t kMainViewMs = 300;   // no main-view draw of his head from the copy by then: hidden

// The game's upload of palette rows, +0x5063C0(rows, bytes, buffer, offset): a deferred copy of
// `bytes` from `rows` (read before it returns) into the GPU buffer at `offset`. Both workers call it
// right after the fill hooks, with offset 0 and his L rows.
using UploadFn = void(__fastcall*)(const void* rows, uint32_t bytes, void* buffer, uint32_t offset);
UploadFn g_upload = nullptr;
// The game's make of a palette's buffer (+0x7E2A20) and its index in the descriptor heap (+0x7E2460),
// as the palette's size function and the binder call them.
using MakeFn = void(__fastcall*)(Holder* holder, uint32_t stride, uint32_t count, uint32_t r9, uint32_t flags,
                                 uint32_t heap);
using IndexFn = int32_t(__fastcall*)(Holder* holder);
MakeFn g_make = nullptr;
IndexFn g_index = nullptr;
constexpr uintptr_t kBufferCount = 0x38;   // [buffer+0x38]: its rows (+0x7E2440, the size's capacity test)
constexpr uintptr_t kBufferStride = 0x3C;  // [buffer+0x3C]: bytes a row; the product is the upload's clamp

uintptr_t g_base = 0;
uint32_t g_sites[kSiteCount] = {};
safetyhook::MidHook g_hooks[kSiteCount];
std::atomic<bool> g_ready{false};
std::atomic<int> g_active{0};
std::atomic<bool> g_faulted{false};  // a hook's read or write faulted: no more flights

// No C++ objects here: they must not need unwinding.
bool Read(uintptr_t address, void* out, size_t size) {
    if (address < 0x10000) return false;
    __try {
        std::memcpy(out, reinterpret_cast<const void*>(address), size);
        return true;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
}
bool Write(uintptr_t address, const void* in, size_t size) {
    if (address < 0x10000) return false;
    __try {
        std::memcpy(reinterpret_cast<void*>(address), in, size);
        return true;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
}
template <typename T>
bool ReadValue(uintptr_t address, T* out) {
    return Read(address, out, sizeof(T));
}
bool CallUpload(uintptr_t rows, uint32_t bytes, uintptr_t buffer, uint32_t offset) {
    __try {
        g_upload(reinterpret_cast<const void*>(rows), bytes, reinterpret_cast<void*>(buffer), offset);
        return true;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
}

// One of the head's buffers made as the game makes a palette's, its index taken. False on a fault or
// when the game handed none back.
bool MakeBuffer(Holder* h, uint32_t rows = static_cast<uint32_t>(kOwnRows)) {
    __try {
        g_make(h, kRowBytes, rows, kMakeR9, kMakeFlags, kMakeHeap);
        return h->buffer >= 0x10000 && g_index(h) >= 0 && h->srv >= 0;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
}

double Seconds() {
    static const double period = [] {
        LARGE_INTEGER f{};
        QueryPerformanceFrequency(&f);
        return 1.0 / static_cast<double>(f.QuadPart);
    }();
    LARGE_INTEGER now{};
    QueryPerformanceCounter(&now);
    return static_cast<double>(now.QuadPart) * period;
}

bool JointWorld(uintptr_t person, int joint, float out[3]) {
    uintptr_t palette = 0;
    return joint >= 0 && ReadValue(person + kPalette, &palette) &&
           Read(palette + static_cast<uintptr_t>(joint + 1) * 0x40 + 0x30, out, 12) &&
           std::isfinite(out[0] + out[1] + out[2]);
}

// The joint's whole world matrix (16 floats by rows) in his palette.
bool JointMatrix(uintptr_t person, int joint, float out[16]) {
    uintptr_t palette = 0;
    if (joint < 0 || !ReadValue(person + kPalette, &palette) ||
        !Read(palette + static_cast<uintptr_t>(joint + 1) * 0x40, out, 64)) {
        return false;
    }
    for (int k = 0; k < 16; ++k) {
        if (!std::isfinite(out[k])) return false;
    }
    return true;
}

// The joint's bind place in his model space, from its inverse bind.
bool BindOf(uintptr_t person, int joint, int joints, float out[3]) {
    uintptr_t def = 0, skin = 0, binds = 0;
    float ib[12];
    return joint >= 0 && joint < joints && ReadValue(person + kDef, &def) && def >= 0x10000 &&
           ReadValue(def + kDefSkin, &skin) && skin >= 0x10000 && ReadValue(skin + kInverseBinds, &binds) &&
           binds >= 0x10000 &&
           Read(binds + static_cast<uintptr_t>(joint) * kInverseBindSize, ib, sizeof(ib)) && BindPlace(ib, out);
}

// Part `p` of his, as the binder will see it.
PartFacts FactsOf(uintptr_t parts, uintptr_t records, int p) {
    const uintptr_t entry = parts + static_cast<uintptr_t>(p) * kPartSize;
    PartFacts f;
    uintptr_t mesh = 0;
    f.mesh = ReadValue(entry, &mesh) && mesh >= 0x10000;
    ReadValue(entry + kPartRecord, &f.record);
    if (f.record >= 0) {
        const uintptr_t rec = records + static_cast<uintptr_t>(f.record) * kRecordSize;
        uintptr_t skin = 0, jointsAt = 0;
        f.skinned = ReadValue(rec + kRecordSkinned, &skin) && skin != 0;
        ReadValue(rec + kRecordStart, &f.start);
        if (ReadValue(rec + kRecordJoints, &jointsAt)) ReadValue(jointsAt, &f.joints);
    }
    return f;
}

// --- The slots ------------------------------------------------------------------------------------

struct alignas(64) Slot {
    // The hooks' keys, set at the take before `binding` is published, cleared first at the free.
    std::atomic<uintptr_t> binding{0};
    uintptr_t person = 0;
    int32_t joints = 0;    // L: his joints less the root
    int32_t gearRows = 0;  // G: the rigid rows of his simulated gear, after his skeleton's
    PartSet parts;         // every part that flies (his skeleton's and his gear's)
    PartSet gear;          // of those, his gear's (drawn from the rigid rows)
    float skullBind[3] = {};  // his skull's bind place (his model space), from its inverse bind
    bool bindKnown = false;
    // The head's own palette: two buffers, made once and kept for the slot's next heads. The size hook
    // turns them over; the draws read the index of the one of this frame, and the last one's for the
    // motion vectors once it has the head's rows.
    Holder own[2];
    bool made = false;          // the size hook's own
    bool makeFailed = false;
    std::atomic<int> now{0};
    std::atomic<bool> filled[2] = {};
    // The hooks' own, published to the camera.
    std::atomic<uint32_t> sizedFrame{0xFFFFFFFFu};  // the frame it turned them over for
    std::atomic<uint32_t> sized{0}, fills{0}, draws{0}, refused{0}, standIns{0};
    std::atomic<uint32_t> gearDraws{0}, gearStandIns{0};
    std::atomic<uint32_t> jobDraws{0};   // the skinning job's parts given the head's palette
    std::atomic<uint32_t> jobSeen{0};    // the skinning job's calls for his binding (any part)
    // The binder's draws of his head by pass (Headwear's sites): given the head's palette, or not.
    std::atomic<uint32_t> mainMoved{0}, mainKept{0}, mainOther{0}, shadowMoved{0}, otherMoved{0}, unknownMoved{0};
    // The main view's census (Decap.h Census): its records of him at Headwear's sites, and his
    // head's binder calls by caller (site A's +0x6473E3, site B's +0xAAFD32).
    std::mutex censusLock;
    Census census;
    std::atomic<uint32_t> viaA{0}, viaB{0}, viaOther{0};
    bool censusSaid = false;
    std::atomic<uint32_t> stayed{0};     // copies that kept the game's own rows (the head could not move)
    std::atomic<int> gearState{kGearNone};
    std::atomic<uint64_t> firstFillTick{0};
    // "The head's neck closed" (Decap.h): his arms' caps, left first, the parts [from, to) of each; set
    // under `lock` before `use`, kept until the slot's next head.
    struct Cap {
        const NeckCap* cap = nullptr;
        int from = 0, to = 0;
        std::atomic<int> use{kCapNone};
    };
    Cap caps[2];
    const NeckShape* shape = nullptr;
    int neckJoint = -1, spineJoint = -1, shoulderJoint[2] = {-1, -1};
    std::atomic<bool> closed{false};  // the head's rows below the neck are the collar's, drawn in
    std::atomic<uint32_t> capDraws{0}, capStandIns{0};
    std::mutex lock;  // the flight, below
    bool kept = false;
    float from[3] = {};      // his skull when his rows were kept (world)
    float launchAt[3] = {};  // his skull at the take
    float shift[3] = {};
    float gearOff = -1.0f;   // the check: the skull's row drew its bind place this far from his skull
    // His skull's world matrix when his rows were kept (HeadNowOf: what is stuck in the head).
    float skullKept[16] = {};
    bool skullKeptOk = false;
    Flight flight;
    ragdoll::Clock clock;
    float age = 0.0f;
    int skull = -1;
    char why[128] = "";
    // The camera's own.
    uint64_t takeTick = 0;
    bool workSaid = false, landSaid = false, restSaid = false, gearSaid = false, capSaid = false;
    uint16_t gearGroups[kMostGearGroups] = {};
    int gearGroupCount = 0;
};
Slot g_slots[kSlots];
float g_kept[kSlots][kMostPaletteJoints * kRowFloats];
float g_moved[kSlots][kOwnRows * kRowFloats];  // the upload: the moved rows, then the skull's, G times

// Groups to hide on a body after all (his gear when it cannot be drawn rigid): the camera's own
// (Step queues, NextGroupHide hands them to dismember on the same update).
struct GroupHide {
    uintptr_t person = 0;
    uint16_t groups[kMostGearGroups] = {};
    int count = 0;
    char why[160] = "";
};
GroupHide g_groupHides[kSlots];
int g_groupHideCount = 0;
std::mutex g_groupHideLock;

void QueueGroupHide(const Slot& s, const char* why) {
    if (s.gearGroupCount <= 0) return;
    std::lock_guard guard(g_groupHideLock);
    if (g_groupHideCount >= kSlots) return;
    GroupHide& h = g_groupHides[g_groupHideCount++];
    h.person = s.person;
    h.count = s.gearGroupCount;
    std::memcpy(h.groups, s.gearGroups, sizeof(h.groups));
    std::snprintf(h.why, sizeof(h.why), "%s", why);
}

// The live words for the caps (Tune), read by the fill.
Settings g_tune;
std::mutex g_tuneLock;

// The arm whose cap part `index` is of, when it is drawn from the head's palette; else -1.
int CapOf(const Slot& s, uintptr_t index) {
    for (int k = 0; k < 2; ++k) {
        const Slot::Cap& c = s.caps[k];
        if (c.use.load(std::memory_order_acquire) != kCapNone && index >= static_cast<uintptr_t>(c.from) &&
            index < static_cast<uintptr_t>(c.to)) {
            return k;
        }
    }
    return -1;
}

int SlotOf(uintptr_t binding) {
    for (int i = 0; i < kSlots; ++i) {
        if (g_slots[i].binding.load(std::memory_order_acquire) == binding) return i;
    }
    return -1;
}

void Free(int i) {
    Slot& s = g_slots[i];
    if (s.binding.exchange(0, std::memory_order_acq_rel)) g_active.fetch_sub(1, std::memory_order_relaxed);
    std::lock_guard guard(s.lock);
    s.person = 0;
    s.kept = false;
    s.skullKeptOk = false;
}

// --- The hooks (the game's render and worker threads) ---------------------------------------------

// The head's two buffers, made the first time a head takes the slot (the game makes his own here too).
bool MakeOwn(Slot& s) {
    if (s.made) return true;
    if (s.makeFailed) return false;
    for (Holder& h : s.own) {
        if (!MakeBuffer(&h)) {
            s.makeFailed = true;
            g_faulted.store(true, std::memory_order_relaxed);
            return false;
        }
    }
    s.made = true;
    return true;
}

// 1. His palette is made for this frame (once a frame, before his draws are recorded): rbx the
// binding, rsi the person. The head's buffers change places; his own size is left as it is.
void OnSize(SafetyHookContext& ctx) {
    if (slicedraw::Active()) slicedraw::OnSize(ctx.rbx, ctx.rsi);
    if (g_active.load(std::memory_order_relaxed) == 0) return;
    const int i = SlotOf(ctx.rbx);
    if (i < 0) return;
    Slot& s = g_slots[i];
    if (ctx.rsi != s.person) return;
    uint32_t frame = 0;
    if (static_cast<int32_t>(ctx.rax) < s.joints || !ReadValue(ctx.rbx + kFrame, &frame) || !MakeOwn(s)) {
        s.refused.fetch_add(1, std::memory_order_relaxed);
        return;
    }
    const int next = 1 - s.now.load(std::memory_order_relaxed);
    s.filled[next].store(false, std::memory_order_relaxed);
    s.now.store(next, std::memory_order_release);
    s.sizedFrame.store(frame, std::memory_order_release);
    s.sized.fetch_add(1, std::memory_order_relaxed);
}

// "The head's neck closed" (Decap.h), in the head's own rows `moved` (`n` joints, the flight's already):
// the collar drawn in to the neck's end, then each cap's joints. `rows` his body's this frame, relative
// to the camera `cam`; `m` the flight's move. The slot's lock held.
void CloseRows(const Slot& s, const float* kept, uintptr_t rows, int32_t n, const Move& m, const float cam[3],
               float* moved) {
    Settings w;
    {
        std::lock_guard guard(g_tuneLock);
        w = g_tune;
    }
    if (!w.neckCap || !s.shape) return;
    const float* neck = kept + static_cast<size_t>(s.neckJoint) * kRowFloats;
    float place[kRowFloats], still[kRowFloats], row[kRowFloats];
    const auto put = [&](int32_t j) { std::memcpy(moved + static_cast<size_t>(j) * kRowFloats, row, kRowBytes); };
    const float shrink = w.neckShrink > 0.0f ? w.neckShrink : s.shape->shrink;
    if (shrink < 1.0f) {
        NeckPull(*s.shape, shrink, place);
        Compose(neck, place, still);
        if (Moved(still, 1, m, cam, row)) {
            for (int32_t j = 0; j < s.neckJoint; ++j) put(j);
            for (int32_t j = s.shoulderJoint[0]; j < n; ++j) put(j);
        }
    }
    for (const Slot::Cap& c : s.caps) {
        const int use = c.use.load(std::memory_order_relaxed);
        if (use == kCapNone) continue;
        if (use == kCapHead) {
            HeadCapPlace(*s.shape, *c.cap, w, place);
            Compose(neck, place, still);
            if (!Moved(still, 1, m, cam, row)) continue;
        } else {
            float rim[3][kRowFloats], hole[kRowFloats];
            const int at[3] = {s.spineJoint, s.shoulderJoint[0], s.shoulderJoint[1]};
            bool read = true;
            for (int k = 0; k < 3; ++k) {
                read = read && Read(rows + static_cast<uintptr_t>(at[k]) * kRowBytes, rim[k], kRowBytes);
            }
            if (!read) continue;
            RimRow(rim[0], rim[1], rim[2], hole);
            BodyCapPlace(*s.shape, *c.cap, w, place);
            Compose(hole, place, row);
        }
        for (int j = c.cap->joint; j < c.cap->joint + 32 && j < n; ++j) {
            if (CapHasJoint(*c.cap, j)) put(j);
        }
    }
}

// 2. The head's rows, from the worker's L rows (`rows`), uploaded into the head's own buffer. `cam`
// the worker's camera. In a frame whose buffers were turned over the draws were told to read it, so
// it is always written: the head moved by the flight, or (when it cannot be moved this frame) the
// game's own rows, the head where his body has it, never rows nobody wrote.
void Fill(uintptr_t binding, uintptr_t rows, int32_t workerJoints, const float cam[3]) {
    const int i = SlotOf(binding);
    if (i < 0) return;
    Slot& s = g_slots[i];
    uintptr_t owner = 0, palette = 0, ownRows = 0;
    uint32_t frame = 0;
    // Only for the frame the buffers were turned over for: a head taken after his palette was made
    // waits for the next frame's.
    if (!ReadValue(binding + kFrame, &frame) ||
        !DrawTakesOwn(frame, s.sizedFrame.load(std::memory_order_acquire))) {
        return;
    }
    if (workerJoints <= 0 || !ReadValue(binding + kPalettes, &palette) || !ReadValue(palette, &ownRows) ||
        ownRows != rows) {
        s.refused.fetch_add(1, std::memory_order_relaxed);
        return;
    }
    std::lock_guard guard(s.lock);
    if (s.binding.load(std::memory_order_relaxed) != binding) return;
    const int32_t n = workerJoints < s.joints ? workerJoints : s.joints;
    const size_t bytes = static_cast<size_t>(n) * kRowBytes;
    bool ok = workerJoints == s.joints && ReadValue(binding + kOwner, &owner) && owner == s.person &&
              std::isfinite(cam[0] + cam[1] + cam[2]);
    if (ok && !s.kept) {
        // His rows as the game posed them this frame (just after the cut), made absolute, and his
        // skull then: from here on the head is these rows, moved by the flight.
        ok = Read(rows, g_moved[i], bytes) && JointWorld(s.person, s.skull, s.from);
        if (ok) {
            s.skullKeptOk = JointMatrix(s.person, s.skull, s.skullKept);
            Absolute(g_moved[i], s.joints, cam, g_kept[i]);
            for (int k = 0; k < 3; ++k) s.shift[k] = s.from[k] - s.launchAt[k];
            s.kept = true;
            s.age = 0.0f;
            s.clock = ragdoll::Clock{};
            s.clock.Next(Seconds(), blockhit::GameTimeScale(), kStall);
            // His gear (Decap.h "The head's simulated gear"): drawn rigid on the skull only when the
            // skull's kept row draws its bind place where the game has his skull.
            if (s.gearRows > 0) {
                float off = -1.0f;
                const bool rigid = s.bindKnown && s.skull >= 0 && s.skull < s.joints &&
                                   GearRowChecks(g_kept[i] + static_cast<size_t>(s.skull) * kRowFloats,
                                                 s.skullBind, s.from, &off);
                s.gearOff = off;
                s.gearState.store(rigid ? kGearRigid : kGearRefused, std::memory_order_release);
            }
        }
    } else if (ok) {
        s.age += s.clock.Next(Seconds(), blockhit::GameTimeScale(), kStall);
    }
    if (ok) {
        float pos[3], angle = 0.0f;
        At(s.flight, s.age, pos, &angle);
        for (int k = 0; k < 3; ++k) pos[k] += s.shift[k];
        const Move m = FlightMove(s.from, pos, s.flight.axis, angle);
        ok = Moved(g_kept[i], s.joints, m, cam, g_moved[i]);
        if (ok && s.closed.load(std::memory_order_acquire)) {
            CloseRows(s, g_kept[i], rows, s.joints, m, cam, g_moved[i]);
        }
    }
    // Not moved: the game's own rows this frame (the draws already read the head's buffer).
    if (!ok && !Read(rows, g_moved[i], bytes)) {
        g_faulted.store(true, std::memory_order_relaxed);
        s.refused.fetch_add(1, std::memory_order_relaxed);
        return;
    }
    // The gear's rows: the skull's row (moved or not) G times, after his skeleton's (written whatever
    // the check said: rows no draw takes are harmless).
    int32_t total = n;
    if (n == s.joints && s.gearRows > 0 && s.skull >= 0 && s.skull < n && OwnRows(n, s.gearRows, &total)) {
        const float* skullRow = g_moved[i] + static_cast<size_t>(s.skull) * kRowFloats;
        for (int32_t k = 0; k < s.gearRows; ++k) {
            std::memcpy(g_moved[i] + static_cast<size_t>(n + k) * kRowFloats, skullRow, kRowBytes);
        }
    }
    const int now = s.now.load(std::memory_order_acquire);
    const uintptr_t buffer = s.own[now].buffer;
    const uint32_t size = static_cast<uint32_t>(total) * kRowBytes;
    int32_t count = 0, stride = 0;
    if (!ReadValue(buffer + kBufferCount, &count) || !ReadValue(buffer + kBufferStride, &stride) || count <= 0 ||
        stride <= 0 || size > static_cast<uint64_t>(count) * stride) {
        s.refused.fetch_add(1, std::memory_order_relaxed);
        return;
    }
    if (!CallUpload(reinterpret_cast<uintptr_t>(g_moved[i]), size, buffer, 0)) {
        g_faulted.store(true, std::memory_order_relaxed);
        s.refused.fetch_add(1, std::memory_order_relaxed);
        return;
    }
    s.filled[now].store(true, std::memory_order_release);
    if (!ok) {
        s.stayed.fetch_add(1, std::memory_order_relaxed);
        s.refused.fetch_add(1, std::memory_order_relaxed);
        return;
    }
    uint64_t none = 0;
    s.firstFillTick.compare_exchange_strong(none, GetTickCount64(), std::memory_order_relaxed);
    s.fills.fetch_add(1, std::memory_order_relaxed);
}

// 2a. The first worker: rdx his joints with the root (its upload is rdx - 1 rows), r10 the rows,
// rbx the binding, xmm6 the camera. The game's upload is left as it is.
void OnFillA(SafetyHookContext& ctx) {
    const bool sliced = slicedraw::Active();
    if (!sliced && g_active.load(std::memory_order_relaxed) == 0) return;
    const float cam[3] = {ctx.xmm6.f32[0], ctx.xmm6.f32[1], ctx.xmm6.f32[2]};
    if (sliced) slicedraw::OnFill(ctx.rbx, ctx.r10, static_cast<int32_t>(ctx.rdx) - 1, cam);
    if (g_active.load(std::memory_order_relaxed) == 0) return;
    Fill(ctx.rbx, ctx.r10, static_cast<int32_t>(ctx.rdx) - 1, cam);
}

// 2b. The second worker: r9 the rows it uploads, r11 the rows, rbx the binding, xmm14 the camera.
void OnFillB(SafetyHookContext& ctx) {
    const bool sliced = slicedraw::Active();
    if (!sliced && g_active.load(std::memory_order_relaxed) == 0) return;
    const float cam[3] = {ctx.xmm14.f32[0], ctx.xmm14.f32[1], ctx.xmm14.f32[2]};
    if (sliced) slicedraw::OnFill(ctx.rbx, ctx.r11, static_cast<int32_t>(ctx.r9), cam);
    if (g_active.load(std::memory_order_relaxed) == 0) return;
    Fill(ctx.rbx, ctx.r11, static_cast<int32_t>(ctx.r9), cam);
}

// Whether the part `part` of `binding` (a draw's or the skinning job's) reads the head's own palette
// this frame; `out` the start it takes there (Decap.h OwnStart). `gearOut` set when it is his gear,
// `capOut` when it is a cap that closes the neck.
bool TakesOwn(Slot& s, uintptr_t binding, uintptr_t part, uint32_t start, uint32_t* out, bool* gearOut,
              bool* capOut) {
    uintptr_t parts = 0;
    if (!ReadValue(binding + kParts, &parts) || part < parts || (part - parts) % kPartSize != 0) return false;
    const uintptr_t index = (part - parts) / kPartSize;
    if (index >= static_cast<uintptr_t>(kMostParts)) return false;
    *capOut = CapOf(s, index) >= 0;
    if (!*capOut && !s.parts.Has(static_cast<int>(index))) return false;
    const bool gear = s.gear.Has(static_cast<int>(index));
    *gearOut = gear;
    uint32_t frame = 0;
    if (!ReadValue(binding + kFrame, &frame) ||
        !DrawTakesOwn(frame, s.sizedFrame.load(std::memory_order_acquire))) {
        return false;
    }
    // His gear only once its rows were checked (Decap.h "The head's simulated gear").
    if (gear && s.gearState.load(std::memory_order_acquire) != kGearRigid) return false;
    *out = OwnStart(gear, start, s.joints);
    return true;
}

// The draw that the binder is on, from the draw hook to its palette's (the same call, this thread).
struct Draw {
    uintptr_t binding = 0, part = 0;
    int slot = -1;
    bool gear = false, cap = false;
};
thread_local Draw t_draw;

// 3. The binder: rax the part's start, rdi the binding, r15 the part, bl bit 0 the binding's own
// palette (else a stand-in: left alone). It runs as the draw lists record his draws (the main view's
// and the shadows'), before the bone job has posed this frame's rows; the fill writes the head's
// before the GPU reads them.
// A draw of a binding that is not his flying head's: his all the same (another model of his, owned
// by him or by his render model, as Headwear's MatchJin allows for Jin), e.g. the main view's?
// Counted on his slot by pass (the log's), never moved.
void NoteOtherBinding(uintptr_t binding, uintptr_t part) {
    uintptr_t owner = 0;
    if (!ReadValue(binding + kOwner, &owner) || owner < 0x10000) return;
    for (Slot& s : g_slots) {
        const uintptr_t own = s.binding.load(std::memory_order_relaxed);
        if (own && (s.person == owner || own == owner)) {
            if (headwear::SitePass(binding, part) == 1) s.mainOther.fetch_add(1, std::memory_order_relaxed);
            return;
        }
    }
}

void OnDraw(SafetyHookContext& ctx) {
    if (g_active.load(std::memory_order_relaxed) == 0) return;
    t_draw.slot = -1;
    const int i = SlotOf(ctx.rdi);
    if (i < 0) {
        NoteOtherBinding(ctx.rdi, ctx.r15);
        return;
    }
    Slot& s = g_slots[i];
    uintptr_t parts = 0;
    if (!ReadValue(ctx.rdi + kParts, &parts) || ctx.r15 < parts || (ctx.r15 - parts) % kPartSize != 0) return;
    const uintptr_t index = (ctx.r15 - parts) / kPartSize;
    if (index >= static_cast<uintptr_t>(kMostParts)) return;
    const bool isCap = CapOf(s, index) >= 0;
    if (!isCap && !s.parts.Has(static_cast<int>(index))) return;
    // A draw of his head with no palette of his (not moving, or pre-skinned: the binder's own test)
    // would draw it where his body has it: counted, and the camera hides the head then (his gear's
    // groups only, for a part of his gear).
    if (!(ctx.rbx & 1)) {
        (isCap ? s.capStandIns : s.gear.Has(static_cast<int>(index)) ? s.gearStandIns : s.standIns)
            .fetch_add(1, std::memory_order_relaxed);
        return;
    }
    if (!isCap) {
        uintptr_t ret = 0;
        ReadValue(ctx.rbp + kBinderReturn, &ret);
        (ret == g_base + kBinderRetA ? s.viaA : ret == g_base + kBinderRetB ? s.viaB : s.viaOther)
            .fetch_add(1, std::memory_order_relaxed);
    }
    uint32_t start = 0;
    bool gear = false, cap = false;
    if (!TakesOwn(s, ctx.rdi, ctx.r15, static_cast<uint32_t>(ctx.rax), &start, &gear, &cap)) {
        if (!isCap && headwear::SitePass(ctx.rdi, ctx.r15) == 1) s.mainKept.fetch_add(1, std::memory_order_relaxed);
        return;
    }
    ctx.rax = start;
    t_draw = Draw{ctx.rdi, ctx.r15, i, gear, cap};
}

// This thread's draw when it is a part of a flying head (and the one the binder is on).
Slot* DrawOf(const SafetyHookContext& ctx) {
    if (g_active.load(std::memory_order_relaxed) == 0 || t_draw.slot < 0) return nullptr;
    if (t_draw.binding != ctx.rdi || t_draw.part != ctx.r15) return nullptr;
    Slot& s = g_slots[t_draw.slot];
    return s.binding.load(std::memory_order_acquire) == ctx.rdi ? &s : nullptr;
}

// 3b. The palette the draw reads (its index in the descriptor heap, eax): the head's own.
void OnPalette(SafetyHookContext& ctx) {
    if (uint32_t index = 0; slicedraw::Active() && slicedraw::PaletteOf(ctx.r15, false, &index)) {
        ctx.rax = index;
        return;
    }
    Slot* s = DrawOf(ctx);
    if (!s) return;
    ctx.rax = static_cast<uint32_t>(s->own[s->now.load(std::memory_order_acquire)].srv);
    // The caps on their own: whether the head itself is drawn is told by its own parts.
    if (t_draw.cap) {
        s->capDraws.fetch_add(1, std::memory_order_relaxed);
        return;
    }
    (t_draw.gear ? s->gearDraws : s->draws).fetch_add(1, std::memory_order_relaxed);
    const int pass = headwear::SitePass(ctx.rdi, ctx.r15);
    (pass == 1 ? s->mainMoved : pass == 2 ? s->shadowMoved : pass == 3 ? s->otherMoved : s->unknownMoved)
        .fetch_add(1, std::memory_order_relaxed);
}

// 3c. The last frame's palette (eax), for the motion vectors: the head's own last one once it has the
// head's rows, else what the game picked (his last palette: the head was on his shoulders then).
void OnLastPalette(SafetyHookContext& ctx) {
    if (uint32_t index = 0; slicedraw::Active() && slicedraw::PaletteOf(ctx.r15, true, &index)) {
        ctx.rax = index;
        return;
    }
    Slot* s = DrawOf(ctx);
    if (!s) return;
    uintptr_t palette = 0, holder = 0;
    int32_t current = -1;
    if (!ReadValue(ctx.rdi + kPalettes, &palette) || !ReadValue(palette + kPaletteHolder, &holder) ||
        !ReadValue(holder + kHolderIndex, &current)) {
        return;
    }
    const int now = s->now.load(std::memory_order_acquire);
    ctx.rax = static_cast<uint32_t>(LastPalette(static_cast<int32_t>(ctx.rax), current, s->own[now].srv,
                                                s->own[1 - now].srv,
                                                s->filled[1 - now].load(std::memory_order_acquire)));
}

// 4. The skinning job (+0x778B70, a mesh skinned by a compute job before it is drawn; none of these
// men's, bout 368): rax the part's start (its +0x9D8770), r14 the binding, r15 the job's item
// ([item+0x18] the part), [rsp+0xA8] the palette's holder for its own call. The binder's rule.
constexpr uintptr_t kJobPart = 0x18;
constexpr uintptr_t kJobHolder = 0xA8;
void OnPreSkin(SafetyHookContext& ctx) {
    if (g_active.load(std::memory_order_relaxed) == 0) return;
    const int i = SlotOf(ctx.r14);
    if (i < 0) return;
    Slot& s = g_slots[i];
    s.jobSeen.fetch_add(1, std::memory_order_relaxed);
    uintptr_t part = 0;
    if (!ReadValue(ctx.r15 + kJobPart, &part)) return;
    uint32_t start = 0;
    bool gear = false, cap = false;
    if (!TakesOwn(s, ctx.r14, part, static_cast<uint32_t>(ctx.rax), &start, &gear, &cap)) return;
    const uintptr_t holder = reinterpret_cast<uintptr_t>(&s.own[s.now.load(std::memory_order_acquire)]);
    if (!Write(ctx.rsp + kJobHolder, &holder, sizeof(holder))) return;
    ctx.rax = start;
    if (cap) {
        s.capDraws.fetch_add(1, std::memory_order_relaxed);
        return;
    }
    s.jobDraws.fetch_add(1, std::memory_order_relaxed);
    s.mainMoved.fetch_add(1, std::memory_order_relaxed);  // the job skins for the main view
    if (gear) s.gearDraws.fetch_add(1, std::memory_order_relaxed);
}

const char* CapUseName(int use) {
    return use == kCapHead ? "under the head" : use == kCapBody ? "on his body" : "not used";
}

using HookFn = void (*)(SafetyHookContext&);

// The first 300 ms after a slot's first copy: the census window.
bool CensusOpen(const Slot& s) {
    const uint64_t first = s.firstFillTick.load(std::memory_order_relaxed);
    return first && Elapsed(GetTickCount64(), first) <= kMainViewMs;
}

}  // namespace

// --- The game's thread ----------------------------------------------------------------------------

void Install(uintptr_t base) {
    g_base = base;
    IMAGE_DOS_HEADER dos{};
    IMAGE_NT_HEADERS64 nt{};
    uint32_t textBegin = 0, textSize = 0, image = 0;
    if (ReadValue(base, &dos) && ReadValue(base + static_cast<uintptr_t>(dos.e_lfanew), &nt)) {
        image = nt.OptionalHeader.SizeOfImage;
        const uintptr_t first = base + static_cast<uintptr_t>(dos.e_lfanew) + offsetof(IMAGE_NT_HEADERS64, OptionalHeader) +
                                nt.FileHeader.SizeOfOptionalHeader;
        for (int k = 0; k < nt.FileHeader.NumberOfSections; ++k) {
            IMAGE_SECTION_HEADER sec{};
            if (ReadValue(first + static_cast<uintptr_t>(k) * sizeof(sec), &sec) &&
                std::memcmp(sec.Name, ".text", 6) == 0) {
                textBegin = sec.VirtualAddress;
                textSize = sec.Misc.VirtualSize;
            }
        }
    }
    const auto fetch = [&](uint32_t rva, size_t size) -> const uint8_t* {
        if (!image || static_cast<uint64_t>(rva) + size > image) return nullptr;
        return reinterpret_cast<const uint8_t*>(base + rva);
    };
    const auto find = [&](const char* pattern) -> uint32_t {
        if (!textSize) return 0;
        sigs::Pattern p;
        size_t where[2] = {};
        const size_t n = sigs::Parse(pattern, p)
                             ? sigs::FindAll(reinterpret_cast<const uint8_t*>(base + textBegin), textSize, p, where, 1)
                             : 0;
        return n == 1 ? textBegin + static_cast<uint32_t>(where[0]) : 0;
    };
    LocateSites(fetch, find, g_sites);
    bool all = true;
    for (const uint32_t at : g_sites) all = all && at != 0;
    // The game's upload, for the head's own rows.
    const uint32_t upload = all ? UploadTarget(fetch, g_sites[kAtFillA], g_sites[kAtFillB]) : 0;
    // The head's buffers are made and indexed with the game's own functions, read from its own calls.
    const uint32_t make = all ? CallTarget(fetch, g_sites[kAtSize] + kMakeCallAt, kMakeCall) : 0;
    const uint32_t index = all ? CallTarget(fetch, g_sites[kAtDraw] + kIndexCallAt, kIndexCall) : 0;
    all = all && upload != 0 && make != 0 && index != 0;
    g_upload = upload ? reinterpret_cast<UploadFn>(base + upload) : nullptr;
    g_make = make ? reinterpret_cast<MakeFn>(base + make) : nullptr;
    g_index = index ? reinterpret_cast<IndexFn>(base + index) : nullptr;
    if (all) {
        const HookFn fns[kSiteCount] = {
            TSV_PERF_MID(OnSize, "DecapFragmentGame: OnSize"), TSV_PERF_MID(OnFillA, "DecapFragmentGame: OnFillA"),
            TSV_PERF_MID(OnFillB, "DecapFragmentGame: OnFillB"), TSV_PERF_MID(OnDraw, "DecapFragmentGame: OnDraw"),
            TSV_PERF_MID(OnPreSkin, "DecapFragmentGame: OnPreSkin"),
            TSV_PERF_MID(OnPalette, "DecapFragmentGame: OnPalette"),
            TSV_PERF_MID(OnLastPalette, "DecapFragmentGame: OnLastPalette")};
        for (int k = 0; k < kSiteCount && all; ++k) {
            g_hooks[k] = safetyhook::create_mid(reinterpret_cast<void*>(base + g_sites[k]), fns[k]);
            all = static_cast<bool>(g_hooks[k]);
        }
        if (!all) {
            for (auto& h : g_hooks) h = {};
        }
    }
    g_ready.store(all, std::memory_order_release);
    slicedraw::Install(base);  // slice.txt `halves`: it draws with the same palettes
    char sites[520];
    int used = 0;
    sites[0] = '\0';
    for (int k = 0; k < kSiteCount && used >= 0 && used < static_cast<int>(sizeof(sites)); ++k) {
        used += std::snprintf(sites + used, sizeof(sites) - static_cast<size_t>(used), "%s%s +0x%X", k ? ", " : "",
                              kSites[k]->name, g_sites[k]);
    }
    Log("%s: the flying head's own palette %s (%s; its buffers made by the game's +0x%X, indexed by +0x%X, filled by "
        "+0x%X; his own palette untouched)%s",
        kName, all ? "hooked" : "NOT hooked", sites, make, index, upload,
        all ? "" : ": `head_fly fragment` falls back to `clean` (the head hidden, the stump shown)");
}

void Remove() {
    slicedraw::Remove();
    for (int i = 0; i < kSlots; ++i) Free(i);
    g_ready.store(false, std::memory_order_release);
    for (auto& h : g_hooks) h = {};
}

bool CanFly(const Settings& s, char* why, size_t size) {
    const char* no = s.fly != Fly::Fragment                       ? "not `head_fly fragment`"
                     : !g_ready.load(std::memory_order_acquire)   ? "the flying head's hooks are not made"
                     : g_faulted.load(std::memory_order_relaxed)  ? "a flying head's write faulted earlier"
                                                                  : nullptr;
    if (no) std::snprintf(why, size, "%s", no);
    return no == nullptr;
}

bool Take(const Cut& cut, const Settings& s, uintptr_t ignore, const Group* groups, int count, uint16_t* hide,
          int* hideCount, char* text, size_t size) {
    *hideCount = 0;
    const auto refuse = [&](const char* why) {
        std::snprintf(text, size, "%s", why);
        return false;
    };
    if (!fragment::CanFly(s, text, size)) return false;
    const uintptr_t person = cut.person;
    uintptr_t binding = 0, owner = 0, parts = 0, resource = 0, records = 0;
    int32_t partCount = 0, withRoot = 0;
    if (!ReadValue(person + kModel, &binding) || binding < 0x10000 || !ReadValue(binding + kOwner, &owner) ||
        owner != person) {
        return refuse("his render model's owner is not him");
    }
    if (!ReadValue(binding + kParts, &parts) || parts < 0x10000 || !ReadValue(binding + kResource, &resource) ||
        !ReadValue(resource + 8, &partCount) || partCount <= 0 || partCount > kMostParts ||
        !ReadValue(binding + kRecords, &records) || records < 0x10000) {
        return refuse("his parts or skin records are not read");
    }
    if (!ReadValue(person + kJointCount, &withRoot) || withRoot < 2 || withRoot - 1 > kMostPaletteJoints) {
        return refuse("his joint count is not read");
    }
    const int32_t joints = withRoot - 1;
    for (int i = 0; i < kSlots; ++i) {
        if (g_slots[i].binding.load(std::memory_order_acquire) == binding) return refuse("his head flies already");
    }
    const int skull = cut.skull >= 0 ? cut.skull : -1;
    if (skull < 0) return refuse("his skull (c_head) is not known");
    // His skull's bind place (its inverse bind), for the check of his gear's rigid rows.
    float skullBind[3] = {};
    const bool bindKnown = BindOf(person, skull, joints, skullBind);
    // His gear can fly rigid when `head_gear rigid` and its skull row is there to carry it.
    const bool gearRigid = s.gearRigid && skull < joints;
    // His head's parts, by group: each part as the binder will see it. Each group logged (the owner:
    // "whatever they wore on the head before the cut is what flies").
    static PartSet set, gearSet;
    static PartWhy whyOf[kMostParts];
    set = PartSet{};
    gearSet = PartSet{};
    int flying = 0, emptyGroups = 0, partsFly = 0, withChildren = 0, notDrawn = 0;
    int gearGroups = 0, gearParts = 0, gearRows = 0;
    uint16_t gearIndex[kMostGearGroups] = {};
    int gearIndexCount = 0;
    PartWhy firstWhy = PartWhy::Ok;
    char each[1400];
    int used = 0;
    each[0] = '\0';
    for (int g = 0; g < count; ++g) {
        const Group& grp = groups[g];
        GroupParts gp;
        gp.children = grp.children;
        for (int p = grp.mesh[0]; p < grp.mesh[1] && p < partCount; ++p) {
            const PartFacts f = FactsOf(parts, records, p);
            whyOf[p] = PartFlies(f, joints);
            gp.Add(whyOf[p], f.joints);
        }
        const GroupFate fate = gp.Fate(gearRigid);
        if (fate == GroupFate::Flies) {
            ++flying;
            partsFly += gp.parts;
            for (int p = grp.mesh[0]; p < grp.mesh[1] && p < partCount; ++p) {
                set.Add(p);
                if (whyOf[p] == PartWhy::Gear) gearSet.Add(p);
            }
            if (gp.gear > 0) {
                ++gearGroups;
                gearParts += gp.gear;
                if (gp.gearRows > gearRows) gearRows = gp.gearRows;
                if (gearIndexCount < kMostGearGroups) gearIndex[gearIndexCount++] = grp.index;
            }
        } else if (fate == GroupFate::Empty) {
            ++emptyGroups;
        } else {
            if (grp.children > 0) ++withChildren;
            else ++notDrawn;
            if (firstWhy == PartWhy::Ok && gp.firstNo != PartWhy::Ok) firstWhy = gp.firstNo;
            hide[(*hideCount)++] = grp.index;
        }
        // The group, for the log: its name (an Oni mask's mesh) or kind and hash, its parts, its fate.
        const char* mask = onimasks::MaskGroupName(grp.hash);
        const dismember::HeadKind kind = dismember::HeadKindOf(grp.hash);
        char fateText[200];
        if (fate == GroupFate::Flies && gp.gear > 0) {
            std::snprintf(fateText, sizeof(fateText),
                          "FLIES (%d on his skeleton's rows, %d the game simulates: rigid on the skull, %d row(s))",
                          gp.skeleton, gp.gear, gp.gearRows);
        } else if (fate == GroupFate::Flies) {
            std::snprintf(fateText, sizeof(fateText), "FLIES (%d on his skeleton's rows)", gp.skeleton);
        } else if (fate == GroupFate::Empty) {
            std::snprintf(fateText, sizeof(fateText), "empty (nothing drawn)");
        } else {
            std::snprintf(fateText, sizeof(fateText), "HIDDEN on his body (%s)", gp.Why(gearRigid));
        }
        if (used < static_cast<int>(sizeof(each)) - 1) {
            const int wrote = std::snprintf(each + used, sizeof(each) - static_cast<size_t>(used),
                                            "%s#%u %s%s%s %016llX, %d part(s): %s", g ? "; " : "", static_cast<unsigned>(grp.index),
                                            mask ? "the Oni mask " : "", mask ? mask : dismember::HeadKindName(kind),
                                            mask ? "" : (kind == dismember::HeadKind::None ? "?" : ""),
                                            static_cast<unsigned long long>(grp.hash), gp.parts, fateText);
            if (wrote > 0) used += wrote;
        }
    }
    Log("%s: %llX the head's groups at the cut (%d shown, by name): %s", kName, static_cast<unsigned long long>(person),
        count, each);
    if (flying == 0) {
        char why[200];
        std::snprintf(why, sizeof(why),
                      "none of his %d shown head group(s) can be drawn from a palette of its own (%d with attached "
                      "things, %d with a part that cannot: %s, %d empty)",
                      count, withChildren, notDrawn, PartWhyName(firstWhy), emptyGroups);
        return refuse(why);
    }
    // The flight, as the puppet's.
    Launch l;
    Flight f;
    float speed = 0.0f;
    char ground[96];
    if (!PlanFlight(cut, s, ignore, skull, &l, &f, &speed, ground, sizeof(ground))) return refuse(ground);
    // A slot: a free one, else the oldest (its head is hidden on his body instead).
    int si = -1;
    for (int i = 0; i < kSlots && si < 0; ++i) {
        if (!g_slots[i].binding.load(std::memory_order_acquire)) si = i;
    }
    if (si < 0) {
        uint64_t oldest = ~0ULL;
        for (int i = 0; i < kSlots; ++i) {
            if (g_slots[i].takeTick < oldest) {
                oldest = g_slots[i].takeTick;
                si = i;
            }
        }
        const uintptr_t who = g_slots[si].person;
        Free(si);
        HideLater(who, "8 heads fly or lie about: the oldest goes back to being hidden on his body");
    }
    Slot& slot = g_slots[si];
    {
        std::lock_guard guard(slot.lock);
        slot.person = person;
        slot.joints = joints;
        slot.parts = set;
        slot.gear = gearSet;
        slot.gearRows = gearParts > 0 ? gearRows : 0;
        std::memcpy(slot.skullBind, skullBind, sizeof(skullBind));
        slot.bindKnown = bindKnown;
        std::memcpy(slot.gearGroups, gearIndex, sizeof(gearIndex));
        slot.gearGroupCount = gearIndexCount;
        slot.gearState.store(gearParts > 0 ? kGearPending : kGearNone, std::memory_order_relaxed);
        slot.gearDraws.store(0, std::memory_order_relaxed);
        slot.jobDraws.store(0, std::memory_order_relaxed);
        slot.jobSeen.store(0, std::memory_order_relaxed);
        {
            std::lock_guard census(slot.censusLock);
            slot.census = Census{};
        }
        slot.censusSaid = false;
        for (auto* c : {&slot.mainMoved, &slot.mainKept, &slot.mainOther, &slot.shadowMoved, &slot.otherMoved,
                        &slot.unknownMoved, &slot.viaA, &slot.viaB, &slot.viaOther}) {
            c->store(0, std::memory_order_relaxed);
        }
        slot.stayed.store(0, std::memory_order_relaxed);
        slot.gearStandIns.store(0, std::memory_order_relaxed);
        slot.gearOff = -1.0f;
        slot.gearSaid = false;
        for (auto& f : slot.filled) f.store(false, std::memory_order_relaxed);
        slot.sizedFrame.store(0xFFFFFFFFu, std::memory_order_relaxed);
        slot.sized.store(0, std::memory_order_relaxed);
        slot.fills.store(0, std::memory_order_relaxed);
        slot.draws.store(0, std::memory_order_relaxed);
        slot.refused.store(0, std::memory_order_relaxed);
        slot.standIns.store(0, std::memory_order_relaxed);
        slot.firstFillTick.store(0, std::memory_order_relaxed);
        slot.kept = false;
        slot.skullKeptOk = false;
        std::memcpy(slot.launchAt, l.at, sizeof(l.at));
        slot.flight = f;
        slot.age = 0.0f;
        slot.skull = skull;
        slot.why[0] = '\0';
        slot.takeTick = GetTickCount64();
        slot.workSaid = slot.landSaid = slot.restSaid = slot.capSaid = false;
        for (Slot::Cap& c : slot.caps) c.use.store(kCapNone, std::memory_order_relaxed);
        slot.closed.store(false, std::memory_order_relaxed);
        slot.shape = nullptr;
        slot.capDraws.store(0, std::memory_order_relaxed);
        slot.capStandIns.store(0, std::memory_order_relaxed);
    }
    slot.binding.store(binding, std::memory_order_release);
    g_active.fetch_add(1, std::memory_order_relaxed);
    headwear::WatchDraws(true);
    char gearText[200];
    if (gearParts > 0) {
        std::snprintf(gearText, sizeof(gearText),
                      "; %d of them with gear the game simulates (%d part(s) rigid on the skull, %d row(s); the "
                      "skull's bind place %s)",
                      gearGroups, gearParts, gearRows, bindKnown ? "read" : "NOT read: the gear will be hidden");
    } else {
        gearText[0] = '\0';
    }
    std::snprintf(text, size,
                  "slot %d; %d of %d head group(s) fly (%d part(s) drawn from a palette of their own, %d joints%s), "
                  "%d hidden (%d with attached things, %d with a part that cannot fly%s%s), %d empty; pops %.0f cm in "
                  "%d ms, launched %.0f cm/s (%.0f %.0f %.0f), tumble %.0f deg/s; plans to land %.0f cm out after "
                  "%.0f ms, %d bounce(s), rest %.0f cm from the neck after %.0f ms (across the ground x%.2f for "
                  "`fly_most` %.0f); ground %s",
                  si + 1, flying, count, partsFly, joints, gearText, *hideCount, withChildren, notDrawn,
                  notDrawn ? ": " : "", notDrawn ? PartWhyName(firstWhy) : "", emptyGroups, s.pop, s.popMs, speed,
                  l.vel[0], l.vel[1], l.vel[2], l.spin / kDegree,
                  f.landAt >= 0.0f ? std::hypot(f.landed[0] - l.at[0], f.landed[1] - l.at[1]) : 0.0f,
                  f.landAt * 1000.0f, f.bounces, f.reach, f.restAt * 1000.0f, f.scaled, s.flyMost, ground);
    return true;
}

namespace {
// The slot of `person`'s flying head, or null.
Slot* SlotOfPerson(uintptr_t person) {
    for (Slot& s : g_slots) {
        if (person && s.binding.load(std::memory_order_acquire) && s.person == person) return &s;
    }
    return nullptr;
}
}  // namespace

bool CloseNeck(const Cut& cut, const Settings& s, const CapGroup caps[2], bool bodyOpen, CapPlan* plan, char* text,
               size_t size) {
    *plan = CapPlan{};
    Slot* slot = SlotOfPerson(cut.person);
    const auto refuse = [&](const char* why) {
        std::snprintf(text, size, "%s", why);
        return false;
    };
    if (!slot) return refuse("his head is in no slot");
    const int32_t joints = slot->joints;
    if (cut.root < 1 || cut.spine < 0 || cut.spine >= cut.root || cut.skull <= cut.root ||
        cut.shoulder[0] <= cut.skull || cut.shoulder[0] >= joints || cut.shoulder[1] <= cut.skull ||
        cut.shoulder[1] >= joints) {
        std::snprintf(text, size, "his joints are not laid out as measured (c_spine3 %d, c_neck %d, c_head %d, shoulders %d %d of %d)",
                      cut.spine, cut.root, cut.skull, cut.shoulder[0], cut.shoulder[1], joints);
        return false;
    }
    float neckBind[3] = {};
    if (!BindOf(cut.person, cut.root, joints, neckBind)) return refuse("c_neck's bind place was not read");
    const NeckShape* shape = PickNeckShape(neckBind);
    if (!shape) {
        std::snprintf(text, size, "his neck is none of those measured (c_neck's bind place %.1f %.1f %.1f)", neckBind[0],
                      neckBind[1], neckBind[2]);
        return false;
    }
    uintptr_t parts = 0, records = 0, resource = 0;
    int32_t partCount = 0;
    const uintptr_t binding = slot->binding.load(std::memory_order_acquire);
    if (!ReadValue(binding + kParts, &parts) || !ReadValue(binding + kRecords, &records) ||
        !ReadValue(binding + kResource, &resource) || !ReadValue(resource + 8, &partCount)) {
        return refuse("his parts are not read");
    }
    bool usable[2] = {};
    char each[2][160];
    for (int k = 0; k < 2; ++k) {
        const CapGroup& g = caps[k];
        if (!g.cap || !g.usable) {
            std::snprintf(each[k], sizeof(each[k]), "%s", !g.cap ? "none measured in his model" : "that arm is off");
            continue;
        }
        float elbow[3] = {};
        const float off = BindOf(cut.person, cut.elbow[k], joints, elbow) ? Apart(elbow, g.cap->at) : -1.0f;
        int drawn = 0;
        PartWhy no = PartWhy::Ok;
        for (int p = g.mesh[0]; p < g.mesh[1] && p < partCount && p < kMostParts; ++p) {
            const PartWhy w = PartFlies(FactsOf(parts, records, p), joints);
            if (w == PartWhy::Ok) ++drawn;
            else if (w != PartWhy::NoMesh && no == PartWhy::Ok) no = w;
        }
        // A part without its mesh yet is no refusal (the group is hidden until it is shown): counted only.
        usable[k] = off >= 0.0f && off <= kCapElbowCm && no == PartWhy::Ok && g.mesh[1] <= partCount &&
                    CapLastJoint(*g.cap) < joints;
        std::snprintf(each[k], sizeof(each[k]), "group #%u %016llX, %d part(s) with a mesh, %.1f cm from that elbow's bind place%s%s",
                      static_cast<unsigned>(g.group), static_cast<unsigned long long>(g.cap->hash), drawn, off,
                      usable[k] ? "" : ": NOT usable: ", usable[k] ? "" : no != PartWhy::Ok ? PartWhyName(no) : "not where measured");
    }
    *plan = PlanCaps(usable, bodyOpen && s.bodyCap);
    if (plan->head < 0) {
        std::snprintf(text, size, "no arm's cap to close it with (left: %s; right: %s)", each[0], each[1]);
        return false;
    }
    {
        std::lock_guard guard(slot->lock);
        slot->shape = shape;
        slot->neckJoint = cut.root;
        slot->spineJoint = cut.spine;
        for (int k = 0; k < 2; ++k) {
            slot->shoulderJoint[k] = cut.shoulder[k];
            slot->caps[k].cap = caps[k].cap;
            slot->caps[k].from = usable[k] ? caps[k].mesh[0] : 0;
            slot->caps[k].to = usable[k] ? caps[k].mesh[1] : 0;
        }
    }
    slot->closed.store(true, std::memory_order_release);
    slot->caps[plan->head].use.store(kCapHead, std::memory_order_release);
    if (plan->body >= 0) slot->caps[plan->body].use.store(kCapBody, std::memory_order_release);
    std::snprintf(text, size,
                  "the %s arm's gore cap closes it, %s neck (left: %s; right: %s), at %.1f %.1f %.1f in his bind pose; %s",
                  plan->head ? "right" : "left", shape->name, each[0], each[1], shape->at[0], shape->at[1], shape->at[2],
                  !bodyOpen          ? "his neck stump closes his body"
                  : plan->body >= 0  ? "he has no neck stump: the other arm's closes his body"
                  : !s.bodyCap       ? "he has no neck stump: his body stays open (`body_cap off`)"
                                     : "he has no neck stump and no second cap: his body stays open");
    return true;
}

void Tune(const Settings& s) {
    if (g_active.load(std::memory_order_relaxed) == 0) return;
    std::lock_guard guard(g_tuneLock);
    g_tune = s;
}

bool CapsOf(uintptr_t person, CapUse* out) {
    const Slot* s = SlotOfPerson(person);
    if (!s) return false;
    for (int k = 0; k < 2; ++k) out->use[k] = s->caps[k].use.load(std::memory_order_relaxed);
    out->standIns = s->capStandIns.load(std::memory_order_relaxed);
    return true;
}

void UseCap(uintptr_t person, int arm, int use) {
    Slot* s = SlotOfPerson(person);
    if (!s || arm < 0 || arm > 1) return;
    if (use != kCapNone && s->caps[arm].to <= s->caps[arm].from) return;
    s->caps[arm].use.store(use, std::memory_order_release);
}

bool PaletteReady() { return g_ready.load(std::memory_order_acquire); }
bool MakePalette(Holder* h, int32_t rows) { return PaletteReady() && MakeBuffer(h, static_cast<uint32_t>(rows)); }
int32_t PaletteIndex(Holder* h) {
    __try {
        return g_index(h);
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return -1;
    }
}
bool UploadRows(const void* rows, uint32_t bytes, const Holder& to) {
    int32_t count = 0, stride = 0;
    if (!ReadValue(to.buffer + kBufferCount, &count) || !ReadValue(to.buffer + kBufferStride, &stride) || count <= 0 ||
        stride <= 0 || bytes > static_cast<uint64_t>(count) * static_cast<uint64_t>(stride)) {
        return false;
    }
    return CallUpload(reinterpret_cast<uintptr_t>(rows), bytes, to.buffer, 0);
}
bool PartTaken(uintptr_t binding, int part) {
    if (g_active.load(std::memory_order_relaxed) == 0) return false;
    const int i = SlotOf(binding);
    return i >= 0 && (g_slots[i].parts.Has(part) || CapOf(g_slots[i], static_cast<uintptr_t>(part)) >= 0);
}

void Step(uint64_t now) {
    slicedraw::Step(now);
    headwear::WatchDraws(g_active.load(std::memory_order_relaxed) > 0 || slicedraw::Active());
    if (g_active.load(std::memory_order_relaxed) == 0) return;
    for (int i = 0; i < kSlots; ++i) {
        Slot& s = g_slots[i];
        const uintptr_t binding = s.binding.load(std::memory_order_acquire);
        if (!binding) continue;
        const uintptr_t person = s.person;
        const unsigned long long who = person;
        uintptr_t model = 0, owner = 0;
        const bool there = ReadValue(person + kModel, &model) && model == binding &&
                           ReadValue(binding + kOwner, &owner) && owner == person;
        const uint32_t sized = s.sized.load(std::memory_order_relaxed);
        const uint32_t fills = s.fills.load(std::memory_order_relaxed);
        const uint32_t draws = s.draws.load(std::memory_order_relaxed);
        const uint32_t refused = s.refused.load(std::memory_order_relaxed);
        const uint32_t standIns = s.standIns.load(std::memory_order_relaxed);
        const uint32_t gearDraws = s.gearDraws.load(std::memory_order_relaxed);
        const uint32_t gearStandIns = s.gearStandIns.load(std::memory_order_relaxed);
        const uint32_t jobDraws = s.jobDraws.load(std::memory_order_relaxed);
        const uint32_t jobSeen = s.jobSeen.load(std::memory_order_relaxed);
        const uint32_t mainMoved = s.mainMoved.load(std::memory_order_relaxed);
        const uint32_t mainKept = s.mainKept.load(std::memory_order_relaxed);
        const uint32_t mainOther = s.mainOther.load(std::memory_order_relaxed);
        const uint32_t shadowMoved = s.shadowMoved.load(std::memory_order_relaxed);
        const uint32_t otherMoved = s.otherMoved.load(std::memory_order_relaxed);
        const uint32_t unknownMoved = s.unknownMoved.load(std::memory_order_relaxed);
        char passes[360];
        std::snprintf(passes, sizeof(passes),
                      "THE MAIN VIEW %u part draw(s) from the head's own palette, %u of his head's left on his, %u of "
                      "another model of his; shadows %u, other cameras %u, not told %u (the passes %s); the skinning job %u of "
                      "%u",
                      mainMoved, mainKept, mainOther, shadowMoved, otherMoved, unknownMoved,
                      headwear::SitesWatchable() ? "told by the draw sites" : "NOT told: the draw sites are not hooked",
                      jobDraws, jobSeen);
        const uint32_t stayed = s.stayed.load(std::memory_order_relaxed);
        const uint64_t firstFill = s.firstFillTick.load(std::memory_order_relaxed);
        float age = 0.0f, gearOff = -1.0f;
        {
            std::lock_guard guard(s.lock);
            age = s.age;
            gearOff = s.gearOff;
        }
        const Flight& f = s.flight;
        const auto stop = [&](const char* reason) {
            Free(i);
            Log("%s: %llX the flying head NOT drawn from its own palette: %s (%u sized, %u copies, %u parts drawn, "
                "%u without a palette, %u refused, %u copies of the game's own rows)%s",
                kName, who, reason, sized, fills, draws, standIns, refused, stayed,
                there ? ": his head is hidden on his body instead (`clean`)" : "; he is gone");
            if (there) HideLater(person, reason);
        };
        if (!there) {
            Log("%s: %llX gone after %.2f s of the flying head (%u copies, %u parts drawn): the slot freed", kName, who,
                age, fills, draws);
            Free(i);
            continue;
        }
        if (g_faulted.load(std::memory_order_relaxed)) {
            stop(s.makeFailed ? "the game made no buffer for the head's own palette (no more flying heads until the "
                                "game restarts)"
                              : "a read or an upload of the palette's rows faulted (no more flying heads until the "
                                "game restarts)");
            continue;
        }
        if (standIns > 0) {
            stop("a draw of his head used no palette of his (not moving or pre-skinned): it would show on his "
                 "body too");
            continue;
        }
        if (fills == 0 && Elapsed(now, s.takeTick) > kFirstFillMs) {
            stop(sized ? "the head's own palette was turned over but no worker wrote its rows in 500 ms"
                       : "his palette was not made in 500 ms (not drawn, or the size hook never saw him)");
            continue;
        }
        if (fills > 0 && draws + gearDraws + jobDraws == 0 && firstFill && Elapsed(now, firstFill) > kFirstDrawMs) {
            stop("the head's copy was written but none of his head's parts was drawn from it in 500 ms");
            continue;
        }
        // The main view (bout 359: "Still on body"): none of his head's main-view draws took the head's
        // palette 300 ms after the first one, so the view still draws his head on his shoulders: hidden
        // instead, the stump shown (`clean`). Never left on his shoulders.
        // The census, once, as the 300 ms are up (whatever the decision): which cause it is.
        if (firstFill && !s.censusSaid && Elapsed(now, firstFill) > kMainViewMs) {
            s.censusSaid = true;
            Census c;
            {
                std::lock_guard census(s.censusLock);
                c = s.census;
            }
            char others[400];
            int used = std::snprintf(others, sizeof(others), "%d binding(s)", c.bindingCount);
            for (int k = 0; k < c.bindingCount && used > 0 && used < static_cast<int>(sizeof(others)); ++k) {
                used += std::snprintf(others + used, sizeof(others) - static_cast<size_t>(used), " %llX",
                                      static_cast<unsigned long long>(c.bindings[k]));
            }
            for (int k = 0; k < c.keyCount && used > 0 && used < static_cast<int>(sizeof(others)); ++k) {
                used += std::snprintf(others + used, sizeof(others) - static_cast<size_t>(used), "%s%016llX",
                                      k ? " " : ", mesh keys ", static_cast<unsigned long long>(c.keys[k]));
            }
            Log("%s: %llX THE MAIN VIEW'S CENSUS (%llu ms after the first copy): at the draw sites, %u record(s) of "
                "his flying model's head, %u of its other parts, %u of another model of his (%s); his head's binder "
                "calls via site A %u, site B %u, other %u; the main view moved %u, kept %u: %s",
                kName, who, static_cast<unsigned long long>(kMainViewMs), c.ownHead, c.ownBody, c.other, others,
                s.viaA.load(std::memory_order_relaxed), s.viaB.load(std::memory_order_relaxed),
                s.viaOther.load(std::memory_order_relaxed), mainMoved, mainKept, CauseName(CauseOf(c, mainMoved)));
            // Where the head is drawn against his body's own skull (posed on, unseen): what the picture
            // must show at this moment. Near 0 cm the head would still look to sit on his shoulders.
            HeadNow head;
            float skull[3];
            if (HeadNowOf(person, &head) && JointWorld(person, s.skull, skull)) {
                float at[3];
                for (int k = 0; k < 3; ++k) {
                    at[k] = head.move.t[k];
                    for (int m = 0; m < 3; ++m) at[k] += head.move.R[k * 3 + m] * s.from[m];
                }
                Log("%s: %llX the flying skull is %.0f cm from his body's (%.0f cm above it) %.0f ms of the world's "
                    "time after the cut, the world at x%.2f",
                    kName, who, Apart(at, skull), at[2] - skull[2], age * 1000.0f, blockhit::GameTimeScale());
            }
        }
        if (firstFill && MainViewMissed(mainMoved, Elapsed(now, firstFill), kMainViewMs)) {
            char why[560];
            std::snprintf(why, sizeof(why),
                          "the main view drew none of his head's parts from its own palette in %llu ms (%s): his head would "
                          "stay on his shoulders",
                          static_cast<unsigned long long>(kMainViewMs), passes);
            stop(why);
            continue;
        }
        if (!s.workSaid && mainMoved > 0) {
            s.workSaid = true;
            Log("%s: %llX the flying head is drawn from its own palette IN THE MAIN VIEW (%u sized, %u copies; %s; "
                "indices %d and %d; %u refused): the stump stays on his body",
                kName, who, sized, fills, passes, s.own[0].srv, s.own[1].srv, refused);
        }
        // His gear (Decap.h "The head's simulated gear"): rigid on the flying skull, or hidden on his
        // body after all (the check at the first copy failed, or a draw of it used no palette of his).
        const int gear = s.gearState.load(std::memory_order_acquire);
        if (gear == kGearRigid && gearStandIns > 0) {
            s.gearState.store(kGearRefused, std::memory_order_release);
            s.gearSaid = true;
            Log("%s: %llX the head's simulated gear HIDDEN on his body after all: a draw of it used no palette of "
                "his (%u), so it would show on his body too (%u gear part draws from the skull's rows before); the "
                "rest of the head flies",
                kName, who, gearStandIns, gearDraws);
            QueueGroupHide(s, "a draw of the head's simulated gear used no palette of his");
        } else if (!s.gearSaid && gear == kGearRefused) {
            s.gearSaid = true;
            Log("%s: %llX the head's simulated gear NOT drawn rigid on the flying skull: %s (%.1f cm, at most %.0f); "
                "%d group(s) hidden on his body instead, the rest of the head flies",
                kName, who,
                s.bindKnown ? "the skull's row does not draw its bind place where the game has his skull"
                            : "the skull's bind place (its inverse bind) was not read",
                gearOff, kGearCheckCm, s.gearGroupCount);
            QueueGroupHide(s, "the head's simulated gear cannot be drawn rigid on the flying skull");
        } else if (!s.gearSaid && gear == kGearRigid && gearDraws > 0) {
            s.gearSaid = true;
            Log("%s: %llX the head's simulated gear (masks, their hair and ropes) drawn RIGID on the flying skull: "
                "%d group(s), %d row(s), %u part draws so far; the skull's row checked %.1f cm from his skull (at "
                "most %.0f)",
                kName, who, s.gearGroupCount, s.gearRows, gearDraws, gearOff, kGearCheckCm);
        }
        if (!s.capSaid && s.closed.load(std::memory_order_relaxed) && firstFill && Elapsed(now, firstFill) > kMainViewMs) {
            s.capSaid = true;
            const uint32_t capDraws = s.capDraws.load(std::memory_order_relaxed);
            Log("%s: %llX the flying head's neck %s: %u part draw(s) of its gore cap(s) from the head's own palette "
                "(left arm's: %s; right arm's: %s), %u without it",
                kName, who, capDraws ? "is CLOSED" : "shows NO cap (none of its draws came)", capDraws,
                CapUseName(s.caps[0].use.load(std::memory_order_relaxed)),
                CapUseName(s.caps[1].use.load(std::memory_order_relaxed)),
                s.capStandIns.load(std::memory_order_relaxed));
        }
        if (!s.landSaid && f.landAt >= 0.0f && age >= f.landAt) {
            s.landSaid = true;
            Log("%s: %llX head lands %.0f cm from the neck after %.0f ms (%u copies; %s; %u of its simulated gear)",
                kName, who, std::hypot(f.landed[0] - s.launchAt[0], f.landed[1] - s.launchAt[1]), f.landAt * 1000.0f,
                fills, passes, gearDraws);
        }
        if (!s.restSaid && age >= f.restAt) {
            s.restSaid = true;
            Log("%s: %llX head rests %.0f cm from the neck after %.0f ms, %d bounce(s) (%u copies; %s; %u of its "
                "simulated gear, %u refused, %u copies of the game's own rows); it stays until his body is gone",
                kName, who, f.reach, f.restAt * 1000.0f, f.bounces, fills, passes, gearDraws, refused, stayed);
        }
    }
}

bool HeadNowOf(uintptr_t person, HeadNow* out) {
    if (!person || !out || g_active.load(std::memory_order_relaxed) == 0) return false;
    for (int i = 0; i < kSlots; ++i) {
        Slot& s = g_slots[i];
        if (!s.binding.load(std::memory_order_acquire)) continue;
        std::lock_guard guard(s.lock);
        if (s.person != person || !s.kept || !s.skullKeptOk) continue;
        float pos[3], angle = 0.0f;
        At(s.flight, s.age, pos, &angle);
        for (int k = 0; k < 3; ++k) pos[k] += s.shift[k];
        out->skull = s.skull;
        std::memcpy(out->skullKept, s.skullKept, sizeof(out->skullKept));
        out->move = FlightMove(s.from, pos, s.flight.axis, angle);
        return true;
    }
    return false;
}

void NoteSiteRecord(uintptr_t binding, uintptr_t part, int pass) {
    if (pass != 1 || g_active.load(std::memory_order_relaxed) == 0 || binding < 0x10000) return;
    uintptr_t owner = 0;
    bool ownerRead = false;
    for (Slot& s : g_slots) {
        const uintptr_t own = s.binding.load(std::memory_order_acquire);
        if (!own || !CensusOpen(s)) continue;
        if (binding == own) {
            uintptr_t parts = 0;
            const bool head = ReadValue(binding + kParts, &parts) && part >= parts && (part - parts) % kPartSize == 0 &&
                              (part - parts) / kPartSize < static_cast<uintptr_t>(kMostParts) &&
                              s.parts.Has(static_cast<int>((part - parts) / kPartSize));
            std::lock_guard census(s.censusLock);
            ++(head ? s.census.ownHead : s.census.ownBody);
            return;
        }
        if (!ownerRead) {
            ownerRead = true;
            if (!ReadValue(binding + kOwner, &owner)) owner = 0;
        }
        if (owner && (owner == s.person || owner == own)) {
            uintptr_t mesh = 0;
            uint64_t key = 0;
            if (ReadValue(part, &mesh) && mesh >= 0x10000) ReadValue(mesh + kMeshKey, &key);
            std::lock_guard census(s.censusLock);
            s.census.AddOther(binding, key);
            return;
        }
    }
}

}  // namespace tsv::decap::fragment

namespace tsv::decap {

bool NextGroupHide(uintptr_t* person, uint16_t* groups, int* count, int most, char* why, size_t size) {
    std::lock_guard guard(fragment::g_groupHideLock);
    if (fragment::g_groupHideCount <= 0) return false;
    const fragment::GroupHide h = fragment::g_groupHides[0];
    for (int i = 1; i < fragment::g_groupHideCount; ++i) fragment::g_groupHides[i - 1] = fragment::g_groupHides[i];
    --fragment::g_groupHideCount;
    *person = h.person;
    *count = h.count < most ? h.count : most;
    std::memcpy(groups, h.groups, static_cast<size_t>(*count) * sizeof(uint16_t));
    std::snprintf(why, size, "%s", h.why);
    return true;
}

}  // namespace tsv::decap
