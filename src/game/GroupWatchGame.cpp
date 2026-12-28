#include "game/GroupWatchGame.h"

#include <windows.h>

#include <atomic>
#include <cstring>
#include <mutex>

#include "common/Log.h"
#include "game/AnimalKind.h"
#include "game/GhostClones.h"
#include "game/IntroHorde.h"
#include "game/MoreEnemies.h"
#include "game/SpawnSystem.h"

namespace tsv::groupwatch {
namespace {

constexpr uintptr_t kInstance = 0x38;  // an object's instance record (OniGroupsGame.cpp kObjectInstance)
constexpr int kMostMembersRead = 64;
constexpr int kMostPeopleSaid = 8;

std::mutex g_mu;  // never held over a call into the game or another part
Watch g_watch;
std::atomic<bool> g_on{false};
thread_local bool t_inside = false;  // this thread is inside the watched group's spawn

template <typename T>
T Get(uintptr_t from, T fallback) {
    if (from < 0x10000) return fallback;
    __try {
        T v;
        std::memcpy(&v, reinterpret_cast<const void*>(from), sizeof(v));
        return v;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return fallback;
    }
}

}  // namespace

void Expect(int encounter, const float at[3]) {
    std::lock_guard lock(g_mu);
    g_watch.Expect(encounter, at, GetTickCount64());
    g_on.store(true, std::memory_order_release);
}

void SpawnBefore(const float at[3]) {
    if (!g_on.load(std::memory_order_acquire)) return;
    std::lock_guard lock(g_mu);
    t_inside = g_watch.Begins(at, GetTickCount64());
}

void SpawnAfter(uintptr_t root, uintptr_t instance) {
    if (!t_inside) return;
    t_inside = false;
    std::lock_guard lock(g_mu);
    g_watch.Over(root, instance);
}

void RosterStart(uintptr_t roster) {
    if (!g_on.load(std::memory_order_acquire)) return;
    const uintptr_t data = Get<uintptr_t>(roster + horde::kRosterData, 0);
    const int wanted = data ? Get<int32_t>(data + horde::kEntryCount, 0) : 0;
    const uintptr_t instance = Get<uintptr_t>(roster + kInstance, 0);
    std::lock_guard lock(g_mu);
    g_watch.Start(roster, instance, wanted, t_inside);
}

void RosterEnd(uintptr_t roster) {
    if (!g_on.load(std::memory_order_acquire)) return;
    std::lock_guard lock(g_mu);
    g_watch.Ended(roster);
}

void MayAnswer(uintptr_t roster, uint64_t kind, Said said) {
    if (!g_on.load(std::memory_order_acquire)) return;
    std::lock_guard lock(g_mu);
    g_watch.Answer(roster, kind, said);
}

void Say(const char* tag, uintptr_t jin, bool each) {
    if (!g_on.load(std::memory_order_acquire)) return;
    static Watch w;  // large: not on the game's stack (the game's thread only)
    {
        std::lock_guard lock(g_mu);
        w = g_watch;
    }
    uintptr_t people[kMostPeopleSaid] = {};
    int said = 0;
    for (int i = 0; i < w.count(); ++i) {
        Roster& r = w[i];
        if (r.ended || !spawnsys::IsRoster(r.roster)) {
            r.ended = true;
            continue;
        }
        r.tracked = enemies::TracksRoster(r.roster);
        const uintptr_t list = Get<uintptr_t>(r.roster + horde::kMembers, 0);
        r.members = Get<int32_t>(r.roster + horde::kMemberCount, 0);
        for (int k = 0; list && k < r.members && k < kMostMembersRead; ++k) {
            const uintptr_t member = Get<uintptr_t>(list + static_cast<uintptr_t>(k) * 8, 0);
            const uintptr_t who = member ? Get<uintptr_t>(member + horde::kMemberPerson, 0) : 0;
            if (!who) continue;
            ++r.persons;
            r.alive += Get<int32_t>(who + horde::kLife, -1) == 0 && Get<float>(who + horde::kHealth, 0.0f) > 0.0f;
            if (said < kMostPeopleSaid) people[said++] = who;
        }
    }
    const Sum s = w.Total();
    Log("%s: the group placed (encounter kind %d): %s%s", tag, w.encounter(), SumText(w.made(), s).c_str(),
        w.over() ? " (more rosters than are kept)" : "");
    if (!each) return;
    for (int i = 0; i < w.count(); ++i) {
        const Roster& r = w[i];
        bool loaded = false;
        const bool known = r.gameNo && spawnsys::KindLoaded(r.gameNo, &loaded);
        Log("%s:   roster %llX: wants %d: %d allowed, %d refused by the game (first kind %016llX, its character %s), %d by overrun, %d by "
            "the Oni rules; %s, %d member(s), %d with a person, %d alive",
            tag, static_cast<unsigned long long>(r.roster), r.wanted, r.yes, r.byGame, static_cast<unsigned long long>(r.gameNo),
            !r.gameNo ? "-" : !known ? "not known" : loaded ? "loaded" : "NOT LOADED", r.byOverrun, r.byOni,
            r.ended ? "ENDED" : r.tracked ? "in the mod's list" : "NOT in the mod's list", r.members, r.persons, r.alive);
    }
    for (int i = 0; i < said; ++i) {
        const ghostclones::SideRead a = ghostclones::ReadSide(people[i], jin);
        Log("%s:   person %llX of it: %s, archetype %d %s, health %.0f; team %d, faction %d, side %d; the game says %s to you", tag,
            static_cast<unsigned long long>(people[i]), a.person ? "a person" : "NOT a person (an animal or another thing)",
            Get<int32_t>(people[i] + horde::kArchetype, -1), animal::Name(Get<int32_t>(people[i] + horde::kArchetype, -1)),
            Get<float>(people[i] + horde::kHealth, -1.0f), a.team, a.faction, a.side,
            a.towards == 1 ? "ALLIED" : a.towards == 2 ? "HOSTILE" : a.towards == 0 ? "no relation" : "nothing");
    }
}

void Drop() {
    g_on.store(false, std::memory_order_release);
    std::lock_guard lock(g_mu);
    g_watch = Watch();
}

}  // namespace tsv::groupwatch
