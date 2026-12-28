#include "game/DismemberGame.h"
#include "game/OniMasksGame.h"  // Release: a cut head's Oni mask is not put back

#include <windows.h>

#include <atomic>
#include <cctype>
#include <cmath>
#include <cstddef>
#include <cstring>
#include <fstream>
#include <iterator>
#include <mutex>
#include <string>
#include <vector>

#include <safetyhook.hpp>

#include "platform/SliceProbe.h"
#include "common/Log.h"
#include "game/HeapWatchGame.h"
#include "feature/Feature.h"
#include "game/DecapGame.h"
#include "game/DeathProbe.h"   // dismember: his palette, for the ragdoll's ownership
#include "game/RagdollGame.h"  // dismember: ragdoll::Owns
#include "game/RigMapGame.h"   // HisNamesFor: his names while the heroine's model is worn

namespace tsv::dismember {
namespace {

// His health and life state (RealHit.cpp, GameMove.h): 0 alive, 2 downed, 3 dead.
constexpr uintptr_t kHealth = 0x1974;
constexpr uintptr_t kLifeState = 0x3DFC;
constexpr int32_t kDowned = 2;
constexpr int32_t kDead = 3;
// For his death after the killing hit: the game's script takes a hit an image or more after it
// is made (docs/KAGE-KUBI.md, bout 213), as Kage-Kubi waits.
constexpr uint64_t kWaitMs = 1500;
// A neck cut that rides the game's finisher (`finisher keep`) waits for the finisher's kill,
// which lands 15 to 650 ms after X and may end in a downed state first (bout logs 2026-12-10).
constexpr uint64_t kRideWaitMs = 4000;
constexpr uint64_t kPieceLifeMs = 20000;  // the game despawns a piece 10 to 20 s after the cut

uintptr_t g_base = 0;
Found g_found;
std::atomic<bool> g_installed{false};
SafetyHookMid g_pieceHook;
thread_local bool t_cutting = false;  // inside the mod's own DISMEMBER call
thread_local uintptr_t t_piece = 0;   // the piece it made

std::mutex g_lock;
Config g_config;  // g_lock
bool g_said = false;

bool g_faulted = false;  // the camera update's own from here on
uint64_t g_lastHeadMs = 0;  // when a head last came off (`head_gap`), the camera update's own
uintptr_t g_ignore = 0;     // the game's ground filter's (GroundRay.h), from the body block

// No C++ objects here: it must not need unwinding.
bool Read(uintptr_t address, void* out, size_t size) {
    if (address < 0x10000) {
        return false;
    }
    __try {
        std::memcpy(out, reinterpret_cast<const void*>(address), size);
        return true;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
}

template <typename T>
bool ReadValue(uintptr_t address, T* out) {
    return Read(address, out, sizeof(T));
}

// The image's .text, from its own headers.
bool ImageText(uintptr_t base, uint32_t* begin, uint32_t* size, uint32_t* image) {
    IMAGE_DOS_HEADER dos{};
    if (!ReadValue(base, &dos) || dos.e_magic != IMAGE_DOS_SIGNATURE) {
        return false;
    }
    IMAGE_NT_HEADERS64 nt{};
    const uintptr_t ntAt = base + static_cast<uint32_t>(dos.e_lfanew);
    if (!ReadValue(ntAt, &nt) || nt.Signature != IMAGE_NT_SIGNATURE) {
        return false;
    }
    *image = nt.OptionalHeader.SizeOfImage;
    const uintptr_t sections = ntAt + offsetof(IMAGE_NT_HEADERS64, OptionalHeader) +
                               nt.FileHeader.SizeOfOptionalHeader;
    for (int i = 0; i < nt.FileHeader.NumberOfSections; ++i) {
        IMAGE_SECTION_HEADER s{};
        if (!ReadValue(sections + i * sizeof(IMAGE_SECTION_HEADER), &s)) {
            return false;
        }
        if (std::memcmp(s.Name, ".text\0\0\0", 8) == 0) {
            *begin = s.VirtualAddress;
            *size = s.Misc.VirtualSize;
            return true;
        }
    }
    return false;
}

// The game's own cuts (2026-12-14, Dismember.h "The game's own pieces"): the hook's note, taken by
// the camera update. Any thread (the game's script runs DISMEMBER).
struct GameCutNote {
    uintptr_t piece = 0, person = 0, data = 0;
    uint64_t joint = ~0ULL;  // DISMEMBER's joint argument: -1 flung, else the hash it hangs on
    uint64_t tick = 0;
};
constexpr int kGameNotes = 16;
std::mutex g_gameLock;
GameCutNote g_gameNotes[kGameNotes];  // g_gameLock
int g_gameNoteCount = 0;              // g_gameLock
int g_gameNotesLost = 0;              // g_gameLock

// SETUP_DISMEMBERMENT(person rcx, slot edx, row key r8) +0x6A1010, at its first store (+0xC, the slot
// cleared before his rows are searched): the game's calls for a head are noted, nothing is changed.
constexpr uint64_t kGameHeadRow = 0x0F7FD04893972489ull;
constexpr uint32_t kSetupStoreAt = 0xC;
constexpr uint8_t kSetupStore[11] = {0x49, 0xC7, 0x81, 0x28, 0x40, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00};
safetyhook::MidHook g_setupHook;
std::atomic<uintptr_t> g_headCallPerson{0};
std::atomic<uint64_t> g_headCallAt{0};
std::atomic<int> g_headCallSlot{-1};
void OnSetup(SafetyHookContext& ctx) {
    if (t_cutting || ctx.r8 != kGameHeadRow) return;
    g_headCallSlot.store(static_cast<int>(ctx.rdx & 0xFFFFFFFFu), std::memory_order_relaxed);
    g_headCallPerson.store(static_cast<uintptr_t>(ctx.rcx), std::memory_order_relaxed);
    g_headCallAt.store(GetTickCount64(), std::memory_order_release);
}

void OnPieceMade(SafetyHookContext& ctx) {
    if (t_cutting) {
        t_piece = static_cast<uintptr_t>(ctx.rax);
        return;
    }
    GameCutNote n;
    n.piece = static_cast<uintptr_t>(ctx.rax);
    n.person = static_cast<uintptr_t>(ctx.r15);
    // DISMEMBER's own frame: the saved joint argument and the slot's data (Dismember.h kHook*).
    n.joint = *reinterpret_cast<const uint64_t*>(ctx.rsp + kHookJointAt);
    n.data = *reinterpret_cast<const uintptr_t*>(ctx.rsp + kHookDataAt);
    n.tick = GetTickCount64();
    std::lock_guard guard(g_gameLock);
    if (g_gameNoteCount < kGameNotes) g_gameNotes[g_gameNoteCount++] = n;
    else ++g_gameNotesLost;
}

// --- His rows, groups and joints ---------------------------------------------------------------

using GroupsFn = uintptr_t(__fastcall*)(uintptr_t person);
using SetupFn = void(__fastcall*)(uintptr_t person, int slot, uint64_t key);
using DismemberFn = void(__fastcall*)(uintptr_t person, int slot, uint64_t joint);
using BloodLevelFn = void(__fastcall*)(uintptr_t actor, int mode, float level);
using BloodAtFn = void(__fastcall*)(uintptr_t actor, float a, uint64_t joint, const float* pos,
                                    float b, const float* dir, float c, float d, float e,
                                    bool f, float g);
using VelocityFn = void(__fastcall*)(uintptr_t piece, const float* velocity);

// The group table {ptr, count} (+0x58A1A0, which reads person+0x580 first), or false.
bool GroupTable(uintptr_t person, uintptr_t* records, int32_t* count, uintptr_t* def) {
    uintptr_t table = 0;
    if (g_found.groups) {
        __try {
            table = reinterpret_cast<GroupsFn>(g_base + g_found.groups)(person);
        } __except (EXCEPTION_EXECUTE_HANDLER) {
            table = 0;
        }
    } else {
        uintptr_t other = 1, d = 0;
        if (ReadValue(person + 0x580, &other) && other == 0 && ReadValue(person + kDefAt, &d) &&
            d >= 0x10000) {
            table = d + 0x90;
        }
    }
    if (table < 0x10000 || !ReadValue(table, records) || !ReadValue(table + 8, count) ||
        *count < 0 || *count > 4096 || (*count > 0 && *records < 0x10000)) {
        return false;
    }
    *def = table - 0x90;
    return true;
}

struct Group {
    uint16_t index = 0;
    uint64_t hash = 0;
    uint16_t mesh[2] = {}, physics[2] = {};
    int32_t children = 0;
};

bool ReadGroup(uintptr_t records, int32_t count, uint16_t index, Group* g) {
    g->index = index;
    if (index >= count) return false;
    const uintptr_t rec = records + static_cast<uintptr_t>(index) * kGroupSize;
    if (!Read(rec, g->mesh, 4) || !Read(rec + 4, g->physics, 4)) return false;
    ReadValue(rec + 0x38, &g->children);
    // The sorted index after the records: {u64 hash, record*}.
    const uintptr_t sorted = records + static_cast<uintptr_t>(count) * kGroupSize;
    for (int32_t i = 0; i < count; ++i) {
        uintptr_t r = 0;
        if (ReadValue(sorted + i * 16 + 8, &r) && r == rec) {
            ReadValue(sorted + i * 16, &g->hash);
            break;
        }
    }
    return true;
}

struct RowRead {
    uint64_t key = 0;
    uintptr_t data = 0;
    int32_t defs = 0;       // [data+0x28]: DISMEMBER needs at least 1
    uintptr_t fragment = 0; // its first fragment def, when its class is 0x2EA
    int32_t hideCount = 0, stumpCount = 0;
    uint16_t hide[kMostGroups] = {};
    uint16_t stump[16] = {};
    int32_t pieceKind = 0;
    RowInfo info;
};

struct Rows {
    uintptr_t def = 0;        // [person+0x28]
    uintptr_t groupDef = 0;   // the group table's (+0x580 first)
    uintptr_t records = 0;
    int32_t groupCount = 0;
    bool groups = false;
    int count = 0;
    RowRead row[kMostRows];
};

bool ReadRows(uintptr_t person, Rows* out) {
    uintptr_t rows = 0;
    int32_t count = 0;
    if (!ReadValue(person + kDefAt, &out->def) || out->def < 0x10000 ||
        !ReadValue(out->def + kRowsAt, &rows) || !ReadValue(out->def + kRowCountAt, &count) ||
        count < 0 || count > 4096 || (count > 0 && rows < 0x10000)) {
        return false;
    }
    out->count = count < kMostRows ? count : kMostRows;
    out->groups = GroupTable(person, &out->records, &out->groupCount, &out->groupDef);
    for (int i = 0; i < out->count; ++i) {
        RowRead& r = out->row[i];
        ReadValue(rows + i * 16, &r.key);
        r.info.key = r.key;
        if (!ReadValue(rows + i * 16 + 8, &r.data) || r.data < 0x10000) continue;
        ReadValue(r.data + kRowDefCountAt, &r.defs);
        uintptr_t list = 0, first = 0, fragment = 0;
        int32_t cls = 0;
        if (!ReadValue(r.data + kRowDefsAt, &list) || !ReadValue(list, &first) ||
            !ReadValue(first, &fragment) || !ReadValue(fragment + 0x10, &cls) ||
            cls != kFragmentClass) {
            continue;
        }
        r.fragment = fragment;
        uintptr_t hide = 0, stump = 0;
        ReadValue(fragment + kHideAt, &hide);
        ReadValue(fragment + kHideAt + 8, &r.hideCount);
        ReadValue(fragment + kStumpAt, &stump);
        ReadValue(fragment + kStumpAt + 8, &r.stumpCount);
        ReadValue(fragment + kPieceKindAt, &r.pieceKind);
        r.hideCount = r.hideCount < 0 ? 0 : r.hideCount > kMostGroups ? kMostGroups : r.hideCount;
        r.stumpCount = r.stumpCount < 0 ? 0 : r.stumpCount > 16 ? 16 : r.stumpCount;
        if (r.hideCount && !Read(hide, r.hide, r.hideCount * 2)) r.hideCount = 0;
        if (r.stumpCount && !Read(stump, r.stump, r.stumpCount * 2)) r.stumpCount = 0;
        if (!out->groups) continue;
        for (int k = 0; k < r.hideCount; ++k) {
            Group g;
            if (!ReadGroup(out->records, out->groupCount, r.hide[k], &g)) continue;
            if (HeadKindOf(g.hash) == HeadKind::Head) ++r.info.heads;
            if (g.physics[0] < g.physics[1] && r.info.ranges < kMostRanges) {
                r.info.lo[r.info.ranges] = g.physics[0];
                r.info.hi[r.info.ranges] = g.physics[1];
                ++r.info.ranges;
            }
        }
    }
    return true;
}

// Every group's hash in group-index order, from the sorted index after the records ({u64 hash,
// record*}, each record one of the 0x40-byte ones): false if any entry is off.
bool GroupHashes(const Rows& rows, std::vector<uint64_t>* out) {
    out->assign(rows.groups && rows.groupCount > 0 ? static_cast<size_t>(rows.groupCount) : 0, 0);
    if (out->empty()) return false;
    const uintptr_t sorted = rows.records + static_cast<uintptr_t>(rows.groupCount) * kGroupSize;
    std::vector<uint64_t> index(static_cast<size_t>(rows.groupCount) * 2);
    if (!Read(sorted, index.data(), index.size() * 8)) return false;
    for (int32_t i = 0; i < rows.groupCount; ++i) {
        const uint64_t rec = index[i * 2 + 1];
        if (rec < rows.records || (rec - rows.records) % kGroupSize != 0) return false;
        const uint64_t at = (rec - rows.records) / kGroupSize;
        if (at >= static_cast<uint64_t>(rows.groupCount)) return false;
        (*out)[static_cast<size_t>(at)] = index[i * 2];
    }
    return true;
}

// The game hid that group of his already (DISMEMBER's own test, +0x589160: the bit of its index
// in the u64 words at [person+0x4F0]). `known` false when unread.
bool Removed(uintptr_t person, int index, bool* known) {
    uintptr_t words = 0;
    uint64_t word = 0;
    *known = index >= 0 && ReadValue(person + kRemovedAt, &words) && words >= 0x10000 &&
             ReadValue(words + static_cast<uintptr_t>(index >> 6) * 8, &word);
    return *known && ((word >> (index & 63)) & 1) != 0;
}

// His own head: PlanHead over his groups, and how many head groups he shows.
struct OwnHead {
    bool read = false;  // the hashes read
    HeadPlan plan;
    int visible = 0;     // head groups (HeadKind::Head) not hidden
    int unknown = 0;     // removed bits not read
};
OwnHead PlanOwnHead(uintptr_t person, const Rows& rows) {
    OwnHead o;
    std::vector<uint64_t> hashes;
    o.read = GroupHashes(rows, &hashes);
    if (!o.read) return o;
    o.plan = PlanHead(hashes.data(), static_cast<int>(hashes.size()));
    for (int k = 0; k < o.plan.hideCount; ++k) {
        bool known = false;
        const bool gone = Removed(person, o.plan.hide[k], &known);
        if (!known) ++o.unknown;
        else if (!gone && HeadKindOf(hashes[o.plan.hide[k]]) == HeadKind::Head) ++o.visible;
    }
    return o;
}

// The struck physics entry's index in person+0x300's array, or -1.
int ColliderIndex(uintptr_t person, uintptr_t collider, int32_t* entries) {
    uintptr_t array = 0;
    *entries = 0;
    if (!collider || !ReadValue(person + kPhysicsAt + 0x18, &array) ||
        !ReadValue(person + kPhysicsAt + 0x20, entries) || *entries <= 0 || array < 0x10000 ||
        collider < array) {
        return -1;
    }
    const uintptr_t off = collider - array;
    if (off % kPhysicsEntry != 0 || off / kPhysicsEntry >= static_cast<uintptr_t>(*entries)) {
        return -1;
    }
    return static_cast<int>(off / kPhysicsEntry);
}

// His rig: the joint count and hashes ([def+0x190] -> [+0x18]: count +0x18, hashes +0x20).
bool Rig(uintptr_t def, int32_t* count, uintptr_t* hashes) {
    uintptr_t skeleton = 0, rig = 0;
    return def >= 0x10000 && ReadValue(def + kSkeletonAt, &skeleton) && skeleton >= 0x10000 &&
           ReadValue(skeleton + 0x18, &rig) && rig >= 0x10000 &&
           ReadValue(rig + 0x18, count) && *count > 0 && *count <= kMostJoints &&
           ReadValue(rig + 0x20, hashes) && *hashes >= 0x10000;
}

uint64_t JointHash(uintptr_t hashes, int32_t count, int joint) {
    uint64_t h = 0;
    return joint >= 0 && joint < count && ReadValue(hashes + joint * 8, &h) ? h : 0;
}

bool JointPlace(uintptr_t person, int32_t count, int joint, float out[3]) {
    uintptr_t palette = 0;
    return joint >= 0 && joint < count && ReadValue(person + kJointsAt, &palette) &&
           Read(palette + static_cast<uintptr_t>(joint + 1) * 0x40 + 0x30, out, 12) &&
           std::isfinite(out[0] + out[1] + out[2]);
}

// Jin's joint hashes at kRigCheck, once per Jin.
uintptr_t g_rigJin = 0;
int32_t g_rigJinCount = 0;
uint64_t g_rigJinHash[kRigChecks] = {};

// He has Jin's 655-joint rig at the bones' joints (the same hashes): kBones apply to him.
bool SharesJinsRig(uintptr_t jin, uintptr_t def) {
    if (jin && jin != g_rigJin) {
        uintptr_t jinDef = 0, hashes = 0;
        int32_t count = 0;
        g_rigJinCount = 0;
        const bool read = ReadValue(jin + kDefAt, &jinDef) && Rig(jinDef, &count, &hashes);
        if (read) rigmap::HisNamesFor(&count, &hashes);  // the heroine's rig worn: the hero's own names
        if (read && count == kJinJoints) {
            g_rigJin = jin;
            g_rigJinCount = count;
            for (int i = 0; i < kRigChecks; ++i) g_rigJinHash[i] = JointHash(hashes, count, kRigCheck[i]);
        }
    }
    int32_t count = 0;
    uintptr_t hashes = 0;
    if (!g_rigJinCount || !Rig(def, &count, &hashes) || count != g_rigJinCount) return false;
    for (int i = 0; i < kRigChecks; ++i) {
        if (!g_rigJinHash[i] || JointHash(hashes, count, kRigCheck[i]) != g_rigJinHash[i]) return false;
    }
    return true;
}

// The nearest of his joints to `at`, or -1.
int NearestJoint(uintptr_t person, int32_t count, const float at[3], float* distance) {
    uintptr_t palette = 0;
    *distance = NAN;
    if (!ReadValue(person + kJointsAt, &palette) || palette < 0x10000) return -1;
    int best = -1;
    float bestD = 1e30f;
    for (int j = 0; j < count; ++j) {
        float p[3];
        if (!Read(palette + static_cast<uintptr_t>(j + 1) * 0x40 + 0x30, p, 12)) break;
        const float d[3] = {p[0] - at[0], p[1] - at[1], p[2] - at[2]};
        const float dd = Dot(d, d);
        if (std::isfinite(dd) && dd < bestD) {
            bestD = dd;
            best = j;
        }
    }
    if (best >= 0) *distance = std::sqrt(bestD);
    return best;
}

// His "c_head" joint and the neck's base (kNeckJoints, the first a rig has), by name, once per
// rig (a few kept). -1 where the rig has none.
struct NeckJoints {
    uintptr_t hashes = 0;
    int head = -1, neck = -1;
};
NeckJoints FindNeck(uintptr_t hashes, int32_t count) {
    static NeckJoints known[16];
    static int next = 0;
    for (const NeckJoints& k : known) {
        if (k.hashes && k.hashes == hashes) return k;
    }
    NeckJoints n;
    n.hashes = hashes;
    int neckRank = kNeckJointCount;
    for (int j = 0; j < count; ++j) {
        const uint64_t h = JointHash(hashes, count, j);
        if (!h) continue;
        if (h == kHeadJoint && n.head < 0) n.head = j;
        for (int r = 0; r < neckRank; ++r) {
            if (h == kNeckJoints[r]) {
                n.neck = j;
                neckRank = r;
                break;
            }
        }
    }
    known[next] = n;
    next = (next + 1) % 16;
    return n;
}

// mushin-dismember: his arm joints by name (kArmJoints: shoulder, elbow, wrist per side), once per
// rig (a few kept). -1 where the rig has none.
struct ArmJoints {
    uintptr_t hashes = 0;
    int joint[2][3] = {{-1, -1, -1}, {-1, -1, -1}};
};
ArmJoints FindArms(uintptr_t hashes, int32_t count) {
    static ArmJoints known[16];
    static int next = 0;
    for (const ArmJoints& k : known) {
        if (k.hashes && k.hashes == hashes) return k;
    }
    ArmJoints a;
    a.hashes = hashes;
    for (int j = 0; j < count; ++j) {
        const uint64_t h = JointHash(hashes, count, j);
        if (!h) continue;
        for (int s = 0; s < 2; ++s) {
            for (int k = 0; k < 3; ++k) {
                if (h == kArmJoints[s][k] && a.joint[s][k] < 0) a.joint[s][k] = j;
            }
        }
    }
    known[next] = a;
    next = (next + 1) % 16;
    return a;
}

// --- The probe ---------------------------------------------------------------------------------

uintptr_t g_probed[64] = {};  // definitions logged already
int g_probedNext = 0;

void ProbeClass(uintptr_t person, uintptr_t jin, const Rows& rows) {
    for (uintptr_t d : g_probed) {
        if (d == rows.def) return;
    }
    g_probed[g_probedNext] = rows.def;
    g_probedNext = (g_probedNext + 1) % 64;
    uintptr_t vt = 0, model = 0, stages = 0;
    uint8_t bloody = 0;
    ReadValue(person, &vt);
    ReadValue(rows.def + kModelAt, &model);
    ReadValue(rows.def + kBloodyAt, &bloody);
    ReadValue(rows.def + kStagesAt, &stages);
    int32_t joints = 0, physics = 0;
    uintptr_t hashes = 0, array = 0;
    const bool rig = Rig(rows.groups ? rows.groupDef : rows.def, &joints, &hashes);
    ReadValue(person + kPhysicsAt + 0x18, &array);
    ReadValue(person + kPhysicsAt + 0x20, &physics);
    uintptr_t slots[kSlots] = {};
    Read(person + kSlotsAt, slots, sizeof(slots));
    Log("%s: probe %llX (vtable +0x%llX): definition %llX (model %llX, IS_BLOODY %u, stage table "
        "%llX), %d fragment row(s), %d group(s)%s, %d joint(s)%s, %d physics entries, slots "
        "%llX %llX %llX",
        kName, static_cast<unsigned long long>(person),
        static_cast<unsigned long long>(vt > g_base ? vt - g_base : 0),
        static_cast<unsigned long long>(rows.def), static_cast<unsigned long long>(model),
        static_cast<unsigned>(bloody), static_cast<unsigned long long>(stages), rows.count, rows.groupCount,
        rows.groups ? "" : " (the group table NOT read)", rig ? joints : 0,
        !rig                              ? " (the rig NOT read)"
        : SharesJinsRig(jin, rows.groups ? rows.groupDef : rows.def)
            ? " (Jin's rig: the same hashes at the neck, arms and legs)"
            : " (NOT Jin's rig)",
        physics, static_cast<unsigned long long>(slots[0]),
        static_cast<unsigned long long>(slots[1]), static_cast<unsigned long long>(slots[2]));
    for (int i = 0; i < rows.count; ++i) {
        const RowRead& r = rows.row[i];
        int32_t cls = 0;
        if (r.fragment) ReadValue(r.fragment + 0x10, &cls);
        char hide[700] = "", stump[160] = "";
        size_t used = 0;
        for (int k = 0; k < r.hideCount && used < sizeof(hide) - 96; ++k) {
            Group g;
            const bool read = rows.groups && ReadGroup(rows.records, rows.groupCount, r.hide[k], &g);
            const int n = read ? std::snprintf(hide + used, sizeof(hide) - used,
                                               "%s%u=%016llX(mesh %u-%u, physics %u-%u%s%d)",
                                               k ? " " : "", r.hide[k],
                                               static_cast<unsigned long long>(g.hash), g.mesh[0],
                                               g.mesh[1], g.physics[0], g.physics[1],
                                               g.children > 0 ? ", CHILDREN " : ", children ",
                                               g.children)
                               : std::snprintf(hide + used, sizeof(hide) - used, "%s%u(?)",
                                               k ? " " : "", r.hide[k]);
            used += n > 0 ? static_cast<size_t>(n) : 0;
        }
        used = 0;
        for (int k = 0; k < r.stumpCount && used < sizeof(stump) - 12; ++k) {
            const int n = std::snprintf(stump + used, sizeof(stump) - used, "%s%u", k ? " " : "",
                                        r.stump[k]);
            used += n > 0 ? static_cast<size_t>(n) : 0;
        }
        RowEntry e;
        Config c = Current();
        const bool named = TablePart(c, r.key, &e);
        Log("%s: probe ... row %d %016llX: data %llX, %d fragment def(s), class 0x%X%s, piece "
            "kind %d%s%s; hides %d group(s): %s; stumps %d: %s",
            kName, i, static_cast<unsigned long long>(r.key),
            static_cast<unsigned long long>(r.data), r.defs, cls,
            cls == kFragmentClass ? "" : " (NOT 0x2EA)", r.pieceKind,
            named ? "; the table says " : "", named ? PartName(e.part) : "", r.hideCount, hide,
            r.stumpCount, stump);
    }
}

// `groups` (2026-12-10): every group of each enemy kind once, on its first hit, with what the
// mod's own head would hide and show, and each row's piece fields. Read only.
uintptr_t g_grouped[64] = {};
int g_groupedNext = 0;

void ProbeGroups(uintptr_t person, const char* archetype, const Rows& rows) {
    for (uintptr_t d : g_grouped) {
        if (d == rows.def) return;
    }
    g_grouped[g_groupedNext] = rows.def;
    g_groupedNext = (g_groupedNext + 1) % 64;
    std::vector<uint64_t> hashes;
    const bool read = GroupHashes(rows, &hashes);
    const OwnHead own = PlanOwnHead(person, rows);
    int32_t joints = 0;
    uintptr_t jointHashes = 0;
    const bool rig = Rig(rows.groups ? rows.groupDef : rows.def, &joints, &jointHashes);
    const NeckJoints neck = rig ? FindNeck(jointHashes, joints) : NeckJoints{};
    char hide[400] = "", stump[64] = "";
    size_t used = 0;
    for (int k = 0; k < own.plan.hideCount && used + 8 < sizeof(hide); ++k) {
        const int n = std::snprintf(hide + used, sizeof(hide) - used, "%s%u", k ? "," : "",
                                    own.plan.hide[k]);
        used += n > 0 ? static_cast<size_t>(n) : 0;
    }
    used = 0;
    for (int k = 0; k < own.plan.stumpCount && used + 8 < sizeof(stump); ++k) {
        const int n = std::snprintf(stump + used, sizeof(stump) - used, "%s%u", k ? "," : "",
                                    own.plan.stump[k]);
        used += n > 0 ? static_cast<size_t>(n) : 0;
    }
    Log("%s: groups %llX (%s), definition %llX: %d group(s)%s, %d joint(s), c_head joint %d, neck "
        "joint %d; his own head would hide %d group(s) [%s] (heads %d, hair %d, gear %d, %d past "
        "64), %d shown now (%d removed bits unread), and show the stump [%s] (%d stump group(s))",
        kName, static_cast<unsigned long long>(person), archetype ? archetype : "unknown",
        static_cast<unsigned long long>(rows.def), rows.groupCount,
        read ? "" : " (the sorted index NOT read)", rig ? joints : 0, neck.head, neck.neck,
        own.plan.hideCount, hide, own.plan.heads, own.plan.hairs, own.plan.gears, own.plan.over,
        own.visible, own.unknown, stump, own.plan.stumps);
    for (int i = 0; i < rows.count; ++i) {
        const RowRead& r = rows.row[i];
        int32_t joint = -1, resources = 0, components = 0;
        uintptr_t show = 0, model = 0;
        uint16_t shown[16] = {};
        if (r.fragment) {
            ReadValue(r.fragment + kPieceKindAt, &joint);
            ReadValue(r.fragment + kShowAt, &show);
            if (show && r.hideCount > 0) Read(show, shown, (r.hideCount < 16 ? r.hideCount : 16) * 2);
        }
        ReadValue(r.data + 8, &model);
        ReadValue(r.data + 0x18, &resources);
        ReadValue(r.data + 0x28, &components);
        char list[128] = "";
        used = 0;
        for (int k = 0; k < r.hideCount && k < 16 && used + 8 < sizeof(list); ++k) {
            const int n = std::snprintf(list + used, sizeof(list) - used, "%s%u>%u", k ? "," : "",
                                        r.hide[k], shown[k]);
            used += n > 0 ? static_cast<size_t>(n) : 0;
        }
        Log("%s: groups ... row %d %016llX: %d head group(s); hides>shows on the piece [%s]; its "
            "joint (+0x50) %d = %016llX%s; data %llX: model %llX, %d resource(s), %d component(s)",
            kName, i, static_cast<unsigned long long>(r.key), r.info.heads, list, joint,
            static_cast<unsigned long long>(rig ? JointHash(jointHashes, joints, joint) : 0),
            rig && joint == neck.head && joint >= 0 ? " (c_head)" : "",
            static_cast<unsigned long long>(r.data), static_cast<unsigned long long>(model),
            resources, components);
    }
    if (!read) return;
    constexpr int kPerLine = 12;
    for (int from = 0; from < rows.groupCount; from += kPerLine) {
        char line[1600] = "";
        used = 0;
        for (int i = from; i < from + kPerLine && i < rows.groupCount; ++i) {
            Group g;
            ReadGroup(rows.records, rows.groupCount, static_cast<uint16_t>(i), &g);
            bool known = false;
            const bool gone = Removed(person, i, &known);
            const HeadKind kind = HeadKindOf(hashes[static_cast<size_t>(i)]);
            const int n = std::snprintf(
                line + used, sizeof(line) - used, "%s%d=%016llX(mesh %u-%u, physics %u-%u%s%s%s%s)",
                i > from ? " " : "", i, static_cast<unsigned long long>(hashes[static_cast<size_t>(i)]),
                g.mesh[0], g.mesh[1], g.physics[0], g.physics[1],
                g.children > 0 ? ", CHILDREN" : "", kind != HeadKind::None ? ", " : "",
                HeadKindName(kind), !known ? ", ?" : gone ? ", hidden" : "");
            used += n > 0 ? static_cast<size_t>(n) : 0;
        }
        Log("%s: groups ... %d-%d: %s", kName, from,
            from + kPerLine - 1 < rows.groupCount - 1 ? from + kPerLine - 1 : rows.groupCount - 1,
            line);
    }
}

// --- The cut -------------------------------------------------------------------------------------

struct Pending {
    Blow blow;
    uint64_t tick = 0;
    Part part = Part::None;
    Side side = Side::Any;
    const char* bone = nullptr;  // kBones' name, or null
    int joint = -1;              // the cut joint, for the blood
    int collider = -1;
    float across = 0.0f;
    bool acrossKnown = false;
    bool live = false;
    const char* by = "by height";  // how the part was told: the bone, his joints, or height
    int neckJoint = -1;            // the neck's base, when his joints told the neck
    float neckDistance = NAN;      // cm from the neck's line
    uint64_t waitMs = kWaitMs;
    bool ride = false;             // rides the game's finisher (`finisher keep`)
    // mushin-dismember: a kill in Mushin's focus with `mushin always` (AimMushin chose the part).
    bool mushin = false;
    Part struck = Part::None;      // the part as the blade met him, before Mushin's aim
    const char* aim = nullptr;     // AimMushin's why
    float armDistance = NAN;
    int headJoint = -1;            // his c_head, for the head's blood should an arm fall back
};
Pending g_pending[8];

// mushin-dismember: the last cut's outcome (NotCut and the cuts set it), for Mushin's one line.
struct Outcome {
    bool cut = false;
    Why why = Why::Cut;
    Part part = Part::None;
    Side side = Side::Any;
    const char* what = "";
};
Outcome g_outcome;

// What the blow struck (NoteHit, Qualifies): the collider's entry, his rig, the part (the bone
// the blade met on Jin's rig, else by height, DamagePower.h's lines) and the angle across it.
struct Struck {
    int32_t entries = 0;
    int32_t joints = 0;
    uintptr_t hashes = 0;
    bool rig = false;
    int bone = -1;
};

void Prepare(const Blow& blow, const Rows& rows, bool read, Pending* out, Struck* st) {
    Pending& p = *out;
    p = Pending();
    p.blow = blow;
    p.collider = ColliderIndex(blow.target, blow.collider, &st->entries);
    const uintptr_t rigDef = rows.groups ? rows.groupDef : rows.def;
    st->rig = read && Rig(rigDef, &st->joints, &st->hashes);
    const bool jins = st->rig && SharesJinsRig(blow.jin, rigDef);
    const int32_t joints = st->joints;
    float boneD = NAN, along = 0.0f;
    p.by = "by height";
    const int bone = jins ? PickBone(
                                blow.at,
                                [&](int j, float out[3]) {
                                    return JointPlace(blow.target, joints, j, out);
                                },
                                &boneD, &along)
                          : -1;
    float axis[3] = {0.0f, 0.0f, 1.0f};  // upright, without a bone
    if (bone >= 0) {
        p.part = kBones[bone].part;
        p.side = kBones[bone].side;
        p.bone = kBones[bone].name;
        float a[3], z[3];
        if (JointPlace(blow.target, joints, kBones[bone].from, a) &&
            JointPlace(blow.target, joints, kBones[bone].to, z)) {
            for (int k = 0; k < 3; ++k) axis[k] = z[k] - a[k];
        }
        p.joint = along < 0.5f ? kBones[bone].from : kBones[bone].to;
        p.by = "the bone";
    } else {
        p.part = PartAtHeight(blow.height);
        // Any rig: the neck by his own "c_head" and "c_neck*" joints (2026-12-10: enemies are
        // not Jin's rig, and the struck collider says nothing of the neck). Near that line it
        // is the neck whatever the height; a height of the head away from it is the body.
        const NeckJoints n = st->rig ? FindNeck(st->hashes, joints) : NeckJoints{};
        float head[3], neck[3];
        const bool neckTold = n.head >= 0 && JointPlace(blow.target, joints, n.head, head);
        if (neckTold) {
            const bool base = n.neck >= 0 && JointPlace(blow.target, joints, n.neck, neck);
            float d = NAN, neckAxis[3];
            if (AtNeck(blow.at, base ? neck : nullptr, head, &d, neckAxis)) {
                p.part = Part::Head;
                p.joint = n.head;
                p.neckJoint = base ? n.neck : -1;
                for (int k = 0; k < 3; ++k) axis[k] = neckAxis[k];
                p.by = "by his neck joints";
            } else if (p.part == Part::Head) {
                p.part = Part::Body;
                p.by = "by his neck joints: not the neck";
            }
            p.neckDistance = d;
        }
        // A corpse lies: his height tells nothing. The ragdoll's body the blade entered names the
        // part (RagdollAlive.h), unless his neck joints told the neck already.
        const bool named = blow.corpse && (blow.part == Part::Arm || (blow.part == Part::Head && !neckTold));
        if (named && p.part != Part::Head) {
            p.part = blow.part;
            p.side = blow.side;
            p.by = blow.part == Part::Arm ? "the ragdoll's arm the blade entered (a corpse)"
                                          : "the ragdoll's neck the blade entered (a corpse)";
            if (blow.axis[0] != 0.0f || blow.axis[1] != 0.0f || blow.axis[2] != 0.0f) {
                for (int k = 0; k < 3; ++k) axis[k] = blow.axis[k];
            }
        } else if (blow.corpse && p.part != Part::Head) {
            p.part = Part::Body;  // not by his height: he lies
            p.by = "a corpse's body (not the neck or an arm)";
        }
    }
    p.across = AcrossDegrees(axis, blow.blade, blow.move, &p.acrossKnown);
    st->bone = bone;
}

// A killing cut waits for his death (Step); one per target, the oldest goes when all are taken.
void Queue(const Pending& p) {
    for (Pending& slot : g_pending) {
        if (!slot.live || slot.blow.target == p.blow.target) {
            slot = p;
            return;
        }
    }
    g_pending[0] = p;
}

uintptr_t g_cut[32] = {};  // targets cut already
Part g_cutPart[32] = {};   // and what came off (2026-12-18: a corpse may lose another part)
Side g_cutSide[32] = {};
int g_cutNext = 0;
uint64_t g_pieces[32] = {};  // when each piece was made
int g_piecesNext = 0;

bool WasCut(uintptr_t target) {
    for (uintptr_t t : g_cut) {
        if (t == target) return true;
    }
    return false;
}
// That part of him was cut off already (an arm by its side; a side not known is either).
bool WasCutPart(uintptr_t target, Part part, Side side) {
    for (int i = 0; i < 32; ++i) {
        if (g_cut[i] != target || g_cutPart[i] != part) continue;
        if (part != Part::Arm || side == Side::Any || g_cutSide[i] == Side::Any || g_cutSide[i] == side) return true;
    }
    return false;
}
void MarkCut(uintptr_t target, Part part, Side side) {
    g_cut[g_cutNext] = target;
    g_cutPart[g_cutNext] = part;
    g_cutSide[g_cutNext] = side;
    g_cutNext = (g_cutNext + 1) % 32;
}

int PiecesAlive(uint64_t now) {
    int n = 0;
    for (uint64_t t : g_pieces) {
        if (t && now - t < kPieceLifeMs) ++n;
    }
    return n;
}

// What was cut off each body lately, for what the player stuck in him (StuckFollow.h, PiecesOf and
// HeadOf): the game's pieces (an arm, the game's own head piece) with the joint of his they were
// cut at, and his head as the mod cut it (1 flying, 2 hidden on his body). The camera update's own.
struct CutRecord {
    uintptr_t person = 0;
    uintptr_t piece = 0;
    int32_t joint = -1;
    int head = 0;
    uint64_t tick = 0;
};
constexpr int kCutRecords = 32;
CutRecord g_cutRecords[kCutRecords];
int g_cutRecordNext = 0;

void KeepPiece(uintptr_t person, uintptr_t piece, int32_t joint, uint64_t now) {
    if (!person || !piece) return;
    CutRecord& r = g_cutRecords[g_cutRecordNext];
    g_cutRecordNext = (g_cutRecordNext + 1) % kCutRecords;
    r = CutRecord{person, piece, joint, 0, now};
}

void KeepHead(uintptr_t person, int head, uint64_t now) {
    if (!person) return;
    for (CutRecord& r : g_cutRecords) {
        if (r.person == person && !r.piece && r.head) {
            r.head = head;
            r.tick = now;
            return;
        }
    }
    CutRecord& r = g_cutRecords[g_cutRecordNext];
    g_cutRecordNext = (g_cutRecordNext + 1) % kCutRecords;
    r = CutRecord{person, 0, -1, head, now};
}

int BloodOption() {
    uint8_t v = 0;
    if (!g_found.bloodOption || !ReadValue(g_base + g_found.bloodOption, &v)) return -1;
    return v ? 1 : 0;
}

// SETUP then DISMEMBER(-1). 0: cut; 1: SETUP put no row in the slot; 2: a fault.
int CallCut(uintptr_t person, int slot, uint64_t key, bool setup, uintptr_t* piece) {
    t_piece = 0;
    t_cutting = true;
    int result = 0;
    __try {
        if (setup) reinterpret_cast<SetupFn>(g_base + g_found.setup)(person, slot, key);
        const uintptr_t set =
            *reinterpret_cast<const uintptr_t*>(person + kSlotsAt + slot * 8);
        if (set < 0x10000) {
            result = 1;
        } else {
            reinterpret_cast<DismemberFn>(g_base + g_found.dismember)(person, slot, ~0ULL);
        }
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        result = 2;
    }
    t_cutting = false;
    *piece = t_piece;
    return result;
}

// A group worker (+0x58EFF0 hides, +0x5875A0 shows) on one of his group records, as DISMEMBER
// calls it. False on a fault.
using GroupWorkerFn = void(__fastcall*)(uintptr_t person, uintptr_t record);
bool CallGroupWorker(uint32_t rva, uintptr_t person, uintptr_t record) {
    __try {
        reinterpret_cast<GroupWorkerFn>(g_base + rva)(person, record);
        return true;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
}

// The piece's velocity setter (vtable +0x178), when the piece is a CDismemberFragment whose
// +0x178 is the setter above; else 0.
uintptr_t PieceSetter(uintptr_t piece, uintptr_t* vtable) {
    uintptr_t vt = 0, kind = 0, setter = 0;
    uint8_t kindCode[6] = {}, setterCode[32] = {}, inner[32] = {};
    if (!ReadValue(piece, &vt) || !ReadValue(vt + 0x20, &kind) || !Read(kind, kindCode, 6) ||
        !Matches(kindCode, kPieceKindGetter) || !ReadValue(vt + 0x178, &setter) ||
        !Read(setter, setterCode, sizeof(setterCode)) ||
        !Matches(setterCode, kPieceVelocityPattern)) {
        return 0;
    }
    const uintptr_t call = setter + kPieceVelocityCall;
    const uintptr_t target = static_cast<uintptr_t>(
        static_cast<int64_t>(call) + 5 + Int32At(setterCode + kPieceVelocityCall + 1));
    if (!Read(target, inner, sizeof(inner)) || !Matches(inner, kSetVelocityPattern)) return 0;
    *vtable = vt;
    return setter;
}

bool CallVelocity(uintptr_t setter, uintptr_t piece, const float* velocity) {
    __try {
        reinterpret_cast<VelocityFn>(setter)(piece, velocity);
        return true;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
}

bool CallBloodLevel(uintptr_t person, float level) {
    __try {
        reinterpret_cast<BloodLevelFn>(g_base + g_found.bloodLevel)(person, 1, level);
        return true;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
}

// ADD_BLOOD_AT_POS_JOINT as its native calls it, with guessed amounts (`spot`, unverified).
bool CallBloodAt(uintptr_t person, uint64_t joint, const float* at, const float* dir) {
    __try {
        reinterpret_cast<BloodAtFn>(g_base + g_found.bloodAt)(person, 1.0f, joint, at, 1.0f, dir,
                                                              1.0f, 1.0f, 1.0f, true,
                                                              -1.0f / 255.0f);
        return true;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
}

// Blood after a cut, only with the game's Blood option on: his body's level, and `spot` at the cut.
void Bleed(const Pending& p, const Rows& rows, const Config& c, int bloodOption, char* blood,
           size_t size) {
    const Blow& b = p.blow;
    std::snprintf(blood, size, "no blood (the game's Blood option is off)");
    if (bloodOption != 1) return;
    if (c.blood > 0.0f && g_found.bloodLevel) {
        const bool ok = CallBloodLevel(b.target, c.blood);
        std::snprintf(blood, size, "his blood level %.2f%s", c.blood,
                      ok ? "" : " FAULTED");
    } else {
        std::snprintf(blood, size, "no blood level (%s)",
                      c.blood > 0.0f ? "SET_BLOOD_LEVEL not found" : "`blood 0`");
    }
    if (c.spot && g_found.bloodAt) {
        uintptr_t hashes = 0;
        int32_t joints = 0;
        const uint64_t hash = p.joint >= 0 && Rig(rows.groups ? rows.groupDef : rows.def,
                                                  &joints, &hashes)
                                  ? JointHash(hashes, joints, p.joint)
                                  : 0;
        alignas(16) const float at[4] = {b.at[0], b.at[1], b.at[2], 1.0f};
        alignas(16) const float dir[4] = {b.move[0], b.move[1], b.move[2], 0.0f};
        const bool ok = CallBloodAt(b.target, hash, at, dir);
        const size_t n = std::strlen(blood);
        std::snprintf(blood + n, size - n, ", a spot at joint %d (%016llX)%s",
                      p.joint, static_cast<unsigned long long>(hash), ok ? "" : " FAULTED");
    }
}

// A neck kill's refusal reads "HEAD not cut (a neck kill REFUSED)", once per neck kill.
void NotCut(const Pending& p, Why why, const char* more = "") {
    g_outcome = Outcome{};
    g_outcome.why = why;
    g_outcome.part = p.part;
    Log("%s: %s: %llX (%s) by swing %u (%s, %s%s%s%s, %s): %s%s", kName,
        p.part == Part::Head ? "HEAD not cut (a neck kill REFUSED)" : "not cut",
        static_cast<unsigned long long>(p.blow.target),
        p.blow.archetype ? p.blow.archetype : "unknown", p.blow.swing, p.blow.via,
        SideName(p.side), PartName(p.part), p.bone ? " at the " : "", p.bone ? p.bone : "",
        p.by, WhyText(why), more);
}

// Who he is and the game's state, for JudgeVictim; `slot` the first free one, or -1.
Victim VictimOf(const Blow& b, const Rows& rows, bool read, uint64_t now, int* slot) {
    Victim v;
    v.jin = b.target == b.jin;
    v.ally = b.ally;
    v.animal = b.animal;
    v.horse = b.horse;
    v.kageKubi = b.kageKubi;
    v.brute = IsBrute(b.archetype);
    v.boss = b.boss;
    v.rows = read ? rows.count : 0;
    uintptr_t slots[kSlots] = {1, 1, 1};
    Read(b.target + kSlotsAt, slots, sizeof(slots));
    v.freeSlots = 0;
    *slot = -1;
    for (int k = 0; k < kSlots; ++k) {
        if (slots[k] == 0) {
            ++v.freeSlots;
            if (*slot < 0) *slot = k;
        }
    }
    v.alreadyCut = WasCut(b.target);
    v.piecesAlive = PiecesAlive(now);
    v.bloodOption = BloodOption();
    v.codeFound = g_found.cut();
    v.faulted = g_faulted;
    v.mushin = b.mushin && Current().mushinAlways;  // mushin-dismember
    return v;
}

// His rows as a list for the log: "0:218BEF2E38174589(kind 538, 0 ranges) ...".
void RowList(const Rows& rows, char* list, size_t size) {
    size_t used = 0;
    list[0] = '\0';
    for (int i = 0; i < rows.count && used + 64 < size; ++i) {
        const int n = std::snprintf(list + used, size - used, "%s%d:%016llX(kind %d, %d range%s)",
                                    i ? " " : "", i,
                                    static_cast<unsigned long long>(rows.row[i].key),
                                    rows.row[i].pieceKind, rows.row[i].info.ranges,
                                    rows.row[i].info.ranges == 1 ? "" : "s");
        used += n > 0 ? static_cast<size_t>(n) : 0;
    }
}

// His slots, and whether the picked row is armed in one already (the game's own setup).
void ArmedRow(const Blow& b, const Rows& rows, const RowPick& pick, Victim* v, SlotPick* sp) {
    uint64_t slots[kSlots] = {1, 1, 1};
    Read(b.target + kSlotsAt, slots, sizeof(slots));
    const uint64_t data = pick.index >= 0 ? rows.row[pick.index].data : 0;
    *sp = PickSlot(slots, data);
    v->rowArmed = sp->slot >= 0 && !sp->setup;
}

// His shown head, hair and gear groups hidden with the game's group worker, as DISMEMBER's step 3.
// The count hidden; `fault` set on a fault.
int HideShown(uintptr_t person, const Rows& rows, const HeadPlan& plan, bool* fault) {
    int hid = 0;
    for (int k = 0; k < plan.hideCount && !*fault; ++k) {
        bool known = false;
        if (Removed(person, plan.hide[k], &known) || !known) continue;
        const uintptr_t rec = rows.records + static_cast<uintptr_t>(plan.hide[k]) * kGroupSize;
        *fault = !CallGroupWorker(g_found.removeGroup, person, rec);
        hid += *fault ? 0 : 1;
    }
    return hid;
}

// The neck kill for Decap: his c_head and neck's base by name, the blade.
decap::Cut DecapCut(const Pending& p, const Rows& rows) {
    const Blow& b = p.blow;
    decap::Cut dc;
    dc.person = b.target;
    dc.jin = b.jin;
    dc.swing = b.swing;
    dc.archetype = b.archetype;
    for (int k = 0; k < 3; ++k) {
        dc.move[k] = b.move[k];
        dc.blade[k] = b.blade[k];
    }
    int32_t joints = 0;
    uintptr_t hashes = 0;
    if (Rig(rows.groups ? rows.groupDef : rows.def, &joints, &hashes)) {
        const NeckJoints n = FindNeck(hashes, joints);
        dc.skull = n.head;
        dc.neck = n.neck;
        for (int j = 0; j < joints; ++j) {
            const uint64_t h = JointHash(hashes, joints, j);
            if (h == kNeckRoot) dc.root = j;
            else if (h == kSpineTop) dc.spine = j;
            for (int s = 0; s < 2; ++s) {
                if (h == kShoulders[s]) dc.shoulder[s] = j;
                else if (h == kArmJoints[s][1]) dc.elbow[s] = j;
            }
        }
    }
    return dc;
}

// Whether the game's head row `index`, picked because its groups are a head's by name, is his own
// head: none of the head and gear groups he shows are outside it (Dismember.h NotTheRows). When some
// are, and his own head can fly, the mod's own flying copy takes it. Logged when some are.
bool RowIsHisHead(const Pending& p, const Rows& rows, const Config& c, int index) {
    const OwnHead own = PlanOwnHead(p.blow.target, rows);
    std::vector<uint64_t> hashes;
    if (!own.read || own.unknown > 0 || !GroupHashes(rows, &hashes)) return true;  // not known: the game's
    uint64_t shown[kMostGroups] = {}, row[kMostGroups] = {}, first = 0;
    int n = 0, m = 0;
    for (int k = 0; k < own.plan.hideCount; ++k) {
        bool known = false;
        if (!Removed(p.blow.target, own.plan.hide[k], &known) && known) shown[n++] = hashes[own.plan.hide[k]];
    }
    const RowRead& r = rows.row[index];
    for (int k = 0; k < r.hideCount && k < kMostGroups; ++k) {
        if (r.hide[k] < hashes.size()) row[m++] = hashes[r.hide[k]];
    }
    const int foreign = NotTheRows(shown, n, row, m, &first);
    if (foreign == 0) return true;
    char why[200] = "";
    const bool can = g_found.ownHead() && JudgeOwnHead(own.plan, own.visible) == Why::Cut &&
                     decap::fragment::CanFly(c.fly, why, sizeof(why));
    Log("%s: %llX (%s) wears a head that is not the game's head row's: %d head and gear group(s) of %d shown are not in "
        "row %016llX (the first %s %016llX): %s%s",
        kName, static_cast<unsigned long long>(p.blow.target), p.blow.archetype ? p.blow.archetype : "unknown", foreign,
        n, static_cast<unsigned long long>(r.key), HeadKindName(HeadKindOf(first)),
        static_cast<unsigned long long>(first),
        can ? "the mod's own flying copy takes it, with all he wears"
            : "the row's piece flies all the same, without them: the mod's own head cannot fly: ",
        can ? "" : why[0] ? why : "his head groups");
    return !can;
}

// His head is off (either path): an Oni mask the mod keeps on him is let go, so the mask keeper
// (OniMasksGame Tick) does not put it back on his stump.
void LetMaskGo(uintptr_t person) {
    if (onimasks::Release(person)) {
        Log("%s: %llX his Oni mask let go with his head (no longer put back on him)", kName,
            static_cast<unsigned long long>(person));
    }
}

// After the game's head row took the head (its piece flies): his own shown head, hair and gear
// groups hidden and his neck stump shown with the game's group workers, as the mod's own head
// does (CutOwnHead). `text` gets what was done, for the HEAD off line.
void OwnHeadAfterRow(uintptr_t person, const Rows& rows, char* text, size_t size) {
    LetMaskGo(person);
    if (g_faulted || !g_found.ownHead()) {
        std::snprintf(text, size, "his own head NOT hidden: %s",
                      g_faulted ? "the game's code faulted earlier" : "the group workers were not found");
        return;
    }
    const OwnHead own = PlanOwnHead(person, rows);
    if (!own.read) {
        std::snprintf(text, size, "his own head NOT hidden: his group hashes are not read");
        return;
    }
    bool fault = false;
    const int hid = HideShown(person, rows, own.plan, &fault);
    int stumps = 0;
    for (int k = 0; k < own.plan.stumpCount && !fault; ++k) {
        const uintptr_t rec = rows.records + static_cast<uintptr_t>(own.plan.stump[k]) * kGroupSize;
        fault = !CallGroupWorker(g_found.addGroup, person, rec);
        stumps += fault ? 0 : 1;
    }
    if (fault) {
        g_faulted = true;
        Log("%s: the game's group worker FAULTED clearing %llX's own head after the head row (%d hidden, %d stump(s) "
            "shown before it): no more cuts until the game restarts",
            kName, static_cast<unsigned long long>(person), hid, stumps);
    }
    const OwnHead after = PlanOwnHead(person, rows);
    std::snprintf(text, size,
                  "his own head cleared: hid %d of %d head group(s) he still showed (heads %d, hair %d, gear %d), "
                  "showed %d neck stump(s) of %d, %d head(s) still shown (reads back)",
                  hid, own.plan.hideCount, own.plan.heads, own.plan.hairs, own.plan.gears, stumps, own.plan.stumpCount,
                  after.visible);
}

// --- The flying head's neck closed (Decap.h "The head's neck closed", 2026-12-17) ----------------
// The caps shown for it are his arms' own: kept here, so they are hidden again when the head does not
// fly after all, and given back to an arm that is cut off later. The camera update's own.
struct NeckCaps {
    uintptr_t person = 0;
    int group[2] = {-1, -1};    // each arm's cap group
    int watch[2] = {-1, -1};    // a group of that arm he showed at the cut: hidden once the arm is off
    bool usable[2] = {};
    bool shown[2] = {};         // shown by the mod (hidden before)
};
constexpr int kNeckCapped = 16;
NeckCaps g_neckCaps[kNeckCapped];
int g_neckCapsNext = 0;

NeckCaps* NeckCapsOf(uintptr_t person) {
    for (NeckCaps& n : g_neckCaps) {
        if (person && n.person == person) return &n;
    }
    return nullptr;
}

// His arms' caps (NeckCaps.h) in his own groups, and whether each arm is still on: the game's row for
// it names the cap as its stump, and one of the groups it hides still shows. A cap with no row (the
// Japanese men's, whose arms the game never cuts) is always usable.
void FindCaps(uintptr_t person, const Rows& rows, const std::vector<uint64_t>& hashes,
              decap::fragment::CapGroup out[2], NeckCaps* keep) {
    for (size_t i = 0; i < hashes.size(); ++i) {
        const decap::NeckCap* cap = decap::FindNeckCap(hashes[i]);
        if (!cap || out[cap->side].cap) continue;
        Group g;
        if (!ReadGroup(rows.records, rows.groupCount, static_cast<uint16_t>(i), &g) || g.mesh[0] >= g.mesh[1]) continue;
        const int arm = cap->side;
        decap::fragment::CapGroup& c = out[arm];
        c.cap = cap;
        c.group = static_cast<uint16_t>(i);
        c.mesh[0] = g.mesh[0];
        c.mesh[1] = g.mesh[1];
        keep->group[arm] = static_cast<int>(i);
        bool row = false;
        for (int r = 0; r < rows.count; ++r) {
            bool his = false;
            for (int k = 0; k < rows.row[r].stumpCount; ++k) his = his || rows.row[r].stump[k] == i;
            if (!his) continue;
            row = true;
            for (int k = 0; k < rows.row[r].hideCount && keep->watch[arm] < 0; ++k) {
                bool known = false;
                if (!Removed(person, rows.row[r].hide[k], &known) && known) keep->watch[arm] = rows.row[r].hide[k];
            }
        }
        c.usable = !row || keep->watch[arm] >= 0;
        keep->usable[arm] = c.usable;
    }
}

// One cap group shown, when the game had it hidden. False on a fault.
bool ShowCap(NeckCaps& n, const Rows& rows, int arm) {
    bool known = false;
    if (n.group[arm] < 0 || !Removed(n.person, n.group[arm], &known) || !known) return true;
    if (!CallGroupWorker(g_found.addGroup, n.person, rows.records + static_cast<uintptr_t>(n.group[arm]) * kGroupSize)) {
        return false;
    }
    n.shown[arm] = true;
    return true;
}

// The caps the mod showed, hidden again (an arm that was cut since keeps its own). The record is done.
void HideCaps(uintptr_t person, const Rows& rows, const char* why) {
    NeckCaps* n = NeckCapsOf(person);
    if (!n) return;
    int hid = 0;
    for (int arm = 0; arm < 2 && !g_faulted; ++arm) {
        decap::fragment::UseCap(person, arm, 0);
        if (!n->shown[arm]) continue;
        if (CallGroupWorker(g_found.removeGroup, person, rows.records + static_cast<uintptr_t>(n->group[arm]) * kGroupSize)) {
            ++hid;
        } else {
            g_faulted = true;
        }
    }
    *n = NeckCaps{};
    Log("%s: %llX the neck's gore caps hidden again (%d): %s%s", kName, static_cast<unsigned long long>(person), hid, why,
        g_faulted ? "; the game's group worker FAULTED: no more cuts until the game restarts" : "");
}

// At the cut, after his head was taken: the caps found, put on the head's neck (and his body's) and
// shown. False on a fault in the game's worker.
bool CloseHisNeck(uintptr_t person, const Rows& rows, const Config& c, const decap::Cut& dc, int neckStumps) {
    if (!c.fly.neckCap) {
        Log("%s: %llX the flying head's neck left open: `neck_cap off`", kName, static_cast<unsigned long long>(person));
        return true;
    }
    NeckCaps keep;
    keep.person = person;
    decap::fragment::CapGroup caps[2];
    std::vector<uint64_t> hashes;
    GroupHashes(rows, &hashes);
    FindCaps(person, rows, hashes, caps, &keep);
    decap::CapPlan plan;
    char text[900];
    decap::fragment::Tune(c.fly);
    if (!decap::fragment::CloseNeck(dc, c.fly, caps, neckStumps == 0, &plan, text, sizeof(text))) {
        Log("%s: %llX the flying head's neck left open: %s", kName, static_cast<unsigned long long>(person), text);
        return true;
    }
    NeckCaps* at = NeckCapsOf(person);
    if (!at) {
        at = &g_neckCaps[g_neckCapsNext];
        g_neckCapsNext = (g_neckCapsNext + 1) % kNeckCapped;
    }
    *at = keep;
    const bool ok = ShowCap(*at, rows, plan.head) && (plan.body < 0 || ShowCap(*at, rows, plan.body));
    Log("%s: %llX the flying head's neck: %s; %s", kName, static_cast<unsigned long long>(person), text,
        !ok                     ? "the game's group worker FAULTED showing it"
        : at->shown[plan.head]  ? "shown by the game's group worker"
                                : "his model showed it already");
    return ok;
}

// Every update: an arm whose cap is on the neck was cut off after all (the game's finisher): the cap is
// his arm's again, and the other arm's takes its place. A cap drawn without the head's palette, or
// `neck_cap off`, is hidden.
void StepCaps(const Config& c) {
    for (NeckCaps& n : g_neckCaps) {
        if (!n.person) continue;
        decap::fragment::CapUse use;
        if (!decap::fragment::CapsOf(n.person, &use)) {
            n = NeckCaps{};  // his slot was freed: he is gone (a head hidden after all took its caps with it)
            continue;
        }
        if (g_faulted || !g_found.ownHead()) continue;
        const unsigned long long who = n.person;
        if (use.standIns > 0 || !c.fly.neckCap) {
            Rows rows;
            if (ReadRows(n.person, &rows) && rows.groups) {
                HideCaps(n.person, rows, c.fly.neckCap ? "a draw of one used no palette of the head's" : "`neck_cap off`");
            }
            continue;
        }
        for (int arm = 0; arm < 2; ++arm) {
            bool known = false;
            if (n.watch[arm] < 0 || !Removed(n.person, n.watch[arm], &known) || !known) continue;
            n.watch[arm] = -1;
            n.usable[arm] = false;
            n.shown[arm] = false;  // his arm's stump now: never hidden by the mod
            if (!use.use[arm]) continue;
            decap::fragment::UseCap(n.person, arm, 0);
            const int other = 1 - arm;
            Rows rows;
            const bool moved = n.usable[other] && !use.use[other] && ReadRows(n.person, &rows) && rows.groups;
            if (moved) {
                decap::fragment::UseCap(n.person, other, use.use[arm]);
                if (!ShowCap(n, rows, other)) g_faulted = true;
            }
            Log("%s: %llX his %s arm came off after his head: its gore cap is his arm's again; the %s %s", kName, who,
                arm ? "right" : "left", use.use[arm] == 1 ? "head's neck" : "neck of his body",
                g_faulted ? "closing FAULTED: no more cuts until the game restarts"
                : moved   ? "is closed with the other arm's"
                          : "is open (no other cap is free)");
        }
    }
}

// The mod's own head (`head_row own`, no game head row): the game's group workers hide every
// head group he shows and show his neck stump, as DISMEMBER's steps 3 and 4 do; no piece flies
// (the game has no head piece for him: a row's piece is a model of its own, docs/DISMEMBER.md).
void CutOwnHead(const Pending& p, const Rows& rows, const Config& c, const Victim& v,
                uint64_t now) {
    const Blow& b = p.blow;
    if (!PartAllowed(c, Part::Head)) {
        NotCut(p, Why::PartOff);
        return;
    }
    if (!g_found.ownHead()) {
        NotCut(p, Why::CodeMissing, " (the group workers were not found in DISMEMBER)");
        return;
    }
    const OwnHead own = PlanOwnHead(b.target, rows);
    char more[160];
    std::snprintf(more, sizeof(more),
                  " (%d group(s), %d head(s) of them shown, %d removed bit(s) unread%s)",
                  own.plan.hideCount, own.visible, own.unknown,
                  own.read ? "" : ", his group index NOT read");
    if (!own.read || own.unknown > 0) {
        NotCut(p, Why::NoHeadGroups, more);
        return;
    }
    if (const Why why = JudgeOwnHead(own.plan, own.visible); why != Why::Cut) {
        NotCut(p, why, more);
        return;
    }
    // Decapitation stage 3 (Decap.h): his head flies, unless it cannot (then it is hidden, stage 1).
    LetMaskGo(b.target);
    const decap::Cut dc = DecapCut(p, rows);
    char flight[900] = "";
    // flying-head (2026-12-14): `head_fly fragment`, the default: his shown head groups' meshes fly
    // with a palette of their own and the stump stays (DecapFragmentGame.cpp); a group that cannot
    // fly so is hidden as `clean` hides it. Refused: `clean`.
    bool fragment = false;
    HeadPlan rest;  // the groups hidden all the same
    if (c.fly.fly == decap::Fly::Fragment) {
        decap::fragment::Group groups[kMostGroups];
        // Each group's id (its hash), for the cut's log line of what he wore on his head.
        std::vector<uint64_t> hashes;
        GroupHashes(rows, &hashes);
        int n = 0;
        for (int k = 0; k < own.plan.hideCount && n < kMostGroups; ++k) {
            bool known = false;
            if (Removed(b.target, own.plan.hide[k], &known) || !known) continue;
            const uintptr_t rec = rows.records + static_cast<uintptr_t>(own.plan.hide[k]) * kGroupSize;
            decap::fragment::Group& g = groups[n];
            g.index = own.plan.hide[k];
            g.hash = g.index < hashes.size() ? hashes[g.index] : 0;
            if (OnHisBack(g.hash)) continue;  // a hat hanging on his back: it stays there
            if (!Read(rec, g.mesh, 4)) continue;
            ReadValue(rec + 0x38, &g.children);
            ++n;
        }
        fragment = decap::fragment::Take(dc, c.fly, g_ignore, groups, n, rest.hide, &rest.hideCount, flight,
                                         sizeof(flight));
    }
    const bool flying = c.fly.fly == decap::Fly::Fragment
                            ? fragment
                            : decap::CanFly(c.fly, flight, sizeof(flight)) &&
                                  decap::Take(dc, c.fly, g_ignore, flight, sizeof(flight));
    int hid = 0, stumps = 0;
    bool fault = false;
    if (!flying) hid = HideShown(b.target, rows, own.plan, &fault);
    else if (fragment) hid = HideShown(b.target, rows, rest, &fault);
    // The stumps always, as DISMEMBER's step 4 shows its stumps without a test.
    for (int k = 0; k < own.plan.stumpCount && !fault; ++k) {
        const uintptr_t rec = rows.records + static_cast<uintptr_t>(own.plan.stump[k]) * kGroupSize;
        fault = !CallGroupWorker(g_found.addGroup, b.target, rec);
        stumps += fault ? 0 : 1;
    }
    // The flying head's own neck closed with gore, and a brute's body, whose model has no stump.
    if (fragment && !fault) fault = !CloseHisNeck(b.target, rows, c, dc, own.plan.stumpCount);
    if (fault) {
        g_faulted = true;
        Log("%s: the game's group worker FAULTED on %llX's own head (%d hidden, %d stump(s) shown "
            "before it): no more cuts until the game restarts",
            kName, static_cast<unsigned long long>(b.target), hid, stumps);
        g_outcome = Outcome{};
        g_outcome.why = Why::Faulted;
        return;
    }
    MarkCut(b.target, Part::Head, Side::Any);
    KeepHead(b.target, flying ? 1 : 2, now);  // what is stuck in his head follows it (StuckFollow.h)
    const OwnHead after = PlanOwnHead(b.target, rows);
    char blood[160];
    Bleed(p, rows, c, v.bloodOption, blood, sizeof(blood));
    char neckBlood[480];
    // The fragment's head is drawn apart from his skeleton: the spray goes on the stump (as `clean`).
    decap::Bleed(dc, c.fly, flying && !fragment, v.bloodOption, neckBlood, sizeof(neckBlood));
    g_lastHeadMs = now;
    bool ownRow = false;  // his class has a head row, for a head he does not wear (RowIsHisHead)
    for (int i = 0; i < rows.count; ++i) ownRow = ownRow || rows.row[i].info.heads > 0;
    char head[1300];
    if (fragment) {
        std::snprintf(head, sizeof(head),
                      "his HEAD FLIES apart from a clean stump (`head_fly fragment`, no spawn: his head's meshes drawn "
                      "with a palette of their own, his skeleton untouched; %d group(s) hidden all the same; %s)",
                      hid, flight);
    } else if (flying) {
        std::snprintf(head, sizeof(head),
                      "his HEAD FLIES (the mod's puppet head, no spawn: %d head group(s) left shown, %d shown "
                      "(reads back); %s)",
                      own.plan.hideCount, after.visible, flight);
    } else {
        std::snprintf(head, sizeof(head),
                      "his head HIDDEN, no flight (%s): hid %d of %d head group(s) (heads %d, hair %d, gear %d), "
                      "%d head(s) still shown after (reads back)",
                      flight, hid, own.plan.hideCount, own.plan.heads, own.plan.hairs, own.plan.gears,
                      after.visible);
    }
    g_outcome = Outcome{};
    g_outcome.cut = true;
    g_outcome.part = Part::Head;
    g_outcome.what = fragment ? "the head FLIES (fragment), a clean stump"
                     : flying ? "the head FLIES (the puppet head)"
                              : "the head HIDDEN, a clean stump (it could not fly)";
    tsv::heapwatch::Event("decap: the mod's own head written (neck kill)");
    Log("%s: HEAD off %llX (%s) by swing %u%s [path: %s]: a neck kill TAKEN by the mod's own head (%s; %s): "
        "%s; showed %d neck stump(s) of %d; joint %d, neck joint %d, %.1f cm from the "
        "neck's line, %s; %s; %s",
        kName, static_cast<unsigned long long>(b.target), b.archetype ? b.archetype : "unknown",
        b.swing, p.ride ? " in the game's finisher" : "",
        fragment ? "the mod's flying copy" : flying ? "the mod's puppet head" : "the mod's clean cut (head hidden)",
        b.via, ownRow ? "not the game's head row: that is another head" : "no game head row", head, stumps,
        own.plan.stumpCount, p.joint,
        p.neckJoint, p.neckDistance, p.by, blood, neckBlood);
}

// A head that will not fly after all (Decap's slot given back while he is still there): hidden
// on his body as stage 1 hides it. The camera update.
void HideAfterAll(uintptr_t person, const char* why) {
    Rows rows;
    if (g_faulted || !g_found.ownHead()) {
        Log("%s: HEAD of %llX NOT hidden after all (%s): %s", kName, static_cast<unsigned long long>(person),
            why, g_faulted ? "the game's code faulted earlier" : "the group workers were not found");
        return;
    }
    if (!ReadRows(person, &rows)) {
        Log("%s: HEAD of %llX NOT hidden after all (%s): his groups are not read", kName,
            static_cast<unsigned long long>(person), why);
        return;
    }
    const OwnHead own = PlanOwnHead(person, rows);
    if (!own.read) {
        Log("%s: HEAD of %llX NOT hidden after all (%s): his group hashes are not read", kName,
            static_cast<unsigned long long>(person), why);
        return;
    }
    HideCaps(person, rows, "his head does not fly after all");
    bool fault = false;
    const int hid = HideShown(person, rows, own.plan, &fault);
    if (fault) {
        g_faulted = true;
        Log("%s: the game's group worker FAULTED hiding %llX's head after all (%d hidden): no more cuts until "
            "the game restarts",
            kName, static_cast<unsigned long long>(person), hid);
        return;
    }
    KeepHead(person, 2, GetTickCount64());  // what is stuck in his head goes with it (StuckFollow.h)
    const OwnHead after = PlanOwnHead(person, rows);
    Log("%s: HEAD of %llX hidden after all (%s): hid %d of %d head group(s), %d head(s) still shown (reads back)",
        kName, static_cast<unsigned long long>(person), why, hid, own.plan.hideCount, after.visible);
}

// A flying head's simulated gear that cannot be drawn rigid on it (Decap.h "The head's simulated
// gear"): those groups hidden on his body, the rest of the head still flies. The camera update.
void HideGroupsAfterAll(uintptr_t person, const uint16_t* groups, int count, const char* why) {
    Rows rows;
    if (g_faulted || !g_found.ownHead() || !ReadRows(person, &rows) || !rows.groups) {
        Log("%s: the head gear of %llX NOT hidden after all (%s): %s", kName, static_cast<unsigned long long>(person),
            why, g_faulted ? "the game's code faulted earlier" : "his groups or the group workers are not there");
        return;
    }
    HeadPlan plan;
    for (int k = 0; k < count && plan.hideCount < kMostGroups; ++k) {
        if (groups[k] < rows.groupCount) plan.hide[plan.hideCount++] = groups[k];
    }
    bool fault = false;
    const int hid = HideShown(person, rows, plan, &fault);
    if (fault) {
        g_faulted = true;
        Log("%s: the game's group worker FAULTED hiding %llX's head gear after all (%d hidden): no more cuts until "
            "the game restarts",
            kName, static_cast<unsigned long long>(person), hid);
        return;
    }
    Log("%s: the head gear of %llX hidden after all (%s): hid %d of %d group(s); the rest of the head flies", kName,
        static_cast<unsigned long long>(person), why, hid, plan.hideCount);
}

// --- The game's own pieces (2026-12-14) --------------------------------------------------------
// Each piece the game's own DISMEMBER made (its finishers' arms): logged, let go with the game's own
// DROP once the ragdoll owns his body (or `piece_drop_ms` after his death) if it still hangs on his
// joint, and pushed away from his body (Dismember.h NextPieceStep). The camera update's own.

struct GamePiece {
    GameCutNote note;
    bool live = false;
    bool pushed = false;
    bool dropped = false;
    uint64_t deadTick = 0;
    int32_t joint = -1;  // the joint it hangs on (index), or -1
};
constexpr int kGamePieces = 16;
GamePiece g_gamePieces[kGamePieces];

using DropFn = void(__fastcall*)(uintptr_t person, int slot);

bool CallDrop(uintptr_t person, int slot) {
    __try {
        reinterpret_cast<DropFn>(g_base + g_found.drop)(person, slot);
        return true;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
}

// Whether `piece` is still one of his children (attached to him), walking at most 512.
bool StillHis(uintptr_t person, uintptr_t piece, bool* known) {
    uintptr_t child = 0;
    *known = ReadValue(person + kChildrenAt, &child);
    for (int n = 0; *known && child >= 0x10000 && n < 512; ++n) {
        if (child == piece) return true;
        if (!ReadValue(child + kChildNext, &child)) *known = false;
    }
    return false;
}

// The joint index of `hash` in his rig, or -1.
int32_t JointOf(uintptr_t person, uint64_t hash) {
    uintptr_t def = 0, hashes = 0;
    int32_t count = 0;
    if (hash == ~0ULL || !ReadValue(person + kDefAt, &def) || !Rig(def, &count, &hashes)) return -1;
    for (int32_t j = 0; j < count; ++j) {
        if (JointHash(hashes, count, j) == hash) return j;
    }
    return -1;
}

// Where the piece is (the joint it hangs on, else the cut row's piece joint: [def+0x50]) and his
// body's middle (half way from his feet to his neck), the world, cm.
bool PiecePlaces(const GamePiece& g, float at[3], float body[3]) {
    uintptr_t def = 0, hashes = 0;
    int32_t count = 0;
    if (!ReadValue(g.note.person + kDefAt, &def) || !Rig(def, &count, &hashes)) return false;
    int32_t joint = g.joint;
    if (joint < 0) {
        Rows rows;
        if (ReadRows(g.note.person, &rows)) {
            for (int i = 0; i < rows.count && joint < 0; ++i) {
                if (rows.row[i].data == g.note.data) joint = rows.row[i].pieceKind;
            }
        }
    }
    float feet[3] = {};
    if (!JointPlace(g.note.person, count, joint, at) ||
        !ReadValue(g.note.person + deathprobe::kPlace, &feet) || !std::isfinite(feet[0] + feet[1] + feet[2])) {
        return false;
    }
    const NeckJoints n = FindNeck(hashes, count);
    float neck[3];
    if (n.neck >= 0 && JointPlace(g.note.person, count, n.neck, neck)) {
        for (int k = 0; k < 3; ++k) body[k] = 0.5f * (feet[k] + neck[k]);
    } else {
        std::memcpy(body, feet, sizeof(feet));
    }
    return true;
}

void PushGamePiece(GamePiece& g, const Config& c, const char* when) {
    g.pushed = true;
    uintptr_t vtable = 0;
    const uintptr_t setter = PieceSetter(g.note.piece, &vtable);
    float at[3], body[3], now[3] = {}, v[3];
    if (!setter) {
        Log("%s: the game's piece %llX of %llX NOT pushed (%s): it is no CDismemberFragment now (gone)", kName,
            static_cast<unsigned long long>(g.note.piece), static_cast<unsigned long long>(g.note.person), when);
        return;
    }
    if (!PiecePlaces(g, at, body)) {
        Log("%s: the game's piece %llX of %llX NOT pushed (%s): his places are not read", kName,
            static_cast<unsigned long long>(g.note.piece), static_cast<unsigned long long>(g.note.person), when);
        return;
    }
    Read(g.note.piece + 0x1E0, now, sizeof(now));
    const float speed = AwayVelocity(body, at, now, c.pieceAway, c.lift, c.pushMost, v);
    const bool ok = CallVelocity(setter, g.note.piece, v);
    float back[3] = {NAN, NAN, NAN};
    Read(g.note.piece + 0x1E0, back, sizeof(back));
    Log("%s: the game's piece %llX of %llX pushed %s (%s): %.0f cm/s (%.0f %.0f %.0f) from its own (%.0f %.0f %.0f), "
        "%.0f cm across the ground from his body's middle; reads back (%.0f %.0f %.0f)",
        kName, static_cast<unsigned long long>(g.note.piece), static_cast<unsigned long long>(g.note.person),
        ok ? "away from his body" : "FAULTED", when, speed, v[0], v[1], v[2], now[0], now[1], now[2],
        std::hypot(at[0] - body[0], at[1] - body[1]), back[0], back[1], back[2]);
}

void StepGamePieces(uint64_t now) {
    {
        std::lock_guard guard(g_gameLock);
        for (int i = 0; i < g_gameNoteCount; ++i) {
            GamePiece* free = nullptr;
            for (GamePiece& g : g_gamePieces) {
                if (!g.live) {
                    free = &g;
                    break;
                }
            }
            if (!free) {
                ++g_gameNotesLost;
                continue;
            }
            *free = GamePiece{};
            free->note = g_gameNotes[i];
            free->live = true;
            free->joint = JointOf(free->note.person, free->note.joint);
            int slot = -1;
            uintptr_t slots[kSlots] = {};
            Read(free->note.person + kSlotsAt, slots, sizeof(slots));
            for (int k = 0; k < kSlots; ++k) {
                if (slots[k] == free->note.data) slot = k;
            }
            // What is stuck in the part follows it (StuckFollow.h): the joint it was cut at is its row's
            // piece joint, else the joint it hangs on.
            {
                int32_t cutAt = free->joint;
                Rows rows;
                if (ReadRows(free->note.person, &rows)) {
                    for (int k = 0; k < rows.count; ++k) {
                        if (rows.row[k].data == free->note.data) cutAt = rows.row[k].pieceKind;
                    }
                }
                KeepPiece(free->note.person, free->note.piece, cutAt, free->note.tick);
            }
            const bool flung = free->note.joint == ~0ULL;
            char joint[96];
            if (flung) std::snprintf(joint, sizeof(joint), "flung to the world (joint -1)");
            else std::snprintf(joint, sizeof(joint), "HANGS on his joint %d (%016llX) until a DROP", free->joint,
                               static_cast<unsigned long long>(free->note.joint));
            Log("%s: the game's own cut: %llX slot %d (data %llX), piece %llX %s", kName,
                static_cast<unsigned long long>(free->note.person), slot,
                static_cast<unsigned long long>(free->note.data), static_cast<unsigned long long>(free->note.piece),
                joint);
        }
        g_gameNoteCount = 0;
        if (g_gameNotesLost) {
            Log("%s: %d game cut(s) NOT watched (more than %d at once)", kName, g_gameNotesLost, kGamePieces);
            g_gameNotesLost = 0;
        }
    }
    const Config c = Current();
    for (GamePiece& g : g_gamePieces) {
        if (!g.live) continue;
        GamePieceSeen seen;
        bool known = false;
        seen.attached = StillHis(g.note.person, g.note.piece, &known);
        int32_t life = -1;
        ReadValue(g.note.person + kLifeState, &life);
        seen.dead = life == kDead;
        if (seen.dead && !g.deadTick) g.deadTick = now;
        seen.deadMs = g.deadTick ? now - g.deadTick : 0;
        uintptr_t palette = 0;
        seen.ragdolled = ReadValue(g.note.person + deathprobe::kPalette, &palette) && palette >= 0x10000 &&
                         ragdoll::Owns(palette + deathprobe::kPaletteFirst);
        seen.pushed = g.pushed;
        seen.ageMs = now - g.note.tick;
        if (!known) {
            g.live = false;
            continue;
        }
        const PieceStep step = NextPieceStep(c, seen);
        if (step == PieceStep::Wait) continue;
        if (step == PieceStep::Done) {
            if (seen.attached && !g.dropped) {
                Log("%s: the game's piece %llX of %llX left hanging on his joint %d (%s, after %llu ms)", kName,
                    static_cast<unsigned long long>(g.note.piece), static_cast<unsigned long long>(g.note.person),
                    g.joint, c.dropPieces ? "no ragdoll and he did not die" : "`game_pieces keep`",
                    static_cast<unsigned long long>(seen.ageMs));
            }
            g.live = false;
            continue;
        }
        if (step == PieceStep::Drop) {
            int slot = -1;
            uintptr_t slots[kSlots] = {};
            Read(g.note.person + kSlotsAt, slots, sizeof(slots));
            for (int k = 0; k < kSlots; ++k) {
                if (slots[k] == g.note.data) slot = k;
            }
            const char* why = seen.ragdolled ? "the ragdoll took his body" : "he is dead and it still hangs";
            if (slot < 0 || !g_found.drop || g_faulted) {
                Log("%s: the game's piece %llX of %llX NOT dropped (%s): %s", kName,
                    static_cast<unsigned long long>(g.note.piece), static_cast<unsigned long long>(g.note.person), why,
                    slot < 0 ? "its slot no longer holds its data" : !g_found.drop ? "DROP's worker not found"
                                                                                  : "the game's code faulted earlier");
                g.live = false;
                continue;
            }
            const bool ok = CallDrop(g.note.person, slot);
            g.dropped = true;
            bool stillKnown = false;
            const bool still = StillHis(g.note.person, g.note.piece, &stillKnown);
            Log("%s: the game's piece %llX of %llX DROPPED with the game's own DROP_DISMEMBER_FRAGMENT (slot %d; %s, "
                "%llu ms after the cut, %llu ms after his death)%s",
                kName, static_cast<unsigned long long>(g.note.piece), static_cast<unsigned long long>(g.note.person),
                slot, why, static_cast<unsigned long long>(seen.ageMs),
                static_cast<unsigned long long>(seen.deadMs),
                !ok ? ": FAULTED, no more cuts until the game restarts" : still ? ": it STILL hangs on him" : "");
            if (!ok) {
                g_faulted = true;
                g.live = false;
                continue;
            }
            if (still) {
                g.live = false;
                continue;
            }
            if (c.pieceAway > 0.0f) PushGamePiece(g, c, "dropped");
            continue;
        }
        PushGamePiece(g, c, g.dropped ? "dropped" : "let go by the game");
    }
}

void CutPart(Pending& p, uint64_t now) {
    const Config c = Current();
    const Blow& b = p.blow;
    Rows rows;
    const bool read = ReadRows(b.target, &rows);
    int slot = -1;
    Victim v = VictimOf(b, rows, read, now, &slot);
    RowInfo infos[kMostRows];
    for (int i = 0; i < rows.count; ++i) infos[i] = rows.row[i].info;
    RowPick pick = read ? ChooseRow(c, infos, rows.count, p.part, p.side, p.collider) : RowPick{};
    // The game's head row only for the man whose head it is (bout 368): else the mod's own.
    if (pick.index >= 0 && pick.how == How::HeadGroups && c.headMode == HeadRowMode::Own &&
        !RowIsHisHead(p, rows, c, pick.index)) {
        pick.index = -1;
        pick.own = true;
        pick.how = How::Own;
    }
    SlotPick sp;
    ArmedRow(b, rows, pick, &v, &sp);
    v.noSlot = pick.own;
    v.mushin = p.mushin;  // mushin-dismember (the aim was taken at the hit)
    // A corpse (RagdollAlive.h): refused only for a part already off him, so a headless one may
    // still lose an arm.
    if (b.corpse) {
        const Part part = pick.part != Part::None && pick.part != Part::Body ? pick.part : p.part;
        v.alreadyCut = WasCutPart(b.target, part, part == Part::Arm ? pick.side : Side::Any);
    }
    if (const Why why = JudgeVictim(c, v); why != Why::Cut) {
        NotCut(p, why);
        return;
    }
    if (p.part == Part::Head || pick.part == Part::Head) {
        if (const Why why = JudgeHead(c, v, now, g_lastHeadMs); why != Why::Cut) {
            char more[80] = "";
            if (why == Why::HeadGap) {
                std::snprintf(more, sizeof(more), " (%llu ms after the last, `head_gap %d`)",
                              static_cast<unsigned long long>(now - g_lastHeadMs), c.headGapMs);
            }
            NotCut(p, why, more);
            return;
        }
    }
    if (pick.own) {
        CutOwnHead(p, rows, c, v, now);
        return;
    }
    if (p.part == Part::Head && c.headMode == HeadRowMode::Off) {
        NotCut(p, Why::HeadRowOff);
        return;
    }
    if (pick.index < 0) {
        char list[400];
        RowList(rows, list, sizeof(list));
        char more[520];
        std::snprintf(more, sizeof(more),
                      " (collider %d; his rows %s; `row <hex> <part>` or `head_row <i>` names one)",
                      p.collider, list);
        NotCut(p, p.part == Part::Head ? Why::NoHeadRow : Why::NoRow, more);
        return;
    }
    slot = sp.slot;
    const Part part = pick.part;
    const bool known = part == Part::Head || part == Part::Arm || part == Part::Leg;
    if (known ? !PartAllowed(c, part) : !(c.head && c.arms && c.legs)) {
        NotCut(p, Why::PartOff);
        return;
    }
    const RowRead& row = rows.row[pick.index];
    uintptr_t piece = 0;
    const int result = CallCut(b.target, slot, row.key, sp.setup, &piece);
    if (result == 2) {
        g_faulted = true;
        Log("%s: the game's SETUP_DISMEMBERMENT or DISMEMBER FAULTED on %llX (row %016llX, slot "
            "%d): no more cuts until the game restarts",
            kName, static_cast<unsigned long long>(b.target),
            static_cast<unsigned long long>(row.key), slot);
        g_outcome = Outcome{};
        g_outcome.why = Why::Faulted;
        return;
    }
    if (result == 1) {
        Log("%s: not cut: SETUP_DISMEMBERMENT put no row %016llX in %llX's slot %d", kName,
            static_cast<unsigned long long>(row.key), static_cast<unsigned long long>(b.target),
            slot);
        g_outcome = Outcome{};
        g_outcome.why = Why::NoRow;
        g_outcome.part = part;
        return;
    }
    g_outcome = Outcome{};
    g_outcome.cut = true;
    g_outcome.part = part;
    g_outcome.side = pick.side;
    g_outcome.what = part == Part::Head ? "the head off by the game's head row (it flies)"
                     : part == Part::Arm ? "the arm off by the game's own row (its arm cut)"
                                         : "a part off by the game's row";
    MarkCut(b.target, part, pick.side);
    g_pieces[g_piecesNext] = now;
    g_piecesNext = (g_piecesNext + 1) % 32;
    KeepPiece(b.target, piece, row.pieceKind, now);  // what is stuck in it follows it (StuckFollow.h)
    // The push: along the blade.
    char pushed[200];
    alignas(16) float velocity[4] = {};
    float speed = Push(c, b.move, velocity);
    // A corpse's piece goes on with his ragdoll's motion there (RagdollAlive.h).
    if (b.corpse) {
        for (int k = 0; k < 3; ++k) velocity[k] += std::isfinite(b.carry[k]) ? b.carry[k] : 0.0f;
        speed = std::sqrt(velocity[0] * velocity[0] + velocity[1] * velocity[1] + velocity[2] * velocity[2]);
    }
    uintptr_t vt = 0;
    const uintptr_t setter = piece ? PieceSetter(piece, &vt) : 0;
    if (!piece) {
        std::snprintf(pushed, sizeof(pushed), "no piece handed over (%s): the game's own push",
                      g_found.pieceHook ? "the hook saw none" : "the hook is not in");
    } else if (!setter) {
        std::snprintf(pushed, sizeof(pushed),
                      "piece %llX NOT a CDismemberFragment with the expected velocity setter: the "
                      "game's own push",
                      static_cast<unsigned long long>(piece));
    } else if (!(speed > 0.0f) || !CallVelocity(setter, piece, velocity)) {
        std::snprintf(pushed, sizeof(pushed), "piece %llX: %s: the game's own push",
                      static_cast<unsigned long long>(piece),
                      speed > 0.0f ? "its velocity setter FAULTED" : "`push` and `lift` are 0");
    } else {
        float back[3] = {};
        ReadValue(piece + kPieceVelocityAt, &back);
        int32_t despawn = 0;
        ReadValue(piece + kPieceDespawnAt, &despawn);
        std::snprintf(pushed, sizeof(pushed),
                      "piece %llX (vtable +0x%llX) pushed %.1f m/s (reads back %.0f %.0f %.0f "
                      "cm/s; despawn tick %d)",
                      static_cast<unsigned long long>(piece),
                      static_cast<unsigned long long>(vt > g_base ? vt - g_base : 0),
                      speed / 100.0f, back[0], back[1], back[2], despawn);
    }
    char blood[160];
    Bleed(p, rows, c, v.bloodOption, blood, sizeof(blood));
    char across[48];
    if (p.acrossKnown) {
        std::snprintf(across, sizeof(across), "across %.0f deg", p.across);
    } else {
        std::snprintf(across, sizeof(across), "across not known");
    }
    char partName[40];
    std::snprintf(partName, sizeof(partName), "%s%s", SideName(pick.side), PartName(part));
    for (char* ch = partName; *ch; ++ch) *ch = static_cast<char>(std::toupper(*ch));
    char list[400];
    RowList(rows, list, sizeof(list));
    if (part == Part::Head) {
        g_lastHeadMs = now;
        // 2026-12-16 16:04 (the owner: "doesn't leave a stump and doesn't delete the original head,
        // but does have an extra flying head"): the row's piece is the row's own head model (the
        // leader's head and helmet), and the row hides the groups it names, not the ones this man
        // shows. So his own shown head, hair and gear groups (by name, HeadGroups.h) are hidden
        // here and his neck stump shown, as the mod's own head does: the piece flies, his
        // shoulders are clean, never both.
        char own[200];
        OwnHeadAfterRow(b.target, rows, own, sizeof(own));
        char neckBlood[480];
        decap::Bleed(DecapCut(p, rows), c.fly, false, v.bloodOption, neckBlood, sizeof(neckBlood));
        tsv::heapwatch::Event("decap: the game's head row taken (neck kill)");
        Log("%s: HEAD off %llX (%s) by swing %u%s [path: the game's head row]: a neck kill TAKEN by the game's "
            "head row (%s; its piece flies with the row's head and helmet): row %d %016llX, piece kind %d (%s; "
            "collider entry %d / joint %d, neck joint %d, %.1f cm from the neck's line, %s), slot %d (%s); %s; %s",
            kName, static_cast<unsigned long long>(b.target),
            b.archetype ? b.archetype : "unknown", b.swing,
            p.ride ? " in the game's finisher" : "", b.via, pick.index,
            static_cast<unsigned long long>(row.key), row.pieceKind, HowName(pick.how),
            p.collider, p.joint, p.neckJoint, p.neckDistance, p.by, slot,
            sp.setup ? "set up by the mod" : "armed by the game", own, neckBlood);
    }
    Log("%s: %llX %s cut by swing %u (%s; power %.2f, %s%s%s; struck %s%s %s at %.0f cm): row %d "
        "%016llX, piece kind %d (%s) slot %d, %s; %s; his rows %s. If what fell is not his %s, "
        "name the row in dismember.txt (`row %016llX <part>`)",
        kName, static_cast<unsigned long long>(b.target), partName, b.swing, b.via, b.power, across,
        p.bone ? ", the " : "", p.bone ? p.bone : "", SideName(p.side), PartName(p.part),
        p.bone ? "(bone)" : "(by height)", b.height, pick.index,
        static_cast<unsigned long long>(row.key), row.pieceKind, HowName(pick.how), slot, pushed,
        blood, list, PartName(part), static_cast<unsigned long long>(row.key));
}

// mushin-dismember: Mushin's one line per kill: what came off, or why not.
void MushinLine(const Pending& p, bool fellBack) {
    if (!p.mushin) return;
    const Blow& b = p.blow;
    char got[200];
    if (g_outcome.cut) {
        std::snprintf(got, sizeof(got), "CUT %s%s: %s", SideName(g_outcome.side),
                      PartName(g_outcome.part), g_outcome.what);
    } else {
        std::snprintf(got, sizeof(got), "NOTHING came off (%s%s): %s", SideName(p.side),
                      PartName(p.part), WhyText(g_outcome.why));
    }
    Log("mushin-dismember: kill %llX (%s) by swing %u (%s): %s; aimed %s%s (%s), struck %s at %.0f "
        "cm, %.1f cm from the nearest arm%s",
        static_cast<unsigned long long>(b.target), b.archetype ? b.archetype : "unknown", b.swing,
        b.via, got, SideName(p.side), PartName(fellBack ? Part::Arm : p.part),
        p.aim ? p.aim : "?", PartName(p.struck), b.height, p.armDistance,
        fellBack ? "; the arm was refused, so the HEAD was tried" : "");
}

void Cut(Pending& p, uint64_t now) {
    g_outcome = Outcome{};
    g_outcome.why = Why::NoRow;
    CutPart(p, now);
    // mushin-dismember: an arm the game would not cut: the head instead.
    bool fellBack = false;
    if (p.mushin && !g_outcome.cut && p.part == Part::Arm && MushinFallsBack(g_outcome.why) &&
        Current().head) {
        const Side side = p.side;
        p.part = Part::Head;
        p.side = Side::Any;
        p.bone = nullptr;
        p.joint = p.headJoint;
        p.by = "Mushin: the arm refused, the head";
        CutPart(p, now);
        p.side = side;
        fellBack = true;
    }
    MushinLine(p, fellBack);
}

}  // namespace

void Install(uintptr_t base) {
    g_base = base;
    uint32_t textBegin = 0, textSize = 0, image = 0;
    if (!base || !ImageText(base, &textBegin, &textSize, &image)) {
        Log("%s: NOT found (the game's .text not read): no cuts", kName);
        return;
    }
    const auto fetch = [&](uint32_t rva, size_t size) -> const uint8_t* {
        // Code in .text, and the option's name in .rdata: anywhere in the image.
        if (static_cast<uint64_t>(rva) + size > image) return nullptr;
        return reinterpret_cast<const uint8_t*>(base + rva);
    };
    const auto find = [&](const char* pattern) -> uint32_t {
        sigs::Pattern p;
        size_t where[2] = {};
        const size_t n = sigs::Parse(pattern, p)
                             ? sigs::FindAll(reinterpret_cast<const uint8_t*>(base + textBegin),
                                             textSize, p, where, 1)
                             : 0;
        return n == 1 ? textBegin + static_cast<uint32_t>(where[0]) : 0;
    };
    Found f = Locate(fetch, find);
    if (f.bloodOption >= image) f.bloodOption = 0;
    g_found = f;
    const auto said = [](uint32_t at, const Piece& p) {
        Log("%s: %s %s (+0x%X%s)", kName, p.name, at ? "found" : "NOT found", at ? at : p.rva,
            at && at != p.rva ? ", by its signature" : "");
    };
    said(f.setup, kSetup);
    said(f.dismember, kDismember);
    said(f.groups, kGroups);
    said(f.drop, kDrop);
    said(f.bloodLevel, kBloodLevel);
    said(f.bloodAt, kBloodAt);
    Log("%s: the Blood option %s (+0x%X, saved as \"%s\" by +0x%X)", kName,
        f.bloodOption ? "found" : "NOT found: no cut unless ignore_blood_option",
        f.bloodOption ? f.bloodOption : kBloodOptionByte, kBloodOptionName, kBloodOption.rva);
    if (f.pieceHook) {
        g_pieceHook = safetyhook::create_mid(reinterpret_cast<void*>(base + f.pieceHook),
                                             &OnPieceMade);
    }
    if (f.setup && std::memcmp(reinterpret_cast<const void*>(base + f.setup + kSetupStoreAt), kSetupStore,
                               sizeof(kSetupStore)) == 0) {
        g_setupHook = safetyhook::create_mid(reinterpret_cast<void*>(base + f.setup + kSetupStoreAt), &OnSetup);
    }
    Log("%s: the game's own calls for a head are %s (+0x%X; the beheading, KatanaFinish.h)", kName,
        g_setupHook ? "watched" : "NOT watched (its bytes differ): the mod takes the head a little after death",
        f.setup ? f.setup + kSetupStoreAt : 0);
    Log("%s: the group workers %s (from DISMEMBER's calls: is-removed +0x%X, remove +0x%X, add "
        "+0x%X)%s",
        kName, f.ownHead() ? "found" : "NOT found", f.isRemoved, f.removeGroup, f.addGroup,
        f.ownHead() ? "" : ": no head of the mod's own");
    Log("%s: the piece's hook %s (+0x%X, in DISMEMBER after +0x9D4D00)%s", kName,
        g_pieceHook ? "installed" : "NOT installed", f.pieceHook ? f.pieceHook : 0x68F6EEu,
        g_pieceHook ? "" : ": a cut piece keeps the game's own push");
    if (!f.cut()) {
        Log("%s: the game's dismemberment NOT found: no cuts (the probe still logs)", kName);
    }
    decap::Install(base);
    g_installed.store(true, std::memory_order_release);
}

void SetFile(bool exists, const std::string& text) {
    const Config next = exists ? Parse(text) : Config{};
    std::lock_guard guard(g_lock);
    if (g_said && next == g_config) {
        return;
    }
    g_said = true;
    g_config = next;
    char words[2048];
    DescribeConfig(next, words, sizeof(words));
    Log("%s: %s%s", kName, words, exists ? " (dismember.txt)" : " (no dismember.txt: the defaults)");
    char head[700];
    decap::Describe(next.fly, head, sizeof(head));
    Log("%s: the severed head: %s", kName, head);
    for (int i = 0; i < next.rowCount; ++i) {
        if (const RowEntry* known = Overruled(next.rows[i])) {
            Log("%s: dismember.txt's `row %016llX %s%s` is IGNORED: that row is his %s%s (built in, "
                "2026-12-10: the game's own finisher cuts it); remove the line",
                kName, static_cast<unsigned long long>(next.rows[i].key),
                SideName(next.rows[i].side), PartName(next.rows[i].part), SideName(known->side),
                PartName(known->part));
        }
    }
}

Config Current() {
    std::lock_guard guard(g_lock);
    return g_config;
}

void NoteHit(const Blow& blow) {
    sliceprobe::NoteHit(blow.target);  // slice.txt's probe marks the one Jin last hit
    if (!g_installed.load(std::memory_order_acquire) || !blow.target) {
        return;
    }
    const Config c = Current();
    if (!c.probe && !c.cut && !c.groups) {
        return;
    }
    Rows rows;
    const bool read = ReadRows(blow.target, &rows);
    Pending p;
    Struck st;
    Prepare(blow, rows, read, &p, &st);
    const int collider = p.collider;
    const int32_t entries = st.entries, joints = st.joints;
    const uintptr_t hashes = st.hashes;
    const bool rig = st.rig;
    if (c.groups && read) {
        ProbeGroups(blow.target, blow.archetype, rows);
    }
    if (c.probe && read) {
        ProbeClass(blow.target, blow.jin, rows);
        float jointD = NAN;
        const int joint = rig ? NearestJoint(blow.target, joints, blow.at, &jointD) : -1;
        char holders[160] = "";
        size_t used = 0;
        for (int i = 0; i < rows.count && used < sizeof(holders) - 24; ++i) {
            if (HoldsCollider(rows.row[i].info, collider)) {
                const int n = std::snprintf(holders + used, sizeof(holders) - used, "%s%d",
                                            used ? "," : "", i);
                used += n > 0 ? static_cast<size_t>(n) : 0;
            }
        }
        Log("%s: probe hit %llX by swing %u (%s): collider %llX = entry %d of %d%s%s; nearest "
            "joint %d (%016llX, %.1f cm); %s%s (%s) at %.0f cm; %s %.0f deg; power %.2f%s%s; %s",
            kName, static_cast<unsigned long long>(blow.target), blow.swing, blow.via,
            static_cast<unsigned long long>(blow.collider), collider, entries,
            collider < 0 ? " (NOT in his physics array)" : used ? ", in row(s) " : ", in no row",
            holders, joint, static_cast<unsigned long long>(JointHash(hashes, joints, joint)),
            jointD, SideName(p.side), PartName(p.part),
            p.by, blow.height, p.acrossKnown ? "across" : "across NOT known,", p.across,
            blow.power, blow.thrust ? ", a thrust" : "", blow.killed ? ", KILLS" : "",
            blow.archetype ? blow.archetype : "unknown");
    }
    if (!c.cut || !blow.killed) {
        return;
    }
    Swing s;
    s.killed = blow.killed;
    s.thrust = blow.thrust;
    s.power = blow.power;
    s.across = p.across;
    s.acrossKnown = p.acrossKnown;
    s.mushin = blow.mushin;
    if (const Why why = JudgeSwing(c, s, p.part); why != Why::Cut) {
        char more[96];
        std::snprintf(more, sizeof(more), " (power %.2f of %.2f, across %.0f deg of %.0f%s)",
                      blow.power, PowerFor(c, p.part), p.across, AcrossFor(c, p.part),
                      p.acrossKnown ? "" : ", not known");
        NotCut(p, why, more);
        return;
    }
    // mushin-dismember: every kill in Mushin's focus takes a part off: the nearest that comes off.
    if (blow.mushin && c.mushinAlways) {
        MushinBody body;
        for (int k = 0; k < 3; ++k) body.at[k] = blow.at[k];
        body.height = blow.height;
        body.struck = p.part;
        body.struckSide = p.side;
        int elbow[2] = {-1, -1};
        if (rig) {
            const ArmJoints arms = FindArms(hashes, joints);
            for (int side = 0; side < 2; ++side) {
                bool all = true;
                for (int k = 0; k < 3 && all; ++k) {
                    all = arms.joint[side][k] >= 0 &&
                          JointPlace(blow.target, joints, arms.joint[side][k], body.joint[side][k]);
                }
                body.arm[side] = all;
                elbow[side] = arms.joint[side][1];
            }
            const NeckJoints n = FindNeck(hashes, joints);
            p.headJoint = n.head;
        }
        if (read) {
            RowInfo infos[kMostRows];
            for (int i = 0; i < rows.count; ++i) infos[i] = rows.row[i].info;
            for (int side = 0; side < 2; ++side) {
                const RowPick arm = ChooseRow(c, infos, rows.count, Part::Arm,
                                              side == 0 ? Side::Left : Side::Right, -1);
                body.armRow[side] = arm.index >= 0 && arm.part == Part::Arm;
            }
        }
        const MushinAim aim = AimMushin(c, body);
        p.mushin = true;
        p.struck = p.part;
        p.aim = aim.why;
        p.armDistance = aim.armDistance;
        if (aim.part == Part::None) {
            NotCut(p, Why::PartOff, " (Mushin's aim)");
            MushinLine(p, false);
            return;
        }
        if (aim.part != p.part || aim.side != p.side) {
            p.bone = nullptr;
            p.by = "Mushin's aim";
        }
        p.part = aim.part;
        p.side = aim.side;
        if (aim.part == Part::Head && p.struck != Part::Head) p.joint = p.headJoint;
        if (aim.part == Part::Arm && p.struck != Part::Arm) {
            p.joint = elbow[aim.side == Side::Left ? 0 : 1];
        }
        p.waitMs = kRideWaitMs;  // the slowed world: his death may come later in real time
    }
    p.tick = GetTickCount64();
    p.live = true;
    Queue(p);
}

uint64_t GameAskedHead(uintptr_t person, uint64_t since, int* slot, bool* his) {
    const uint64_t at = g_headCallAt.load(std::memory_order_acquire);
    if (!at || at < since || g_headCallPerson.load(std::memory_order_relaxed) != person) return 0;
    *slot = g_headCallSlot.load(std::memory_order_relaxed);
    *his = false;
    Rows rows;
    if (ReadRows(person, &rows)) {
        for (int i = 0; i < rows.count; ++i) *his = *his || rows.row[i].info.key == kGameHeadRow;
    }
    return at;
}

bool NeckPoint(uintptr_t jin, uintptr_t person, float out[3], int* joint) {
    // Jin's neck joints' names (kBones' neck, 12 to 17), once per Jin; then each rig's own
    // joint of that name, once per definition (a few kept).
    constexpr int kNeckJoints[] = {13, 12, 14};
    static uintptr_t jinSeen = 0;
    static uint64_t names[3] = {};
    struct Known {
        uintptr_t def = 0;
        int joint = -1;
        int32_t count = 0;
    };
    static Known known[8];
    static int next = 0;
    *joint = -1;
    if (!jin || !person) {
        return false;
    }
    if (jin != jinSeen) {
        uintptr_t jinDef = 0, hashes = 0;
        int32_t count = 0;
        jinSeen = 0;
        for (uint64_t& n : names) n = 0;
        for (Known& k : known) k = Known{};
        if (!ReadValue(jin + kDefAt, &jinDef) || !Rig(jinDef, &count, &hashes)) {
            return false;
        }
        for (int i = 0; i < 3; ++i) names[i] = JointHash(hashes, count, kNeckJoints[i]);
        jinSeen = jin;
    }
    uintptr_t def = 0;
    if (!ReadValue(person + kDefAt, &def) || def < 0x10000) {
        return false;
    }
    const Known* found = nullptr;
    for (const Known& k : known) {
        if (k.def == def) {
            found = &k;
            break;
        }
    }
    if (!found) {
        Known k;
        k.def = def;
        uintptr_t hashes = 0;
        if (Rig(def, &k.count, &hashes)) {
            for (int i = 0; i < 3 && k.joint < 0; ++i) {
                if (!names[i]) continue;
                for (int j = 0; j < k.count; ++j) {
                    if (JointHash(hashes, k.count, j) == names[i]) {
                        k.joint = j;
                        break;
                    }
                }
            }
        }
        known[next] = k;
        found = &known[next];
        next = (next + 1) % 8;
    }
    if (found->joint < 0 || !JointPlace(person, found->count, found->joint, out)) {
        return false;
    }
    *joint = found->joint;
    return true;
}

bool Qualifies(const Blow& blow, char* text, size_t size) {
    const auto say = [&](const char* line) {
        if (text && size) std::snprintf(text, size, "%s", line);
    };
    if (!g_installed.load(std::memory_order_acquire) || !blow.target) {
        say("the game's dismemberment code is not in");
        return false;
    }
    const Config c = Current();
    Rows rows;
    const bool read = ReadRows(blow.target, &rows);
    Pending p;
    Struck st;
    Prepare(blow, rows, read, &p, &st);
    Swing s;
    s.killed = blow.killed;
    s.thrust = blow.thrust;
    s.power = blow.power;
    s.across = p.across;
    s.acrossKnown = p.acrossKnown;
    s.mushin = blow.mushin;
    int slot = -1;
    Victim v = VictimOf(blow, rows, read, GetTickCount64(), &slot);
    RowInfo infos[kMostRows];
    for (int i = 0; i < rows.count; ++i) infos[i] = rows.row[i].info;
    const RowPick pick = read ? ChooseRow(c, infos, rows.count, p.part, p.side, p.collider)
                              : RowPick{};
    SlotPick sp;
    ArmedRow(blow, rows, pick, &v, &sp);
    v.noSlot = pick.own;
    Why why = JudgeFinisherCut(c, s, v, p.part, pick);
    // The mod's own head: his head groups by name, shown now, and the game's group workers.
    OwnHead own;
    if (why == Why::Cut && pick.own) {
        own = PlanOwnHead(blow.target, rows);
        why = !g_found.ownHead()                 ? Why::CodeMissing
              : !own.read || own.unknown > 0     ? Why::NoHeadGroups
                                                 : JudgeOwnHead(own.plan, own.visible);
    }
    char list[400];
    RowList(rows, list, sizeof(list));
    // The row for the log: the game's, or the mod's own head.
    char rowText[160];
    if (pick.own) {
        std::snprintf(rowText, sizeof(rowText),
                      "the mod's own head: %d head group(s), %d shown, %d stump(s)",
                      own.plan.hideCount, own.visible, own.plan.stumpCount);
    } else if (pick.index >= 0) {
        std::snprintf(rowText, sizeof(rowText), "row %d %016llX, piece kind %d", pick.index,
                      static_cast<unsigned long long>(rows.row[pick.index].key),
                      rows.row[pick.index].pieceKind);
    } else {
        std::snprintf(rowText, sizeof(rowText), "no row");
    }
    const Part part = pick.part != Part::None && pick.part != Part::Body ? pick.part : p.part;
    // `finisher keep`: the finisher plays; a neck cut rides it and the head comes off at his
    // death (Step), a limb is the finisher's own.
    const bool ride = why == Why::Cut && c.keepFinisher && part == Part::Head;
    if (ride) {
        p.tick = GetTickCount64();
        p.live = true;
        p.ride = true;
        p.waitMs = kRideWaitMs;
        Queue(p);
    }
    if (text && size && why == Why::Cut && c.keepFinisher) {
        std::snprintf(text, size,
                      "%s (struck %s at %.0f cm, %s; power %.2f, across %.0f deg): %s (%s), slot "
                      "%d (%s)",
                      ride ? "the game's finisher plays, and his HEAD comes off when he dies in it"
                           : "a cut that qualifies, but the game's finisher is kept (`finisher "
                             "keep`): its own cut",
                      PartName(part), blow.height, p.by, blow.power, p.across, rowText,
                      HowName(pick.how), pick.own ? -1 : sp.slot,
                      pick.own ? "none: the game's group workers" : sp.setup ? "free" : "armed by the game");
        return false;
    }
    if (text && size) {
        if (why == Why::Cut) {
            std::snprintf(text, size,
                          "the cut takes his %s%s off (struck %s%s%s%s at %.0f cm, %s; power %.2f, "
                          "across %.0f deg): %s (%s)",
                          SideName(pick.side), PartName(part), SideName(p.side), PartName(p.part),
                          p.bone ? " at the " : "", p.bone ? p.bone : "", blow.height,
                          p.by, blow.power, p.across, rowText, HowName(pick.how));
        } else {
            std::snprintf(text, size,
                          "no cut: %s (struck %s%s%s%s at %.0f cm, %s; power %.2f, across %.0f "
                          "deg%s; his rows %s)",
                          WhyText(why), SideName(p.side), PartName(p.part), p.bone ? " at the " : "",
                          p.bone ? p.bone : "", blow.height, p.by,
                          blow.power, p.across, p.acrossKnown ? "" : ", not known",
                          read ? list : "not read");
        }
    }
    return why == Why::Cut && !c.keepFinisher;
}

void KageKubiCut(const Blow& blow) {
    Pending p;
    p.blow = blow;
    p.blow.kageKubi = false;  // this is its cut
    p.blow.killed = true;
    p.part = Part::Head;
    p.by = "Kage-Kubi's cut (a neck cut by definition)";
    if (!g_installed.load(std::memory_order_acquire) || !blow.target) {
        NotCut(p, Why::CodeMissing);
        return;
    }
    // His neck joints, for the blood's spot and the log (the cut itself needs none).
    Rows rows;
    if (ReadRows(blow.target, &rows)) {
        int32_t joints = 0;
        uintptr_t hashes = 0;
        if (Rig(rows.groups ? rows.groupDef : rows.def, &joints, &hashes)) {
            const NeckJoints n = FindNeck(hashes, joints);
            p.joint = n.head;
            p.neckJoint = n.neck;
            float head[3];
            if (n.head >= 0 && JointPlace(blow.target, joints, n.head, head)) {
                for (int k = 0; k < 3; ++k) p.blow.at[k] = head[k];
                p.neckDistance = 0.0f;
            }
        }
    }
    Cut(p, GetTickCount64());
}

int PiecesOf(uintptr_t person, CutOff* out, int most) {
    if (!person || !out || most <= 0) return 0;
    const uint64_t now = GetTickCount64();
    int n = 0;
    for (int k = 1; k <= kCutRecords && n < most; ++k) {
        const CutRecord& r = g_cutRecords[(g_cutRecordNext - k + kCutRecords) % kCutRecords];
        if (r.person != person || !r.piece || now - r.tick > kPieceLifeMs) continue;
        out[n].piece = r.piece;
        out[n].joint = r.joint;
        out[n].tick = r.tick;
        ++n;
    }
    return n;
}

int HeadOf(uintptr_t person) {
    if (!person) return 0;
    for (const CutRecord& r : g_cutRecords) {
        if (r.person == person && !r.piece && r.head) return r.head;
    }
    return 0;
}

bool PartOff(uintptr_t person, Part part) {
    return person && (WasCutPart(person, part, Side::Any) || (part == Part::Head && HeadOf(person) != 0));
}

void Step(uint64_t now) {
    for (Pending& p : g_pending) {
        if (!p.live) continue;
        float health = 1.0f;
        int32_t life = -1;
        const bool healthRead = ReadValue(p.blow.target + kHealth, &health);
        ReadValue(p.blow.target + kLifeState, &life);
        const bool noHealth = healthRead && !(health > 0.0f);
        // Dead, or out of health and not downed (a downed one may still die in the wait).
        if (life == kDead || (noHealth && life != kDowned)) {
            p.live = false;
            Cut(p, now);
        } else if (now - p.tick > p.waitMs) {
            p.live = false;
            char more[64];
            std::snprintf(more, sizeof(more), " (%.2f health, life state %d after %llu ms)",
                          health, life, static_cast<unsigned long long>(now - p.tick));
            NotCut(p, life == kDowned && noHealth ? Why::Downed : Why::Lived, more);
            MushinLine(p, false);
        }
    }
    // The flying heads (Decap.h): the write check, landings, the stumps' blood; any that will not
    // fly after all is hidden on his body.
    const Config c = Current();
    decap::fragment::Tune(c.fly);
    decap::Step(now);
    StepGamePieces(now);  // dismember (2026-12-14): the game's own pieces
    uintptr_t person = 0;
    char why[160];
    while (decap::NextHide(&person, why, sizeof(why))) HideAfterAll(person, why);
    uint16_t gearGroups[16];
    int gearCount = 0;
    while (decap::NextGroupHide(&person, gearGroups, &gearCount, 16, why, sizeof(why))) {
        HideGroupsAfterAll(person, gearGroups, gearCount, why);
    }
    StepCaps(c);  // after the heads hidden after all: those took their caps with them
}

// The feature table's row (docs/FEATURE-BASE.md P3): the hub's calls, unchanged, from the table.
namespace {

class TableRowFeature final : public feature::Feature {
public:
    std::string_view Name() const override { return "dismember"; }
    // dismember.txt: the game's dismemberment and the piece's hook.
    bool Install(const feature::InstallCtx& c) override {
        dismember::Install(c.base);
        return true;
    }
    // The image's body block (P5): a killing cut waits for his death, then the part comes off.
    void OnBody(const feature::BodyCtx& c) override {
        g_ignore = c.ignore;  // the flying head's ground ray
        dismember::Step(c.tickMs);
    }
    // The control thread's reads of this feature's files (P7), at its points (Features.cpp
    // `.reads`), moved from the hub as they were.
    void ReadSwitch(const feature::SwitchView& v) override {
        // dismember.txt: on without it (the probe and the cut, following the game's Blood
        // option), `off` or `probe` in it, and its words tune it (Dismember.h).
        {
            switches::Stream file(v.Dir(), L"dismember.txt");
            const bool exists = static_cast<bool>(file);
            std::string text;
            if (exists) {
                text.assign(std::istreambuf_iterator<char>(file), std::istreambuf_iterator<char>());
                if (text.size() > 4096) {
                    text.resize(4096);
                }
            }
            dismember::SetFile(exists, text);
        }
    }
};
TableRowFeature g_tableRow;

}  // namespace

feature::Feature& TableRow() { return g_tableRow; }

bool BloodOn() { return BloodOption() == 1; }
bool GoreOf(uintptr_t person, Gore* out, const char** why) {
    *out = Gore{};
    if (g_faulted || !g_found.ownHead()) return (*why = "the game's group workers cannot be used", false);
    Rows rows;
    std::vector<uint64_t> hashes;
    if (!ReadRows(person, &rows) || !rows.groups || !GroupHashes(rows, &hashes)) return (*why = "his groups are not read", false);
    NeckCaps keep;
    decap::fragment::CapGroup caps[2];
    FindCaps(person, rows, hashes, caps, &keep);
    const NeckCaps* neck = NeckCapsOf(person);
    *why = "no arm's gore cap was measured in his model";
    for (const int arm : {1, 0}) {  // the flying head takes the left one first
        const decap::fragment::CapGroup& cap = caps[arm];
        if (!cap.cap) continue;
        bool known = false;
        *why = "his arms' gore caps are in use";
        if (!cap.usable || (neck && neck->shown[arm]) || !Removed(person, cap.group, &known) || !known) continue;
        out->group = cap.group;
        out->part[0] = cap.mesh[0];
        out->part[1] = cap.mesh[1];
        out->right = arm == 1;
        *why = "";
        return true;
    }
    return false;
}
bool ShowGore(uintptr_t person, const Gore& gore, const char** why) {
    if (BloodOption() != 1) return (*why = "the game's Blood option is off", false);
    if (g_faulted || !g_found.ownHead()) return (*why = "the game's group workers cannot be used", false);
    Rows rows;
    bool known = false;
    if (gore.group < 0 || !ReadRows(person, &rows) || !rows.groups || gore.group >= rows.groupCount) return (*why = "his groups are not read", false);
    if (!Removed(person, gore.group, &known) || !known) return (*why = "his arm's gore cap is in use", false);
    if (!CallGroupWorker(g_found.addGroup, person, rows.records + static_cast<uintptr_t>(gore.group) * kGroupSize)) {
        g_faulted = true;
        return (*why = "the game's group worker FAULTED: no more dismemberment until the game restarts", false);
    }
    *why = "";
    return true;
}

}  // namespace tsv::dismember
