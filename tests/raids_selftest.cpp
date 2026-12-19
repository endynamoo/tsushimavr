// Offline checks for raids and retaking (src/game/Raids.h, Big Crunch 0.2c): raids.txt, the
// director's pick (rare, one at a time, not in a fight, within reach, not where Jin stands), the
// warning, held / lost / fizzled, the book's moves, and a raid saved mid-way coming back Freed.
// Also the fortress counter-attack's raid numbers (Fortress.h ForCounter, Tracker).
//   build\bin\raids_selftest.exe

#include <cstdio>
#include <string>
#include <vector>

#include "game/Fortress.h"
#include "game/Raids.h"
#include "game/Territory.h"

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

using namespace tsv;
using territory::Book;
using territory::State;

constexpr uint64_t kMin = 60000;

territory::Place Freed(uint64_t id, float xM, float yM) {
    territory::Place p;
    p.id = id;
    p.name = "camp " + std::to_string(id);
    p.kind = territory::Kind::Camp;
    p.x = xM * 100.0f;
    p.y = yM * 100.0f;
    p.state = State::Occupied;
    return p;
}

// A freed place, and a Mongol camp 100 m north of it (id + 1000): since 12-18 raids pick by threat
// (docs/MACRO-LOOP.md 2.2), and a place whose surroundings are cleared is left alone.
void Know(Book& b, const territory::Place& p) {
    b.Know(p);
    b.Move(p.id, State::Freed, "camp cleared", 0);
    territory::Place m = p;
    m.id = p.id + 1000;
    m.name = "camp " + std::to_string(m.id);
    m.y = p.y + 10000.0f;
    m.state = State::Occupied;
    b.Know(m);
}

raids::Input At(uint64_t ms, float xM, float yM, bool fight = false, uint32_t rnd = 0) {
    raids::Input in;
    in.playMs = ms;
    in.jinKnown = true;
    in.jin[0] = xM * 100.0f;
    in.jin[1] = yM * 100.0f;
    in.inFight = fight;
    in.random = rnd;
    return in;
}

bool Has(const std::vector<raids::Action>& v, raids::Act a) {
    for (const auto& x : v) {
        if (x.act == a) return true;
    }
    return false;
}

void TestParse() {
    raids::Settings s = raids::Parse("", false);
    Check("parse: no file is off", !s.on);
    s = raids::Parse("", true);
    Check("parse: empty file is on", s.on && !s.probe && s.Real());
    Check("parse: defaults", s.everyMs == 25 * kMin && s.warnMs == 90000 && s.answerMs == 300000 && s.waves == 2 &&
                                 s.size == 4 && s.retake && s.smoke && s.alert && !s.allowOriginalSave);
    int bad = 0;
    s = raids::Parse("\xEF\xBB\xBFOn every 20 warn=60 answer 120 # comment\nwaves 3 size 9 gap 2 no_retake bogus\n", true,
                     &bad);
    Check("parse: numbers", s.everyMs == 20 * kMin && s.warnMs == 60000 && s.answerMs == 120000 && s.waves == 3);
    Check("parse: clamps", s.size == 8 && s.gapMs == 5000);
    Check("parse: words", !s.retake && bad == 1);
    s = raids::Parse("off", true);
    Check("parse: off", !s.on && !s.Real());
    s = raids::Parse("probe", true);
    Check("parse: probe", s.on && s.probe && !s.Real());
    s = raids::Parse("test warn 45", true);
    Check("parse: test", s.test && s.startMs == 0 && s.firstMs == 0 && s.everyMs == 3 * kMin && s.answerMs == 90000);
    Check("parse: test keeps the file's numbers", s.warnMs == 45000);
    s = raids::Parse("away 3000 reach 1000", true);
    Check("parse: away under reach", s.awayM < s.reachM);
    Check("describe", raids::Describe(raids::Parse("", true)).find("every ~25 min") != std::string::npos);
}

