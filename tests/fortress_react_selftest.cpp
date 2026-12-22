// Offline checks for fortress_react.txt (src/game/FortressReact.h) and the territory book's v2
// fields (src/game/Territory.h): words, the death verdict, the ladder, the restore's order and
// its reverse, and the book read both ways (v1 into v2, v2 into a v1 reader).
//   build\bin\fortress_react_selftest.exe

#include <cstdio>
#include <sstream>
#include <string>
#include <vector>

#include "game/FortressReact.h"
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

using namespace tsv::fortressreact;
namespace tt = tsv::territory;

tt::Place MakePlace(uint64_t id, tt::Kind k) {
    tt::Place p;
    p.id = id;
    p.name = "place " + std::to_string(id);
    p.kind = k;
    return p;
}

void TestWords() {
    Settings s = Parse("", false);
    Check("no file: off", !s.on);
    s = Parse("on\n", true);
    Check("on: the defaults", s.on && !s.probe && s.restore && s.fortify && s.death && s.cleared &&
                                  s.peopleS == 60.0f && s.shopsMin == 10.0f && !s.shopsLoadOnly && s.grow[1] == 2 &&
                                  s.grow[2] == 4 && s.grow[3] == 6 && s.oni[2] == 1 && s.oni[3] == 2 && s.wave == 4 &&
                                  s.maxLevel == 3 && s.TownOn(0) && s.TownOn(1) && s.Real());
    int bad = 0;
    s = Parse("probe no_restore no_death people 30 shops load grow 1 2 3 oni 0 9 max 2 towns komatsu "
              "pool 0 bogus # comment free\n",
              true, &bad);
    Check("words", s.probe && !s.Real() && !s.restore && !s.death && s.peopleS == 30.0f && s.shopsLoadOnly &&
                       s.grow[1] == 1 && s.grow[2] == 2 && s.grow[3] == 3 && s.oni[2] == 0 &&
                       s.oni[3] == 3 /* 4, at most its grow */ && s.maxLevel == 2 && s.TownOn(0) && !s.TownOn(1) &&
                       s.poolM == 0.0f);
    Check("one word not understood (the comment's ignored)", bad == 1);
    s = Parse("shops 2000 people 1\n", true);
    Check("numbers clamped", s.shopsMin == 240.0f && s.peopleS == 5.0f);
    s = Parse("free komatsu fortify 0x1234 free nowhere\n", true, &bad);
    Check("test words", s.tests.size() == 2 && !s.tests[0].fortify && s.tests[0].id == kTowns[0].liberation &&
                            s.tests[1].fortify && s.tests[1].id == 0x1234 && bad == 1);
    s = Parse("test_level nearest 2 test_won azamo test_level komatsu 7 test_level 0xAB 0 test_won\n", true, &bad);
    Check("dev testing words parsed", s.tests.size() == 3 && !s.dev);
    Check("test_level nearest 2", s.tests.size() == 3 && s.tests[0].nearest && s.tests[0].id == 0 &&
                                      s.tests[0].level == 2 && !s.tests[0].fortify &&
                                      s.tests[0].word == "test_level nearest 2");
    Check("test_won azamo", s.tests.size() == 3 && s.tests[1].level == -1 && !s.tests[1].fortify &&
                                s.tests[1].id == kTowns[1].liberation && !s.tests[1].nearest);
    Check("test_level 0xAB 0", s.tests.size() == 3 && s.tests[2].level == 0 && s.tests[2].id == 0xAB);
    Check("a level past 3 and a bare test_won not understood", bad == 2);
    Check("dev word", Parse("dev\n", true).dev && !Parse("on\n", true).dev &&
                          Describe(Parse("dev\n", true)).find("dev:") != std::string::npos);
    Check("off wins", !Parse("off\n", true).on);
    Check("dead: 10 by default", Parse("on\n", true).dead == 10 && Parse("on\n", true).DeadBodies() == 10);
    Check("dead <n>, clamped", Parse("dead 15\n", true).DeadBodies() == 15 && Parse("dead 99\n", true).dead == 25 &&
                                   Parse("dead 0\n", true).DeadBodies() == 0);
    Check("no_dead", Parse("no_dead dead 12\n", true).DeadBodies() == 0);
    Check("dead: none in probe or off", Parse("probe\n", true).DeadBodies() == 0 && Parse("on\n", false).DeadBodies() == 0);
    int deadBad = 0;
    Parse("dead\n", true, &deadBad);
    Check("dead without a number not understood", deadBad == 1);
    Check("describe: the dead", Describe(Parse("dead 12\n", true)).find("battlefield dead 12") != std::string::npos);
    Check("describe", Describe(Parse("on\n", true)).find("komatsu, azamo") != std::string::npos);
}

