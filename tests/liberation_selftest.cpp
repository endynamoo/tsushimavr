// Offline checks for 0.2b liberation (src/game/Liberation.h): liberation.txt's words, the kinds,
// regions, the clearing rules, the region's village, the book's reset and file names, where a
// load's book comes from, the debounce and the log's rate limit.
//   build\bin\liberation_selftest.exe

#include <cstdio>
#include <string>
#include <vector>

#include "game/Liberation.h"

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

using namespace tsv::liberation;
using tsv::territory::Book;

Place At(uint64_t id, Kind k, float xm, float ym, State s = State::Occupied) {
    Place p;
    p.id = id;
    p.kind = k;
    p.x = xm * 100.0f;
    p.y = ym * 100.0f;
    p.state = s;
    return p;
}

void TestParse() {
    int bad = -1;
    Settings s = Parse("", false, &bad);
    Check("no file: off", !s.on && bad == 0);
    s = Parse("", true, &bad);
    Check("empty file: on, defaults", s.on && s.repopulate && !s.villagers && s.clearM == 120.0f && bad == 0);
    s = Parse("on\nclear 200 leave 50 # comment villagers\nNO_REPOPULATE villagers town 9999 region x\n", true, &bad);
    Check("words", s.on && !s.repopulate && s.villagers && s.clearM == 200.0f);
    Check("leave never under clear", s.leaveM == 200.0f);
    Check("town clamped", s.townM == 2000.0f);
    Check("a bad number counted", bad == 2);  // "x" for region, then "x" as a word
    s = Parse("off", true, &bad);
    Check("off", !s.on);
    Check("describe off", Describe(s) == "off");
    s = Parse("", true);
    Check("people: the defaults", s.peopleFreed == 50 && s.peopleRestored == 75 && s.roadsM == 400.0f && s.roadGroups == 1);
    Check("people: described", Describe(s).find("get their own people back (50% when Freed, 75% when Restored, then all) and "
                                                "friendly travellers within 400 m (1 group(s) a pool)") != std::string::npos);
    s = Parse("people_freed 30 people_restored 60 roads 600 road_groups 2", true, &bad);
    Check("people: the words", s.peopleFreed == 30 && s.peopleRestored == 60 && s.roadsM == 600.0f && s.roadGroups == 2 && bad == 0);
    s = Parse("people_freed 90", true, &bad);
    Check("people: restored is never fewer than freed", s.peopleFreed == 90 && s.peopleRestored == 90 && bad == 0);
    s = Parse("no_roads", true, &bad);
    Check("people: no_roads", s.roadsM == 0.0f && bad == 0 && Describe(s).find("no friendly travellers") != std::string::npos);
    s = Parse("no_repopulate", true, &bad);
    Check("people: no_repopulate says so", Describe(s).find("stay empty (no_repopulate)") != std::string::npos);
    s = Settings{};
    Check("describe on", Describe(Parse("", true)).find("clear 120 m") != std::string::npos);
}

void TestKinds() {
    Kind k = Kind::Other;
    Check("farmstead is a camp", KindOf(kFarmstead, &k) && k == Kind::Camp);
    Check("warcamp is a camp", KindOf(kWarcamp, &k) && k == Kind::Camp);
    Check("roadblock is a camp", KindOf(kRoadblock, &k) && k == Kind::Camp);
    Check("town is a village", KindOf(kTown, &k) && k == Kind::Village);
    Check("major hub is a village", KindOf(kMajorHub, &k) && k == Kind::Village);
    Check("castle is a fortress", KindOf(kCastle, &k) && k == Kind::Fortress);
    Check("a shrine is not a territory", !KindOf(7, &k));
    Check("held by Jin", HeldByJin(State::Freed) && HeldByJin(State::Raided) && !HeldByJin(State::Lost));
    Check("Mongol held", MongolHeld(State::Lost) && MongolHeld(State::Clearing) && !MongolHeld(State::Freed));
}

void TestRegions() {
    std::vector<Place> p = {At(50, Kind::Village, 0, 0), At(10, Kind::Village, 5000, 0),
                            At(1, Kind::Camp, 300, 0), At(2, Kind::Camp, 4500, 100),
                            At(3, Kind::Fortress, 2600, 0), At(4, Kind::Camp, 20000, 0)};
    AssignRegions(&p, 1500.0f);
    Check("villages by id: 10 is region 0", p[1].region == 0 && p[0].region == 1);
    Check("camp near village 50", p[2].region == 1);
    Check("camp near village 10", p[3].region == 0);
    Check("fortress out of reach of both", p[4].region == -1);
    Check("far camp in no region", p[5].region == -1);
    const auto n = RegionCamps(p);
    Check("region counts", n.at(0) == 1 && n.at(1) == 1 && n.size() == 2);
}

