// Offline checks for the spawn system (src/game/SpawnSystem.h): the factions, the callers'
// policies, admission (the one cap, the frame-rate guard, the budget), the registry's steps
// (appeared, died, never appeared, roster gone), the counts by caller, faction and group, the
// notes, the death feed and the watch.
//
//   build\bin\spawn_system_selftest.exe

#include <cstdint>
#include <cstdio>
#include <cstring>

#include "game/SpawnSystem.h"

using namespace tsv::spawnsys;

namespace {

int g_checks = 0;
int g_failures = 0;

void Check(const char* name, bool ok) {
    ++g_checks;
    if (!ok) {
        ++g_failures;
        std::printf("FAIL %s\n", name);
    }
}

Member Made(uintptr_t member, uintptr_t roster, Caller c, Faction f, uint64_t ms, uint32_t group = 0) {
    Member m;
    m.member = member;
    m.roster = roster;
    m.caller = c;
    m.faction = f;
    m.madeMs = ms;
    m.group = group;
    return m;
}

void TestFactions() {
    Check("faction: Brute is a Mongol", FactionOfArchetype(10) == Faction::Mongol);
    Check("faction: OniBrute is Oni", FactionOfArchetype(51) == Faction::Oni);
    Check("faction: OniShieldman is Oni", FactionOfArchetype(52) == Faction::Oni);
    Check("faction: OniArcher is Oni", FactionOfArchetype(63) == Faction::Oni);
    Check("faction: OniBerserker is Oni", FactionOfArchetype(64) == Faction::Oni);
    Check("faction: Skirmisher is a Mongol", FactionOfArchetype(0) == Faction::Mongol);
    Check("faction: unknown is a Mongol", FactionOfArchetype(-1) == Faction::Mongol &&
                                              FactionOfArchetype(500) == Faction::Mongol);
    Check("faction: names", std::strcmp(FactionName(Faction::Oni), "Oni") == 0 &&
                                std::strcmp(FactionName(Faction::Mongol), "Mongol") == 0);
    for (int c = 0; c < kCallers; ++c) {
        Check("caller: every caller named", std::strcmp(CallerName(static_cast<Caller>(c)), "?") != 0);
    }
}

void TestPolicy() {
    Check("policy: groups answer to all", PolicyOf(Caller::Groups).cap && PolicyOf(Caller::Groups).fps &&
                                              PolicyOf(Caller::Groups).budget);
    Check("policy: oni answers to all", PolicyOf(Caller::Oni).cap && PolicyOf(Caller::Oni).fps &&
                                            PolicyOf(Caller::Oni).budget);
    Check("policy: horde and legends answer to all",
          PolicyOf(Caller::Horde).cap && PolicyOf(Caller::Legends).budget);
    Check("policy: fortress is never refused", !PolicyOf(Caller::Fortress).cap &&
                                                   !PolicyOf(Caller::Fortress).fps &&
                                                   !PolicyOf(Caller::Fortress).budget);
    Check("policy: clones are never refused", !PolicyOf(Caller::Clones).cap &&
                                                  !PolicyOf(Caller::Clones).fps &&
                                                  !PolicyOf(Caller::Clones).budget);
}

void TestBudget() {
    Budget b;
    b.Refill(1000);
    int took = 0;
    while (b.Take()) ++took;
    Check("budget: a burst of 6", took == static_cast<int>(kBudgetBurst));
    Check("budget: empty after", !b.Has());
    b.Refill(1250);
    Check("budget: a quarter second gives one", b.Has() && b.Take() && !b.Has());
    b.Refill(1250 + 60000);
    Check("budget: never over the burst", b.tokens() <= kBudgetBurst + 1e-4f);
    Budget c;
    c.Refill(500);
    c.Refill(400);  // the clock went back: nothing
    Check("budget: a clock going back adds nothing", c.tokens() == kBudgetBurst);
}

void TestAdmit() {
    Budget full;
    Budget empty;
    while (empty.Take()) {
    }
    Check("admit: room", Admit(Caller::Groups, 10, 48, true, full, false) == Refusal::None);
    Check("admit: at the cap", Admit(Caller::Groups, 48, 48, true, full, false) == Refusal::Cap);
    Check("admit: oni at the cap", Admit(Caller::Oni, 60, 48, true, full, false) == Refusal::Cap);
    Check("admit: under the fps guard", Admit(Caller::Oni, 0, 48, false, full, false) == Refusal::Fps);
    Check("admit: no budget", Admit(Caller::Horde, 0, 48, true, empty, false) == Refusal::Budget);
    Check("admit: the registry full refuses everyone",
          Admit(Caller::Clones, 0, 48, true, full, true) == Refusal::Full);
    Check("admit: the fortress over the cap, under fps, no budget",
          Admit(Caller::Fortress, 100, 48, false, empty, false) == Refusal::None);
    Check("admit: clones over the cap", Admit(Caller::Clones, 100, 48, false, empty, false) == Refusal::None);
    Check("limit: the system's", Limit(Refusal::Cap) && Limit(Refusal::Fps) && Limit(Refusal::Budget) &&
                                     Limit(Refusal::Full));
    Check("limit: not the game's", !Limit(Refusal::MayNot) && !Limit(Refusal::MakeFailed) &&
                                       !Limit(Refusal::NoEntry) && !Limit(Refusal::None));
    for (int r = 0; r < static_cast<int>(Refusal::Count); ++r) {
        Check("refusal: every one named", std::strcmp(RefusalName(static_cast<Refusal>(r)), "?") != 0);
    }
}

void TestSteps() {
    Member m = Made(0x1000, 0x2000, Caller::Oni, Faction::Oni, 10000);
    Look l;
    Check("step: waiting, nothing yet", Step(m, l, 15000) == Event::None && m.life == Life::Waiting);
    l.person = 0x3000;
    l.alive = true;
    l.atKnown = true;
    l.at[0] = 100.0f;
    Check("step: appeared", Step(m, l, 16000) == Event::Appeared && m.life == Life::Alive &&
                                m.person == 0x3000 && m.appearedMs == 16000 && m.atKnown &&
                                m.at[0] == 100.0f);
    Check("step: alive, nothing", Step(m, l, 17000) == Event::None);
    l.alive = false;
    Check("step: died", Step(m, l, 18000) == Event::Died);
    // Never appeared: retired after kAppearMs.
    Member w = Made(0x1100, 0x2000, Caller::Groups, Faction::Mongol, 10000);
    Look none;
    Check("step: not yet retired", Step(w, none, 10000 + kAppearMs - 1) == Event::None);
    Check("step: never appeared", Step(w, none, 10000 + kAppearMs) == Event::NeverAppeared);
    // Its roster went.
    Member g = Made(0x1200, 0x2000, Caller::Horde, Faction::Mongol, 10000);
    Look gone;
    gone.rosterLive = false;
    Check("step: roster gone", Step(g, gone, 11000) == Event::RosterGone);
    // A person that appears already dead.
    Member d = Made(0x1300, 0x2000, Caller::Legends, Faction::Oni, 10000);
    Look dead;
    dead.person = 0x3300;
    Check("step: appeared dead is a death", Step(d, dead, 11000) == Event::Died);
    // Gone (no person) after appearing.
    Member a = Made(0x1400, 0x2000, Caller::Oni, Faction::Oni, 10000);
    Look up;
    up.person = 0x3400;
    up.alive = true;
    Step(a, up, 11000);
    Look away;
    Check("step: person gone is a death", Step(a, away, 12000) == Event::Died);
    // A free slot.
    Member free;
    Check("step: a free slot", Step(free, up, 12000) == Event::None);
    for (int e = 0; e < static_cast<int>(Event::Count); ++e) {
        Check("event: every one named", std::strcmp(EventName(static_cast<Event>(e)), "?") != 0);
    }
}

void TestRegistry() {
    static Registry r;  // large: not on the stack
    r.Clear();
    Check("registry: add", r.Add(Made(0x10, 0xA0, Caller::Groups, Faction::Mongol, 1)) != nullptr);
    Check("registry: no twice", r.Add(Made(0x10, 0xA0, Caller::Groups, Faction::Mongol, 1)) == nullptr);
    Check("registry: no member 0", r.Add(Made(0, 0xA0, Caller::Groups, Faction::Mongol, 1)) == nullptr);
    r.Add(Made(0x20, 0xA0, Caller::Oni, Faction::Oni, 1, 7));
    r.Add(Made(0x30, 0xB0, Caller::Oni, Faction::Oni, 1, 7));
    r.Add(Made(0x40, 0xB0, Caller::Oni, Faction::Oni, 1, 8));
    r.Add(Made(0x50, 0xC0, Caller::Clones, Faction::Mongol, 1));
    Check("registry: all", r.Count(Filter{}) == 5 && r.ForCap() == 5);
    Check("registry: by caller", r.Count(ByCaller(Caller::Oni)) == 3 &&
                                     r.Count(ByCaller(Caller::Groups)) == 1);
    Check("registry: by faction", r.Count(ByFaction(Faction::Oni)) == 3 &&
                                      r.Count(ByFaction(Faction::Mongol)) == 2);
    Check("registry: by group", r.Count(ByGroup(Caller::Oni, 7)) == 2 &&
                                    r.Count(ByGroup(Caller::Oni, 8)) == 1);
    Member* m = r.Find(0x20);
    Check("registry: find", m && m->faction == Faction::Oni && m->group == 7);
    Look l;
    l.person = 0x920;
    l.alive = true;
    Step(*m, l, 2);
    Check("registry: alive and waiting", r.Alive(ByFaction(Faction::Oni)) == 1 &&
                                             r.Waiting(ByFaction(Faction::Oni)) == 2);
    Check("registry: find the person", r.FindPerson(0x920) == m && !r.FindPerson(0x999) &&
                                           !r.FindPerson(0));
    Check("registry: forget a roster", r.ForgetRoster(0xB0) == 2 && r.Count(Filter{}) == 3);
    Check("registry: remove", r.Remove(0x50) && !r.Remove(0x50) && r.Count(Filter{}) == 2);
    r.Clear();
    for (int i = 0; i < Registry::kSize; ++i) {
        r.Add(Made(0x1000 + static_cast<uintptr_t>(i) * 16, 0xA0, Caller::Groups, Faction::Mongol, 1));
    }
    Check("registry: full", r.Full() &&
                                r.Add(Made(0x99999, 0xA0, Caller::Groups, Faction::Mongol, 1)) == nullptr);
    int seen = 0;
    r.ForEach([&](const Member&) { ++seen; });
    Check("registry: for each", seen == Registry::kSize);
    r.Clear();
    Check("registry: cleared", r.Count(Filter{}) == 0 && !r.Full());
}

void TestInbox() {
    static Inbox box;
    box.Clear();
    Note n;
    n.event = Event::Appeared;
    for (int i = 0; i < 3; ++i) {
        n.member = static_cast<uintptr_t>(i + 1);
        box.Push(n);
    }
    Note out[8];
    Check("inbox: three in order", box.Take(out, 8) == 3 && out[0].member == 1 && out[2].member == 3);
    Check("inbox: empty after", box.Take(out, 8) == 0);
    for (int i = 0; i < Inbox::kSize + 5; ++i) {
        n.member = static_cast<uintptr_t>(i + 1);
        box.Push(n);
    }
    Check("inbox: full keeps the newest", box.count() == Inbox::kSize && box.dropped() == 5);
    static Note all[Inbox::kSize];
    const int k = box.Take(all, Inbox::kSize);
    Check("inbox: the oldest went", k == Inbox::kSize && all[0].member == 6 &&
                                        all[k - 1].member == static_cast<uintptr_t>(Inbox::kSize + 5));
    box.Push(n);
    Check("inbox: take at most", box.Take(out, 0) == 0 && box.count() == 1);
}

void TestDeaths() {
    static Deaths d;
    d.Clear();
    uint64_t cursor = 0;
    Death out[8];
    Check("deaths: none yet", d.Since(&cursor, out, 8) == 0 && cursor == 0);
    Death x;
    x.person = 0x11;
    x.faction = Faction::Oni;
    d.Push(x);
    x.person = 0x22;
    x.faction = Faction::Mongol;
    d.Push(x);
    Check("deaths: two", d.Since(&cursor, out, 8) == 2 && out[0].person == 0x11 &&
                             out[0].faction == Faction::Oni && out[1].person == 0x22 && cursor == 2);
    Check("deaths: none new", d.Since(&cursor, out, 8) == 0 && cursor == 2);
    x.person = 0x33;
    d.Push(x);
    Check("deaths: one new", d.Since(&cursor, out, 8) == 1 && out[0].person == 0x33 && cursor == 3);
    // A reader that fell behind: the ring's oldest kept on.
    for (int i = 0; i < Deaths::kSize + 10; ++i) {
        x.person = 0x1000 + static_cast<uintptr_t>(i);
        d.Push(x);
    }
    uint64_t late = 3;
    static Death many[Deaths::kSize + 16];
    const int n = d.Since(&late, many, Deaths::kSize + 16);
    Check("deaths: behind, the kept ones", n == Deaths::kSize && many[0].seq == d.last() - Deaths::kSize + 1 &&
                                               many[n - 1].seq == d.last() && late == d.last());
    uint64_t partial = 0;
    Check("deaths: at most", d.Since(&partial, out, 2) == 2 && out[1].seq == out[0].seq + 1);
    Check("deaths: no cursor", d.Since(nullptr, out, 2) == 0);
}

void TestWatch() {
    static Watch w;
    w.Clear();
    const float at[3] = {1.0f, 2.0f, 3.0f};
    w.Seen(0xA, 10, at, 1000);
    w.Seen(0xB, 51, at, 1000);
    Watched miss[8];
    Check("watch: none missing in the scan that saw them", w.Missing(1000, miss, 8) == 0);
    w.Seen(0xA, 10, at, 1250);
    Check("watch: one missing", w.Missing(1250, miss, 8) == 1 && miss[0].person == 0xB &&
                                    miss[0].archetype == 51 && miss[0].at[1] == 2.0f);
    w.Drop(0xB);
    Check("watch: dropped", w.count() == 1);
    w.Seen(0xC, 0, at, 1250);
    Check("watch: forgotten after a while", w.Missing(1250 + Watch::kForgetMs + 1, miss, 8) == 0 &&
                                                w.count() == 0);
    for (int i = 0; i < Watch::kSize + 4; ++i) {
        w.Seen(0x100 + static_cast<uintptr_t>(i), 0, at, 2000 + static_cast<uint64_t>(i));
    }
    Check("watch: full, the oldest goes", w.count() == Watch::kSize);
}

}  // namespace

int main() {
    TestFactions();
    TestPolicy();
    TestBudget();
    TestAdmit();
    TestSteps();
    TestRegistry();
    TestInbox();
    TestDeaths();
    TestWatch();
    std::printf("spawn_system_selftest: %d checks, %d failed\n", g_checks, g_failures);
    return g_failures ? 1 : 0;
}