// The pick by threat (MACRO-LOOP.md 2.2).
void TestThreat() {
    std::vector<territory::Place> all;
    const auto add = [&](uint64_t id, State s, float xM, float yM, int restore = 0) {
        territory::Place p = Freed(id, xM, yM);
        p.state = s;
        p.restore = restore;
        all.push_back(p);
    };
    add(1, State::Freed, 0, 0);
    add(2, State::Freed, 3000, 0, 3);     // a thriving village
    add(10, State::Occupied, 500, 0);     // near 1
    add(11, State::Lost, 0, 1400);        // near 1 (retaken counts)
    add(12, State::Clearing, 3100, 0);    // near 2
    add(13, State::Freed, 200, 0);        // yours: not a threat
    add(14, State::Occupied, 9000, 0);    // far from both
    raids::Threat t = raids::ThreatOf(all[0], all, 1500.0f, 0);
    Check("threat: the Mongol places near, x its worth", t.held == 2 && t.worth == 1 && t.total == 2.0f);
    t = raids::ThreatOf(all[1], all, 1500.0f, 0);
    Check("threat: a thriving village is worth 4", t.held == 1 && t.worth == 4 && t.total == 4.0f);
    Check("threat: the reach", raids::ThreatOf(all[0], all, 1000.0f, 0).held == 1);
    Check("threat: text", raids::ThreatText(t, 1500.0f) == "threat 4 (1 Mongol place(s) within 1.5 km, worth 4, heat 0)");
    // The heat left there fades over 30 min of the mod's clock.
    all[0].heatMilli = 30000;
    all[0].lastVisitMs = 1000;
    Check("threat: fresh heat", raids::ThreatOf(all[0], all, 1500.0f, 1000).heat == 30.0f);
    const float half = raids::ThreatOf(all[0], all, 1500.0f, 1000 + raids::kHeatKeepMs / 2).heat;
    Check("threat: half faded", half > 14.9f && half < 15.1f);
    Check("threat: gone after 30 min", raids::ThreatOf(all[0], all, 1500.0f, 1000 + raids::kHeatKeepMs).heat == 0.0f);
    Check("threat: no clock, no heat", raids::ThreatOf(all[0], all, 1500.0f, 0).heat == 0.0f);
    Check("threat: a clock from before (a restart), no heat", raids::ThreatOf(all[0], all, 1500.0f, 500).heat == 0.0f);
    // The pick: the highest, ties at random, none above 0: none.
    Check("pick: the highest", raids::PickByThreat({1.0f, 4.0f, 2.0f}, 7) == 1);
    Check("pick: ties by the random", raids::PickByThreat({3.0f, 1.0f, 3.0f}, 0) == 0 &&
                                          raids::PickByThreat({3.0f, 1.0f, 3.0f}, 1) == 2);
    Check("pick: nothing threatened: none", raids::PickByThreat({0.0f, 0.0f}, 3) == -1 && raids::PickByThreat({}, 0) == -1);

    // The director: the threatened one is raided, the cleared one left alone.
    const raids::Settings s = raids::Parse("test", true);
    Check("words: threat, random_pick", !s.randomPick && s.threatM == 1500.0f && raids::Parse("random_pick threat 800", true).randomPick &&
                                            raids::Parse("threat 99999", true).threatM == 5000.0f);
    Book b;
    territory::Place calm = Freed(1, 600, 0);
    b.Know(calm);
    b.Move(1, State::Freed, "camp cleared", 0);
    raids::Director d;
    auto a = d.Tick(b, At(1000, 0, 0), s);
    Check("director: a place with no Mongols near is left alone", a.empty() && d.phase == raids::Phase::Idle &&
                                                                     d.leftAlone == 1);
    Know(b, Freed(2, 1400, 0));  // and its Mongol camp 100 m north (800 m from the calm one)
    const raids::Settings near = raids::Parse("test threat 300", true);
    a = d.Tick(b, At(1000 + raids::Director::kRetryMs, 0, 0), near);
    Check("director: the threatened one raided", Has(a, raids::Act::Warned) && d.id == 2);
    bool why = false;
    for (const raids::Action& x : a) why = why || x.why.find("threat 1 (1 Mongol place(s)") != std::string::npos;
    Check("director: its threat in the log", why);
    // random_pick: the old pick, the calm one may be taken.
    Book c;
    c.Know(calm);
    c.Move(1, State::Freed, "camp cleared", 0);
    raids::Director r;
    a = r.Tick(c, At(1000, 0, 0), raids::Parse("test random_pick", true));
    Check("director: random_pick ignores the threat", Has(a, raids::Act::Warned) && r.id == 1);
    // The ink banner's words.
    Check("banner: the warning", raids::WarnText("Farmstead", 926.0f, "north-east", 6) ==
                                     "Raid on Farmstead, 926 m north-east: defend it within 6 min");
    Check("banner: far", raids::WarnText("Azamo", 1500.0f, "south", 0) == "Raid on Azamo, 1.5 km south: defend it within 1 min");
}

