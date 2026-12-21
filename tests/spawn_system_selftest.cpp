// Offline checks for the spawn system (src/game/SpawnSystem.h): the factions, the callers'
// policies, admission (the one cap, the frame-rate guard, the budget), the registry's steps
// (appeared, died, never appeared, roster gone), the counts by caller, faction and group, the
// notes, the death feed and the watch.
//
// The Oni groups (src/game/OniGroups.h): oni.txt's words, the host chosen, the cadence, the
// fill and the end; the shipped texts (legends_enemies.txt no longer swaps, its 2026-12-09 text
// read as today's; oni.txt on).
//
//   build\bin\spawn_system_selftest.exe

#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <string>

#include "core/ShippedDefaults.h"
#include "game/LegendsEnemies.h"
#include "game/OniGroups.h"
#include "game/SpawnSystem.h"

using namespace tsv::spawnsys;
namespace oni = tsv::onigroups;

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
    Check("policy: the spirit dog is never refused", !PolicyOf(Caller::Spirit).cap &&
                                                         !PolicyOf(Caller::Spirit).fps &&
                                                         !PolicyOf(Caller::Spirit).budget &&
                                                         std::strcmp(CallerName(Caller::Spirit), "spirit") == 0);
    // Relief skips the frame-rate guard like the fortress, but keeps the cap and the budget (2026-12-21).
    Check("policy: relief skips only the fps guard", PolicyOf(Caller::Relief).cap && !PolicyOf(Caller::Relief).fps &&
                                                         PolicyOf(Caller::Relief).budget);
}