void TestTowns() {
    Check("komatsu first", std::string(kTowns[0].name) == "komatsu" && TownOf(0x5B56FAB0C49A342Cull) == 0);
    Check("azamo", TownOf(0x9988E08C5C2AC3FCull) == 1 && TownOf(42) == -1);
    const std::vector<TownAsk> out = TownAsks(kTowns[0], RStep::ClearOut);
    Check("cleared out: _occupied off", out.size() == 1 && out[0].task == kTowns[0].occupied && out[0].request == 0);
    const std::vector<TownAsk> people = TownAsks(kTowns[0], RStep::People);
    Check("people: _cleared on", people.size() == 1 && people[0].task == kTowns[0].cleared && people[0].request == 1);
    const std::vector<TownAsk> shops = TownAsks(kTowns[1], RStep::Shops);
    Check("shops: _shops on", shops.size() == 1 && shops[0].task == kTowns[1].shops && shops[0].request == 1);
    const std::vector<TownAsk> back = TownAsks(kTowns[0], RStep::Reverse);
    Check("reverse: occupied on, cleared and shops off",
          back.size() == 3 && back[0].task == kTowns[0].occupied && back[0].request == 1 &&
              back[1].task == kTowns[0].cleared && back[1].request == 0 && back[2].task == kTowns[0].shops &&
              back[2].request == 0);
    Check("town garrison by level (6/2, 8/2, 10/3, 12/4)",
          TownSize(0, 6) == 6 && TownOni(0, 2) == 2 && TownSize(1, 6) == 8 && TownOni(1, 2) == 2 &&
              TownSize(2, 6) == 10 && TownOni(2, 2) == 3 && TownSize(3, 6) == 12 && TownOni(3, 2) == 4 &&
              TownSize(9, 6) == 12);
}

void TestDeath() {
    Check("failed attempts", FailedAttempt(State::Clearing, State::Occupied) &&
                                 FailedAttempt(State::Raided, State::Lost) &&
                                 !FailedAttempt(State::Occupied, State::Clearing) &&
                                 !FailedAttempt(State::Clearing, State::Freed));
    // Being cleared: within `leave` the attempt fails.
    Check("death while clearing, near", DeathVerdict(State::Clearing, 300, 120, 400, -1, false, 0, 1000, 600000) ==
                                            DeathAct::Abandon);
    Check("death while clearing, far", DeathVerdict(State::Clearing, 500, 120, 400, -1, false, 0, 1000, 600000) ==
                                           DeathAct::None);
    // Occupied: only within `clear` with the alarm up, once per `again`.
    Check("death at an alarmed camp", DeathVerdict(State::Occupied, 100, 120, 400, 2, false, 0, 1000, 600000) ==
                                          DeathAct::Fortify);
    Check("death at a calm camp", DeathVerdict(State::Occupied, 100, 120, 400, 1, false, 0, 1000, 600000) == DeathAct::None);
    Check("death near, not in it", DeathVerdict(State::Occupied, 200, 120, 400, 3, false, 0, 1000, 600000) == DeathAct::None);
    Check("death again soon: once", DeathVerdict(State::Occupied, 100, 120, 400, 2, false, 1000, 5000, 600000) ==
                                        DeathAct::None);
    Check("death again later", DeathVerdict(State::Occupied, 100, 120, 400, 2, false, 1000, 700000, 600000) ==
                                   DeathAct::Fortify);
    // The owner: "a death counts as a failed attempt": Mongols up near the onryō count as the alarm.
    Check("death in a fight at a calm camp", DeathVerdict(State::Occupied, 100, 120, 400, 1, true, 0, 1000, 600000) ==
                                                 DeathAct::Fortify);
    Check("death in a fight, alarm unread", DeathVerdict(State::Lost, 50, 120, 400, -1, true, 0, 1000, 600000) ==
                                                DeathAct::Fortify);
    Check("death in a fight, outside clear", DeathVerdict(State::Occupied, 150, 120, 400, -1, true, 0, 1000, 600000) ==
                                                 DeathAct::None);
    Check("death in a fight again soon: once", DeathVerdict(State::Occupied, 100, 120, 400, 0, true, 1000, 5000, 600000) ==
                                                   DeathAct::None);
    Check("a freed place: nothing", DeathVerdict(State::Freed, 10, 120, 400, 3, false, 0, 1, 600000) == DeathAct::None);
}

