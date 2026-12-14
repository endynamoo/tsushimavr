#include "game/LegendsEnemiesGame.h"
#include "core/PerfHook.h"  // perf/game-thread

#include <windows.h>

#include <intrin.h>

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
#include "debug/DebugTools.h"
#include "feature/Feature.h"
#include "game/AnimalKind.h"
#include "game/EliteBoss.h"
#include "game/GameMove.h"
#include "game/HitsToKillGame.h"
#include "game/LegendsEnemies.h"
#include "game/LegendsLooks.h"
#include "game/MoreEnemies.h"
#include "game/OniMasks.h"
#include "game/OniMasksGame.h"
#include "game/PsysLookupGame.h"
#include "game/SpawnSystem.h"

namespace tsv::legends {
namespace {

// --- The game's places (build v1053.9.1110.1020; LEGENDS-ENEMIES-RESEARCH-2026-12-07.md) -----

constexpr uintptr_t kHealth = 0x1974;  // float (EnemyScan.cpp)
constexpr uintptr_t kHitAmount = 0x94;  // the damage function's hit: below 0 is damage
constexpr uintptr_t kHitFlags = 0x90;   // its flags (kModHitFlag: the mod's own hit)
constexpr uintptr_t kMostHealth = 0x1970;  // float, before kHealth

// SetArchetype(person, archetype): mov [rsp+0x10],rsi; push rdi; sub rsp,0x20; mov rdi,rcx;
// mov esi,edx; mov ecx,[rcx+0x3E84] (Signatures.h "SetArchetype", 21 bytes, no wildcards).
constexpr uintptr_t kSetArchetype = 0x69DE50;
constexpr uint8_t kSetArchetypeCode[] = {0x48, 0x89, 0x74, 0x24, 0x10, 0x57, 0x48,
                                         0x83, 0xEC, 0x20, 0x48, 0x8B, 0xF9, 0x8B,
                                         0xF2, 0x8B, 0x89, 0x84, 0x3E, 0x00, 0x00};
// The flags of an archetype (+0xB3E4B0): cmp ecx,-1; jne; xor eax,eax; ret; movsxd rax,ecx;
// lea rcx,[+0x1821E80]; mov eax,[rcx+rax*4]; ret. Its table is the one AnimalKind.h pins.
constexpr uintptr_t kFlagsOf = 0xB3E4B0;
constexpr uint8_t kFlagsOfCode[] = {0x83, 0xF9, 0xFF, 0x75, 0x03, 0x33, 0xC0, 0xC3,
                                    0x48, 0x63, 0xC1, 0x48, 0x8D, 0x0D, 0xBE, 0x39,
                                    0xCE, 0x00, 0x8B, 0x04, 0x81, 0xC3};

// ArchetypeData(archetype) +0xB60FD0: mov rax,[+0x35044E0]; test rax,rax; je; cmp ecx,0x51; ja;
// mov rax,[rax+0x80]; movsxd rcx,ecx; mov rax,[rax+rcx*8]; ret (else -1). Probe P1 reads the
// same table itself, only if these bytes are as here: nothing of the game is called.
constexpr uintptr_t kArchetypeData = 0xB60FD0;
constexpr uint8_t kArchetypeDataCode[] = {0x48, 0x8B, 0x05, 0x09, 0x35, 0x9A, 0x02, 0x48,
                                          0x85, 0xC0, 0x74, 0x14, 0x83, 0xF9, 0x51, 0x77,
                                          0x0F, 0x48, 0x8B, 0x80, 0x80, 0x00, 0x00, 0x00,
                                          0x48, 0x63, 0xC9, 0x48, 0x8B, 0x04, 0xC8, 0xC3};
constexpr uintptr_t kDataRoot = 0x35044E0, kDataTable = 0x80;
constexpr uintptr_t kDataHandle = 0x3FE8;  // in a person: his archetype's data (SetArchetype)

using SetArchetypeFn = void (*)(uintptr_t person, int32_t archetype);

std::atomic<uintptr_t> g_base{0};
std::atomic<bool> g_ready{false};    // the code and the flags as expected
std::atomic<bool> g_faulted{false};  // a call faulted: off until the game restarts
std::atomic<int> g_swapped{0};       // records in the book (OnDamage's quick test)
uint64_t g_salt = 0;

std::mutex g_settingsLock;
Settings g_settings;
bool g_settingsKnown = false;

std::mutex g_lock;  // the book and the seen list (the game's thread; the damage hook too)
Book g_book;
Seen g_seen;
// Oni called by name (CallOni: oni.txt's groups, the fortress). Its own lock: the callers hold
// the spawn system's, and nothing under g_lock takes that one, but this keeps the two apart.
std::mutex g_calledLock;
Called g_called;
std::atomic<uint64_t> g_calledSwaps{0}, g_calledNone{0};
int g_noCounterpartSaid = 0;
Sent g_sent;                // the mod's own hits lately (NoteSent)
float g_share = kOniShare;  // what the game lands of a hit on a swapped enemy, learned
uint64_t g_lastScan = 0;
uintptr_t g_lastJin = 0;
bool g_saidFull = false, g_saidNoWorld = false;

// The probes (`probe`): P1 once a load, P4 once a kind.
std::atomic<bool> g_dataReady{false};  // ArchetypeData's bytes as expected
uintptr_t g_probedJin = 0;
constexpr int kMostAsked = 512;
uint64_t g_asked[kMostAsked] = {};
int g_askedCount = 0;
uint32_t g_scans = 0;
Classes g_classes;  // named in the log once each (the game's thread)

// --- Phase 2 (LegendsLooks.h; captures/LEGENDS-ENEMIES-PHASE2-2026-12-08.md) -----------------

// ApplyFlavors(object, count, ids, out) +0x590A40, hooked at its first instruction (`looks`,
// and the probe P5/P6): mov [rsp+0x20],r9; mov [rsp+0x10],edx; mov [rsp+8],rcx; push rbp;
// push rbx. Its once-only test (mov rax,[rcx+0x480] ... cmp [rax+8],esi; jne), the id lookup
// in the prefab (mov rax,[rbp+0x30]; mov rax,[rax+0x28]; mov rcx,[rax+0x30]; test rcx,rcx; je)
// and the binary search +0x9D4D70 (mov r11d,[rcx+0x38]; xor ebx,ebx; mov rsi,[rcx+0x30]; ...
// mov rax,[rsi+r9*8+8]) are checked with it: they are what the look relies on.
constexpr uintptr_t kApplyFlavors = 0x590A40;
constexpr uint8_t kApplyFlavorsCode[] = {0x4C, 0x89, 0x4C, 0x24, 0x20, 0x89, 0x54, 0x24,
                                         0x10, 0x48, 0x89, 0x4C, 0x24, 0x08, 0x55, 0x53};
constexpr uint8_t kAppliedListCode[] = {0x48, 0x8B, 0x81, 0x80, 0x04, 0x00, 0x00};  // +0x590A5E
constexpr uint8_t kAppliedOnceCode[] = {0x39, 0x70, 0x08, 0x0F, 0x85};              // +0x590A9C
constexpr uint8_t kFlavorLookupCode[] = {0x48, 0x8B, 0x45, 0x30, 0x48, 0x8B, 0x40, 0x28,
                                         0x48, 0x8B, 0x48, 0x30, 0x48, 0x85, 0xC9, 0x74};  // +0x590F35
constexpr uint8_t kFlavorSearchCode[] = {0x44, 0x8B, 0x59, 0x38, 0x33, 0xDB,
                                         0x48, 0x8B, 0x71, 0x30, 0x4C, 0x8B};  // +0x9D4D7F
constexpr uint8_t kFlavorFoundCode[] = {0x4A, 0x8B, 0x44, 0xCE, 0x08};  // +0x9D4DED

// The spawn manager [+0x3504A90] (the probe P7, read only): MaySpawn's table, the kinds it may
// spawn (+0xB93AD0: count [+0x124], buckets [+0x130]; a node {kind, value, hash u32 +0x10,
// next +0x18}); its data [+0x28] with the spawnables (+0x50, count +0x58, 0x70 bytes each,
// the kind first: +0xB935ED) and the kinds swapped by the world's mask (+0x80, count +0x88,
// 0x18 bytes: kind, its stand-in, the mask bits u32; the mask [+0x190]: 1, 2 on Iki, 4 in
// mode 2: +0xB937F5).
constexpr uintptr_t kSpawnManager = 0x3504A90;
constexpr uint8_t kMayTableCode[] = {0x8B, 0x8F, 0x24, 0x01, 0x00, 0x00,
                                     0x4C, 0x8B, 0xC3, 0x49, 0xC1, 0xE8};  // +0xB93B38
constexpr uint8_t kMayBucketsCode[] = {0x48, 0x8B, 0x87, 0x30, 0x01, 0x00, 0x00};  // +0xB93B53
constexpr uint8_t kStandInCode[] = {0x4C, 0x8B, 0x47, 0x28, 0x49, 0x63, 0x88, 0x88, 0x00,
                                    0x00, 0x00, 0x49, 0x8B, 0x80, 0x80, 0x00, 0x00, 0x00};  // +0xB93AF7
constexpr uint8_t kSpawnablesCode[] = {0x48, 0x8B, 0x58, 0x50, 0x48, 0x63, 0x40,
                                       0x58, 0x48, 0x6B, 0xF8};  // +0xB935ED
constexpr uintptr_t kMayCount = 0x124, kMayBuckets = 0x130, kManagerData = 0x28,
                    kManagerMask = 0x190, kSpawnables = 0x50, kSpawnableCount = 0x58,
                    kSpawnableSize = 0x70, kStandIns = 0x80, kStandInCount = 0x88,
                    kStandInSize = 0x18;

SafetyHookMid g_flavorHook;
std::atomic<bool> g_looksReady{false};    // the hook and every byte above
std::atomic<bool> g_managerReady{false};  // the spawn manager's bytes as expected
// What the hook needs, set by SetSettings (read on any thread the game spawns on).
std::atomic<bool> g_looksOn{false};
std::atomic<bool> g_probeOn{false};
std::atomic<bool> g_looksProbeOn{false};  // `looks_probe` (docs/LEGENDS-LOOKS.md)
std::atomic<bool> g_costumesOn{false};    // `costumes` (EnemyCostumes.h, docs/ARMOUR.md 3)
std::atomic<uint32_t> g_costumeSaid{0};   // the per-spawn costume lines (a cap against a flood)
constexpr uint32_t kMostCostumeLines = 2000;
std::atomic<uint64_t> g_lookIds[kMostSpawnKinds] = {};
std::atomic<int32_t> g_lookFor[kMostSpawnKinds] = {};
std::atomic<int> g_lookCount{0};
std::atomic<bool> g_lookReplace{false}, g_looksAll{false};
std::atomic<float> g_lookChance{kDefaultChance};
std::atomic<int32_t> g_lookOnly{-1};

// The hook's notes for the game's thread (who got a look, which prefabs were shown).
std::mutex g_lookLock;
constexpr int kMostLooked = 64;
struct Looked {
    uintptr_t who = 0;
    uint64_t look = 0;
    int32_t archetype = -1;
    bool said = false;
};
Looked g_looked[kMostLooked];
int g_nextLooked = 0;
constexpr int kMostPrefabs = 256;
uintptr_t g_prefabShown[kMostPrefabs] = {};  // prefab data whose flavor table is logged
int g_prefabShownCount = 0;
std::atomic<uint32_t> g_noLookSaid{0};  // "no look carried" lines, a few only
std::atomic<uint32_t> g_applySeen{0};   // P6 lines, a few hundred only

// Phase 2's game-thread state.
uintptr_t g_managerShownJin = 0;  // P7 once a load
int g_spawnMade = 0;              // made in this fight
uint64_t g_spawnLast = 0, g_fightLast = 0;
int g_spawnNext = 0;              // the next `spawn` kind to try
uint32_t g_spawnRefusedSaid = 0;  // bit per kind: refused, said this fight

// The name of a hash for the log: a name from LegendsLooks.h's dictionary, or its hex.
const char* HashText(uint64_t h, char* buffer, size_t size) {
    if (const char* name = GuessName(h)) return name;
    std::snprintf(buffer, size, "0x%016llX", static_cast<unsigned long long>(h));
    return buffer;
}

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
T Get(uintptr_t address, T fallback) {
    T value{};
    return Read(address, &value, sizeof(T)) ? value : fallback;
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

bool CallSetArchetype(uintptr_t base, uintptr_t person, int32_t archetype) {
    if (person < 0x10000) return false;
    __try {
        reinterpret_cast<SetArchetypeFn>(base + kSetArchetype)(person, archetype);
        return true;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
}

bool Matches(uintptr_t base, uintptr_t offset, const uint8_t* bytes, size_t size) {
    uint8_t now[32] = {};
    return size <= sizeof(now) && Read(base + offset, now, size) &&
           std::memcmp(now, bytes, size) == 0;
}

// A prefab's flavor ids (LegendsLooks.h): data [object+0x28], p [data+0x30], table [p], rows
// at [table+0x30], count [table+0x38]. Returns how many were read into `ids` (at most `most`),
// -1 if there is no table; `data` (optional) the prefab data.
int FlavorIds(uintptr_t object, uint64_t* ids, int most, uintptr_t* dataOut) {
    uintptr_t data = 0, holder = 0, table = 0, rows = 0;
    int32_t n = 0;
    if (!Read(object + kFlavorData, &data, sizeof(data)) || data < 0x10000 ||
        !Read(data + kFlavorHolder, &holder, sizeof(holder)) || holder < 0x10000 ||
        !Read(holder, &table, sizeof(table)) || table < 0x10000 ||
        !Read(table + kFlavorRows, &rows, sizeof(rows)) ||
        !Read(table + kFlavorCount, &n, sizeof(n)) || n < 0 || n > kMostFlavorRows) {
        return -1;
    }
    if (dataOut) *dataOut = data;
    int got = 0;
    for (int i = 0; i < n && got < most; ++i) {
        uint64_t id = 0;
        if (!Read(rows + static_cast<uintptr_t>(i) * 16, &id, sizeof(id))) break;
        ids[got++] = id;
    }
    return got;
}

// The first of `wanted` the object's prefab carries, or 0 (a binary search in the game's own
// rows, as +0x9D4D70 does, read in place: nothing copied on the spawn's thread). `rows`
// (optional): how many flavors the prefab has, -1 if none could be read.
uint64_t FirstCarried(uintptr_t object, const uint64_t* wanted, int wantedCount, int* rowsOut) {
    uintptr_t data = 0, holder = 0, table = 0, rows = 0;
    int32_t n = -1;
    if (rowsOut) *rowsOut = -1;
    if (!Read(object + kFlavorData, &data, sizeof(data)) || data < 0x10000 ||
        !Read(data + kFlavorHolder, &holder, sizeof(holder)) || holder < 0x10000 ||
        !Read(holder, &table, sizeof(table)) || table < 0x10000 ||
        !Read(table + kFlavorRows, &rows, sizeof(rows)) ||
        !Read(table + kFlavorCount, &n, sizeof(n)) || n < 0 || n > kMostFlavorRows) {
        return 0;
    }
    if (rowsOut) *rowsOut = n;
    for (int w = 0; w < wantedCount; ++w) {
        const uint64_t id = wanted[w];
        if (!id) continue;
        int lo = 0, hi = n;
        while (lo < hi) {
            const int mid = lo + (hi - lo) / 2;
            uint64_t at = 0;
            if (!Read(rows + static_cast<uintptr_t>(mid) * 16, &at, sizeof(at))) return 0;
            if (at == id) return id;
            if (static_cast<int64_t>(at) < static_cast<int64_t>(id)) {
                lo = mid + 1;
            } else {
                hi = mid;
            }
        }
    }
    return 0;
}

uintptr_t VtableRva(uintptr_t object) {
    const uintptr_t base = g_base.load(std::memory_order_relaxed);
    const uintptr_t vt = Get<uintptr_t>(object, 0);
    return vt > base && vt - base < 0x4000000 ? vt - base : 0;
}

bool IsPerson(uintptr_t object) {
    const uintptr_t vt = VtableRva(object);
    return vt == animal::kStepVtable || vt == animal::kStepSwapVtable;
}

int32_t ArchetypeNow(uintptr_t who) { return Get<int32_t>(who + animal::kArchetype, -1); }

bool Alive(uintptr_t who) {
    const float health = Get<float>(who + kHealth, 0.0f);
    const int32_t life = Get<int32_t>(who + gamemove::kLifeState, -9);
    return health > 0.0f && (life == 0 || life == -9);
}

Settings Current() {
    std::lock_guard lock(g_settingsLock);
    return g_settings;
}

// A call faulted: nothing more is written this run.
void Fault(uintptr_t who, int32_t archetype) {
    if (!g_faulted.exchange(true)) {
        Log("%s: SetArchetype faulted on %llX (to %d): off until the game restarts", kName,
            static_cast<unsigned long long>(who), archetype);
    }
}

// Sets `who`'s archetype to `archetype`; true if it reads back so. Under g_lock.
bool SetTo(uintptr_t who, int32_t archetype) {
    const uintptr_t base = g_base.load(std::memory_order_relaxed);
    if (!CallSetArchetype(base, who, archetype)) {
        Fault(who, archetype);
        return false;
    }
    return ArchetypeNow(who) == archetype;
}

// Gives a swapped enemy his own archetype back. Under g_lock.
void Restore(const Record& r, const char* why) {
    if (SetTo(r.who, r.from)) {
        Log("%s: restored %llX (%s)", kName, static_cast<unsigned long long>(r.who), why);
    } else if (!g_faulted.load()) {
        Log("%s: restore of %llX to %s did not take (class now %d)", kName,
            static_cast<unsigned long long>(r.who), animal::Name(r.from), ArchetypeNow(r.who));
    }
    g_book.Remove(r.who);
}

// Every record looked at: the gone dropped, the dead restored, all restored when off.
void Sweep(bool on) {
    static Record all[Book::kSize];  // under g_lock; not on the game thread's stack
    const int n = g_book.Snapshot(all, Book::kSize);
    const uint64_t ms = GetTickCount64();
    for (int i = 0; i < n && !g_faulted.load(); ++i) {
        Record* kept = g_book.Find(all[i].who);
        if (!kept) continue;
        const Fate fate = FateOf(*kept, IsPerson(kept->who), debugtools::InWorld(kept->who),
                                 ArchetypeNow(kept->who), ms);
        const Record r = *kept;
        if (fate == Fate::Drop) {
            g_book.Remove(r.who);
        } else if (fate == Fate::Restore && !on) {
            Restore(r, "switch off");
        } else if (fate == Fate::Restore && !Alive(r.who)) {
            Restore(r, "dead");
        }
    }
}

uint32_t GameFlags(int32_t archetype) {
    if (!animal::Known(archetype)) return 0;
    return Get<uint32_t>(g_base.load(std::memory_order_relaxed) + animal::kFlagsTable +
                             static_cast<uintptr_t>(archetype) * 4,
                         0);
}

// Once a class: its number, name, the game's flags now and what the charge punch makes of it
// (EliteBoss.h).
void NameClass(int32_t archetype) {
    if (!g_classes.First(archetype)) return;
    const uint32_t flags = GameFlags(archetype);
    Log("%s: archetype %d %s flags %08X %s", kName, archetype, animal::Name(archetype), flags,
        eliteboss::RankName(eliteboss::RankOf(flags, archetype)));
}

// P1: every archetype's data handle, as ArchetypeData would give it (read only). -1 is none:
// whether Oni rows have data in story mode (the death routine +0x69072A hands it on, very likely
// the kill's reward).
void ProbeData() {
    if (!g_dataReady.load()) {
        Log("%s: data: NOT read (ArchetypeData +0xB60FD0 is not as expected)", kName);
        return;
    }
    const uintptr_t base = g_base.load(std::memory_order_relaxed);
    const uintptr_t root = Get<uintptr_t>(base + kDataRoot, 0);
    const uintptr_t table = root ? Get<uintptr_t>(root + kDataTable, 0) : 0;
    if (!table) {
        Log("%s: data: no table yet ([+0x35044E0] %llX)", kName,
            static_cast<unsigned long long>(root));
        return;
    }
    int with = 0;
    for (int32_t a = 0; a < animal::kArchetypes; ++a) {
        const uint64_t handle = Get<uint64_t>(table + static_cast<uintptr_t>(a) * 8, ~0ull);
        with += handle && handle != ~0ull ? 1 : 0;
        Log("%s: data: %s 0x%llX", kName, animal::Name(a), static_cast<unsigned long long>(handle));
    }
    Log("%s: data: %d of %d archetypes have data", kName, with, animal::kArchetypes);
}

// P4: the spawn manager's answer for each kind not asked yet (the file's, then the rosters'),
// with the archetype a member of that kind spawned. Read only: no member is made.
void Ask(uint64_t kind, int32_t archetype, const char* from) {
    for (int i = 0; i < g_askedCount; ++i) {
        if (g_asked[i] == kind) return;
    }
    if (g_askedCount >= kMostAsked) return;
    bool yes = false;
    if (!enemies::MaySpawnKind(kind, &yes)) return;  // the horde's code is not as expected
    g_asked[g_askedCount++] = kind;
    Log("%s: may spawn 0x%016llX %s (%s, %s)", kName, static_cast<unsigned long long>(kind),
        yes ? "yes" : "no", archetype >= 0 ? animal::Name(archetype) : "nothing spawned seen", from);
}

void ProbeKinds(const Settings& s) {
    for (int i = 0; i < s.kindCount; ++i) Ask(s.kinds[i], -1, "the file");
    static enemies::RosterKind kinds[256];  // not on the game thread's stack
    const int n = enemies::RosterKinds(kinds, 256);
    for (int i = 0; i < n; ++i) Ask(kinds[i].kind, kinds[i].archetype, "a roster");
}

// Swaps `who` from `from` to `to` if he is still as he was seen. Under g_lock.
void SwapOne(uintptr_t who, int32_t from, int32_t to) {
    if (!IsPerson(who) || ArchetypeNow(who) != from || !Alive(who) || !debugtools::InWorld(who)) {
        return;
    }
    if (!g_book.Add(who, from, to)) {
        if (!g_saidFull) {
            g_saidFull = true;
            Log("%s: %d swapped enemies at once, the most: no more until some are gone", kName,
                Book::kSize);
        }
        return;
    }
    const uint64_t dataBefore = Get<uint64_t>(who + kDataHandle, 0);
    if (SetTo(who, to)) {
        NameClass(to);
        Log("%s: swapped %llX %s -> %s", kName, static_cast<unsigned long long>(who),
            animal::Name(from), animal::Name(to));
        if (Current().probe) {
            // P2: what the swap changed in him.
            Log("%s: probe: %llX class reads %d, data 0x%llX -> 0x%llX, flags %08X -> %08X, "
                "health %.0f", kName, static_cast<unsigned long long>(who), ArchetypeNow(who),
                static_cast<unsigned long long>(dataBefore),
                static_cast<unsigned long long>(Get<uint64_t>(who + kDataHandle, 0)),
                GameFlags(from), GameFlags(to), static_cast<double>(Get<float>(who + kHealth, 0.0f)));
        }
        return;
    }
    g_book.Remove(who);
    if (g_faulted.load()) return;
    const int32_t now = ArchetypeNow(who);
    Log("%s: swap of %llX %s -> %s did not take (class now %d)", kName,
        static_cast<unsigned long long>(who), animal::Name(from), animal::Name(to), now);
    if (now != from && now != -1) {
        // Neither: something else holds his archetype. Nothing more is written this run.
        g_faulted.store(true);
        Log("%s: off until the game restarts (an archetype not set as asked)", kName);
    }
}

// P5: a prefab's flavor table, once a prefab (the hook's thread or the game's): the ids it
// carries, named when the dictionary knows them. Whether a story Mongol carries an Oni look.
void ShowPrefab(uintptr_t object, int32_t archetype, const char* where) {
    static uint64_t ids[kMostFlavorRows];  // under g_lookLock
    uintptr_t data = Get<uintptr_t>(object + kFlavorData, 0);
    std::lock_guard lock(g_lookLock);
    if (!data || g_prefabShownCount >= kMostPrefabs) return;
    for (int i = 0; i < g_prefabShownCount; ++i) {
        if (g_prefabShown[i] == data) return;
    }
    const int n = FlavorIds(object, ids, kMostFlavorRows, &data);
    if (n < 0 || !data) return;
    g_prefabShown[g_prefabShownCount++] = data;
    int named = 0;
    for (int i = 0; i < n; ++i) named += GuessName(ids[i]) ? 1 : 0;
    Log("%s: flavors: prefab %llX (%s, %s): %d looks, %d named", kName,
        static_cast<unsigned long long>(data), animal::Name(archetype), where, n, named);
    char line[640];
    size_t at = 0;
    line[0] = 0;
    for (int i = 0; i < n && i < 256; ++i) {
        char hex[24];
        const char* text = HashText(ids[i], hex, sizeof(hex));
        const int w = std::snprintf(line + at, sizeof(line) - at, "%s%s", at ? " " : "", text);
        if (w < 0) break;
        at += static_cast<size_t>(w);
        if (at > sizeof(line) - 80 || i + 1 == n || i + 1 == 256) {
            Log("%s: flavors:   %s", kName, line);
            at = 0;
            line[0] = 0;
        }
    }
}

// --- `looks_probe` (docs/LEGENDS-LOOKS.md, read only) ----------------------------------------------
//
// A model's groups [static, +0x58D4E0 FindGroup(object, hash)]: model = [object+0x28] (unless
// [object+0x580] holds another, then +0xA11670 finds it: not followed here, logged), the groups
// at [model+0x90] (0x40 bytes each, count int [model+0x98]), then a sorted index of
// {hash, group} 16-byte rows right after them (signed). A group's bit (u16 group+0xC) in the
// removed bitset [object+0x4F0] (+0x589190 IsGroupRemoved).
constexpr uintptr_t kGroups = 0x90, kGroupCount = 0x98, kGroupSize = 0x40, kOtherModel = 0x580,
                    kRemovedBits = 0x4F0, kGroupBit = 0xC;
constexpr int kMostGroups = 8192;

// The group named `hash` in `object`'s model, or 0; -1 when the model is another (+0x580).
intptr_t GroupOf(uintptr_t object, uint64_t hash) {
    if (Get<uintptr_t>(object + kOtherModel, 0)) return -1;
    const uintptr_t model = Get<uintptr_t>(object + kFlavorData, 0);
    const uintptr_t groups = Get<uintptr_t>(model + kGroups, 0);
    const int32_t n = Get<int32_t>(model + kGroupCount, -1);
    if (!model || !groups || n <= 0 || n > kMostGroups) return 0;
    const uintptr_t index = groups + static_cast<uintptr_t>(n) * kGroupSize;
    int lo = 0, hi = n;
    while (lo < hi) {
        const int mid = lo + (hi - lo) / 2;
        uint64_t at = 0;
        if (!Read(index + static_cast<uintptr_t>(mid) * 16, &at, sizeof(at))) return 0;
        if (at == hash) return static_cast<intptr_t>(
            Get<uintptr_t>(index + static_cast<uintptr_t>(mid) * 16 + 8, 0));
        if (static_cast<int64_t>(at) < static_cast<int64_t>(hash)) {
            lo = mid + 1;
        } else {
            hi = mid;
        }
    }
    return 0;
}

bool GroupRemoved(uintptr_t object, uintptr_t group) {
    const uint16_t bit = Get<uint16_t>(group + kGroupBit, 0xFFFF);
    const uintptr_t bits = Get<uintptr_t>(object + kRemovedBits, 0);
    if (bit == 0xFFFF || !bits) return false;
    return (Get<uint64_t>(bits + (bit >> 6) * 8, 0) >> (bit & 63)) & 1;
}

uintptr_t g_looksShown[kMostPrefabs] = {};  // prefab data shown by looks_probe (g_lookLock)
int g_looksShownCount = 0;
std::atomic<uint32_t> g_looksPersons{0};    // person lines, a few hundred only

// Once a prefab: which Oni looks its table carries (and the row's object and its kind word
// +0x10), and which its model has as groups (shown or removed in this person).
bool LooksPrefab(uintptr_t object, int32_t archetype, const char* where) {
    static uint64_t ids[kMostFlavorRows];  // under g_lookLock
    uintptr_t data = Get<uintptr_t>(object + kFlavorData, 0);
    std::lock_guard lock(g_lookLock);
    if (!data || g_looksShownCount >= kMostPrefabs) return false;
    for (int i = 0; i < g_looksShownCount; ++i) {
        if (g_looksShown[i] == data) return false;
    }
    const int n = FlavorIds(object, ids, kMostFlavorRows, &data);
    g_looksShown[g_looksShownCount++] = data;
    const uint32_t carried = n > 0 ? OniLooksCarried(ids, n) : 0;
    const int32_t groupCount = Get<int32_t>(data + kGroupCount, -1);
    Log("%s: looks_probe: prefab %llX (%s, %s): %d rows in its table, %d groups in its model%s; "
        "Oni looks carried: %d", kName, static_cast<unsigned long long>(data),
        animal::Name(archetype), where, n, groupCount,
        Get<uintptr_t>(object + kOtherModel, 0) ? " (another model at +0x580: groups not read)" : "",
        static_cast<int>(__popcnt(carried)));
    for (int i = 0; i < kOniLookCount; ++i) {
        const uint64_t h = NameHash(kOniLookNames[i]);
        // A model's group is named "<mesh>_grp" (OniMasks.h; 2026-12-14: the bare name found none).
        intptr_t group = GroupOf(object, onimasks::GroupHash(kOniLookNames[i]));
        if (group == 0) group = GroupOf(object, h);
        const bool row = (carried >> i) & 1;
        if (!row && group <= 0) continue;
        uintptr_t what = 0;
        if (row) {
            // The row's object, as +0x9D4D70 hands it to ApplyFlavors.
            uintptr_t holder = Get<uintptr_t>(data + kFlavorHolder, 0);
            uintptr_t table = Get<uintptr_t>(holder, 0);
            uintptr_t rows = Get<uintptr_t>(table + kFlavorRows, 0);
            for (int k = 0; k < n; ++k) {
                if (ids[k] == h) {
                    what = Get<uintptr_t>(rows + static_cast<uintptr_t>(k) * 16 + 8, 0);
                    break;
                }
            }
        }
        Log("%s: looks_probe:   %s: %s%s%s", kName, kOniLookNames[i],
            row ? "a flavor row" : "", row && group > 0 ? ", " : "",
            group > 0 ? (GroupRemoved(object, static_cast<uintptr_t>(group)) ? "a group (removed)"
                                                                               : "a group (shown)")
                      : "");
        if (row) {
            Log("%s: looks_probe:     its object %llX, kind word %08X, slots %d, options at %llX",
                kName, static_cast<unsigned long long>(what), Get<uint32_t>(what + 0x10, 0),
                Get<int32_t>(what + 0x58, -1),
                static_cast<unsigned long long>(Get<uintptr_t>(what + 0x60, 0)));
        }
    }
    return true;
}

// Once a prefab: the particle systems its table holds (kind 0x3C8, PsysLookupGame: a row's
// second word is a holder, the resource its first word), named when known. Where an Oni glow
// or smoke would be if the story's prefab carried one.
void LooksPsys(uintptr_t object) {
    const uintptr_t table = psyslookup::PrefabTable(object);
    uintptr_t rows = 0;
    int32_t n = 0;
    if (!table || !psyslookup::TableRows(table, &rows, &n)) return;
    char line[600];
    size_t at = 0;
    int found = 0;
    line[0] = 0;
    for (int32_t i = 0; i < n && i < kMostFlavorRows; ++i) {
        uint64_t hash = 0;
        uintptr_t res = 0;
        if (!psyslookup::Row(rows, i, &hash, &res) || !psyslookup::IsPsys(res)) continue;
        ++found;
        char hex[24];
        const int w = std::snprintf(line + at, sizeof(line) - at, "%s%s", at ? " " : "",
                                    HashText(hash, hex, sizeof(hex)));
        if (w > 0 && static_cast<size_t>(w) < sizeof(line) - at) at += static_cast<size_t>(w);
        if (at > sizeof(line) - 40) {
            Log("%s: looks_probe:   psys %s", kName, line);
            at = 0;
            line[0] = 0;
        }
    }
    if (at) Log("%s: looks_probe:   psys %s", kName, line);
    Log("%s: looks_probe:   %d particle systems in its table", kName, found);
}

// Once a person (near Jin): the flavors the game applied to him ([object+0x480], the flavors'
// objects), named through his prefab's rows.
void LooksPerson(uintptr_t object, int32_t archetype) {
    static uintptr_t seen[512] = {};
    static int seenCount = 0;
    for (int i = 0; i < seenCount; ++i) {
        if (seen[i] == object) return;
    }
    if (seenCount >= 512 || g_looksPersons.load() >= 300) return;
    seen[seenCount++] = object;
    g_looksPersons.fetch_add(1);
    const uintptr_t applied = Get<uintptr_t>(object + kApplied, 0);
    const uintptr_t list = Get<uintptr_t>(applied, 0);
    const int32_t count = Get<int32_t>(applied + 8, -1);
    const uintptr_t data = Get<uintptr_t>(object + kFlavorData, 0);
    const uintptr_t table = Get<uintptr_t>(Get<uintptr_t>(data + kFlavorHolder, 0), 0);
    const uintptr_t rows = Get<uintptr_t>(table + kFlavorRows, 0);
    const int32_t n = Get<int32_t>(table + kFlavorCount, 0);
    char line[600];
    size_t at = 0;
    line[0] = 0;
    for (int i = 0; list && i < count && i < 24; ++i) {
        const uintptr_t flavor = Get<uintptr_t>(list + static_cast<uintptr_t>(i) * 8, 0);
        uint64_t id = 0;
        for (int k = 0; rows && k < n && k < kMostFlavorRows && !id; ++k) {
            // The row's second word is a holder: +0x9D4D70 hands on [holder] (2026-12-14: the
            // probe compared the holder itself, so every worn flavor read "?").
            const uintptr_t holder = Get<uintptr_t>(rows + static_cast<uintptr_t>(k) * 16 + 8, 0);
            if (holder == flavor || (holder && Get<uintptr_t>(holder, 0) == flavor)) {
                id = Get<uint64_t>(rows + static_cast<uintptr_t>(k) * 16, 0);
            }
        }
        char hex[24];
        const int w = std::snprintf(line + at, sizeof(line) - at, "%s%s", at ? " " : "",
                                    id ? HashText(id, hex, sizeof(hex)) : "?");
        if (w < 0 || static_cast<size_t>(w) >= sizeof(line) - at) break;
        at += static_cast<size_t>(w);
    }
    Log("%s: looks_probe: %llX (%s, prefab %llX) wears %d flavors: %s", kName,
        static_cast<unsigned long long>(object), animal::Name(archetype),
        static_cast<unsigned long long>(data), count, at ? line : "-");
}

// Whether `object` is the person of one of the mod's Oni members waiting to appear (the spawn
// system publishes them for any thread; a member's person +0x70 is read in place).
std::atomic<uint32_t> g_oniMadeSeen{0};
bool OniMade(uintptr_t object) {
    uintptr_t members[spawnsys::kMostOniWaiting];
    const int n = spawnsys::OniWaitingMembers(members, spawnsys::kMostOniWaiting);
    for (int i = 0; i < n; ++i) {
        if (Get<uintptr_t>(members[i] + 0x70, 0) == object) return true;
    }
    return false;
}

// ApplyFlavors' start (any thread the game spawns on). `looks`: for one of the mod's Oni members
// (oni.txt's groups, `spawn`: told by the spawn system's list, or by an Oni archetype), or a
// person who will be swapped (an Oni swap for his archetype and his roll under `chance`; any
// person with `looks_all` and his roll), the first `looks` id his prefab carries is added to the
// ids (or replaces them). `costumes` (EnemyCostumes.h): a plain Mongol gets one of his body
// type's tribe costumes (and maybe a helmet) among the ones his prefab carries, after the
// game's ids. Both by pointing the call at the mod's own list. Nothing else is written; a
// prefab without them keeps the game's call as it is.
void OnApplyFlavors(SafetyHookContext& ctx) {
    const bool looks = g_looksOn.load(std::memory_order_relaxed);
    const bool costumes = g_costumesOn.load(std::memory_order_relaxed);
    const bool probe = g_probeOn.load(std::memory_order_relaxed);
    const bool looksProbe = g_looksProbeOn.load(std::memory_order_relaxed);
    if (!looks && !costumes && !probe && !looksProbe) return;
    const uintptr_t object = static_cast<uintptr_t>(ctx.rcx);
    if (!IsPerson(object)) return;
    // Already flavored: the game's call does nothing.
    const uintptr_t applied = Get<uintptr_t>(object + kApplied, 0);
    if (applied && Get<int32_t>(applied + 8, 0) != 0) return;
    const int count = static_cast<int>(static_cast<int32_t>(ctx.rdx));
    const uintptr_t given = static_cast<uintptr_t>(ctx.r8);
    uint64_t ids[kMostIds] = {};
    if (count < 0 || count > kMostIds ||
        (count > 0 && !Read(given, ids, sizeof(uint64_t) * static_cast<size_t>(count)))) {
        return;
    }
    const int32_t archetype = ArchetypeNow(object);
    if (looksProbe && LooksPrefab(object, archetype, "at its spawn")) LooksPsys(object);
    if (probe) {
        ShowPrefab(object, archetype, "at its spawn");
        if (g_applySeen.fetch_add(1, std::memory_order_relaxed) < 400) {
            char a[24], b[24];
            Log("%s: flavors: %llX (%s) spawns with %d: %s%s%s", kName,
                static_cast<unsigned long long>(object), animal::Name(archetype), count,
                count > 0 ? HashText(ids[0], a, sizeof(a)) : "-", count > 1 ? " " : "",
                count > 1 ? HashText(ids[1], b, sizeof(b)) : "");
        }
    }
    if (!looks && !costumes) return;
    const bool oni = spawnsys::OniArchetype(archetype) || OniMade(object);
    uint64_t look = 0;
    if (looks) {
        const bool all = g_looksAll.load(std::memory_order_relaxed);
        if (oni && g_oniMadeSeen.fetch_add(1, std::memory_order_relaxed) < 8) {
            Log("%s: looks: %llX (%s) is one of the mod's Oni at its spawn", kName,
                static_cast<unsigned long long>(object), animal::Name(archetype));
        }
        bool wants = true;
        if (!oni) {
            wants = (all || TargetFor(archetype, g_lookOnly.load(std::memory_order_relaxed)) >= 0) &&
                    Chosen(object, g_salt, g_lookChance.load(std::memory_order_relaxed));
        }
        // The `looks` lines for him (his archetype, or the Oni one he becomes), in the file's order.
        const int32_t target = TargetFor(archetype, -1);
        uint64_t wanted[kMostSpawnKinds] = {};
        int wantedCount = 0;
        const int lines = g_lookCount.load(std::memory_order_relaxed);
        for (int i = 0; wants && i < lines && i < kMostSpawnKinds; ++i) {
            if (LookFor(g_lookFor[i].load(std::memory_order_relaxed), archetype, target)) {
                wanted[wantedCount++] = g_lookIds[i].load(std::memory_order_relaxed);
            }
        }
        if (wantedCount > 0) {
            int n = 0;
            look = FirstCarried(object, wanted, wantedCount, &n);
            if (!look && g_noLookSaid.fetch_add(1, std::memory_order_relaxed) < 8) {
                Log("%s: looks: %llX (%s): his prefab carries none of the `looks` (%d flavors): "
                    "the game's own look", kName, static_cast<unsigned long long>(object),
                    animal::Name(archetype), n);
            }
        }
    }
    // The costume (EnemyCostumes.h): plain Mongols only (never one who gets an Oni look).
    CostumeChoice costume;
    if (costumes && !oni && !look) {
        int rows = -1;
        const auto carried = [&](uint64_t h) { return FirstCarried(object, &h, 1, &rows) == h; };
        costume = ChooseCostume(archetype, Roll(object, g_salt ^ 0xC0571E5ull), Roll(object, g_salt ^ 0x4E1E7ull),
                                Roll(object, g_salt ^ 0x4E1E8ull), carried);
        if (costume.cls != CostumeClass::None &&
            g_costumeSaid.fetch_add(1, std::memory_order_relaxed) < kMostCostumeLines) {
            const char* const* names = Costumes(costume.cls);
            const char* const* helmets = Helmets(costume.cls);
            if (costume.costume) {
                Log("%s: costumes: %llX (%s, %s): APPLIED %s (%d of %d carried)%s%s%s", kName,
                    static_cast<unsigned long long>(object), animal::Name(archetype),
                    CostumeClassName(costume.cls), names[costume.costumeIndex], costume.costumesCarried,
                    kCostumesPerClass,
                    costume.helmet ? "; helmet " : (costume.helmetRolled ? "; helmet REFUSED (none of " : ""),
                    costume.helmet ? helmets[costume.helmetIndex] : (costume.helmetRolled ? "the 3 carried)" : ""),
                    costume.helmetRolled ? "" : "; no helmet this time");
            } else {
                Log("%s: costumes: %llX (%s, %s): REFUSED: his prefab carries none of the %d %s tribe costumes "
                    "(%d flavors): the game's own look", kName, static_cast<unsigned long long>(object),
                    animal::Name(archetype), CostumeClassName(costume.cls), kCostumesPerClass,
                    CostumeClassName(costume.cls), rows);
            }
        }
    }
    const uint64_t extras[3] = {look, costume.costume, costume.costume ? costume.helmet : 0};
    if (!extras[0] && !extras[1]) return;
    static thread_local uint64_t mine[kMostIds];
    const int total = ComposeIds(ids, count, extras, 3,
                                 look && g_lookReplace.load(std::memory_order_relaxed), mine, kMostIds);
    if (total <= 0) return;
    ctx.r8 = reinterpret_cast<uintptr_t>(mine);
    ctx.rdx = static_cast<uintptr_t>(total);
    if (!look) return;
    std::lock_guard lock(g_lookLock);
    g_looked[g_nextLooked] = Looked{object, look, archetype, false};
    g_nextLooked = (g_nextLooked + 1) % kMostLooked;
}

// The game's thread: who got a look, said once each when he is in the world.
void SayLooked() {
    std::lock_guard lock(g_lookLock);
    for (Looked& l : g_looked) {
        if (!l.who || l.said || !debugtools::InWorld(l.who)) continue;
        l.said = true;
        char hex[24];
        const uintptr_t applied = Get<uintptr_t>(l.who + kApplied, 0);
        Log("%s: looks: %llX (%s) spawned with the look %s (%d flavors applied)", kName,
            static_cast<unsigned long long>(l.who), animal::Name(l.archetype),
            HashText(l.look, hex, sizeof(hex)), applied ? Get<int32_t>(applied + 8, -1) : -1);
    }
}

// P7: the spawn manager, once a load (read only). Every kind it may spawn now (its table), the
// spawnables of its data with whether each is in that table, and the stand-ins.
void ShowSpawnManager() {
    if (!g_managerReady.load()) {
        Log("%s: spawn manager: NOT read (its code is not as expected)", kName);
        return;
    }
    const uintptr_t base = g_base.load(std::memory_order_relaxed);
    const uintptr_t manager = Get<uintptr_t>(base + kSpawnManager, 0);
    if (!manager) {
        Log("%s: spawn manager: none yet", kName);
        return;
    }
    const int32_t buckets = Get<int32_t>(manager + kMayCount, 0);
    const uintptr_t table = Get<uintptr_t>(manager + kMayBuckets, 0);
    static uint64_t may[4096];
    int mayCount = 0;
    for (int32_t b = 0; table && b >= 0 && b < buckets && b < 65536; ++b) {
        uintptr_t node = Get<uintptr_t>(table + static_cast<uintptr_t>(b) * 8, 0);
        for (int hop = 0; node && hop < 64 && mayCount < 4096; ++hop) {
            may[mayCount++] = Get<uint64_t>(node, 0);
            node = Get<uintptr_t>(node + 0x18, 0);
        }
    }
    const uintptr_t data = Get<uintptr_t>(manager + kManagerData, 0);
    const uintptr_t spawnables = Get<uintptr_t>(data + kSpawnables, 0);
    const int32_t spawnableCount = Get<int32_t>(data + kSpawnableCount, 0);
    const uintptr_t standIns = Get<uintptr_t>(data + kStandIns, 0);
    const int32_t standInCount = Get<int32_t>(data + kStandInCount, 0);
    Log("%s: spawn manager %llX: %d kinds it may spawn now, %d spawnables in its data, %d "
        "stand-ins, the mask %X", kName, static_cast<unsigned long long>(manager), mayCount,
        spawnableCount, standInCount, Get<uint32_t>(manager + kManagerMask, 0));
    auto inMay = [&](uint64_t k) {
        for (int i = 0; i < mayCount; ++i) {
            if (may[i] == k) return true;
        }
        return false;
    };
    int named = 0;
    for (int i = 0; spawnables && i < spawnableCount && i < 4096; ++i) {
        const uintptr_t e = spawnables + static_cast<uintptr_t>(i) * kSpawnableSize;
        const uint64_t kind = Get<uint64_t>(e, 0);
        char a[24], b[24];
        const char* name = GuessName(kind);
        named += name ? 1 : 0;
        Log("%s: spawnable %d %s %s (pack %s)", kName, i, HashText(kind, a, sizeof(a)),
            inMay(kind) ? "may spawn" : "NOT loaded",
            HashText(Get<uint64_t>(e + 0x30, 0), b, sizeof(b)));
    }
    for (int i = 0; standIns && i < standInCount && i < 1024; ++i) {
        const uintptr_t e = standIns + static_cast<uintptr_t>(i) * kStandInSize;
        char a[24], b[24];
        Log("%s: stand-in %s -> %s when the mask has %X", kName,
            HashText(Get<uint64_t>(e, 0), a, sizeof(a)),
            HashText(Get<uint64_t>(e + 8, 0), b, sizeof(b)), Get<uint32_t>(e + 0x10, 0));
    }
    // The table's kinds the data does not list (the built-in ones, or other data's).
    int extra = 0;
    for (int i = 0; i < mayCount; ++i) {
        bool listed = false;
        for (int k = 0; spawnables && k < spawnableCount && k < 4096 && !listed; ++k) {
            listed = Get<uint64_t>(spawnables + static_cast<uintptr_t>(k) * kSpawnableSize, 0) == may[i];
        }
        if (listed) continue;
        ++extra;
        char a[24];
        Log("%s: may spawn %s (not in the data's list)", kName, HashText(may[i], a, sizeof(a)));
    }
    Log("%s: spawn manager: %d spawnables named by the dictionary, %d kinds outside the list",
        kName, named, extra);
}

// `spawn`: in a fight near Jin, up to `spawns` members of the `spawn` kinds (in turn), one try
// every 5 s, each only if the spawn manager may spawn it. The game's thread.
void SpawnTick(const Settings& s, uintptr_t jin, int foesNear, uint64_t now) {
    uintptr_t appeared[8] = {};
    int alive = 0;
    const int shown = enemies::CheckKindMade(appeared, 8, &alive);
    for (int i = 0; i < shown; ++i) {
        const int32_t a = ArchetypeNow(appeared[i]);
        NameClass(a);
        uint64_t ids[8] = {};
        uintptr_t data = 0;
        const int n = FlavorIds(appeared[i], ids, 8, &data);
        Log("%s: spawned %llX appeared: %s, %.0f health, prefab %llX (%d looks)", kName,
            static_cast<unsigned long long>(appeared[i]), animal::Name(a),
            static_cast<double>(Get<float>(appeared[i] + kHealth, 0.0f)),
            static_cast<unsigned long long>(data), n);
    }
    if (!s.on || s.spawnCount <= 0 || !jin) return;
    if (foesNear > 0) {
        if (!g_fightLast || now - g_fightLast > kFightOverMs) {
            g_spawnMade = 0;  // a new fight
            g_spawnRefusedSaid = 0;
        }
        g_fightLast = now;
    }
    if (foesNear <= 0 || !SpawnDue(g_spawnMade, alive, s.spawns, now - g_spawnLast)) return;
    g_spawnLast = now;
    float at[3] = {};
    if (!Read(jin + 0x180, at, sizeof(at)) || !std::isfinite(at[0])) return;
    const int which = g_spawnNext++ % s.spawnCount;
    const uint64_t kind = s.spawn[which];
    const char* why = "";
    const uintptr_t member = enemies::MakeOfKind(kind, at, kRadiusCm, &why);
    char hex[24];
    if (member) {
        ++g_spawnMade;
        Log("%s: spawn: made a member of %s (%d of %d in this fight)", kName,
            HashText(kind, hex, sizeof(hex)), g_spawnMade, s.spawns);
    } else if (!(g_spawnRefusedSaid & (1u << which))) {
        g_spawnRefusedSaid |= 1u << which;
        Log("%s: spawn: %s not made: %s (phase 1 goes on)", kName,
            HashText(kind, hex, sizeof(hex)), why);
    }
}

}  // namespace

void Install(uintptr_t base) {
    g_base.store(base);
    g_salt = GetTickCount64() ^ (static_cast<uint64_t>(base) << 7);
    const bool set = Matches(base, kSetArchetype, kSetArchetypeCode, sizeof(kSetArchetypeCode));
    const bool flagsOf = Matches(base, kFlagsOf, kFlagsOfCode, sizeof(kFlagsOfCode));
    uint32_t flags[animal::kArchetypes] = {};
    const bool table = Read(base + animal::kFlagsTable, flags, sizeof(flags)) &&
                       animal::SameFlags(flags, animal::kArchetypes);
    g_ready.store(set && flagsOf && table);
    g_dataReady.store(Matches(base, kArchetypeData, kArchetypeDataCode, sizeof(kArchetypeDataCode)));
    // Phase 2: the flavor hook (looks, P5, P6) and the spawn manager's reading (P7).
    const bool flavors =
        Matches(base, kApplyFlavors, kApplyFlavorsCode, sizeof(kApplyFlavorsCode)) &&
        Matches(base, 0x590A5E, kAppliedListCode, sizeof(kAppliedListCode)) &&
        Matches(base, 0x590A9C, kAppliedOnceCode, sizeof(kAppliedOnceCode)) &&
        Matches(base, 0x590F35, kFlavorLookupCode, sizeof(kFlavorLookupCode)) &&
        Matches(base, 0x9D4D7F, kFlavorSearchCode, sizeof(kFlavorSearchCode)) &&
        Matches(base, 0x9D4DED, kFlavorFoundCode, sizeof(kFlavorFoundCode));
    if (flavors) {
        g_flavorHook =
            safetyhook::create_mid(reinterpret_cast<void*>(base + kApplyFlavors), TSV_PERF_MID(OnApplyFlavors, "LegendsEnemiesGame: OnApplyFlavors"));
    }
    g_looksReady.store(flavors && static_cast<bool>(g_flavorHook));
    g_managerReady.store(Matches(base, 0xB93B38, kMayTableCode, sizeof(kMayTableCode)) &&
                         Matches(base, 0xB93B53, kMayBucketsCode, sizeof(kMayBucketsCode)) &&
                         Matches(base, 0xB93AF7, kStandInCode, sizeof(kStandInCode)) &&
                         Matches(base, 0xB935ED, kSpawnablesCode, sizeof(kSpawnablesCode)));
    Log("%s: phase 2: the flavor hook (looks) %s, the spawn manager's reading %s", kName,
        g_looksReady.load() ? "ready" : (flavors ? "NOT ready (hook failed)" : "NOT ready (code differs)"),
        g_managerReady.load() ? "ready" : "NOT ready (code differs)");
    Log("%s: Legends enemies in normal fights: %s", kName,
        g_ready.load() ? "ready (legends_enemies.txt turns it on)"
        : !set         ? "NOT ready (SetArchetype +0x69DE50 is not as expected)"
        : !flagsOf     ? "NOT ready (the flags' reader +0xB3E4B0 is not as expected)"
                       : "NOT ready (the archetype flags at +0x1821E80 are not as expected)");
}

void Remove() {
    g_ready.store(false);
    g_looksOn.store(false);
    g_probeOn.store(false);
    g_looksProbeOn.store(false);
    g_costumesOn.store(false);
    g_flavorHook = {};
    g_looksReady.store(false);
    std::lock_guard lock(g_lock);
    g_book.Clear();
    g_seen.Clear();
    g_sent.Clear();
    g_swapped.store(0);
    std::lock_guard calls(g_calledLock);
    g_called.Clear();
}

void SetSettings(bool exists, const std::string& text) {
    int bad = 0;
    bool old = false;
    const Settings s = ParseShipped(text.c_str(), exists, &bad, &old);
    {
        std::lock_guard lock(g_settingsLock);
        if (g_settingsKnown && SameSettings(s, g_settings)) return;
        g_settings = s;
        g_settingsKnown = true;
    }
    for (int i = 0; i < kMostSpawnKinds; ++i) {
        g_lookIds[i].store(i < s.lookCount ? s.looks[i] : 0);
        g_lookFor[i].store(i < s.lookCount ? s.lookFor[i] : -1);
    }
    g_lookCount.store(s.lookCount);
    g_lookReplace.store(s.lookReplace);
    g_looksAll.store(s.looksAll);
    g_lookChance.store(s.chance);
    g_lookOnly.store(s.only);
    g_looksOn.store(s.on && s.lookCount > 0 && g_ready.load() && g_looksReady.load());
    g_probeOn.store(s.on && s.probe && g_looksReady.load());
    g_looksProbeOn.store(s.on && s.looksProbe && g_looksReady.load());
    g_costumesOn.store(s.on && s.costumes && g_looksReady.load());
    if (s.on && (s.probe || s.looksProbe || s.lookCount > 0 || s.spawnCount > 0 || s.costumes)) {
        GuessName(0);  // the dictionary made here, on the control thread, not in a spawn
    }
    if (!s.on) {
        Log("%s: legends_enemies.txt %s: off%s", kName, exists ? "says off" : "not there",
            g_swapped.load() ? " (the swapped enemies get their own archetype back)" : "");
        return;
    }
    if (old) {
        Log("%s: legends_enemies.txt is the 2026-12-09 shipped text (every Mongol swapped): read as "
            "today's (no swaps; the Oni looks for the mod's Oni members; oni.txt spawns the Oni)",
            kName);
    }
    Log("%s: legends_enemies.txt there: ON, chance %.2f, only %s, hits %.2f (a swapped enemy "
        "takes %.2f times the hits of the plain one), probe %s, looks_probe %s%s%s",
        kName, static_cast<double>(s.chance), s.only >= 0 ? animal::Name(s.only) : "any",
        static_cast<double>(s.hits), static_cast<double>(s.hits), s.probe ? "on" : "off",
        s.looksProbe ? (g_looksReady.load() ? "on" : "NOT ready") : "off",
        bad ? ", lines not understood: " : "",
        bad ? std::to_string(bad).c_str() : "");
    Log("%s: costumes %s: %s", kName, s.costumes ? "on" : "off",
        !s.costumes ? "the enemies wear the game's own picks (`costumes off`)"
        : g_looksReady.load()
            ? "each plain Mongol spawned wears one of his body type's tribe costumes 01..05 his prefab carries "
              "(a third of them a helmet too); every pick is logged (\"costumes: ... APPLIED / REFUSED\")"
            : "NOT ready (the flavor hook is not ready): the game's own picks");
    if (s.lookCount > 0 || s.spawnCount > 0) {
        char looks[256] = "", spawns[160] = "";
        size_t a = 0, b = 0;
        for (int i = 0; i < s.lookCount; ++i) {
            char hex[24];
            const int w = std::snprintf(looks + a, sizeof(looks) - a, "%s%s%s%s", i ? ", " : "",
                                        s.lookFor[i] >= 0 ? animal::Name(s.lookFor[i]) : "",
                                        s.lookFor[i] >= 0 ? " " : "",
                                        HashText(s.looks[i], hex, sizeof(hex)));
            if (w > 0) a += static_cast<size_t>(w);
        }
        for (int i = 0; i < s.spawnCount; ++i) {
            char hex[24];
            const int w = std::snprintf(spawns + b, sizeof(spawns) - b, "%s%s", i ? ", " : "",
                                        HashText(s.spawn[i], hex, sizeof(hex)));
            if (w > 0) b += static_cast<size_t>(w);
        }
        Log("%s: phase 2: looks %s%s%s; spawn %s, %d a fight%s", kName,
            s.lookCount ? looks : "none", s.lookReplace ? " (instead of the game's)" : "",
            s.looksAll ? " (any person who carries it)" : "", s.spawnCount ? spawns : "none",
            s.spawns, g_looksReady.load() ? "" : " (the flavor hook is NOT ready: no looks)");
    }
    if (!g_ready.load()) {
        Log("%s: NOT ready (see the start of the log): nothing is swapped", kName);
    }
}

void Tick(uintptr_t jin, bool playing) {
    if (!g_ready.load(std::memory_order_relaxed) || g_faulted.load(std::memory_order_relaxed)) {
        return;
    }
    const uint64_t now = GetTickCount64();
    if (now - g_lastScan < kScanMs) return;
    g_lastScan = now;
    const Settings s = Current();
    if (!s.on && g_swapped.load(std::memory_order_relaxed) == 0) return;
    debugtools::NearFoe foes[64];
    debugtools::FoeCount count;
    const int n = s.on && playing && jin ? debugtools::AllFoesNear(foes, 64, kRadiusCm, &count) : 0;
    // The probes, outside the lock (P4 takes the horde's).
    if (s.on && s.probe && playing && jin) {
        if (jin != g_probedJin) {
            g_probedJin = jin;  // P1 once a load
            ProbeData();
        }
        if (g_scans++ % 8 == 0) ProbeKinds(s);  // P4 every 2 s
        if (jin != g_managerShownJin) {
            g_managerShownJin = jin;  // P7 once a load
            ShowSpawnManager();
        }
        for (int i = 0; i < n; ++i) ShowPrefab(foes[i].who, foes[i].archetype, "near Jin");  // P5
    }
    if (s.on && s.looksProbe && playing && jin && g_looksReady.load()) {
        for (int i = 0; i < n; ++i) {
            if (LooksPrefab(foes[i].who, foes[i].archetype, "near Jin")) LooksPsys(foes[i].who);
            LooksPerson(foes[i].who, foes[i].archetype);
        }
    }
    // Phase 2: who got a look, and `spawn` (outside the book's lock: it takes the horde's).
    if (s.on && playing && jin) {
        SayLooked();
        SpawnTick(s, jin, n, now);
    }
    std::lock_guard lock(g_lock);
    if (jin && jin != g_lastJin) {
        g_lastJin = jin;  // a load: who was seen is seen anew
        g_seen.Clear();
        std::lock_guard calls(g_calledLock);
        g_called.Clear();
    }
    Sweep(s.on);
    if (s.on && playing && jin && !count.hooked && !g_saidNoWorld) {
        g_saidNoWorld = true;
        Log("%s: the world's hooks are NOT ready (debug: ... NOT ready): nothing is swapped",
            kName);
    }
    for (int i = 0; i < n && count.hooked && !g_faulted.load(); ++i) {
        const debugtools::NearFoe& f = foes[i];
        if (!f.who || g_book.Find(f.who)) continue;
        NameClass(f.archetype);
        const int32_t to = TargetFor(f.archetype, s.only);
        if (to < 0 || !Chosen(f.who, g_salt, s.chance)) continue;
        const uint64_t first = g_seen.Note(f.who, now);
        if (!first || now - first < kSwapAfterMs) continue;
        SwapOne(f.who, f.archetype, to);
    }
    // The Oni called by name (oni.txt's groups, the fortress): swapped whatever `chance` says,
    // anywhere in the world (not only within 80 m), once seen for kSwapAfterMs.
    if (s.on && playing && jin && !g_faulted.load()) {
        uintptr_t called[Called::kSize] = {};
        int m = 0;
        {
            std::lock_guard calls(g_calledLock);
            m = g_called.Take(called, Called::kSize, now);
        }
        for (int i = 0; i < m && !g_faulted.load(); ++i) {
            const uintptr_t who = called[i];
            const bool person = IsPerson(who);
            const int32_t a = person ? ArchetypeNow(who) : -1;
            const bool inWorld = person && debugtools::InWorld(who);
            uint64_t seenFor = 0;
            if (inWorld) {
                const uint64_t first = g_seen.Note(who, now);
                seenFor = first ? now - first : 0;
            }
            const CallFate fate =
                CallFateOf(person, inWorld, person && Alive(who), g_book.Find(who) != nullptr, a, seenFor);
            if (fate == CallFate::Wait) continue;
            if (fate == CallFate::Swap) {
                NameClass(a);
                SwapOne(who, a, TargetFor(a, -1));
                if (g_book.Find(who)) {
                    g_calledSwaps.fetch_add(1, std::memory_order_relaxed);
                    onimasks::Put(who, ArchetypeNow(who));  // oni.txt `masks` (OniMasks.h)
                }
            } else if (fate == CallFate::NoCounterpart) {
                g_calledNone.fetch_add(1, std::memory_order_relaxed);
                if (g_noCounterpartSaid++ < 8) {
                    Log("%s: called Oni %llX is a %s: no Oni counterpart (keeps the game's rules)", kName,
                        static_cast<unsigned long long>(who), animal::Name(a));
                }
            }
            std::lock_guard calls(g_calledLock);
            g_called.Remove(who);
        }
    }
    g_seen.Prune(now, kForgetMs);
    g_swapped.store(g_book.count(), std::memory_order_relaxed);
    onimasks::Tick(now);
}

bool CallOni(uintptr_t person) {
    if (!person || !g_ready.load(std::memory_order_relaxed) || g_faulted.load(std::memory_order_relaxed) ||
        !Current().on) {
        return false;
    }
    std::lock_guard calls(g_calledLock);
    return g_called.Add(person, GetTickCount64());
}

bool CallsTaken() {
    return g_ready.load(std::memory_order_relaxed) && !g_faulted.load(std::memory_order_relaxed) &&
           Current().on;
}

uint64_t CalledSwaps() { return g_calledSwaps.load(std::memory_order_relaxed); }

void OnDamage(uintptr_t target, uintptr_t hit) {
    if (g_swapped.load(std::memory_order_relaxed) == 0 || g_faulted.load(std::memory_order_relaxed)) {
        return;
    }
    const float hits = Current().hits;
    std::lock_guard lock(g_lock);
    Record* found = g_book.Find(target);
    if (!found) return;
    float amount = 0.0f;
    if (!Read(hit + kHitAmount, &amount, sizeof(amount))) return;
    const float health = Get<float>(target + kHealth, NAN);
    const float most = Get<float>(target + kMostHealth, NAN);
    const uint32_t flags = Get<uint32_t>(hit + kHitFlags, 0);
    // The mod's own hit: what it sent, found again (the game lands a share of it on an Oni).
    float sent = NAN, seen = NAN;
    const bool mod = (flags & kModHitFlag) != 0;
    if (mod && g_sent.Take(target, GetTickCount64(), &sent)) {
        if (ShareOf(amount, sent, &seen)) {
            g_share = LearnShare(g_share, seen);
        }
    } else {
        sent = NAN;
    }
    // The Oni's hits (`hits`): he takes that many times the hits of the plain enemy he was.
    // damage.txt (HitsToKill.h): never under the strike's least, whatever `hits` makes of it.
    const float now = hitskill::Floored(target, mod, ByHits(amount, sent, g_share, health, hits));
    const bool wrote = now != amount && WriteFloat(hit + kHitAmount, now);
    const float landed = wrote ? now : amount;
    if (amount < 0.0f && amount > kKillAmount) {
        ++found->hits;
        const float plain = std::isfinite(sent) ? sent : -amount / g_share;
        if (!found->hit) {
            found->hit = true;
            Log("%s: oni %llX (%s, was %s; %.0f of %.0f health): %s hit %.1f, the game would "
                "land %.1f (x%.2f on an Oni), takes %.1f (hits %.2f): about %d such hits to kill "
                "him, %d on the plain %s", kName, static_cast<unsigned long long>(target),
                animal::Name(found->to), animal::Name(found->from), static_cast<double>(health),
                static_cast<double>(most), mod ? "the mod's" : "the game's",
                static_cast<double>(plain), static_cast<double>(-amount),
                static_cast<double>(std::isfinite(seen) ? seen : g_share),
                static_cast<double>(-landed), static_cast<double>(hits),
                HitsToKill(most, plain, hits), HitsToKill(most, plain, 1.0f),
                animal::Name(found->from));
        } else {
            Log("%s: oni %llX hit %d (%s): %.1f -> %.1f of %.0f health (the hit %.1f, the game "
                "would land %.1f)", kName, static_cast<unsigned long long>(target), found->hits,
                mod ? "the mod's" : "the game's", static_cast<double>(health),
                static_cast<double>(health + landed), static_cast<double>(most),
                static_cast<double>(plain), static_cast<double>(-amount));
        }
    }
    const Record r = *found;
    if (!KillingBlow(health, landed)) return;
    // Before the game counts the kill: his own archetype back, so the story's counters get it
    // and no Legends one does.
    Log("%s: oni %llX killed by hit %d", kName, static_cast<unsigned long long>(target), r.hits);
    if (ArchetypeNow(target) == r.to) {
        Restore(r, "killing blow");
    } else {
        g_book.Remove(target);
    }
    g_swapped.store(g_book.count(), std::memory_order_relaxed);
}

bool Swapped(uintptr_t target) {
    if (g_swapped.load(std::memory_order_relaxed) == 0 || !target) return false;
    std::lock_guard lock(g_lock);
    return g_book.Find(target) != nullptr;
}

void NoteSent(uintptr_t target, float amount) {
    if (g_swapped.load(std::memory_order_relaxed) == 0 || !target) return;
    std::lock_guard lock(g_lock);
    if (g_book.Find(target)) g_sent.Note(target, amount, GetTickCount64());
}

// The feature table's row (docs/FEATURE-BASE.md P3): the hub's calls, unchanged, from the table.
namespace {

class TableRowFeature final : public feature::Feature {
public:
    std::string_view Name() const override { return "legends"; }
    // Legends enemies in normal fights: SetArchetype checked, logged.
    bool Install(const feature::InstallCtx& c) override {
        legends::Install(c.base);
        return true;
    }
    void Remove() override {
        legends::Remove();
    }
    // The image's body block, after the horde (P5): legends_enemies.txt, the game's enemies
    // swapped to their Oni archetypes, and back.
    void OnBody(const feature::BodyCtx& c) override {
        legends::Tick(c.jin, c.bodyHero);
    }
    // The control thread's reads of this feature's files (P7), at its points (Features.cpp
    // `.reads`), moved from the hub as they were.
    void ReadSwitch(const feature::SwitchView& v) override {
        // legends_enemies.txt: the game's enemies swapped to their Oni archetypes in normal
        // fights (LegendsEnemiesGame.h, docs/LEGENDS-ENEMIES.md). Off with no file.
        {
            switches::Stream file(v.Dir(), L"legends_enemies.txt");
            const bool exists = static_cast<bool>(file);
            std::string text;
            if (exists) {
                text.assign(std::istreambuf_iterator<char>(file), std::istreambuf_iterator<char>());
                if (text.size() > 4096) {
                    text.resize(4096);
                }
            }
            legends::SetSettings(exists, text);
        }
    }
};
TableRowFeature g_tableRow;

}  // namespace

feature::Feature& TableRow() { return g_tableRow; }

}  // namespace tsv::legends
