// Offline checks for the fortress loop (src/game/Fortress.h): fortress.txt, the location kinds,
// the tracker's events, the counter-attack's steps, and re-occupation: which fortresses may be
// put back (the kind and mission-kind filter), the retake state machine and the record that
// `restore` reads.
//
//   build\bin\fortress_selftest.exe

#include <cstdio>
#include <string>
#include <vector>

#include "game/Fortress.h"

using namespace tsv::fortress;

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

View Fort(uint64_t key, int32_t occupied, int32_t state, float distM, int alive = 0, int alarm = -1) {
    View v;
    v.key = key;
    v.kind = kWarcamp;
    v.occupied = occupied;
    v.state = state;
    v.distM = distM;
    v.alive = alive;
    v.total = alive;
    v.alarm = alarm;
    return v;
}

int Count(const std::vector<Event>& events, EventKind kind) {
    int n = 0;
    for (const Event& e : events) n += e.kind == kind ? 1 : 0;
    return n;
}

const Event* First(const std::vector<Event>& events, EventKind kind) {
    for (const Event& e : events) {
        if (e.kind == kind) return &e;
    }
    return nullptr;
}

void TestKinds() {
    Check("kinds: 0 is Town", std::string(KindName(0)) == "Town");
    Check("kinds: 3 is Farmstead", std::string(KindName(3)) == "Farmstead");
    Check("kinds: 4 is Roadblock", std::string(KindName(4)) == "Roadblock");
    Check("kinds: 5 is Warcamp", std::string(KindName(5)) == "Warcamp");
    Check("kinds: 25 is Castle", std::string(KindName(25)) == "Castle");
    Check("kinds: 11 is FoxShrine", std::string(KindName(11)) == "FoxShrine");
    Check("kinds: 42 is Quaternary", std::string(KindName(42)) == "Quaternary");
    Check("kinds: 47 is the last", std::string(KindName(47)) == "GoldPathEnd");
    Check("kinds: out of range", std::string(KindName(48)) == "?" && std::string(KindName(-1)) == "?");
    Check("kinds: the default forts", DefaultFortKind(0) && DefaultFortKind(3) && DefaultFortKind(4) &&
                                          DefaultFortKind(5) && DefaultFortKind(25));
    Check("kinds: a fox den is no fort", !DefaultFortKind(11) && !DefaultFortKind(42));
    Check("alarm: names", std::string(AlarmName(2)) == "ALARMED" && std::string(AlarmName(-1)) == "none");
    Check("alarm: 2 and 3 are alarmed", Alarmed(2) && Alarmed(3) && !Alarmed(1) && !Alarmed(-1));
}

void TestParse() {
    Settings s = Parse("", false);
    Check("parse: no file is off", !s.on);
    s = Parse("", true);
    Check("parse: an empty file is on", s.on);
    Check("parse: an empty file is a probe", s.probe && !s.Sends());
    Check("parse: the defaults", s.radiusM == 300.0f && s.campM == 80.0f && s.holdM == 150.0f &&
                                     s.delayMs == 45000 && s.gapMs == 30000 && s.waves == 2 &&
                                     s.size == 4 && s.alarm && !s.freed);
    s = Parse("probe\n", true);
    Check("parse: probe", s.on && s.probe && !s.Sends());
    Check("parse: camps is off by default", !s.camps);
    int campsBad = -1;
    s = Parse("probe reoccupy camps\n", true, &campsBad);
    Check("parse: camps (read only, keeps probe)", s.camps && s.probe && !s.Reoccupies() && campsBad == 0);
    s = Parse("camps\n", true);
    Check("parse: camps alone stays a probe", s.camps && s.probe && !s.Sends());
    Check("describe: camps", Describe(s).find("camps: the camp catalogue") != std::string::npos);
    s = Parse("counter", true);
    Check("parse: counter sends", s.counter && !s.probe && s.Sends());
    s = Parse("COUNTER probe", true);
    Check("parse: probe wins over counter", s.counter && s.probe && !s.Sends());
    s = Parse("counter\noff\n", true);
    Check("parse: off", !s.on);
    s = Parse("counter delay 10 gap 20 waves 3 size 6 radius 500 camp 60 hold 100 freed no_alarm", true);
    Check("parse: numbers", s.delayMs == 10000 && s.gapMs == 20000 && s.waves == 3 && s.size == 6 &&
                                s.radiusM == 500.0f && s.campM == 60.0f && s.holdM == 100.0f);
    Check("parse: freed and no_alarm", s.freed && !s.alarm);
    s = Parse("waves 99 size 0 delay 9999 radius 1", true);
    Check("parse: clamped", s.waves == 5 && s.size == 1 && s.delayMs == 600000 && s.radiusM == 50.0f);
    int bad = 0;
    s = Parse("counter banana # a comment with words\nsize=3", true, &bad);
    Check("parse: unknown words counted", bad == 1);
    Check("parse: comments and '='", s.size == 3 && s.counter);
    s = Parse("kinds 5 4\ncounter", true);
    Check("parse: kinds", s.kinds.size() == 2 && s.IsFort(5) && s.IsFort(4) && !s.IsFort(3));
    Check("parse: kinds end at a word", s.counter);
    s = Parse("kinds 99", true, &bad);
    Check("parse: a kind out of range", s.kinds.empty() && bad == 1);
    s = Parse("\xEF\xBB\xBFprobe", true, &bad);
    Check("parse: a UTF-8 mark", s.probe && bad == 0);
    s = Parse("delay", true, &bad);
    Check("parse: a word with no number", s.delayMs == 45000 && bad == 0);
    Check("parse: describe", Describe(Parse("counter", true)).find("COUNTER-ATTACKS for real") != std::string::npos);
    Check("parse: describe probe", Describe(Parse("", true)).find("probe (log only)") != std::string::npos);
}