void TestLadder() {
    Settings s = Parse("on\n", true);
    int oni = -1;
    Check("grow level 1", GrowFor(s, 1, &oni) == 2 && oni == 0);
    Check("grow level 2", GrowFor(s, 2, &oni) == 4 && oni == 1);
    Check("grow level 3", GrowFor(s, 3, &oni) == 6 && oni == 2);
    Check("grow level 0", GrowFor(s, 0, &oni) == 0 && oni == 0);

    Visit v;
    Check("far: nothing", UpdateVisit(v, 500, 200) == VisitEdge::None && !v.in);
    Check("arrives once", UpdateVisit(v, 190, 200) == VisitEdge::Arrived && v.in);
    v.grown = true;
    Check("stays: no second arrival", UpdateVisit(v, 150, 200) == VisitEdge::None &&
                                          UpdateVisit(v, 240, 200) == VisitEdge::None && v.grown);
    Check("leaves past range + 50", UpdateVisit(v, 260, 200) == VisitEdge::Left && !v.in);
    Check("a new visit grows again", UpdateVisit(v, 100, 200) == VisitEdge::Arrived && !v.grown);

    v.maxAlive = 8;
    Check("wave: not at level 2", !WaveDue(v, 2, 1, 4));
    Check("wave: not before three quarters down", !WaveDue(v, 3, 3, 4));
    Check("wave: at three quarters down", WaveDue(v, 3, 2, 4));
    v.waveSent = true;
    Check("wave: once a visit", !WaveDue(v, 3, 0, 4));
    Visit few;
    few.maxAlive = 3;
    Check("wave: not for a garrison under 4", !WaveDue(few, 3, 0, 4));

    Visit sm;
    const Settings ds;
    Check("smoke: defaults 120..800 m every 25 s", ds.smokeOn && ds.smokeNearM == 120.0f && ds.smokeM == 800.0f &&
                                                       ds.smokeEveryS == 25.0f);
    Check("smoke: level 1 in the band", SmokeDue(sm, ds, 1, 500, 1000));
    Check("smoke: every 25 s", !SmokeDue(sm, ds, 1, 500, 20000) && SmokeDue(sm, ds, 1, 500, 26000));
    Check("smoke: not far", !SmokeDue(sm, ds, 1, 900, 90000));
    Check("smoke: never beside the onryo", !SmokeDue(sm, ds, 1, 60, 90000) && !SmokeDue(sm, ds, 3, 119, 95000));
    Check("smoke: near leaves the clock alone, due once back out", SmokeDue(sm, ds, 1, 130, 95000));
    Check("smoke: not level 0", !SmokeDue(sm, ds, 0, 300, 200000));
    {
        int bad = 0;
        const Settings w = Parse("smoke_near 200 smoke_far 1500 smoke_every 60", true, &bad);
        Check("smoke: words", bad == 0 && w.smokeNearM == 200.0f && w.smokeM == 1500.0f && w.smokeEveryS == 60.0f);
        const Settings c = Parse("smoke_near 9000 smoke_every 1", true, &bad);
        Check("smoke: words clamped", c.smokeNearM == 500.0f && c.smokeEveryS == 10.0f);
        Visit q;
        const Settings off = Parse("no_smoke", true, &bad);
        Check("smoke: no_smoke", !off.smokeOn && !SmokeDue(q, off, 3, 400, 1000) &&
                                     Describe(off).find("no_smoke") != std::string::npos);
    }

    Check("pool: raised by add", RaisedCap(3, 16, 2) == 5);
    Check("pool: never past its slots", RaisedCap(15, 16, 4) == 16 && RaisedCap(16, 16, 2) == -1);
    Check("pool: odd caps left", RaisedCap(-1, 16, 2) == -1 && RaisedCap(3, 0, 2) == -1 && RaisedCap(3, 16, 0) == -1);
}

