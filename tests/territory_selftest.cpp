// Offline checks for the Big Crunch's map model (src/game/Territory.h): legal moves, counts,
// listeners, and the save text round trip.
//   build\bin\territory_selftest.exe

#include <cstdio>
#include <sstream>
#include <string>
#include <vector>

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

using namespace tsv::territory;

Place MakePlace(uint64_t id, Kind k, int region) {
    Place p;
    p.id = id;
    p.name = "place " + std::to_string(id);
    p.kind = k;
    p.region = region;
    return p;
}

void TestMoves() {
    Check("occupied->clearing", CanMove(State::Occupied, State::Clearing));
    Check("occupied->freed", CanMove(State::Occupied, State::Freed));
    Check("occupied->raided refused", !CanMove(State::Occupied, State::Raided));
    Check("freed->raided", CanMove(State::Freed, State::Raided));
    Check("freed->lost refused (a raid comes first)", !CanMove(State::Freed, State::Lost));
    Check("raided->freed (held)", CanMove(State::Raided, State::Freed));
    Check("raided->lost", CanMove(State::Raided, State::Lost));
    Check("lost->clearing", CanMove(State::Lost, State::Clearing));
}

void TestBook() {
    Book b;
    b.Know(MakePlace(1, Kind::Camp, 0));
    b.Know(MakePlace(2, Kind::Village, 0));
    Check("two occupied", b.Count(State::Occupied) == 2);

    std::vector<Change> seen;
    b.Listen([&](const Change& c) { seen.push_back(c); });

    Check("unknown refused", !b.Move(9, State::Freed, "x", 10));
    Check("illegal refused", !b.Move(1, State::Raided, "x", 10));
    Check("no listener on refusal", seen.empty());

    Check("free camp", b.Move(1, State::Freed, "camp cleared", 100));
    Check("listener saw it", seen.size() == 1 && seen[0].from == State::Occupied &&
                                 seen[0].to == State::Freed && seen[0].why == "camp cleared");
    Place p;
    Check("get", b.Get(1, &p) && p.state == State::Freed && p.timesFreed == 1 && p.changedMs == 100);

    Check("raid", b.Move(1, State::Raided, "raid", 200));
    Check("held", b.Move(1, State::Freed, "raid beaten", 300));
    b.Get(1, &p);
    Check("holding a raid doesn't count as freeing again", p.timesFreed == 1);
    Check("raid again", b.Move(1, State::Raided, "raid", 400));
    Check("lost", b.Move(1, State::Lost, "raid lost", 500));
    b.Get(1, &p);
    Check("times lost", p.timesLost == 1);

    // Know() refreshes facts and keeps state.
    Place renamed = MakePlace(1, Kind::Camp, 3);
    renamed.name = "renamed";
    b.Know(renamed);
    b.Get(1, &p);
    Check("know keeps state", p.state == State::Lost && p.name == "renamed" && p.region == 3);
}

void TestSaveLoad() {
    Book a;
    a.Know(MakePlace(11, Kind::Camp, 1));
    a.Know(MakePlace(12, Kind::Village, 1));
    a.Move(11, State::Freed, "x", 5);
    a.Move(12, State::Clearing, "x", 6);
    const std::string text = a.Save();

    Book b;
    b.Know(MakePlace(11, Kind::Camp, 1));
    const int skipped = b.Load(text + "garbage line\n12 nonsense 0 0 0\n");
    Check("bad lines skipped", skipped == 2);
    Place p;
    Check("state restored", b.Get(11, &p) && p.state == State::Freed && p.timesFreed == 1);
    Check("unknown added", b.Get(12, &p) && p.state == State::Clearing);
    Check("round trip", b.Save() == text);

    Book c;
    Check("crlf + no header", c.Load("7 freed 1 0 9\r\n") == 0 && c.Count(State::Freed) == 1);
}

