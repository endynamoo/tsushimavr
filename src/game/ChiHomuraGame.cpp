#include "game/ChiHomuraGame.h"
#include "core/PerfHook.h"  // perf/game-thread

#include <windows.h>

#include <atomic>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <fstream>
#include <iterator>
#include <mutex>
#include <string>

#include <safetyhook.hpp>

#include "common/Log.h"
#include "feature/Feature.h"
#include "game/CutsceneSkipGame.h"
#include "game/GameSound.h"
#include "game/IntroHorde.h"
#include "game/JutsuArts.h"
#include "game/JutsuGame.h"
#include "game/InfiniteResolveGame.h"
#include "game/KageKubiGame.h"
#include "game/KiGame.h"
#include "game/MushinGame.h"
#include "game/PsysIndexGame.h"
#include "game/PsysLookupGame.h"
#include "game/RealHit.h"
#include "game/UramiGame.h"
#include "render/Flame.h"
#include "xr/DebugPanelLayer.h"
#include "xr/HeadTracking.h"

namespace tsv::chihomura {
namespace {

// --- The game's places (build v1053.9.1110.1020; LIFE-FIRE-SKILL-2026-12-06.md) ----------------

constexpr uintptr_t kLocalHero = 0x34DBC30;  // Jin (StandoffWatch.h)
constexpr uintptr_t kMostHealth = 0x1970, kHealth = 0x1974;  // floats (EnemyScan.cpp)
constexpr uintptr_t kPlace = 0x180;           // feet, cm (RealHit.cpp)
// Whose life is drained: an enemy by the game's side test (horde::IsEnemy). Until
// fix/sides-everywhere it compared Jin's team byte ([person+0xB8]+4) with the target's and
// drained when they DIFFERED; Jin's byte is the enemies' (IntroHorde.h), so no enemy was ever
// drained (0 drains in all 11 casts of the logs at hand, 2026-12-08) and allies would have been.
constexpr uintptr_t kPersonVtable = 0x113FB70;    // enemies and other people on foot (RealHit.cpp)
constexpr uintptr_t kWeaponVtable = 0x1208CB0;    // a gadget (RealHit.cpp)
constexpr uintptr_t kWeaponHolder = 0x5A8, kHolderOwner = 0x28;  // [[w+0x5A8]+0x28]: its owner
constexpr uintptr_t kParent = 0x38;               // a gadget's parent (GOTVR research)
constexpr uintptr_t kHitAttacker = 0x48, kHitAmount = 0x94;     // the damage function's hit
// Jin's things (RealHit.cpp FindKatana): [Jin+0x9C8] holds a list at +0x40, count +0x48; a
// thing's kind at [thing+0x28]+0x330 (7 the katana).
constexpr uintptr_t kHolder = 0x9C8, kItems = 0x40, kItemCount = 0x48, kKindData = 0x28,
                    kKind = 0x330;
constexpr int32_t kKatana = 7, kMostItems = 64;

struct Code {
    uintptr_t offset;
    uint8_t bytes[19];
    size_t size;
};
// Spawn(out, owner, tag, effect, entity, joint, float4* pos): the particle spawn, attached when
// an entity is given (`*pos` its local offset), the handle in `out`.
constexpr Code kSpawn{0x5B4600,
                      {0x40, 0x55, 0x57, 0x41, 0x56, 0x48, 0x83, 0xEC, 0x30, 0x33, 0xFF, 0x49,
                       0x8B, 0xE9, 0x89, 0x7C},
                      16};
// Stop(handle, float fade): ends a kept effect, fading it out.
constexpr Code kStop{0x5B9530,
                     {0x48, 0x89, 0x5C, 0x24, 0x08, 0x48, 0x89, 0x74, 0x24, 0x10, 0x57, 0x48,
                      0x83, 0xEC, 0x30, 0x48},
                     16};
// Release(handle): the handle's destructor, once its count (+8) is 0.
constexpr Code kRelease{0x7E0560,
                        {0x48, 0x85, 0xC9, 0x74, 0x0C, 0x48, 0x8B, 0x01, 0xBA, 0x01, 0x00, 0x00,
                         0x00, 0x48, 0xFF, 0x60},
                        16};
// Lookup(effect): the library's binary search; its first bytes carry the library's address
// (`mov r11, [rip + 0x1B01325]` = +0x20B6818), so the check covers the library too.
constexpr Code kLookup{0x5B54E0,
                       {0x48, 0x89, 0x5C, 0x24, 0x18, 0x55, 0x56, 0x57, 0x48, 0x83, 0xEC, 0x20,
                        0x4C, 0x8B, 0x1D, 0x25, 0x13, 0xB0, 0x01},
                       19};
constexpr uintptr_t kLibrary = 0x20B6818;  // [+0x28]: +0x50 the entries (16 bytes), +0x58 count
constexpr uintptr_t kLibTable = 0x28, kLibEntries = 0x50, kLibCount = 0x58;
// Lookup gives back the found entry's runtime record, [[lib+0xF0] + index*8] (record+0x80 its
// state, +0x90 what Spawn plays): the list (`list`) looks for a name in the entry and there.
constexpr uintptr_t kLibRecords = 0xF0;
constexpr int32_t kLibMost = 1 << 20;
constexpr uintptr_t kHandleRefs = 0x8, kHandleState = 0x28, kStateLoops = 0x78;

// --- The game's particle systems (psys), EFFECT-CATALOGUE-2026-12-08.md -------------------------
// The spawn above (+0x5B4600) is the game's AUDIO events (its library is common_sound.sprig's
// bank). The particle systems are resources of kind 0x3C8 in an object's prefab table, by the
// hash of their names: the script native TRIGGER_PSYS (+0xCEFC60) does +0x58DA70(entity, hash,
// table): the table's search, the kind checked, then +0x747E30(psys, entity), which instances
// the psys as the entity's child (+0x8488A0, +0x846750) and starts it. No joint: the psys's own
// data places it. Its Stop is +0x74DC30(psys, mode, fade) (mode 0, no fade: most of its 26
// callers). The object is counted at +8; the native keeps a count unless its slot 5 says no.
// TriggerPsys(psys, entity): the instance, or 0.
constexpr Code kPsysTrigger{0x747E30,
                            {0x48, 0x89, 0x5C, 0x24, 0x08, 0x57, 0x48, 0x83, 0xEC, 0x20, 0x4C,
                             0x8B, 0xC2, 0x45, 0x33, 0xC9, 0x48, 0x8B, 0x52},
                            19};
// The kind check in TRIGGER_PSYS's search (+0x58DA70): `mov edx, [rax+0x10]; add edx, -0x3C8`.
constexpr Code kPsysKindCheck{0x58DA86, {0x8B, 0x50, 0x10, 0x81, 0xC2, 0x38, 0xFC, 0xFF, 0xFF}, 9};
// StopPsys(psys, int mode, float fade).
constexpr Code kPsysStop{0x74DC30,
                         {0x48, 0x89, 0x5C, 0x24, 0x18, 0x55, 0x57, 0x41, 0x56, 0x48, 0x83, 0xEC,
                          0x40, 0x48, 0x8B, 0x01},
                         16};
// Instance(resource, scene, parent, flag): every prefab child the game makes, psys too (the probe
// watches it for kind 0x3C8 under Jin or his things).
constexpr Code kInstance{0x8488A0,
                         {0x48, 0x89, 0x5C, 0x24, 0x18, 0x55, 0x56, 0x57, 0x48, 0x81, 0xEC, 0xC0,
                          0x00, 0x00, 0x00, 0x48},
                         16};
// The prefab tables and the psys search are PsysLookupGame's (a row's second word is a holder:
// the resource is its first word, the fix of 2026-12-08). A resource's kind at +0x10.
constexpr uintptr_t kResKind = 0x10;
constexpr uintptr_t kPsysRunning = 0x150;  // the running system; 0 once it is over (+0x74DC50)

using PsysTriggerFn = uintptr_t (*)(uintptr_t psys, uintptr_t entity);
using PsysStopFn = void (*)(uintptr_t psys, int32_t mode, float fade);
using WeakFn = bool (*)(uintptr_t object);

using SpawnFn = void** (*)(uintptr_t* out, uintptr_t owner, const void* const* tag, uint64_t effect,
                           uintptr_t entity, int32_t joint, const float* pos);
using StopFn = void (*)(uintptr_t handle, float fade);
using ReleaseFn = void (*)(uintptr_t handle);

// The tag the game keeps with a spawn: a counted string; count 0 is static, never freed.
struct Tag {
    int32_t ref;
    char text[28];
};
alignas(8) Tag g_tag = {0, "tsushimavr: Chi-Homura"};
const void* g_tagSlot = &g_tag;

// No C++ objects in the functions with __try.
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

bool WriteFloat(uintptr_t address, float value) {
    if (address < 0x10000) return false;
    __try {
        *reinterpret_cast<volatile float*>(address) = value;
        return true;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
}

std::atomic<uintptr_t> g_base{0};
std::atomic<int> g_ready{-1};  // the particle code: -1 not checked, 0 other bytes, 1 found

std::mutex g_lock;  // g_settings, g_burn
Settings g_settings;
Burn g_burn;

std::atomic<bool> g_on{true};
std::atomic<bool> g_clickGesture{false};  // `gesture click|both`: the R3 tap is looked at
std::atomic<bool> g_pose{false};
std::atomic<uint8_t> g_poseWhy{static_cast<uint8_t>(Pose::Unknown)};  // PoseOf, for the log
std::atomic<uint64_t> g_poseTick{0};
std::atomic<uint64_t> g_click{0};
std::atomic<bool> g_clickSword{false};  // g_click came from the sword's trigger hold
std::atomic<bool> g_triggerSpent{false};  // TriggerSpent: this right trigger press is another's
std::atomic<uint64_t> g_signClick{0};  // CastFromSign: when, 0 none
std::atomic<float> g_signPower{1.0f};  // CastFromSign's (Jutsu.h PowerOf)
std::atomic<float> g_burnPower{1.0f};  // the burn's: an empowered one steals more (the heal)
std::atomic<bool> g_active{false};
std::atomic<const char*> g_douse{nullptr};  // Douse: why, until the pose job puts it out
std::atomic<uint64_t> g_activeTick{0};  // the pose job's last look while it burns
constexpr uint64_t kPoseFreshMs = 250;
constexpr uint64_t kClickFreshMs = 500;
// The cooldown's banner: on the item banner's strip, where the Resolve readout is (ResolveHud.h).
constexpr float kBannerYawDeg = 20.0f;
constexpr float kBannerPitchDeg = -26.0f;
constexpr uint64_t kActiveFreshMs = 1000;  // the pose job stalled: no drain, effects stopped

// Our own fire (FlameMath.h, `fx`): the same ranges as the settings'.
static_assert(kFxPointsMost == flame::kBladeMost && kFxAuraMost == flame::kAuraMost &&
              kFxSizeLeast == flame::kSizeLeast && kFxSizeMost == flame::kSizeMost &&
              kFxIntensityMost == flame::kIntensityMost, "chi_homura.txt's fx words and FlameMath.h");
// A game psys started on the blade this burn (`fx game` then draws none of ours).
std::atomic<bool> g_gameBladeRuns{false};
// Jin's feet, from the game's thread (GameTick), for the aura.
std::mutex g_feetLock;
float g_feet[3] = {};
uint64_t g_feetTick = 0;
constexpr uint64_t kFeetFreshMs = 500;
// Urami's marks take the flame's last slots (none of the blade's, with at most kBladeMost there).
constexpr int kMarkTongues = flame::kTongues - flame::kBladeMost;
static_assert(kMarkTongues == urami::kMarkFires);

// The game's thread: 1 start asked, 2 stop asked (the pose job asks; GameTick does).
std::atomic<int> g_ask{0};
std::atomic<float> g_stolenTotal{0.0f};
std::atomic<int> g_drains{0};

// The drains' effects waiting for the game's tick (OnDamage runs inside the damage function).
struct DrainAt {
    float at[4];
    uintptr_t target;  // the drained person (his own psys go on him)
};
constexpr int kMostQueued = 8;
std::mutex g_queueLock;
DrainAt g_queue[kMostQueued];
int g_queued = 0;

uintptr_t Jin(uintptr_t base) {
    uintptr_t jin = 0;
    return base && ReadValue(base + kLocalHero, &jin) && jin >= 0x10000 ? jin : 0;
}

uintptr_t VtableRva(uintptr_t base, uintptr_t object) {
    uintptr_t vt = 0;
    return ReadValue(object, &vt) && vt > base ? vt - base : 0;
}

uintptr_t OwnerOfWeapon(uintptr_t base, uintptr_t weapon) {
    uintptr_t holder = 0, owner = 0;
    return VtableRva(base, weapon) == kWeaponVtable &&
                   ReadValue(weapon + kWeaponHolder, &holder) &&
                   ReadValue(holder + kHolderOwner, &owner)
               ? owner
               : 0;
}

// Jin's katana among his things, or 0 (RealHit.cpp FindKatana).
uintptr_t FindKatana(uintptr_t base, uintptr_t jin) {
    uintptr_t holder = 0, owner = 0, items = 0;
    int32_t count = 0;
    if (!ReadValue(jin + kHolder, &holder) || !ReadValue(holder + kHolderOwner, &owner) ||
        owner != jin || !ReadValue(holder + kItems, &items) ||
        !ReadValue(holder + kItemCount, &count) || count <= 0 || count > kMostItems) {
        return 0;
    }
    for (int32_t i = 0; i < count; ++i) {
        uintptr_t item = 0, data = 0;
        int32_t kind = 0;
        if (ReadValue(items + i * sizeof(item), &item) && OwnerOfWeapon(base, item) == jin &&
            ReadValue(item + kKindData, &data) && ReadValue(data + kKind, &kind) &&
            kind == kKatana) {
            return item;
        }
    }
    return 0;
}

bool Same(uintptr_t base, const Code& code) {
    uint8_t got[sizeof(code.bytes)] = {};
    return Read(base + code.offset, got, code.size) && std::memcmp(got, code.bytes, code.size) == 0;
}

// The game's thread: whether the loaded library has `id` (the game's own search, read only).
bool InLoadedLibrary(uintptr_t base, uint64_t id, int32_t* countOut = nullptr) {
    uintptr_t lib = 0, table = 0, entries = 0;
    int32_t count = 0;
    if (!ReadValue(base + kLibrary, &lib) || !ReadValue(lib + kLibTable, &table) ||
        !ReadValue(table + kLibEntries, &entries) || !ReadValue(table + kLibCount, &count) ||
        count <= 0 || count > kLibMost || entries < 0x10000) {
        if (countOut) *countOut = -1;
        return false;
    }
    if (countOut) *countOut = count;
    __try {
        return InLibrary(reinterpret_cast<const uint64_t*>(entries), count, id);
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
}

std::atomic<int> g_psysReady{-1};  // the psys code: -1 not checked, 0 other bytes, 1 found

using psyslookup::PrefabTable;
using psyslookup::PsysIn;
using psyslookup::TableRows;

// The game's thread: the psys instanced on `entity` as TRIGGER_PSYS does, a count kept on it
// (*kept false when its kind keeps none: then it is not ours to stop). 0 on failure.
uintptr_t CallPsys(uintptr_t base, uintptr_t psys, uintptr_t entity, bool* kept) {
    *kept = false;
    __try {
        const uintptr_t object = reinterpret_cast<PsysTriggerFn>(base + kPsysTrigger.offset)(psys, entity);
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

// The game's thread: a kept psys stopped (when `stop`) and its count given back.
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

// Whether a kept psys still runs (its system at +0x150).
bool PsysRuns(uintptr_t object) {
    uintptr_t running = 0;
    return ReadValue(object + kPsysRunning, &running) && running != 0;
}

// The game's thread. The handle (counted), or 0. No C++ objects (__try).
uintptr_t CallSpawn(uintptr_t base, uintptr_t owner, uint64_t effect, uintptr_t entity,
                    int32_t joint, const float* pos) {
    __try {
        uintptr_t out = 0;
        reinterpret_cast<SpawnFn>(base + kSpawn.offset)(&out, owner, &g_tagSlot, effect, entity,
                                                        joint, pos);
        return out;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return 0;
    }
}

bool Loops(uintptr_t handle) {
    uintptr_t state = 0;
    uint8_t loops = 0;
    return ReadValue(handle + kHandleState, &state) && ReadValue(state + kStateLoops, &loops) &&
           loops != 0;
}

// The game's thread: the handle given back as the game does (TriggerAt +0x5B5CF7), stopped
// first when `stop` (a kept looping effect, faded over `fade` s).
bool Let(uintptr_t base, uintptr_t handle, bool stop, float fade) {
    if (!handle) return false;
    __try {
        if (stop) reinterpret_cast<StopFn>(base + kStop.offset)(handle, fade);
        volatile int32_t* refs = reinterpret_cast<volatile int32_t*>(handle + kHandleRefs);
        if (--*refs == 0) reinterpret_cast<ReleaseFn>(base + kRelease.offset)(handle);
        return true;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
}

// --- The burn's effects (the game's thread only) ----------------------------------------------

// A sound (`sound <hex>`: the game's audio events, at the katana's origin, joint -1).
struct Slot {
    uint64_t id = 0;
    float offset[4] = {0.0f, 0.0f, 0.0f, 1.0f};
    int32_t joint = -1;
    uintptr_t kept = 0;   // a looping sound's handle, kept until the end
    uint64_t last = 0;    // when a one-shot was last spawned
    bool told = false;
};
constexpr int kMostSlots = kMostIds;
Slot g_slots[kMostSlots];
int g_slotCount = 0;

// A particle system: on the katana (the blade) or on Jin (the aura).
struct PsysSlot {
    uint64_t hash = 0;
    const char* name = nullptr;  // the catalogue's name for it, or nullptr
    bool blade = false;
    uintptr_t object = 0;        // the running instance (counted), 0 when none
    uintptr_t on = 0;            // the entity it runs on
    uint64_t last = 0;           // when it was last started
    bool done = false;           // started once and not ours to keep: never started again
    bool told = false;
    bool checked = false;        // its running state logged once, a second in
    // A catalogue entry none of whose names was found while the global scan ran (2026-12-09):
    // its names are tried again each `every` until the scan ends (`hash` 0 until one is found).
    const fxcat::Entry* waiting = nullptr;
};
constexpr int kMostPsys = 2 * kMostIds + 2;
PsysSlot g_psys[kMostPsys];
int g_psysCount = 0;

bool g_burning = false;  // the game's thread's own view
uintptr_t g_bladeOn = 0;  // the katana the blade's effects were put on

// The drain's particle systems on the drained, each stopped this long after it began (a loop
// such as Spirit Pull's leech would otherwise run on).
constexpr uint64_t kDrainFxMs = 1500;
struct DrainFx {
    uintptr_t object;
    uint64_t until;
};
constexpr int kMostDrainFx = 8;
DrainFx g_drainKept[kMostDrainFx];
int g_drainKeptCount = 0;

void StopDrainFx(uintptr_t base, uint64_t now, bool all) {
    int kept = 0;
    for (int i = 0; i < g_drainKeptCount; ++i) {
        if (all || now >= g_drainKept[i].until) {
            LetPsys(base, g_drainKept[i].object, true);
        } else {
            g_drainKept[kept++] = g_drainKept[i];
        }
    }
    g_drainKeptCount = kept;
}

void StopAll(uintptr_t base, float fade, const char* why) {
    int stopped = 0;
    for (int i = 0; i < g_slotCount; ++i) {
        if (g_slots[i].kept) {
            stopped += Let(base, g_slots[i].kept, true, fade);
            g_slots[i].kept = 0;
        }
    }
    for (int i = 0; i < g_psysCount; ++i) {
        if (g_psys[i].object) {
            stopped += LetPsys(base, g_psys[i].object, true);
            g_psys[i].object = 0;
        }
    }
    stopped += g_drainKeptCount;
    StopDrainFx(base, 0, true);
    if (g_burning) {
        Log("%s: the effects stopped (%s): %d kept effect(s) and sound(s) ended", kName, why, stopped);
    }
    g_slotCount = 0;
    g_psysCount = 0;
    g_burning = false;
    g_bladeOn = 0;
    g_gameBladeRuns.store(false, std::memory_order_relaxed);
}

// --- The particle systems the katana and Jin carry (`list`, `cycle`) --------------------------

struct PsysRow {
    uint64_t hash;
    uintptr_t res;
    fxcat::Source source;  // whose table (the search order's)
};
constexpr int kMostPsysRows = 1024;
PsysRow g_rows[kMostPsysRows];
int g_rowCount = 0;
uintptr_t g_rowsFrom[2] = {};  // the tables they were read from (another table: read again)
bool g_rowsLogged = false;
int g_cycleAt = -1;            // `cycle`: the row on the blade now
int g_cycleFromUsed = -1;      // the `cycle <n>` already applied
std::atomic<int> g_cycleAsk{0};
std::atomic<bool> g_listAsk{false};
std::atomic<bool> g_listSoundsAsk{false};
std::atomic<bool> g_cycleOn{false};
uint64_t g_drainUse = 0;       // the drain's sound this burn
const fxcat::Entry* g_drainFx = nullptr;  // the drain's psys entry this burn

int g_rowTables = 0;  // how many tables the rows were read from

// The psys rows of every table of the search (the katana's and Jin's chains, Jin's things), read
// again when the katana's or Jin's table changed. Read only.
void ReadRows(uintptr_t jin, uintptr_t katana) {
    const uintptr_t tables[2] = {PrefabTable(katana), PrefabTable(jin)};
    if (tables[0] == g_rowsFrom[0] && tables[1] == g_rowsFrom[1] && g_rowCount > 0) return;
    g_rowsFrom[0] = tables[0];
    g_rowsFrom[1] = tables[1];
    g_rowCount = 0;
    g_rowsLogged = false;
    g_cycleAt = -1;
    fxcat::Owner owners[psyslookup::kMostOwners];
    g_rowTables = psyslookup::Owners(jin, katana, true, owners, psyslookup::kMostOwners);
    for (int t = 0; t < g_rowTables; ++t) {
        uintptr_t rows = 0;
        int32_t count = 0;
        if (!TableRows(static_cast<uintptr_t>(owners[t].table), &rows, &count)) continue;
        for (int32_t i = 0; i < count && g_rowCount < kMostPsysRows; ++i) {
            uint64_t hash = 0;
            uintptr_t res = 0;
            if (!psyslookup::Row(rows, i, &hash, &res)) break;
            if (!psyslookup::IsPsys(res)) continue;
            g_rows[g_rowCount++] = PsysRow{hash, res, owners[t].source};
        }
    }
}

const char* RowName(uint64_t hash) {
    const char* n = fxcat::NameOf(hash);
    return n ? n : "no name known";
}

void LogRows(const char* why) {
    if (g_rowsLogged) return;
    g_rowsLogged = true;
    Log("%s: list (%s): %d particle system(s) in %d prefab table(s) (the katana's table %llX and "
        "its parents', Jin's table %llX and his parents', Jin's things')", kName, why, g_rowCount,
        g_rowTables, static_cast<unsigned long long>(g_rowsFrom[0]),
        static_cast<unsigned long long>(g_rowsFrom[1]));
    for (int i = 0; i < g_rowCount; ++i) {
        Log("%s: list %d/%d: psys %016llX (%s) in %s, resource %llX", kName, i, g_rowCount,
            static_cast<unsigned long long>(g_rows[i].hash), RowName(g_rows[i].hash),
            fxcat::SourceName(g_rows[i].source), static_cast<unsigned long long>(g_rows[i].res));
    }
    if (g_rowCount == 0) {
        Log("%s: list: NO particle system in any of the %d table(s): the catalogue's names cannot "
            "be spawned from them (the probe, with Way of the Flame, shows where the game's own "
            "come from)", kName, g_rowTables);
    }
}

// The audio bank (`list sounds`): the 328 events of common_sound.sprig, read only.
void LogSounds(uintptr_t base) {
    uintptr_t lib = 0, table = 0, entries = 0;
    int32_t count = 0;
    if (!ReadValue(base + kLibrary, &lib) || !ReadValue(lib + kLibTable, &table) ||
        !ReadValue(table + kLibEntries, &entries) || !ReadValue(table + kLibCount, &count) ||
        count <= 0 || count > kLibMost || entries < 0x10000) {
        Log("%s: list sounds: the audio bank is not loaded", kName);
        return;
    }
    Log("%s: list sounds: the audio bank holds %d event(s) (`sound <hex>` plays one on the katana)",
        kName, count);
    for (int32_t i = 0; i < count && i < 2048; ++i) {
        uint64_t entry[2] = {};
        if (!Read(entries + static_cast<uintptr_t>(i) * 16, entry, sizeof(entry))) break;
        Log("%s: sound %d/%d: %016llX [+8 %llX]", kName, i, count,
            static_cast<unsigned long long>(entry[0]), static_cast<unsigned long long>(entry[1]));
    }
}

// A psys by hash (psyslookup::Find: the katana's chain first for the blade, Jin's for the aura;
// then Jin's things, then a live one): its resource, and where it came from (in `where`).
struct Where {
    char text[192] = "";
};
uintptr_t FindPsys(uintptr_t jin, uintptr_t katana, uint64_t hash, bool blade, Where* where) {
    psyslookup::Found f;
    const uintptr_t res = psyslookup::Find(jin, katana, blade, hash, &f);
    psyslookup::Describe(f, where->text, sizeof(where->text));
    return res;
}

void AddPsys(uint64_t hash, bool blade) {
    if (g_psysCount >= kMostPsys) return;
    PsysSlot& slot = g_psys[g_psysCount++];
    slot = PsysSlot{};
    slot.hash = hash;
    slot.name = fxcat::NameOf(hash);
    slot.blade = blade;
}

// A catalogue entry's first name the tables hold, added; false (and logged) when none is.
bool AddEntry(uintptr_t jin, uintptr_t katana, const fxcat::Entry* e, bool blade) {
    if (!e) return false;
    uint64_t hashes[fxcat::kMostNames];
    const int n = fxcat::Hashes(*e, hashes, fxcat::kMostNames);
    Where where;
    const int at = fxcat::FirstThere(hashes, n, [&](uint64_t h) {
        return FindPsys(jin, katana, h, blade, &where) != 0;
    });
    if (at < 0 && psysindex::Now() != psysindex::State::Done && g_psysCount < kMostPsys) {
        // The global scan runs (or was just asked): the names tried again until it ends.
        Log("%s: effect: %s `%s` (%s): none of its %d name(s) is in the tables near Jin: %s: "
            "WAITING for the global scan (tried again each %s)", kName, blade ? "blade" : "aura",
            e->word, e->what, n, where.text, "`every`");
        AddPsys(0, blade);
        g_psys[g_psysCount - 1].waiting = e;
        return true;
    }
    if (at < 0) {
        Log("%s: effect: %s `%s` (%s): none of its %d name(s) is a particle system: %s: NOT spawned "
            "(FALLBACK: `list` shows what the tables hold, `cycle` tries each on the blade)", kName,
            blade ? "blade" : "aura", e->word, e->what, n, where.text);
        return false;
    }
    Log("%s: effect: %s `%s`: psys %016llX (%s) found in %s", kName, blade ? "blade" : "aura",
        e->word, static_cast<unsigned long long>(hashes[at]), e->names[at], where.text);
    AddPsys(hashes[at], blade);
    return true;
}

void Begin(uintptr_t base, const Settings& s) {
    StopAll(base, 0.0f, "a new burn");
    const uintptr_t jin = Jin(base);
    const uintptr_t katana = jin ? FindKatana(base, jin) : 0;
    const bool psysCode = g_psysReady.load(std::memory_order_relaxed) == 1;
    // `fx own`: the game's particle systems are not looked up (our fire only).
    const bool psys = psysCode && GameFx(s.fx);
    if (psysCode && !psys) {
        Log("%s: fx own: the game's particle systems are not looked up (our own fire only)", kName);
    }
    ReadRows(jin, katana);
    if (s.list) LogRows("`list`");
    if (psys && s.cycle) {
        if (g_rowCount <= 0) {
            LogRows("`cycle` has nothing to cycle");
        } else {
            if (s.cycleFrom >= 0 && s.cycleFrom != g_cycleFromUsed) {
                g_cycleFromUsed = s.cycleFrom;
                g_cycleAt = s.cycleFrom < g_rowCount ? s.cycleFrom : g_rowCount - 1;
            } else if (g_cycleAt < 0) {
                g_cycleAt = CycleNext(-1, g_rowCount);
            }
            const PsysRow& r = g_rows[g_cycleAt];
            Log("%s: cycle %d/%d: blade psys %016llX (%s, %s): each R3 tap while it burns "
                "puts the next one on", kName, g_cycleAt, g_rowCount,
                static_cast<unsigned long long>(r.hash), RowName(r.hash), fxcat::SourceName(r.source));
            AddPsys(r.hash, true);
        }
    } else if (psys && s.fxKey) {
        // `fx_key`: this psys on the blade before all else.
        Where where;
        const bool found = FindPsys(jin, katana, s.fxKey, true, &where) != 0;
        Log("%s: fx_key %016llX (%s) %s%s", kName, static_cast<unsigned long long>(s.fxKey),
            RowName(s.fxKey), found ? "found in " : "NOT a psys near Jin or in memory: ", where.text);
        if (found) {
            AddPsys(s.fxKey, true);
        } else if (!AddEntry(jin, katana, fxcat::At(s.bladeFx), true) && s.bladeFx >= 0) {
            LogRows("the blade's entry is not there");
        }
    } else if (psys && s.blade.count > 0) {
        for (int k = 0; k < s.blade.count; ++k) {
            Where where;
            const bool found = FindPsys(jin, katana, s.blade.id[k], true, &where) != 0;
            Log("%s: effect: blade psys %016llX (%s) %s%s", kName,
                static_cast<unsigned long long>(s.blade.id[k]), RowName(s.blade.id[k]),
                found ? "found in " : "not spawned: ", where.text);
            if (found) AddPsys(s.blade.id[k], true);
        }
    } else if (psys) {
        bool found = AddEntry(jin, katana, fxcat::At(s.bladeFx), true);
        if (!found && s.bladeFx >= 0) LogRows("the blade's entry is not there");
    }
    if (psys && s.aura.count > 0) {
        for (int k = 0; k < s.aura.count; ++k) {
            Where where;
            const bool found = FindPsys(jin, katana, s.aura.id[k], false, &where) != 0;
            Log("%s: effect: aura psys %016llX (%s) %s%s", kName,
                static_cast<unsigned long long>(s.aura.id[k]), RowName(s.aura.id[k]),
                found ? "found in " : "not spawned: ", where.text);
            if (found) AddPsys(s.aura.id[k], false);
        }
    } else if (psys) {
        AddEntry(jin, katana, fxcat::At(s.auraFx), false);
    }
    if (!psysCode) {
        Log("%s: effect: NO particle systems (the game's psys code not found: another build?)", kName);
    }
    // The sounds on the katana (`sound <hex>`), each checked against the audio bank first.
    const bool sounds = g_ready.load(std::memory_order_relaxed) == 1;
    for (int k = 0; k < s.sounds.count && sounds && g_slotCount < kMostSlots; ++k) {
        const uint64_t id = s.sounds.id[k];
        const bool loaded = InLoadedLibrary(base, id);
        Log("%s: sound %016llX %s", kName, static_cast<unsigned long long>(id),
            loaded ? "in the audio bank: played on the katana" : "NOT in the audio bank (not played)");
        if (!loaded) continue;
        Slot& slot = g_slots[g_slotCount++];
        slot = Slot{};
        slot.id = id;
        slot.offset[2] = BladePoint(0, 1, s.bladeFrom, s.bladeTo);
        slot.joint = s.bladeJoint;
    }
    g_drainUse = sounds && s.drain && InLoadedLibrary(base, s.drain) ? s.drain : 0;
    g_drainFx = psys ? fxcat::At(s.drainFx) : nullptr;
    g_burning = true;
    Log("%s: the effects: %d particle system(s), %d sound(s); the drain: sound %016llX%s, psys %s",
        kName, g_psysCount, g_slotCount, static_cast<unsigned long long>(g_drainUse),
        !s.drain ? " (drain 0)" : g_drainUse ? "" : " (NOT in the audio bank: none)",
        g_drainFx ? g_drainFx->word : "none");
}

// `cycle`: the blade's psys swapped for the list's next one (an R3 tap while it burns).
void CycleOn(uintptr_t base, int steps) {
    if (g_rowCount <= 0) return;
    int kept = 0;
    for (int i = 0; i < g_psysCount; ++i) {
        if (!g_psys[i].blade) {
            g_psys[kept++] = g_psys[i];
        } else if (g_psys[i].object) {
            LetPsys(base, g_psys[i].object, true);
        }
    }
    g_psysCount = kept;
    for (int k = 0; k < steps; ++k) g_cycleAt = CycleNext(g_cycleAt, g_rowCount);
    const PsysRow& r = g_rows[g_cycleAt];
    Log("%s: cycle %d/%d: blade psys %016llX (%s, %s)", kName, g_cycleAt, g_rowCount,
        static_cast<unsigned long long>(r.hash), RowName(r.hash), fxcat::SourceName(r.source));
    AddPsys(r.hash, true);
}

void KeepBurning(uintptr_t base, const Settings& s, uint64_t now) {
    const uintptr_t jin = Jin(base);
    if (!jin) return;
    const uintptr_t katana = FindKatana(base, jin);
    if (katana != g_bladeOn) {
        // Another katana (or none): the blade's effects belong to the old one.
        for (int i = 0; i < g_slotCount; ++i) {
            if (g_slots[i].kept) {
                Let(base, g_slots[i].kept, true, s.fade);
                g_slots[i].kept = 0;
            }
        }
        for (int i = 0; i < g_psysCount; ++i) {
            if (g_psys[i].blade && g_psys[i].object) {
                LetPsys(base, g_psys[i].object, true);
                g_psys[i].object = 0;
            }
        }
        if (g_bladeOn || katana) {
            Log("%s: the katana is %llX%s", kName, static_cast<unsigned long long>(katana),
                katana ? "" : " (not found: no blade effects)");
        }
        g_bladeOn = katana;
    }
    // The particle systems: started on their entity (no joint: the psys's own placement) and
    // kept to the end of the burn; started again only when its entity changed (another katana).
    // Whether a one-shot ends by itself is logged a second in (its running system, +0x150).
    for (int i = 0; i < g_psysCount; ++i) {
        PsysSlot& slot = g_psys[i];
        const uintptr_t entity = slot.blade ? katana : jin;
        if (slot.object && slot.on != entity) {
            LetPsys(base, slot.object, true);
            slot.object = 0;
            slot.done = false;
        }
        if (slot.object && !slot.checked && now >= slot.last + 1000) {
            slot.checked = true;
            Log("%s: effect: %s psys %016llX a second in: %s", kName, slot.blade ? "blade" : "aura",
                static_cast<unsigned long long>(slot.hash),
                PsysRuns(slot.object) ? "still running (a loop, or a long one)" : "over (a one-shot: it is not started again)");
        }
        if (slot.object || slot.done || !entity || !Due(now, slot.last, s.everyMs)) continue;
        if (slot.waiting && !slot.hash) {
            // Waiting for the global scan: its names tried again; over when the scan is.
            uint64_t hashes[fxcat::kMostNames];
            const int n = fxcat::Hashes(*slot.waiting, hashes, fxcat::kMostNames);
            const bool scanDone = psysindex::Now() == psysindex::State::Done;
            Where found;
            const int at = fxcat::FirstThere(hashes, n, [&](uint64_t h) {
                return FindPsys(jin, katana, h, slot.blade, &found) != 0;
            });
            slot.last = now ? now : 1;
            if (at >= 0) {
                slot.hash = hashes[at];
                slot.name = slot.waiting->names[at];
                Log("%s: effect: %s `%s`: psys %016llX (%s) found after the wait in %s", kName,
                    slot.blade ? "blade" : "aura", slot.waiting->word,
                    static_cast<unsigned long long>(slot.hash), slot.name, found.text);
            } else {
                if (scanDone) {
                    slot.done = true;
                    Log("%s: effect: %s `%s`: none of its %d name(s) is a particle system, the global "
                        "scan done: %s: NOT spawned (`list`, the psys index lines above)", kName,
                        slot.blade ? "blade" : "aura", slot.waiting->word, n, found.text);
                }
                continue;
            }
        }
        Where where;
        const uintptr_t res = FindPsys(jin, katana, slot.hash, slot.blade, &where);
        slot.last = now ? now : 1;
        bool kept = false;
        const uintptr_t object = res ? CallPsys(base, res, entity, &kept) : 0;
        if (!slot.told) {
            slot.told = true;
            Log("%s: effect: %s psys %016llX (%s) %s on %llX%s; from %s", kName, slot.blade ? "blade" : "aura",
                static_cast<unsigned long long>(slot.hash), slot.name ? slot.name : "no name known",
                object ? "STARTED" : res ? "NOT started (no instance, or an exception)" : "gone from the tables",
                static_cast<unsigned long long>(entity),
                !object ? "" : kept ? " (kept: stopped at the end)" : " (not counted by its kind: left to end by itself)",
                where.text);
        }
        if (object && slot.blade) {
            // Only a kept (looping) one stands in for ours under `fx game`: a one-shot ends.
            const bool was = kept ? g_gameBladeRuns.exchange(true, std::memory_order_relaxed) : true;
            if (!was || !kept) {
                Log("%s: fx game %016llX (%s) spawned at 1 point along the blade (the katana's "
                    "origin: the psys places itself)%s", kName,
                    static_cast<unsigned long long>(slot.hash), slot.name ? slot.name : "no name known",
                    s.fx == FxSource::Both ? "; our own fire too (fx both)"
                    : kept                 ? "; ours not drawn (fx game)"
                                           : "; a one-shot: ours still drawn");
            }
        }
        if (object && kept) {
            slot.object = object;
            slot.on = entity;
        } else if (object) {
            slot.done = true;  // not counted by its kind: never started again (no pile of loops)
        }
    }
    // The sounds (`sound <hex>`) on the katana's origin.
    for (int i = 0; i < g_slotCount; ++i) {
        Slot& slot = g_slots[i];
        if (slot.kept || !katana || !Due(now, slot.last, s.everyMs)) continue;
        alignas(16) float offset[4];
        std::memcpy(offset, slot.offset, sizeof(offset));
        // A joint index on the katana object crashed the game (bout 230, 12:16:05: "blade joint
        // 637", Jin's hand joint, read past the katana's own few joints). The katana's effects
        // always go on its origin; joints are only for effects on Jin, whose rig has them.
        if (slot.joint >= 0) {
            static bool said = false;
            if (!said) {
                said = true;
                Log("%s: blade joint %d refused: the katana object has no such joint (its effects go on "
                    "its origin, joint -1)", kName, slot.joint);
            }
            slot.joint = -1;
        }
        const uintptr_t handle = CallSpawn(base, jin, slot.id, katana, slot.joint, offset);
        slot.last = now ? now : 1;
        const bool loops = handle && Loops(handle);
        if (!slot.told) {
            slot.told = true;
            Log("%s: sound %016llX %s on the katana %llX%s", kName, static_cast<unsigned long long>(slot.id),
                handle ? "played" : "NOT played (no handle or an exception)",
                static_cast<unsigned long long>(katana),
                !handle ? "" : loops ? ": it loops, kept to the end" : ": a one-shot, again while it burns");
        }
        if (!handle) continue;
        if (loops) {
            slot.kept = handle;
        } else {
            Let(base, handle, false, 0.0f);
        }
    }
}

// The probe (chi_homura.txt `probe`, read only): each new sound the game plays on Jin, his
// things, by him or near him, and each particle system it instances under Jin or one of his
// things (the katana: Way of the Flame's fire), logged once.
safetyhook::MidHook g_probeHook;
safetyhook::MidHook g_psysProbeHook;
std::atomic<bool> g_probeOn{false};
std::atomic<float> g_probeRadius{kProbeRadiusDefault};
std::atomic<int> g_probeLines{0};
constexpr int kMostProbeLines = 400;
std::mutex g_probeLock;
Seen1 g_probeSeen;

void TagText(uintptr_t tagSlot, char* out, size_t size) {
    out[0] = 0;
    uintptr_t tag = 0;
    if (!ReadValue(tagSlot, &tag) || tag < 0x10000) return;
    char text[40] = {};
    if (!Read(tag + 4, text, sizeof(text) - 1)) return;
    size_t n = 0;
    while (n < sizeof(text) - 1 && text[n] >= 32 && text[n] < 127) ++n;
    text[n] = 0;
    std::snprintf(out, size, "%s", text);
}

void OnSpawn(safetyhook::Context& ctx) {
    if (!g_probeOn.load(std::memory_order_relaxed)) return;
    const uintptr_t base = g_base.load(std::memory_order_relaxed);
    const uint64_t effect = ctx.r9;
    const uintptr_t owner = ctx.rdx, tagSlot = ctx.r8;
    if (effect == ~0ull || !base || tagSlot == reinterpret_cast<uintptr_t>(&g_tagSlot)) return;
    uintptr_t entity = 0, pos = 0;
    int32_t joint = -1;
    ReadValue(ctx.rsp + 0x28, &entity);
    ReadValue(ctx.rsp + 0x30, &joint);
    ReadValue(ctx.rsp + 0x38, &pos);
    const uintptr_t jin = Jin(base);
    if (!jin) return;
    uintptr_t parent = 0;
    const bool jins = entity && entity != jin &&
                      ((ReadValue(entity + kParent, &parent) && parent == jin) ||
                       OwnerOfWeapon(base, entity) == jin);
    float at[4] = {}, feet[3] = {};
    float distance = -1.0f;
    const bool placeRead = pos && Read(pos, at, sizeof(at));
    if (!entity && placeRead && ReadValue(jin + kPlace, &feet) && std::isfinite(at[0])) {
        distance = std::sqrt((at[0] - feet[0]) * (at[0] - feet[0]) +
                             (at[1] - feet[1]) * (at[1] - feet[1]) +
                             (at[2] - feet[2]) * (at[2] - feet[2]));
    }
    const Seen seen = Classify(entity == jin, jins, owner == jin, distance,
                               g_probeRadius.load(std::memory_order_relaxed));
    if (seen == Seen::Elsewhere) return;
    {
        std::lock_guard lock(g_probeLock);
        if (!g_probeSeen.First(effect, seen)) return;
    }
    if (g_probeLines.fetch_add(1, std::memory_order_relaxed) >= kMostProbeLines) return;
    char tag[48];
    TagText(tagSlot, tag, sizeof(tag));
    uintptr_t returnTo = 0;
    ReadValue(ctx.rsp, &returnTo);
    Log("%s: probe: sound %016llX %s: entity %llX (vt +0x%llX), joint %d, %s (%.0f, %.0f, %.0f)%s, "
        "owner %llX%s, tag \"%s\", from +0x%llX",
        kName, static_cast<unsigned long long>(effect), SeenName(seen),
        static_cast<unsigned long long>(entity),
        static_cast<unsigned long long>(entity ? VtableRva(base, entity) : 0), joint,
        entity ? "offset" : "at", placeRead ? at[0] : 0.0f, placeRead ? at[1] : 0.0f,
        placeRead ? at[2] : 0.0f, distance >= 0.0f ? " near Jin" : "",
        static_cast<unsigned long long>(owner), owner == jin ? " (Jin)" : "", tag,
        static_cast<unsigned long long>(returnTo > base ? returnTo - base : 0));
}

// The name hash of `res` in `table` (a reverse search of its rows), or 0. Read only.
uint64_t HashOfRes(uintptr_t table, uintptr_t res) {
    uintptr_t rows = 0;
    int32_t count = 0;
    if (!TableRows(table, &rows, &count)) return 0;
    for (int32_t i = 0; i < count; ++i) {
        uint64_t hash = 0;
        uintptr_t got = 0;
        if (!psyslookup::Row(rows, i, &hash, &got)) return 0;
        if (got == res) return hash;
    }
    return 0;
}

// Instance(resource, scene, parent, flag) at its start: a psys (kind 0x3C8) under Jin or one of
// his things, logged once a resource, with its name hash when a table holds it.
void OnInstance(safetyhook::Context& ctx) {
    if (!g_probeOn.load(std::memory_order_relaxed)) return;
    const uintptr_t base = g_base.load(std::memory_order_relaxed);
    const uintptr_t res = ctx.rcx, parent = ctx.r8;
    int32_t kind = 0;
    if (!base || !res || !parent || !ReadValue(res + kResKind, &kind) || !fxcat::IsPsys(kind)) return;
    const uintptr_t jin = Jin(base);
    if (!jin) return;
    uintptr_t up = 0;
    const bool onJin = parent == jin;
    const bool jins = !onJin && ((ReadValue(parent + kParent, &up) && up == jin) ||
                                 OwnerOfWeapon(base, parent) == jin);
    if (!onJin && !jins) return;
    {
        std::lock_guard lock(g_probeLock);
        if (!g_probeSeen.First(static_cast<uint64_t>(res), onJin ? Seen::OnJin : Seen::OnJinsThing)) return;
    }
    if (g_probeLines.fetch_add(1, std::memory_order_relaxed) >= kMostProbeLines) return;
    uint64_t hash = HashOfRes(PrefabTable(parent), res);
    const char* table = hash ? "its parent's table" : "";
    if (!hash && (hash = HashOfRes(PrefabTable(jin), res)) != 0) table = "Jin's table";
    uintptr_t returnTo = 0;
    ReadValue(ctx.rsp, &returnTo);
    Log("%s: probe: PSYS %llX %s: parent %llX (vt +0x%llX), name hash %016llX (%s)%s%s, from +0x%llX",
        kName, static_cast<unsigned long long>(res), onJin ? "ON JIN" : "on one of Jin's things (the katana?)",
        static_cast<unsigned long long>(parent), static_cast<unsigned long long>(VtableRva(base, parent)),
        static_cast<unsigned long long>(hash), hash ? RowName(hash) : "in no table read",
        hash ? " in " : "", table, static_cast<unsigned long long>(returnTo > base ? returnTo - base : 0));
}

void SetProbe(bool on, float radius) {
    g_probeRadius.store(radius, std::memory_order_relaxed);
    const uintptr_t base = g_base.load(std::memory_order_relaxed);
    if (on && !g_probeHook && base && g_ready.load() == 1) {
        g_probeHook = safetyhook::create_mid(reinterpret_cast<void*>(base + kSpawn.offset), TSV_PERF_MID(OnSpawn, "ChiHomuraGame: OnSpawn"));
        Log("%s: probe: the game's audio events (+0x%llX) %s", kName,
            static_cast<unsigned long long>(kSpawn.offset),
            g_probeHook ? "watched: each new sound on Jin, his things or near him is logged once"
                        : "NOT hooked (no sound probe)");
    }
    if (on && !g_psysProbeHook && base && g_psysReady.load() == 1 && Same(base, kInstance)) {
        g_psysProbeHook = safetyhook::create_mid(reinterpret_cast<void*>(base + kInstance.offset), TSV_PERF_MID(OnInstance, "ChiHomuraGame: OnInstance"));
        Log("%s: probe: the game's instancing (+0x%llX) %s", kName,
            static_cast<unsigned long long>(kInstance.offset),
            g_psysProbeHook ? "watched: each particle system put on Jin or his things is logged once"
                            : "NOT hooked (no psys probe)");
    }
    if (on != g_probeOn.exchange(on, std::memory_order_relaxed)) {
        if (on && !g_probeHook && !g_psysProbeHook) {
            Log("%s: probe asked, but neither the audio events nor the instancing is found: nothing to watch", kName);
        } else if (!on) {
            Log("%s: probe off", kName);
        }
    }
}

// The name on the banners: the fire is Urami's while urami.txt is there.
const char* ShownName() { return urami::On() ? urami::kName : kName; }

void EndBurn(const char* why) {
    g_douse.store(nullptr, std::memory_order_relaxed);
    g_active.store(false, std::memory_order_relaxed);
    g_ask.store(2, std::memory_order_relaxed);
    xr::CuePulse(0.35f, 80);
    gamesound::PlayFocusEnd();
    Log("%s: ENDS (%s): %d drain(s), %.1f health stolen", kName, why,
        g_drains.load(std::memory_order_relaxed), g_stolenTotal.load(std::memory_order_relaxed));
}

}  // namespace

void Install(uintptr_t base) {
    g_base.store(base, std::memory_order_relaxed);
    const bool spawn = Same(base, kSpawn), stop = Same(base, kStop), release = Same(base, kRelease),
               lookup = Same(base, kLookup);
    const bool ready = spawn && stop && release && lookup;
    g_ready.store(ready ? 1 : 0);
    Log("%s: the game's audio events %s (play +0x%llX %s, stop +0x%llX %s, release +0x%llX %s, "
        "bank lookup +0x%llX %s)",
        kName, ready ? "found: `sound <hex>` and the drain's sound can be played"
                     : "NOT found (another build?): no sounds",
        static_cast<unsigned long long>(kSpawn.offset), spawn ? "found" : "NOT found",
        static_cast<unsigned long long>(kStop.offset), stop ? "found" : "NOT found",
        static_cast<unsigned long long>(kRelease.offset), release ? "found" : "NOT found",
        static_cast<unsigned long long>(kLookup.offset), lookup ? "found" : "NOT found");
    const bool trigger = Same(base, kPsysTrigger), kind = Same(base, kPsysKindCheck),
               pstop = Same(base, kPsysStop);
    const bool psys = trigger && kind && pstop && release;
    g_psysReady.store(psys ? 1 : 0);
    Log("%s: the game's particle systems %s (trigger +0x%llX %s, kind 0x%X check +0x%llX %s, stop "
        "+0x%llX %s)",
        kName, psys ? "found: the blade's and the aura's fire can be started"
                    : "NOT found (another build?): no particle systems, the drain still heals",
        static_cast<unsigned long long>(kPsysTrigger.offset), trigger ? "found" : "NOT found",
        fxcat::kPsysKind, static_cast<unsigned long long>(kPsysKindCheck.offset), kind ? "found" : "NOT found",
        static_cast<unsigned long long>(kPsysStop.offset), pstop ? "found" : "NOT found");
    Settings s = Current();
    SetProbe(s.probe, s.probeRadius);
}

void Remove() {
    g_probeOn.store(false);
    g_probeHook = {};
    g_psysProbeHook = {};
    g_active.store(false);
    g_ask.store(2);
}

void SetSettings(bool exists, const std::string& text) {
    const Settings s = Parse(exists, text);
    Settings was;
    {
        std::lock_guard lock(g_lock);
        was = g_settings;
        g_settings = s;
    }
    g_on.store(s.on, std::memory_order_relaxed);
    g_clickGesture.store(ClickGesture(s), std::memory_order_relaxed);
    g_cycleOn.store(s.cycle, std::memory_order_relaxed);
    if (s.list && !was.list) g_listAsk.store(true, std::memory_order_relaxed);
    if (s.listSounds && !was.listSounds) g_listSoundsAsk.store(true, std::memory_order_relaxed);
    SetProbe(s.probe, s.probeRadius);
    static bool told = false;
    const bool changed = was.on != s.on || was.timeMs != s.timeMs || was.steal != s.steal ||
                         was.cooldownMs != s.cooldownMs || was.cost != s.cost ||
                         was.blade.count != s.blade.count || was.aura.count != s.aura.count ||
                         was.drain != s.drain || was.sheatheEnds != s.sheatheEnds ||
                         was.bladePoints != s.bladePoints || was.everyMs != s.everyMs ||
                         was.list != s.list || was.cycle != s.cycle || was.cycleFrom != s.cycleFrom ||
                         was.bladeFx != s.bladeFx || was.auraFx != s.auraFx ||
                         was.drainFx != s.drainFx || was.sounds.count != s.sounds.count ||
                         was.listSounds != s.listSounds || was.test != s.test ||
                         was.gesture != s.gesture || was.holdMs != s.holdMs;
    if (!told || changed) {
        told = true;
        Log("%s: chi_homura.txt %s: %s; %s (gesture %s, %.1f s)%s: %.1f s (0: until turned off; %s), %.0f%% of each hit's damage back to Jin, "
            "cooldown %.1f s, %.1f Resolve; blade %s%s, aura %s%s, drain psys %s, %d sound(s) on the "
            "katana, drain sound %016llX, again every %.2f s%s%s%s%s",
            kName, exists ? "there" : "not there (on by default)", s.on ? "ON" : "off",
            s.gesture == Gesture::Sign ? "its hand sign alone"
            : s.gesture == Gesture::Click
                ? "the left grip on the scabbard, the right on the hilt, then a tap of the right stick click"
            : s.gesture == Gesture::Both
                ? "the right trigger held with a sword in the right hand, or the pose and an R3 tap"
            : s.gesture == Gesture::PoseHold
                ? "the left grip on the scabbard, the right on the hilt, then the right trigger held"
                : "the right trigger held with a sword-class weapon in the right hand (not the tanto)",
            GestureName(s.gesture), s.holdMs / 1000.0,
            s.test ? "; TEST: it lights by itself whenever the katana is drawn in the hand (free, no "
                     "cooldown, out at the sheathe)"
                   : "",
            s.timeMs / 1000.0, s.sheatheEnds ? "or until sheathed after a draw" : "sheathing does not end it",
            s.steal * 100.0f, s.cooldownMs / 1000.0, s.cost,
            fxcat::At(s.bladeFx) ? fxcat::At(s.bladeFx)->word : "off",
            s.blade.count ? " (overridden by `effect`)" : "",
            fxcat::At(s.auraFx) ? fxcat::At(s.auraFx)->word : "off",
            s.aura.count ? " (overridden by `aura <hex>`)" : "",
            fxcat::At(s.drainFx) ? fxcat::At(s.drainFx)->word : "none", s.sounds.count,
            static_cast<unsigned long long>(s.drain), s.everyMs / 1000.0, s.probe ? "; PROBE on" : "",
            s.list ? "; LIST" : "", s.listSounds ? "; LIST SOUNDS" : "",
            s.cycle ? "; CYCLE (each R3 tap while it burns: the next particle system on the blade)" : "");
    }
}

// chi_homura.txt's, as Urami uses them while urami.txt is there (no steal, the blade's fire only).
Settings Current() {
    Settings s;
    {
        std::lock_guard lock(g_lock);
        s = g_settings;
    }
    return urami::AdjustChi(s, urami::Current());
}

void Douse(const char* why) {
    if (g_active.load(std::memory_order_relaxed)) g_douse.store(why ? why : "doused", std::memory_order_relaxed);
}

float BurnPower() { return g_burnPower.load(std::memory_order_relaxed); }

bool TakeClick() {
    const uint64_t now = GetTickCount64();
    const bool on = g_on.load(std::memory_order_relaxed);
    const bool fresh = now - g_poseTick.load(std::memory_order_relaxed) <= kPoseFreshMs;
    const bool pose = g_pose.load(std::memory_order_relaxed) && fresh;
    const bool cycling = g_cycleOn.load(std::memory_order_relaxed) &&
                         g_active.load(std::memory_order_relaxed);
    // `gesture trigger` (the default) or `pose`: the tap is the crouch's or Kage-Kubi's, unless `cycle` steps.
    if (!g_clickGesture.load(std::memory_order_relaxed) && !cycling) return false;
    if (!TakesClick(on, pose, cycling)) {
        // Every tap it does not take, and why: it goes on to Kage-Kubi or the crouch.
        Log("%s: the click refused: %s (the tap goes on to Kage-Kubi or the crouch)", kName,
            !on      ? RefuseName(Refuse::Off)
            : !fresh ? "the sword's pose is not fresh (its job is not running)"
                     : PoseName(static_cast<Pose>(g_poseWhy.load(std::memory_order_relaxed))));
        return false;
    }
    g_clickSword.store(false, std::memory_order_relaxed);
    g_click.store(now, std::memory_order_relaxed);
    return true;
}

void TriggerSpent(const char* by) {
    if (!g_triggerSpent.exchange(true, std::memory_order_relaxed)) {
        Log("%s: this right trigger press is not its: %s (the hold waits for a let-go)", kName, by);
    }
}

bool CastFromSign(float power) {
    g_signPower.store(power, std::memory_order_relaxed);
    if (!g_on.load(std::memory_order_relaxed)) {
        Log("%s: a sign asked for it: %s", kName, RefuseName(Refuse::Off));
        jutsu::Say(jutsu::Spell::Urami, jutsu::WhyFor(RefuseName(Refuse::Off)));
        return false;
    }
    g_signClick.store(GetTickCount64(), std::memory_order_relaxed);
    Log("%s: a sign asked for it (no pose needed): the pose job lights it", kName);
    return true;
}

void Drive(uintptr_t base, const Hands& hands, bool riding) {
    const uint64_t now = GetTickCount64();
    Grips g;
    g.weapon = hands.weapon;
    g.known = hands.known;
    g.katanaRight = hands.katanaRight;
    g.inScabbard = hands.inScabbard;
    g.held = hands.held;
    g.hold[0] = hands.scabbard;
    g.hold[1] = hands.hilt;
    for (int side = 0; side < 2; ++side) {
        g.grip[side] = hands.grip[side];
        g.reach[side] = hands.reach[side];
    }
    const Pose why = PoseOf(g);
    const bool pose = why == Pose::Held;
    g_poseWhy.store(static_cast<uint8_t>(why), std::memory_order_relaxed);
    g_pose.store(pose, std::memory_order_relaxed);
    g_poseTick.store(now, std::memory_order_relaxed);
    const Settings s = Current();
    // Each answer's feel (PulsesOf): the pulses still to come.
    static Pulse feel[kMostPulses];
    static int feelCount = 0;
    static uint64_t feelFrom = 0;
    const auto play = [&](Feel f) {
        feelCount = PulsesOf(f, feel);
        feelFrom = now;
    };
    // The cooldown's countdown (2026-12-11, the owner: "it stayed stuck"): after a cooldown
    // refusal the banner counts down each second by itself and ends on "ready" with a light
    // pulse, instead of only showing the seconds when the trigger is held again.
    static uint64_t countdownTo = 0;
    static uint64_t countdownShown = 0;
    if (countdownTo != 0) {
        if (now >= countdownTo) {
            countdownTo = 0;
            countdownShown = 0;
            xr::debugpanellayer::UpdateBanner(std::string(ShownName()) + ": ready", kBannerMs, kBannerYawDeg,
                                              kBannerPitchDeg);
            xr::CuePulse(0.35f, 80);
            Log("%s: the cooldown is over: \"%s: ready\" on the banner", kName, ShownName());
        } else {
            const uint64_t secs = (countdownTo - now + 999) / 1000;
            if (secs != countdownShown) {
                countdownShown = secs;
                xr::debugpanellayer::UpdateBanner(CooldownBanner(countdownTo - now, ShownName()), 1200, kBannerYawDeg,
                                                  kBannerPitchDeg);
            }
        }
    }
    const bool trigger = xr::TriggerHeld(1);
    // The sword's hold (`gesture trigger|both`, the default): the right trigger held `hold` with
    // a sword-class weapon in the right hand, the hand not swinging. No scabbard grip.
    const Wield wield = WieldOf(hands.right);
    {
        static SwordTrigger sword;  // the pose job's thread only
        static Wield toldWield = Wield::Sword;
        const bool spent = g_triggerSpent.exchange(false, std::memory_order_relaxed);
        if (!trigger) toldWield = Wield::Sword;
        const bool armed = s.on && wield == Wield::Sword;
        if (TriggerGesture(s) &&
            sword.Update(now, armed, trigger, Swinging(hands.right), spent, s.holdMs)) {
            g_clickSword.store(true, std::memory_order_relaxed);
            g_click.store(now, std::memory_order_relaxed);
            Log("%s: the right trigger held %.1f s with a sword in the right hand (%s): asked", kName,
                s.holdMs / 1000.0,
                hands.right.katana ? "the katana" : weapontypes::NameOf(hands.right.taken));
        } else if (!TriggerGesture(s)) {
            sword.Update(now, false, false, false, false, s.holdMs);
        } else if (trigger && s.on && wield != Wield::Sword && wield != toldWield) {
            // Once per press: why a held trigger is not Chi-Homura's.
            toldWield = wield;
            Log("%s: the right trigger is held but %s (the hold needs a sword-class weapon)", kName,
                WieldName(wield));
        }
    }
    // The pose's hold (`gesture pose`): the pose and the right trigger together for `hold`.
    {
        static TriggerHold hold;  // the pose job's thread only
        if (PoseGesture(s) && hold.Update(now, s.on && pose, trigger, s.holdMs)) {
            g_clickSword.store(false, std::memory_order_relaxed);
            g_click.store(now, std::memory_order_relaxed);
            Log("%s: the right trigger held %.1f s with the scabbard and the hilt gripped: asked (no "
                "crouch, no R3)", kName, s.holdMs / 1000.0);
        } else if (!PoseGesture(s)) {
            hold.Update(now, false, false, s.holdMs);
        }
    }
    // The feel's later pulses (the cooldown's second tick).
    for (int i = 0; i < feelCount; ++i) {
        if (feel[i].ms != 0 && now - feelFrom >= feel[i].atMs) {
            if (feel[i].both) {
                xr::CuePulse(feel[i].strength, feel[i].ms);
            } else {
                xr::TickPulse(feel[i].strength);
            }
            feel[i].ms = 0;  // played
        }
    }
    const bool dead = realhit::JinIsDead();
    const bool downed = !dead && realhit::JinIsDowned();
    const bool cutscene = clockslot::CutsceneNow(now), menu = clockslot::MenuNow(now);
    // The burn's end.
    {
        Watch w;
        w.now = now;
        w.on = s.on;
        w.known = hands.known;
        w.sheathed = hands.stored;
        w.drawn = hands.held;
        w.dead = dead || downed;
        w.cutscene = cutscene;
        w.menu = menu;
        End end;
        {
            std::lock_guard lock(g_lock);
            end = g_burn.Update(w, s);
        }
        if (end != End::None) {
            EndBurn(EndName(end));
        } else if (g_active.load(std::memory_order_relaxed)) {
            g_activeTick.store(now, std::memory_order_relaxed);
        }
    }
    // Douse (Urami: no Ki left for a burst): out, as the toggle puts it out.
    if (const char* doused = g_douse.exchange(nullptr, std::memory_order_relaxed);
        doused && g_active.load(std::memory_order_relaxed)) {
        bool stopped = false;
        {
            std::lock_guard lock(g_lock);
            stopped = g_burn.Stop(now);
        }
        if (stopped) EndBurn(doused);
    }
    // Urami's hum and whine: a sword in a hand, and the right hand's speed against the body.
    urami::Blade(hands.held || hands.right.taken >= 0, hands.right.speed);
    // `test`: lit by itself whenever the katana is drawn in the hand, kept lit while it stays
    // drawn, out at the sheathe; free, no cooldown, no gesture.
    const bool active = g_active.load(std::memory_order_relaxed);
    if (TestKeeps(s, hands.known, hands.held, active)) {
        std::lock_guard lock(g_lock);
        g_burn.Extend(now);
    } else if (TestLights(s, hands.known, hands.held, active)) {
        Situation in;
        in.now = now;
        in.ready = Jin(base) != 0;
        in.pose = true;
        in.dead = dead;
        in.downed = downed;
        in.cutscene = cutscene;
        in.menu = menu;
        in.mounted = riding;
        in.busy = realhit::Finishing() || kagekubi::Running();
        Refuse refused;
        {
            std::lock_guard lock(g_lock);
            refused = g_burn.Check(in, TestGate(s));
            if (refused == Refuse::None) g_burn.Start(now, true);
        }
        static Refuse told = Refuse::None;
        if (refused != Refuse::None) {
            if (refused != told) {
                told = refused;
                Log("%s: TEST: the katana is drawn but it does not light: %s", kName, RefuseName(refused));
            }
        } else {
            told = Refuse::None;
            g_drains.store(0, std::memory_order_relaxed);
            g_stolenTotal.store(0.0f, std::memory_order_relaxed);
            g_activeTick.store(now, std::memory_order_relaxed);
            g_active.store(true, std::memory_order_relaxed);
            g_ask.store(1, std::memory_order_relaxed);
            xr::CuePulse(0.5f, 80);
            Log("%s: TEST: BEGINS (the katana drawn in the hand): free, no cooldown, it burns while "
                "the katana stays drawn%s", kName,
                g_psysReady.load() == 1 ? "" : "; NO particle systems (the psys code not found)");
        }
    }
    // A sign's ask (CastFromSign) is a click with the pose taken as held.
    const uint64_t signClick = g_signClick.exchange(0, std::memory_order_relaxed);
    uint64_t click = g_click.exchange(0, std::memory_order_relaxed);
    const bool fromSign = signClick != 0 && signClick >= click;
    const bool fromSword = !fromSign && g_clickSword.exchange(false, std::memory_order_relaxed);
    if (fromSign) click = signClick;
    if (!click) return;
    if (now - click > kClickFreshMs) {
        Log("%s: a %s %llu ms old: not taken", kName, fromSign ? "sign's ask" : "click",
            static_cast<unsigned long long>(now - click));
        if (fromSign) jutsu::Refund(jutsu::Spell::ChiHomura, "the sign's ask went stale");
        return;
    }
    if (!fromSign && s.cycle && g_active.load(std::memory_order_relaxed)) {
        {
            std::lock_guard lock(g_lock);
            g_burn.Extend(now);
        }
        g_cycleAsk.fetch_add(1, std::memory_order_relaxed);
        xr::CuePulse(0.4f, 60);
        Log("%s: cycle: the next effect asked (the burn's clock starts again)", kName);
        return;
    }
    // The toggle (the owner, 2026-12-11): its gesture or sign while it burns turns it off.
    if (g_active.load(std::memory_order_relaxed)) {
        bool stopped = false;
        {
            std::lock_guard lock(g_lock);
            stopped = g_burn.Stop(now);
        }
        if (stopped) {
            EndBurn(EndName(End::Toggled));
            xr::CuePulse(0.6f, 160);
            xr::debugpanellayer::ShowBanner(std::string(ShownName()) + ": off", 2000, kBannerYawDeg, kBannerPitchDeg);
            Log("%s: turned off by %s: a pulse and \"%s: off\" on the banner", kName,
                fromSign ? "its sign" : fromSword ? "the sword's trigger hold" : "the click", ShownName());
            return;
        }
    }
    const uintptr_t jin = Jin(base);
    Situation in;
    in.now = now;
    in.ready = jin != 0;
    // The sword's hold needs no pose: its sword in the right hand is its gate.
    in.pose = fromSign || (fromSword ? wield == Wield::Sword : pose);
    in.dead = dead;
    in.downed = downed;
    in.cutscene = cutscene;
    in.menu = menu;
    in.mounted = riding;
    in.busy = realhit::Finishing() || kagekubi::Running();
    float resolve = 0.0f;
    // Ki (KiGame.h): its keys and its cost while on; the game's Resolve with ki.txt `off`.
    const bool infinite = ki::Free();
    in.resolveKnown = !infinite && ki::Read(base, &resolve);
    in.resolve = resolve;
    Settings paying = s;
    paying.cost = ki::Cost(ki::Ability::ChiHomura, s.cost);
    uint64_t left = 0;
    Refuse refused;
    {
        std::lock_guard lock(g_lock);
        refused = g_burn.Check(in, paying, &left);
        if (refused == Refuse::None) g_burn.Start(now, hands.known && hands.held);
    }
    if (refused != Refuse::None) {
        // Never silent: not enough Ki has Ki's own feel and banner (Ki.h); a cooldown two short
        // ticks and the seconds left on the banner (below); anything else one light buzz
        // (2026-12-11: the owner could not tell the cooldown).
        if (refused == Refuse::Resolve) {
            ki::Refuse(ki::Ability::ChiHomura, ki::Refusal::NotEnough, resolve, paying.cost);
        } else {
            play(refused == Refuse::Cooldown ? Feel::Cooldown : Feel::Refused);
        }
        if (fromSign) jutsu::Refund(jutsu::Spell::ChiHomura, RefuseName(refused));
        if (refused == Refuse::Cooldown) {
            const std::string line = CooldownBanner(left, ShownName());
            countdownTo = now + left;
            countdownShown = 0;
            if (!xr::debugpanellayer::UpdateBanner(line, kBannerMs, kBannerYawDeg, kBannerPitchDeg)) {
                Log("%s: the banner is an item's now: \"%s\" not shown", kName, line.c_str());
            }
            Log("%s: the %s refused: %s (%.1f s left; two ticks and \"%s\" on the banner)", kName,
                fromSword ? "sword's trigger hold" : "click", RefuseName(refused), left / 1000.0,
                line.c_str());
        } else if (refused == Refuse::Resolve) {
            Log("%s: the click refused: %s (%.1f of %.1f %s)", kName, RefuseName(refused), resolve,
                paying.cost, ki::Unit());
        } else if (refused == Refuse::NoPose) {
            Log("%s: the click refused: %s (%s)", kName, RefuseName(refused),
                fromSword ? WieldName(wield) : PoseName(why));
        } else {
            Log("%s: the click refused: %s", kName, RefuseName(refused));
        }
        return;
    }
    char cost[96] = "free (Resolve not known: mushin.txt's `resolve at`)";
    if (infinite) {
        std::snprintf(cost, sizeof(cost), "free (%s)", ki::On() ? "ki.txt free" : "infinite_resolve.txt");
    } else if (in.resolveKnown && paying.cost > 0.0f) {
        const bool spent = ki::Pay(base, ki::Ability::ChiHomura, paying.cost);
        std::snprintf(cost, sizeof(cost), spent ? "%.1f %s spent (%.1f -> %.1f)"
                                                : "spending %.1f %s FAILED (%.1f, %.1f)",
                      paying.cost, ki::Unit(), resolve,
                      resolve - paying.cost < 0.0f ? 0.0f : resolve - paying.cost);
    } else if (in.resolveKnown) {
        std::snprintf(cost, sizeof(cost), "free (cost 0)");
    }
    g_drains.store(0, std::memory_order_relaxed);
    g_stolenTotal.store(0.0f, std::memory_order_relaxed);
    g_activeTick.store(now, std::memory_order_relaxed);
    g_active.store(true, std::memory_order_relaxed);
    g_burnPower.store(fromSign ? g_signPower.exchange(1.0f, std::memory_order_relaxed) : 1.0f,
                      std::memory_order_relaxed);
    g_ask.store(1, std::memory_order_relaxed);
    play(Feel::Lit);  // both hands, long and strong: it lights
    // Urami's own synthesized growl (the sign's cast already played it), else the game's focus sound.
    if (!urami::OnLit(fromSign)) gamesound::PlayFocusStart();
    char lasts[48];
    if (s.timeMs > 0) {
        std::snprintf(lasts, sizeof(lasts), "%.1f s", s.timeMs / 1000.0);
    } else {
        std::snprintf(lasts, sizeof(lasts), "until it is turned off");
    }
    Log("%s: BEGINS%s (the katana %s): %s; %s, %.0f%% of each hit's damage back to Jin%s", kName,
        fromSign ? " from a sign" : fromSword ? " from the sword's trigger hold" : "", !hands.known  ? "not known"
        : hands.held  ? "drawn"
        : hands.inScabbard ? "sheathed"
                           : "on the ground",
        cost, lasts,
        s.steal * 100.0f, g_ready.load() == 1 ? "" : "; NO effects (the particle code not found)");
    const float power = g_burnPower.load(std::memory_order_relaxed);
    if (power > 1.0f && s.steal > 0.0f) {
        Log("%s: EMPOWERED (two hands, x%.1f): %.0f%% of each hit's damage back to Jin", kName, power,
            jutsu::EmpoweredShare(s.steal, power) * 100.0f);
    }
}

void GameTick() {
    const uintptr_t base = g_base.load(std::memory_order_relaxed);
    if (!base) return;
    const bool sounds = g_ready.load(std::memory_order_relaxed) == 1;
    const bool psys = g_psysReady.load(std::memory_order_relaxed) == 1;
    const bool effects = sounds || psys;
    const uint64_t now = GetTickCount64();
    const int ask = g_ask.exchange(0, std::memory_order_relaxed);
    const Settings s = Current();
    // Jin's feet for our fire's aura (FlameScene), while it burns or fades.
    if (g_active.load(std::memory_order_relaxed) || g_burning) {
        float feet[3] = {};
        const uintptr_t jin = Jin(base);
        if (jin && ReadValue(jin + kPlace, &feet) && std::isfinite(feet[0] + feet[1] + feet[2])) {
            std::lock_guard lock(g_feetLock);
            std::memcpy(g_feet, feet, sizeof(g_feet));
            g_feetTick = now;
        }
    }
    if (ask == 2 || (g_burning && !g_active.load(std::memory_order_relaxed))) {
        if (effects) StopAll(base, s.fade, "the burn is over");
        g_burning = false;
    }
    // The pose job stalled (a load, a crash guard): no drains, the effects out.
    if (g_active.load(std::memory_order_relaxed) &&
        now - g_activeTick.load(std::memory_order_relaxed) > kActiveFreshMs) {
        g_active.store(false, std::memory_order_relaxed);
        {
            std::lock_guard lock(g_lock);
            Watch w;
            w.now = now;
            w.on = false;
            g_burn.Update(w, s);
        }
        if (effects) StopAll(base, 0.0f, "the pose job stalled");
        Log("%s: ENDS (the pose job stalled)", kName);
        return;
    }
    // The global psys scan (PsysIndexGame.h), started once 10 s after Jin is first there, so the
    // fire is known by the first burn (the tables near Jin hold no psys: bout 243).
    static uint64_t jinSince = 0;
    if (psys && s.on && psysindex::Now() == psysindex::State::Idle) {
        if (!Jin(base)) {
            jinSince = 0;
        } else if (!jinSince) {
            jinSince = now;
        } else if (now - jinSince > 10000) {
            psysindex::Request("Chi-Homura (Jin there 10 s)");
        }
    }
    if (ask == 1 && effects && g_active.load(std::memory_order_relaxed)) Begin(base, s);
    const int cycles = g_cycleAsk.exchange(0, std::memory_order_relaxed);
    if (cycles > 0 && g_burning && psys && s.cycle) CycleOn(base, cycles);
    // `list`: asked at any time, kept until Jin is there (not in the menus).
    if (g_listAsk.load(std::memory_order_relaxed) && Jin(base)) {
        g_listAsk.store(false, std::memory_order_relaxed);
        const uintptr_t jin = Jin(base);
        ReadRows(jin, FindKatana(base, jin));
        g_rowsLogged = false;
        LogRows("`list`");
    }
    if (g_listSoundsAsk.exchange(false, std::memory_order_relaxed)) LogSounds(base);
    if (g_burning && effects) KeepBurning(base, s, now);
    // The drains' effects.
    DrainAt waiting[kMostQueued];
    int n = 0;
    {
        std::lock_guard lock(g_queueLock);
        n = g_queued;
        std::memcpy(waiting, g_queue, sizeof(DrainAt) * static_cast<size_t>(n));
        g_queued = 0;
    }
    if (n && sounds && s.drain && g_drainUse && InLoadedLibrary(base, g_drainUse)) {
        const uintptr_t jin = Jin(base);
        for (int i = 0; i < n && jin; ++i) {
            alignas(16) float at[4];
            std::memcpy(at, waiting[i].at, sizeof(at));
            const uintptr_t handle = CallSpawn(base, jin, g_drainUse, 0, -1, at);
            if (handle) Let(base, handle, Loops(handle), 0.0f);  // a looping one ends at once
        }
    }
    // The drain's particle system (`drain <word>`) on each drained person still standing there:
    // one of his own table's, else Jin's; stopped kDrainFxMs after it began.
    if (psys && g_drainKeptCount) StopDrainFx(base, now, false);
    if (n && psys && g_drainFx) {
        const uintptr_t jin = Jin(base);
        uint64_t hashes[fxcat::kMostNames];
        const int count = fxcat::Hashes(*g_drainFx, hashes, fxcat::kMostNames);
        for (int i = 0; i < n && jin; ++i) {
            const uintptr_t target = waiting[i].target;
            if (!target || VtableRva(base, target) != kPersonVtable) continue;
            uintptr_t res = 0;
            for (int k = 0; k < count && !res; ++k) {
                res = PsysIn(PrefabTable(target), hashes[k]);
                if (!res) res = psyslookup::Find(jin, FindKatana(base, jin), false, hashes[k], nullptr);
            }
            static bool told = false;
            bool kept = false;
            const uintptr_t object = res ? CallPsys(base, res, target, &kept) : 0;
            if (object && kept) {
                if (g_drainKeptCount < kMostDrainFx) {
                    g_drainKept[g_drainKeptCount++] = DrainFx{object, now + kDrainFxMs};
                } else {
                    LetPsys(base, object, true);  // no room: stopped at once
                }
            }
            if (!told) {
                told = true;
                Log("%s: effect: drain `%s` %s on %llX", kName, g_drainFx->word,
                    object ? "STARTED" : res ? "NOT started" : "NOT in his or Jin's prefab table",
                    static_cast<unsigned long long>(target));
            }
        }
    }
}

void OnDamage(uintptr_t target, uintptr_t hit) {
    if (!g_active.load(std::memory_order_relaxed) || urami::On()) return;  // Urami steals nothing
    const uintptr_t base = g_base.load(std::memory_order_relaxed);
    const uintptr_t jin = Jin(base);
    if (!jin || !target || target == jin) return;
    uintptr_t by = 0;
    if (!ReadValue(hit + kHitAttacker, &by) || !by) return;
    if (by != jin && OwnerOfWeapon(base, by) != jin) return;  // Jin's, or his weapon's
    if (VtableRva(base, target) != kPersonVtable) return;      // people only
    const int side = realhit::SideOfPerson(target);
    const int hostile = realhit::HostileSide();
    if (!horde::IsEnemy(side, hostile)) {
        static std::atomic<int> said{0};
        if (said.fetch_add(1, std::memory_order_relaxed) < 8) {
            Log("%s: no drain from %llX: not an enemy by the game's side test (side %d, the "
                "enemies' %d%s)",
                kName, static_cast<unsigned long long>(target), side, hostile,
                hostile == 0 ? ": not learned yet, 2 taken" : "");
        }
        return;  // an ally, no team, or not read: never drained
    }
    float amount = 0.0f, health = 0.0f;
    if (!ReadValue(hit + kHitAmount, &amount) || !ReadValue(target + kHealth, &health)) return;
    const float dealt = Dealt(amount, health);
    if (!(dealt > 0.0f)) return;
    float steal = kStealDefault;
    uint64_t drain = 0;
    {
        std::lock_guard lock(g_lock);
        steal = jutsu::EmpoweredShare(g_settings.steal, g_burnPower.load(std::memory_order_relaxed));
        drain = g_settings.drain || g_settings.drainFx >= 0 ? 1 : 0;  // a sound or a psys to show
    }
    float jinHealth = 0.0f, most = 0.0f;
    if (!ReadValue(jin + kHealth, &jinHealth) || !ReadValue(jin + kMostHealth, &most)) return;
    const float after = Drained(jinHealth, most, dealt, steal);
    const bool wrote = after > jinHealth && WriteFloat(jin + kHealth, after);
    const int count = g_drains.fetch_add(1, std::memory_order_relaxed) + 1;
    if (wrote) {
        float total = g_stolenTotal.load(std::memory_order_relaxed);
        while (!g_stolenTotal.compare_exchange_weak(total, total + (after - jinHealth))) {
        }
        xr::TickPulse(0.45f);
    }
    Log("%s: drain %d: %llX lost %.1f (amount %.1f): Jin %.1f -> %.1f of %.1f%s", kName, count,
        static_cast<unsigned long long>(target), dealt, std::isfinite(amount) ? amount : -1.0f,
        jinHealth, wrote ? after : jinHealth, most,
        wrote ? "" : after > jinHealth ? " (the write FAILED)" : " (already full, or down)");
    float feet[3] = {};
    if (drain && ReadValue(target + kPlace, &feet) && std::isfinite(feet[0])) {
        std::lock_guard lock(g_queueLock);
        if (g_queued < kMostQueued) {
            DrainAt& d = g_queue[g_queued++];
            d.at[0] = feet[0];
            d.at[1] = feet[1];
            d.at[2] = feet[2] + kDrainUp;
            d.at[3] = 1.0f;
            d.target = target;
        }
    }
}

bool Active() { return g_active.load(std::memory_order_relaxed); }

void PoseJobAlive() {
    if (g_active.load(std::memory_order_relaxed)) {
        g_activeTick.store(GetTickCount64(), std::memory_order_relaxed);
    }
}

bool FlameScene(uint64_t now, flame::Scene* out) {
    *out = flame::Scene();
    const Settings s = Current();  // read each image: chi_homura.txt's words apply live
    const bool active = g_active.load(std::memory_order_relaxed);
    // When it lit, when the blade came into the hand, when it went out (the fronts up and down).
    static std::mutex lock;
    static bool was = false;
    static uint64_t litAt = 0, outAt = 0, bladeAt = 0;
    static bool toldBlade = false, toldSheathed = false, toldOff = false;
    static int toldColor = -2;
    std::lock_guard held(lock);
    if (active && !was) {
        litAt = now ? now : 1;
        outAt = 0;
        bladeAt = 0;
        toldBlade = toldSheathed = toldOff = false;
    } else if (!active && was) {
        outAt = now ? now : 1;
    }
    was = active;
    if (!s.on || !litAt) return false;
    const float since = static_cast<float>(now - litAt) / 1000.0f;
    const float after = active ? -1.0f : static_cast<float>(now - outAt) / 1000.0f;
    if (!flame::Showing(after, s.fxDie)) return false;
    const bool gameRuns = g_gameBladeRuns.load(std::memory_order_relaxed);
    if (!OwnFx(s.fx, gameRuns)) {
        if (!toldOff) {
            toldOff = true;
            Log("%s: fx %s: the game's psys burns on the blade: our own fire not drawn", kName,
                FxSourceName(s.fx));
        }
        return false;
    }
    out->strength = 1.0f;
    out->intensity = s.fxIntensity * urami::Flare(now);  // Urami's marks and bursts flare it
    const char* colorName = FxColor(s, out->color, &out->dark, &out->rim);
    if (toldColor != s.fxColor) {
        if (toldColor != -2) Log("%s: fx color %s", kName, colorName);
        toldColor = s.fxColor;
    }
    // The blade, guard to tip, wherever the hand has it this image (RealHit.h: either hand). Its
    // fire runs up it from when it is first in the hand while it burns (lit sheathed: as it is
    // drawn); after an end in the hand (its time) it dies down the blade. Sheathed, it is gone
    // with the blade: no fire floats where the blade was.
    float guard[3], tip[3];
    const bool blade = realhit::HeldBladeEnds(false, guard, tip);
    if (active) {
        if (blade && !bladeAt) bladeAt = now ? now : 1;
        if (!blade) bladeAt = 0;  // put away: it runs up again at the next draw
    }
    float sinceOf[flame::kTongues] = {};
    const float bladeSince = bladeAt ? static_cast<float>(now - bladeAt) / 1000.0f : -1.0f;
    if (blade && bladeAt) {
        out->count = flame::BladeTongues(guard, tip, s.fxPoints, s.fxSize, out->tongue);
        for (int i = 0; i < out->count; ++i) sinceOf[i] = bladeSince;
        const float reach = flame::CoreReach(bladeSince, after, s.fxIgnite, s.fxDie);
        out->core = out->count > 0 && reach > 0.0f;
        std::memcpy(out->coreFrom, guard, sizeof(guard));
        for (int k = 0; k < 3; ++k) out->coreTo[k] = guard[k] + (tip[k] - guard[k]) * reach;
        out->coreRadius = flame::kCoreRadius * s.fxSize;
    }
    const int bladeCount = out->count;
    int aura = 0;
    float feet[3] = {};
    bool feetKnown = false;
    {
        std::lock_guard feetGuard(g_feetLock);
        feetKnown = g_feetTick != 0 && now - g_feetTick <= kFeetFreshMs + (active ? 0 : 2000);
        std::memcpy(feet, g_feet, sizeof(feet));
    }
    if (feetKnown && s.fxAura > 0) {
        const float turn = flame::kAuraTurn * flame::ShaderTime(now);
        aura = flame::AuraTongues(feet, s.fxAura, s.fxSize, turn, out->tongue + out->count);
        for (int i = 0; i < aura; ++i) sinceOf[out->count + i] = since;
        out->count += aura;
    }
    flame::ApplyFronts(out, sinceOf, after, s.fxIgnite, s.fxDie);
    // Urami's marks: small fires on the marked enemies' chests, each in its own slot from the end (so
    // a made frame holds each one to itself), in the slots the blade and the aura leave.
    if (active) {
        flame::Tongue mark[kMarkTongues];
        if (urami::MarkTongues(now, mark, kMarkTongues) > 0) {
            for (int i = 0; i < kMarkTongues && flame::kTongues - 1 - i >= out->count; ++i) {
                out->tongue[flame::kTongues - 1 - i] = mark[i];
            }
            out->count = flame::kTongues;
        }
    }
    if (active && blade && bladeCount > 0 && !toldBlade) {
        toldBlade = true;
        Log("%s: fx own `blood blaze` (our shader, shaders/flame.hlsl) spawned at %d points along the "
            "blade (guard to tip, following it each image; up the blade in %.2f s, down it in %.2f s "
            "at the end) and %d round Jin; color %s, size %.2f, intensity %.2f (fx %s%s)%s", kName,
            bladeCount, s.fxIgnite, s.fxDie, aura, colorName, s.fxSize, s.fxIntensity,
            FxSourceName(s.fx), gameRuns ? ", the game's psys too" : ", no game psys",
            flame::Ready() ? "" : ": BUT its pipeline is NOT made (safe mode, no_flame_pipeline.txt, "
                                  "or a failure: `pipeline:` lines): nothing shows");
    } else if (active && !blade && since > 0.3f && !toldSheathed) {
        toldSheathed = true;
        Log("%s: fx own: the blade is not in a hand (sheathed): %d flame(s) round Jin now%s, the "
            "blade's when it is drawn", kName, aura, feetKnown ? "" : " (his feet not read yet)");
    }
    if (out->count <= 0 && !out->core) out->strength = 0.0f;
    return out->strength > 0.0f;
}

int PsysPlayOnce(uintptr_t jin, uintptr_t entity, uint64_t hash, uintptr_t* object, bool* kept,
                 char* where, size_t whereSize) {
    *object = 0;
    *kept = false;
    if (where && whereSize) where[0] = 0;
    const uintptr_t base = g_base.load(std::memory_order_relaxed);
    if (!base || g_psysReady.load(std::memory_order_relaxed) != 1) return -1;
    psysindex::Want(hash);
    psyslookup::Found f;
    const uintptr_t res = psyslookup::Find(jin, 0, false, hash, &f);
    if (where && whereSize) psyslookup::Describe(f, where, whereSize);
    if (!res) {
        if (f.scanning || psysindex::Now() != psysindex::State::Done) {
            if (psysindex::Now() == psysindex::State::Idle) psysindex::Request("spirit.txt's smoke");
            return 2;
        }
        return 0;
    }
    const uintptr_t made = CallPsys(base, res, entity ? entity : jin, kept);
    if (!made) return -2;
    *object = made;
    return 1;
}

int PsysPlayResource(uintptr_t entity, uintptr_t res, uintptr_t* object, bool* kept) {
    *object = 0;
    *kept = false;
    const uintptr_t base = g_base.load(std::memory_order_relaxed);
    if (!base || g_psysReady.load(std::memory_order_relaxed) != 1) return -1;
    int32_t kind = 0;
    if (!entity || !res || !ReadValue(res + kResKind, &kind) || kind != fxcat::kPsysKind) return 0;
    const uintptr_t made = CallPsys(base, res, entity, kept);
    if (!made) return -2;
    *object = made;
    return 1;
}

int SoundPlayOnce(uintptr_t owner, uint64_t id, const float at[3]) {
    const uintptr_t base = g_base.load(std::memory_order_relaxed);
    if (!base || g_ready.load(std::memory_order_relaxed) != 1) return -1;
    alignas(16) float where[4] = {at[0], at[1], at[2], 1.0f};
    const uintptr_t handle = CallSpawn(base, owner, id, 0, -1, where);
    if (!handle) return 0;
    Let(base, handle, Loops(handle), 0.0f);
    return 1;
}

bool PsysLetGo(uintptr_t object, bool kept) {
    const uintptr_t base = g_base.load(std::memory_order_relaxed);
    if (!base || !object) return false;
    return kept ? LetPsys(base, object, false) : true;
}

// The feature table's row (docs/FEATURE-BASE.md P4): the hub's calls, unchanged, from the table.
namespace {

class TableRowFeature final : public feature::Feature {
public:
    std::string_view Name() const override { return "chihomura"; }
    // The effects: spawned, kept and stopped on the game's thread.
    void OnBlend(const feature::BlendCtx&) override {
        chihomura::GameTick();
    }
    // The game's particle code, found now, logged.
    bool Install(const feature::InstallCtx& c) override {
        chihomura::Install(c.base);
        return true;
    }
    void Remove() override {
        chihomura::Remove();
    }
    // The control thread's reads of this feature's files (P7), at its points (Features.cpp
    // `.reads`), moved from the hub as they were.
    void ReadSwitch(const feature::SwitchView& v) override {
        // chi_homura.txt: Chi-Homura, the blade's life-stealing fire (ChiHomuraGame.h,
        // docs/CHI-HOMURA.md). A development switch: on with no file, "off" in it turns it off.
        {
            switches::Stream file(v.Dir(), L"chi_homura.txt");
            const bool exists = static_cast<bool>(file);
            std::string text;
            if (exists) {
                text.assign(std::istreambuf_iterator<char>(file), std::istreambuf_iterator<char>());
                if (text.size() > 4096) {
                    text.resize(4096);
                }
            }
            chihomura::SetSettings(exists, text);
        }
    }
};
TableRowFeature g_tableRow;

}  // namespace

feature::Feature& TableRow() { return g_tableRow; }

}  // namespace tsv::chihomura
