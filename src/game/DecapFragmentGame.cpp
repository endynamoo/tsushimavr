// `head_fly fragment` (flying-head, 2026-12-14): the clean stump and a flying head. The rules and the
// game's skinning, as read from the exe, are in Decap.h "The head's own palette"; docs/DECAPITATION.md
// "The flying head's own palette" has the research.
//
// Four mid hooks, made once at the start when each site's bytes are where they should be (else none):
//   size  (+0x59F93B)  a flying head's palette is made B + L + G matrices big (B the game's size);
//   fill  (+0x59EFC8, +0x59F352)  the head's copy at [B, B + L): his rows as at the cut, moved by
//         the flight, relative to this frame's camera; then G copies of the skull's moved row for
//         his simulated gear (Decap.h "The head's simulated gear"); uploaded on its own with the
//         game's +0x5063C0 at offset B (the game's own upload of [0, L) is left as it is, so the
//         simulated sections [L, B) are never overwritten: Decap.h "Two fixes from the headset");
//   draw  (+0xAADA10)  in a frame whose palette was made bigger, a part of his head takes its
//         start + B, a part of his gear B + L (the draws are recorded before the fill runs).
// Each hook costs one atomic load unless a head flies. The camera update checks that each head is
// drawn from its copy (else it is hidden on his body, as `clean`), logs its landing and rest, and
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
constexpr int kGearNone = 0, kGearPending = 1, kGearRigid = 2, kGearRefused = 3;
constexpr float kStall = 0.25f;         // s of wall time with no frame: the clock stands (a pause)
constexpr uint64_t kFirstFillMs = 500;  // no copy written this soon after the cut: hidden instead
constexpr uint64_t kFirstDrawMs = 500;  // no part drawn from it this soon after the first copy: hidden
constexpr uint64_t kMainViewMs = 300;   // no main-view draw of his head from the copy by then: hidden

// The game's upload of palette rows, +0x5063C0(rows, bytes, buffer, offset): a deferred copy of
// `bytes` from `rows` into the GPU buffer at `offset` (both workers call it right after the fill
// hooks, with offset 0 and his L rows).
using UploadFn = void(__fastcall*)(const void* rows, uint32_t bytes, void* buffer, uint32_t offset);
UploadFn g_upload = nullptr;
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

// --- The slots ------------------------------------------------------------------------------------

struct alignas(64) Slot {
    // The hooks' keys, set at the take before `binding` is published, cleared first at the free.
    std::atomic<uintptr_t> binding{0};
    uintptr_t person = 0;
    int32_t joints = 0;    // L: his joints less the root
    int32_t gearRows = 0;  // G: the rigid rows of his simulated gear, after the head's copy
    PartSet parts;         // every part that flies (his skeleton's and his gear's)
    PartSet gear;          // of those, his gear's (drawn from the rigid rows)
    float skullBind[3] = {};  // his skull's bind place (his model space), from its inverse bind
    bool bindKnown = false;
    // The hooks' own, published to the camera.
    std::atomic<int32_t> base{-1};       // B, from the size hook
    std::atomic<uint32_t> sizedFrame{0xFFFFFFFFu};  // the frame whose palette it made bigger
    std::atomic<uintptr_t> written{0};   // the frame's rows the head's copy went into
    std::atomic<uint32_t> sized{0}, fills{0}, draws{0}, refused{0}, standIns{0};
    std::atomic<uint32_t> gearDraws{0}, gearStandIns{0};
    std::atomic<uint32_t> early{0};      // draws recorded before that frame's copy was written
    std::atomic<uint32_t> jobDraws{0};   // the skinning job's parts moved to the copy
    std::atomic<uint32_t> jobSeen{0};    // the skinning job's calls for his binding (any part)
    // The binder's draws of his head by pass (Headwear's sites): moved to the copy, or not.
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
    bool workSaid = false, landSaid = false, restSaid = false, gearSaid = false;
    uint16_t gearGroups[kMostGearGroups] = {};
    int gearGroupCount = 0;
};
Slot g_slots[kSlots];
float g_kept[kSlots][kMostPaletteJoints * kRowFloats];
float g_moved[kSlots][kMostPaletteJoints * kRowFloats];
float g_gear[kSlots][kMostGearRows * kRowFloats];  // G copies of the skull's moved row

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