// docs/MACRO-LOOP.md 2.1: every state, level and restore stage to its phase.
void TestPhases() {
    const State states[] = {State::Occupied, State::Clearing, State::Freed, State::Raided, State::Lost};
    int wrong = 0;
    for (State s : states) {
        for (int fort = 0; fort <= 3; ++fort) {
            for (int restore = 0; restore <= 3; ++restore) {
                Phase want = Phase::Held;
                switch (s) {
                    case State::Occupied:
                        want = fort == 0 ? Phase::Held : fort == 1 ? Phase::DugIn1 : fort == 2 ? Phase::DugIn2 : Phase::DugIn3;
                        break;
                    case State::Clearing: want = Phase::Contested; break;
                    case State::Freed: want = restore <= 1 ? Phase::Freed : restore == 2 ? Phase::Restored : Phase::Thriving; break;
                    case State::Raided: want = Phase::UnderThreat; break;
                    case State::Lost: want = Phase::Retaken; break;
                }
                if (PhaseOf(s, fort, restore) != want) {
                    ++wrong;
                    std::printf("  phase of %s fort %d restore %d: %s\n", StateName(s), fort, restore,
                                PhaseName(PhaseOf(s, fort, restore)));
                }
            }
        }
    }
    Check("phases: all 80 combinations", wrong == 0);
    Check("phases: out-of-range levels", PhaseOf(State::Occupied, 7, 0) == Phase::DugIn3 &&
                                             PhaseOf(State::Occupied, -1, 0) == Phase::Held &&
                                             PhaseOf(State::Freed, 0, 9) == Phase::Thriving);
    Check("phases: the names", std::string(PhaseName(Phase::DugIn2)) == "Dug in 2" &&
                                   std::string(PhaseName(Phase::UnderThreat)) == "Under threat" &&
                                   std::string(PhaseName(Phase::Retaken)) == "Retaken");
    Check("phases: who holds", HolderOf(Phase::DugIn3) == Holder::Mongols && HolderOf(Phase::Retaken) == Holder::Mongols &&
                                   HolderOf(Phase::Contested) == Holder::Nobody && HolderOf(Phase::Thriving) == Holder::You &&
                                   HolderOf(Phase::UnderThreat) == Holder::Raid);
    Check("phases: production", ProductionOf(Phase::Freed) == 0.5f && ProductionOf(Phase::Restored) == 1.0f &&
                                    ProductionOf(Phase::Thriving) == 1.5f && ProductionOf(Phase::UnderThreat) == 0.0f &&
                                    ProductionOf(Phase::Retaken) == 0.0f);
    std::vector<Place> places;
    Place a = MakePlace(1, Kind::Camp, 0);
    places.push_back(a);
    a.id = 2;
    a.fort = 2;
    places.push_back(a);
    a.id = 3;
    a.state = State::Freed;
    a.restore = 3;
    places.push_back(a);
    const PhaseCount c = CountPhases(places);
    Check("phases: counted", c.Of(Phase::Held) == 1 && c.Of(Phase::DugIn2) == 1 && c.DugIn() == 1 && c.Yours() == 1 &&
                                 c.Of(Phase::Thriving) == 1);
    Check("phases: the log line", PhaseLine(c) == "1 held, 1 dug in (0/1/0), 0 contested, 0 freed, 0 restored, 1 thriving, "
                                                  "0 under threat, 0 retaken");
}

// Book v3 (MACRO-LOOP.md 2.4): three appended fields, both directions.
void TestV3() {
    Book a;
    a.Know(MakePlace(1, Kind::Village, 0));
    a.Know(MakePlace(2, Kind::Camp, 0));
    a.Move(1, State::Freed, "x", 5);
    a.SetFort(2, 2);
    const uint64_t rev = a.Revision();
    Check("v3: stock set", a.SetStock(1, 3600000) && a.Revision() > rev);
    Check("v3: heat clamped", a.SetHeat(1, 250000) && !a.SetHeat(9, 1));
    const uint64_t rev2 = a.Revision();
    Check("v3: a visit is no change of the record", a.SetLastVisit(1, 777) && a.Revision() == rev2 && !a.SetLastVisit(9, 1));
    Place p;
    Check("v3: fields kept", a.Get(1, &p) && p.stockMs == 3600000 && p.heatMilli == 100000 && p.lastVisitMs == 777);
    const std::string v3 = a.Save();
    Check("v3: saved as version 3", v3.rfind("territory 3\n", 0) == 0);
    Check("v3: the line", v3.find("\n1 freed 1 0 5 0 0 0 3600000 100000 777\n") != std::string::npos);
    Book b;
    Check("v3: loads", b.Load(v3) == 0 && b.Get(1, &p) && p.stockMs == 3600000 && p.heatMilli == 100000 &&
                           p.lastVisitMs == 777 && b.Get(2, &p) && p.fort == 2 && p.stockMs == 0);
    Check("v3: round trip", b.Save() == v3);
    // A v2 file into v3: the new fields 0 (and a v2 line resets them on a known place).
    Check("v2 into v3", b.Load("territory 2\n1 freed 1 0 5 0 1 0\n") == 0 && b.Get(1, &p) && p.restore == 1 &&
                            p.stockMs == 0 && p.heatMilli == 0 && p.lastVisitMs == 0);
    Book c;
    Check("v3: negative heat clamped", c.Load("territory 3\n4 freed 1 0 5 0 0 0 10 -5 3\n") == 0 && c.Get(4, &p) &&
                                           p.heatMilli == 0 && p.stockMs == 10 && p.lastVisitMs == 3);
    Check("v3: a line cut short keeps v2's", c.Load("4 freed 1 0 5 1 2 3 99\n") == 0 && c.Get(4, &p) && p.fort == 1 &&
                                                 p.restore == 2 && p.fails == 3 && p.stockMs == 0);
    // A v3 file read as the v2 reader does (eight fields with >>, the rest ignored, a "territory "
    // header skipped).
    std::istringstream in(v3);
    std::string line;
    int read = 0, wrong = 0;
    bool header = false;
    while (std::getline(in, line)) {
        if (!header) {
            header = true;
            if (line.rfind("territory ", 0) == 0) continue;
        }
        std::istringstream ls(line);
        uint64_t id = 0, ms = 0;
        std::string st;
        int freed = 0, lost = 0, fort = -1, restore = -1, fails = -1;
        State s;
        if (ls >> id >> st >> freed >> lost >> ms >> fort >> restore >> fails && StateFromName(st, &s)) {
            read += (id == 1 && s == State::Freed && fort == 0) || (id == 2 && fort == 2);
        } else {
            ++wrong;
        }
    }
    Check("v3 into a v2 reader", read == 2 && wrong == 0);
}

