#include "game/ChiHomuraGame.h"

#include <windows.h>

#include <atomic>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <mutex>

#include <safetyhook.hpp>

#include "common/Log.h"
#include "game/CutsceneSkipGame.h"
#include "game/GameSound.h"
#include "game/InfiniteResolveGame.h"
#include "game/KageKubiGame.h"
#include "game/MushinGame.h"
#include "game/RealHit.h"
#include "xr/HeadTracking.h"

namespace tsv::chihomura {
namespace {

// --- The game's places (build v1053.9.1110.1020; LIFE-FIRE-SKILL-2026-12-06.md) ----------------

constexpr uintptr_t kLocalHero = 0x34DBC30;  // Jin (StandoffWatch.h)
constexpr uintptr_t kMostHealth = 0x1970, kHealth = 0x1974;  // floats (EnemyScan.cpp)
constexpr uintptr_t kPlace = 0x180;           // feet, cm (RealHit.cpp)
constexpr uintptr_t kTeam = 0xB8, kTeamId = 0x4;  // [person+0xB8]+4: the team byte (IntroHorde.h)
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
std::atomic<bool> g_pose{false};
std::atomic<uint8_t> g_poseWhy{static_cast<uint8_t>(Pose::Unknown)};  // PoseOf, for the log
std::atomic<uint64_t> g_poseTick{0};
std::atomic<uint64_t> g_click{0};
std::atomic<bool> g_active{false};
std::atomic<uint64_t> g_activeTick{0};  // the pose job's last look while it burns
constexpr uint64_t kPoseFreshMs = 250;
constexpr uint64_t kClickFreshMs = 500;
constexpr uint64_t kActiveFreshMs = 1000;  // the pose job stalled: no drain, effects stopped

// The game's thread: 1 start asked, 2 stop asked (the pose job asks; GameTick does).
std::atomic<int> g_ask{0};
std::atomic<float> g_stolenTotal{0.0f};
std::atomic<int> g_drains{0};

// The drains' effects waiting for the game's tick (OnDamage runs inside the damage function).
struct DrainAt {
    float at[4];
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

struct Slot {
    uint64_t id = 0;
    bool blade = false;   // on the katana, else on Jin
    float offset[4] = {0.0f, 0.0f, 0.0f, 1.0f};
    int32_t joint = -1;
    uintptr_t kept = 0;   // a looping effect's handle, kept until the end
    uint64_t last = 0;    // when a one-shot was last spawned
    bool told = false;
    bool tell = false;    // the first point of its effect: its spawn is logged
};
constexpr int kMostSlots = kMostIds * kBladePointsMost + kMostIds;
Slot g_slots[kMostSlots];
int g_slotCount = 0;
bool g_burning = false;  // the game's thread's own view
uintptr_t g_bladeOn = 0;  // the katana the blade's effects were put on

void StopAll(uintptr_t base, float fade, const char* why) {
    int stopped = 0;
    for (int i = 0; i < g_slotCount; ++i) {
        if (g_slots[i].kept) {
            stopped += Let(base, g_slots[i].kept, true, fade);
            g_slots[i].kept = 0;
        }
    }
    if (g_burning) {
        Log("%s: the effects stopped (%s): %d kept effect(s) faded over %.1f s", kName, why,
            stopped, fade);
    }
    g_slotCount = 0;
    g_burning = false;
    g_bladeOn = 0;
}

// --- The library's list (`list`, `cycle`, the picks by name; the game's thread only) -----------

struct Listed {
    uint64_t id;
    uint64_t second;   // the entry's other 8 bytes
    uintptr_t record;  // its runtime record, or 0
    char name[64];     // a name or a path found in the entry or its record, or ""
};
constexpr int kMostListed = 2048;
Listed g_list[kMostListed];
int g_listCount = 0;
int g_listNamed = 0;
uintptr_t g_listEntries = 0;  // the entries the list was read from (a new library: read again)
int32_t g_listFrom = 0;       // and their count
bool g_listLogged = false;
int g_cycleAt = -1;           // `cycle`: the library's index on the blade now
int g_cycleFromUsed = -1;     // the `cycle <n>` already applied
std::atomic<int> g_cycleAsk{0};
std::atomic<bool> g_listAsk{false};
std::atomic<bool> g_cycleOn{false};
uint64_t g_drainUse = 0;      // the drain's effect this burn (named, picked, or the blood shot)

// A name at `address`, read with a guard. No C++ objects (Read's __try is its own).
bool NameAt(uintptr_t address, char* out, size_t size) {
    if (address < 0x10000 || address > 0x7FFFFFFFFFFFull) return false;
    char bytes[64] = {};
    size_t got = sizeof(bytes);
    if (!Read(address, bytes, got)) {
        got = 24;  // a short name just before the end of its page
        if (!Read(address, bytes, got)) return false;
    }
    return LooksLikeName(bytes, got, out, size);
}

// A name for an entry: its other 8 bytes as a pointer, then the record's first 0x100 bytes, in
// place, as pointers to text, or as pointers to the game's counted strings (the text at +4).
void FindName(uint64_t second, uintptr_t record, char* out, size_t size) {
    out[0] = 0;
    if (NameAt(static_cast<uintptr_t>(second), out, size)) return;
    uint8_t bytes[0x100];
    if (!record || !Read(record, bytes, sizeof(bytes))) return;
    for (size_t off = 0; off < sizeof(bytes); off += 8) {
        if (LooksLikeName(reinterpret_cast<const char*>(bytes + off), sizeof(bytes) - off, out,
                          size)) {
            return;
        }
    }
    for (size_t off = 0; off + 8 <= sizeof(bytes); off += 8) {
        uint64_t q = 0;
        std::memcpy(&q, bytes + off, sizeof(q));
        if (NameAt(static_cast<uintptr_t>(q), out, size) ||
            NameAt(static_cast<uintptr_t>(q) + 4, out, size)) {
            return;
        }
    }
    out[0] = 0;
}

// The library read into g_list (again only when it changed). False when it cannot be read.
bool ReadLibrary(uintptr_t base) {
    uintptr_t lib = 0, table = 0, entries = 0, records = 0;
    int32_t count = 0;
    if (!ReadValue(base + kLibrary, &lib) || !ReadValue(lib + kLibTable, &table) ||
        !ReadValue(table + kLibEntries, &entries) || !ReadValue(table + kLibCount, &count) ||
        count <= 0 || count > kLibMost || entries < 0x10000) {
        return false;
    }
    if (entries == g_listEntries && count == g_listFrom && g_listCount > 0) return true;
    ReadValue(lib + kLibRecords, &records);
    g_listEntries = entries;
    g_listFrom = count;
    g_listCount = 0;
    g_listNamed = 0;
    g_listLogged = false;
    g_cycleAt = -1;
    const int n = count < kMostListed ? count : kMostListed;
    for (int i = 0; i < n; ++i) {
        uint64_t entry[2] = {};
        if (!Read(entries + static_cast<uintptr_t>(i) * 16, entry, sizeof(entry))) break;
        Listed& l = g_list[g_listCount++];
        l.id = entry[0];
        l.second = entry[1];
        l.record = 0;
        if (records >= 0x10000) ReadValue(records + static_cast<uintptr_t>(i) * 8, &l.record);
        FindName(l.second, l.record, l.name, sizeof(l.name));
        if (l.name[0]) ++g_listNamed;
    }
    return g_listCount > 0;
}

const char* ListedName(uint64_t id) {
    for (int i = 0; i < g_listCount; ++i) {
        if (g_list[i].id == id) return g_list[i].name[0] ? g_list[i].name : "no name";
    }
    return g_listCount ? "not listed" : "no name";
}

// Every effect in the library, once a library (`list`, or by itself when none is named).
void LogLibrary(const char* why) {
    if (g_listLogged) return;
    g_listLogged = true;
    Log("%s: list (%s): the library holds %d effect(s), %d listed, %d with a name found", kName,
        why, g_listFrom, g_listCount, g_listNamed);
    for (int i = 0; i < g_listCount; ++i) {
        const Listed& l = g_list[i];
        Log("%s: list %d/%d: %016llX (%s) [+8 %016llX, record %llX]", kName, i, g_listCount,
            static_cast<unsigned long long>(l.id), l.name[0] ? l.name : "no name",
            static_cast<unsigned long long>(l.second), static_cast<unsigned long long>(l.record));
    }
    if (g_listNamed == 0) {
        Log("%s: list: NO names in the library. To find the fire: `cycle` in chi_homura.txt, "
            "light it, draw the sword, and each R3 tap puts the next effect on the blade "
            "(`Chi-Homura: cycle i/n: blade <hex>`); then `effect <hex>` (and `aura <hex>`) for the "
            "ones that look right",
            kName);
    }
}

// The best effect by its name for a place, or 0.
uint64_t Pick(Place place, int* scoreOut) {
    uint64_t best = 0;
    int bestScore = 0;
    for (int i = 0; i < g_listCount; ++i) {
        const int score = NameScore(g_list[i].name, place);
        if (score > bestScore) {
            bestScore = score;
            best = g_list[i].id;
        }
    }
    *scoreOut = bestScore;
    return best;
}

void Begin(uintptr_t base, const Settings& s) {
    StopAll(base, 0.0f, "a new burn");
    g_slotCount = 0;
    int32_t libraryCount = -1;
    InLoadedLibrary(base, 0, &libraryCount);
    char used[640];
    int at = std::snprintf(used, sizeof(used), "the library holds %d effect(s);", libraryCount);
    auto add = [&](uint64_t id, bool blade, float z, int32_t joint, bool tell) {
        if (g_slotCount >= kMostSlots) return;
        Slot& slot = g_slots[g_slotCount++];
        slot = Slot{};
        slot.id = id;
        slot.blade = blade;
        slot.offset[2] = z;
        slot.joint = joint;
        slot.tell = tell;
    };
    auto addBlade = [&](uint64_t id) {
        for (int p = 0; p < s.bladePoints; ++p) {
            add(id, true, BladePoint(p, s.bladePoints, s.bladeFrom, s.bladeTo), s.bladeJoint, p == 0);
        }
    };
    auto note = [&](const char* text) {
        if (at > 0 && at < static_cast<int>(sizeof(used)) - 128) {
            at += std::snprintf(used + at, sizeof(used) - at, "%s", text);
        }
    };
    // The list: for `list`, `cycle`, and the picks when nothing is named.
    const bool unnamed = s.blade.count == 0 || s.aura.count == 0;
    const bool listed = (s.list || s.cycle || unnamed) && ReadLibrary(base);
    if (listed && (s.list || unnamed)) {
        LogLibrary(s.list ? "`list`" : "no effect named");
    }
    if (s.cycle && listed) {
        if (s.cycleFrom >= 0 && s.cycleFrom != g_cycleFromUsed) {
            g_cycleFromUsed = s.cycleFrom;
            g_cycleAt = s.cycleFrom < g_listCount ? s.cycleFrom : g_listCount - 1;
        } else if (g_cycleAt < 0) {
            g_cycleAt = CycleNext(-1, g_listCount);
        }
        const Listed& l = g_list[g_cycleAt];
        Log("%s: cycle %d/%d: blade %016llX (%s): each R3 tap while it burns puts the next one on",
            kName, g_cycleAt, g_listCount, static_cast<unsigned long long>(l.id),
            l.name[0] ? l.name : "no name");
        addBlade(l.id);
        note(" CYCLE on the blade;");
    }
    for (int k = 0; k < s.blade.count && !s.cycle; ++k) {
        const uint64_t id = s.blade.id[k];
        const bool loaded = InLoadedLibrary(base, id);
        char text[96];
        std::snprintf(text, sizeof(text), " blade %016llX %s;", static_cast<unsigned long long>(id),
                      loaded ? "loaded" : "NOT in the library (not spawned)");
        note(text);
        if (loaded) addBlade(id);
    }
    for (int k = 0; k < s.aura.count; ++k) {
        const uint64_t id = s.aura.id[k];
        const bool loaded = InLoadedLibrary(base, id);
        char text[96];
        std::snprintf(text, sizeof(text), " aura %016llX %s;", static_cast<unsigned long long>(id),
                      loaded ? "loaded" : "NOT in the library (not spawned)");
        note(text);
        if (loaded) add(id, false, s.auraUp, s.auraJoint, true);
    }
    // Nothing named: the best by name, when the library has names.
    int score = 0;
    if (s.blade.count == 0 && !s.cycle && listed) {
        const uint64_t id = Pick(Place::Blade, &score);
        if (id) {
            Log("%s: effect: blade %016llX (%s) picked by its name (score %d)", kName,
                static_cast<unsigned long long>(id), ListedName(id), score);
            addBlade(id);
        } else {
            Log("%s: effect: blade none picked (no name fits: `cycle` finds one)", kName);
        }
    }
    if (s.aura.count == 0 && listed) {
        const uint64_t id = Pick(Place::Aura, &score);
        if (id) {
            Log("%s: effect: aura %016llX (%s) picked by its name (score %d)", kName,
                static_cast<unsigned long long>(id), ListedName(id), score);
            add(id, false, s.auraUp, s.auraJoint, true);
        } else {
            Log("%s: effect: aura none picked (no name fits)", kName);
        }
    }
    g_drainUse = s.drain && InLoadedLibrary(base, s.drain) ? s.drain : 0;
    if (!g_drainUse && s.drain == kBloodShot && listed) {
        const uint64_t id = Pick(Place::Drain, &score);
        if (id) {
            g_drainUse = id;
            Log("%s: effect: drain %016llX (%s) picked by its name (score %d)", kName,
                static_cast<unsigned long long>(id), ListedName(id), score);
        }
    }
    g_burning = true;
    Log("%s: the effects: %s%s%s", kName, used,
        s.blade.count || s.cycle ? "" : " no blade effect named (FALLBACK: `effect <hex>` in chi_homura.txt, or `cycle`);",
        s.aura.count ? "" : " no aura effect named (FALLBACK: `aura <hex>` in chi_homura.txt);");
    Log("%s: the drain's effect on each drained enemy: %s %016llX", kName,
        !s.drain                   ? "none (drain 0)"
        : g_drainUse == kBloodShot ? "the game's blood shot (the FALLBACK: `drain <hex>` names another)"
        : g_drainUse == s.drain    ? "the one chi_homura.txt names"
        : g_drainUse               ? "picked by its name"
                                   : "NOT in the library: none",
        static_cast<unsigned long long>(g_drainUse));
}

// `cycle`: the blade's effect swapped for the library's next one (an R3 tap while it burns).
void CycleOn(uintptr_t base, const Settings& s, int steps) {
    if (g_listCount <= 0) return;
    int kept = 0;
    for (int i = 0; i < g_slotCount; ++i) {
        if (!g_slots[i].blade) g_slots[kept++] = g_slots[i];
        else if (g_slots[i].kept) Let(base, g_slots[i].kept, true, 0.0f);
    }
    g_slotCount = kept;
    for (int k = 0; k < steps; ++k) g_cycleAt = CycleNext(g_cycleAt, g_listCount);
    const Listed& l = g_list[g_cycleAt];
    Log("%s: cycle %d/%d: blade %016llX (%s)", kName, g_cycleAt, g_listCount,
        static_cast<unsigned long long>(l.id), l.name[0] ? l.name : "no name");
    for (int p = 0; p < s.bladePoints && g_slotCount < kMostSlots; ++p) {
        Slot& slot = g_slots[g_slotCount++];
        slot = Slot{};
        slot.id = l.id;
        slot.blade = true;
        slot.offset[2] = BladePoint(p, s.bladePoints, s.bladeFrom, s.bladeTo);
        slot.joint = s.bladeJoint;
        slot.tell = p == 0;
    }
}

void KeepBurning(uintptr_t base, const Settings& s, uint64_t now) {
    const uintptr_t jin = Jin(base);
    if (!jin) return;
    const uintptr_t katana = FindKatana(base, jin);
    if (katana != g_bladeOn) {
        // Another katana (or none): the blade's kept effects belong to the old one.
        for (int i = 0; i < g_slotCount; ++i) {
            if (g_slots[i].blade && g_slots[i].kept) {
                Let(base, g_slots[i].kept, true, s.fade);
                g_slots[i].kept = 0;
            }
        }
        if (g_bladeOn || katana) {
            Log("%s: the katana is %llX%s", kName, static_cast<unsigned long long>(katana),
                katana ? "" : " (not found: no blade effects)");
        }
        g_bladeOn = katana;
    }
    for (int i = 0; i < g_slotCount; ++i) {
        Slot& slot = g_slots[i];
        if (slot.kept) continue;
        const uintptr_t entity = slot.blade ? katana : jin;
        if (!entity || !Due(now, slot.last, s.everyMs)) continue;
        alignas(16) float offset[4];
        std::memcpy(offset, slot.offset, sizeof(offset));
        // A joint index on the katana object crashed the game (bout 230, 12:16:05: "blade joint
        // 637", Jin's hand joint, read past the katana's own few joints). The katana's effects
        // always go on its origin; joints are only for effects on Jin, whose rig has them.
        if (slot.blade && slot.joint >= 0) {
            static bool said = false;
            if (!said) {
                said = true;
                Log("%s: blade joint %d refused: the katana object has no such joint (its effects go on "
                    "its origin, joint -1)", kName, slot.joint);
            }
            slot.joint = -1;
        }
        const uintptr_t handle = CallSpawn(base, jin, slot.id, entity, slot.joint, offset);
        slot.last = now ? now : 1;
        const bool loops = handle && Loops(handle);
        if (!slot.told) {
            slot.told = true;
            if (slot.tell) {
                Log("%s: effect: %s %016llX (%s) %s on %llX joint %d, %.0f cm along%s", kName,
                    slot.blade ? "blade" : "aura", static_cast<unsigned long long>(slot.id),
                    ListedName(slot.id), handle ? "spawned" : "NOT spawned (no handle or an exception)",
                    static_cast<unsigned long long>(entity), slot.joint, slot.offset[2],
                    !handle ? "" : loops ? ": it loops, kept to the end" : ": a one-shot, spawned again "
                                                                          "while it burns");
            }
        }
        if (!handle) continue;
        if (loops) {
            slot.kept = handle;
        } else {
            Let(base, handle, false, 0.0f);
        }
    }
}

// The probe (chi_homura.txt `probe`, read only): each new effect spawned on Jin, his things, by
// him or near him, logged once.
safetyhook::MidHook g_probeHook;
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
    Log("%s: probe: effect %016llX %s: entity %llX (vt +0x%llX), joint %d, %s (%.0f, %.0f, %.0f)%s, "
        "owner %llX%s, tag \"%s\", from +0x%llX",
        kName, static_cast<unsigned long long>(effect), SeenName(seen),
        static_cast<unsigned long long>(entity),
        static_cast<unsigned long long>(entity ? VtableRva(base, entity) : 0), joint,
        entity ? "offset" : "at", placeRead ? at[0] : 0.0f, placeRead ? at[1] : 0.0f,
        placeRead ? at[2] : 0.0f, distance >= 0.0f ? " near Jin" : "",
        static_cast<unsigned long long>(owner), owner == jin ? " (Jin)" : "", tag,
        static_cast<unsigned long long>(returnTo > base ? returnTo - base : 0));
}

void SetProbe(bool on, float radius) {
    g_probeRadius.store(radius, std::memory_order_relaxed);
    const uintptr_t base = g_base.load(std::memory_order_relaxed);
    if (on && !g_probeHook && base && g_ready.load() == 1) {
        g_probeHook = safetyhook::create_mid(reinterpret_cast<void*>(base + kSpawn.offset), &OnSpawn);
        Log("%s: probe: the game's particle spawn (+0x%llX) %s", kName,
            static_cast<unsigned long long>(kSpawn.offset),
            g_probeHook ? "watched: each new effect on Jin, his things or near him is logged once"
                        : "NOT hooked (no probe)");
    }
    if (on != g_probeOn.exchange(on, std::memory_order_relaxed)) {
        if (on && !g_probeHook) {
            Log("%s: probe asked, but the particle spawn is not found: nothing to watch", kName);
        } else if (!on) {
            Log("%s: probe off", kName);
        }
    }
}

void EndBurn(const char* why) {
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
    Log("%s: the game's particle code %s (spawn +0x%llX %s, stop +0x%llX %s, release +0x%llX %s, "
        "library lookup +0x%llX %s)",
        kName, ready ? "found: the blade's, the aura's and the drain's effects can be played"
                     : "NOT found (another build?): no effects, the drain still heals",
        static_cast<unsigned long long>(kSpawn.offset), spawn ? "found" : "NOT found",
        static_cast<unsigned long long>(kStop.offset), stop ? "found" : "NOT found",
        static_cast<unsigned long long>(kRelease.offset), release ? "found" : "NOT found",
        static_cast<unsigned long long>(kLookup.offset), lookup ? "found" : "NOT found");
    Settings s = Current();
    SetProbe(s.probe, s.probeRadius);
}

void Remove() {
    g_probeOn.store(false);
    g_probeHook = {};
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
    g_cycleOn.store(s.cycle, std::memory_order_relaxed);
    if (s.list && !was.list) g_listAsk.store(true, std::memory_order_relaxed);
    SetProbe(s.probe, s.probeRadius);
    static bool told = false;
    const bool changed = was.on != s.on || was.timeMs != s.timeMs || was.steal != s.steal ||
                         was.cooldownMs != s.cooldownMs || was.cost != s.cost ||
                         was.blade.count != s.blade.count || was.aura.count != s.aura.count ||
                         was.drain != s.drain || was.sheatheEnds != s.sheatheEnds ||
                         was.bladePoints != s.bladePoints || was.everyMs != s.everyMs ||
                         was.list != s.list || was.cycle != s.cycle || was.cycleFrom != s.cycleFrom;
    if (!told || changed) {
        told = true;
        Log("%s: chi_homura.txt %s: %s; the left grip on the scabbard, the right on the hilt, then "
            "a tap of the right stick click: %.1f s (%s), %.0f%% of each hit's damage back to Jin, "
            "cooldown %.1f s, %.1f Resolve; blade effect(s) %d at %d point(s) %.0f-%.0f cm, aura "
            "effect(s) %d, drain %016llX, one-shots again every %.2f s%s%s%s",
            kName, exists ? "there" : "not there (on by default)", s.on ? "ON" : "off",
            s.timeMs / 1000.0, s.sheatheEnds ? "or until sheathed after a draw" : "sheathing does not end it",
            s.steal * 100.0f, s.cooldownMs / 1000.0, s.cost, s.blade.count, s.bladePoints,
            s.bladeFrom, s.bladeTo, s.aura.count, static_cast<unsigned long long>(s.drain),
            s.everyMs / 1000.0, s.probe ? "; PROBE on" : "", s.list ? "; LIST" : "",
            s.cycle ? "; CYCLE (each R3 tap while it burns: the next effect on the blade)" : "");
    }
}

Settings Current() {
    std::lock_guard lock(g_lock);
    return g_settings;
}

bool TakeClick() {
    const uint64_t now = GetTickCount64();
    const bool on = g_on.load(std::memory_order_relaxed);
    const bool fresh = now - g_poseTick.load(std::memory_order_relaxed) <= kPoseFreshMs;
    const bool pose = g_pose.load(std::memory_order_relaxed) && fresh;
    const bool cycling = g_cycleOn.load(std::memory_order_relaxed) &&
                         g_active.load(std::memory_order_relaxed);
    if (!TakesClick(on, pose, cycling)) {
        // Every tap it does not take, and why: it goes on to Kage-Kubi or the crouch.
        Log("%s: the click refused: %s (the tap goes on to Kage-Kubi or the crouch)", kName,
            !on      ? RefuseName(Refuse::Off)
            : !fresh ? "the sword's pose is not fresh (its job is not running)"
                     : PoseName(static_cast<Pose>(g_poseWhy.load(std::memory_order_relaxed))));
        return false;
    }
    g_click.store(now, std::memory_order_relaxed);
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
    const uint64_t click = g_click.exchange(0, std::memory_order_relaxed);
    if (!click) return;
    if (now - click > kClickFreshMs) {
        Log("%s: a click %llu ms old: not taken", kName, static_cast<unsigned long long>(now - click));
        return;
    }
    if (s.cycle && g_active.load(std::memory_order_relaxed)) {
        {
            std::lock_guard lock(g_lock);
            g_burn.Extend(now);
        }
        g_cycleAsk.fetch_add(1, std::memory_order_relaxed);
        xr::CuePulse(0.4f, 60);
        Log("%s: cycle: the next effect asked (the burn's clock starts again)", kName);
        return;
    }
    const uintptr_t jin = Jin(base);
    Situation in;
    in.now = now;
    in.ready = jin != 0;
    in.pose = pose;
    in.dead = dead;
    in.downed = downed;
    in.cutscene = cutscene;
    in.menu = menu;
    in.mounted = riding;
    in.busy = realhit::Finishing() || kagekubi::Running();
    float resolve = 0.0f;
    const bool infinite = infiniteresolve::On();
    in.resolveKnown = !infinite && mushin::ReadJinResolve(base, &resolve);
    in.resolve = resolve;
    uint64_t left = 0;
    Refuse refused;
    {
        std::lock_guard lock(g_lock);
        refused = g_burn.Check(in, s, &left);
        if (refused == Refuse::None) g_burn.Start(now, hands.known && hands.held);
    }
    if (refused != Refuse::None) {
        xr::CuePulse(0.25f, 60);  // a light buzz: not now
        if (refused == Refuse::Cooldown) {
            Log("%s: the click refused: %s (%.1f s left)", kName, RefuseName(refused), left / 1000.0);
        } else if (refused == Refuse::Resolve) {
            Log("%s: the click refused: %s (%.1f of %.1f)", kName, RefuseName(refused), resolve, s.cost);
        } else if (refused == Refuse::NoPose) {
            Log("%s: the click refused: %s (%s)", kName, RefuseName(refused), PoseName(why));
        } else {
            Log("%s: the click refused: %s", kName, RefuseName(refused));
        }
        return;
    }
    char cost[96] = "free (Resolve not known: mushin.txt's `resolve at`)";
    if (infinite) {
        std::snprintf(cost, sizeof(cost), "free (infinite_resolve.txt)");
    } else if (in.resolveKnown && s.cost > 0.0f) {
        const bool spent = mushin::SpendJinResolve(base, s.cost);
        std::snprintf(cost, sizeof(cost), spent ? "%.1f Resolve spent (%.1f -> %.1f)"
                                                : "spending %.1f Resolve FAILED (%.1f, %.1f)",
                      s.cost, resolve, resolve - s.cost < 0.0f ? 0.0f : resolve - s.cost);
    } else if (in.resolveKnown) {
        std::snprintf(cost, sizeof(cost), "free (cost 0)");
    }
    g_drains.store(0, std::memory_order_relaxed);
    g_stolenTotal.store(0.0f, std::memory_order_relaxed);
    g_activeTick.store(now, std::memory_order_relaxed);
    g_active.store(true, std::memory_order_relaxed);
    g_ask.store(1, std::memory_order_relaxed);
    xr::CuePulse(0.8f, 160);  // both hands: it lights
    gamesound::PlayFocusStart();
    Log("%s: BEGINS (the sword %s): %s; %.1f s, %.0f%% of each hit's damage back to Jin%s", kName,
        !hands.known  ? "not known"
        : hands.held  ? "drawn"
        : hands.inScabbard ? "sheathed"
                           : "on the ground",
        cost, s.timeMs / 1000.0,
        s.steal * 100.0f, g_ready.load() == 1 ? "" : "; NO effects (the particle code not found)");
}

void GameTick() {
    const uintptr_t base = g_base.load(std::memory_order_relaxed);
    if (!base) return;
    const bool effects = g_ready.load(std::memory_order_relaxed) == 1;
    const uint64_t now = GetTickCount64();
    const int ask = g_ask.exchange(0, std::memory_order_relaxed);
    const Settings s = Current();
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
    if (ask == 1 && effects && g_active.load(std::memory_order_relaxed)) Begin(base, s);
    const int cycles = g_cycleAsk.exchange(0, std::memory_order_relaxed);
    if (cycles > 0 && g_burning && effects && s.cycle) CycleOn(base, s, cycles);
    // `list`: asked at any time, kept until the library can be read (not loaded in the menus).
    if (g_listAsk.load(std::memory_order_relaxed) && effects && ReadLibrary(base)) {
        g_listAsk.store(false, std::memory_order_relaxed);
        g_listLogged = false;
        LogLibrary("`list`");
    }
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
    if (n && effects && s.drain && g_drainUse && InLoadedLibrary(base, g_drainUse)) {
        const uintptr_t jin = Jin(base);
        for (int i = 0; i < n && jin; ++i) {
            alignas(16) float at[4];
            std::memcpy(at, waiting[i].at, sizeof(at));
            const uintptr_t handle = CallSpawn(base, jin, g_drainUse, 0, -1, at);
            if (handle) Let(base, handle, Loops(handle), 0.0f);  // a looping one ends at once
        }
    }
}

void OnDamage(uintptr_t target, uintptr_t hit) {
    if (!g_active.load(std::memory_order_relaxed)) return;
    const uintptr_t base = g_base.load(std::memory_order_relaxed);
    const uintptr_t jin = Jin(base);
    if (!jin || !target || target == jin) return;
    uintptr_t by = 0;
    if (!ReadValue(hit + kHitAttacker, &by) || !by) return;
    if (by != jin && OwnerOfWeapon(base, by) != jin) return;  // Jin's, or his weapon's
    if (VtableRva(base, target) != kPersonVtable) return;      // people only
    uintptr_t jinTeam = 0, targetTeam = 0;
    uint8_t jinId = 0, targetId = 0;
    if (!ReadValue(jin + kTeam, &jinTeam) || !ReadValue(target + kTeam, &targetTeam) ||
        !ReadValue(jinTeam + kTeamId, &jinId) || !ReadValue(targetTeam + kTeamId, &targetId) ||
        jinId == targetId) {
        return;  // an ally, or a team not read: never drained
    }
    float amount = 0.0f, health = 0.0f;
    if (!ReadValue(hit + kHitAmount, &amount) || !ReadValue(target + kHealth, &health)) return;
    const float dealt = Dealt(amount, health);
    if (!(dealt > 0.0f)) return;
    float steal = kStealDefault;
    uint64_t drain = 0;
    {
        std::lock_guard lock(g_lock);
        steal = g_settings.steal;
        drain = g_settings.drain;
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
        }
    }
}

bool Active() { return g_active.load(std::memory_order_relaxed); }

}  // namespace tsv::chihomura