void TestBudget() {
    Budget b;
    b.Refill(1000);
    int took = 0;
    while (b.Take()) ++took;
    Check("budget: a full burst", took == static_cast<int>(kBudgetBurst));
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
    Check("admit: relief under the fps guard", Admit(Caller::Relief, 0, 48, false, full, false) == Refusal::None);
    Check("admit: relief at the cap", Admit(Caller::Relief, 48, 48, false, full, false) == Refusal::Cap);
    Check("admit: relief with no budget", Admit(Caller::Relief, 0, 48, false, empty, false) == Refusal::Budget);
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
    Check("step: a person settles first (kSettleLooks)",
          Step(m, l, 15750) == Event::None && m.life == Life::Waiting && m.settled == 1 && !m.person);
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
    Step(a, up, 10750);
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
    Step(*m, l, 1);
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


void TestOniSettings() {
    int bad = -1;
    oni::Settings s = oni::Parse(false, "", &bad);
    Check("oni: no file is off", !s.on && bad == 0);
    s = oni::Parse(true, "", &bad);
    Check("oni: an empty file is on with the defaults", s.on && s.groups == 2 && s.size == 3 &&
                                                            s.everyMs == 45000 && s.nearM == 40.0f &&
                                                            s.farM == 150.0f && bad == 0);
    Check("oni: the default kinds", s.kindCount == 4 &&
                                        s.kinds[0] == tsv::legends::NameHash("brute_oni") &&
                                        s.kinds[1] == tsv::legends::NameHash("oni_berserker") &&
                                        s.kinds[2] == tsv::legends::NameHash("shieldman_oni") &&
                                        s.kinds[3] == tsv::legends::NameHash("oni_archer"));
    s = oni::Parse(true, "GROUPS 3 size 5\nevery 20 # a note\nnear 25 far 90\nkind oni_archer\nkind 0x1234\n", &bad);
    Check("oni: the words", s.on && s.groups == 3 && s.size == 5 && s.everyMs == 20000 &&
                                s.nearM == 25.0f && s.farM == 90.0f && bad == 0);
    Check("oni: kind replaces the defaults", s.kindCount == 2 &&
                                                 s.kinds[0] == tsv::legends::NameHash("oni_archer") &&
                                                 s.kinds[1] == 0x1234);
    s = oni::Parse(true, "groups 99 size 0 every 1 near -5 far 99999", &bad);
    Check("oni: clamped", s.groups == oni::kMostGroups && s.size == 1 && s.everyMs == 5000 &&
                              s.nearM == 0.0f && s.farM == 1000.0f && bad == 0);
    s = oni::Parse(true, "near 100 far 50", &bad);
    Check("oni: far stays beyond near", s.farM == 110.0f);
    s = oni::Parse(true, "near 100", &bad);
    Check("oni: far kept when beyond near", s.farM == 150.0f);
    s = oni::Parse(true, "near 200", &bad);
    Check("oni: far follows near", s.farM == 310.0f);
    s = oni::Parse(true, "off groups 2", &bad);
    Check("oni: off", !s.on);
    s = oni::Parse(true, "bananas groups x", &bad);
    Check("oni: not understood", bad == 3 && s.groups == 2);
    s = oni::Parse(true, "kind a kind b kind c kind d kind e kind f kind g", &bad);
    Check("oni: at most 6 kinds", s.kindCount == oni::kMostKinds);
    Check("oni: same", oni::Same(oni::Parse(true, "groups 2"), oni::Parse(true, "")) &&
                           !oni::Same(oni::Parse(true, "groups 1"), oni::Parse(true, "")));
}

void TestOniClaim() {
    oni::ClaimInput c;
    c.on = true;
    c.due = true;
    c.systemic = true;
    c.placeKnown = true;
    c.distM = 130.0f;
    c.nearM = 40.0f;
    c.farM = 150.0f;
    c.entries = 3;
    c.usable = 0x5;
    c.genuine = true;  // the old way's checks below; the Oni rules' in TestOniRules
    Check("claim: a plain systemic roster in the band", oni::Judge(c) == oni::ClaimWhy::Claimed);
    oni::ClaimInput d = c;
    d.on = false;
    Check("claim: off", oni::Judge(d) == oni::ClaimWhy::Off);
    d = c;
    d.due = false;
    Check("claim: not due", oni::Judge(d) == oni::ClaimWhy::NotDue);
    d = c;
    d.systemic = false;
    Check("claim: never a story or camp roster", oni::Judge(d) == oni::ClaimWhy::NotSystemic);
    d = c;
    d.entries = 0;
    Check("claim: no entries", oni::Judge(d) == oni::ClaimWhy::NoEntries);
    d.entries = oni::kMostEntries + 1;
    Check("claim: too many", oni::Judge(d) == oni::ClaimWhy::TooMany);
    d = c;
    d.unknown = 1;
    Check("claim: a kind not seen yet", oni::Judge(d) == oni::ClaimWhy::UnknownKind);
    d = c;
    d.notPlain = 1;
    Check("claim: an elite, villager or animal entry", oni::Judge(d) == oni::ClaimWhy::NotPlain);
    d = c;
    d.usable = 0;
    Check("claim: no Oni kind loaded", oni::Judge(d) == oni::ClaimWhy::NoKind);
    d = c;
    d.distM = 20.0f;
    Check("claim: too near", oni::Judge(d) == oni::ClaimWhy::Near);
    d.distM = 300.0f;
    Check("claim: too far", oni::Judge(d) == oni::ClaimWhy::Far);
    d.placeKnown = false;
    Check("claim: a place not known is no refusal", oni::Judge(d) == oni::ClaimWhy::Claimed);
    for (int w = 0; w < static_cast<int>(oni::ClaimWhy::Count); ++w) {
        Check("claim: every reason named",
              std::strcmp(oni::ClaimWhyName(static_cast<oni::ClaimWhy>(w)), "?") != 0);
    }
}

void TestOniPlan() {
    namespace lg = tsv::legends;
    // The shipped kinds: brute_oni, oni_berserker, shieldman_oni, oni_archer.
    const oni::Settings s = oni::Parse(true, "");
    int32_t made[oni::kMostKinds] = {};
    for (int i = 0; i < s.kindCount; ++i) made[i] = oni::DefaultOniArchetype(s.kinds[i]);
    Check("plan: the shipped kinds' Oni", made[0] == lg::kOniBrute && made[1] == lg::kOniBerserker &&
                                              made[2] == lg::kOniShieldman && made[3] == lg::kOniArcher);
    Check("plan: another kind unknown", oni::DefaultOniArchetype(0x1234) == -1);
    int next = 0;
    const uint32_t all = 0xF;
    Check("plan: a brute becomes the brute Oni", oni::PlanKind(lg::kBrute, made, 4, all, &next) == 0);
    Check("plan: an archer the archer Oni", oni::PlanKind(lg::kArcher, made, 4, all, &next) == 3);
    Check("plan: a shieldman the shield Oni", oni::PlanKind(lg::kShieldman, made, 4, all, &next) == 2);
    // oni_berserker not loaded (live 2026-12-10: its person call made none): a sword gets the next
    // usable kind in turn instead.
    const uint32_t noBerserker = all & ~(1u << 1);
    next = 0;
    Check("plan: a sword, the berserker not loaded: in turn",
          oni::PlanKind(lg::kSkirmisher, made, 4, noBerserker, &next) == 0 && next == 1);
    Check("plan: in turn again", oni::PlanKind(lg::kSkirmisher, made, 4, noBerserker, &next) == 2);
    Check("plan: unknown archetype, in turn", oni::PlanKind(-1, made, 4, noBerserker, &next) == 3);
    Check("plan: none usable", oni::PlanKind(lg::kBrute, made, 4, 0, &next) == -1);
    Check("plan: no kinds", oni::PlanKind(lg::kBrute, made, 0, all, &next) == -1);
}

void TestOniBooks() {
    oni::KindBook b;
    Check("book: empty", b.Archetype(0x10) == -1 && b.count() == 0);
    b.Learn(0x10, 10);
    b.Learn(0x11, -1);  // nothing spawned seen: not learned
    b.Learn(0, 3);
    Check("book: learned", b.Archetype(0x10) == 10 && b.Archetype(0x11) == -1 && b.count() == 1);
    b.Learn(0x10, 51);
    Check("book: relearned", b.Archetype(0x10) == 51 && b.count() == 1);
    for (int i = 0; i < oni::kMostBook + 5; ++i) b.Learn(0x1000 + static_cast<uint64_t>(i), 1);
    Check("book: full, the oldest go", b.count() == oni::kMostBook);
    oni::SystemicSpawns sp;
    const float at[3] = {100.0f, 200.0f, 300.0f};
    sp.Add(0xA000, 1000, at);
    sp.Add(0, 1000, at);
    float got[3] = {};
    Check("spawns: found, with its place", sp.Find(0xA000, 5000, got) && got[1] == 200.0f);
    Check("spawns: another not", !sp.Find(0xB000, 5000, got) && !sp.Find(0, 5000, got));
    Check("spawns: forgotten in time", !sp.Find(0xA000, 1000 + oni::kSpawnKeepMs + 1, got));
    Check("spawns: not before it", !sp.Find(0xA000, 500, got));
}

// The Oni rules (2026-12-14, the default): a claim needs no Oni kind loaded and takes kinds not
// seen yet; `genuine` and `adopt`; the adopted groups apart from `groups`; never past size 8.
void TestOniRules() {
    oni::ClaimInput c;
    c.on = c.due = c.systemic = c.placeKnown = true;
    c.distM = 130.0f;
    c.nearM = 40.0f;
    c.farM = 150.0f;
    c.entries = 3;
    Check("rules: claimed with no Oni kind loaded", oni::Judge(c) == oni::ClaimWhy::Claimed);
    c.unknown = 2;
    Check("rules: kinds not seen yet are fine", oni::Judge(c) == oni::ClaimWhy::Claimed);
    c.notPlain = 1;
    Check("rules: a villager or animal entry is not", oni::Judge(c) == oni::ClaimWhy::NotPlain);
    c.notPlain = 0;
    c.distM = 10.0f;
    Check("rules: the band still holds", oni::Judge(c) == oni::ClaimWhy::Near);

    oni::Settings s = oni::Parse(true, "");
    Check("rules: the default is the Oni rules, no adopt", !s.genuine && s.adoptM == 0.0f);
    s = oni::Parse(true, "genuine adopt 80");
    Check("rules: genuine, adopt 80", s.genuine && s.adoptM == 80.0f);
    s = oni::Parse(true, "adopt 9999");
    Check("rules: adopt clamped", s.adoptM == oni::kMostAdoptM);
    Check("rules: genuine is a change", !oni::Same(oni::Parse(true, "genuine"), oni::Parse(true, "")) &&
                                             !oni::Same(oni::Parse(true, "adopt 50"), oni::Parse(true, "")));
    Check("rules: the shipped text is the Oni rules", !oni::ParseFile(true, oni::kShippedText).genuine);
    {
        // `test [m]` (development): adopt only, near Jin, every 10 s; no far systemic claims.
        int badTest = -1;
        const oni::Settings t = oni::Parse(true, "groups 2 size 3 every 45 near 40 far 150 masks test", &badTest);
        Check("test: read, adopt 150 (out of view), every kept (given)", badTest == 0 && t.test && t.adoptM == 150.0f &&
                                                             t.everyMs == 45000 && t.masks && !t.genuine);
        const oni::Settings t2 = oni::Parse(true, "test 40");
        Check("test: its own reach, every 10 s by default", t2.test && t2.adoptM == 40.0f &&
                                                                t2.everyMs == oni::kTestEveryMs);
        Check("test: a bigger adopt wins", oni::Parse(true, "adopt 120 test 40").adoptM == 120.0f);
        Check("test: clamped", oni::Parse(true, "test 1").adoptM == 10.0f &&
                                   oni::Parse(true, "test 5000").adoptM == oni::kMostAdoptM);
        Check("test: no genuine with it", !oni::Parse(true, "genuine test").genuine);
        Check("test: a change", !oni::Same(t, oni::Parse(true, "groups 2 size 3 every 45 near 40 far 150 masks")));
        Check("test: not in the shipped text", !oni::ParseFile(true, oni::kShippedText).test);
        Check("test: no far systemic claim under it", !oni::ClaimDue(t, false, true));
        Check("test: an oni zone's still claimed", oni::ClaimDue(t, true, false));
        const oni::Settings plain = oni::Parse(true, oni::kShippedText);
        Check("test: without it, a due start claims", oni::ClaimDue(plain, false, true) &&
                                                         !oni::ClaimDue(plain, false, false));
    }
    {
        int badMasks = -1;
        Check("masks: on with no word", oni::Parse(true, "groups 2\n").masks);
        Check("masks: the shipped text asks for them", oni::ParseFile(true, oni::kShippedText, &badMasks).masks &&
                                                         badMasks == 0);
        Check("masks: `masks 0` is the game's look", !oni::Parse(true, "masks 0\nsize 3\n", &badMasks).masks &&
                                                         badMasks == 0 && oni::Parse(true, "masks 0\nsize 3\n").size == 3);
        Check("masks: `masks 1`", oni::Parse(true, "masks 1\n").masks);
        int badAbilities = -1;
        Check("abilities: on with no word", oni::Parse(true, "groups 2\n").abilities &&
                                                oni::ParseFile(true, oni::kShippedText).abilities);
        Check("abilities: `abilities 0`", !oni::Parse(true, "abilities 0\nsize 3\n", &badAbilities).abilities &&
                                              badAbilities == 0);
        Check("abilities: a change", !oni::Same(oni::Parse(true, "abilities 0"), oni::Parse(true, "abilities")));
    }
    s = oni::Parse(true, "kind a kind b kind c kind d kind e kind f");
    s.kindCount = 0;
    oni::Groups none;
    Check("rules: no kinds needed for the Oni rules", none.StartDue(s, 1000));
    s.genuine = true;
    Check("rules: genuine needs a kind", !none.StartDue(s, 1000));

    Check("rules: adopt ok", oni::AdoptOk(3, 0, 30.0f, 80.0f));
    Check("rules: adopt none living", !oni::AdoptOk(0, 0, 30.0f, 80.0f));
    Check("rules: adopt not with a villager", !oni::AdoptOk(3, 1, 30.0f, 80.0f));
    Check("rules: adopt not too far", !oni::AdoptOk(3, 0, 90.0f, 80.0f) && !oni::AdoptOk(3, 0, -1.0f, 80.0f));
    {
        // Which standing roster `adopt` / `test` claims (2026-12-15: bandits got no mask; the change
        // was seen at 5 to 60 m).
        namespace L = tsv::legends;
        const int32_t bandit = L::ArchetypeOf("BanditArcher"), ronin = L::ArchetypeOf("Ronin");
        const int32_t spear = L::ArchetypeOf("Spearman"), brute = L::ArchetypeOf("Brute");
        const int32_t pirate = L::ArchetypeOf("PirateArcher");
        Check("masks: bandits, ronin, pirates carry none by kind", !oni::MaskLikely(bandit) &&
                                                                     !oni::MaskLikely(ronin) && !oni::MaskLikely(pirate));
        Check("masks: Mongols may", oni::MaskLikely(spear) && oni::MaskLikely(brute) && oni::MaskLikely(-1));
        oni::MaskBook book;
        Check("masks: the book unknown at first", book.Carries(spear) == -1 && book.Likely(spear) &&
                                                     !book.Likely(bandit));
        book.Learn(spear, false);
        book.Learn(bandit, true);
        Check("masks: the book's word wins", !book.Likely(spear) && book.Likely(bandit));
        book.Clear();
        Check("masks: cleared", book.Carries(spear) == -1);

        oni::AdoptCand ok;
        ok.living = 3;
        ok.distM = 120.0f;
        ok.viewKnown = true;
        ok.inView = true;
        Check("adopt: in view but 120 m away is fine", oni::JudgeAdopt(ok, 150.0f, true) == oni::AdoptWhy::Ok);
        oni::AdoptCand c = ok;
        c.distM = 60.0f;
        Check("adopt: in view at 60 m is not (the change seen)", oni::JudgeAdopt(c, 150.0f, true) == oni::AdoptWhy::InView);
        c.inView = false;
        Check("adopt: out of view at 60 m is", oni::JudgeAdopt(c, 150.0f, true) == oni::AdoptWhy::Ok);
        c.viewKnown = false;
        Check("adopt: the view not known counts as seen", oni::JudgeAdopt(c, 150.0f, true) == oni::AdoptWhy::InView);
        c = ok;
        c.inView = false;
        c.distM = 5.0f;
        Check("adopt: never in the fight (5 m), even out of view", oni::JudgeAdopt(c, 150.0f, true) == oni::AdoptWhy::TooNear);
        c = ok;
        c.noMask = 4;
        Check("adopt: bandits (no mask) not with `masks`", oni::JudgeAdopt(c, 150.0f, true) == oni::AdoptWhy::NoMask);
        Check("adopt: bandits fine with `masks 0`", oni::JudgeAdopt(c, 150.0f, false) == oni::AdoptWhy::Ok);
        c.noMask = 1;
        Check("adopt: one unmasked fighter is enough to skip", oni::JudgeAdopt(c, 150.0f, true) == oni::AdoptWhy::NoMask);
        c = ok;
        c.distM = 200.0f;
        Check("adopt: too far", oni::JudgeAdopt(c, 150.0f, true) == oni::AdoptWhy::TooFar);
        c.distM = -1.0f;
        Check("adopt: place unknown is too far", oni::JudgeAdopt(c, 150.0f, true) == oni::AdoptWhy::TooFar);
        c = ok;
        c.ours = true;
        Check("adopt: an Oni group's already", oni::JudgeAdopt(c, 150.0f, true) == oni::AdoptWhy::Ours);
        c = ok;
        c.notPlain = 1;
        Check("adopt: a villager", oni::JudgeAdopt(c, 150.0f, true) == oni::AdoptWhy::NotPlain);
        c = ok;
        c.living = 0;
        Check("adopt: none living", oni::JudgeAdopt(c, 150.0f, true) == oni::AdoptWhy::NoneLiving);

        // The log of 2026-12-15 08:57: the bandits at 60 m in view, a Mongol at 130 m out of view.
        oni::AdoptCand cands[4];
        cands[0] = ok;
        cands[0].distM = 60.0f;
        cands[0].noMask = 4;
        cands[0].living = 4;
        cands[1] = ok;
        cands[1].distM = 6.0f;          // in the fight
        cands[2] = ok;
        cands[2].distM = 130.0f;        // far, in view
        cands[3] = ok;
        cands[3].distM = 80.0f;
        cands[3].inView = false;        // nearer, behind
        int counts[static_cast<int>(oni::AdoptWhy::Count)] = {};
        const int pick = oni::PickAdopt(cands, 4, 150.0f, true, counts);
        Check("adopt: the nearest unseen masked roster", pick == 3);
        Check("adopt: counts", counts[static_cast<int>(oni::AdoptWhy::NoMask)] == 1 &&
                                   counts[static_cast<int>(oni::AdoptWhy::TooNear)] == 1 &&
                                   counts[static_cast<int>(oni::AdoptWhy::Ok)] == 2);
        cands[3].inView = true;
        Check("adopt: else the far one in view", oni::PickAdopt(cands, 4, 150.0f, true) == 2);
        Check("adopt: none within 100 m", oni::PickAdopt(cands, 4, 100.0f, true) == -1);
        Check("adopt: none at all", oni::PickAdopt(cands, 0, 150.0f, true) == -1 &&
                                        oni::PickAdopt(nullptr, 3, 150.0f, true) == -1);

        // The systemic starts: an entry whose model carries no mask is not claimed (with `masks`).
        oni::ClaimInput m;
        m.on = m.due = m.systemic = true;
        m.entries = 3;
        m.nearM = 40.0f;
        m.farM = 150.0f;
        m.masks = true;
        m.noMask = 1;
        Check("claim: a bandit roster not made Oni", oni::Judge(m) == oni::ClaimWhy::NoMask);
        m.masks = false;
        Check("claim: with `masks 0` it is", oni::Judge(m) == oni::ClaimWhy::Claimed);
    }
    Check("rules: wanted up to size", oni::Wanted(3, 1) == 2 && oni::Wanted(3, 5) == 0 && oni::Wanted(3, 3) == 0);
    Check("rules: never past 8 (nine times crashed)", oni::Wanted(40, 1) == oni::kMostSize - 1);

    oni::Settings two = oni::Parse(true, "groups 1 every 45");
    oni::Groups g;
    oni::Group* f = g.Start(0xF0, 2, 4, 1000, true);
    Check("rules: a caller's group", f && f->adopted && g.Live() == 1 && g.Roaming() == 0);
    Check("rules: not counted in groups, the timer left", g.StartDue(two, 1000));
    oni::Group* r = g.Start(0xF1, 2, 3, 1000);
    Check("rules: a roaming one beside it", r && !r->adopted && g.Roaming() == 1 && !g.StartDue(two, 1000));
    g.ClearRoaming();
    Check("rules: off clears the roaming only", g.Live() == 1 && g.Of(0xF0) && !g.Of(0xF1));
    for (int i = 0; i < oni::kMostSlots; ++i) g.Start(0x100 + static_cast<uintptr_t>(i), 1, 3, 2000, true);
    Check("rules: the slots are bounded", g.Live() == oni::kMostSlots && !g.Start(0x999, 1, 3, 3000, true));
    g.Clear();
    Check("rules: a load clears all", g.Live() == 0);
}

void TestOniCadence() {
    oni::Settings s = oni::Parse(true, "groups 2 size 3 every 45");
    oni::Groups g;
    Check("cadence: the first at once", g.StartDue(s, 1000));
    oni::Group* a = g.Start(0xB0, 2, s.size, 1000);
    Check("cadence: started", a && a->id == 1 && a->wanted == 1 && a->entries == 2 && g.Live() == 1 &&
                                  g.Of(0xB0) == a && a->kindOf[0] == -1);
    Check("cadence: one roster, one group", !g.Start(0xB0, 2, s.size, 1000) && !g.Start(0, 2, 3, 1000));
    Check("cadence: not before every", !g.StartDue(s, 1000 + 44999));
    Check("cadence: after every", g.StartDue(s, 1000 + 45000));
    oni::Group* b = g.Start(0xB1, 5, s.size, 46000);
    Check("cadence: a second, as big as its roster", b && b->id == 2 && b->wanted == 0 && g.Live() == 2);
    Check("cadence: no more than groups", !g.StartDue(s, 46000 + 100000));
    g.End(1);
    Check("cadence: one ended, room again", g.Live() == 1 && g.StartDue(s, 46000 + 45000) &&
                                                !g.Of(0xB0) && !g.Find(1) && g.Find(2));
    oni::Settings off = s;
    off.on = false;
    Check("cadence: off starts none", !g.StartDue(off, 999999));
    oni::Settings none = s;
    none.groups = 0;
    Check("cadence: groups 0 starts none", !g.StartDue(none, 999999));
    g.Clear();
    Check("cadence: a load clears, the next at once", g.Live() == 0 && g.StartDue(s, 5));
}

void TestOniFill() {
    oni::Group g;
    g.id = 1;
    g.wanted = 2;
    g.startMs = 1000;
    Check("fill: never before a person of the game's", !oni::FillDue(g, 1000));
    g.fillFromMs = 2000;
    Check("fill: due once one came", oni::FillDue(g, 2000));
    g.lastMakeMs = 2000;
    g.made = 1;
    Check("fill: not before the gap", !oni::FillDue(g, 2000 + oni::kFillGapMs - 1));
    Check("fill: after the gap", oni::FillDue(g, 2000 + oni::kFillGapMs));
    g.made = 2;
    Check("fill: full", !oni::Filling(g, 3000));
    g.made = 1;
    g.failures = oni::kMostFailures;
    Check("fill: failures stop it", !oni::Filling(g, 3000));
    g.failures = 0;
    Check("fill: gives up in time", !oni::Filling(g, 2000 + oni::kFillGiveUpMs));
    g.stopped = true;
    Check("fill: stopped", !oni::Filling(g, 3000));
    g.stopped = false;
    // The end.
    oni::Group w;
    w.id = 2;
    w.startMs = 1000;
    Check("end: waits for the game's persons", !oni::Ended(w, true, 0, 1000 + oni::kNoneGiveUpMs - 1));
    Check("end: none in time", oni::Ended(w, true, 0, 1000 + oni::kNoneGiveUpMs));
    g.persons = 2;
    g.alive = 0;
    Check("end: filling is not the end", !oni::Ended(g, true, 0, 3000));
    g.made = 2;
    g.alive = 2;
    Check("end: the game's Oni alive", !oni::Ended(g, true, 0, 3000));
    g.alive = 0;
    Check("end: ours alive", !oni::Ended(g, true, 1, 3000));
    Check("end: all down", oni::Ended(g, true, 0, 3000));
    Check("end: its roster went", oni::Ended(g, false, 2, 3000));
    oni::Group free;
    Check("end: a free slot", !oni::Ended(free, false, 0, 3000));
}

void TestShipped() {
    using tsv::legends::Parse;
    using tsv::legends::ParseShipped;
    std::string legendsText, oniText;
    for (const auto& d : tsv::shipped::All()) {
        if (std::wstring(d.file) == L"legends_enemies.txt") legendsText = d.text;
        if (std::wstring(d.file) == L"oni.txt") oniText = d.text;
    }
    Check("shipped: legends_enemies.txt is LegendsEnemies.h's", legendsText == tsv::legends::kShippedText);
    const tsv::legends::Settings now = Parse(legendsText.c_str(), true);
    Check("shipped: no swaps", now.on && now.chance == 0.0f && !now.looksAll && now.spawnCount == 0 &&
                                   now.lookCount == 4);
    bool old = false;
    const tsv::legends::Settings was = ParseShipped(tsv::legends::kShippedText20261209, true, nullptr, &old);
    Check("shipped: the 2026-12-09 text is read as today's", old && tsv::legends::SameSettings(was, now));
    old = true;
    const tsv::legends::Settings spaced =
        ParseShipped("chance 1\r\n looks_all\nlooks_probe\nlooks mongols_heavy_oni_mask\nlooks mongols_melee_oni_mask_01\n"
                     "looks mongols_ranged_oni_mask_01\nlooks mongols_melee_oni_mask_02\nspawn brute_oni\nspawn oni_berserker",
                     true, nullptr, &old);
    Check("shipped: however it is spaced", old && tsv::legends::SameSettings(spaced, now));
    const tsv::legends::Settings own = ParseShipped("chance 1\nlooks_all\n", true, nullptr, &old);
    Check("shipped: a text of the player's own stays his", !old && own.chance == 1.0f && own.looksAll);
    ParseShipped(tsv::legends::kShippedText20261209, false, nullptr, &old);
    Check("shipped: no file is not the old text", !old);
    int bad = -1;
    const oni::Settings o = oni::Parse(true, oniText.c_str(), &bad);
    Check("shipped: oni.txt on, understood", !oniText.empty() && o.on && bad == 0 && o.groups > 0 &&
                                                 o.size > 0);
    Check("v0.3.4: oni.txt ships 1 group of 3, every 15 min (Oni are rare)", oniText == oni::kShippedText &&
                                                              o.groups == 1 && o.size == 3);
    const oni::Settings down = oni::ParseFile(true, oni::kShippedWar, &bad);
    Check("crash-2025: the war oni.txt written this evening is read as the shipped one (1 of 3 since v0.3.4)",
          down.groups == 1 && down.size == 3 && bad == 0);
    Check("crash-2025: an empty oni.txt is 2 of 3", oni::ParseFile(true, "").groups == 2 &&
                                                        oni::ParseFile(true, "").size == 3);
    Check("war: a player's own oni.txt stays", oni::ParseFile(true, "groups 1 size 3").groups == 1 &&
                                                   oni::ParseFile(true, "groups 4 size 4").size == 4 &&
                                                   oni::ParseFile(true, "groups 4 size 6 every 30").groups == 4);
    Check("war: off stays off", !oni::ParseFile(true, "off").on && !oni::ParseFile(false, "").on);
    Check("crash-2025: the budget back to 6 and 4", tsv::spawnsys::kBudgetBurst == 6.0f &&
                                                        tsv::spawnsys::kBudgetPerSecond == 4.0f &&
                                                        tsv::spawnsys::Registry::kSize == 512);
    using tsv::spawnsys::MayRetire;
    Check("crash-2025: one retirement a look, the rest wait",
          tsv::spawnsys::kMostRetiresPerLook == 1 && MayRetire(0) && !MayRetire(1) && !MayRetire(4));
}

}  // namespace