void TestRestore() {
    Settings s = Parse("on\n", true);
    RestoreIn in;
    in.state = State::Freed;
    in.centreSeen = false;
    Check("freed camp: cleared out first", NextRestore(in, s) == RStep::ClearOut);
    in.stage = 1;
    in.sinceStageMs = 30000;
    Check("people wait their 60 s", NextRestore(in, s) == RStep::None);
    in.sinceStageMs = 61000;
    Check("people after 60 s", NextRestore(in, s) == RStep::People);
    in.fight = true;
    Check("not in a fight", NextRestore(in, s) == RStep::None);
    in.fight = false;
    in.centreSeen = true;
    Check("not while its centre is in view", NextRestore(in, s) == RStep::None);
    in.centreSeen = false;
    in.stage = 2;
    in.sinceStageMs = 0;
    Check("a camp has no shops: done", NextRestore(in, s) == RStep::None);
    in.town = true;
    in.hasShops = true;
    Check("a town's shops wait", NextRestore(in, s) == RStep::None);
    in.newLoadSinceStage = true;
    Check("a town's shops at the next load", NextRestore(in, s) == RStep::Shops);
    in.newLoadSinceStage = false;
    in.sinceStageMs = 10 * 60000;
    Check("or after 10 min", NextRestore(in, s) == RStep::Shops);
    Settings loadOnly = Parse("shops load\n", true);
    Check("shops load: not by time", NextRestore(in, loadOnly) == RStep::None);
    in.stage = 3;
    Check("shops open: done", NextRestore(in, s) == RStep::None);
    // Fortified again: backwards.
    in.state = State::Occupied;
    in.fort = 1;
    Check("a town fortified again: backwards", NextRestore(in, s) == RStep::Reverse);
    in.town = false;
    Check("a camp is not run backwards here (the retake does it)", NextRestore(in, s) == RStep::None);
    in.town = true;
    in.stage = 0;
    Check("nothing to run backwards", NextRestore(in, s) == RStep::None);
    // no_cleared: a town goes from cleared out to its shops.
    RestoreIn t;
    t.state = State::Freed;
    t.town = true;
    t.hasShops = true;
    t.hasPeople = false;
    t.stage = 1;
    Check("no_cleared: shops next", NextRestore(t, s) == RStep::Shops);
    t.state = State::Raided;
    Check("raided: wait", NextRestore(t, s) == RStep::None);
    Check("the order", StageAfter(RStep::ClearOut, 0) == 1 && StageAfter(RStep::People, 1) == 2 &&
                           StageAfter(RStep::Shops, 2) == 3 && StageAfter(RStep::Reverse, 3) == 0 &&
                           StageAfter(RStep::None, 2) == 2);
}

void TestBook() {
    tt::Book b;
    b.Know(MakePlace(1, tt::Kind::Camp));
    b.Know(MakePlace(2, tt::Kind::Village));
    const uint64_t r0 = b.Revision();
    int after = -1;
    Check("fortify 0 -> 1", b.Fortify(1, 3, &after) == 0 && after == 1 && b.Revision() != r0);
    b.Fortify(1, 3);
    b.Fortify(1, 3);
    Check("fortify to 3", b.Fortify(1, 3, &after) == 3 && after == 3);
    tt::Place p;
    b.Get(1, &p);
    Check("a level at most 3, every fail counted", p.fort == 3 && p.fails == 4);
    Check("max 1", b.Fortify(2, 1, &after) == 0 && after == 1 && b.Fortify(2, 1, &after) == 1 && after == 1);
    Check("unknown place", b.Fortify(9, 3) == -1 && !b.SetRestore(9, 1) && !b.SetFort(9, 0));
    Check("restore stage", b.SetRestore(2, 2) && b.Get(2, &p) && p.restore == 2);
    Check("set fort", b.SetFort(1, 0) && b.Get(1, &p) && p.fort == 0 && p.fails == 4);
    b.Fortify(1, 3);
    // A death's fortify kept over a reload: raised to at least, never lowered.
    tt::Book k;
    k.Know(MakePlace(3, tt::Kind::Camp));
    Check("at least: raised", k.AtLeast(3, 2, 2) && k.Get(3, &p) && p.fort == 2 && p.fails == 2);
    Check("at least: never lowered", k.AtLeast(3, 1, 1) && k.Get(3, &p) && p.fort == 2 && p.fails == 2);
    Check("at least: unknown", !k.AtLeast(8, 1, 1));

    // v2's fields round trip (the book is written as version 3 since 12-18: territory_selftest
    // covers v2 <-> v3).
    const std::string v2 = b.Save();
    Check("saved as version 3", v2.rfind("territory 3\n", 0) == 0);
    tt::Book c;
    Check("v2 loads", c.Load(v2) == 0 && c.Get(1, &p) && p.fort == 1 && p.fails == 5 && c.Get(2, &p) &&
                          p.restore == 2 && p.fort == 1 && p.fails == 2);
    Check("v2 round trip", c.Save() == v2);

    // A v1 file into v2: the new fields 0, and a v1 line resets them on a known place.
    tt::Book d;
    d.Know(MakePlace(1, tt::Kind::Camp));
    d.Load(v2);
    Check("v1 into v2", d.Load("territory 1\n1 freed 1 0 9\n7 lost 1 1 3\n") == 0 && d.Get(1, &p) &&
                            p.state == State::Freed && p.fort == 0 && p.restore == 0 && p.fails == 0 &&
                            d.Get(7, &p) && p.state == State::Lost && p.fort == 0);
    // Out of range fields clamped.
    tt::Book e;
    e.Load("territory 2\n5 occupied 0 0 0 9 -2 -1\n");
    Check("v2 clamped", e.Get(5, &p) && p.fort == 3 && p.restore == 0 && p.fails == 0);

    // A v2 file read as a v1 reader does (Book::Load before v2: five fields with >>, the rest
    // ignored; any header line starting "territory " skipped).
    std::istringstream in(v2);
    std::string line;
    int read = 0, wrong = 0;
    bool header = false;
    while (std::getline(in, line)) {
        if (!header) {
            header = true;
            if (line.rfind("territory ", 0) == 0) continue;
        }
        std::istringstream ls(line);
        uint64_t id = 0;
        std::string st;
        int freed = 0, lost = 0;
        uint64_t ms = 0;
        tt::State s;
        if (ls >> id >> st >> freed >> lost >> ms && tt::StateFromName(st, &s)) {
            ++read;
        } else {
            ++wrong;
        }
    }
    Check("v2 into a v1 reader", read == 2 && wrong == 0);
}