// 1. The palette's size: rax the game's (B), rbx the binding, rsi the person.
void OnSize(SafetyHookContext& ctx) {
    if (g_active.load(std::memory_order_relaxed) == 0) return;
    const int i = SlotOf(ctx.rbx);
    if (i < 0) return;
    Slot& s = g_slots[i];
    if (ctx.rsi != s.person) return;
    const int32_t total = static_cast<int32_t>(ctx.rax);
    int32_t bigger = 0;
    if (!Enlarge(total, s.joints, s.gearRows, &bigger)) {
        s.refused.fetch_add(1, std::memory_order_relaxed);
        return;
    }
    uint32_t frame = 0;
    if (!ReadValue(ctx.rbx + kFrame, &frame)) return;
    s.base.store(total, std::memory_order_release);
    s.sizedFrame.store(frame, std::memory_order_release);
    ctx.rax = static_cast<uint32_t>(bigger);
    s.sized.fetch_add(1, std::memory_order_relaxed);
}

// 2. The head's copy, written into the frame's rows (`rows`, the worker's L rows at 0) at B, then
// uploaded on its own (Decap.h "Two fixes from the headset"). `cam` the worker's camera. In a frame
// whose palette was made bigger the draws were told to take [B, B + L + G), so those rows are always
// written: the head moved by the flight, or (when it cannot be moved this frame) the game's own rows,
// the head where his body has it, never rows nobody wrote.
void Fill(uintptr_t binding, uintptr_t rows, int32_t workerJoints, const float cam[3]) {
    const int i = SlotOf(binding);
    if (i < 0) return;
    Slot& s = g_slots[i];
    const int32_t base = s.base.load(std::memory_order_acquire);
    uintptr_t owner = 0, palette = 0, ownRows = 0, holder = 0, buffer = 0;
    uint32_t frame = 0;
    // Only into rows made bigger for it this frame: a head taken after his palette was made waits
    // for the next frame's.
    if (!ReadValue(binding + kFrame, &frame) || frame != s.sizedFrame.load(std::memory_order_acquire)) return;
    if (base < s.joints || workerJoints <= 0 || !ReadValue(binding + kPalettes, &palette) ||
        !ReadValue(palette, &ownRows) || ownRows != rows || !ReadValue(palette + 8, &holder) ||
        !ReadValue(holder, &buffer) || buffer < 0x10000) {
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
    }
    // Not moved: the game's own rows this frame (the draws already take B).
    if (!ok && !Read(rows, g_moved[i], bytes)) {
        g_faulted.store(true, std::memory_order_relaxed);
        s.refused.fetch_add(1, std::memory_order_relaxed);
        return;
    }
    if (!Write(rows + static_cast<uintptr_t>(base) * kRowBytes, g_moved[i], bytes)) {
        g_faulted.store(true, std::memory_order_relaxed);
        s.refused.fetch_add(1, std::memory_order_relaxed);
        return;
    }
    // The gear's rows: G copies of the skull's row (moved or not), after the head's copy (written
    // whatever the check said: rows no draw takes are harmless).
    int32_t gearRows = 0;
    if (s.gearRows > 0 && s.skull >= 0 && s.skull < n) {
        const float* skullRow = g_moved[i] + static_cast<size_t>(s.skull) * kRowFloats;
        for (int32_t k = 0; k < s.gearRows; ++k) {
            std::memcpy(g_gear[i] + static_cast<size_t>(k) * kRowFloats, skullRow, kRowBytes);
        }
        if (!Write(rows + static_cast<uintptr_t>(base + s.joints) * kRowBytes, g_gear[i],
                   static_cast<size_t>(s.gearRows) * kRowBytes)) {
            g_faulted.store(true, std::memory_order_relaxed);
            s.refused.fetch_add(1, std::memory_order_relaxed);
            return;
        }
        gearRows = s.gearRows;
    }
    // Up to the GPU on its own: [B, B + L + G) at offset B, inside the buffer the size made.
    Upload up;
    int32_t count = 0, stride = 0;
    if (!CopyUpload(base, n, n == s.joints ? gearRows : 0, &up) ||
        !ReadValue(buffer + kBufferCount, &count) || !ReadValue(buffer + kBufferStride, &stride) || count <= 0 ||
        stride <= 0 || static_cast<uint64_t>(up.offset) + up.bytes > static_cast<uint64_t>(count) * stride) {
        s.refused.fetch_add(1, std::memory_order_relaxed);
        return;
    }
    if (!CallUpload(rows + up.offset, up.bytes, buffer, up.offset)) {
        g_faulted.store(true, std::memory_order_relaxed);
        s.refused.fetch_add(1, std::memory_order_relaxed);
        return;
    }
    s.written.store(rows, std::memory_order_release);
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
    if (g_active.load(std::memory_order_relaxed) == 0) return;
    const float cam[3] = {ctx.xmm6.f32[0], ctx.xmm6.f32[1], ctx.xmm6.f32[2]};
    Fill(ctx.rbx, ctx.r10, static_cast<int32_t>(ctx.rdx) - 1, cam);
}