void TestLiberation() {
    Check("liberation: occupied to free", Liberation(Fort(1, 1, 3, 0), Fort(1, 0, 4, 0)));
    Check("liberation: the mission completes", Liberation(Fort(1, 1, 2, 0), Fort(1, 1, 4, 0)));
    Check("liberation: free stays free", !Liberation(Fort(1, 0, 4, 0), Fort(1, 0, 4, 0)));
    Check("liberation: unavailable to complete is not seen", !Liberation(Fort(1, 1, 0, 0), Fort(1, 1, 4, 0)));
    Check("liberation: none to free is not one", !Liberation(Fort(1, -1, -1, 0), Fort(1, 0, 4, 0)));
    Check("reoccupation", Reoccupation(Fort(1, 0, 4, 0), Fort(1, 1, 2, 0)));
    Check("reoccupation: not from none", !Reoccupation(Fort(1, -1, 4, 0), Fort(1, 1, 2, 0)));
    const float a[3] = {0.0f, 0.0f, 0.0f}, b[3] = {300.0f, 400.0f, 9999.0f};
    Check("flat meters ignore height", FlatMeters(a, b) == 5.0f);
    Check("a line names the kind", Line(Fort(0x10, 1, 2, 12.0f, 5, 2)).find("Warcamp") == 0);
    Check("a line says occupied and alarmed", Line(Fort(0x10, 1, 2, 12.0f, 5, 2)).find("OCCUPIED") != std::string::npos &&
                                                  Line(Fort(0x10, 1, 2, 12.0f, 5, 2)).find("ALARMED") != std::string::npos);
}

void TestCounter() {
    Settings s = Parse("counter delay 10 gap 5 waves 2 hold 100", true);
    Counter c;
    Check("counter: idle does nothing", NextStep(c, 1000, 10.0f, 0, s) == Step::None);
    c.Start(0);
    Check("counter: not before the delay", NextStep(c, 9999, 10.0f, 0, s) == Step::None);
    Check("counter: the first wave", NextStep(c, 10000, 10.0f, 0, s) == Step::Wave && c.sent == 1);
    Check("counter: not twice", NextStep(c, 10001, 10.0f, 4, s) == Step::None);
    Check("counter: the second after the gap", NextStep(c, 15000, 10.0f, 4, s) == Step::Wave && c.sent == 2);
    Check("counter: no third", NextStep(c, 30000, 10.0f, 4, s) == Step::None);
    Check("counter: not held while they stand", NextStep(c, 40000, 10.0f, 1, s) == Step::None);
    Check("counter: held when beaten", NextStep(c, 40000, 10.0f, 0, s) == Step::Held && c.held && !c.active);
    Check("counter: done after held", NextStep(c, 50000, 10.0f, 0, s) == Step::None);

    Counter d;
    d.Start(0);
    Check("counter: away before the first wave waits", NextStep(d, 10000, 500.0f, 0, s) == Step::None);
    Check("counter: away long before any wave is not lost", NextStep(d, 200000, 500.0f, 0, s) == Step::None && d.active);
    Check("counter: back, the wave comes", NextStep(d, 200001, 50.0f, 0, s) == Step::Wave);
    Check("counter: away under attack", NextStep(d, 210000, 500.0f, 3, s) == Step::None);
    Check("counter: not lost before a minute", NextStep(d, 269999, 500.0f, 3, s) == Step::None);
    Check("counter: lost after a minute away", NextStep(d, 270000, 500.0f, 3, s) == Step::Lost && d.lost && !d.active);

    Counter e;
    e.Start(0);
    NextStep(e, 10000, 10.0f, 0, s);
    NextStep(e, 20000, 500.0f, 3, s);  // away
    NextStep(e, 30000, 10.0f, 3, s);   // back: the away clock starts again
    Check("counter: coming back resets the away clock", NextStep(e, 85000, 500.0f, 3, s) == Step::None);
    Check("counter: step names", std::string(StepName(Step::Held)) == "HELD" && std::string(StepName(Step::Lost)) == "LOST");
}