// 2026-12-09 (docs/JUTSU.md 3): Ghost Host's clones are Faction::Ally: not hostile, counted on
// their own, and remembered as allies after their release.
void TestAlly() {
    Check("ally: named", std::strcmp(FactionName(Faction::Ally), "Ally") == 0);
    Check("ally: not hostile", !Hostile(Faction::Ally) && Hostile(Faction::Mongol) && Hostile(Faction::Oni));
    Check("ally: a faction of its own", kFactions == 3 && static_cast<int>(Faction::Ally) == 2);
    Registry r;
    r.Add(Made(0x10, 0xA0, Caller::Clones, Faction::Ally, 1));
    r.Add(Made(0x20, 0xA0, Caller::Clones, Faction::Ally, 1));
    r.Add(Made(0x30, 0xA0, Caller::Oni, Faction::Oni, 1));
    r.Add(Made(0x40, 0xA0, Caller::Groups, Faction::Mongol, 1));
    Check("ally: counted by faction", r.Count(ByFaction(Faction::Ally)) == 2 &&
                                          r.Count(ByFaction(Faction::Oni)) == 1 &&
                                          r.Count(ByFaction(Faction::Mongol)) == 1);
    Check("ally: and by caller", r.Count(ByCaller(Caller::Clones)) == 2);
    Check("ally: counted for the cap (event-driven, never refused)",
          r.ForCap() == 4 && Admit(Caller::Clones, 99, 4, false, Budget(), false) == Refusal::None);
    // A clone appears and falls: the step says died (the game side keeps it out of the feed).
    Member m = Made(0x50, 0xA0, Caller::Clones, Faction::Ally, 1000);
    Look l;
    l.person = 0x9000;
    l.alive = true;
    Step(m, l, 1750);
    Check("ally: appears", Step(m, l, 2000) == Event::Appeared && m.person == 0x9000);
    l.alive = false;
    Check("ally: falls", Step(m, l, 3000) == Event::Died);
    // Released: remembered.
    Released rel;
    Check("released: nobody yet", !rel.Has(0x9000) && !rel.Has(0));
    rel.Add(0x9000);
    rel.Add(0x9000);
    rel.Add(0);
    Check("released: kept", rel.Has(0x9000) && !rel.Has(0));
    for (uintptr_t p = 1; p <= Released::kSize; ++p) rel.Add(0x10000 + p);
    Check("released: the oldest goes when full", !rel.Has(0x9000) && rel.Has(0x10000 + Released::kSize) &&
                                                     rel.Has(0x10001));
    rel.Clear();
    Check("released: cleared", !rel.Has(0x10001));
}