// 2b. The second worker: r9 the rows it uploads, r11 the rows, rbx the binding, xmm14 the camera.
void OnFillB(SafetyHookContext& ctx) {
    if (g_active.load(std::memory_order_relaxed) == 0) return;
    const float cam[3] = {ctx.xmm14.f32[0], ctx.xmm14.f32[1], ctx.xmm14.f32[2]};
    Fill(ctx.rbx, ctx.r11, static_cast<int32_t>(ctx.r9), cam);
}

// The part `part` of `binding` (a draw's or the skinning job's), its start `start`: the start it
// takes (start + B for his head, B + L for his rigid gear), or `start` unchanged. `gearOut` set
// when it is a part of his gear.
bool Redirect(Slot& s, uintptr_t binding, uintptr_t part, uint32_t start, uint32_t* out, bool* gearOut) {
    uintptr_t parts = 0;
    if (!ReadValue(binding + kParts, &parts) || part < parts || (part - parts) % kPartSize != 0) return false;
    const uintptr_t index = (part - parts) / kPartSize;
    if (index >= static_cast<uintptr_t>(kMostParts) || !s.parts.Has(static_cast<int>(index))) return false;
    const bool gear = s.gear.Has(static_cast<int>(index));
    *gearOut = gear;
    uint32_t frame = 0;
    const int32_t base = s.base.load(std::memory_order_acquire);
    if (!ReadValue(binding + kFrame, &frame) ||
        !DrawTakesCopy(frame, s.sizedFrame.load(std::memory_order_acquire), base, s.joints)) {
        return false;
    }
    if (gear) {
        // His gear: the skull's moved rows at [B + L, B + L + G), once the check passed.
        if (s.gearState.load(std::memory_order_acquire) != kGearRigid) return false;
        *out = static_cast<uint32_t>(base + s.joints);
        return true;
    }
    if (start >= static_cast<uint32_t>(s.joints)) return false;
    *out = start + static_cast<uint32_t>(base);
    return true;
}

// 3. The binder: rax the part's start, rdi the binding, r15 the part, bl bit 0 the binding's own
// palette (else a stand-in: left alone). It runs as the draw lists record his draws (the shadows
// and the passes not skinned by the job), before the bone job has filled this frame's rows: a draw
// takes the copy whenever this frame's palette was made bigger (Decap.h DrawTakesCopy), and the
// fill writes those rows before the GPU reads them.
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
    const int i = SlotOf(ctx.rdi);
    if (i < 0) {
        NoteOtherBinding(ctx.rdi, ctx.r15);
        return;
    }
    Slot& s = g_slots[i];
    uintptr_t parts = 0, palette = 0, rows = 0;
    if (!ReadValue(ctx.rdi + kParts, &parts) || ctx.r15 < parts || (ctx.r15 - parts) % kPartSize != 0) return;
    const uintptr_t index = (ctx.r15 - parts) / kPartSize;
    if (index >= static_cast<uintptr_t>(kMostParts) || !s.parts.Has(static_cast<int>(index))) return;
    // A draw of his head with no palette of his (not moving, or pre-skinned: the binder's own test)
    // would draw it where his body has it: counted, and the camera hides the head then (his gear's
    // groups only, for a part of his gear).
    if (!(ctx.rbx & 1)) {
        (s.gear.Has(static_cast<int>(index)) ? s.gearStandIns : s.standIns).fetch_add(1, std::memory_order_relaxed);
        return;
    }
    uintptr_t ret = 0;
    ReadValue(ctx.rbp + kBinderReturn, &ret);
    (ret == g_base + kBinderRetA ? s.viaA : ret == g_base + kBinderRetB ? s.viaB : s.viaOther)
        .fetch_add(1, std::memory_order_relaxed);
    uint32_t start = 0;
    bool gear = false;
    const int pass = headwear::SitePass(ctx.rdi, ctx.r15);
    if (!Redirect(s, ctx.rdi, ctx.r15, static_cast<uint32_t>(ctx.rax), &start, &gear)) {
        if (pass == 1) s.mainKept.fetch_add(1, std::memory_order_relaxed);
        return;
    }
    ctx.rax = start;
    (gear ? s.gearDraws : s.draws).fetch_add(1, std::memory_order_relaxed);
    (pass == 1 ? s.mainMoved : pass == 2 ? s.shadowMoved : pass == 3 ? s.otherMoved : s.unknownMoved)
        .fetch_add(1, std::memory_order_relaxed);
    // Recorded before this frame's copy (the old test refused these).
    if (ReadValue(ctx.rdi + kPalettes, &palette) && ReadValue(palette, &rows) &&
        rows != s.written.load(std::memory_order_acquire)) {
        s.early.fetch_add(1, std::memory_order_relaxed);
    }
}