void TestTracker() {
    Settings s = Parse("delay 10 gap 5 waves 1", true);
    Tracker t;
    std::vector<Event> ev = t.Update(0, {Fort(1, 1, 3, 50.0f, 6, 1), Fort(2, 0, 4, 200.0f)}, s);
    Check("tracker: two seen", Count(ev, EventKind::Seen) == 2 && ev.size() == 2);
    ev = t.Update(1000, {Fort(1, 1, 3, 50.0f, 6, 1), Fort(2, 0, 4, 200.0f)}, s);
    Check("tracker: nothing new", ev.empty());
    ev = t.Update(2000, {Fort(1, 1, 3, 50.0f, 4, 2), Fort(2, 0, 4, 200.0f)}, s);
    Check("tracker: alarm and garrison", Count(ev, EventKind::Alarm) == 1 && Count(ev, EventKind::Garrison) == 1);
    const Event* a = First(ev, EventKind::Alarm);
    Check("tracker: the alarm's change", a && a->from == 1 && a->to == 2);
    ev = t.Update(3000, {Fort(1, 0, 4, 50.0f, 0, 2), Fort(2, 0, 4, 200.0f)}, s);
    Check("tracker: liberated", Count(ev, EventKind::Liberated) == 1 && First(ev, EventKind::Liberated)->key == 1);
    Check("tracker: the counter-attack starts", t.forts[1].counter.active);
    Check("tracker: the free one has none", !t.forts[2].counter.active);
    ev = t.Update(12999, {Fort(1, 0, 4, 50.0f), Fort(2, 0, 4, 200.0f)}, s);
    Check("tracker: no wave before the delay", Count(ev, EventKind::Step) == 0);
    ev = t.Update(13000, {Fort(1, 0, 4, 50.0f), Fort(2, 0, 4, 200.0f)}, s);
    const Event* w = First(ev, EventKind::Step);
    Check("tracker: wave 1", w && w->step == Step::Wave && w->wave == 1 && w->key == 1);
    ev = t.Update(24000, {Fort(1, 0, 4, 50.0f, 0), Fort(2, 0, 4, 200.0f)}, s);
    w = First(ev, EventKind::Step);
    Check("tracker: held", w && w->step == Step::Held);
    ev = t.Update(25000, {Fort(2, 0, 4, 200.0f)}, s);
    Check("tracker: gone", Count(ev, EventKind::Gone) == 1 && First(ev, EventKind::Gone)->key == 1);
    ev = t.Update(26000, {Fort(2, 0, 4, 200.0f)}, s);
    Check("tracker: gone once", ev.empty());
    ev = t.Update(27000, {Fort(1, 1, 2, 60.0f, 3), Fort(2, 0, 4, 200.0f)}, s);
    Check("tracker: back in range, re-occupied while away", Count(ev, EventKind::Seen) == 1 &&
                                                               Count(ev, EventKind::Reoccupied) == 1);
    t.Reset();
    Check("tracker: reset", t.forts.empty());
}

void TestFreed() {
    Settings s = Parse("freed delay 0 waves 1", true);
    Tracker t;
    std::vector<Event> ev = t.Update(0, {Fort(7, 0, 4, 20.0f), Fort(8, 1, 2, 20.0f)}, s);
    Check("freed: a free fort counts as taken", t.forts[7].counter.active);
    Check("freed: an occupied one does not", !t.forts[8].counter.active);
    const Event* w = First(ev, EventKind::Step);
    Check("freed: delay 0 sends at once", w && w->step == Step::Wave && w->key == 7);
    Check("freed: logged only without counter", !s.Sends());
    ev = t.Update(20000, {Fort(7, 0, 4, 20.0f)}, s);
    Check("freed: then held", First(ev, EventKind::Step) && First(ev, EventKind::Step)->step == Step::Held);
    ev = t.Update(21000, {}, s);
    ev = t.Update(22000, {Fort(7, 0, 4, 20.0f)}, s);
    Check("freed: once a session", !t.forts[7].counter.active && Count(ev, EventKind::Step) == 0);
    Settings plain = Parse("", true);
    Tracker u;
    u.Update(0, {Fort(7, 0, 4, 20.0f)}, plain);
    Check("freed: off by default", !u.forts[7].counter.active);
}