float Flat(const float a[3], const float b[3]) {
    const float dx = a[0] - b[0], dy = a[1] - b[1];
    return std::sqrt(dx * dx + dy * dy);
}

// The member's person (docs/SPAWN-NEVER-APPEARS.md): the spot beside the donor, the matrix, the
// line gate and the timeout's reason.
void TestPerson() {
    const float donor[3] = {10000.0f, 20000.0f, 500.0f};
    const float jin[3] = {10000.0f, 10000.0f, 480.0f};  // 100 m south of the donor
    float at[3] = {};
    Check("person: a spot beside the donor", PersonSpot(donor, jin, 0, at));
    Check("person: the first spot is straight away from Jin, kPersonNearCm off",
          std::fabs(at[0] - 10000.0f) < 1.0f && std::fabs(at[1] - (20000.0f + kPersonNearCm)) < 1.0f &&
              std::fabs(at[2] - (500.0f + kPersonAboveCm)) < 0.01f);
    bool allAway = true, allNear = true, distinct = true;
    float prev[3] = {};
    for (int k = 0; k < 40; ++k) {
        float p[3] = {};
        if (!PersonSpot(donor, jin, k, p)) {
            allNear = false;
            continue;
        }
        const float d = Flat(p, donor);
        if (d < kPersonNearCm - 1.0f || d > kPersonFarCm + 1.0f) allNear = false;
        // Never nearer Jin than the donor (the half circle away from him).
        if (Flat(p, jin) < Flat(donor, jin) - 1.0f) allAway = false;
        if (k > 0 && Flat(p, prev) < 1.0f) distinct = false;
        std::memcpy(prev, p, sizeof(prev));
    }
    Check("person: every spot kPersonNearCm..kPersonFarCm from the donor", allNear);
    Check("person: no spot nearer Jin than the donor", allAway);
    Check("person: one spot after another differ", distinct);
    float noJin[3] = {};
    Check("person: Jin unknown still gives a spot", PersonSpot(donor, nullptr, 3, noJin) &&
                                                        std::fabs(Flat(noJin, donor) - kPersonNearCm) < 1.0f);
    Check("person: Jin on the donor still gives a spot", PersonSpot(donor, donor, 0, at));
    const float origin[3] = {0.0f, 0.0f, 0.0f};
    const float nan[3] = {std::nanf(""), 0.0f, 0.0f};
    const float far[3] = {3000000.0f, 0.0f, 0.0f};
    Check("person: no spot beside a donor at no place",
          !PersonSpot(origin, jin, 0, at) && !PersonSpot(nan, jin, 0, at) && !PersonSpot(far, jin, 0, at) &&
              !PersonSpot(donor, jin, 0, nullptr));
    Check("person: places", PlaceOk(donor) && !PlaceOk(origin) && !PlaceOk(nan) && !PlaceOk(far) &&
                                !PlaceOk(nullptr));

    // The matrix: the donor's axes, our place.
    float dm[16] = {0.0f, 1.0f, 0.0f, 0.0f, -1.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 1.0f, 0.0f,
                    1.0f, 2.0f, 3.0f, 1.0f};
    float m[16] = {};
    const float spot[3] = {5.0f, 6.0f, 7.0f};
    PersonMatrix(dm, spot, m);
    Check("person: the donor's axes", m[1] == 1.0f && m[4] == -1.0f && m[10] == 1.0f && m[3] == 0.0f);
    Check("person: our place", m[12] == 5.0f && m[13] == 6.0f && m[14] == 7.0f && m[15] == 1.0f);
    float bad[16] = {};
    PersonMatrix(bad, spot, m);
    Check("person: no axes, upright", m[0] == 1.0f && m[5] == 1.0f && m[10] == 1.0f && m[1] == 0.0f &&
                                          m[12] == 5.0f);
    PersonMatrix(nullptr, spot, m);
    Check("person: no donor matrix, upright", m[0] == 1.0f && m[5] == 1.0f && m[14] == 7.0f);

    // The pacing: a few persons a look, more a second than the budget lets members be made.
    Check("person: paced a look", MayAskPerson(0) && MayAskPerson(kMostPersonsPerLook - 1) &&
                                      !MayAskPerson(kMostPersonsPerLook));
    Check("person: the asks keep up with the budget",
          static_cast<float>(kMostPersonsPerLook) * 4.0f >= kBudgetPerSecond);

    // The line gate.
    LineGate g;
    int allowed = 0;
    for (int i = 0; i < 30; ++i) allowed += g.Allow(1000 + static_cast<uint64_t>(i)) ? 1 : 0;
    Check("person: at most kMemberLines in a window", allowed == kMemberLines &&
                                                          g.skipped() == 30u - kMemberLines);
    Check("person: the next window opens", g.Allow(1000 + kMemberLineMs) && g.skipped() == 30u - kMemberLines);
    Check("person: a clock that went back opens a window", g.Allow(10));

    // The timeout's reason.
    Member n = Made(0x1000, 0x2000, Caller::Groups, Faction::Mongol, 10000);
    Check("person: a new member asked nothing", n.ask == Ask::NotAsked && !n.placed && !n.madePerson);
    Check("person: reasons", std::strcmp(NeverReason(n), AskName(Ask::NotAsked)) == 0);
    n.ask = Ask::NoPerson;
    Check("person: no person made", std::strstr(NeverReason(n), "NO person") != nullptr);
    n.ask = Ask::Made;
    n.madePerson = 0x5000;
    Check("person: made but lost, not placed", std::strstr(NeverReason(n), "NOT placed") != nullptr);
    n.placed = true;
    Check("person: made, placed, lost", std::strstr(NeverReason(n), "was placed") != nullptr);
    bool named = true;
    for (int a = 0; a < static_cast<int>(Ask::Count); ++a) {
        if (std::strcmp(AskName(static_cast<Ask>(a)), "?") == 0) named = false;
    }
    Check("person: every ask has a name", named && std::strcmp(AskName(Ask::Count), "?") == 0);
    // A made member steps as before: its person appears at the next look.
    Member s = Made(0x1500, 0x2000, Caller::Groups, Faction::Mongol, 10000);
    s.ask = Ask::Made;
    s.madePerson = 0x5500;
    Look l;
    l.person = 0x5500;
    l.alive = true;
    Check("person: a made person settles, then appears", Step(s, l, 10250) == Event::None &&
                                                             Step(s, l, 10500) == Event::Appeared &&
                                                             s.person == s.madePerson);

    // Unsound (the crash of 14:49: an encounter with a roster not loaded): retired, settling or
    // alive; a settling person that goes away starts again.
    Member u = Made(0x1600, 0x2000, Caller::Groups, Faction::Mongol, 10000);
    Look unsound;
    unsound.person = 0x5600;
    unsound.alive = true;
    unsound.sound = false;
    Check("person: unsound while settling is told once, then kept (no defeat)",
          Step(u, unsound, 10250) == Event::Unsound && u.unsound && u.settled == 0 &&
              Step(u, unsound, 10500) == Event::None && u.member == 0x1600);
    Check("person: an unsound one still waiting goes the never-appeared way at its time",
          Step(u, unsound, 10000 + kAppearMs) == Event::NeverAppeared);
    Member v = Made(0x1700, 0x2000, Caller::Groups, Faction::Mongol, 10000);
    Look good = unsound;
    good.sound = true;
    Step(v, good, 10250);
    Step(v, good, 10500);
    Check("person: unsound after it appeared is told once and kept alive",
          v.life == Life::Alive && Step(v, unsound, 10750) == Event::Unsound &&
              Step(v, unsound, 11000) == Event::None && v.life == Life::Alive);
    Look unsoundDead = unsound;
    unsoundDead.alive = false;
    Check("person: an unsound one that falls is a death", Step(v, unsoundDead, 11250) == Event::Died);
    Check("person: sound again, it goes on", Step(v, good, 11500) == Event::None);

    // Pacing and stability (the crashes of 16:00:54 and 16:02:18).
    Check("retire: one a second", RetireDue(0, 5000) && !RetireDue(5000, 5999) && RetireDue(5000, 6000) &&
                                      RetireDue(5000, 4000));
    Check("stable: 3 s whole", !StableFor(0, 99999) && !StableFor(1000, 3999) && StableFor(1000, 4000) &&
                                   !StableFor(5000, 4000));
    Check("leave: after a minute, not defeated", !LeaveUnretired(1000, 60999) && LeaveUnretired(1000, 61000) &&
                                                     !LeaveUnretired(5000, 4000));
    Member w = Made(0x1800, 0x2000, Caller::Groups, Faction::Mongol, 10000);
    Look gone;
    Step(w, good, 10250);
    Check("person: a settling person that went starts again",
          Step(w, gone, 10500) == Event::None && w.settled == 0 && Step(w, good, 10750) == Event::None &&
              Step(w, good, 11000) == Event::Appeared);
    Member x = Made(0x1900, 0x2000, Caller::Groups, Faction::Mongol, 10000);
    Look deadNow = good;
    deadNow.alive = false;
    Check("person: one that comes dead is a death at once", Step(x, deadNow, 10250) == Event::Died);
    Look noRoster = unsound;
    noRoster.rosterLive = false;
    Member y = Made(0x1A00, 0x2000, Caller::Groups, Faction::Mongol, 10000);
    Check("person: a roster gone wins over unsound", Step(y, noRoster, 10250) == Event::RosterGone);

    // The encounter's rosters (EncounterClean).
    const auto live = [](uintptr_t r) { return r >= 0x100; };
    const uintptr_t full[3] = {0x100, 0x200, 0x300};
    const uintptr_t holed[3] = {0x100, 0, 0x300};
    const uintptr_t odd[2] = {0x100, 0x50};
    Check("encounter: all there", EncounterClean(full, 3, live) && EncounterClean(nullptr, 0, live));
    Check("encounter: a null roster (the 14:49 crash)", !EncounterClean(holed, 3, live));
    Check("encounter: not a roster", !EncounterClean(odd, 2, live));
    Check("encounter: a count that is not a count", !EncounterClean(full, -1, live) &&
                                                        !EncounterClean(full, kMostEncounterRosters + 1, live) &&
                                                        !EncounterClean(nullptr, 2, live));
    Check("encounter: waits are asked again", WantsPerson(Ask::NotAsked) && WantsPerson(Ask::EncounterWait) &&
                                                  !WantsPerson(Ask::Made) && !WantsPerson(Ask::NoDonor));

    // Only what the game's own request would make (crash 5, 16:14:53).
    Check("allowed: the roster's own kind", PersonAllowed(true, false, false, 0) == Ask::NotAsked);
    Check("allowed: not an Oni kind in a Mongol host", PersonAllowed(false, false, false, 0) == Ask::NotOwnKind);
    Check("allowed: banned kind or roster", PersonAllowed(true, true, false, 0) == Ask::Banned &&
                                                PersonAllowed(true, false, true, 0) == Ask::Banned);
    Check("allowed: two faults turn it off", PersonAllowed(true, false, false, kMostPersonFaults - 1) ==
                                                     Ask::NotAsked &&
                                                 PersonAllowed(true, false, false, kMostPersonFaults) == Ask::Banned);
    Check("allowed: none of these is asked again", !WantsPerson(Ask::NotOwnKind) && !WantsPerson(Ask::NoTemplate) &&
                                                       !WantsPerson(Ask::Banned));
    static Bans<4> bans;
    bans.Add(0x11);
    bans.Add(0x11);
    bans.Add(0);
    Check("bans: kept, not 0", bans.Has(0x11) && !bans.Has(0) && !bans.Has(0x22));
    for (uint64_t v = 1; v <= 4; ++v) bans.Add(0x100 + v);
    Check("bans: the oldest goes", !bans.Has(0x11) && bans.Has(0x101) && bans.Has(0x104));

    // Crash 6 (16:24:43): calm, busy rosters, no defeat in a held roster.
    Calm calm;
    Check("calm: not before anything", !calm.Ok(1000));
    calm.Update(true, 1000);
    Check("calm: kCalmMs after play came back", !calm.Ok(1000 + kCalmMs - 1) && calm.Ok(1000 + kCalmMs));
    calm.Update(true, 9000);
    Check("calm: stays", calm.Ok(9000));
    calm.Update(false, 9250);
    Check("calm: Jin down, at once not", !calm.Ok(9250) && !calm.Ok(99999));
    calm.Update(true, 10000);
    Check("calm: again only after kCalmMs", !calm.Ok(10000 + kCalmMs - 1) && calm.Ok(10000 + kCalmMs));
    static BusyRosters busy;
    busy.Add(0xA0, 5000);
    busy.Add(0, 5000);
    Check("busy: just retired", busy.Busy(0xA0, 5000) && busy.Busy(0xA0, 5000 + kBusyMs - 1) &&
                                    !busy.Busy(0xA0, 5000 + kBusyMs) && !busy.Busy(0xB0, 5000) &&
                                    !busy.Busy(0, 5000));
    Check("busy: waits are the system's limits", Limit(Refusal::Paused) && Limit(Refusal::RosterBusy) &&
                                                     std::strcmp(RefusalName(Refusal::Paused), "?") != 0 &&
                                                     std::strcmp(RefusalName(Refusal::RosterBusy), "?") != 0);
    // The cleanup's gate: (b) never without the game's own removal; (a) the roster's end.
    Check("cleanup: no removal call, never from the list",
          !ClearFromList(kHaveMemberRemove, 99999999.0f, false, true, true));
    Check("cleanup: with one, only far, none of ours, idle and calm",
          ClearFromList(true, kCleanupFarCm + 1.0f, false, true, true) &&
              !ClearFromList(true, kCleanupFarCm, false, true, true) &&
              !ClearFromList(true, kCleanupFarCm + 1.0f, true, true, true) &&
              !ClearFromList(true, kCleanupFarCm + 1.0f, false, false, true) &&
              !ClearFromList(true, kCleanupFarCm + 1.0f, false, true, false));
    static LeftMembers left;
    Check("cleanup: kept once", left.Add(0x10, 0xA0) && !left.Add(0x10, 0xA0) && !left.Add(0, 0xA0) &&
                                    !left.Add(0x11, 0) && left.Add(0x11, 0xA0) && left.Add(0x12, 0xB0) &&
                                    left.count() == 3);
    Check("cleanup: the roster's end clears its own", left.RosterEnded(0xA0) == 2 && left.count() == 1 &&
                                                          left.RosterEnded(0xA0) == 0 && left.RosterEnded(0) == 0);
    Check("never-appeared: never defeated, held or not", !DefeatUnappeared(true) && !DefeatUnappeared(false));
    Check("kind: the roster's own or none replaced", KindAllowed(0, false) && KindAllowed(0x55, true) &&
                                                         !KindAllowed(0x55, false));
    Check("kind: a foreign kind is the game's answer, not a wait",
          !Limit(Refusal::ForeignKind) && std::strcmp(RefusalName(Refusal::ForeignKind), "?") != 0);

    Check("holds: none any more, a full table never refuses", !WantsPerson(Ask::NoHold));

    // Our persons end with their group (crashes 8 and 10).
    {
        static MadePeople p;
        p = MadePeople();
        Check("people: kept once", p.Add(0x100, 0xA0, 0xE1) && !p.Add(0x100, 0xA0, 0xE1) && !p.Add(0, 0xA0) &&
                                       p.Add(0x200, 0xA0, 0xE1) && p.Add(0x300, 0xB0, 0xE1) &&
                                       p.Add(0x350, 0xB5, 0xE2) && p.count() == 4);
        uintptr_t out[4] = {};
        Check("people: a roster of their group ends: all of that group go",
              p.Take(0xC0, 0xE1, out, 4) == 3 && p.count() == 1);
        Check("people: a roster of no group of ours", p.Take(0xC0, 0xE9, out, 4) == 0);
        Check("people: by roster alone", p.Take(0xB5, 0, out, 4) == 1 && out[0] == 0x350 && p.count() == 0);
        p.Add(0x400, 0xC0);
        p.Add(0x410, 0xC1, 0xE3);
        Check("people: all at once", p.Take(0, 0, out, 4) == 2 && p.count() == 0);
        p.Add(0x500, 0xC0);
        Check("people: remove", p.Remove(0x500) && !p.Remove(0x500) && !p.Remove(0) && p.count() == 0);
        p.Add(0x600, 0xD0, 0xE5);
        Check("people: in a group", p.HasGroup(0xD0, 0) && p.HasGroup(0xD9, 0xE5) && !p.HasGroup(0xD9, 0xE6) &&
                                        !p.HasGroup(0, 0));
        p.Remove(0x600);
        static RosterHolds h;
        h = RosterHolds();
        Check("holds: add once", h.Add(0x100) && !h.Add(0x100) && !h.Add(0) && h.Has(0x100) && h.count() == 1);
        for (uintptr_t r = 1; r < RosterHolds::kSize; ++r) h.Add(0x1000 + r);
        Check("holds: full", !h.Room() && h.Room(0) && !h.Add(0x9999));
        Check("holds: remove", h.Remove(0x100) && !h.Remove(0x100) && h.Room() && !h.Room(2));
        Check("holds: let go only when none of ours and not listed",
              MayLetGo(false, false) && !MayLetGo(true, false) && !MayLetGo(false, true));
        Check("people: calm ended", CalmEnded(true, false) && !CalmEnded(false, false) &&
                                        !CalmEnded(true, true) && !CalmEnded(false, true));
    }

}