void TestDecide() {
    Settings st = Parse("", true);
    Watch w;
    Obs o;
    // A load's baseline: a mission already complete is not a liberation.
    o.distM = 50;
    o.mission = 4;
    o.occupied = 0;
    Check("baseline: no event", Decide(State::Occupied, false, o, w, st, 1000).act == Act::None);

    // A fight: Mongols seen, then one falls -> clearing.
    w = Watch{};
    o = Obs{};
    o.distM = 300;
    o.mission = 2;
    o.occupied = 1;
    o.alive = 5;
    Check("far: nothing", Decide(State::Occupied, false, o, w, st, 1000).act == Act::None);
    Check("far: not counted", w.maxAlive == 0);
    o.distM = 100;
    Check("near: counted, no fight yet", Decide(State::Occupied, false, o, w, st, 2000).act == Act::None && w.maxAlive == 5);
    o.alive = 4;
    Step s = Decide(State::Occupied, false, o, w, st, 3000);
    Check("a kill -> clearing", s.act == Act::Clear);
    // All down -> freed after 3 s.
    o.alive = 0;
    Check("down: waits", Decide(State::Clearing, false, o, w, st, 4000).act == Act::None);
    Check("down 2 s: waits", Decide(State::Clearing, false, o, w, st, 6000).act == Act::None);
    s = Decide(State::Clearing, false, o, w, st, 7000);
    Check("down 3 s -> freed", s.act == Act::Free && std::string(s.why) == "its garrison is dead");
    // One gets up again (a refill) before the 3 s: the wait starts over.
    w.emptySince = 0;
    o.alive = 0;
    Decide(State::Clearing, false, o, w, st, 10000);
    o.alive = 1;
    Decide(State::Clearing, false, o, w, st, 11000);
    o.alive = 0;
    Check("a refill restarts the wait", Decide(State::Clearing, false, o, w, st, 13500).act == Act::None);

    // The game's own liberation while Jin is about.
    w = Watch{};
    o = Obs{};
    o.distM = 150;
    o.mission = 3;
    o.occupied = 1;
    Decide(State::Clearing, false, o, w, st, 1000);
    o.mission = 4;
    o.occupied = 0;
    s = Decide(State::Clearing, false, o, w, st, 2000);
    Check("the game's liberation -> freed", s.act == Act::Free && std::string(s.why) == "the game's liberation");
    // ... but not far away (fortress.txt reoccupy and the like flip far camps).
    w = Watch{};
    o.distM = 5000;
    o.mission = 2;
    o.occupied = 1;
    Decide(State::Occupied, false, o, w, st, 1000);
    o.mission = 4;
    o.occupied = 0;
    Check("far liberation ignored", Decide(State::Occupied, false, o, w, st, 2000).act == Act::None);

    // Riding off mid-fight.
    w = Watch{};
    o = Obs{};
    o.distM = 100;
    o.mission = 2;
    o.alive = 3;
    Decide(State::Clearing, false, o, w, st, 1000);
    o.distM = 401;
    s = Decide(State::Clearing, false, o, w, st, 2000);
    Check("rode off -> occupied", s.act == Act::Abandon && w.maxAlive == 0);

    // A village held by its region: its own dead garrison does not free it.
    w = Watch{};
    o = Obs{};
    o.distM = 50;
    o.alive = 2;
    Decide(State::Clearing, true, o, w, st, 1000);
    o.alive = 0;
    Decide(State::Clearing, true, o, w, st, 2000);
    Check("region village: no garrison rule", Decide(State::Clearing, true, o, w, st, 9000).act == Act::None);

    // The mission turning active with a garrison seen near -> clearing.
    w = Watch{};
    o = Obs{};
    o.distM = 60;
    o.mission = 2;
    o.alive = 4;
    Decide(State::Occupied, false, o, w, st, 1000);
    o.mission = 3;
    s = Decide(State::Occupied, false, o, w, st, 2000);
    Check("mission active -> clearing", s.act == Act::Clear);
    // Freed: nothing more (raids are 0.2c's).
    Check("freed: no act", Decide(State::Freed, false, o, w, st, 3000).act == Act::None);
}