// --- Re-occupation ---------------------------------------------------------------------------

TaskSlot Slot(uint64_t id, int32_t msnk, int32_t state, bool graphOk = true) {
    TaskSlot t;
    t.set = true;
    t.read = true;
    t.id = id;
    t.msnk = msnk;
    t.state = state;
    t.graphOk = graphOk;
    return t;
}

// A liberated warcamp: its liberation (Warcamp 20) Complete, its Ambient mission Active.
Candidate Camp(int32_t kind = kWarcamp, int32_t msnk = kMsnkWarcamp, int32_t occState = 4, int32_t occupied = 0) {
    Candidate c;
    c.key = 0x84D972C24C005495ull;
    c.kind = kind;
    c.occupied = occupied;
    c.occ = Slot(c.key, msnk, occState);
    c.notOcc = Slot(0x84D11B30B8539DD1ull, kMsnkAmbient, 3);
    return c;
}

void TestReoccupyParse() {
    Settings s = Parse("reoccupy", true);
    Check("reoccupy: on for real", s.reoccupy && !s.probe && s.Reoccupies() && !s.Repeats() && !s.Sends());
    s = Parse("reoccupy probe", true);
    Check("reoccupy: probe logs only", s.reoccupy && s.probe && !s.Reoccupies());
    s = Parse("", true);
    Check("reoccupy: not by default", !s.reoccupy && !s.Reoccupies() && !s.restore && !s.always);
    s = Parse("reoccupy always", true);
    Check("reoccupy: always repeats", s.Reoccupies() && s.Repeats());
    s = Parse("always", true);
    Check("reoccupy: always alone implies reoccupy", s.reoccupy && s.Repeats());
    Check("reoccupy: the defaults", s.againMs == 120000 && s.awayM == 200.0f);
    s = Parse("always again 30 away 100", true);
    Check("reoccupy: again and away", s.againMs == 30000 && s.awayM == 100.0f);
    s = Parse("always again 1 away 99999", true);
    Check("reoccupy: clamped", s.againMs == 10000 && s.awayM == 2000.0f);
    int bad = 0;
    s = Parse("reoccupy skip 0x84D972C24C005495 12 counter", true, &bad);
    Check("reoccupy: skip ids", s.skip.count(0x84D972C24C005495ull) && s.skip.count(12) && s.skip.size() == 2);
    Check("reoccupy: skip ends at a word", s.counter && bad == 0);
    s = Parse("skip 0xZZ", true, &bad);
    Check("reoccupy: a bad id", s.skip.empty() && bad == 1);
    s = Parse("reoccupy restore", true);
    Check("restore: wins over reoccupy", s.Restores() && !s.Reoccupies() && !s.Repeats());
    s = Parse("restore probe", true);
    Check("restore: probe logs only", s.restore && !s.Restores());
    s = Parse("counter", true);
    Check("lost: the counter-attack re-occupies a lost fortress", s.LostReoccupies());
    s = Parse("counter probe", true);
    Check("lost: not with probe", !s.LostReoccupies());
    Check("reoccupy: describe", Describe(Parse("reoccupy always", true)).find("RE-OCCUPY") != std::string::npos);
    Check("reoccupy: describe probe", Describe(Parse("reoccupy probe", true)).find("would re-occupy") != std::string::npos);
    Check("restore: describe", Describe(Parse("restore", true)).find("RESTORE") != std::string::npos);
}