// docs/MACRO-LOOP.md 2.2: freeing a place softens its region; Unbroken softens the nearest dug-in
// place; one death-fortify per place per hour of play; level 2 not alarmed on approach.
void TestPressure() {
    std::vector<tt::Place> places;
    const auto add = [&](uint64_t id, tt::Kind k, int region, int fort, State s, float xM, float yM) {
        tt::Place p = MakePlace(id, k);
        p.region = region;
        p.fort = fort;
        p.state = s;
        p.x = xM * 100.0f;
        p.y = yM * 100.0f;
        places.push_back(p);
    };
    add(1, tt::Kind::Camp, 0, 2, State::Clearing, 0, 0);     // the one that falls
    add(2, tt::Kind::Camp, 0, 2, State::Occupied, 300, 0);   // region 0, dug in 2
    add(3, tt::Kind::Camp, 0, 0, State::Occupied, 400, 0);   // region 0, level 0: nothing
    add(4, tt::Kind::Village, 0, 1, State::Occupied, 900, 0);  // the region's village, dug in 1
    add(5, tt::Kind::Camp, 0, 3, State::Freed, 200, 0);      // region 0, yours: left
    add(6, tt::Kind::Camp, 1, 3, State::Occupied, 100, 0);   // another region: left
    add(7, tt::Kind::Camp, 0, 1, State::Lost, 1200, 0);      // region 0, retaken, dug in 1
    std::vector<Relief> r = PressureRelief(places, 1);
    bool two = false, four = false, seven = false, others = false;
    for (const Relief& x : r) {
        two = two || (x.id == 2 && x.from == 2 && x.to == 1);
        four = four || (x.id == 4 && x.from == 1 && x.to == 0);
        seven = seven || (x.id == 7 && x.from == 1 && x.to == 0);
        others = others || x.id == 1 || x.id == 3 || x.id == 5 || x.id == 6;
    }
    Check("relief: its region's dug-in places, one level each", r.size() == 3 && two && four && seven && !others);
    places[0].region = -1;
    Check("relief: a place in no region softens nothing", PressureRelief(places, 1).empty());
    Check("relief: an unknown place", PressureRelief(places, 99).empty());

    float d = 0.0f;
    Check("unbroken: the nearest dug-in Mongol place", UnbrokenTarget(places, 1, 1500.0f, &d) == 6 && d > 99.0f &&
                                                           d < 101.0f);
    places[5].fort = 0;  // camp 6 no longer dug in: camp 2 at 300 m
    Check("unbroken: the next nearest", UnbrokenTarget(places, 1, 1500.0f, &d) == 2);
    Check("unbroken: none within reach", UnbrokenTarget(places, 1, 250.0f) == 0);
    {
        std::vector<tt::Place> few;
        tt::Place a = MakePlace(20, tt::Kind::Camp);
        a.state = State::Freed;
        tt::Place b = MakePlace(21, tt::Kind::Camp);  // yours, dug in 3 from before: skipped
        b.state = State::Freed;
        b.fort = 3;
        b.x = 5000;
        tt::Place c = MakePlace(22, tt::Kind::Camp);  // the Mongols', dug in 1, farther
        c.fort = 1;
        c.x = 12000;
        few = {a, b, c};
        Check("unbroken: a freed place is never softened", UnbrokenTarget(few, 20, 1500.0f) == 22);
    }

    const uint64_t hour = 3600000;
    Check("ceiling: the first death fortifies", DeathFortifyAllowed(0, 5000, hour));
    Check("ceiling: not again within the hour", !DeathFortifyAllowed(1000, 1000 + hour - 1, hour));
    Check("ceiling: again after an hour of play", DeathFortifyAllowed(1000, 1000 + hour, hour));
    Check("ceiling: death_every 0 is no ceiling", DeathFortifyAllowed(1000, 1001, 0));
    Check("ceiling: the verdict on the play clock", DeathVerdict(State::Occupied, 100, 120, 400, 2, false, 1000, 1000 + hour / 2,
                                                                 hour) == DeathAct::None &&
                                                        DeathVerdict(State::Occupied, 100, 120, 400, 2, false, 1000,
                                                                     1000 + hour, hour) == DeathAct::Fortify);
    Check("ceiling: the death's reason", std::string(kDeathWhy) == "Jin died in it");

    int bad = -1;
    Settings s = Parse("on\n", true, &bad);
    Check("words: the defaults", s.relief && s.deathEveryMin == 60 && !s.oldAlarm && !Level2Alarms(s) && bad == 0);
    s = Parse("no_relief death_every 15 old_alarm\n", true, &bad);
    Check("words: no_relief, death_every, old_alarm", !s.relief && s.deathEveryMin == 15 && s.oldAlarm && Level2Alarms(s) &&
                                                          bad == 0);
    Check("words: death_every clamped", Parse("death_every 9000", true).deathEveryMin == 600 &&
                                            Parse("death_every 0", true).deathEveryMin == 0);
    const std::string text = Describe(Parse("on\n", true));
    Check("describe: the new rules", text.find("softens its region") != std::string::npos &&
                                         text.find("once per place per 60 min of play") != std::string::npos &&
                                         text.find("not alarmed on approach") != std::string::npos);
}

