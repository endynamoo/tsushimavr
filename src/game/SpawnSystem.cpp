// The mod's one spawn system, the game side (SpawnSystem.h has the rules and the design).
// The calls into the game and the retirement of members that never appear moved here from
// MoreEnemies.cpp (2026-12-09); every caller makes its members through Spawn.

#include "game/SpawnSystem.h"

#include <windows.h>

#include <atomic>
#include <cmath>
#include <cstdio>
#include <cstring>

#include "common/Log.h"
#include "debug/DebugTools.h"
#include "game/AnimalKind.h"

namespace tsv::spawnsys {
namespace {

// The game's "defeat this member" (+0x9455A0; MoreEnemies.cpp checks its bytes with the
// horde's): nothing if its state (+0xA4) is 3; with a person, the person's own defeat; with
// none, the roster's member state setter (state 3). The member stays in the roster's list.
constexpr uintptr_t kDefeatMemberAt = 0x9455A0;

using DefeatMemberFn = void (*)(uintptr_t member);
using MaySpawnFn = bool (*)(uintptr_t manager, uint64_t kind);
using MakeMemberFn = uintptr_t* (*)(uintptr_t manager, uintptr_t* member, uintptr_t roster,
                                    uintptr_t entry, int32_t index);
using AddToListFn = void (*)(uintptr_t list, const uintptr_t* item);
using ReleaseFn = void (*)(uintptr_t object);

constexpr int kMostMembersRead = 64;
constexpr int kMostEntriesRead = 256;
constexpr uint64_t kLookMs = 250;
constexpr uint64_t kSummaryMs = 10000;
constexpr float kCensusCm = 20000.0f;  // the death feed: hostile people within 200 m of Jin
constexpr int kMostCensus = 400;  // war scale (2026-12-09)
constexpr int kMostCopies = 64;        // entries copied with another kind, kept for the run

std::atomic<uintptr_t> g_base{0};
std::atomic<bool> g_ready{false};
std::atomic<int> g_cap{48};
std::atomic<float> g_fps{50.0f};

std::recursive_mutex g_lock;
Registry g_registry;          // under g_lock
Inbox g_inbox[kCallers];      // under g_lock
Deaths g_deaths;              // under g_lock
Watch g_watch;                // under g_lock (the game thread)
Released g_releasedAllies;    // under g_lock
Tally g_tally;                // under g_lock
Budget g_budget;              // under g_lock
alignas(16) uint8_t g_copies[kMostCopies][horde::kEntryStride] = {};  // under g_lock
int g_nextCopy = 0;

// The game thread's own.
horde::FrameRate g_rate;
int32_t g_lastClock = 0;
LARGE_INTEGER g_lastFrame{};
uint64_t g_lastLook = 0, g_lastSummary = 0;
uint64_t g_lastMadeSum = 0;
std::atomic<uintptr_t> g_oniWaiting[kMostOniWaiting] = {};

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

uintptr_t Base() { return g_base.load(std::memory_order_relaxed); }

uintptr_t VtableRva(uintptr_t object) {
    const uintptr_t base = Base();
    const uintptr_t vt = Get<uintptr_t>(object, 0);
    return vt > base && vt - base < 0x4000000 ? vt - base : 0;
}

bool IsPerson(uintptr_t object) {
    const uintptr_t vt = VtableRva(object);
    return vt == animal::kStepVtable || vt == animal::kStepSwapVtable;
}

bool CallMaySpawn(uintptr_t manager, uint64_t kind) {
    __try {
        return reinterpret_cast<MaySpawnFn>(Base() + horde::kMaySpawn)(manager, kind);
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
}

// Makes a member of `roster` for `entry`, as the roster's start does, and puts it in the
// roster's list. 0 if it could not.
uintptr_t CallMake(uintptr_t manager, uintptr_t roster, uintptr_t entry, int32_t index) {
    __try {
        const uintptr_t base = Base();
        uintptr_t member = 0;
        reinterpret_cast<MakeMemberFn>(base + horde::kMakeMember)(manager, &member, roster, entry,
                                                                  index);
        if (!member) return 0;
        reinterpret_cast<AddToListFn>(base + horde::kAddToList)(roster + horde::kMembers, &member);
        // The maker's own reference goes, as in the start; the roster's list keeps one.
        int32_t* refs = reinterpret_cast<int32_t*>(member + horde::kRefs);
        if (--*refs == 0) {
            reinterpret_cast<ReleaseFn>(base + horde::kRelease)(member);
            return 0;
        }
        return member;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return 0;
    }
}

bool CallDefeat(uintptr_t member) {
    __try {
        reinterpret_cast<DefeatMemberFn>(Base() + kDefeatMemberAt)(member);
        return true;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
}

bool InRosterList(uintptr_t roster, uintptr_t member) {
    const uintptr_t list = Get<uintptr_t>(roster + horde::kMembers, 0);
    const int32_t n = Get<int32_t>(roster + horde::kMemberCount, 0);
    for (int i = 0; list && member && i < n && i < 4096; ++i) {
        if (Get<uintptr_t>(list + static_cast<uintptr_t>(i) * 8, 0) == member) return true;
    }
    return false;
}

// A member's fields that say how far its spawning came (the constructor +0x945020 sets them;
// +0x946490 sets the person and drops +0x98), for the log.
void MemberFields(uintptr_t member, char* out, size_t size) {
    std::snprintf(out, size,
                  "state %d, +0x78 %d, +0x88 %d, +0x90 %llX, +0x98 %llX, +0xA0 %u, +0xA1 %u, "
                  "+0xC4 %u, +0xC7 %u, +0xC8 %d",
                  Get<int32_t>(member + horde::kMemberState, -99), Get<int32_t>(member + 0x78, -99),
                  Get<int32_t>(member + 0x88, -99),
                  static_cast<unsigned long long>(Get<uint64_t>(member + 0x90, 0)),
                  static_cast<unsigned long long>(Get<uintptr_t>(member + 0x98, 0)),
                  Get<uint8_t>(member + 0xA0, 0xFF), Get<uint8_t>(member + 0xA1, 0xFF),
                  Get<uint8_t>(member + 0xC4, 0xFF), Get<uint8_t>(member + 0xC7, 0xFF),
                  Get<int32_t>(member + 0xC8, -99));
}

// Why a member of ours had no person after kAppearMs, as far as the game's fields tell: its
// own fields beside those of a member of the same roster that did appear, the roster's
// encounter (+0x250) and its mode (+0x708: 2 lets the AI take members with no person), and
// whether the spawn manager may spawn its kind now.
void LogWhyUnspawned(const char* who, uintptr_t roster, uintptr_t member) {
    char mine[200] = {}, theirs[200] = "none of its members has a person";
    MemberFields(member, mine, sizeof(mine));
    const uintptr_t list = Get<uintptr_t>(roster + horde::kMembers, 0);
    const int32_t n = Get<int32_t>(roster + horde::kMemberCount, 0);
    for (int i = 0; list && i < n && i < kMostMembersRead; ++i) {
        const uintptr_t other = Get<uintptr_t>(list + static_cast<uintptr_t>(i) * 8, 0);
        if (other && other != member && Get<uintptr_t>(other + horde::kMemberPerson, 0)) {
            MemberFields(other, theirs, sizeof(theirs));
            break;
        }
    }
    const uintptr_t encounter = Get<uintptr_t>(roster + 0x250, 0);
    const uintptr_t manager = Get<uintptr_t>(Base() + horde::kSpawnManager, 0);
    const uint64_t kind = Get<uint64_t>(member + horde::kMemberKind, 0);
    Log("%s: why member %p never appeared: its fields: %s; a member that appeared: %s; roster "
        "task word %u, %d members, encounter %p (mode %d); the spawn manager may spawn its kind "
        "%llX now: %s",
        who, reinterpret_cast<void*>(member), mine, theirs,
        static_cast<unsigned>(Get<uint16_t>(roster + 0xD8, 0xFFFF)), n,
        reinterpret_cast<void*>(encounter), encounter ? Get<int32_t>(encounter + 0x708, -99) : -99,
        static_cast<unsigned long long>(kind),
        manager && kind ? (CallMaySpawn(manager, kind) ? "yes" : "NO") : "unknown");
}

// A member of ours that never appeared: defeated by the game's own code (kDefeatMemberAt) and
// left in its roster's list, never taken out (IntroHorde.h kAppearMs: bout 241's crash, the
// game's AI keeps weak pointers to a fight's members and reads them unchecked once freed).
// Returns what was done.
const char* RetireUnspawned(const char* who, uintptr_t roster, uintptr_t member) {
    if (!IsRoster(roster)) return "its roster went";
    const bool listed = InRosterList(roster, member);
    if (listed) LogWhyUnspawned(who, roster, member);
    const uintptr_t person = listed ? Get<uintptr_t>(member + horde::kMemberPerson, 0) : 0;
    const int32_t state = Get<int32_t>(member + horde::kMemberState, -99);
    if (horde::WhatOfUnspawned(listed, person != 0, state) == horde::Unspawned::Leave) {
        return !listed  ? "NOT found in its roster (left to the game)"
               : person ? "its person came after all (left to the game)"
                        : "already defeated (left in its roster)";
    }
    if (!CallDefeat(member)) return "the game's defeat FAILED (left in its roster as it was)";
    return Get<int32_t>(member + horde::kMemberState, -99) == horde::kMemberDefeated
               ? "defeated in its roster by the game's code (left in its list)"
               : "the game's defeat left its state as it was (left in its roster)";
}

bool PersonAlive(uintptr_t who) {
    return Get<int32_t>(who + horde::kLife, -1) == 0 && Get<float>(who + horde::kHealth, 0.0f) > 0.0f;
}

// What is read of a member now (under g_lock).
Look LookAt(const Member& m) {
    Look l;
    l.rosterLive = IsRoster(m.roster);
    if (!l.rosterLive) return l;
    const uintptr_t who = Get<uintptr_t>(m.member + horde::kMemberPerson, 0);
    // A bear of a wildlife group (MoreEnemies.h groups::WildFighter) is a CHorse, a CStep
    // underneath (place, life and health the same fields): without this a copied bear that
    // appeared would be taken for one that never did, and retired.
    const bool beast = who && VtableRva(who) == animal::kHorseVtable &&
                       animal::IsAnimal(Get<int32_t>(who + horde::kArchetype, -1)) &&
                       Get<int32_t>(who + horde::kArchetype, -1) != animal::kHorse;
    if (who && (IsPerson(who) || beast)) {
        l.person = who;
        l.alive = PersonAlive(who);
        l.atKnown = Read(who + horde::kPlace, l.at, sizeof(l.at)) && std::isfinite(l.at[0]);
    }
    return l;
}

Note NoteOf(Event e, const Member& m, uint64_t now) {
    Note n;
    n.event = e;
    n.member = m.member;
    n.roster = m.roster;
    n.person = m.person;
    n.group = m.group;
    n.faction = m.faction;
    n.madeMs = m.madeMs;
    n.ms = now;
    std::memcpy(n.at, m.at, sizeof(n.at));
    return n;
}

// Every member's step: appeared, died, retired, its roster gone. Under g_lock.
void StepMembers(uint64_t now) {
    int retired = 0;
    g_registry.ForEach([&](Member& m) {
        const Event e = Step(m, LookAt(m), now);
        if (e == Event::None) return;
        // Retirements spread over the looks (MayRetire): this one waits for the next look.
        if (e == Event::NeverAppeared && !MayRetire(retired++)) return;
        const int c = static_cast<int>(m.caller);
        g_inbox[c].Push(NoteOf(e, m, now));
        if (e == Event::Appeared) {
            ++g_tally.appeared[c];
            return;
        }
        if (e == Event::Died && !Hostile(m.faction)) {
            ++g_tally.died[c];
            ++g_tally.diedBy[static_cast<int>(m.faction)];
            g_releasedAllies.Add(m.person);
            g_watch.Drop(m.person);
            Log("spawn: a %s member (%s) is down: not in the death feed (Jin's side)",
                CallerName(m.caller), FactionName(m.faction));
        } else if (e == Event::Died) {
            ++g_tally.died[c];
            ++g_tally.diedBy[static_cast<int>(m.faction)];
            Death d;
            d.person = m.person;
            d.faction = m.faction;
            d.archetype = m.person ? Get<int32_t>(m.person + horde::kArchetype, -1) : -1;
            d.ours = true;
            d.caller = m.caller;
            d.ms = now;
            std::memcpy(d.at, m.at, sizeof(d.at));
            g_deaths.Push(d);
            g_watch.Drop(m.person);
        } else if (e == Event::NeverAppeared) {
            ++g_tally.never[c];
            const char* done = RetireUnspawned(CallerName(m.caller), m.roster, m.member);
            Log("spawn: a %s member (%s, roster %p) did not appear in %.0f s: %s", CallerName(m.caller),
                FactionName(m.faction), reinterpret_cast<void*>(m.roster),
                static_cast<double>(kAppearMs) / 1000.0, done);
        }
        m = Member{};
    });
}

// One of the mod's allies, now or released. Under g_lock.
bool AllyLocked(uintptr_t person) {
    if (!person) return false;
    if (g_releasedAllies.Has(person)) return true;
    const Member* m = g_registry.FindPerson(person);
    return m && !Hostile(m->faction);
}

// The hostile people near Jin: those seen alive are watched; one watched and not seen now is a
// death if his person is still a person and not alive. Under g_lock.
void Census(uint64_t now) {
    static debugtools::NearFoe foes[kMostCensus];  // large: not on the game's stack
    static Watched missing[Watch::kSize];
    const int n = debugtools::AllFoesNear(foes, kMostCensus, kCensusCm, nullptr);
    for (int i = 0; i < n; ++i) {
        float at[3] = {};
        if (AllyLocked(foes[i].who)) continue;  // Jin's side (Ghost Host's clones): not watched
        if (!Read(foes[i].who + horde::kPlace, at, sizeof(at))) continue;
        g_watch.Seen(foes[i].who, foes[i].archetype, at, now);
    }
    const int m = g_watch.Missing(now, missing, Watch::kSize);
    for (int i = 0; i < m; ++i) {
        const Watched& w = missing[i];
        if (!IsPerson(w.person)) {
            g_watch.Drop(w.person);  // freed (unloaded): not a death anyone saw
            continue;
        }
        if (PersonAlive(w.person)) continue;  // out of range only
        Death d;
        d.person = w.person;
        d.archetype = Get<int32_t>(w.person + horde::kArchetype, w.archetype);
        const Member* ours = g_registry.FindPerson(w.person);
        d.ours = ours != nullptr;
        d.caller = ours ? ours->caller : Caller::Groups;
        d.faction = ours ? ours->faction : FactionOfArchetype(d.archetype);
        d.ms = now;
        if (!Read(w.person + horde::kPlace, d.at, sizeof(d.at))) std::memcpy(d.at, w.at, sizeof(d.at));
        g_deaths.Push(d);
        if (!ours) ++g_tally.diedBy[static_cast<int>(d.faction)];
        g_watch.Drop(w.person);
    }
}

// The Oni members waiting to appear, for the flavor hook (any thread).
void PublishOniWaiting() {
    int k = 0;
    g_registry.ForEach([&](const Member& m) {
        if (k < kMostOniWaiting && m.faction == Faction::Oni && m.life == Life::Waiting) {
            g_oniWaiting[k++].store(m.member, std::memory_order_relaxed);
        }
    });
    for (; k < kMostOniWaiting; ++k) g_oniWaiting[k].store(0, std::memory_order_relaxed);
}

void Summary(uint64_t now) {
    uint64_t made = 0;
    for (int c = 0; c < kCallers; ++c) made += g_tally.made[c];
    if (made == 0 && g_registry.ForCap() == 0) return;  // nothing of the mod's yet: quiet
    char line[1400];
    size_t at = 0;
    for (int c = 0; c < kCallers; ++c) {
        const Filter f = ByCaller(static_cast<Caller>(c));
        uint64_t refused = 0;
        for (int r = 0; r < static_cast<int>(Refusal::Count); ++r) refused += g_tally.refused[c][r];
        if (!g_tally.made[c] && !refused && !g_registry.Count(f)) continue;
        const int w = std::snprintf(line + at, sizeof(line) - at,
                                    "%s%s %d alive %d waiting (made %llu, appeared %llu, died %llu, "
                                    "never appeared %llu, refused %llu)",
                                    at ? "; " : "", CallerName(static_cast<Caller>(c)),
                                    g_registry.Alive(f), g_registry.Waiting(f),
                                    static_cast<unsigned long long>(g_tally.made[c]),
                                    static_cast<unsigned long long>(g_tally.appeared[c]),
                                    static_cast<unsigned long long>(g_tally.died[c]),
                                    static_cast<unsigned long long>(g_tally.never[c]),
                                    static_cast<unsigned long long>(refused));
        if (w < 0 || static_cast<size_t>(w) >= sizeof(line) - at) break;
        at += static_cast<size_t>(w);
    }
    const Filter mongol = ByFaction(Faction::Mongol), oni = ByFaction(Faction::Oni),
                 ally = ByFaction(Faction::Ally);
    Log("spawn: %d of the mod's members (cap %d), budget %.1f, %.0f fps (guard %.0f); Mongol %d "
        "alive %d waiting, made %llu, deaths seen %llu; Oni %d alive %d waiting, made %llu, deaths "
        "seen %llu; Ally %d alive %d waiting, made %llu, down %llu; by caller: %s",
        g_registry.ForCap(), g_cap.load(), static_cast<double>(g_budget.tokens()), g_rate.Fps(),
        static_cast<double>(g_fps.load()), g_registry.Alive(mongol), g_registry.Waiting(mongol),
        static_cast<unsigned long long>(g_tally.madeBy[0]),
        static_cast<unsigned long long>(g_tally.diedBy[0]), g_registry.Alive(oni),
        g_registry.Waiting(oni), static_cast<unsigned long long>(g_tally.madeBy[1]),
        static_cast<unsigned long long>(g_tally.diedBy[1]), g_registry.Alive(ally),
        g_registry.Waiting(ally), static_cast<unsigned long long>(g_tally.madeBy[2]),
        static_cast<unsigned long long>(g_tally.diedBy[2]), at ? line : "none");
    g_lastMadeSum = made;
    (void)now;
}

}  // namespace

std::recursive_mutex& Lock() { return g_lock; }

void SetGame(uintptr_t base, bool ready) {
    g_base.store(base);
    g_ready.store(ready);
    Log("spawn: the spawn system %s (one path for the groups, the horde, legends, the Oni groups, "
        "the fortress and the clones)",
        ready ? "ready" : "NOT ready (the roster code is not as expected: nothing is made)");
}

bool Ready() { return g_ready.load(std::memory_order_relaxed); }

void SetLimits(int cap, float fps) {
    const int was = g_cap.exchange(cap);
    const float wasFps = g_fps.exchange(fps);
    if (was != cap || wasFps != fps) {
        Log("spawn: at most %d of the mod's members alive or waiting at once, none made by the "
            "background callers under %.0f fps, %.0f a second (%.0f at once)",
            cap, static_cast<double>(fps), static_cast<double>(kBudgetPerSecond),
            static_cast<double>(kBudgetBurst));
    }
}

uintptr_t Spawn(const Request& r, const char** why, Refusal* refusal) {
    const char* unused = nullptr;
    const char*& reason = why ? *why : unused;
    Refusal no = Refusal::None;
    Refusal& out = refusal ? *refusal : no;
    const int c = static_cast<int>(r.caller);
    auto refuse = [&](Refusal x) -> uintptr_t {
        out = x;
        reason = RefusalName(x);
        if (c >= 0 && c < kCallers) ++g_tally.refused[c][static_cast<int>(x)];
        return 0;
    };
    if (c < 0 || c >= kCallers) return refuse(Refusal::NotReady);
    std::lock_guard lock(g_lock);
    if (!Ready()) return refuse(Refusal::NotReady);
    const uint64_t now = GetTickCount64();
    g_budget.Refill(now);
    const float fps = g_fps.load(std::memory_order_relaxed);
    const Refusal limit = Admit(r.caller, g_registry.ForCap(), g_cap.load(std::memory_order_relaxed),
                                g_rate.Room(fps), g_budget, g_registry.Full());
    if (limit != Refusal::None) return refuse(limit);
    if (!IsRoster(r.roster)) return refuse(Refusal::RosterGone);
    const uintptr_t manager = Get<uintptr_t>(Base() + horde::kSpawnManager, 0);
    if (!manager) return refuse(Refusal::NotReady);
    uintptr_t entry = r.entry;
    if (entry && r.kind) {
        uint8_t* copy = g_copies[g_nextCopy];
        if (!Read(entry, copy, horde::kEntryStride)) return refuse(Refusal::NoEntry);
        g_nextCopy = (g_nextCopy + 1) % kMostCopies;
        std::memcpy(copy, &r.kind, sizeof(r.kind));
        entry = reinterpret_cast<uintptr_t>(copy);
    }
    const uint64_t kind = entry ? Get<uint64_t>(entry, 0) : 0;
    if (!kind) return refuse(Refusal::NoEntry);
    if (!CallMaySpawn(manager, kind)) return refuse(Refusal::MayNot);
    const int32_t index = Get<int32_t>(r.roster + horde::kMemberCount, -1);
    const uintptr_t member = index >= 0 && index < 4096 ? CallMake(manager, r.roster, entry, index) : 0;
    if (!member) return refuse(Refusal::MakeFailed);
    if (PolicyOf(r.caller).budget) g_budget.Take();
    Member m;
    m.member = member;
    m.roster = r.roster;
    m.caller = r.caller;
    m.faction = r.faction;
    m.group = r.group;
    m.madeMs = now;
    g_registry.Add(m);  // room was checked (Admit's Full)
    ++g_tally.made[c];
    ++g_tally.madeBy[static_cast<int>(r.faction)];
    out = Refusal::None;
    reason = "";
    return member;
}

void Tick(bool playing) {
    if (!Ready()) return;
    const uintptr_t base = Base();
    // The frame rate: one sample for each game frame (the clock moved).
    const int32_t clock = Get<int32_t>(base + horde::kClock, 0);
    if (clock != g_lastClock) {
        LARGE_INTEGER now{}, frequency{};
        QueryPerformanceCounter(&now);
        QueryPerformanceFrequency(&frequency);
        if (g_lastFrame.QuadPart && frequency.QuadPart) {
            g_rate.Add(static_cast<double>(now.QuadPart - g_lastFrame.QuadPart) * 1000.0 /
                       static_cast<double>(frequency.QuadPart));
        }
        g_lastFrame = now;
        g_lastClock = clock;
    }
    const uint64_t now = GetTickCount64();
    if (now - g_lastLook < kLookMs) return;
    g_lastLook = now;
    std::lock_guard lock(g_lock);
    g_budget.Refill(now);
    StepMembers(now);
    if (playing) Census(now);
    PublishOniWaiting();
    if (now - g_lastSummary >= kSummaryMs) {
        g_lastSummary = now;
        Summary(now);
    }
}

const horde::FrameRate& Rate() { return g_rate; }

int TakeNotes(Caller c, Note* out, int most) {
    const int i = static_cast<int>(c);
    if (i < 0 || i >= kCallers || !out) return 0;
    std::lock_guard lock(g_lock);
    return g_inbox[i].Take(out, most);
}

int Count(const Filter& f) {
    std::lock_guard lock(g_lock);
    return g_registry.Count(f);
}

int AliveCount(const Filter& f) {
    std::lock_guard lock(g_lock);
    return g_registry.Alive(f);
}

int CapCount() {
    std::lock_guard lock(g_lock);
    return g_registry.ForCap();
}

int Cap() { return g_cap.load(std::memory_order_relaxed); }

bool IsOurs(uintptr_t member, Caller* caller) {
    if (!member) return false;
    std::lock_guard lock(g_lock);
    const Member* m = g_registry.Find(member);
    if (m && caller) *caller = m->caller;
    return m != nullptr;
}

bool Record(uintptr_t member, Member* out) {
    std::lock_guard lock(g_lock);
    const Member* m = g_registry.Find(member);
    if (m && out) *out = *m;
    return m != nullptr;
}

const char* Release(uintptr_t member, const char* who) {
    if (!member) return "no member";
    std::lock_guard lock(g_lock);
    const Member* m = g_registry.Find(member);
    if (!m) return "not one of the mod's members now (left to the game)";
    const uintptr_t roster = m->roster;
    if (!Hostile(m->faction)) {
        // Still Jin's side when it falls (the defeat below), and after the registry forgets it.
        g_releasedAllies.Add(m->person ? m->person : Get<uintptr_t>(member + horde::kMemberPerson, 0));
    }
    const char* done = "";
    if (!IsRoster(roster)) {
        done = "its roster went (left to the game)";
    } else {
        const uintptr_t person = Get<uintptr_t>(member + horde::kMemberPerson, 0);
        if (!person) {
            done = RetireUnspawned(who, roster, member);
        } else if (IsPerson(person) && PersonAlive(person)) {
            done = CallDefeat(member) ? "defeated by the game's own code (its person falls; left in "
                                        "its roster, nothing freed)"
                                      : "the game's defeat FAILED (left as it was)";
        } else {
            done = "already down (left to the game)";
        }
    }
    g_registry.Remove(member);
    return done;
}

void ForgetRoster(uintptr_t roster) {
    std::lock_guard lock(g_lock);
    g_registry.ForgetRoster(roster);
}

bool MaySpawn(uint64_t kind, bool* answer) {
    const uintptr_t manager = Ready() ? Get<uintptr_t>(Base() + horde::kSpawnManager, 0) : 0;
    if (!manager || !answer) return false;
    *answer = CallMaySpawn(manager, kind);
    return true;
}

uintptr_t EntryOf(uintptr_t roster, uintptr_t member) {
    const uintptr_t data = Get<uintptr_t>(roster + horde::kRosterData, 0);
    const uintptr_t entries = Get<uintptr_t>(data + horde::kEntries, 0);
    const int32_t n = Get<int32_t>(data + horde::kEntryCount, 0);
    uint8_t mine[0x28];
    if (!data || !entries || n <= 0 || !Read(member + horde::kMemberKind, mine, sizeof(mine))) {
        return 0;
    }
    uintptr_t sameKind = 0;
    for (int i = 0; i < n && i < kMostEntriesRead; ++i) {
        const uintptr_t e = entries + static_cast<uintptr_t>(i) * horde::kEntryStride;
        uint8_t theirs[0x28];
        if (!Read(e, theirs, sizeof(theirs))) return 0;
        if (std::memcmp(mine, theirs, sizeof(mine)) == 0) return e;
        if (!sameKind && std::memcmp(mine, theirs, 8) == 0) sameKind = e;
    }
    return sameKind;
}

bool IsRoster(uintptr_t roster) { return roster && VtableRva(roster) == horde::kRosterVtable; }

Faction FactionOfPerson(uintptr_t person) {
    if (!person) return Faction::Mongol;
    {
        std::lock_guard lock(g_lock);
        if (const Member* m = g_registry.FindPerson(person)) return m->faction;
        if (g_releasedAllies.Has(person)) return Faction::Ally;
    }
    return FactionOfArchetype(Get<int32_t>(person + horde::kArchetype, -1));
}

bool IsAllyPerson(uintptr_t person) {
    if (!person) return false;
    std::lock_guard lock(g_lock);
    return AllyLocked(person);
}

bool IsModMade(uintptr_t person) {
    if (!person) return false;
    std::lock_guard lock(g_lock);
    return g_registry.FindPerson(person) != nullptr;
}

int DeathsSince(uint64_t* cursor, Death* out, int most) {
    std::lock_guard lock(g_lock);
    return g_deaths.Since(cursor, out, most);
}

int OniPeople(uintptr_t* who, float (*at)[3], int most) {
    std::lock_guard lock(g_lock);
    int n = 0;
    g_registry.ForEach([&](const Member& m) {
        if (n >= most || m.faction != Faction::Oni || m.life != Life::Alive || !m.person ||
            !m.atKnown) {
            return;
        }
        if (who) who[n] = m.person;
        if (at) std::memcpy(at[n], m.at, sizeof(m.at));
        ++n;
    });
    return n;
}

int HostileAliveNear(const float at[3], float cm) {
    if (!at) return 0;
    std::lock_guard lock(g_lock);
    int n = 0;
    g_registry.ForEach([&](const Member& m) {
        if (!Hostile(m.faction) || m.life != Life::Alive || !m.person || !m.atKnown) return;
        const float dx = m.at[0] - at[0], dy = m.at[1] - at[1];
        if (dx * dx + dy * dy <= cm * cm) ++n;
    });
    return n;
}

int OniWaitingMembers(uintptr_t* out, int most) {
    int n = 0;
    for (int i = 0; i < kMostOniWaiting && n < most; ++i) {
        const uintptr_t m = g_oniWaiting[i].load(std::memory_order_relaxed);
        if (m) out[n++] = m;
    }
    return n;
}

}  // namespace tsv::spawnsys