void TestKindFilter() {
    const Settings s = Parse("reoccupy", true);
    Check("msnk: names", std::string(MissionKindName(0)) == "Gold" && std::string(MissionKindName(20)) == "Warcamp" &&
                             std::string(MissionKindName(23)) == "Ambient" && std::string(MissionKindName(99)) == "?");
    Check("msnk: the camps' own", CampMissionKind(kWarcamp) == 20 && CampMissionKind(kFarmstead) == 21 &&
                                      CampMissionKind(kRoadblock) == 22);
    Check("msnk: never towns, castles or activities", CampMissionKind(kTown) < 0 && CampMissionKind(kCastle) < 0 &&
                                                         CampMissionKind(11) < 0 && CampMissionKind(10) < 0);

    {
        // Bout 256: an Iki camp is never put back (its rules start the Iki expansion).
        Candidate iki = Camp();
        iki.key = iki.occ.id = 0xEFF2A071D554E8D8ull;  // m_rb_iki_NW_settlement
        Check("reoccupy: an Iki camp never", PlanReoccupy(iki, s).why == ReWhy::Iki && !PlanReoccupy(iki, s).occ);
    }
    RePlan p = PlanReoccupy(Camp(), s);
    Check("plan: a liberated warcamp", p.why == ReWhy::Reoccupy && p.occ && p.notOcc);
    Candidate c = Camp(kRoadblock, kMsnkRoadblock);
    c.notOcc = TaskSlot();
    p = PlanReoccupy(c, s);
    Check("plan: a roadblock without an Ambient mission", p.why == ReWhy::Reoccupy && p.occ && !p.notOcc);
    c = Camp(kRoadblock, kMsnkRoadblock);
    c.notOcc.state = 0;
    p = PlanReoccupy(c, s);
    Check("plan: an Unavailable Ambient mission is left", p.why == ReWhy::Reoccupy && p.occ && !p.notOcc);
    c = Camp(kFarmstead, kMsnkFarmstead);
    c.notOcc.state = 2;
    p = PlanReoccupy(c, s);
    Check("plan: an Available Ambient mission is lowered", p.why == ReWhy::Reoccupy && p.notOcc);

    // Activities: never, even when `kinds` names them.
    for (int32_t kind : {7, 10, 11, 12, 14, 30, 32, 42}) {
        p = PlanReoccupy(Camp(kind, 24), s);
        Check("plan: an activity is no fort", p.why == ReWhy::NotFort && !p.occ);
    }
    p = PlanReoccupy(Camp(11, 24), Parse("reoccupy kinds 11", true));
    Check("plan: a fox den named in kinds is still not a camp mission", p.why == ReWhy::StoryOrActivity && !p.occ);
    // Story and side tales: the towns' and castles' occupation missions.
    p = PlanReoccupy(Camp(kTown, kMsnkGold), s);
    Check("plan: a town's story mission", p.why == ReWhy::StoryOrActivity && !p.occ);
    p = PlanReoccupy(Camp(kTown, kMsnkSilver), s);
    Check("plan: a town's side tale", p.why == ReWhy::StoryOrActivity);
    p = PlanReoccupy(Camp(kCastle, 13), s);
    Check("plan: a castle's tale", p.why == ReWhy::StoryOrActivity);
    p = PlanReoccupy(Camp(kCastle, kMsnkWarcamp), s);
    Check("plan: a castle even with a camp mission", p.why == ReWhy::StoryOrActivity);
    p = PlanReoccupy(Camp(kWarcamp, kMsnkFarmstead), s);
    Check("plan: a mission of another camp kind", p.why == ReWhy::StoryOrActivity);
    p = PlanReoccupy(Camp(kWarcamp, -1), s);
    Check("plan: a mission kind not read", p.why == ReWhy::StoryOrActivity);

    // States.
    p = PlanReoccupy(Camp(kFarmstead, kMsnkFarmstead, 0, 0), s);
    Check("plan: free without its liberation", p.why == ReWhy::NeverLiberated && !p.occ);
    p = PlanReoccupy(Camp(kRoadblock, kMsnkRoadblock, 2, 1), s);
    Check("plan: occupied already", p.why == ReWhy::Occupied);
    p = PlanReoccupy(Camp(kRoadblock, kMsnkRoadblock, 3, 1), s);
    Check("plan: in play", p.why == ReWhy::Occupied);
    p = PlanReoccupy(Camp(kWarcamp, kMsnkWarcamp, 4, -9), s);
    Check("plan: the map not read", p.why == ReWhy::Unreadable);
    p = PlanReoccupy(Camp(kWarcamp, kMsnkWarcamp, 4, 1), s);
    Check("plan: Complete yet occupied on the map", p.why == ReWhy::Unreadable);
    p = PlanReoccupy(Camp(kWarcamp, kMsnkWarcamp, 7, 0), s);
    Check("plan: a state not understood", p.why == ReWhy::Unreadable);
    c = Camp();
    c.occ.read = false;
    Check("plan: not read", PlanReoccupy(c, s).why == ReWhy::Unreadable);
    c = Camp();
    c.occ = TaskSlot();
    Check("plan: no task", PlanReoccupy(c, s).why == ReWhy::NoTask);
    c = Camp();
    c.notOcc.msnk = kMsnkGold;
    Check("plan: a NotOccupied story mission", PlanReoccupy(c, s).why == ReWhy::OddAmbient);
    c = Camp();
    c.notOcc.read = false;
    Check("plan: a NotOccupied mission not read", PlanReoccupy(c, s).why == ReWhy::Unreadable);
    c = Camp();
    c.occ.graphOk = false;
    Check("plan: no runtime task", PlanReoccupy(c, s).why == ReWhy::NoGraphTask);
    c = Camp();
    c.notOcc.graphOk = false;
    p = PlanReoccupy(c, s);
    Check("plan: no runtime task for the Ambient one", p.why == ReWhy::NoGraphTask && !p.occ && !p.notOcc);
    c = Camp();
    c.shared = true;
    Check("plan: shared", PlanReoccupy(c, s).why == ReWhy::Shared);
    c = Camp();
    c.sameAsOther = true;
    Check("plan: the same task in two slots", PlanReoccupy(c, s).why == ReWhy::Shared);
    p = PlanReoccupy(Camp(), Parse("reoccupy skip 0x84D972C24C005495", true));
    Check("plan: skipped", p.why == ReWhy::Skipped && !p.occ);
    p = PlanReoccupy(Camp(), Parse("reoccupy kinds 4", true));
    Check("plan: kinds leaves warcamps out", p.why == ReWhy::NotFort);
    Check("plan: every reason has text", std::string(ReWhyText(ReWhy::Skipped)) != "?" &&
                                            std::string(ReWhyText(ReWhy::NeverLiberated)) != "?");
}