void TestTally() {
    std::vector<tt::Place> places;
    tt::Place a = MakePlace(1, tt::Kind::Camp);
    a.fort = 1;
    tt::Place b = MakePlace(2, tt::Kind::Camp);
    b.fort = 3;
    b.state = State::Lost;
    tt::Place c = MakePlace(3, tt::Kind::Village);
    c.state = State::Freed;
    c.restore = 3;
    tt::Place d = MakePlace(4, tt::Kind::Camp);
    d.state = State::Freed;
    d.restore = 2;
    d.fort = 2;  // a freed place's old level does not count
    places = {a, b, c, d};
    const Tally t = Count(places);
    Check("tally", t.alerted == 1 && t.fortified == 0 && t.strongholds == 1 && t.people == 1 && t.shops == 1);
    Check("tally line short", TallyLine(t).size() <= 48 && TallyLine(t) == "Dug in 1/0/1  Restored 2, 1 shops");
    Check("marks", Mark(a) == " L1 alerted" && Mark(b) == " L3 stronghold" && Mark(c) == " +shops" &&
                       Mark(d) == " +people" && Mark(MakePlace(5, tt::Kind::Camp)).empty());
}

}  // namespace

void TestTesting() {
    std::vector<tt::Place> places;
    float d = -1;
    Check("nearest: none", NearestPlace(places, 0, 0, &d) == -1 && d == 0.0f);
    tt::Place a = MakePlace(1, tt::Kind::Camp);
    a.x = 10000;  // 100 m east
    tt::Place b = MakePlace(2, tt::Kind::Village);
    b.x = -3000;
    b.y = 4000;  // 50 m
    tt::Place c = MakePlace(3, tt::Kind::Fortress);
    c.y = 90000;
    places = {a, b, c};
    Check("nearest: the village 50 m away", NearestPlace(places, 0, 0, &d) == 1 && d > 49.9f && d < 50.1f);
    Check("nearest: from elsewhere", NearestPlace(places, 0, 80000, &d) == 2 && d > 99.9f && d < 100.1f);
    Check("the war table's level row: one up, past 3 back to 0",
          NextTestLevel(0) == 1 && NextTestLevel(1) == 2 && NextTestLevel(2) == 3 && NextTestLevel(3) == 0 &&
              NextTestLevel(-1) == 1);
    // A test level then a ladder visit: arriving within range starts the grow at that level.
    Settings s = Parse("on dev\n", true);
    tt::Book book;
    book.Know(a);
    Check("test level set outright", book.SetFort(1, 3));
    tt::Place got;
    Check("test level read back", book.Get(1, &got) && got.fort == 3 && got.fails == 0);
    Visit v;
    int oni = 0;
    Check("its visit at once within range", UpdateVisit(v, 150, s.rangeM) == VisitEdge::Arrived &&
                                                 GrowFor(s, got.fort, &oni) == 6 && oni == 2);
    // A test won: the book's move frees it (TakeMoves sets the level to 0 on that move).
    Check("test won: the move", book.Move(1, State::Freed, "test", 1) && book.Get(1, &got) &&
                                    got.state == State::Freed);
    Check("test won twice: refused", !book.Move(1, State::Freed, "test", 2));
    // A freed place raised by the test: freed -> raided -> lost, the lost move a failed attempt.
    Check("freed raised: raided", book.Move(1, State::Raided, "test", 3));
    Check("freed raised: lost", book.Move(1, State::Lost, "test", 4) && FailedAttempt(State::Raided, State::Lost) &&
                                    book.Get(1, &got) && MongolHeld(got.state));
    Check("range: a camp's whole area by default", Parse("on\n", true).rangeM == 300.0f);
    Check("banner level 2", LevelBanner("Farmstead", 2, s) == "Farmstead: fortified (level 2): +4 Mongols, an Oni");
    Check("banner level 1", LevelBanner("Farmstead", 1, s) == "Farmstead: alerted (level 1): +2 Mongols");
    Check("banner level 3", LevelBanner("Farmstead", 3, s) ==
                                "Farmstead: stronghold (level 3): +6 Mongols, 2 Oni, a counter wave, the fallen around it");
    Check("banner level 3 without the dead", LevelBanner("Farmstead", 3, Parse("no_dead\n", true)) ==
                                                 "Farmstead: stronghold (level 3): +6 Mongols, 2 Oni, a counter wave");
    Check("banner level 0", LevelBanner("Farmstead", 0, s) == "Farmstead: the Mongols' own garrison");
    Check("short name", ShortName("camp Farmstead 0x84D308889482BDAC") == "Farmstead" &&
                            ShortName("komatsu") == "Komatsu" && ShortName("village Azamo Bay 0x9988") == "Azamo Bay" &&
                            ShortName("place 0x12") == "Place");
}