void TestVillages() {
    std::vector<Place> p = {At(100, Kind::Village, 0, 0), At(1, Kind::Camp, 100, 0, State::Freed),
                            At(2, Kind::Camp, 200, 0, State::Occupied), At(200, Kind::Village, 9000, 0),
                            At(3, Kind::Fortress, 9100, 0, State::Freed), At(300, Kind::Village, 30000, 0)};
    AssignRegions(&p, 1500.0f);
    Check("one camp left: none", VillagesToFree(p).empty() == false && VillagesToFree(p).size() == 1);
    std::map<uint64_t, int> counts;
    const auto v = VillagesToFree(p, &counts);
    Check("the village with every camp freed", v.size() == 1 && v[0] == 200 && counts[200] == 1);
    p[2].state = State::Freed;
    Check("both now", VillagesToFree(p).size() == 2);
    p[2].state = State::Lost;
    Check("a lost camp holds its village", VillagesToFree(p).size() == 1);
    p[0].state = State::Freed;
    p[2].state = State::Freed;
    Check("a freed village is not freed again", VillagesToFree(p).size() == 1);
    Check("a village with no camps is not freed by the rule", VillagesToFree({At(9, Kind::Village, 0, 0)}).empty());
}

void TestBookFiles() {
    Book b;
    tsv::territory::Place a = At(7, Kind::Camp, 0, 0);
    b.Know(a);
    b.Know(At(8, Kind::Village, 0, 0));
    b.Move(7, State::Freed, "test", 5);
    b.Load(ResetText(b.Snapshot()));
    Check("reset: all occupied", b.Count(State::Occupied) == 2 && b.Count(State::Freed) == 0);
    tsv::territory::Place got;
    Check("reset: counts zeroed", b.Get(7, &got) && got.timesFreed == 0);
    b.Move(8, State::Freed, "test", 9);
    const std::string saved = b.Save();
    b.Load(ResetText(b.Snapshot()));
    b.Load(saved);
    Check("reset then the slot's file", b.Count(State::Freed) == 1 && b.Get(8, &got) && got.state == State::Freed);

    Check("stem", SlotStem("manual_0001.sav") == "manual_0001");
    Check("stem upper", SlotStem("AUTO.SAV") == "AUTO");
    Check("stem odd chars", SlotStem("..\\x y.sav") == "___x_y");
    Check("stem empty", SlotStem("").empty());
}

void TestSource() {
    Check("slot read -> its file", ChooseSource(true, true, false) == Source::SlotFile);
    Check("slot read first -> its file", ChooseSource(true, true, true) == Source::SlotFile);
    Check("first load, no read -> fresh", ChooseSource(true, false, true) == Source::Fresh);
    Check("fast travel -> keep", ChooseSource(true, false, false) == Source::Keep);
    Check("no feed, first -> current", ChooseSource(false, false, true) == Source::Current);
    Check("no feed, later -> keep", ChooseSource(false, true, false) == Source::Keep);
    // The title reads the last save's slot; "Continue" reads one again (every bout), a new game none
    // (bout 254): its book is not the last save's.
    Check("title, then a new game -> fresh", ChooseSource(true, false, false, true) == Source::Fresh);
    Check("title, then Continue -> its file", ChooseSource(true, true, false, true) == Source::SlotFile);
    Check("no feed: the title says nothing", ChooseSource(false, false, false, true) == Source::Keep);
}

void TestDebounceAndLimit() {
    Debounce d;
    Check("clean", !d.Due(100, 2000));
    d.Mark(1000);
    Check("not yet", !d.Due(2500, 2000));
    d.Mark(2000);
    Check("moved on by a change", !d.Due(3500, 2000));
    Check("due", d.Due(4000, 2000));
    d.Done();
    Check("done", !d.Due(9000, 2000));
    RateLimit r;
    Check("first", r.Allow(1, 0, 2000));
    Check("too soon", !r.Allow(1, 1000, 2000));
    Check("another key", r.Allow(2, 1000, 2000));
    Check("later", r.Allow(1, 2000, 2000));
    std::vector<Place> p = {At(1, Kind::Camp, 0, 0, State::Freed), At(2, Kind::Camp, 0, 0)};
    Check("tally", Tally(p) == "1 occupied, 0 clearing, 1 freed, 0 raided, 0 lost");
}