void TestRequests() {
    Check("request: back to Complete", RequestFor(4) == kReqComplete);
    Check("request: back to Available", RequestFor(3) == kReqAvailable && RequestFor(2) == kReqAvailable &&
                                            RequestFor(1) == kReqAvailable);
    Check("request: back to Unavailable", RequestFor(0) == kReqUnavailable && RequestFor(-1) == kReqUnavailable);
    Check("request: took", StateTook(kReqAvailable, 2) && StateTook(kReqAvailable, 1) && StateTook(kReqAvailable, 3) &&
                               !StateTook(kReqAvailable, 4) && StateTook(kReqComplete, 4) &&
                               !StateTook(kReqComplete, 2) && StateTook(kReqUnavailable, 0) &&
                               !StateTook(kReqUnavailable, 3));
}

void TestRepeat() {
    const Settings s = Parse("always again 120 away 200", true);
    Repeat r;
    RetakeWhy why = RetakeWhy::Lost;
    Check("repeat: idle", !RepeatDue(r, 1000000, 9999.0f, false, s, &why));
    r.Arm(0);
    Check("repeat: not before again", !RepeatDue(r, 119999, 10.0f, false, s, &why) && r.armed);
    Check("repeat: due after again", RepeatDue(r, 120000, 10.0f, false, s, &why) && why == RetakeWhy::Timer);
    Check("repeat: once", !r.armed && r.count == 1 && !RepeatDue(r, 999999, 10.0f, false, s, &why));
    r.Arm(1000);
    Check("repeat: at once when Jin is away", RepeatDue(r, 1001, 200.0f, false, s, &why) && why == RetakeWhy::Away);
    r.Arm(0);
    Check("repeat: never during a counter-attack", !RepeatDue(r, 500000, 9999.0f, true, s, &why) && r.since == 500000);
    Check("repeat: the wait starts at its end", !RepeatDue(r, 619999, 10.0f, false, s, &why) &&
                                                   RepeatDue(r, 620000, 10.0f, false, s, &why));
    Check("repeat: why text", std::string(RetakeWhyText(2)) == "LOST" && std::string(RetakeWhyText(9)) == "?");
}