// "A stronghold: alarmed on sight" (SightAlarm): a load or a glimpse raises nothing, a real sighting
// does and is held for a bounded time, and leaving, dying or the place's fall ends it.
struct SightRun {
    SightAlarm a;
    uint64_t t = 10000;
    int raised = 0, again = 0, glimpses = 0, ended = 0;
    SightAct last = SightAct::None;  // the last that was not None
    // `n` looks a second apart (the ladder's own pace). `alarm` -2: the game keeps what is raised
    // while somebody knows, as +0xA631E0 does.
    void Looks(int n, bool watch, int aware, int alarm = -2) {
        for (int i = 0; i < n; ++i, t += 1000) {
            const int read = alarm != -2 ? alarm : (aware > 0 && a.Holding() ? 2 : 1);
            const SightAct s = a.Look(watch, aware, read, t);
            if (s == SightAct::None) continue;
            last = s;
            raised += s == SightAct::Raise;
            again += s == SightAct::Again;
            glimpses += s == SightAct::Glimpse;
            ended += s == SightAct::Calm || s == SightAct::TimeOut || s == SightAct::GiveUp;
        }
    }
};

void TestSight() {
    const Settings def = Parse("on\n", true), old = Parse("on old_alarm\n", true);
    Check("sight: a stronghold only, by default", AlarmsOnSight(def, 3, 290.0f) && !AlarmsOnSight(def, 2, 10.0f) &&
                                                      !AlarmsOnSight(def, 1, 10.0f));
    Check("sight: level 2 with old_alarm, near", AlarmsOnSight(old, 2, 50.0f) && !AlarmsOnSight(old, 2, 70.0f));
    {
        SightRun r;  // bout 407: a save loaded in the camp, nobody knows of the onryō, for minutes
        r.Looks(300, true, 0);
        Check("sight: a load in the camp raises nothing", r.raised == 0 && r.again == 0 && !r.a.Holding());
    }
    {
        SightRun r;  // a guard cut down as he looks round
        r.Looks(5, true, 0);
        r.Looks(1, true, 1);
        r.Looks(20, true, 0);
        Check("sight: a glimpse raises nothing", r.raised == 0 && r.glimpses == 1);
    }
    {
        SightRun r;  // seen, fought for 60 s: raised once, the game keeps it, never written again
        r.Looks(1, true, 1);
        Check("sight: not on the first look", r.raised == 0);
        r.Looks(60, true, 3);
        Check("sight: a real sighting raises it once", r.raised == 1 && r.again == 0);
        Check("sight: the hold is bounded", r.ended == 1 && r.last == SightAct::TimeOut && !r.a.Holding());
        r.Looks(3, true, 0);  // out of their sight for a moment
        r.Looks(30, true, 2);
        Check("sight: the same fight is not a new sighting", r.raised == 1);
        r.Looks(6, true, 0);  // they lost him
        r.Looks(3, true, 1);
        Check("sight: seen again after they lost him: a new alarm", r.raised == 2);
    }
    {
        SightRun r;  // the game puts it back though somebody knows: a bounded number of writes
        r.Looks(120, true, 2, 1);
        Check("sight: never fought for ever", r.raised == 1 && r.again == kAgainMost && r.last == SightAct::GiveUp);
    }
    {
        SightRun r;  // everyone who knew is dead: the game's to put down
        r.Looks(4, true, 1);
        r.Looks(3, true, 0);
        Check("sight: nobody knows: nothing written", r.raised == 1 && r.again == 0 && r.ended == 0);
        r.Looks(4, true, 0);
        Check("sight: calm after 5 s", r.ended == 1 && r.last == SightAct::Calm);
    }
    {
        SightRun r;  // the onryō dies, leaves, a menu, a cutscene, or the place falls
        r.Looks(4, true, 2);
        Check("sight: stop says a hold was under way", r.a.Stop() && !r.a.Stop() && !r.a.Holding());
        r.Looks(60, true, 2, 1);
        Check("sight: after a stop nothing is written while they still know", r.raised == 1 && r.again == 0);
        SightRun q;
        q.Looks(1, true, 1);
        Check("sight: stop before the alarm: nothing to say", !q.a.Stop());
        q.Looks(3, true, 1);
        Check("sight: and it can still be seen", q.raised == 1);
    }
    {
        SightRun r;  // a hold goes on when the place is no longer watched (level 2 past `alarm` m)
        r.Looks(3, true, 1);
        r.Looks(3, false, 1);
        Check("sight: not cut off at the distance's line", r.a.Holding() && r.raised == 1);
        SightRun q;
        q.Looks(30, false, 2);
        Check("sight: not watched: never raised", q.raised == 0);
    }
    {
        Visit v;  // a new visit starts afresh
        UpdateVisit(v, 100, 300);
        v.sight.Look(true, 1, 1, 1000);
        v.sight.Look(true, 1, 1, 2000);
        Check("sight: held in the visit", v.sight.Holding());
        UpdateVisit(v, 400, 300);
        Check("sight: leaving ends it", v.sight.Stop());
        Check("sight: a new visit", UpdateVisit(v, 100, 300) == VisitEdge::Arrived && !v.sight.Holding() && !v.sight.Stop());
    }
    // A death's verdict on the held alarm: the load blip (held 1, read 2) is no alarm.
    tsv::alarmhold::PlaceAlarm p;
    p.Note(1, 1000);
    p.Note(2, 1500);
    Check("death: a blip is no alarm", DeathVerdict(State::Occupied, 100, 120, 400, p.Held(), false, 0, 1000, 600000) ==
                                           DeathAct::None);
    for (uint64_t t = 2000; t <= 3500; t += 500) p.Note(2, t);
    Check("death: a held alarm is", DeathVerdict(State::Occupied, 100, 120, 400, p.Held(), false, 0, 1000, 600000) ==
                                        DeathAct::Fortify);
}

int main() {
    TestSight();
    TestWords();
    TestTesting();
    TestTowns();
    TestDeath();
    TestLadder();
    TestRestore();
    TestBook();
    TestTally();
    TestPressure();
    std::printf("fortress_react_selftest: %d checks, %d failures\n", g_checks, g_failures);
    return g_failures == 0 ? 0 : 1;
}
