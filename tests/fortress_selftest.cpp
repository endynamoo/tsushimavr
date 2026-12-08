// Offline checks for the fortress loop's first slice (src/game/Fortress.h): fortress.txt, the
// location kinds, the tracker's events and the counter-attack's steps.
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

}  // namespace

int main() {
    TestKinds();
    TestParse();
    TestLiberation();
    TestCounter();
    TestTracker();
    TestFreed();
    std::printf("fortress_selftest: %d checks, %d failures\n", g_checks, g_failures);
    return g_failures == 0 ? 0 : 1;
}