// Crash 12: the game's way out of a weak list (WeakRemoveAt, WeakTakeOut) and our encounters.
void TestWeakLists() {
    // A fake of the game's weak lists: which slot each object has registered.
    struct Reg {
        uintptr_t object;
        uintptr_t* slot;
    };
    static Reg regs[64];
    static int nregs;
    static bool mismatch;
    nregs = 0;
    mismatch = false;
    const auto reg = [](uintptr_t o, uintptr_t* s) { regs[nregs++] = {o, s}; };
    const auto unreg = [](uintptr_t o, uintptr_t* s) {
        for (int i = 0; i < nregs; ++i) {
            if (regs[i].object == o && regs[i].slot == s) {
                regs[i] = regs[--nregs];
                return;
            }
        }
        mismatch = true;  // an unregister of a slot never registered
    };
    // Crash 12's +0x740 list: four own rosters, one other, two ended (null), one other.
    uintptr_t list[8] = {0xD700, 0xDE80, 0xD980, 0xDC00, 0xCF80, 0, 0, 0xE100};
    int32_t count = 8;
    for (int i = 0; i < 8; ++i) {
        if (list[i]) reg(list[i], &list[i]);
    }
    const auto consistent = [&]() {
        int live = 0;
        for (int i = 0; i < count; ++i) {
            if (!list[i]) return false;
            ++live;
            bool found = false;
            for (int r = 0; r < nregs; ++r) found = found || (regs[r].object == list[i] && regs[r].slot == &list[i]);
            if (!found) return false;
        }
        return live == nregs && !mismatch;
    };
    const auto ok = [] { return true; };
    Check("weak: the crash's nulls taken out, the order kept",
          WeakTakeOut(list, &count, 0, unreg, reg, ok) == 2 && count == 6 && list[4] == 0xCF80 &&
              list[5] == 0xE100 && list[6] == 0 && list[7] == 0 && consistent());
    Check("weak: an ending roster taken out (the end hook)",
          WeakTakeOut(list, &count, 0xD980, unreg, reg, ok) == 1 && count == 5 && list[2] == 0xDC00 &&
              list[4] == 0xE100 && consistent());
    Check("weak: one not listed: nothing", WeakTakeOut(list, &count, 0xBEEF, unreg, reg, ok) == 0 && count == 5);
    Check("weak: no nulls: nothing", WeakTakeOut(list, &count, 0, unreg, reg, ok) == 0 && consistent());
    Check("weak: the last taken out", WeakRemoveAt(list, &count, 4, unreg, reg) && count == 4 && consistent());
    Check("weak: not an index", !WeakRemoveAt(list, &count, 4, unreg, reg) && !WeakRemoveAt(list, &count, -1, unreg, reg) &&
                                    !WeakRemoveAt(nullptr, &count, 0, unreg, reg) && count == 4);
    Check("weak: a stop between removals",
          [&] {
              uintptr_t l2[3] = {0, 0, 0};
              int32_t c2 = 3;
              int asked = 0;
              return WeakTakeOut(l2, &c2, 0, unreg, reg, [&] { return asked++ < 1; }) == 1 && c2 == 2;
          }());
    Check("weak: a bad count: nothing", [&] {
        int32_t bad = kMostEncounterRosters + 1;
        return WeakTakeOut(list, &bad, 0, unreg, reg, ok) == 0;
    }());
    Check("weak: down to none", WeakTakeOut(list, &count, 0xD700, unreg, reg, ok) == 1 &&
                                    WeakTakeOut(list, &count, 0xDE80, unreg, reg, ok) == 1 &&
                                    WeakTakeOut(list, &count, 0xDC00, unreg, reg, ok) == 1 &&
                                    WeakTakeOut(list, &count, 0xCF80, unreg, reg, ok) == 1 && count == 0 &&
                                    nregs == 0 && !mismatch);

    // Our encounters: each person's roster's encounter once; a gone roster or encounter skipped.
    MadePeople people;
    people.Add(0x1000, 0xD700, 0xE0);
    people.Add(0x2000, 0xD700, 0xE0);
    people.Add(0x3000, 0xA000, 0xE1);
    people.Add(0x4000, 0xB000, 0xE2);  // its roster gone
    const auto encounterOf = [](uintptr_t r) -> uintptr_t {
        return r == 0xD700 ? 0xE0 : r == 0xA000 ? 0xE1 : 0;
    };
    uintptr_t encs[8] = {};
    const int n = OurEncounters(people, encounterOf, encs, 8);
    Check("encounters: once each, the gone skipped", n == 2 && encs[0] == 0xE0 && encs[1] == 0xE1);
    Check("encounters: at most `most`", OurEncounters(people, encounterOf, encs, 1) == 1);
    int each = 0;
    people.ForEach([&](const MadePeople::Entry&) { ++each; });
    Check("people: ForEach visits the live entries", each == 4);
}