void TestBearing() {
    const float o[3] = {0, 0, 0};
    const float e[3] = {100, 0, 0}, n[3] = {0, 100, 0}, sw[3] = {-100, -100, 0};
    Check("bearing: east", std::string(raids::Bearing(o, e)) == "east");
    Check("bearing: north", std::string(raids::Bearing(o, n)) == "north");
    Check("bearing: south-west", std::string(raids::Bearing(o, sw)) == "south-west");
}

void TestRare() {
    const raids::Settings s = raids::Parse("", true);
    Book b;
    Know(b, Freed(1, 500, 0));
    raids::Director d;
    auto a = d.Tick(b, At(0, 0, 0), s);
    Check("rare: nothing at once", a.empty() && d.phase == raids::Phase::Idle);
    a = d.Tick(b, At(9 * kMin, 0, 0), s);
    Check("rare: nothing in the first minutes (start 8, first 10)", a.empty());
    a = d.Tick(b, At(10 * kMin + 1, 0, 0, true), s);
    Check("rare: never while Jin fights", a.empty() && d.phase == raids::Phase::Idle);
    a = d.Tick(b, At(10 * kMin + 2, 0, 0, true), s);
    Check("rare: the fight retry waits", a.empty());
    a = d.Tick(b, At(10 * kMin + 31000, 0, 0), s);
    Check("rare: then warned", Has(a, raids::Act::Warned) && d.phase == raids::Phase::Warning);
    territory::Place p;
    b.Get(1, &p);
    Check("rare: the book says raided", p.state == State::Raided);
    Check("rare: the smoke at once (Jin within range)", Has(a, raids::Act::Signal));
    Check("smoke: a far signal band 120..800 m", raids::SignalBand(s, 500) && !raids::SignalBand(s, 60) &&
                                                     !raids::SignalBand(s, 900));
    const raids::Settings n = raids::Parse("smoke_near 300", true);
    Check("smoke: smoke_near", n.smokeNearM == 300.0f && !raids::SignalBand(n, 250) && raids::SignalBand(n, 350));
    Check("smoke: again every 20 s", raids::Director::kSignalEveryMs == 20000);
}

void TestPickRules() {
    const raids::Settings s = raids::Parse("test", true);
    Book b;
    Know(b, Freed(1, 50, 0));     // Jin is standing in it
    Know(b, Freed(2, 5000, 0));   // out of reach
    raids::Director d;
    auto a = d.Tick(b, At(1000, 0, 0), s);
    Check("pick: not where Jin stands, not out of reach", a.empty() && d.phase == raids::Phase::Idle);
    Know(b, Freed(3, 600, 0));
    a = d.Tick(b, At(1000 + raids::Director::kRetryMs, 0, 0), s);
    Check("pick: the one within reach", Has(a, raids::Act::Warned) && d.id == 3);
    // One at a time: nothing else is picked while it runs.
    Know(b, Freed(4, 700, 0));
    a = d.Tick(b, At(2000 + raids::Director::kRetryMs, 0, 0), s);
    Check("pick: one at a time", !Has(a, raids::Act::Warned) && b.Count(State::Raided) == 1);
}