// 4. The skinning job (+0x778B70, the main view's skinned meshes): rax the part's start (its
// +0x9D8770), r14 the binding, r15 the job's item ([item+0x18] the part). The same rule as the
// binder's: without it the main view drew his head on his body (bouts 355 and 357).
constexpr uintptr_t kJobPart = 0x18;
void OnPreSkin(SafetyHookContext& ctx) {
    if (g_active.load(std::memory_order_relaxed) == 0) return;
    const int i = SlotOf(ctx.r14);
    if (i < 0) return;
    Slot& s = g_slots[i];
    s.jobSeen.fetch_add(1, std::memory_order_relaxed);
    uintptr_t part = 0;
    if (!ReadValue(ctx.r15 + kJobPart, &part)) return;
    uint32_t start = 0;
    bool gear = false;
    if (!Redirect(s, ctx.r14, part, static_cast<uint32_t>(ctx.rax), &start, &gear)) return;
    ctx.rax = start;
    s.jobDraws.fetch_add(1, std::memory_order_relaxed);
    s.mainMoved.fetch_add(1, std::memory_order_relaxed);  // the job skins for the main view
    if (gear) s.gearDraws.fetch_add(1, std::memory_order_relaxed);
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
    // The game's upload, for the head's own rows (Decap.h "Two fixes from the headset").
    const uint32_t upload = all ? UploadTarget(fetch, g_sites[1], g_sites[2]) : 0;
    all = all && upload != 0;
    g_upload = upload ? reinterpret_cast<UploadFn>(base + upload) : nullptr;
    if (all) {
        const HookFn fns[kSiteCount] = {
            TSV_PERF_MID(OnSize, "DecapFragmentGame: OnSize"), TSV_PERF_MID(OnFillA, "DecapFragmentGame: OnFillA"),
            TSV_PERF_MID(OnFillB, "DecapFragmentGame: OnFillB"), TSV_PERF_MID(OnDraw, "DecapFragmentGame: OnDraw"),
            TSV_PERF_MID(OnPreSkin, "DecapFragmentGame: OnPreSkin")};
        for (int k = 0; k < kSiteCount && all; ++k) {
            g_hooks[k] = safetyhook::create_mid(reinterpret_cast<void*>(base + g_sites[k]), fns[k]);
            all = static_cast<bool>(g_hooks[k]);
        }
        if (!all) {
            for (auto& h : g_hooks) h = {};
        }
    }
    g_ready.store(all, std::memory_order_release);
    Log("%s: the flying head's own palette %s (%s +0x%X, %s +0x%X, %s +0x%X, %s +0x%X, %s +0x%X; the head's rows "
        "go up by the game's upload +0x%X on their own, the simulated sections untouched)%s",
        kName, all ? "hooked" : "NOT hooked", kSites[0]->name, g_sites[0], kSites[1]->name, g_sites[1],
        kSites[2]->name, g_sites[2], kSites[3]->name, g_sites[3], kSites[4]->name, g_sites[4], upload,
        all ? "" : ": `head_fly fragment` falls back to `clean` (the head hidden, the stump shown)");
}

