#include "game/LegendsEnemiesGame.h"

#include <windows.h>

#include <atomic>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <mutex>

#include "common/Log.h"
#include "debug/DebugTools.h"
#include "game/AnimalKind.h"
#include "game/EliteBoss.h"
#include "game/GameMove.h"
#include "game/LegendsEnemies.h"
#include "game/MoreEnemies.h"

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
    Log("%s: Legends enemies in normal fights: %s", kName,
        g_ready.load() ? "ready (legends_enemies.txt turns it on)"
        : !set         ? "NOT ready (SetArchetype +0x69DE50 is not as expected)"
        : !flagsOf     ? "NOT ready (the flags' reader +0xB3E4B0 is not as expected)"
                       : "NOT ready (the archetype flags at +0x1821E80 are not as expected)");
}

void Remove() {
    g_ready.store(false);
    std::lock_guard lock(g_lock);
    g_book.Clear();
    g_seen.Clear();
    g_sent.Clear();
    g_swapped.store(0);
}

void SetSettings(bool exists, const std::string& text) {
    int bad = 0;
    const Settings s = Parse(text.c_str(), exists, &bad);
    {
        std::lock_guard lock(g_settingsLock);
        if (g_settingsKnown && SameSettings(s, g_settings)) return;
        g_settings = s;
        g_settingsKnown = true;
    }
    if (!s.on) {
        Log("%s: legends_enemies.txt %s: off%s", kName, exists ? "says off" : "not there",
            g_swapped.load() ? " (the swapped enemies get their own archetype back)" : "");
        return;
    }
    Log("%s: legends_enemies.txt there: ON, chance %.2f, only %s, hits %.2f (a swapped enemy "
        "takes %.2f times the hits of the plain one), probe %s%s%s",
        kName, static_cast<double>(s.chance), s.only >= 0 ? animal::Name(s.only) : "any",
        static_cast<double>(s.hits), static_cast<double>(s.hits), s.probe ? "on" : "off",
        bad ? ", lines not understood: " : "",
        bad ? std::to_string(bad).c_str() : "");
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
    }
    std::lock_guard lock(g_lock);
    if (jin && jin != g_lastJin) {
        g_lastJin = jin;  // a load: who was seen is seen anew
        g_seen.Clear();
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
    g_seen.Prune(now, kForgetMs);
    g_swapped.store(g_book.count(), std::memory_order_relaxed);
}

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
    const float now = ByHits(amount, sent, g_share, health, hits);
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

void NoteSent(uintptr_t target, float amount) {
    if (g_swapped.load(std::memory_order_relaxed) == 0 || !target) return;
    std::lock_guard lock(g_lock);
    if (g_book.Find(target)) g_sent.Note(target, amount, GetTickCount64());
}

}  // namespace tsv::legends