// Crash 13: a roster destroyed at count 0 before its end is kept, let go once ended.
void TestRosterSlots() {
    // After the mod adds members: grow to the member count (the game's 1 + our 2 -> 3).
    Check("slots: one short grows", SlotsGrowTo(1, 2) == 2);
    Check("slots: two short grows", SlotsGrowTo(1, 3) == 3);
    Check("slots: sized, nothing", SlotsGrowTo(3, 3) == 0 && SlotsGrowTo(5, 3) == 0);
    Check("slots: no members or insane, nothing",
          SlotsGrowTo(0, 0) == 0 && SlotsGrowTo(0, -1) == 0 && SlotsGrowTo(0, kMostSlots + 1) == 0 &&
              SlotsGrowTo(-1, 2) == 0);
    Check("slots: an empty array grows", SlotsGrowTo(0, 1) == 1);
    // The net at +0xB4C490.
    Check("net: in bounds, nothing", SlotsGrowForIndex(0, 1, 1) == 0 && SlotsGrowForIndex(2, 3, 3) == 0);
    Check("net: index at the end grows to the members", SlotsGrowForIndex(1, 1, 3) == 3);
    Check("net: index past the end grows to the members", SlotsGrowForIndex(2, 1, 3) == 3);
    Check("net: members not past the index, index + 1", SlotsGrowForIndex(4, 1, 3) == 5);
    Check("net: insane numbers, nothing",
          SlotsGrowForIndex(-1, 1, 3) == 0 && SlotsGrowForIndex(1, -1, 3) == 0 &&
              SlotsGrowForIndex(kMostSlots, 0, 0) == 0);
    // The save component's write.
    Check("save slot: inside", SaveSlotInRange(0, 1) && SaveSlotInRange(2, 3));
    Check("save slot: past or negative", !SaveSlotInRange(1, 1) && !SaveSlotInRange(-1, 4) &&
                                             !SaveSlotInRange(0, 0));
}

