#include "game/OniGroupsGame.h"
#include "core/PerfHook.h"  // perf/game-thread

#include <windows.h>

#include <safetyhook.hpp>

#include <atomic>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <mutex>
#include <string>

#include "common/Log.h"
#include "game/AnimalKind.h"
#include "game/GroupWatchGame.h"
#include "game/IntroHorde.h"
#include "game/LegendsBridgeGame.h"
#include "game/LegendsEnemiesGame.h"
#include "game/OniAbilitiesGame.h"
#include "game/OniMasksGame.h"
#include "game/LegendsLooks.h"
#include "game/MoreEnemies.h"
#include "game/OniGroups.h"
#include "game/Overrun.h"
#include "game/SpawnSystem.h"

// oni.txt's Oni groups (OniGroups.h has the rules and how a group is started).
namespace tsv::onigroups {
namespace {

constexpr uint64_t kLookMs = 250;
constexpr uint64_t kSummaryMs = 10000;
constexpr uint64_t kBookMs = 2000;      // what the rosters' kinds spawn, learned this often
constexpr uint64_t kWhyLineMs = 10000;  // one "not made an Oni group" line at most this often
constexpr int kMostMembersRead = 64;
constexpr int kMostBookRead = 512;

// The systemic pools' spawn (+0x9FA9F0), around its instantiate (docs/SPAWN-NEVER-APPEARS.md "Oni
// groups of their own"): movaps [rsp+0x70],xmm3 (the place, row 3 of the spawn's 4x4); call
// +0x93B990 (the proxy put there); xor edx,edx; mov rcx,rbx; call +0x5A3AB0 (instantiate: the
// root object); mov r15,rax; test rax,rax; je. Hooked before the instantiate (+0x9FAA79) and
// after it (+0x9FAA83).
constexpr uintptr_t kSpawnCodeAt = 0x9FAA6F;
constexpr uint8_t kSpawnCode[] = {0x0F, 0x29, 0x5C, 0x24, 0x70, 0xE8, 0x17, 0x0F, 0xF4, 0xFF,
                                  0x33, 0xD2, 0x48, 0x8B, 0xCB, 0xE8, 0x2D, 0x90, 0xBA, 0xFF,
                                  0x4C, 0x8B, 0xF8, 0x48, 0x85, 0xC0, 0x0F, 0x84};
constexpr uintptr_t kSpawnBeforeAt = 0x9FAA79, kSpawnAfterAt = 0x9FAA83;
constexpr uintptr_t kSpawnPlaceOnStack = 0x70;
// A game object's instance record (+0x38: +0x9D4F40, +0x9D4D00): the same for every object one
// instantiate made, the roster's (a game object, class 0x1AD) too.
constexpr uintptr_t kObjectInstance = 0x38;

std::mutex g_settingsLock;
Settings g_settings;
bool g_known = false;
std::atomic<uint32_t> g_version{0};

SafetyHookMid g_spawnBefore, g_spawnAfter;
std::atomic<bool> g_hooksReady{false};  // the spawn hooks and the roster start's (MoreEnemies)

// The pools' spawn on this thread (between the two hooks), and where it is put.
thread_local bool t_inSpawn = false;
thread_local float t_spawnAt[3] = {};
// The entry the roster start's MakeMember is given instead (one at a time on a thread).
thread_local uint8_t t_entry[horde::kEntryStride] = {};

// Under spawnsys::Lock(): the game thread's tick, the roster start and the spawn hooks.
uint32_t g_seenVersion = 0;
Settings g_now;
Groups g_groups;
KindBook g_book;
SystemicSpawns g_spawns;
uint32_t g_usable = 0;                 // bit i: kind i loaded, allowed and not banned now
uint32_t g_banned = 0;                 // bit i: kind i's members got no person in a group
int32_t g_kindArchetype[kMostKinds] = {};
int g_nextPlan = 0;
float g_jinAt[3] = {};
bool g_jinKnown = false;
// The head's view (HordeTick's eye and gaze): a roster claimed standing is changed out of it.
float g_eye[3] = {};
float g_yaw = 0.0f;
bool g_viewKnown = false;
MaskBook g_maskBook;                   // which archetypes' models carry an Oni mask
// Whether a place is in the head's view (or the view is not known).
bool Seen(const float at[3]) { return !g_viewKnown || overrun::InView(at, g_eye, g_yaw); }
uint64_t g_why[static_cast<int>(ClaimWhy::Count)] = {};
// Every roster made Oni at its start, until it ends (a group that ended leaves Oni members in it:
// the bigger groups and the hosts still leave it alone).
constexpr int kMostConverted = 64;
uintptr_t g_converted[kMostConverted] = {};
int g_nextConverted = 0;
uint64_t g_lastWhyLine = 0;
uint64_t g_spawnsSeen = 0, g_startsInSpawn = 0, g_startsOfInstance = 0;
uint64_t g_lastLook = 0, g_lastSummary = 0, g_lastBook = 0;
uintptr_t g_lastJin = 0;
uint64_t g_started = 0, g_made = 0, g_appeared = 0, g_died = 0, g_never = 0, g_persons = 0;
uint64_t g_called = 0, g_adopted = 0, g_callsRefused = 0;
bool g_saidCallsOff = false;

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

uintptr_t Base() { return reinterpret_cast<uintptr_t>(GetModuleHandleW(nullptr)); }

bool Matches(uintptr_t offset, const uint8_t* bytes, size_t size) {
    uint8_t here[64] = {};
    return size <= sizeof(here) && Read(Base() + offset, here, size) &&
           std::memcmp(here, bytes, size) == 0;
}

const char* KindText(uint64_t kind, char* buffer, size_t size) {
    if (const char* name = legends::GuessName(kind)) return name;
    std::snprintf(buffer, size, "0x%016llX", static_cast<unsigned long long>(kind));
    return buffer;
}

float FlatM(const float a[3], const float b[3]) {
    return std::hypot(a[0] - b[0], a[1] - b[1]) / 100.0f;
}

bool PlaceOk(const float p[3]) {
    return std::isfinite(p[0]) && std::isfinite(p[1]) && std::isfinite(p[2]) &&
           !(p[0] == 0.0f && p[1] == 0.0f && p[2] == 0.0f) && std::fabs(p[0]) < 2.0e6f &&
           std::fabs(p[1]) < 2.0e6f;
}

bool IsPerson(uintptr_t who) {
    const uintptr_t vt = Get<uintptr_t>(who, 0);
    const uintptr_t base = Base();
    return vt == base + animal::kStepVtable || vt == base + animal::kStepSwapVtable;
}

bool Alive(uintptr_t who) {
    return Get<int32_t>(who + horde::kLife, -1) == 0 && Get<float>(who + horde::kHealth, 0.0f) > 0.0f;
}

// The kinds' names for the log ("brute_oni, oni_archer").
std::string KindsText(const Group& g) {
    std::string text;
    for (int i = 0; i < g.entries && i < kMostEntries; ++i) {
        char hex[24];
        if (i) text += ", ";
        const int k = g.kindOf[i];
        text += k >= 0 && k < g_now.kindCount ? KindText(g_now.kinds[k], hex, sizeof(hex)) : "none";
    }
    return text;
}

// The pools' spawn, before its instantiate: this thread is in a spawn; its place.
void OnSpawnBefore(SafetyHookContext& ctx) {
    t_inSpawn = true;
    if (!Read(static_cast<uintptr_t>(ctx.rsp) + kSpawnPlaceOnStack, t_spawnAt, sizeof(t_spawnAt)) ||
        !PlaceOk(t_spawnAt)) {
        std::memset(t_spawnAt, 0, sizeof(t_spawnAt));
    }
    groupwatch::SpawnBefore(t_spawnAt);
}

// After it: the root object (rax); its instance record is kept, for rosters that start later.
void OnSpawnAfter(SafetyHookContext& ctx) {
    t_inSpawn = false;
    const uintptr_t root = static_cast<uintptr_t>(ctx.rax);
    const uintptr_t instance = root ? Get<uintptr_t>(root + kObjectInstance, 0) : 0;
    groupwatch::SpawnAfter(root, instance);
    std::lock_guard lock(spawnsys::Lock());
    ++g_spawnsSeen;
    if (instance) g_spawns.Add(instance, GetTickCount64(), t_spawnAt);
}

// The notes of the mod's Oni members (appeared, died, never appeared), into their groups.
void TakeNotes(const float jinAt[3]) {
    spawnsys::Note notes[spawnsys::Inbox::kSize];
    const int n = spawnsys::TakeNotes(spawnsys::Caller::Oni, notes, spawnsys::Inbox::kSize);
    for (int i = 0; i < n; ++i) {
        const spawnsys::Note& e = notes[i];
        Group* g = g_groups.Find(e.group);
        if (e.event == spawnsys::Event::Appeared) {
            ++g_appeared;
            if (g) ++g->appeared;
            const int32_t a = Get<int32_t>(e.person + horde::kArchetype, -1);
            float at[3] = {};
            Read(e.person + horde::kPlace, at, sizeof(at));
            Log("%s: group %u: an Oni the mod added (%p) appeared %.1f s after it was made: %s, "
                "%.0f health, %.0f m from Jin",
                kName, e.group, reinterpret_cast<void*>(e.person),
                static_cast<double>(e.ms - e.madeMs) / 1000.0, animal::Name(a),
                static_cast<double>(Get<float>(e.person + horde::kHealth, 0.0f)), FlatM(at, jinAt));
        } else if (e.event == spawnsys::Event::Died) {
            ++g_died;
            if (g) ++g->died;
            Log("%s: group %u: an Oni the mod added (%p) is down", kName, e.group,
                reinterpret_cast<void*>(e.person));
        } else if (e.event == spawnsys::Event::NeverAppeared) {
            ++g_never;
            if (g) ++g->failures;
            Log("%s: group %u: an Oni the mod added never appeared (%d of %d for this group)", kName,
                e.group, g ? g->failures : 0, kMostFailures);
        }
    }
}

// What the game made of each group's own roster: its members, their persons, the living; the
// first line, each new person, and the kinds whose members got no person (banned).
void Watch(const float jinAt[3], uint64_t now) {
    g_groups.ForEach([&](Group& g) {
        if (g.rosterGone || !spawnsys::IsRoster(g.roster)) return;
        const uintptr_t list = Get<uintptr_t>(g.roster + horde::kMembers, 0);
        const int32_t n = Get<int32_t>(g.roster + horde::kMemberCount, 0);
        int members = 0, persons = 0, alive = 0;
        uint32_t proven = 0, waiting = 0;
        char names[160] = "";
        size_t at = 0;
        float firstAt[3] = {};
        bool firstKnown = false;
        int oni = 0, called = 0, refused = 0;
        for (int i = 0; list && i < n && i < kMostMembersRead; ++i) {
            const uintptr_t member = Get<uintptr_t>(list + static_cast<uintptr_t>(i) * 8, 0);
            if (!member) continue;
            // The Oni rules: every living fighter of it (the game's and the mod's) is called.
            const uintptr_t person = Get<uintptr_t>(member + horde::kMemberPerson, 0);
            if (!g.genuine && person && IsPerson(person) && Alive(person)) {
                const int32_t archetype = Get<int32_t>(person + horde::kArchetype, -1);
                if (spawnsys::OniArchetype(archetype)) {
                    ++oni;
                    oniabilities::Offer(person, archetype, now);
                } else if (legends::CallOni(person)) {
                    ++called;
                } else {
                    ++refused;
                }
            }
            if (spawnsys::IsOurs(member)) continue;
            const uint64_t kind = Get<uint64_t>(member + horde::kMemberKind, 0);
            int which = -1;
            for (int k = 0; k < g_now.kindCount; ++k) {
                if (g_now.kinds[k] == kind) which = k;
            }
            ++members;
            const uintptr_t who = Get<uintptr_t>(member + horde::kMemberPerson, 0);
            if (!who || !IsPerson(who)) {
                if (which >= 0) waiting |= 1u << which;
                continue;
            }
            ++persons;
            if (which >= 0) proven |= 1u << which;
            if (Alive(who)) {
                ++alive;
                if (!firstKnown) firstKnown = Read(who + horde::kPlace, firstAt, sizeof(firstAt));
            }
            const int w = std::snprintf(names + at, sizeof(names) - at, "%s%s", at ? ", " : "",
                                        animal::Name(Get<int32_t>(who + horde::kArchetype, -1)));
            if (w > 0 && static_cast<size_t>(w) < sizeof(names) - at) at += static_cast<size_t>(w);
        }
        g.alive = alive;
        g.proven |= proven;
        if (!g.genuine) {
            g_called += static_cast<uint64_t>(called);
            g_callsRefused += static_cast<uint64_t>(refused);
            if (refused && !g_saidCallsOff) {
                g_saidCallsOff = true;
                Log("%s: group %u: %d fighter(s) could not be given the Oni rules (%s): they fight as "
                    "the game's Mongols",
                    kName, g.id, refused,
                    legends::CallsTaken() ? "64 calls wait already"
                                          : "legends_enemies.txt is off, or its swap is not ready");
            }
            if (oni > g.oniMost) {
                g.oniMost = oni;
                Log("%s: group %u: %d of its fighter(s) now Oni (the Oni rules): %s", kName, g.id, oni,
                    names);
            }
            g.oni = oni;
        }
        // Once its living fighters are all Oni: how many wear a mask, where, and whether in view.
        if (!g.genuine && !g.transformedSaid && oni > 0 && called == 0 && refused == 0) {
            g.transformedSaid = true;
            int masked = 0, living = 0, seen = 0;
            float nearest = -1.0f;
            for (int i = 0; list && i < n && i < kMostMembersRead; ++i) {
                const uintptr_t member = Get<uintptr_t>(list + static_cast<uintptr_t>(i) * 8, 0);
                const uintptr_t who = member ? Get<uintptr_t>(member + horde::kMemberPerson, 0) : 0;
                if (!who || !IsPerson(who) || !Alive(who)) continue;
                ++living;
                masked += onimasks::Wearing(who) ? 1 : 0;
                float p[3] = {};
                if (Read(who + horde::kPlace, p, sizeof(p)) && PlaceOk(p)) {
                    seen += Seen(p) ? 1 : 0;
                    const float d = FlatM(p, jinAt);
                    if (nearest < 0.0f || d < nearest) nearest = d;
                }
            }
            Log("%s: group %u transformed %.1f s after its claim: %d Oni, masks on %d of %d%s, the nearest %.0f m "
                "from Jin, %d in view%s",
                kName, g.id, static_cast<double>(now - g.startMs) / 1000.0, oni, masked, living,
                g_now.masks ? "" : " (`masks 0`)", static_cast<double>(nearest), seen,
                g_viewKnown ? "" : " (the view not known)");
        }
        if (!g.announced && (members > 0 || now - g.startMs >= 2000)) {
            g.announced = true;
            Log("%s: group %u: own roster %p (%s): %d member(s) made by the game, "
                "%d person(s) so far (%s; %s)",
                kName, g.id, reinterpret_cast<void*>(g.roster),
                g.genuine ? ("kinds " + KindsText(g)).c_str() : "the Oni rules", members, persons,
                g.evidence == 's'   ? "started in a systemic spawn"
                : g.evidence == 'i' ? "of a recent systemic spawn"
                : g.evidence == 'a' ? "adopted standing (adopt)"
                                    : "adopted by a caller",
                g.distM >= 0.0f ? "" : "its place not known");
        }
        if (persons > g.persons) {
            g_persons += static_cast<uint64_t>(persons - g.persons);
            if (!g.fillFromMs) g.fillFromMs = now;
            Log("%s: group %u: own roster %p (%s), %d person(s) made by the game of %d "
                "member(s): %s; %s %.0f m from Jin",
                kName, g.id, reinterpret_cast<void*>(g.roster),
                g.genuine ? ("kinds " + KindsText(g)).c_str() : "the Oni rules", persons,
                members, names, firstKnown ? "the first living" : "none living, the spawn",
                firstKnown ? FlatM(firstAt, jinAt) : (g.distM >= 0.0f ? g.distM : -1.0f));
        }
        g.persons = persons > g.persons ? persons : g.persons;
        g.members = members;
        if (g.persons == 0 && PlaceOk(g.at)) {
            const float d = FlatM(g.at, jinAt);
            if (g.nearestM < 0.0f || d < g.nearestM) g.nearestM = d;
        }
        // The Oni rules: members but no person yet after kPersonWaitMs: what the first member holds
        // where its person should be (0, or the RVA of what is there), once a group (why no Oni
        // came of the far systemic rosters, every run of 2026-12-14).
        if (!g.genuine && !g.noPersonSaid && members > 0 && persons == 0 && now - g.startMs >= kPersonWaitMs) {
            g.noPersonSaid = true;
            uintptr_t first = 0;
            for (int i = 0; list && i < n && i < kMostMembersRead && !first; ++i) {
                const uintptr_t member = Get<uintptr_t>(list + static_cast<uintptr_t>(i) * 8, 0);
                if (member && !spawnsys::IsOurs(member)) first = member;
            }
            const uintptr_t held = first ? Get<uintptr_t>(first + horde::kMemberPerson, 0) : 0;
            const uintptr_t vt = held ? Get<uintptr_t>(held, 0) : 0;
            const uintptr_t base = Base();
            Log("%s: group %u: own roster %p: %d member(s), no person after %.0f s (the first member %p holds "
                "%p, vtable %s+0x%llX); %.0f m from Jin at its start: the game makes its people later, or "
                "never (it ends after %.0f s with none)",
                kName, g.id, reinterpret_cast<void*>(g.roster), members,
                static_cast<double>(kPersonWaitMs) / 1000.0, reinterpret_cast<void*>(first),
                reinterpret_cast<void*>(held), vt > base ? "" : "abs ",
                static_cast<unsigned long long>(vt > base ? vt - base : vt), static_cast<double>(g.distM),
                static_cast<double>(kNoneGiveUpMs) / 1000.0);
        }
        // Members of a kind with no person by now: that kind is not used again (the game could not
        // make it here: its character not loaded, or its assets not streamed).
        if (!g.bannedSaid && waiting && now - g.startMs >= kPersonWaitMs) {
            g.bannedSaid = true;
            const uint32_t ban = waiting & ~proven;
            g_banned |= ban;
            char kinds[160] = "";
            size_t k = 0;
            for (int i = 0; i < g_now.kindCount; ++i) {
                if (!(waiting & (1u << i))) continue;
                char hex[24];
                const int w = std::snprintf(kinds + k, sizeof(kinds) - k, "%s%s", k ? ", " : "",
                                            KindText(g_now.kinds[i], hex, sizeof(hex)));
                if (w > 0 && static_cast<size_t>(w) < sizeof(kinds) - k) k += static_cast<size_t>(w);
            }
            Log("%s: group %u: own roster %p: members of %s still have no person after %.0f s%s",
                kName, g.id, reinterpret_cast<void*>(g.roster), kinds,
                static_cast<double>(kPersonWaitMs) / 1000.0,
                ban ? ": those kinds are not used again this run" : " (others of the kind have one)");
        }
    });
}

// Groups whose roster went, or whose Oni are all down, end.
void EndGroups(uint64_t now) {
    g_groups.ForEach([&](Group& g) {
        const bool live = !g.rosterGone && spawnsys::IsRoster(g.roster);
        const int ours = spawnsys::Count(spawnsys::ByGroup(spawnsys::Caller::Oni, g.id));
        if (!Ended(g, live, ours, now)) return;
        Log("%s: group %u ended (%s): own roster %p, %d person(s) of the game's, the mod added %d "
            "of %d (%d appeared, %d down, %d never appeared); %.0f s",
            kName, g.id,
            !live ? "its roster ended" : (g.persons <= 0 ? "the game made no person in it" : "its Oni are all down"),
            reinterpret_cast<void*>(g.roster), g.persons, g.made, g.wanted, g.appeared, g.died,
            g.failures, static_cast<double>(now - g.startMs) / 1000.0);
        if (live && g.persons <= 0) {
            Log("%s: group %u: no person: %d member(s); the samurai was %.0f m from its spawn place at its "
                "start and came no nearer than %.0f m (a pools' roster makes its people only near the "
                "player?)",
                kName, g.id, g.members, static_cast<double>(g.distM), static_cast<double>(g.nearestM));
        }
        g_groups.End(g.id);
    });
}

// The members the mod adds to a group of fewer entries than `size`: copies of its own entries,
// of a kind the game already made a person of in it (the spawn system asks the person the same way).
void Fill(uint64_t now) {
    int batchLeft = kFillBatch;
    g_groups.ForEach([&](Group& g) {
        if (batchLeft <= 0 || !FillDue(g, now)) return;
        g.lastMakeMs = now;
        const uintptr_t data = Get<uintptr_t>(g.roster + horde::kRosterData, 0);
        const uintptr_t entries = Get<uintptr_t>(data + horde::kEntries, 0);
        const int32_t entryCount = entries ? Get<int32_t>(data + horde::kEntryCount, 0) : 0;
        int k = g.wanted - g.made;
        if (k > batchLeft) k = batchLeft;
        for (int j = 0; j < k; ++j) {
            int index = -1;
            if (!g.genuine) {
                // The Oni rules: a copy of its own entries in turn (the roster's own kinds, as the
                // bigger groups make them); the person becomes Oni as the game's do.
                const int count = entryCount < kMostEntries ? entryCount : kMostEntries;
                if (count > 0) index = g.nextKind % count;
            }
            for (int t = 0; g.genuine && t < g.entries && index < 0; ++t) {
                const int i = (g.nextKind + t) % g.entries;
                const int which = g.kindOf[i];
                if (which >= 0 && (g.proven & (1u << which))) index = i;
            }
            if (index < 0 || !entries) {
                g.stopped = true;
                Log("%s: group %u: no kind of it has a person of the game's to copy: the mod adds "
                    "none (%d added)", kName, g.id, g.made);
                return;
            }
            g.nextKind = index + 1;
            spawnsys::Request r;
            r.caller = spawnsys::Caller::Oni;
            r.faction = spawnsys::Faction::Oni;
            r.roster = g.roster;
            r.entry = entries + static_cast<uintptr_t>(index) * horde::kEntryStride;
            r.kind = g.genuine ? g_now.kinds[g.kindOf[index]] : 0;
            r.group = g.id;
            const char* why = "";
            spawnsys::Refusal no = spawnsys::Refusal::None;
            const uintptr_t member = spawnsys::Spawn(r, &why, &no);
            const uint64_t shown = r.kind ? r.kind : Get<uint64_t>(r.entry, 0);
            char hex[24];
            if (member) {
                ++g.made;
                ++g_made;
                --batchLeft;
                Log("%s: group %u: the mod added %s (%d of %d)", kName, g.id,
                    KindText(shown, hex, sizeof(hex)), g.made, g.wanted);
                continue;
            }
            if (spawnsys::Limit(no)) return;  // a wait: the next look tries again
            ++g.failures;
            Log("%s: group %u: %s not added: %s (%d of %d)", kName, g.id,
                KindText(shown, hex, sizeof(hex)), why, g.failures, kMostFailures);
            return;
        }
    });
}

// What the rosters' kinds spawn (for the plain-Mongol test and each entry's Oni counterpart), and
// which Oni kinds may be used now.
void LearnAndPick(uint64_t now) {
    if (now - g_lastBook >= kBookMs) {
        g_lastBook = now;
        static enemies::RosterKind kinds[kMostBookRead];  // not on the game thread's stack
        const int n = enemies::RosterKinds(kinds, kMostBookRead);
        for (int i = 0; i < n; ++i) g_book.Learn(kinds[i].kind, kinds[i].archetype);
    }
    uint32_t usable = 0;
    for (int i = 0; i < g_now.kindCount; ++i) {
        const int32_t learned = g_book.Archetype(g_now.kinds[i]);
        g_kindArchetype[i] = learned >= 0 ? learned : DefaultOniArchetype(g_now.kinds[i]);
        bool may = false, loaded = false;
        if (g_banned & (1u << i)) continue;
        if (!spawnsys::MaySpawn(g_now.kinds[i], &may) || !may) continue;
        if (!spawnsys::KindLoaded(g_now.kinds[i], &loaded) || !loaded) continue;
        usable |= 1u << i;
    }
    g_usable = usable;
}

// A standing roster's fighters (the game's and the mod's): members, the living, the living with
// no Oni counterpart, and the nearest living's place.
struct Standing {
    int members = 0;
    int living = 0;
    int notPlain = 0;
    int noMask = 0;      // living fighters whose model carries no Oni mask (or is not readable)
    bool inView = false; // any living fighter in the head's view (or the view not known)
    float at[3] = {};
    bool atKnown = false;
};

Standing ReadStanding(uintptr_t roster, const float jinAt[3]) {
    Standing st;
    const uintptr_t list = Get<uintptr_t>(roster + horde::kMembers, 0);
    const int32_t n = Get<int32_t>(roster + horde::kMemberCount, 0);
    float best = 1.0e30f;
    for (int i = 0; list && i < n && i < kMostMembersRead; ++i) {
        const uintptr_t member = Get<uintptr_t>(list + static_cast<uintptr_t>(i) * 8, 0);
        if (!member) continue;
        ++st.members;
        const uintptr_t who = Get<uintptr_t>(member + horde::kMemberPerson, 0);
        if (!who || !IsPerson(who) || !Alive(who)) continue;
        ++st.living;
        const int32_t a = Get<int32_t>(who + horde::kArchetype, -1);
        if (legends::TargetFor(a) < 0 && !spawnsys::OniArchetype(a)) ++st.notPlain;
        const int carries = onimasks::Carries(who);
        if (carries != 1) ++st.noMask;
        // What the kind's model carries, for the systemic starts (not an Oni archetype: a swapped
        // bandit's is an Oni's on a bandit's model).
        if (carries >= 0 && !spawnsys::OniArchetype(a)) g_maskBook.Learn(a, carries == 1);
        float at[3] = {};
        const bool placed = Read(who + horde::kPlace, at, sizeof(at)) && PlaceOk(at);
        if (placed && !st.inView) st.inView = Seen(at);
        if (jinAt && placed) {
            const float d = FlatM(at, jinAt);
            if (d < best) {
                best = d;
                std::memcpy(st.at, at, sizeof(st.at));
                st.atKnown = true;
            }
        }
    }
    return st;
}

// Claims a standing roster as an Oni group (the Oni rules). Under spawnsys::Lock(). `evidence`
// 'a' (`adopt`, one of the `groups`) or 'f' (a caller's: not counted). Its id, or 0 and `why`.
uint32_t Adopt(uintptr_t roster, int size, char evidence, const char* who, const char** why) {
    const char* unused = nullptr;
    const char** reason = why ? why : &unused;
    *reason = "";
    if (!g_hooksReady.load(std::memory_order_relaxed) || !spawnsys::Ready()) {
        *reason = "the Oni groups are not ready (see the start of the log)";
        return 0;
    }
    if (!roster || !spawnsys::IsRoster(roster)) {
        *reason = "not a roster";
        return 0;
    }
    if (Group* g = g_groups.Of(roster)) return g->id;
    if (!legends::CallsTaken()) {
        *reason = "the Oni rules are not taken (legends_enemies.txt off, or its swap not ready)";
        return 0;
    }
    const uint64_t now = GetTickCount64();
    const Standing st = ReadStanding(roster, g_jinKnown ? g_jinAt : nullptr);
    if (st.living <= 0) {
        *reason = "no living fighter in it";
        return 0;
    }
    if (st.notPlain > 0) {
        *reason = "a fighter in it with no Oni counterpart (a villager, an animal, an elite)";
        return 0;
    }
    const uintptr_t data = Get<uintptr_t>(roster + horde::kRosterData, 0);
    const int32_t entries = Get<uintptr_t>(data + horde::kEntries, 0) ? Get<int32_t>(data + horde::kEntryCount, 0) : 0;
    const bool callers = evidence != 'a';
    Group* g = g_groups.Start(roster, entries < kMostEntries ? entries : kMostEntries, size, now, callers);
    if (!g) {
        *reason = "no free group slot";
        return 0;
    }
    ++g_adopted;
    g->evidence = evidence;
    g->genuine = false;
    g->wanted = Wanted(size, st.members);
    if (st.atKnown) std::memcpy(g->at, st.at, sizeof(g->at));
    g->distM = st.atKnown && g_jinKnown ? FlatM(st.at, g_jinAt) : -1.0f;
    g_converted[g_nextConverted] = roster;
    g_nextConverted = (g_nextConverted + 1) % kMostConverted;
    Log("%s: group %u adopted (%s): roster %p, %d member(s), %d fighter(s) living, the nearest at "
        "(%.0f, %.0f) m, %.0f m from Jin, %s; models carrying an Oni mask %d of %d; each gets the Oni "
        "rules, and the mod adds %d up to %d",
        kName, g->id, who ? who : "?", reinterpret_cast<void*>(roster), st.members, st.living,
        static_cast<double>(st.at[0] / 100.0f), static_cast<double>(st.at[1] / 100.0f),
        static_cast<double>(g->distM),
        !g_viewKnown ? "the view not known" : (st.inView ? "IN VIEW" : "out of view"), st.living - st.noMask,
        st.living, g->wanted, size);
    return g->id;
}

// `adopt <m>` (and `test`): while a group is due, the nearest standing hostile roster within m of
// Jin whose change is not seen and whose fighters' models carry a mask (PickAdopt, OniGroups.h).
void AdoptNear(const float jinAt[3], uint64_t now) {
    static enemies::HostileRoster cands[16];  // not on the game thread's stack (under the lock)
    static AdoptCand judged[16];
    const int n = enemies::HostileRostersNear(jinAt, g_now.adoptM * 100.0f, cands, 16);
    for (int i = 0; i < n; ++i) {
        AdoptCand& c = judged[i];
        c = AdoptCand{};
        c.ours = g_groups.Of(cands[i].roster) != nullptr;
        if (c.ours) continue;
        const Standing st = ReadStanding(cands[i].roster, jinAt);
        c.living = st.living;
        c.notPlain = st.notPlain;
        c.noMask = st.noMask;
        c.distM = st.atKnown ? FlatM(st.at, jinAt) : cands[i].cm / 100.0f;
        c.viewKnown = g_viewKnown;
        c.inView = st.inView;
    }
    int counts[static_cast<int>(AdoptWhy::Count)] = {};
    const int best = PickAdopt(judged, n, g_now.adoptM, g_now.masks, counts);
    if (best < 0) {
        // One line per 10 s at most: why nothing was adopted (the test's first question).
        static uint64_t lastNone = 0;
        if (now - lastNone >= kWhyLineMs) {
            lastNone = now;
            Log("%s: %s: no standing hostile roster to adopt within %.0f m: %d seen, %d an Oni group's "
                "already, %d with a fighter of no Oni counterpart, %d with a fighter whose model carries no "
                "Oni mask (bandits, ronin), %d with no living fighter, %d nearer than %.0f m, %d in view nearer "
                "than %.0f m (the change would be seen)",
                kName, g_now.test ? "test" : "adopt", static_cast<double>(g_now.adoptM), n,
                counts[static_cast<int>(AdoptWhy::Ours)], counts[static_cast<int>(AdoptWhy::NotPlain)],
                counts[static_cast<int>(AdoptWhy::NoMask)], counts[static_cast<int>(AdoptWhy::NoneLiving)],
                counts[static_cast<int>(AdoptWhy::TooNear)], static_cast<double>(kAdoptNearestM),
                counts[static_cast<int>(AdoptWhy::InView)], static_cast<double>(kUnseenM));
        }
        return;
    }
    if (counts[static_cast<int>(AdoptWhy::NoMask)] > 0) {
        static uint64_t lastSkip = 0;
        if (now - lastSkip >= kWhyLineMs) {
            lastSkip = now;
            Log("%s: %s: %d standing roster(s) skipped: a fighter's model carries no Oni mask (bandits, ronin)",
                kName, g_now.test ? "test" : "adopt", counts[static_cast<int>(AdoptWhy::NoMask)]);
        }
    }
    const char* why = "";
    if (!Adopt(cands[best].roster, g_now.size, 'a', g_now.test ? "test, oni.txt" : "adopt, oni.txt", &why) &&
        now - g_lastWhyLine >= kWhyLineMs) {
        g_lastWhyLine = now;
        Log("%s: adopt: roster %p %.0f m from Jin not adopted: %s", kName,
            reinterpret_cast<void*>(cands[best].roster), static_cast<double>(judged[best].distM), why);
    }
}

void Summary(uint64_t now) {
    int filling = 0;
    g_groups.ForEach([&](Group& g) { filling += Filling(g, now) ? 1 : 0; });
    const spawnsys::Filter oni = spawnsys::ByCaller(spawnsys::Caller::Oni);
    const uint64_t last = g_groups.lastStartMs();
    const double next = last && now - last < g_now.everyMs
                            ? static_cast<double>(g_now.everyMs - (now - last)) / 1000.0
                            : 0.0;
    char kinds[200] = "";
    size_t at = 0;
    for (int i = 0; i < g_now.kindCount; ++i) {
        char hex[24];
        const char* state = (g_banned & (1u << i)) ? "banned" : ((g_usable & (1u << i)) ? "ready" : "not loaded");
        const int w = std::snprintf(kinds + at, sizeof(kinds) - at, "%s%s %s", i ? ", " : "",
                                    KindText(g_now.kinds[i], hex, sizeof(hex)), state);
        if (w > 0 && static_cast<size_t>(w) < sizeof(kinds) - at) at += static_cast<size_t>(w);
    }
    Log("%s: %d group(s) live of %d (%d filling); %llu started, %llu person(s) of the game's; the "
        "mod added %llu (%d alive, %d waiting; %llu appeared, %llu down, %llu never appeared); kinds %s; "
        "systemic spawns seen %llu, rosters started in one %llu, of a recent one %llu; not made Oni: "
        "%llu not due, %llu not systemic, %llu unknown kinds, %llu not plain, %llu no kind, %llu "
        "near, %llu far, %llu no mask; %d kinds learned; the next may start in %.0f s",
        kName, g_groups.Live(), g_now.groups, filling, static_cast<unsigned long long>(g_started),
        static_cast<unsigned long long>(g_persons), static_cast<unsigned long long>(g_made),
        spawnsys::AliveCount(oni), spawnsys::Count(oni) - spawnsys::AliveCount(oni),
        static_cast<unsigned long long>(g_appeared), static_cast<unsigned long long>(g_died),
        static_cast<unsigned long long>(g_never), at ? kinds : "none",
        static_cast<unsigned long long>(g_spawnsSeen), static_cast<unsigned long long>(g_startsInSpawn),
        static_cast<unsigned long long>(g_startsOfInstance),
        static_cast<unsigned long long>(g_why[static_cast<int>(ClaimWhy::NotDue)]),
        static_cast<unsigned long long>(g_why[static_cast<int>(ClaimWhy::NotSystemic)]),
        static_cast<unsigned long long>(g_why[static_cast<int>(ClaimWhy::UnknownKind)]),
        static_cast<unsigned long long>(g_why[static_cast<int>(ClaimWhy::NotPlain)]),
        static_cast<unsigned long long>(g_why[static_cast<int>(ClaimWhy::NoKind)]),
        static_cast<unsigned long long>(g_why[static_cast<int>(ClaimWhy::Near)]),
        static_cast<unsigned long long>(g_why[static_cast<int>(ClaimWhy::Far)]),
        static_cast<unsigned long long>(g_why[static_cast<int>(ClaimWhy::NoMask)]), g_book.count(), next);
    int oniNow = 0, adoptedNow = 0;
    g_groups.ForEach([&](Group& g) {
        oniNow += g.oni;
        adoptedNow += g.adopted ? 1 : 0;
    });
    Log("%s: the Oni rules (%s): %d Oni alive in the groups now; %llu fighter(s) called, %llu given their "
        "Oni archetype by the swap, %llu refused (legends_enemies.txt off?); %llu adopted standing (%d a "
        "caller's now)",
        kName, g_now.genuine ? "genuine: the Legends kinds instead" : "on", oniNow,
        static_cast<unsigned long long>(g_called), static_cast<unsigned long long>(legends::CalledSwaps()),
        static_cast<unsigned long long>(g_callsRefused), static_cast<unsigned long long>(g_adopted),
        adoptedNow);
}

}  // namespace

void Install(bool rosterHooksReady) {
    const uintptr_t base = Base();
    legendsbridge::Install(base);  // find-only (oni.txt `bridge_probe` turns its log on)
    bool ok = rosterHooksReady && Matches(kSpawnCodeAt, kSpawnCode, sizeof(kSpawnCode));
    if (ok) {
        g_spawnBefore = safetyhook::create_mid(reinterpret_cast<void*>(base + kSpawnBeforeAt), TSV_PERF_MID(OnSpawnBefore, "OniGroupsGame: OnSpawnBefore"));
        g_spawnAfter = safetyhook::create_mid(reinterpret_cast<void*>(base + kSpawnAfterAt), TSV_PERF_MID(OnSpawnAfter, "OniGroupsGame: OnSpawnAfter"));
        ok = g_spawnBefore && g_spawnAfter;
        if (!ok) {
            g_spawnBefore = {};
            g_spawnAfter = {};
        }
    }
    g_hooksReady.store(ok);
    Log("%s: own rosters %s", kName,
        ok ? "ready (the pools' spawn hooks and the roster start's)"
           : (rosterHooksReady ? "NOT ready (the pools' spawn code differs, or its hooks failed): no Oni groups"
                               : "NOT ready (the roster start's hooks are not): no Oni groups"));
}

void Remove() {
    legendsbridge::Remove();
    g_hooksReady.store(false);
    g_spawnBefore = {};
    g_spawnAfter = {};
}

// zones.txt's oni zones (SpawnZonesGame.cpp): a systemic group spawned at a zone's place; the
// first roster of it that starts within kZoneWantM of that place, before the want runs out, is
// made an Oni group (adopted: not counted in oni.txt's `groups`). Under spawnsys::Lock().
constexpr int kMostZoneWants = 8;
constexpr float kZoneWantM = 40.0f;
struct ZoneWant {
    float at[3] = {};
    uint64_t untilMs = 0;
};
ZoneWant g_zoneWants[kMostZoneWants];

bool TakeZoneWant(const float at[3], uint64_t now) {
    for (ZoneWant& w : g_zoneWants) {
        if (!w.untilMs || now > w.untilMs) continue;
        if (FlatM(w.at, at) > kZoneWantM) continue;
        w.untilMs = 0;
        return true;
    }
    return false;
}

void AtRosterStart(uintptr_t roster) {
    if (!g_hooksReady.load(std::memory_order_relaxed) || !roster) return;
    if (legendsbridge::Watching()) {  // bridge_load: does a loaded package start rosters by itself?
        const uintptr_t data = Get<uintptr_t>(roster + horde::kRosterData, 0);
        const uintptr_t entries = Get<uintptr_t>(data + horde::kEntries, 0);
        legendsbridge::NoteRosterStart(entries ? Get<uint64_t>(entries, 0) : 0,
                                       entries ? Get<int32_t>(data + horde::kEntryCount, 0) : 0);
    }
    const bool inSpawn = t_inSpawn;
    float spawnAt[3] = {};
    if (inSpawn) std::memcpy(spawnAt, t_spawnAt, sizeof(spawnAt));
    std::lock_guard lock(spawnsys::Lock());
    if (!g_now.on || g_groups.Of(roster)) return;
    const uint64_t now = GetTickCount64();
    const uintptr_t instance = Get<uintptr_t>(roster + kObjectInstance, 0);
    const bool ofInstance = !inSpawn && g_spawns.Find(instance, now, spawnAt);
    g_startsInSpawn += inSpawn ? 1 : 0;
    g_startsOfInstance += ofInstance ? 1 : 0;
    // An oni zone's group: due whatever oni.txt's timer and `groups` say, at any distance.
    const bool zone = (inSpawn || ofInstance) && PlaceOk(spawnAt) && TakeZoneWant(spawnAt, now);
    ClaimInput c;
    c.on = g_now.on;
    c.due = ClaimDue(g_now, zone, g_groups.StartDue(g_now, now));
    c.systemic = inSpawn || ofInstance;
    c.placeKnown = g_jinKnown && PlaceOk(spawnAt);
    c.distM = c.placeKnown ? FlatM(spawnAt, g_jinAt) : -1.0f;
    c.nearM = zone ? 0.0f : g_now.nearM;
    c.farM = zone ? 1e9f : g_now.farM;
    const uintptr_t data = Get<uintptr_t>(roster + horde::kRosterData, 0);
    const uintptr_t entries = Get<uintptr_t>(data + horde::kEntries, 0);
    c.entries = entries ? Get<int32_t>(data + horde::kEntryCount, 0) : 0;
    int32_t archetype[kMostEntries] = {};
    for (int i = 0; i < c.entries && i < kMostEntries; ++i) {
        const uint64_t kind = Get<uint64_t>(entries + static_cast<uintptr_t>(i) * horde::kEntryStride, 0);
        archetype[i] = g_book.Archetype(kind);
        if (archetype[i] < 0) {
            ++c.unknown;
        } else if (legends::TargetFor(archetype[i]) < 0) {
            ++c.notPlain;
        } else if (!g_maskBook.Likely(archetype[i])) {
            ++c.noMask;
        }
    }
    c.masks = g_now.masks;
    c.usable = g_usable;
    c.genuine = g_now.genuine;
    const ClaimWhy why = Judge(c);
    ++g_why[static_cast<int>(why)];
    if (why != ClaimWhy::Claimed) {
        // Only the systemic ones while a group is due are worth a line (the rest: the summary).
        if (c.due && c.systemic && now - g_lastWhyLine >= kWhyLineMs) {
            g_lastWhyLine = now;
            Log("%s: a systemic roster %p started (%d entries, %.0f m from Jin), not made an Oni "
                "group: %s",
                kName, reinterpret_cast<void*>(roster), c.entries, static_cast<double>(c.distM),
                ClaimWhyName(why));
        }
        return;
    }
    Group* g = g_groups.Start(roster, c.entries, g_now.size, now, zone);
    if (!g) return;
    ++g_started;
    if (zone) {
        Log("%s: group %u is an oni zone's (zones.txt): adopted, not counted in oni.txt's groups", kName, g->id);
    }
    g_converted[g_nextConverted] = roster;
    g_nextConverted = (g_nextConverted + 1) % kMostConverted;
    g->evidence = inSpawn ? 's' : 'i';
    std::memcpy(g->at, spawnAt, sizeof(g->at));
    g->distM = c.distM;
    g->genuine = g_now.genuine;
    if (!g->genuine) {
        Log("%s: group %u starts: systemic roster %p (%s, instance %p), %d entries; the game makes its "
            "fighters and each gets the Oni rules (its Oni archetype), up to %d with the mod's; %.0f m "
            "from Jin; %d group(s) live of %d",
            kName, g->id, reinterpret_cast<void*>(roster),
            inSpawn ? "started in a systemic spawn" : "of a recent systemic spawn",
            reinterpret_cast<void*>(instance), c.entries, g_now.size, static_cast<double>(c.distM),
            g_groups.Roaming(), g_now.groups);
        return;
    }
    for (int i = 0; i < c.entries && i < kMostEntries; ++i) {
        const int k = PlanKind(archetype[i], g_kindArchetype, g_now.kindCount, g_usable, &g_nextPlan);
        g->kindOf[i] = static_cast<int8_t>(k);
    }
    Log("%s: group %u starts (genuine): systemic roster %p (%s, instance %p), %d entries made Oni at its "
        "start (kinds %s), %.0f m from Jin; %d group(s) live of %d",
        kName, g->id, reinterpret_cast<void*>(roster),
        inSpawn ? "started in a systemic spawn" : "of a recent systemic spawn",
        reinterpret_cast<void*>(instance), c.entries, KindsText(*g).c_str(),
        static_cast<double>(c.distM), g_groups.Roaming(), g_now.groups);
}

void ZoneWants(const float at[3], uint64_t forMs) {
    if (!at) return;
    std::lock_guard lock(spawnsys::Lock());
    const uint64_t now = GetTickCount64();
    ZoneWant* slot = &g_zoneWants[0];
    for (ZoneWant& w : g_zoneWants) {
        if (!w.untilMs || now > w.untilMs) {
            slot = &w;
            break;
        }
        if (w.untilMs < slot->untilMs) slot = &w;
    }
    std::memcpy(slot->at, at, sizeof(slot->at));
    slot->untilMs = now + forMs;
}

bool EntryAtStart(uintptr_t roster, int index, uintptr_t entry, uintptr_t* out, bool* may) {
    if (!g_hooksReady.load(std::memory_order_relaxed) || !roster || !out || !may) return false;
    std::lock_guard lock(spawnsys::Lock());
    Group* g = g_groups.Of(roster);
    if (!g || !g->genuine || g->rosterGone || index < 0 || index >= g->entries || index >= kMostEntries) {
        return false;  // not an Oni group's, or the Oni rules (the game's own entry and answer)
    }
    *out = 0;
    *may = false;
    const int k = g->kindOf[index];
    if (k < 0 || k >= g_now.kindCount || !Read(entry, t_entry, sizeof(t_entry))) {
        return true;  // no Oni kind for it: no member (the game's own path for a refused kind)
    }
    std::memcpy(t_entry, &g_now.kinds[k], sizeof(uint64_t));  // an entry's kind is its first 8 bytes
    bool yes = false;
    if (!spawnsys::MaySpawn(g_now.kinds[k], &yes) || !yes) return true;
    *out = reinterpret_cast<uintptr_t>(t_entry);
    *may = true;
    return true;
}

void AtRosterEnd(uintptr_t roster) {
    if (!roster) return;
    std::lock_guard lock(spawnsys::Lock());
    if (Group* g = g_groups.Of(roster)) g->rosterGone = true;
    for (uintptr_t& r : g_converted) {
        if (r == roster) r = 0;
    }
}

bool OwnsRoster(uintptr_t roster) {
    if (!roster) return false;
    std::lock_guard lock(spawnsys::Lock());
    for (uintptr_t r : g_converted) {
        if (r == roster) return true;
    }
    return false;
}

uint32_t AdoptRoster(uintptr_t roster, int size, const char* who, const char** why) {
    std::lock_guard lock(spawnsys::Lock());
    return Adopt(roster, size < 1 ? 1 : (size > kMostSize ? kMostSize : size), 'f', who, why);
}

bool MakeOni(uintptr_t person) {
    if (!person || !IsPerson(person)) return false;
    return legends::CallOni(person);
}

int OniAlive(uint32_t group) {
    std::lock_guard lock(spawnsys::Lock());
    Group* g = g_groups.Find(group);
    return g ? g->oni : -1;
}

void SetSettings(bool exists, const std::string& text) {
    int bad = 0;
    const Settings s = ParseFile(exists, text.c_str(), &bad);
    {
        std::lock_guard lock(g_settingsLock);
        if (g_known && Same(s, g_settings)) return;
        g_known = true;
        g_settings = s;
    }
    g_version.fetch_add(1, std::memory_order_release);
    legendsbridge::SetHubProbe(s.bridgeHub);  // `bridge_hub`: find-only, its own thread (also at the title)
    onimasks::SetOn(s.on && s.masks);  // `masks` (OniMasks.h): its own line
    oniabilities::SetOn(s.on && s.abilities);  // `abilities` (OniAbilities.h): its own line
    if (!s.on) {
        Log("%s: oni.txt %s: no Oni groups (those made stay with their rosters)", kName,
            exists ? "says off" : "not there");
        return;
    }
    legends::GuessName(0);  // the dictionary made here, on the control thread, not the game's
    char kinds[256] = "";
    size_t at = 0;
    for (int i = 0; i < s.kindCount; ++i) {
        char hex[24];
        const int w = std::snprintf(kinds + at, sizeof(kinds) - at, "%s%s", i ? ", " : "",
                                    KindText(s.kinds[i], hex, sizeof(hex)));
        if (w < 0 || static_cast<size_t>(w) >= sizeof(kinds) - at) break;
        at += static_cast<size_t>(w);
    }
    Log("%s: oni.txt there: ON, up to %d Oni group(s) at once, %d Oni each, one every %.0f s, "
        "each a roster of the systemic pools %s, %.0f to %.0f m from Jin%s%s%s; adopt %s%s%s",
        kName, s.groups, s.size, s.everyMs / 1000.0,
        s.genuine ? "made of the Legends kinds at its start (genuine)"
                  : "claimed at its start, its fighters given the Oni rules",
        static_cast<double>(s.nearM), static_cast<double>(s.farM), s.genuine ? "; kinds " : "",
        s.genuine ? (at ? kinds : "none") : "", "",
        s.adoptM > 0.0f ? (std::to_string(static_cast<int>(s.adoptM)) + " m (a standing hostile roster near Jin is claimed too)").c_str()
                        : "none",
        s.test ? "; TEST (development): only standing rosters near Jin are adopted (out of view or 100 m away, "
                 "never nearer than 30 m), no far systemic claims"
               : "",
        bad ? "; some words not understood (ignored)" : "");
}

void Tick(const float eye[3], float yaw, bool playing) {
    std::lock_guard lock(spawnsys::Lock());
    g_viewKnown = eye && std::isfinite(eye[0]) && std::isfinite(eye[1]) && std::isfinite(yaw) &&
                  !(eye[0] == 0.0f && eye[1] == 0.0f);
    if (g_viewKnown) {
        std::memcpy(g_eye, eye, sizeof(g_eye));
        g_yaw = yaw;
    }
    const uint32_t version = g_version.load(std::memory_order_acquire);
    if (version != g_seenVersion) {
        std::lock_guard settings(g_settingsLock);
        g_seenVersion = version;
        if (!g_settings.on && g_now.on) g_groups.ClearRoaming();
        g_now = g_settings;
        g_banned = 0;
    }
    {
        legendsbridge::Words words;  // oni.txt's development words (LegendsBridgeGame.h)
        words.probe = g_now.bridgeProbe;
        words.load = g_now.bridgeLoad;
        words.unload = g_now.bridgeUnload;
        words.oniMoves = g_now.oniMoves;
        legendsbridge::Tick(words, playing, GetTickCount64());
    }
    bool callers = false;  // a caller's groups (the fortress's) live on with oni.txt off
    g_groups.ForEach([&](Group& g) { callers = callers || g.adopted; });
    if ((!g_now.on && !callers) || !playing || !spawnsys::Ready() ||
        !g_hooksReady.load(std::memory_order_relaxed)) {
        return;
    }
    const uint64_t now = GetTickCount64();
    if (now - g_lastLook < kLookMs) return;
    g_lastLook = now;
    const uintptr_t base = Base();
    const uintptr_t jin = Get<uintptr_t>(base + horde::kLocalHero, 0);
    float jinAt[3] = {};
    const uintptr_t vt = Get<uintptr_t>(jin, 0);
    if (!jin || vt != base + animal::kHeroVtable || !Read(jin + horde::kPlace, jinAt, sizeof(jinAt)) ||
        !std::isfinite(jinAt[0])) {
        g_jinKnown = false;
        return;
    }
    if (jin != g_lastJin) {
        // A load: the groups' rosters and the pools' spawns are the old world's.
        if (g_lastJin && g_groups.Live()) {
            Log("%s: a load: %d group(s) forgotten", kName, g_groups.Live());
        }
        g_lastJin = jin;
        g_groups.Clear();
        g_spawns.Clear();
        g_maskBook.Clear();
        oniabilities::Clear();
        std::memset(g_converted, 0, sizeof(g_converted));
    }
    std::memcpy(g_jinAt, jinAt, sizeof(g_jinAt));
    g_jinKnown = true;
    LearnAndPick(now);
    TakeNotes(jinAt);
    if (g_now.on && !g_now.genuine && g_now.adoptM > 0.0f && g_groups.StartDue(g_now, now)) {
        AdoptNear(jinAt, now);
    }
    Watch(jinAt, now);
    oniabilities::Tick(jin, jinAt, now);
    EndGroups(now);
    // The mod adds none in the story's big battles (intro_horde.txt's): those are the horde's.
    if (!enemies::HordeBigBattle()) Fill(now);
    if (now - g_lastSummary >= kSummaryMs) {
        g_lastSummary = now;
        Summary(now);
    }
}

}  // namespace tsv::onigroups