void TestTrackerRetake() {
    // always: liberated, then due after `again`; re-occupied, liberated again, Jin away.
    Settings s = Parse("always again 60 away 200", true);
    Tracker t;
    t.Update(0, {Fort(1, 1, 3, 20.0f, 5)}, s);
    std::vector<Event> ev = t.Update(1000, {Fort(1, 0, 4, 20.0f)}, s);
    Check("retake: liberated arms it", Count(ev, EventKind::Liberated) == 1 && t.forts[1].repeat.armed);
    ev = t.Update(60999, {Fort(1, 0, 4, 20.0f)}, s);
    Check("retake: not before again", Count(ev, EventKind::Retake) == 0);
    ev = t.Update(61000, {Fort(1, 0, 4, 20.0f)}, s);
    const Event* r = First(ev, EventKind::Retake);
    Check("retake: after again", r && r->key == 1 && r->from == static_cast<int>(RetakeWhy::Timer));
    ev = t.Update(62000, {Fort(1, 0, 4, 20.0f)}, s);
    Check("retake: once", Count(ev, EventKind::Retake) == 0);
    ev = t.Update(63000, {Fort(1, 1, 2, 20.0f, 5)}, s);
    Check("retake: then re-occupied", Count(ev, EventKind::Reoccupied) == 1 && !t.forts[1].repeat.armed);
    t.Update(64000, {Fort(1, 0, 4, 20.0f)}, s);
    ev = t.Update(65000, {}, s);
    r = First(ev, EventKind::Retake);
    Check("retake: Jin rode out of range", Count(ev, EventKind::Gone) == 1 && r &&
                                              r->from == static_cast<int>(RetakeWhy::Away));
    Check("retake: counted", t.forts[1].repeat.count == 2);

    // No always: no retake.
    Settings plain = Parse("reoccupy", true);
    Tracker u;
    u.Update(0, {Fort(2, 1, 3, 20.0f, 5)}, plain);
    u.Update(1000, {Fort(2, 0, 4, 20.0f)}, plain);
    ev = u.Update(999999, {}, plain);
    Check("retake: not without always", Count(ev, EventKind::Retake) == 0 && !u.forts[2].repeat.armed);
    // restore: nothing is armed.
    Settings restore = Parse("always restore", true);
    Tracker v;
    v.Update(0, {Fort(3, 1, 3, 20.0f, 5)}, restore);
    v.Update(1000, {Fort(3, 0, 4, 20.0f)}, restore);
    ev = v.Update(999999, {}, restore);
    Check("retake: not while restoring", Count(ev, EventKind::Retake) == 0);

    // The loop: counter + always. The repeat waits for the counter-attack; LOST retakes at once.
    Settings loop = Parse("counter always delay 10 gap 5 waves 1 hold 100 again 60", true);
    Tracker w;
    w.Update(0, {Fort(4, 1, 3, 20.0f, 5)}, loop);
    w.Update(1000, {Fort(4, 0, 4, 20.0f)}, loop);
    Check("loop: both start", w.forts[4].counter.active && w.forts[4].repeat.armed);
    ev = w.Update(11000, {Fort(4, 0, 4, 20.0f)}, loop);
    Check("loop: the wave", First(ev, EventKind::Step) && First(ev, EventKind::Step)->step == Step::Wave);
    ev = w.Update(70000, {Fort(4, 0, 4, 20.0f, 4)}, loop);
    Check("loop: no retake while the counter-attack runs", Count(ev, EventKind::Retake) == 0);
    w.Update(71000, {}, loop);  // Jin leaves it under attack
    ev = w.Update(131000, {}, loop);
    const Event* lost = First(ev, EventKind::Step);
    r = First(ev, EventKind::Retake);
    Check("loop: LOST", lost && lost->step == Step::Lost);
    Check("loop: LOST is retaken", r && r->key == 4 && r->from == static_cast<int>(RetakeWhy::Lost));
    Check("loop: only once", Count(ev, EventKind::Retake) == 1 && !w.forts[4].repeat.armed);
    ev = w.Update(999999, {}, loop);
    Check("loop: nothing after", Count(ev, EventKind::Retake) == 0);

    // HELD: then the repeat's wait starts.
    Tracker h;
    h.Update(0, {Fort(5, 1, 3, 20.0f, 5)}, loop);
    h.Update(1000, {Fort(5, 0, 4, 20.0f)}, loop);
    h.Update(11000, {Fort(5, 0, 4, 20.0f)}, loop);  // the wave
    ev = h.Update(21000, {Fort(5, 0, 4, 20.0f, 0)}, loop);
    Check("loop: HELD", First(ev, EventKind::Step) && First(ev, EventKind::Step)->step == Step::Held);
    ev = h.Update(80999, {Fort(5, 0, 4, 20.0f)}, loop);
    Check("loop: held, not retaken before again", Count(ev, EventKind::Retake) == 0);
    ev = h.Update(81000, {Fort(5, 0, 4, 20.0f)}, loop);
    Check("loop: held, retaken after again", Count(ev, EventKind::Retake) == 1);

    // Counter without always: LOST still goes back (the loop's end), and only then.
    Settings counterOnly = Parse("counter delay 10 gap 5 waves 1 hold 100", true);
    Tracker c;
    c.Update(0, {Fort(6, 1, 3, 20.0f, 5)}, counterOnly);
    c.Update(1000, {Fort(6, 0, 4, 20.0f)}, counterOnly);
    c.Update(11000, {Fort(6, 0, 4, 20.0f)}, counterOnly);
    c.Update(12000, {}, counterOnly);
    ev = c.Update(72000, {}, counterOnly);
    Check("loop: LOST retaken without always", Count(ev, EventKind::Retake) == 1);
}