// docs/MACRO-LOOP.md 2.2: the garrison by mission, else by distance.
void TestGarrisonCount() {
    int bad = -1;
    Settings s = Parse("", true, &bad);
    Check("garrison: by mission by default, rewards on", !s.byDistance && s.rewards && s.swiftS == 90.0f);
    s = Parse("by_distance no_rewards swift 5000", true, &bad);
    Check("garrison: the words", s.byDistance && !s.rewards && s.swiftS == 600.0f && bad == 0);
    Check("garrison: describe", Describe(Parse("", true)).find("the garrison counted by mission") != std::string::npos &&
                                    Describe(Parse("by_distance", true)).find("by distance (by_distance)") != std::string::npos);
    // CountBy(byDistanceWord, ready, complete, missionRosters, seenByMission)
    Check("count: its mission's rosters stand", CountBy(false, true, true, 3, false) == Count::ByMission);
    Check("count: standing even in an incomplete reading", CountBy(false, true, false, 2, true) == Count::ByMission);
    Check("count: seen, now none: all down", CountBy(false, true, true, 0, true) == Count::MissionDead);
    Check("count: never seen: by distance", CountBy(false, true, true, 0, false) == Count::ByDistance);
    Check("count: incomplete, seen before: not counted", CountBy(false, true, false, 0, true) == Count::Unknown);
    Check("count: incomplete, never seen: by distance", CountBy(false, true, false, 0, false) == Count::ByDistance);
    Check("count: not ready: by distance", CountBy(false, false, false, 0, true) == Count::ByDistance);
    Check("count: by_distance wins", CountBy(true, true, true, 5, true) == Count::ByDistance);
    Check("count: names", std::string(CountName(Count::ByMission)) == "by mission" &&
                              std::string(CountName(Count::ByDistance)) == "by distance");

    // An unknown count (-1) neither frees nor resets the empty clock.
    Settings st = Parse("", true);
    Watch w;
    Obs o;
    o.distM = 50;
    o.alive = 4;
    Decide(State::Clearing, false, o, w, st, 1000);
    o.alive = 0;
    Decide(State::Clearing, false, o, w, st, 2000);
    o.alive = -1;
    Check("count: unknown keeps the clock", Decide(State::Clearing, false, o, w, st, 4000).act == Act::None &&
                                                w.emptySince == 2000);
    o.alive = 0;
    Check("count: then it falls", Decide(State::Clearing, false, o, w, st, 5100).act == Act::Free);
}

// MACRO-LOOP.md 1.2: Unseen, Swift, Unbroken, Warband.
void TestVerdicts() {
    Attempt a;
    Check("verdict: no stint, nothing judged", !Judge(a, 1000, 90).judged && Judge(a, 1000, 90).Count() == 0);
    BeginStint(a, 1000);
    NoteAlarm(a, 1, 2000);
    Verdict v = Judge(a, 60000, 90);
    Check("verdict: a quiet fall is Unseen and Unbroken, not Swift", v.judged && v.unseen && !v.swift && v.unbroken &&
                                                                       !v.warband);
    Check("verdict: the text", VerdictText(v) == "Unseen, Unbroken");
    Check("verdict: the banner", FallBanner("Farmstead", v) == "Farmstead freed: Unseen, Unbroken");
    NoteAlarm(a, 2, 10000);
    NoteAlarm(a, 3, 20000);
    Check("verdict: the first alarm kept", a.alarmedMs == 10000 && a.maxAlarm == 3);
    v = Judge(a, 99000, 90);
    Check("verdict: loud and quick: Swift, not Unseen", !v.unseen && v.swift && v.unbroken);
    v = Judge(a, 100001, 90);
    Check("verdict: loud and slow: neither", !v.unseen && !v.swift);
    a.reliefArrived = true;
    Check("verdict: relief arrived first: not Swift", !Judge(a, 20000, 90).swift);
    // A death: not Unbroken for the rest of the session, a new stint keeps it.
    a.deaths = 1;
    BeginStint(a, 200000);
    Check("verdict: a stint starts clean", a.maxAlarm == -1 && !a.alarmedMs && !a.reliefArrived && !a.spotted && a.deaths == 1);
    NoteAlarm(a, 0, 200500);
    v = Judge(a, 260000, 90);
    Check("verdict: died there before: not Unbroken", v.unseen && !v.unbroken);
    Check("verdict: the banner without Unbroken", FallBanner("Roadblock", v) == "Roadblock freed: Unseen");
    // Unseen needs a reading: no alarm ever read is not Unseen. SPOTTED loses it.
    Attempt b;
    BeginStint(b, 5);
    Check("verdict: no alarm read, not Unseen", !Judge(b, 10, 90).unseen);
    NoteAlarm(b, 1, 6);
    b.spotted = true;
    Check("verdict: SPOTTED, not Unseen", !Judge(b, 10, 90).unseen);
    NoteAlarm(b, 7, 7);
    Check("verdict: an alarm out of range ignored", b.maxAlarm == 1);
    // Warband: followers came and none was lost.
    b.party = 2;
    Check("verdict: Warband", Judge(b, 10, 90).warband);
    b.followersLost = 1;
    Check("verdict: a follower lost: no Warband", !Judge(b, 10, 90).warband);
    Check("verdict: none earned", FallBanner("Town", Verdict{}) == "Town freed" && VerdictText(Verdict{}).empty());
}

}  // namespace

int main() {
    TestParse();
    TestKinds();
    TestGarrisonCount();
    TestVerdicts();
    TestRegions();
    TestDecide();
    TestVillages();
    TestBookFiles();
    TestSource();
    TestDebounceAndLimit();
    std::printf("liberation_selftest: %d checks, %d failures\n", g_checks, g_failures);
    return g_failures == 0 ? 0 : 1;
}
