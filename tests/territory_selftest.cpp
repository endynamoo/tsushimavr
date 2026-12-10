// Offline checks for the Big Crunch's map model (src/game/Territory.h): legal moves, counts,
// listeners, and the save text round trip.
//   build\bin\territory_selftest.exe

#include <cstdio>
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

}  // namespace

int main() {
    TestMoves();
    TestBook();
    TestSaveLoad();
    std::printf("territory_selftest: %d checks, %d failures\n", g_checks, g_failures);
    return g_failures == 0 ? 0 : 1;
}