// The roster save component's per-member arrays (the heap corruption of 2026-12-11/12).
void TestSaveArrays() {
    // After the mod adds members: grow to the member count (3 sized by the game + our 2 -> 5).
    Check("save arrays: short grows to the members", SaveArrayGrowTo(3, 5) == 5 && SaveArrayGrowTo(3, 4) == 4);
    Check("save arrays: sized or bigger, nothing", SaveArrayGrowTo(5, 5) == 0 && SaveArrayGrowTo(8, 5) == 0);
    Check("save arrays: not sized by the game yet (0), left alone", SaveArrayGrowTo(0, 5) == 0);
    Check("save arrays: insane, nothing",
          SaveArrayGrowTo(-1, 5) == 0 && SaveArrayGrowTo(3, 0) == 0 && SaveArrayGrowTo(3, -1) == 0 &&
              SaveArrayGrowTo(3, kMostSlots + 1) == 0);
    // At a write.
    Check("save write: in bounds, nothing", SaveArrayGrowForIndex(0, 3, 5) == 0 && SaveArrayGrowForIndex(2, 3, 5) == 0);
    Check("save write: our member's index grows to the members",
          SaveArrayGrowForIndex(3, 3, 5) == 5 && SaveArrayGrowForIndex(4, 3, 5) == 5);
    Check("save write: -1 (not in the list) or no member's index, nothing (skipped)",
          SaveArrayGrowForIndex(-1, 3, 5) == 0 && SaveArrayGrowForIndex(5, 3, 5) == 0 &&
              SaveArrayGrowForIndex(9, 3, 5) == 0);
    Check("save write: not sized by the game, nothing (skipped)", SaveArrayGrowForIndex(0, 0, 5) == 0);
    // The game's capacity rule for the save slots (+0xCA3F20).
    Check("save capacity: at least 8", SaveSlotsCapacity(1) == 8 && SaveSlotsCapacity(8) == 8);
    Check("save capacity: powers of two below 0x200",
          SaveSlotsCapacity(9) == 16 && SaveSlotsCapacity(17) == 32 && SaveSlotsCapacity(0x1FF) == 0x200);
    Check("save capacity: a quarter step above", SaveSlotsCapacity(0x200) == 0x200 &&
                                                     SaveSlotsCapacity(0x201) == 0x280 &&
                                                     SaveSlotsCapacity(0x281) == 0x300);
    for (int want = 1; want <= kMostSlots; ++want) {
        if (SaveSlotsCapacity(want) < want) {
            Check("save capacity: never below what is wanted", false);
            break;
        }
    }
}

void TestRosterRescue() {
    Check("rescue: never ended, count 0", OnRosterFree(true, 0x24, 0, true) == RosterFree::Rescue);
    Check("rescue: ended: destroyed as usual", OnRosterFree(true, 0x39, 0, true) == RosterFree::Destroy);
    Check("rescue: not a roster", OnRosterFree(false, 0, 0, true) == RosterFree::Destroy);
    Check("rescue: a count left (a direct call)", OnRosterFree(true, 0, 2, true) == RosterFree::Destroy);
    Check("rescue: no room", OnRosterFree(true, 0, 0, false) == RosterFree::Destroy);
    static RescuedRosters r;
    Check("rescue: add", r.Add(0x3980) && r.Add(0x3700) && !r.Add(0x3980) && !r.Add(0) && r.count() == 2);
    uintptr_t out[4] = {};
    Check("rescue: none ended yet", r.TakeEnded([](uintptr_t) { return false; }, out, 4) == 0 && r.count() == 2);
    Check("rescue: the ended one let go",
          r.TakeEnded([](uintptr_t x) { return x == 0x3980; }, out, 4) == 1 && out[0] == 0x3980 &&
              r.count() == 1 && r.Has(0x3700) && !r.Has(0x3980));
    for (uintptr_t x = 1; x <= RescuedRosters::kSize; ++x) r.Add(0x10000 + x);
    Check("rescue: full", !r.Room() && r.count() == RescuedRosters::kSize);
}