void TestHeld() {
    const raids::Settings s = raids::Parse("test", true);
    Book b;
    Know(b, Freed(7, 600, 0));
    std::vector<territory::Change> changes;
    b.Listen([&](const territory::Change& c) { changes.push_back(c); });
    raids::Director d;
    auto a = d.Tick(b, At(1000, 0, 0), s);
    Check("held: warned", Has(a, raids::Act::Warned));
    // Jin rides there during the warning: the attackers come when it ends.
    a = d.Tick(b, At(20000, 600, 50), s);
    Check("held: not before the warning ends", !Has(a, raids::Act::Arrived));
    a = d.Tick(b, At(31001, 600, 50), s);
    Check("held: arrived with Jin there", Has(a, raids::Act::Arrived) && d.phase == raids::Phase::Fight);
    a = d.Hear(b, raids::News::Wave, 4, At(32000, 600, 50), s);
    a = d.Hear(b, raids::News::Wave, 4, At(62000, 600, 50), s);
    a = d.Hear(b, raids::News::Held, 0, At(90000, 600, 50), s);
    Check("held: held", Has(a, raids::Act::Held) && d.phase == raids::Phase::Idle && d.held == 1);
    territory::Place p;
    b.Get(7, &p);
    Check("held: freed again", p.state == State::Freed && p.timesFreed == 1);
    Check("held: the reward hook (a Change 'raid beaten')",
          !changes.empty() && changes.back().why == "raid beaten" && changes.back().from == State::Raided);
    Check("held: the next raid is a while off", d.nextAt >= 90000 + s.everyMs * 6 / 10);
}

void TestFizzled() {
    const raids::Settings s = raids::Parse("test", true);
    Book b;
    Know(b, Freed(8, 600, 0));
    raids::Director d;
    d.Tick(b, At(1000, 0, 0), s);
    d.Tick(b, At(31001, 600, 0), s);
    auto a = d.Hear(b, raids::News::Wave, 0, At(32000, 600, 0), s);
    a = d.Hear(b, raids::News::Held, 0, At(60000, 600, 0), s);
    Check("fizzled: no attackers made, no reward", Has(a, raids::Act::Fizzled) && !Has(a, raids::Act::Held));
    territory::Place p;
    b.Get(8, &p);
    Check("fizzled: freed", p.state == State::Freed);
    // No fortress to fight at.
    raids::Director d2;
    Book b2;
    Know(b2, Freed(9, 600, 0));
    d2.Tick(b2, At(1000, 0, 0), s);
    d2.Tick(b2, At(31001, 600, 0), s);
    a = d2.Hear(b2, raids::News::NoPlace, 0, At(31002, 600, 0), s);
    b2.Get(9, &p);
    Check("fizzled: no fortress here", Has(a, raids::Act::Fizzled) && p.state == State::Freed);
}

void TestLost() {
    const raids::Settings s = raids::Parse("test", true);
    Book b;
    Know(b, Freed(5, 900, 0));
    raids::Director d;
    d.Tick(b, At(1000, 0, 0), s);
    auto a = d.Tick(b, At(31001, 0, 0), s);
    Check("lost: waiting for Jin after the warning", a.empty() || !Has(a, raids::Act::Lost));
    Check("lost: phase waiting", d.phase == raids::Phase::Waiting);
    a = d.Tick(b, At(31001 + 90000, 0, 0, true), s);
    Check("lost: not while Jin fights elsewhere", !Has(a, raids::Act::Lost) && d.phase == raids::Phase::Waiting);
    a = d.Tick(b, At(31001 + 90000 + 30000, 0, 0), s);
    Check("lost: then lost off-screen", Has(a, raids::Act::Lost) && d.lost == 1);
    territory::Place p;
    b.Get(5, &p);
    Check("lost: the book says lost", p.state == State::Lost && p.timesLost == 1);
    // Jin leaves a fight: the fortress loop says LOST.
    Book b2;
    Know(b2, Freed(6, 600, 0));
    raids::Director d2;
    d2.Tick(b2, At(1000, 0, 0), s);
    d2.Tick(b2, At(31001, 600, 0), s);
    a = d2.Hear(b2, raids::News::Lost, 0, At(200000, 0, 0), s);
    b2.Get(6, &p);
    Check("lost: Jin left it under attack", Has(a, raids::Act::Lost) && p.state == State::Lost);
}

void TestFightTimeout() {
    const raids::Settings s = raids::Parse("test", true);
    Book b;
    Know(b, Freed(11, 600, 0));
    raids::Director d;
    d.Tick(b, At(1000, 0, 0), s);
    d.Tick(b, At(31001, 600, 0), s);
    d.Hear(b, raids::News::Wave, 3, At(32000, 600, 0), s);
    auto a = d.Tick(b, At(31001 + raids::Director::kFightMostMs, 600, 0), s);
    Check("timeout: held while Jin is there", Has(a, raids::Act::Held) && d.phase == raids::Phase::Idle);
}