void Remove() {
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
    bool bindKnown = false;
    {
        uintptr_t def = 0, skin = 0, binds = 0;
        float ib[12];
        bindKnown = skull < joints && ReadValue(person + kDef, &def) && def >= 0x10000 &&
                    ReadValue(def + kDefSkin, &skin) && skin >= 0x10000 && ReadValue(skin + kInverseBinds, &binds) &&
                    binds >= 0x10000 &&
                    Read(binds + static_cast<uintptr_t>(skull) * kInverseBindSize, ib, sizeof(ib)) &&
                    BindPlace(ib, skullBind);
    }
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
        slot.early.store(0, std::memory_order_relaxed);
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
        slot.base.store(-1, std::memory_order_relaxed);
        slot.sizedFrame.store(0xFFFFFFFFu, std::memory_order_relaxed);
        slot.written.store(0, std::memory_order_relaxed);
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
        slot.workSaid = slot.landSaid = slot.restSaid = false;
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

void Step(uint64_t now) {
    headwear::WatchDraws(g_active.load(std::memory_order_relaxed) > 0);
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
        const uint32_t early = s.early.load(std::memory_order_relaxed);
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
                      "THE MAIN VIEW %u part draw(s) from the copy, %u of his head's left on his rows, %u of another "
                      "model of his; shadows %u, other cameras %u, not told %u (the passes %s); the skinning job %u of "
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
            stop("a write into the game's palette faulted (no more flying heads until the game restarts)");
            continue;
        }
        if (standIns > 0) {
            stop("a draw of his head used no palette of his (not moving or pre-skinned): it would show on his "
                 "body too");
            continue;
        }
        if (fills == 0 && Elapsed(now, s.takeTick) > kFirstFillMs) {
            stop(sized ? "his palette was made bigger but no worker wrote the head's copy in 500 ms"
                       : "his palette was not made in 500 ms (not drawn, or the size hook never saw him)");
            continue;
        }
        if (fills > 0 && draws + gearDraws + jobDraws == 0 && firstFill && Elapsed(now, firstFill) > kFirstDrawMs) {
            stop("the head's copy was written but none of his head's parts was drawn from it in 500 ms");
            continue;
        }
        // The main view (bout 359: "Still on body"): none of his head's main-view draws took the copy
        // 300 ms after the first one, so the view still draws his head on his shoulders: hidden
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
        }
        if (firstFill && MainViewMissed(mainMoved, Elapsed(now, firstFill), kMainViewMs)) {
            char why[560];
            std::snprintf(why, sizeof(why),
                          "the main view drew none of his head's parts from the copy in %llu ms (%s): his head would "
                          "stay on his shoulders",
                          static_cast<unsigned long long>(kMainViewMs), passes);
            stop(why);
            continue;
        }
        if (!s.workSaid && mainMoved > 0) {
            s.workSaid = true;
            Log("%s: %llX the flying head is drawn from its own palette IN THE MAIN VIEW (%u sized, %u copies; %s; %u "
                "recorded before their frame's copy, %u refused): the stump stays on his body",
                kName, who, sized, fills, passes, early, refused);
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
        if (!s.landSaid && f.landAt >= 0.0f && age >= f.landAt) {
            s.landSaid = true;
            Log("%s: %llX head lands %.0f cm from the neck after %.0f ms (%u copies; %s; %u of its simulated gear)",
                kName, who, std::hypot(f.landed[0] - s.launchAt[0], f.landed[1] - s.launchAt[1]), f.landAt * 1000.0f,
                fills, passes, gearDraws);
        }
        if (!s.restSaid && age >= f.restAt) {
            s.restSaid = true;
            Log("%s: %llX head rests %.0f cm from the neck after %.0f ms, %d bounce(s) (%u copies; %s; %u of its "
                "simulated gear, %u recorded before their frame's copy, %u refused, %u copies of the game's own rows); it "
                "stays until his body is gone",
                kName, who, f.reach, f.restAt * 1000.0f, f.bounces, fills, passes, gearDraws, early, refused, stayed);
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