// Never in view (src/game/SpawnView.h, 2026-12-18): the verdict, the person's spots, the wait.
void TestNeverInView() {
    namespace sv = tsv::spawnview;
    const float eye[3] = {0.0f, 0.0f, 170.0f};
    const float yaw = 0.0f;  // looking along +X
    sv::Rule r;
    const float ahead[3] = {5000.0f, 0.0f, 0.0f};          // 50 m straight ahead
    const float side80[3] = {868.0f, 4924.0f, 0.0f};        // 50 m, 80 deg left
    const float side110[3] = {-1710.0f, 4698.0f, 0.0f};     // 50 m, 110 deg left
    const float behind[3] = {-5000.0f, 10.0f, 0.0f};        // 50 m behind
    const float close5[3] = {-500.0f, 0.0f, 0.0f};          // 5 m behind
    Check("view: off gaze ahead 0", std::fabs(sv::OffGazeDeg(ahead, eye, yaw)) < 0.5f);
    Check("view: off gaze 110", std::fabs(sv::OffGazeDeg(side110, eye, yaw) - 110.0f) < 0.5f);
    const float at10[3] = {985.0f, 174.0f, 0.0f};
    Check("view: off gaze wraps (yaw 350 deg, a spot at 10 deg is 20 off)",
          std::fabs(sv::OffGazeDeg(at10, eye, -0.1745329f) - 20.0f) < 0.5f);
    Check("view: ahead is in view", sv::Judge(ahead, true, eye, yaw, r) == sv::Seen::InView);
    Check("view: 80 deg is in the headset's view (100 each side)", sv::Judge(side80, true, eye, yaw, r) == sv::Seen::InView);
    Check("view: 110 deg is out of view", sv::Judge(side110, true, eye, yaw, r) == sv::Seen::OutOfView);
    Check("view: behind is out of view", sv::Judge(behind, true, eye, yaw, r) == sv::Seen::OutOfView);
    Check("view: 5 m behind is too near", sv::Judge(close5, true, eye, yaw, r) == sv::Seen::TooNear);
    Check("view: the game's groups have no nearest", sv::Judge(close5, true, eye, yaw, r, -1, 0.0f) == sv::Seen::OutOfView);
    Check("view: ahead, the world between: behind the world", sv::Judge(ahead, true, eye, yaw, r, 1) == sv::Seen::Behind);
    Check("view: ahead, a clear ray: in view", sv::Judge(ahead, true, eye, yaw, r, 0) == sv::Seen::InView);
    sv::Rule noLos = r;
    noLos.los = false;
    Check("view: view_los off: the world between does not hide", sv::Judge(ahead, true, eye, yaw, noLos, 1) == sv::Seen::InView &&
                                                                    !sv::WantsRay(sv::Seen::InView, noLos));
    Check("view: a ray is wanted only in view", sv::WantsRay(sv::Seen::InView, r) && !sv::WantsRay(sv::Seen::OutOfView, r));
    Check("view: the gaze not known: allowed, not hidden", sv::Judge(ahead, false, eye, yaw, r) == sv::Seen::NoView &&
                                                              sv::Allowed(sv::Seen::NoView) && !sv::Hidden(sv::Seen::NoView));
    sv::Rule off;
    off.halfDeg = 0.0f;
    Check("view: view off", sv::Judge(ahead, true, eye, yaw, off) == sv::Seen::Off && sv::Allowed(sv::Seen::Off));
    Check("view: in view and too near are not allowed", !sv::Allowed(sv::Seen::InView) && !sv::Allowed(sv::Seen::TooNear));
    const float nanSpot[3] = {NAN, 0.0f, 0.0f};
    Check("view: not a place is never hidden", sv::Judge(nanSpot, true, eye, yaw, r) == sv::Seen::InView);
    bool named = true;
    for (int i = 0; i < sv::kSeens; ++i) named = named && std::strcmp(sv::SeenName(static_cast<sv::Seen>(i)), "?") != 0;
    Check("view: every verdict has a name", named);
    // The ray's hit: the world between only farther than 2 m from the spot's head.
    const float to[3] = {5000.0f, 0.0f, 170.0f};
    const float wall[3] = {2500.0f, 0.0f, 170.0f}, ground[3] = {4950.0f, 0.0f, 100.0f};
    Check("view: a hit half way covers", sv::CoverOf(true, wall, to) == 1);
    Check("view: a hit at the spot's own ground does not", sv::CoverOf(true, ground, to) == 0 && sv::CoverOf(false, wall, to) == 0);
    // The spots round a donor: 24, nearest the donor first, all within 4.5 m of it.
    float spots[sv::kMostCandidates][3];
    const float donor[3] = {5000.0f, 0.0f, 100.0f}, jin[3] = {0.0f, 0.0f, 0.0f};
    const int n = sv::Candidates(donor, jin, 0, spots, sv::kMostCandidates);
    bool within = n == 24;
    for (int i = 0; i < n; ++i) {
        const float d = std::hypot(spots[i][0] - donor[0], spots[i][1] - donor[1]);
        within = within && d >= 149.0f && d <= 451.0f && spots[i][2] == donor[2] + sv::kAboveCm;
    }
    Check("view: 24 spots round the donor, 1.5..4.5 m", within);
    Check("view: the first is away from Jin", spots[0][0] > donor[0] + 140.0f && std::fabs(spots[0][1]) < 1.0f);
    Check("view: the first ring is nearest", std::hypot(spots[7][0] - donor[0], spots[7][1] - donor[1]) < 151.0f &&
                                                 std::hypot(spots[8][0] - donor[0], spots[8][1] - donor[1]) > 299.0f);
    Check("view: no spots for no donor", sv::Candidates(nanSpot, jin, 0, spots, 24) == 0 &&
                                             sv::Candidates(donor, jin, 0, spots, 3) == 3);
    // A donor straight ahead at 50 m: every spot round it is in view; at 110 deg every spot is out.
    int inView = 0;
    for (int i = 0; i < n; ++i) inView += sv::Judge(spots[i], true, eye, yaw, r) == sv::Seen::InView ? 1 : 0;
    Check("view: a group straight ahead: no spot out of view", inView == n);
    const int m2 = sv::Candidates(side110, jin, 3, spots, sv::kMostCandidates);
    int out = 0;
    for (int i = 0; i < m2; ++i) out += sv::Judge(spots[i], true, eye, yaw, r) == sv::Seen::OutOfView ? 1 : 0;
    Check("view: a group at 110 deg: its spots out of view", out >= m2 - 4 && out > 0);
    // Who must hide: the hostile callers; not the clones, the Spirit Dog or the yard.
    Check("view: hostile callers hide", MustHide(Caller::Fortress, Faction::Mongol) && MustHide(Caller::Groups, Faction::Mongol) &&
                                            MustHide(Caller::Oni, Faction::Oni) && MustHide(Caller::Horde, Faction::Mongol) &&
                                            MustHide(Caller::Overrun, Faction::Mongol));
    Check("view: allies and the yard do not", !MustHide(Caller::Clones, Faction::Ally) &&
                                                  !MustHide(Caller::Spirit, Faction::Ally) &&
                                                  !MustHide(Caller::Yard, Faction::Mongol) &&
                                                  !MustHide(Caller::Groups, Faction::Ally));
    // The wait: a member waiting for a hidden spot keeps its time to appear, plus at most 45 s.
    Check("view: the wait step", sv::WaitStep(0, 5000) == 0 && sv::WaitStep(5000, 5250) == 250 &&
                                     sv::WaitStep(5000, 9000) == 1000 && sv::WaitStep(5000, 4000) == 0);
    Member w = Made(0x1700, 0x2000, Caller::Fortress, Faction::Mongol, 10000);
    w.ask = Ask::ViewWait;
    w.viewWaitMs = 20000;
    Look none;
    Check("view: waiting for a hidden spot is not never-appeared at 12 s",
          Step(w, none, 10000 + kAppearMs) == Event::None && WantsPerson(w.ask));
    Check("view: ... but at 12 + 20 s it is", Step(w, none, 10000 + kAppearMs + 20000) == Event::NeverAppeared);
    w.viewWaitMs = 900000;
    Check("view: the wait counts at most 45 s", !AppearDue(w, 10000 + kAppearMs + sv::kMostWaitMs - 1) &&
                                                    AppearDue(w, 10000 + kAppearMs + sv::kMostWaitMs));
    Check("view: its never reason says the view", std::strstr(NeverReason(w), "view") != nullptr);
    // The road search steered: the whole chord (0.5 rad each side) out of the view.
    bool steered = true;
    for (int turn = 0; turn < 6; ++turn) {
        for (float gaze : {0.0f, 1.0f, -2.5f, 3.1f}) {
            const float h = sv::SteerHeading(gaze, turn, 100.0f);
            for (float edge : {-sv::kRoadChordHalfRad, 0.0f, sv::kRoadChordHalfRad}) {
                const float off = std::fabs(sv::WrapRad(h + edge - gaze)) * 57.2957795f;
                steered = steered && off > 100.0f;
            }
        }
    }
    Check("view: the steered road chord is out of a 100 deg view", steered);
    Check("view: steered by turns: behind, then each side", std::fabs(sv::WrapRad(sv::SteerHeading(0.0f, 0, 100.0f))) > 3.1f &&
                                                                sv::SteerHeading(0.0f, 1, 100.0f) > 0.0f &&
                                                                sv::SteerHeading(0.0f, 2, 100.0f) < 0.0f);
}

int main() {
    TestNeverInView();
    TestPerson();
    TestWeakLists();
    TestRosterRescue();
    TestRosterSlots();
    TestSaveArrays();
    TestFactions();
    TestAlly();
    TestPolicy();
    TestBudget();
    TestAdmit();
    TestSteps();
    TestRegistry();
    TestInbox();
    TestDeaths();
    TestWatch();
    TestOniSettings();
    TestOniClaim();
    TestOniPlan();
    TestOniBooks();
    TestOniCadence();
    TestOniRules();
    TestOniFill();
    TestShipped();
    std::printf("spawn_system_selftest: %d checks, %d failed\n", g_checks, g_failures);
    return g_failures ? 1 : 0;
}