void TestRecord() {
    const float at[3] = {-58670.0f, -644765.0f, 2218.0f};
    const std::string a = ChangeLine(true, 0x84D972C24C005495ull, 4, kReqAvailable, 0x84D972C24C005495ull, 5, at);
    Check("record: a change line", a == "change occupied 0x84D972C24C005495 from 4 to 1 fort 0x84D972C24C005495 "
                                        "kind 5 at -58670 -644765 2218");
    const std::string b = ChangeLine(false, 0x84D11B30B8539DD1ull, 3, kReqUnavailable, 0x84D972C24C005495ull, 5, at);
    Check("record: a restored line", RestoredLine(true, 0x10, kReqComplete) == "restored occupied 0x0000000000000010 to 2");
    int bad = -1;
    std::vector<RestoreItem> items = PlanRestore(std::string(kChangesHeader) + a + "\n" + b + "\r\n", &bad);
    Check("restore: two to put back", items.size() == 2 && bad == 0);
    Check("restore: the liberation first, back to Complete",
          items.size() == 2 && items[0].occupiedRole && items[0].task == 0x84D972C24C005495ull &&
              items[0].request == kReqComplete && items[0].fromRaw == 4 && items[0].fort == 0x84D972C24C005495ull);
    Check("restore: then the Ambient one, back to Available",
          items.size() == 2 && !items[1].occupiedRole && items[1].request == kReqAvailable && items[1].fromRaw == 3);
    // Restored, then changed again: the new change's state counts; a second change of the same
    // task before a restore keeps the first state.
    const std::string c = ChangeLine(true, 0x84D972C24C005495ull, 2, kReqAvailable, 0x84D972C24C005495ull, 5, at);
    items = PlanRestore(a + "\n" + b + "\n" + RestoredLine(true, 0x84D972C24C005495ull, 2) + "\n" +
                            RestoredLine(false, 0x84D11B30B8539DD1ull, 1) + "\n" + c + "\n" + a + "\n",
                        &bad);
    Check("restore: after a restore, only the new change", items.size() == 1 && items[0].fromRaw == 2 &&
                                                              items[0].request == kReqAvailable);
    items = PlanRestore(a + "\n" + RestoredLine(true, 0x84D972C24C005495ull, 2) + "\n");
    Check("restore: nothing left", items.empty());
    items = PlanRestore("banana\nchange occupied 0x12 from 9 to 1 fort 0x1 kind 5\nchange occupied nothex from 4\n"
                        "restored weird 0x12 to 2\n" + a + "\n",
                        &bad);
    Check("restore: odd lines counted and left", items.size() == 1 && bad == 4);
    Check("restore: empty", PlanRestore("", &bad).empty() && bad == 0);
}

}  // namespace

// An encounter's read: -1 is one that has never run (its constructor's value), not a wrong read.
void TestEncounterRead() {
    Check("encounter: -1 is not started", JudgeEncounter(-1, 0, false, 256) == EncounterRead::NotStarted &&
                                              JudgeEncounter(-1, 12, true, 256) == EncounterRead::NotStarted);
    Check("encounter: 0..3 read", JudgeEncounter(0, 0, false, 256) == EncounterRead::Ok &&
                                      JudgeEncounter(3, 100, true, 256) == EncounterRead::Ok);
    Check("encounter: odd", JudgeEncounter(4, 0, false, 256) == EncounterRead::Odd &&
                                JudgeEncounter(-100, -1, false, 256) == EncounterRead::Odd &&
                                JudgeEncounter(1, 257, true, 256) == EncounterRead::Odd &&
                                JudgeEncounter(1, 3, false, 256) == EncounterRead::Odd &&
                                JudgeEncounter(-1, 3, false, 256) == EncounterRead::Odd);
}

int main() {
    TestEncounterRead();
    TestKinds();
    TestParse();
    TestLiberation();
    TestCounter();
    TestTracker();
    TestFreed();
    TestReoccupyParse();
    TestKindFilter();
    TestRequests();
    TestRepeat();
    TestTrackerRetake();
    TestRecord();
    std::printf("fortress_selftest: %d checks, %d failures\n", g_checks, g_failures);
    return g_failures == 0 ? 0 : 1;
}
