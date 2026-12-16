#include "game/GrassTouchGame.h"

#include <windows.h>

#include <atomic>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <fstream>
#include <iterator>
#include <mutex>
#include <string>

#include "common/Log.h"
#include "feature/Feature.h"
#include "game/EffectCatalogue.h"
#include "game/PsysKindList.h"
#include "game/PsysLookupGame.h"

namespace tsv::grasstouch {
namespace {

// --- The game's places (build v1053.9.1110.1020) --------------------------------------------------

constexpr uintptr_t kLocalHero = 0x34DBC30;  // Jin (StandoffWatch.h)
constexpr uintptr_t kPalette = 0x278;        // world joints: joint i at entry i + 1 (DeathProbe.h)
constexpr uintptr_t kPaletteStride = 0x40;

struct Code {
    uintptr_t offset;
    uint8_t bytes[32];
    size_t size;
};

// The particle systems (psys), as EFFECT-CATALOGUE-2026-12-08.md found them and Chi-Homura starts
// them: a resource of kind 0x3C8 in a prefab table, by its name hash. TRIGGER_PSYS (+0xCEFC60)
// does +0x58DA70 (the search, the kind checked at +0x58DA86), then TriggerPsys(psys, entity)
// (+0x747E30): the psys instanced as the entity's child and started. StopPsys(psys, mode, fade)
// is +0x74DC30; the instance is counted at +8 and released by +0x7E0560 at 0.
constexpr Code kPsysTrigger{0x747E30,
                            {0x48, 0x89, 0x5C, 0x24, 0x08, 0x57, 0x48, 0x83, 0xEC, 0x20, 0x4C,
                             0x8B, 0xC2, 0x45, 0x33, 0xC9, 0x48, 0x8B, 0x52},
                            19};
constexpr Code kPsysKindCheck{0x58DA86, {0x8B, 0x50, 0x10, 0x81, 0xC2, 0x38, 0xFC, 0xFF, 0xFF}, 9};
constexpr Code kPsysStop{0x74DC30,
                         {0x48, 0x89, 0x5C, 0x24, 0x18, 0x55, 0x57, 0x41, 0x56, 0x48, 0x83, 0xEC,
                          0x40, 0x48, 0x8B, 0x01},
                         16};
constexpr Code kRelease{0x7E0560,
                        {0x48, 0x85, 0xC9, 0x74, 0x0C, 0x48, 0x8B, 0x01, 0xBA, 0x01, 0x00, 0x00,
                         0x00, 0x48, 0xFF, 0x60},
                        16};

// Placing an instance (docs/GRASS-TOUCH.md). A psys instance (constructor +0x73D030, vtable
// +0x1148088) is a transform node (+0x939080): +0x38 its parent, +0xF0 the parent's joint
// (-1: the parent's own matrix), +0xF4 attached, +0x100 scale, +0x110 rotation (a quaternion),
// +0x120 place, all local to that joint. Its world place is worked out on each read
// (+0x93FE50: palette [parent+0x278] entry joint + 1, times the local place), so it follows the
// joint every frame. Its vtable +0x160 (+0x93FD30) tells a started system its place changed.
// Checked: the constructor's vtable store, the world read's field offsets, and the notify.
constexpr Code kPsysVtableStore{0x73D053, {0x48, 0x8D, 0x05, 0x2E, 0xB0, 0xA0, 0x00, 0x48, 0x89, 0x07},
                                10};
constexpr uintptr_t kPsysVtable = 0x1148088;  // 0x73D05A + 0xA0B02E
constexpr Code kWorldRead{0x93FEDB,
                          {0x48, 0x8B, 0x4B, 0x38, 0x48, 0x85, 0xC9, 0x74, 0x5D, 0x80, 0xBB,
                           0xF4, 0x00, 0x00, 0x00, 0x00, 0x74, 0x54, 0x0F, 0x10, 0x8B, 0x20,
                           0x01, 0x00, 0x00, 0x48, 0x63, 0x83, 0xF0, 0x00, 0x00, 0x00},
                          32};
constexpr Code kNotify{0x93FD30,
                       {0xF6, 0x81, 0xE2, 0x00, 0x00, 0x00, 0x04, 0x74, 0x0A, 0x48, 0x8B, 0x01, 0x48,
                        0xFF, 0xA0, 0x58, 0x01, 0x00, 0x00, 0xC3},
                       20};
constexpr uintptr_t kVtNotify = 0x160;

// Every loaded psys (PsysKindList.h): the game's own walk of the scene's psys list (+0x74DB1D:
// mov edx, 0x3C8; lea rcx, [rip -> +0x1ED1FD0]; call +0x85F2C0; mov rax, [rax]; lea rbx,
// [rax + 0x20]), the list's place in the scene (+0x85F2C0: kind * 16 + 0x12078), and a psys's
// live instances (+0x747BD5: count [res + 0x98], handles [res + 0x90]). The scene's address and
// the call are in the first check's bytes, so another build fails it.
constexpr Code kKindWalk{0x74DB1D,
                         {0xBA, 0xC8, 0x03, 0x00, 0x00, 0x48, 0x8D, 0x0D, 0xA7, 0x44, 0x78, 0x01,
                          0xE8, 0x92, 0x17, 0x11, 0x00, 0x48, 0x8B, 0x00, 0x48, 0x8D, 0x58, 0x20},
                         24};
constexpr Code kKindHead{0x85F2C0,
                         {0x48, 0x63, 0xC2, 0x48, 0xC1, 0xE0, 0x04, 0x48, 0x05, 0x78, 0x20, 0x01,
                          0x00, 0x48, 0x03, 0xC1, 0xC3},
                         17};
constexpr Code kInstanceArray{0x747BD5,
                              {0x39, 0x9A, 0x98, 0x00, 0x00, 0x00, 0x7E, 0x39, 0x4C, 0x8B, 0xC3,
                               0x48, 0x8B, 0x82, 0x90, 0x00, 0x00, 0x00},
                              18};
constexpr int kMostInstancesRead = 64;  // a psys's instances looked at in the census
constexpr int kMostUnderJin = 16;       // census lines of psys under Jin
constexpr int kMostTop = 6;             // census lines of the most-instanced psys
constexpr int kJinDepth = 3;            // an instance's parents looked at for Jin
constexpr uintptr_t kNodeParent = 0x38, kNodeJoint = 0xF0, kNodeAttached = 0xF4,
                    kNodeRotation = 0x110, kNodePlace = 0x120;
// A node's children: [node+0x2C8] the first, each child's next at +0x40 (+0x9D6360).
constexpr uintptr_t kChildren = 0x2C8, kNextChild = 0x40;
constexpr int kMostChildren = 512;

// An object's prefab table: [[[object+0x28]+0x30]]; rows {hash, resource} (16 bytes, sorted
// signed) at [table+0x30], count [table+0x38]; a resource's kind at +0x10, its own name hash at
// +0x18 (the game writes it there when it makes one: +0x59F740, +0x6DAF78) [static].
constexpr uintptr_t kObjResource = 0x28, kResTables = 0x30, kTableRows = 0x30, kTableCount = 0x38,
                    kResKind = 0x10, kResHash = 0x18;
constexpr int32_t kTableMost = 1 << 16;
constexpr uintptr_t kHandleRefs = 0x8;
constexpr uintptr_t kPsysRunning = 0x150;  // the running system; 0 once it is over
constexpr int kMostAncestors = 6;

using PsysTriggerFn = uintptr_t (*)(uintptr_t psys, uintptr_t entity);
using PsysStopFn = void (*)(uintptr_t psys, int32_t mode, float fade);
using ReleaseFn = void (*)(uintptr_t handle);
using WeakFn = bool (*)(uintptr_t object);
using NotifyFn = void (*)(uintptr_t object);

constexpr uint64_t kTickMs = 100;        // the game's thread looks this often
constexpr uint64_t kAgainMs = 150;       // a psys that ended is started again this often
constexpr uint64_t kArmsRetryMs = 1000;  // the arms not read: tried again
constexpr uint64_t kFindRetryMs = 2000;  // no psys found: looked for again
constexpr uint64_t kProbeMs = 5000;      // `probe`: the shapes logged this often
constexpr int kMostSpawned = kMostEmitters;
constexpr int kMostListed = 48;          // `probe`: psys rows logged per table

// --- Guarded reads and calls (no C++ objects in the functions with __try) -------------------------

bool Read(uintptr_t address, void* out, size_t size) {
    if (address < 0x10000) return false;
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

bool Same(uintptr_t base, const Code& code) {
    uint8_t got[sizeof(code.bytes)] = {};
    return Read(base + code.offset, got, code.size) && std::memcmp(got, code.bytes, code.size) == 0;
}

// TriggerPsys(psys, entity) as TRIGGER_PSYS does, a count kept on the instance (`*kept` false
// when its kind keeps none: then it is not ours to stop). 0 on failure.
uintptr_t CallTrigger(uintptr_t base, uintptr_t psys, uintptr_t entity, bool* kept) {
    *kept = false;
    __try {
        const uintptr_t object =
            reinterpret_cast<PsysTriggerFn>(base + kPsysTrigger.offset)(psys, entity);
        if (!object) return 0;
        const uintptr_t vt = *reinterpret_cast<const uintptr_t*>(object);
        const WeakFn weak = *reinterpret_cast<const WeakFn*>(vt + 0x28);
        if (!weak(object)) {
            ++*reinterpret_cast<volatile int32_t*>(object + kHandleRefs);
            *kept = true;
        }
        return object;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return 0;
    }
}

// The instance put on `joint` of its parent at `place` (cm, in that joint's frame), upright in
// it, and the running system told. Only on the psys class this was read from.
bool Place(uintptr_t base, uintptr_t object, int32_t joint, const float place[4]) {
    __try {
        const uintptr_t vt = *reinterpret_cast<const uintptr_t*>(object);
        if (vt != base + kPsysVtable) return false;
        *reinterpret_cast<int32_t*>(object + kNodeJoint) = joint;
        *reinterpret_cast<uint8_t*>(object + kNodeAttached) = 1;
        float* rot = reinterpret_cast<float*>(object + kNodeRotation);
        rot[0] = 0.0f;
        rot[1] = 0.0f;
        rot[2] = 0.0f;
        rot[3] = 1.0f;
        std::memcpy(reinterpret_cast<void*>(object + kNodePlace), place, sizeof(float) * 4);
        const uintptr_t notify = *reinterpret_cast<const uintptr_t*>(vt + kVtNotify);
        if (notify == base + kNotify.offset) reinterpret_cast<NotifyFn>(notify)(object);
        return true;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
}

// A kept instance stopped (when `stop`) and its count given back.
bool LetPsys(uintptr_t base, uintptr_t object, bool stop) {
    if (!object) return false;
    __try {
        if (stop) reinterpret_cast<PsysStopFn>(base + kPsysStop.offset)(object, 0, 0.0f);
        volatile int32_t* refs = reinterpret_cast<volatile int32_t*>(object + kHandleRefs);
        if (--*refs == 0) reinterpret_cast<ReleaseFn>(base + kRelease.offset)(object);
        return true;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
}

bool PsysRuns(uintptr_t object) {
    uintptr_t running = 0;
    return ReadValue(object + kPsysRunning, &running) && running != 0;
}

// --- Finding the psys -------------------------------------------------------------------------------

uintptr_t PrefabTable(uintptr_t object) {
    uintptr_t res = 0, tables = 0, table = 0;
    return object && ReadValue(object + kObjResource, &res) && ReadValue(res + kResTables, &tables) &&
                   ReadValue(tables, &table) && table >= 0x10000
               ? table
               : 0;
}

bool TableRows(uintptr_t table, uintptr_t* rows, int32_t* count) {
    return table && ReadValue(table + kTableRows, rows) && ReadValue(table + kTableCount, count) &&
           *rows >= 0x10000 && *count > 0 && *count <= kTableMost;
}

bool IsPsysResource(uintptr_t res) {
    int32_t kind = 0;
    return res >= 0x10000 && ReadValue(res + kResKind, &kind) && fxcat::IsPsys(kind);
}

// The psys named `hash` in `table`, or 0: PsysLookupGame's search (a row's second word is a
// holder whose first word is the resource: the fix of 2026-12-08). Read only.
using psyslookup::PsysIn;

// --- State ----------------------------------------------------------------------------------------

std::atomic<uintptr_t> g_base{0};
std::atomic<int> g_ready{-1};  // -1 not checked, 0 other bytes, 1 found
std::atomic<int> g_kinds{-1};  // the scene's psys list: -1 not checked, 0 other bytes, 1 found

std::mutex g_lock;
Settings g_settings;
uint64_t g_settingsRev = 0;  // bumped by SetSettings

// The game's thread only.
struct Spawned {
    uintptr_t psys = 0;    // the resource
    uintptr_t object = 0;  // the instance (counted when `kept`)
    bool kept = false;
    int32_t joint = kRootJoint;
    float place[4] = {};
    int part = kBody;
    uint64_t lastStart = 0;
    bool alone = false;  // started without a count: the game's, left alone
    bool held = false;   // an arm point held at the body while its arm is raised
};
Spawned g_spawned[kMostSpawned];
int g_spawnedCount = 0;
uintptr_t g_spawnedJin = 0;
uint64_t g_spawnedRev = ~0ull;
bool g_spawnedArms = false;  // the arms were placed (else tried again)
bool g_found = false;        // a psys was found for the last spawn
uint64_t g_foundHash = 0;    // the first psys found (for the 10 s line)
uint64_t g_lastTick = 0, g_lastArms = 0, g_lastFind = 0, g_lastProbe = 0;
uintptr_t g_listedJin = 0;  // `probe`: the psys listed for this Jin
uint64_t g_listedRev = ~0ull;
uintptr_t g_censusJin = 0;  // the census was logged for this Jin
uint64_t g_censusAt = 0;    // when; once more a minute later (the world loaded round him)
bool g_censusAgain = false;
constexpr uint64_t kCensusAgainMs = 60000;
// The arms' gate (StaysLow), by part; how often a part was raised or lowered in the window.
bool g_low[kPartCount] = {true, true, true, true, true};
int g_gateFlips = 0;
FedWindow g_window;
// The last walk of the scene's psys list, for the 10 s line when nothing was found.
int g_lastLoaded = -1;
psyskinds::Walked g_lastWalk = psyskinds::Walked::kEnd;

uintptr_t Jin(uintptr_t base) {
    uintptr_t jin = 0;
    return base && ReadValue(base + kLocalHero, &jin) && jin >= 0x10000 ? jin : 0;
}

bool JointMatrix(uintptr_t palette, int32_t joint, float m[16]) {
    if (joint < 0 || joint > kMostJoint) return false;
    if (!Read(palette + static_cast<uintptr_t>(joint + 1) * kPaletteStride, m, sizeof(float) * 16)) {
        return false;
    }
    for (int i = 0; i < 16; ++i) {
        if (!std::isfinite(m[i])) return false;
    }
    return true;
}

V3 Translation(const float m[16]) { return {m[12], m[13], m[14]}; }

// The arms' joints from the palette; the fingertip 2 cm past the middle finger's last joint,
// along the hand.
ArmJoints ReadArms(uintptr_t jin, uintptr_t* paletteOut) {
    ArmJoints j;
    uintptr_t palette = 0;
    if (!ReadValue(jin + kPalette, &palette) || palette < 0x10000) return j;
    *paletteOut = palette;
    for (int side = 0; side < 2; ++side) {
        float e[16], w[16], t[16];
        if (!JointMatrix(palette, kForearm[side], e) || !JointMatrix(palette, kWrist[side], w) ||
            !JointMatrix(palette, kMiddleTip[side], t)) {
            continue;
        }
        j.elbow[side] = Translation(e);
        j.wrist[side] = Translation(w);
        const V3 last = Translation(t);
        const V3 along = Sub(last, j.wrist[side]);
        const float len = Length(along);
        j.tip[side] = len > 1e-3f ? Add(last, Mul(along, kTipBeyond / len)) : last;
        j.known[side] = true;
    }
    return j;
}

// The emitters of the shapes the settings ask for. The arms' points get their place in the
// frame of the joint they hang on. Returns the count.
int BuildEmitters(const Settings& s, uintptr_t jin, Emitter* out, int room, bool* arms,
                  Capsule* shapes, int* shapeCount) {
    int n = 0;
    *arms = false;
    *shapeCount = 0;
    if (s.body) {
        const Capsule body = BodyCapsule(s.bodyRadius);
        shapes[(*shapeCount)++] = body;
        n = PlaceCapsule(body, s.strength, out, n, room);
    }
    if (s.hands) {
        uintptr_t palette = 0;
        const ArmJoints j = ReadArms(jin, &palette);
        Capsule caps[4];
        const int count = ArmCapsules(j, s.handRadius, caps, 4);
        for (int c = 0; c < count; ++c) {
            float m[16];
            if (!JointMatrix(palette, caps[c].joint, m)) continue;
            const int from = n;
            n = PlaceCapsule(caps[c], s.strength, out, n, room);
            bool good = true;
            for (int i = from; i < n; ++i) good = good && WorldToLocal(m, out[i].at, &out[i].local);
            if (!good) {
                n = from;  // a joint's frame not usable: that capsule left out
                continue;
            }
            shapes[(*shapeCount)++] = caps[c];
        }
        *arms = count > 0;
    }
    return n;
}

// Whether `object` is one of ours.
bool Ours(uintptr_t object) {
    for (int i = 0; i < g_spawnedCount; ++i) {
        if (g_spawned[i].object == object) return true;
    }
    return false;
}

// Where to look, in order: Jin's own prefab table, then his parents' (up to six).
int Tables(uintptr_t jin, uintptr_t* out, uintptr_t* owners, int room) {
    int n = 0;
    uintptr_t at = jin;
    for (int k = 0; at && k <= kMostAncestors && n < room; ++k) {
        const uintptr_t t = PrefabTable(at);
        bool seen = false;
        for (int i = 0; i < n; ++i) seen = seen || out[i] == t;
        if (t && !seen) {
            owners[n] = at;
            out[n++] = t;
        }
        uintptr_t parent = 0;
        if (!ReadValue(at + kNodeParent, &parent) || parent < 0x10000 || parent == at) break;
        at = parent;
    }
    return n;
}

// The psys `hash`: PsysLookupGame's search (Jin's table and his parents', his things' tables,
// then a live psys under him whose own hash (+0x18) it is, ours left out). `where` says which.
uintptr_t FindPsys(uintptr_t jin, uint64_t hash, char* where, size_t whereSize) {
    psyslookup::Found f;
    const uintptr_t res = psyslookup::Find(jin, 0, false, hash, &f, &Ours);
    psyslookup::Describe(f, where, whereSize);
    return res;
}

const char* DefaultName(uint64_t hash) {
    for (int i = 0; i < kDefaultNameCount; ++i) {
        if (fxcat::NameHash(kDefaultNames[i]) == hash) return kDefaultNames[i];
    }
    return "named in grass_touch.txt";
}

// A name for the census: a default's, the catalogue's, or none.
const char* AnyName(uint64_t hash) {
    for (int i = 0; i < kDefaultNameCount; ++i) {
        if (fxcat::NameHash(kDefaultNames[i]) == hash) return kDefaultNames[i];
    }
    const char* name = fxcat::NameOf(hash);
    return name ? name : "no name known";
}

// --- Every loaded psys: the scene's list (PsysKindList.h) ------------------------------------------

bool ReadWord(uint64_t address, uint64_t* out) {
    return ReadValue(static_cast<uintptr_t>(address), out);
}

uint64_t PsysListHead(uintptr_t base) {
    return static_cast<uint64_t>(psyskinds::ListHead(base, psyskinds::kPsysKind));
}

// `res` when it is a psys resource (its kind 0x3C8), with its own name hash.
bool LoadedPsys(uintptr_t res, uint64_t* own) {
    int32_t kind = 0;
    return ReadValue(res + psyskinds::kKind, &kind) && kind == psyskinds::kPsysKind &&
           ReadValue(res + psyskinds::kOwnHash, own);
}

// Each of `hashes` among every loaded psys, in one walk: `out[k]` the resource, 0 when it is not
// loaded. Returns how many were found.
int FindLoaded(uintptr_t base, const uint64_t* hashes, int n, uintptr_t* out) {
    for (int k = 0; k < n; ++k) out[k] = 0;
    if (g_kinds.load(std::memory_order_relaxed) != 1 || n <= 0) return 0;
    int found = 0, walked = 0;
    const psyskinds::Walked how = psyskinds::Walk(
        PsysListHead(base), ReadWord,
        [&](uint64_t r) {
            uint64_t own = 0;
            if (!LoadedPsys(static_cast<uintptr_t>(r), &own)) return true;
            for (int k = 0; k < n; ++k) {
                if (!out[k] && hashes[k] == own) {
                    out[k] = static_cast<uintptr_t>(r);
                    ++found;
                }
            }
            return found < n;
        },
        psyskinds::kMostLoaded, &walked);
    g_lastLoaded = walked;
    g_lastWalk = how;
    return found;
}

// The psys instance a handle holds, when it is of the psys class this was read from.
uintptr_t InstanceAt(uintptr_t base, uintptr_t handles, int32_t i) {
    uintptr_t handle = 0, instance = 0, vt = 0;
    if (!ReadValue(handles + static_cast<uintptr_t>(i) * 8, &handle) || handle < 0x10000 ||
        !ReadValue(handle, &instance) || instance < 0x10000) {
        return 0;
    }
    return ReadValue(instance, &vt) && vt == base + kPsysVtable ? instance : 0;
}

// How many parents up `instance` hangs under Jin (1: his own child), 0 when not under him.
int UnderJin(uintptr_t instance, uintptr_t jin) {
    uintptr_t at = instance;
    for (int depth = 1; depth <= kJinDepth; ++depth) {
        uintptr_t parent = 0;
        if (!ReadValue(at + kNodeParent, &parent) || parent < 0x10000 || parent == at) return 0;
        if (parent == jin) return depth;
        at = parent;
    }
    return 0;
}

// The census: every loaded psys, the ones with live instances, the ones running under Jin (the
// game's own bend round Jin is one of them when it is a psys), and the most-instanced ones (a
// psys every character carries). Read only; logged once per Jin, and in `probe`.
void Census(uintptr_t base, uintptr_t jin, const char* why) {
    if (g_kinds.load(std::memory_order_relaxed) != 1) {
        Log("%s: census (%s): the scene's psys list NOT found (another build?): no census", kName, why);
        return;
    }
    int loaded = 0, live = 0, read = 0, under = 0, listed = 0, walked = 0;
    psyskinds::Ranked top[kMostTop];
    int topCount = 0;
    const psyskinds::Walked how = psyskinds::Walk(
        PsysListHead(base), ReadWord,
        [&](uint64_t r) {
            const uintptr_t res = static_cast<uintptr_t>(r);
            uint64_t own = 0;
            if (!LoadedPsys(res, &own)) return true;
            ++loaded;
            int32_t count = 0;
            uintptr_t handles = 0;
            if (!ReadValue(res + psyskinds::kInstanceCount, &count) || count <= 0 ||
                count > psyskinds::kMostInstances || !ReadValue(res + psyskinds::kInstances, &handles) ||
                handles < 0x10000) {
                return true;
            }
            ++live;
            psyskinds::Ranked rank;
            rank.hash = own;
            rank.res = r;
            rank.instances = count;
            topCount = psyskinds::KeepTop(top, topCount, kMostTop, rank);
            const int look = count < kMostInstancesRead ? count : kMostInstancesRead;
            int mine = 0, depth = 0;
            uintptr_t first = 0;
            for (int i = 0; i < look; ++i) {
                const uintptr_t instance = InstanceAt(base, handles, i);
                if (!instance || Ours(instance)) continue;
                ++read;
                const int d = UnderJin(instance, jin);
                if (!d) continue;
                if (!mine++) {
                    first = instance;
                    depth = d;
                }
            }
            if (!mine) return true;
            ++under;
            if (listed++ >= kMostUnderJin) return true;
            int32_t joint = -1;
            float place[4] = {};
            ReadValue(first + kNodeJoint, &joint);
            Read(first + kNodePlace, place, sizeof(place));
            Log("%s: census: psys %016llX (%s) runs under Jin: %d of its %d instance(s) (the first %s, "
                "joint %d, at (%.0f, %.0f, %.0f) cm, %s); resource %llX",
                kName, static_cast<unsigned long long>(own), AnyName(own), mine, count,
                depth == 1 ? "his own child" : "under one of his things", joint, place[0], place[1],
                place[2], PsysRuns(first) ? "running" : "not running", static_cast<unsigned long long>(res));
            return true;
        },
        psyskinds::kMostLoaded, &walked);
    for (int i = 0; i < topCount; ++i) {
        Log("%s: census: most instanced %d: psys %016llX (%s), %d instance(s); resource %llX", kName,
            i + 1, static_cast<unsigned long long>(top[i].hash), AnyName(top[i].hash), top[i].instances,
            static_cast<unsigned long long>(top[i].res));
    }
    Log("%s: census (%s): %d psys loaded (the scene's list: %d walked, %s), %d with live instances "
        "(%d instance(s) read), %d under Jin%s. The game's own bend round Jin, when it is a psys, is "
        "one of those under Jin: try one with `effect <hex>` in grass_touch.txt",
        kName, why, loaded, walked, psyskinds::WalkedName(how), live, read, under,
        listed > kMostUnderJin ? " (the first 16 listed)" : "");
}

// `probe`: every psys of the tables and every psys child under Jin, logged once per Jin.
void ListPsys(uintptr_t jin) {
    uintptr_t tables[kMostAncestors + 1] = {}, owners[kMostAncestors + 1] = {};
    const int n = Tables(jin, tables, owners, kMostAncestors + 1);
    Log("%s: probe: looking in %d prefab table(s) (Jin's, then his parents') and under Jin", kName,
        n);
    for (int t = 0; t < n; ++t) {
        uintptr_t rows = 0;
        int32_t count = 0;
        if (!TableRows(tables[t], &rows, &count)) continue;
        int psys = 0;
        for (int32_t i = 0; i < count; ++i) {
            uint64_t row[2] = {};
            if (!Read(rows + static_cast<uintptr_t>(i) * 16, row, sizeof(row))) break;
            row[1] = fxcat::RowResource(row[1], [](uint64_t a, uint64_t* out) {
                return ReadValue(static_cast<uintptr_t>(a), out);
            });  // the holder's first word is the resource
            if (!IsPsysResource(static_cast<uintptr_t>(row[1]))) continue;
            if (psys < kMostListed) {
                Log("%s: probe: psys %016llX (%s) in %s table (owner %llX), resource %llX", kName,
                    static_cast<unsigned long long>(row[0]), DefaultName(row[0]),
                    t == 0 ? "Jin's" : "a parent's", static_cast<unsigned long long>(owners[t]),
                    static_cast<unsigned long long>(row[1]));
            }
            ++psys;
        }
        Log("%s: probe: %s table (owner %llX): %d row(s), %d psys%s", kName,
            t == 0 ? "Jin's" : "a parent's", static_cast<unsigned long long>(owners[t]), count, psys,
            psys > kMostListed ? " (the first 48 listed)" : "");
    }
    uintptr_t child = 0;
    ReadValue(jin + kChildren, &child);
    int children = 0, psysChildren = 0;
    for (int k = 0; child >= 0x10000 && k < kMostChildren; ++k) {
        ++children;
        uintptr_t res = 0;
        if (!Ours(child) && ReadValue(child + kObjResource, &res) && IsPsysResource(res)) {
            uint64_t own = 0;
            int32_t joint = -1;
            float place[4] = {};
            ReadValue(res + kResHash, &own);
            ReadValue(child + kNodeJoint, &joint);
            Read(child + kNodePlace, place, sizeof(place));
            Log("%s: probe: psys child %llX of Jin: resource %llX, its hash %016llX (%s), joint %d, "
                "at (%.1f, %.1f, %.1f), %s",
                kName, static_cast<unsigned long long>(child), static_cast<unsigned long long>(res),
                static_cast<unsigned long long>(own), DefaultName(own), joint, place[0], place[1],
                place[2], PsysRuns(child) ? "running" : "not running");
            ++psysChildren;
        }
        if (!ReadValue(child + kNextChild, &child)) break;
    }
    Log("%s: probe: %d child(ren) under Jin, %d of them psys (ours left out)", kName, children,
        psysChildren);
}

void StopAll(uintptr_t base, const char* why) {
    int stopped = 0, alone = 0;
    for (int i = 0; i < g_spawnedCount; ++i) {
        if (g_spawned[i].kept && LetPsys(base, g_spawned[i].object, true)) ++stopped;
        if (g_spawned[i].alone) ++alone;
        g_spawned[i] = Spawned{};
    }
    if (g_spawnedCount) {
        Log("%s: %d particle system(s) stopped, %d without a count left to the game (%s)", kName,
            stopped, alone, why);
    }
    g_spawnedCount = 0;
    g_spawnedJin = 0;
    g_spawnedArms = false;
}

void LogShapes(const Settings& s, const Emitter* e, int n, const Capsule* shapes, int shapeCount,
               const char* why) {
    const Counts c = Count(e, n, shapeCount);
    Log("%s: %s: %d collider(s) as %d point(s): body %d (cylinder %.0f-%.0f cm up, radius %.0f), "
        "left forearm %d, left hand %d, right forearm %d, right hand %d (radius %.0f); strength %.2f",
        kName, why, c.capsules, c.total, c.part[kBody], kBodyBottom, kBodyTop, s.bodyRadius,
        c.part[kLeftForearm], c.part[kLeftHand], c.part[kRightForearm], c.part[kRightHand],
        s.handRadius, s.strength);
    for (int i = 0; i < shapeCount; ++i) {
        const Capsule& k = shapes[i];
        Log("%s:   %s on joint %d: (%.1f, %.1f, %.1f) -> (%.1f, %.1f, %.1f), %.1f cm long", kName,
            PartName(k.part), static_cast<int>(k.joint), k.a.x, k.a.y, k.a.z, k.b.x, k.b.y, k.b.z,
            Length(Sub(k.b, k.a)));
    }
}

// One point started: TriggerPsys on Jin, then the instance put on its joint at its place.
enum class Started { kNone, kUnplaced, kKept, kAlone };

// A started instance not placed: stopped at once (the same frame, so it is still alive), its
// count given back when it has one.
void Unplace(uintptr_t base, uintptr_t object, bool kept) {
    if (kept) {
        LetPsys(base, object, true);
        return;
    }
    __try {
        reinterpret_cast<PsysStopFn>(base + kPsysStop.offset)(object, 0, 0.0f);
    } __except (EXCEPTION_EXECUTE_HANDLER) {
    }
}

// Where a point goes now: its joint and place, or (an arm raised) held at the body.
bool PlaceNow(uintptr_t base, uintptr_t object, const Spawned& sp) {
    alignas(16) float place[4];
    std::memcpy(place, sp.held ? kHeldPlace : sp.place, sizeof(place));
    return Place(base, object, sp.held ? kRootJoint : sp.joint, place);
}

Started Start(uintptr_t base, uintptr_t jin, Spawned& sp, uint64_t now) {
    bool kept = false;
    const uintptr_t object = CallTrigger(base, sp.psys, jin, &kept);
    sp.lastStart = now;
    sp.object = 0;
    sp.kept = false;
    if (!object) return Started::kNone;
    if (!kept) sp.held = false;  // no count: never touched again, so placed on its joint
    if (!PlaceNow(base, object, sp)) {
        Unplace(base, object, kept);  // never left at the psys's own place
        return Started::kUnplaced;
    }
    if (!kept) {
        // Its kind keeps no count: the game owns it; started once and left alone (as Chi-Homura
        // does), never read again.
        sp.alone = true;
        return Started::kAlone;
    }
    sp.object = object;
    sp.kept = true;
    return Started::kKept;
}

void SpawnAll(uintptr_t base, uintptr_t jin, const Settings& s, uint64_t rev, uint64_t now) {
    // The psys: the named ones (each that is found), else the first default found.
    uintptr_t psys[kMostEffects] = {};
    uint64_t hashes[kMostEffects] = {};
    int found = 0;
    // A search that found nothing is logged once for this Jin and these settings, not each retry.
    const bool tell = jin != g_spawnedJin || rev != g_spawnedRev || g_found;
    const int tries = s.effects > 0 ? s.effects : kDefaultNameCount;
    // First every loaded psys by its own name (the scene's list: wherever it was loaded from),
    // then the old search (Jin's and his things' prefab tables, the global scan).
    uint64_t wanted[kMostEffects > kDefaultNameCount ? kMostEffects : kDefaultNameCount] = {};
    uintptr_t loaded[kMostEffects > kDefaultNameCount ? kMostEffects : kDefaultNameCount] = {};
    for (int k = 0; k < tries; ++k) {
        wanted[k] = s.effects > 0 ? s.effect[k] : fxcat::NameHash(kDefaultNames[k]);
    }
    FindLoaded(base, wanted, tries, loaded);
    for (int k = 0; k < tries && found < kMostEffects; ++k) {
        const uint64_t hash = wanted[k];
        char where[192] = {};
        uintptr_t res = loaded[k];
        if (res) {
            std::snprintf(where, sizeof(where), "the scene's list of loaded psys (resource %llX)",
                          static_cast<unsigned long long>(res));
        } else {
            res = FindPsys(jin, hash, where, sizeof(where));
        }
        if (res || tell) {
            Log("%s: displacement psys %016llX (%s): %s%s", kName,
                static_cast<unsigned long long>(hash),
                s.effects > 0 ? "named in grass_touch.txt" : kDefaultNames[k],
                res ? "found in " : "not found: ", where);
        }
        if (!res) continue;
        psys[found] = res;
        hashes[found] = hash;
        ++found;
        if (s.effects == 0) break;  // the defaults: the first found is enough
    }
    g_spawnedJin = jin;
    g_spawnedRev = rev;
    g_lastFind = now;
    g_found = found > 0;
    g_foundHash = found ? hashes[0] : 0;
    if (!found) {
        if (tell) {
            Log("%s: no displacement psys found: nothing fed (tried again every %.0f s); %s of the %d "
                "loaded psys (the scene's list, %s) has its name. `effect <hex|name>` in "
                "grass_touch.txt names one (the census lists those running under Jin)",
                kName, kFindRetryMs / 1000.0, g_kinds.load() == 1 ? "none" : "(list NOT read) none",
                g_lastLoaded, psyskinds::WalkedName(g_lastWalk));
        }
        if (tell && g_censusJin != jin) {
            g_censusJin = jin;
            g_censusAt = now;
            g_censusAgain = false;
            Census(base, jin, "no displacement psys found by name");
        }
        g_spawnedArms = true;
        return;
    }
    Emitter e[kMostEmitters];
    Capsule shapes[kPartCount];
    int shapeCount = 0;
    bool arms = false;
    const int room = kMostSpawned / found;
    const int n = BuildEmitters(s, jin, e, room, &arms, shapes, &shapeCount);
    g_spawnedCount = 0;
    int kept = 0, alone = 0, failed = 0, unplaced = 0;
    for (int k = 0; k < found; ++k) {
        for (int i = 0; i < n && g_spawnedCount < kMostSpawned; ++i) {
            Spawned& sp = g_spawned[g_spawnedCount];
            sp = Spawned{};
            sp.psys = psys[k];
            sp.joint = e[i].joint;
            sp.part = e[i].part;
            sp.held = sp.part != kBody && !g_low[sp.part];
            Pack(e[i], sp.place);
            const Started got = Start(base, jin, sp, now);
            if (got == Started::kNone || got == Started::kUnplaced) {
                ++(got == Started::kNone ? failed : unplaced);
                continue;
            }
            ++(got == Started::kKept ? kept : alone);
            ++g_spawnedCount;
        }
    }
    g_spawnedArms = !s.hands || arms;
    g_lastArms = now;
    LogShapes(s, e, n, shapes, shapeCount, "fed");
    char ids[kMostEffects * 20 + 4] = {};
    int at = 0;
    for (int k = 0; k < found && at < static_cast<int>(sizeof(ids)) - 20; ++k) {
        at += std::snprintf(ids + at, sizeof(ids) - static_cast<size_t>(at), "%s%016llX",
                            k ? ", " : "", static_cast<unsigned long long>(hashes[k]));
    }
    Log("%s: %d displacement psys instance(s) of %d psys [%s] on Jin, placed on their joints: %d "
        "counted (kept; an ended one started again every %.2f s), %d without a count (the "
        "game's, left alone); %d not started, %d not placed (stopped); %s; no pipelines touched",
        kName, g_spawnedCount, found, ids, kept, kAgainMs / 1000.0, alone, failed, unplaced,
        s.hands && !arms ? "the arms NOT read yet (tried again each second)" : "arms placed");
}

// The ground under Jin: his own matrix's height (palette entry 0).
bool GroundZ(uintptr_t palette, float* z) {
    float m[16];
    if (!Read(palette, m, sizeof(m)) || !std::isfinite(m[14])) return false;
    *z = m[14];
    return true;
}

// The arms only when low: each forearm and hand pushes while its lowest end is below `low`; a
// part that changes has its kept points moved, held at the body or back on their joints.
void Gate(uintptr_t base, uintptr_t jin, const Settings& s) {
    if (!s.hands) return;
    uintptr_t palette = 0;
    const ArmJoints j = ReadArms(jin, &palette);
    float ground = 0.0f;
    if (!palette || !GroundZ(palette, &ground)) return;  // not read: each part keeps its state
    Capsule caps[4];
    const int n = ArmCapsules(j, s.handRadius, caps, 4);
    for (int c = 0; c < n; ++c) {
        const int p = caps[c].part;
        const bool low = StaysLow(LowestAbove(caps[c], ground), g_low[p], s.low);
        if (low != g_low[p]) {
            g_low[p] = low;
            ++g_gateFlips;
        }
    }
    for (int i = 0; i < g_spawnedCount; ++i) {
        Spawned& sp = g_spawned[i];
        if (sp.part == kBody || !sp.kept || !sp.object) continue;
        const bool held = !g_low[sp.part];
        if (sp.held == held) continue;
        sp.held = held;
        PlaceNow(base, sp.object, sp);
    }
}

// This tick's points: on their joints and running, held at the body, or without a count.
FedTick CountFed() {
    FedTick t;
    for (int i = 0; i < g_spawnedCount; ++i) {
        const Spawned& sp = g_spawned[i];
        if (sp.alone) {
            ++t.unknown;
        } else if (sp.object && PsysRuns(sp.object)) {
            if (sp.held) {
                ++t.held;
            } else if (sp.part >= 0 && sp.part < kPartCount) {
                ++t.fed[sp.part];
            }
        }
    }
    return t;
}

// Every 10 s, one line: what was fed (or why nothing was).
void LogWindow(uint64_t now) {
    if (!Due(g_window, now)) return;
    const FedWindow& w = g_window;
    if (!g_found) {
        Log("%s: last 10 s: nothing fed: no displacement psys found by name (%d loaded psys searched, "
            "%s); the census lists the psys running under Jin",
            kName, g_lastLoaded, psyskinds::WalkedName(g_lastWalk));
    } else {
        Log("%s: last 10 s: %.1f point(s) fed on average (body %.1f, forearms %.1f, hands %.1f, %.1f "
            "without a count, assumed running), peak %d of %d placed; %.1f arm point(s) held at the "
            "body while raised; %d arm part(s) raised or lowered; %d ended instance(s) started again; "
            "psys %016llX",
            kName, FedPerTick(w), PerTick(w, w.fed[kBody]),
            PerTick(w, w.fed[kLeftForearm] + w.fed[kRightForearm]),
            PerTick(w, w.fed[kLeftHand] + w.fed[kRightHand]), PerTick(w, w.unknown), w.peak,
            g_spawnedCount, PerTick(w, w.held), g_gateFlips, w.restarts,
            static_cast<unsigned long long>(g_foundHash));
    }
    g_window = FedWindow{};
    g_gateFlips = 0;
}

}  // namespace

void Install(uintptr_t base) {
    g_base.store(base, std::memory_order_relaxed);
    const bool trigger = Same(base, kPsysTrigger), kind = Same(base, kPsysKindCheck),
               stop = Same(base, kPsysStop), release = Same(base, kRelease),
               vtable = Same(base, kPsysVtableStore), world = Same(base, kWorldRead),
               notify = Same(base, kNotify);
    const bool ready = trigger && kind && stop && release && vtable && world && notify;
    g_ready.store(ready ? 1 : 0);
    Log("%s: the game's particle systems %s (trigger +0x%llX %s, kind 0x%X check +0x%llX %s, stop "
        "+0x%llX %s, release +0x%llX %s, psys class +0x%llX %s, place fields +0x%llX %s, notify "
        "+0x%llX %s)",
        kName, ready ? "found: displacement psys can be placed on Jin's joints"
                     : "NOT found (another build?): off",
        static_cast<unsigned long long>(kPsysTrigger.offset), trigger ? "found" : "NOT found",
        fxcat::kPsysKind, static_cast<unsigned long long>(kPsysKindCheck.offset),
        kind ? "found" : "NOT found", static_cast<unsigned long long>(kPsysStop.offset),
        stop ? "found" : "NOT found", static_cast<unsigned long long>(kRelease.offset),
        release ? "found" : "NOT found", static_cast<unsigned long long>(kPsysVtableStore.offset),
        vtable ? "found" : "NOT found", static_cast<unsigned long long>(kWorldRead.offset),
        world ? "found" : "NOT found", static_cast<unsigned long long>(kNotify.offset),
        notify ? "found" : "NOT found");
    const bool walk = Same(base, kKindWalk), head = Same(base, kKindHead),
               instances = Same(base, kInstanceArray);
    const bool kinds = walk && head && instances;
    g_kinds.store(kinds ? 1 : 0);
    Log("%s: the scene's list of loaded psys %s (the game's walk +0x%llX %s, the list's place +0x%llX "
        "%s, a psys's instances +0x%llX %s)",
        kName, kinds ? "found: every loaded psys is searched by its own name"
                     : "NOT found (another build?): only Jin's prefab tables and the global scan searched",
        static_cast<unsigned long long>(kKindWalk.offset), walk ? "found" : "NOT found",
        static_cast<unsigned long long>(kKindHead.offset), head ? "found" : "NOT found",
        static_cast<unsigned long long>(kInstanceArray.offset), instances ? "found" : "NOT found");
}

void Remove() {
    std::lock_guard lock(g_lock);
    g_settings.on = false;
    ++g_settingsRev;
}

void SetSettings(bool exists, const std::string& text) {
    const Settings s = Parse(text, exists);
    bool changed = false;
    static bool told = false;
    {
        std::lock_guard lock(g_lock);
        const bool shapes = !SameShapes(g_settings, s);
        changed = shapes || !SameGate(g_settings, s) || g_settings.file != s.file;
        if (changed) {
            g_settings = s;
            if (shapes) ++g_settingsRev;  // a new spawn; the gate alone is read each tick
        }
    }
    if (told && !changed) return;
    told = true;
    char low[64];
    if (s.low > 0.0f) {
        std::snprintf(low, sizeof(low), "below %.0f cm above the ground", s.low);
    } else {
        std::snprintf(low, sizeof(low), "at any height (low off)");
    }
    Log("%s: grass_touch.txt %s: %s%s; body %s (radius %.0f cm), hands and forearms %s (radius "
        "%.0f cm, pushing %s), strength %.2f, %d displacement psys named%s",
        kName, exists ? "there" : "not there (on by default)", s.on ? "ON" : "off",
        s.probe ? " (PROBE: the shapes and the psys logged, nothing spawned)" : "",
        s.body ? "on" : "off", s.bodyRadius, s.hands ? "on" : "off", s.handRadius, low, s.strength,
        s.effects, s.effects ? "" : " (none: grass_displacement and the other defaults tried)");
}

void GameTick() {
    const uintptr_t base = g_base.load(std::memory_order_relaxed);
    if (!base || g_ready.load(std::memory_order_relaxed) != 1) return;
    const uint64_t now = GetTickCount64();
    if (now - g_lastTick < kTickMs) return;
    g_lastTick = now;
    Settings s;
    uint64_t rev = 0;
    {
        std::lock_guard lock(g_lock);
        s = g_settings;
        rev = g_settingsRev;
    }
    const uintptr_t jin = Jin(base);
    if (s.on && s.probe && jin) {
        if (jin != g_listedJin || rev != g_listedRev) {
            g_listedJin = jin;
            g_listedRev = rev;
            ListPsys(jin);
            Census(base, jin, "probe");
            const int tries = s.effects > 0 ? s.effects : kDefaultNameCount;
            for (int k = 0; k < tries; ++k) {
                const uint64_t hash = s.effects > 0 ? s.effect[k] : fxcat::NameHash(kDefaultNames[k]);
                char where[192] = {};
                const uintptr_t res = FindPsys(jin, hash, where, sizeof(where));
                Log("%s: probe: displacement psys %016llX (%s): %s%s", kName,
                    static_cast<unsigned long long>(hash),
                    s.effects > 0 ? "named in grass_touch.txt" : kDefaultNames[k],
                    res ? "found in " : "not found: ", where);
            }
        }
        if (now - g_lastProbe >= kProbeMs) {
            g_lastProbe = now;
            Emitter e[kMostEmitters];
            Capsule shapes[kPartCount];
            int shapeCount = 0;
            bool arms = false;
            const int n = BuildEmitters(s, jin, e, kMostEmitters, &arms, shapes, &shapeCount);
            LogShapes(s, e, n, shapes, shapeCount, "probe (nothing spawned)");
        }
    }
    const bool want = s.on && !s.probe && jin != 0;
    if (!want) {
        if (g_spawnedCount) StopAll(base, !s.on ? "off" : s.probe ? "probe" : "Jin not there");
        g_spawnedJin = 0;
        g_window = FedWindow{};
        g_gateFlips = 0;
        return;
    }
    const bool armsAgain = !g_spawnedArms && now - g_lastArms >= kArmsRetryMs;
    const bool findAgain = !g_found && now - g_lastFind >= kFindRetryMs;
    if (jin != g_spawnedJin || rev != g_spawnedRev || armsAgain || findAgain) {
        if (g_spawnedCount) {
            StopAll(base, jin != g_spawnedJin ? "Jin changed"
                          : rev != g_spawnedRev ? "grass_touch.txt changed"
                                                : "the arms read at last");
        }
        SpawnAll(base, jin, s, rev, now);
        if (!g_found && g_censusJin == jin && !g_censusAgain && now - g_censusAt >= kCensusAgainMs) {
            g_censusAgain = true;
            Census(base, jin, "still none found by name, a minute later");
        }
    } else {
        // An instance whose system ended (a one-shot) is let go and started again.
        for (int i = 0; i < g_spawnedCount; ++i) {
            Spawned& sp = g_spawned[i];
            if (sp.alone || (sp.object && PsysRuns(sp.object))) continue;
            if (now - sp.lastStart < kAgainMs) continue;
            if (sp.object && sp.kept) LetPsys(base, sp.object, false);
            Start(base, jin, sp, now);
            ++g_window.restarts;
        }
    }
    Gate(base, jin, s);
    Add(g_window, CountFed(), now);
    LogWindow(now);
}

// The feature table's row (docs/FEATURE-BASE.md P4): the hub's calls, unchanged, from the table.
namespace {

class TableRowFeature final : public feature::Feature {
public:
    std::string_view Name() const override { return "grasstouch"; }
    // The displacement effects on Jin's body, forearms and hands.
    void OnBlend(const feature::BlendCtx&) override {
        grasstouch::GameTick();
    }
    // The same particle code, checked and logged.
    bool Install(const feature::InstallCtx& c) override {
        grasstouch::Install(c.base);
        return true;
    }
    void Remove() override {
        grasstouch::Remove();
    }
    // The control thread's reads of this feature's files (P7), at its points (Features.cpp
    // `.reads`), moved from the hub as they were.
    void ReadSwitch(const feature::SwitchView& v) override {
        // grass_touch.txt: Jin's body, forearms and hands push the grass and the bushes aside
        // through the game's displacement map (GrassTouchGame.h, docs/GRASS-TOUCH.md). A
        // development switch: on with no file, "off" in it turns it off.
        {
            switches::Stream file(v.Dir(), L"grass_touch.txt");
            const bool exists = static_cast<bool>(file);
            std::string text;
            if (exists) {
                text.assign(std::istreambuf_iterator<char>(file), std::istreambuf_iterator<char>());
                if (text.size() > 4096) {
                    text.resize(4096);
                }
            }
            grasstouch::SetSettings(exists, text);
        }
    }
};
TableRowFeature g_tableRow;

}  // namespace

feature::Feature& TableRow() { return g_tableRow; }

}  // namespace tsv::grasstouch