// The first place read is kept (a marker can follow the onryō after a reload mid-fight).
void TestFirstPlace() {
    Book b;
    Place p = MakePlace(5, Kind::Camp, 0);
    p.x = 0;
    p.y = 0;
    Check("first place: an unplaced reading", b.Know(p) < 0.0f);
    Place q;
    Check("first place: not placed yet", b.Get(5, &q) && !q.placed);
    p.x = 10000;
    p.y = 20000;
    Check("first place: the first real one taken", b.Know(p) < 0.0f && b.Get(5, &q) && q.placed && q.x == 10000 &&
                                                       q.y == 20000);
    p.x = 10000 + 9000;
    const float drift = b.Know(p);
    Check("first place: a later reading does not move it", b.Get(5, &q) && q.x == 10000 && drift > 89.0f && drift < 91.0f);
    p.name = "renamed";
    b.Know(p);
    Check("first place: its other facts still refresh", b.Get(5, &q) && q.name == "renamed");
    Check("first place: (0, 0) is not a place", !Book::RealSpot(0, 0) && !Book::RealSpot(0.5f, -0.5f) &&
                                                     Book::RealSpot(-120000, 5) && !Book::RealSpot(1.0e9f, 0));
}

// The economy's hold on the stock: the phase and the stock read and changed in one step.
// A place first read beside the player, then surely known: moved (LiberationPeople.h KnownPlaces).
void TestSetPlace() {
    Book b;
    Place p;
    p.id = 7;
    p.x = 100.0f, p.y = 200.0f, p.z = 3.0f;
    b.Know(p);
    Check("set place: moved", b.SetPlace(7, 9000.0f, 8000.0f, 5.0f) && b.Get(7, &p) && p.x == 9000.0f && p.y == 8000.0f);
    Check("set place: the origin is no place", !b.SetPlace(7, 0.0f, 0.0f, 0.0f) && b.Get(7, &p) && p.x == 9000.0f);
    Check("set place: not known", !b.SetPlace(8, 9000.0f, 8000.0f, 5.0f));
}

void TestStock() {
    Book b;
    b.Know(MakePlace(1, Kind::Village, 0));
    b.Move(1, State::Freed, "x", 1);
    Place p;
    uint64_t rev = b.Revision();
    Check("stock: grown", b.GrowStock(1, [](const Place& q, uint64_t* s) { *s += q.state == State::Freed ? 500 : 0; }) &&
                              b.Get(1, &p) && p.stockMs == 500);
    Check("stock: growing is no change of the war's record", b.Revision() == rev);
    uint64_t took = 0;
    Check("stock: taken", b.TakeStock(1, [&](const Place&, uint64_t* s) {
        took = *s;
        *s = 0;
    }) && took == 500 && b.Get(1, &p) && p.stockMs == 0);
    Check("stock: taking it is a change", b.Revision() == rev + 1);
    rev = b.Revision();
    b.TakeStock(1, [](const Place&, uint64_t*) {});
    Check("stock: a refusal is not", b.Revision() == rev);
    Check("stock: unknown places", !b.TakeStock(9, [](const Place&, uint64_t*) {}) &&
                                       !b.GrowStock(9, [](const Place&, uint64_t*) {}));
}

}  // namespace

int main() {
    TestSetPlace();
    TestStock();
    TestMoves();
    TestBook();
    TestSaveLoad();
    TestPhases();
    TestV3();
    TestFirstPlace();
    std::printf("territory_selftest: %d checks, %d failures\n", g_checks, g_failures);
    return g_failures == 0 ? 0 : 1;
}