void TestProbe() {
    const raids::Settings s = raids::Parse("probe test", true);
    Book b;
    Know(b, Freed(1, 600, 0));
    raids::Director d;
    auto a = d.Tick(b, At(1000, 0, 0), s);
    territory::Place p;
    b.Get(1, &p);
    Check("probe: warned, the book untouched", Has(a, raids::Act::Warned) && p.state == State::Freed);
    d.Tick(b, At(31001, 0, 0), s);
    a = d.Tick(b, At(31001 + 90000, 0, 0), s);
    b.Get(1, &p);
    Check("probe: lost, the book untouched", Has(a, raids::Act::Lost) && p.state == State::Freed);
    Check("probe: the line says so", raids::Line(a.back(), true).find("[probe") != std::string::npos);
}

void TestSavedMidway() {
    const raids::Settings s = raids::Parse("test", true);
    Book b;
    Know(b, Freed(1, 600, 0));
    raids::Director d;
    d.Tick(b, At(1000, 0, 0), s);
    const std::string saved = b.Save();
    Check("saved: the book has it raided", saved.find(" raided ") != std::string::npos);
    Book loaded;
    loaded.Load(saved);
    raids::Director fresh;
    auto a = fresh.Tick(loaded, At(0, 0, 0), s);
    territory::Place p;
    loaded.Get(1, &p);
    Check("saved: a raid in progress comes back freed", Has(a, raids::Act::Reset) && p.state == State::Freed);
    // And a load mid-raid on the same director.
    a = d.Reset(b, 5000, s);
    b.Get(1, &p);
    Check("load: reset frees it", Has(a, raids::Act::Reset) && p.state == State::Freed && d.phase == raids::Phase::Idle);
}

void TestLine() {
    raids::Action a;
    a.act = raids::Act::Warned;
    a.id = 0x10;
    a.name = "Komatsu Forge";
    a.distM = 612.0f;
    a.why = "the attackers arrive in 90 s";
    const std::string l = raids::Line(a, false);
    Check("line: shape", l == "raids: Komatsu Forge (0x0000000000000010) raid warned (the attackers arrive in 90 s), 612 m from Jin");
}

void TestFortressRaidCounter() {
    using namespace tsv::fortress;
    Settings s = Parse("probe reoccupy", true);  // as fortress.txt ships: log only
    Counter c;
    c.StartRaid(1000, true, 3, 5, 20000, 150.0f);
    const Settings cs = ForCounter(s, c);
    Check("fortress raid: sends for real whatever fortress.txt says", cs.Sends() && cs.waves == 3 && cs.size == 5);
    Check("fortress raid: no delay", cs.delayMs == 0 && cs.gapMs == 20000);
    Check("fortress raid: plain counters keep fortress.txt", !ForCounter(s, Counter()).Sends());
    Tracker t;
    View v;
    v.key = 42;
    v.kind = kWarcamp;
    v.occupied = 0;
    v.state = 4;
    v.distM = 20.0f;
    t.Update(0, {v}, s);
    t.forts[42].counter.StartRaid(1000, true, 1, 4, 20000, 150.0f);
    auto ev = t.Update(1000, {v}, s);
    bool wave = false;
    for (const Event& e : ev) wave = wave || (e.kind == EventKind::Step && e.step == Step::Wave && e.raid);
    Check("fortress raid: the first wave at once", wave);
    // Jin rides off: LOST after a minute, and no retake event (the raid answers it).
    v.distM = 900.0f;
    t.Update(2000, {v}, s);
    ev = t.Update(2000 + kLostAfterMs, {v}, s);
    bool lost = false, retake = false;
    for (const Event& e : ev) {
        lost = lost || (e.kind == EventKind::Step && e.step == Step::Lost && e.raid);
        retake = retake || e.kind == EventKind::Retake;
    }
    Check("fortress raid: LOST when Jin leaves", lost);
    Check("fortress raid: no retake event of its own", !retake);
}

}  // namespace

int main() {
    TestParse();
    TestThreat();
    TestBearing();
    TestRare();
    TestPickRules();
    TestHeld();
    TestFizzled();
    TestLost();
    TestFightTimeout();
    TestProbe();
    TestSavedMidway();
    TestLine();
    TestFortressRaidCounter();
    std::printf("raids_selftest: %d checks, %d failures\n", g_checks, g_failures);
    return g_failures == 0 ? 0 : 1;
}
