// Offline checks for the Big Crunch's occupation (src/game/Occupation.h): crunch_occupy.txt,
// which Occupied-kind missions are requested Available, the dump's CSV, the load watch and the
// L3+R3 hold.
//
//   build\bin\occupation_selftest.exe

#include <cstdio>
#include <cstring>
#include <string>
#include <vector>

#include "game/Occupation.h"

using namespace tsv::occupation;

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

Task MakeTask(uint64_t id, int32_t state, uintptr_t ptr = 0x1000) {
    Task t;
    t.set = true;
    t.read = true;
    t.ptr = ptr + static_cast<uintptr_t>(id);
    t.id = id;
    t.state = state;
    t.slot = static_cast<int16_t>(id & 0x7FFF);
    return t;
}

// A location whose Occupied-kind mission is `id` in `state` (no mission when id is 0).
Location Place(uint64_t id, int32_t state, int32_t kind = 5, uint32_t classId = 0x116) {
    Location l;
    l.classId = classId;
    l.kind = kind;
    l.dataRead = true;
    if (id) l.task[kOccupied] = MakeTask(id, state);
    return l;
}

void TestParse() {
    Settings off = Parse("", false);
    Check("parse: no file is off", !off.on);
    Settings on = Parse("", true);
    Check("parse: an empty file is on", on.on && !on.dry && !on.all && !on.shared);
    Check("parse: the default delay", on.delayMs == 5000);
    Check("parse: 'off' turns it off", !Parse("off\n", true).on);
    Check("parse: words are case-blind", Parse("ALL Dry", true).all && Parse("ALL Dry", true).dry);
    int bad = 0;
    Settings s = Parse("\xEF\xBB\xBF# the owner's test\nskip 0x1A2B 42, 0xffff\nonly 7\nkinds 3 9\n"
                       "delay 2.5\nshared\nnonsense\n",
                       true, &bad);
    Check("parse: a UTF-8 mark and comments", s.on);
    Check("parse: skip ids, hex and decimal", s.skip.size() == 3 && s.skip.count(0x1A2B) &&
                                                  s.skip.count(42) && s.skip.count(0xFFFF));
    Check("parse: only ids", s.only.size() == 1 && s.only.count(7));
    Check("parse: kinds", s.kinds.size() == 2 && s.kinds.count(3) && s.kinds.count(9));
    Check("parse: delay in seconds", s.delayMs == 2500);
    Check("parse: shared", s.shared);
    Check("parse: one word not understood", bad == 1);
    Settings big = Parse("skip 0xFEDCBA9876543210", true);
    Check("parse: a 64-bit id", big.skip.count(0xFEDCBA9876543210ull) == 1);
    Settings badDelay = Parse("delay x", true, &bad);
    Check("parse: a bad delay is kept at the default", badDelay.delayMs == 5000 && bad == 1);
    Settings ids = Parse("skip 12 all 13", true);
    Check("parse: a word ends the list", ids.all && ids.skip.size() == 1 && ids.skip.count(12));
}

void TestPlan() {
    Settings s = Parse("", true);
    std::vector<Location> locs = {
        Place(0x10, kUnavailable),  // 0: requested
        Place(0x11, kLocked),       // 1: requested
        Place(0x12, kAvailable),    // 2: in play
        Place(0x13, kActive),       // 3: in play
        Place(0x14, kComplete),     // 4: freed, left
        Place(0, 0),                // 5: no mission
        Place(0x16, 7),             // 6: a state not understood
    };
    Plan p = PlanOccupation(locs, s);
    Check("plan: the unavailable and locked ones", p.changes.size() == 2 &&
                                                       p.changes[0].id == 0x10 &&
                                                       p.changes[1].id == 0x11);
    Check("plan: from their state", p.changes[0].from == kUnavailable && p.changes[1].from == kLocked);
    Check("plan: verdicts", p.verdict[2] == Why::InPlay && p.verdict[3] == Why::InPlay &&
                                p.verdict[4] == Why::Freed && p.verdict[5] == Why::NoTask &&
                                p.verdict[6] == Why::Unknown);
    Check("plan: counts", p.count[static_cast<int>(Why::Request)] == 2 &&
                              p.count[static_cast<int>(Why::InPlay)] == 2);
    Check("plan: the task pointer is the slot's", p.changes[0].task == locs[0].task[kOccupied].ptr);

    // Completed tasks are never touched without "all"; with it they are re-occupied.
    Settings all = Parse("all", true);
    Plan pa = PlanOccupation(locs, all);
    Check("plan: all re-occupies the freed", pa.changes.size() == 3 && pa.verdict[4] == Why::Reoccupy);
    Check("plan: all still leaves those in play", pa.verdict[2] == Why::InPlay);

    // Unread tasks are left.
    std::vector<Location> unread = {Place(0x20, kUnavailable)};
    unread[0].task[kOccupied].read = false;
    Check("plan: an unreadable task is left",
          PlanOccupation(unread, s).changes.empty() &&
              PlanOccupation(unread, s).verdict[0] == Why::Unreadable);
    unread[0].task[kOccupied].read = true;
    unread[0].task[kOccupied].state = kUnread;
    Check("plan: an unread state is left", PlanOccupation(unread, s).changes.empty());
}

void TestStoryGuards() {
    Settings s = Parse("", true);
    // A task two map locations register (a region's or the story's): left, unless "shared".
    std::vector<Location> two = {Place(0x30, kUnavailable), Place(0x30, kUnavailable),
                                 Place(0x31, kUnavailable)};
    Plan p = PlanOccupation(two, s);
    Check("story: a shared task is left", p.changes.size() == 1 && p.changes[0].id == 0x31 &&
                                              p.verdict[0] == Why::Shared &&
                                              p.verdict[1] == Why::Shared);
    Plan ps = PlanOccupation(two, Parse("shared", true));
    Check("story: shared lets it through, once", ps.changes.size() == 2 &&
                                                     ps.verdict[1] == Why::Duplicate);
    // A nav painting that shares its place's mission does not make it shared.
    std::vector<Location> painted = {Place(0x32, kUnavailable),
                                     Place(0x32, kUnavailable, 5, 0x117)};
    Plan pp = PlanOccupation(painted, s);
    Check("story: a painting does not count as sharing",
          pp.changes.size() == 1 && pp.verdict[1] == Why::Duplicate);
    // The same task in the NotOccupied or replay slot: left.
    std::vector<Location> same = {Place(0x40, kUnavailable), Place(0x41, kUnavailable)};
    same[0].task[kNotOccupied] = MakeTask(0x40, kUnavailable);
    same[1].task[kReplay] = MakeTask(0x41, kUnavailable);
    Plan pm = PlanOccupation(same, s);
    Check("story: a task in two slots is left", pm.changes.empty() &&
                                                    pm.verdict[0] == Why::SameAsOther &&
                                                    pm.verdict[1] == Why::SameAsOther);
    // Only the Occupied-kind slot is ever requested.
    std::vector<Location> other(1);
    other[0].classId = 0x116;
    other[0].task[kNotOccupied] = MakeTask(0x50, kUnavailable);
    other[0].task[kReplay] = MakeTask(0x51, kUnavailable);
    Check("story: NotOccupied and replay missions are never requested",
          PlanOccupation(other, Parse("all shared", true)).changes.empty());
    // skip, only, kinds.
    std::vector<Location> three = {Place(0x60, kUnavailable, 3), Place(0x61, kUnavailable, 4),
                                   Place(0x62, kUnavailable, 4)};
    Plan skip = PlanOccupation(three, Parse("skip 0x60", true));
    Check("story: skip", skip.changes.size() == 2 && skip.verdict[0] == Why::Skipped);
    Plan only = PlanOccupation(three, Parse("only 0x61", true));
    Check("story: only", only.changes.size() == 1 && only.changes[0].id == 0x61 &&
                             only.verdict[2] == Why::NotOnly);
    Plan kinds = PlanOccupation(three, Parse("kinds 3", true));
    Check("story: kinds", kinds.changes.size() == 1 && kinds.changes[0].id == 0x60 &&
                              kinds.verdict[1] == Why::OtherKind);
    Plan skipAll = PlanOccupation({Place(0x70, kComplete)}, Parse("all skip 0x70", true));
    Check("story: skip wins over all", skipAll.changes.empty());
}

void TestCsv() {
    std::vector<Location> locs = {Place(0x80, kAvailable), Place(0, 0)};
    locs[0].occupied = 1;
    locs[0].occupiedRead = true;
    locs[0].label = 0x1234;
    locs[1].task[kNotOccupied] = MakeTask(0x81, kComplete);
    std::vector<Roster> rosters(3);
    for (Roster& r : rosters) {
        r.owner = MakeTask(0x80, kAvailable);
        r.countsRead = true;
    }
    rosters[0].total = 6;
    rosters[0].undefeated = 6;
    rosters[1].total = 2;
    rosters[1].undefeated = 0;
    rosters[1].dead = 2;
    rosters[2].owner = Task();  // no owner
    const std::string csv = Csv(locs, rosters);
    Check("csv: the header first", csv.rfind(CsvHeader(), 0) == 0);
    Check("csv: a location by its Occupied task",
          csv.find("loc:0x0000000000000080,dest,5,1,-,-,0x0000000000000080,2,-,-,"
                   "0x0000000000001234,") != std::string::npos);
    Check("csv: else by its NotOccupied task", csv.find("\nloc0:0x0000000000000081,") != std::string::npos);
    Check("csv: rosters by their task, numbered", csv.find("\nroster:0x0000000000000080,roster,") !=
                                                       std::string::npos &&
                                                   csv.find("\nroster:0x0000000000000080#2,roster,") !=
                                                       std::string::npos);
    Check("csv: a roster's counts", csv.find(",6,6,0\n") != std::string::npos &&
                                        csv.find(",2,0,2\n") != std::string::npos);
    Check("csv: a roster with no task", csv.find("\nroster:-,roster,") != std::string::npos);
    // Every row has the header's number of fields.
    size_t fields = 1;
    for (char c : std::string(CsvHeader())) fields += c == ',';
    bool even = true;
    size_t at = 0;
    while (at < csv.size()) {
        const size_t end = csv.find('\n', at);
        size_t n = 1;
        for (size_t i = at; i < end; ++i) n += csv[i] == ',';
        even = even && n == fields;
        at = end + 1;
    }
    Check("csv: every row has every field", even);
    // The same objects in another order give the same text (two dumps diff cleanly).
    std::vector<Location> back(locs.rbegin(), locs.rend());
    std::vector<Roster> rback(rosters.rbegin(), rosters.rend());
    Check("csv: the order of the walk does not matter", Csv(back, rback) == csv);
    // A location with no task: its label and place.
    Location bare;
    bare.label = 0x99;
    bare.posRead = true;
    bare.pos[0] = 10.4f;
    bare.pos[1] = -2.6f;
    Check("csv: a bare location by label and place",
          LocationKey(bare) == "place:0x0000000000000099:10:-3:0");
}

void TestTaskLine() {
    Task t = MakeTask(0xAB, kLocked);
    t.headRead = true;
    t.head[0] = 0xAB;
    const std::string line = TaskLine("occupied", t, true);
    Check("taskline: id and state", line.find("occupied=0x00000000000000AB state=1(Locked)") == 0);
    Check("taskline: the head in hex", line.find(" head=AB00") != std::string::npos &&
                                           line.size() > kHeadBytes * 2);
    Check("taskline: none", TaskLine("replay", Task(), true) == "replay=none");
    Check("state names", std::string(StateName(kComplete)) == "Complete" &&
                             std::string(StateName(9)) == "unknown");
}

void TestLoadWatch() {
    LoadWatch w;
    Check("load: nothing without Jin", !w.Update(1000, 0, true, true, 5000));
    Check("load: a Jin starts the wait", !w.Update(2000, 0xA0000, true, true, 5000));
    Check("load: not before the delay", !w.Update(6999, 0xA0000, true, true, 5000));
    Check("load: once the world has settled", w.Update(7000, 0xA0000, true, true, 5000));
    Check("load: once only", !w.Update(20000, 0xA0000, true, true, 5000) && w.loads == 1);
    // A new Jin (a load): again, and a menu or a cutscene restarts the wait.
    Check("load: a new Jin", !w.Update(30000, 0xB0000, true, true, 5000));
    Check("load: a menu breaks the wait", !w.Update(33000, 0xB0000, true, false, 5000));
    Check("load: it waits again", !w.Update(34000, 0xB0000, true, true, 5000) &&
                                      !w.Update(38999, 0xB0000, true, true, 5000));
    Check("load: then fires", w.Update(39000, 0xB0000, true, true, 5000) && w.loads == 2);
    Check("load: not ready is no load", !w.Update(50000, 0xC0000, false, true, 0) &&
                                            w.Update(50001, 0xC0000, true, true, 0));
    // Jin gone, then the same address back: still a load.
    LoadWatch r;
    r.Update(0, 0xA0000, true, true, 0);
    r.Update(1, 0, false, false, 0);
    Check("load: the same Jin after none", r.Update(2, 0xA0000, true, true, 0) && r.loads == 2);
}

void TestHold() {
    Hold h;
    Check("hold: not at once", !h.Update(true, 100, 1000));
    Check("hold: after a second", h.Update(true, 1100, 1000));
    Check("hold: once a hold", !h.Update(true, 5000, 1000));
    Check("hold: let go", !h.Update(false, 5100, 1000));
    Check("hold: again", !h.Update(true, 5200, 1000) && h.Update(true, 6200, 1000));
    Hold q;
    Check("hold: a short press is nothing", !q.Update(true, 0, 1000) && !q.Update(false, 500, 1000) &&
                                                 !q.Update(true, 600, 1000) &&
                                                 !q.Update(true, 1500, 1000));
}

void TestLayout() {
    Check("layout: kinds 0..0x2F", KindInRange(0) && KindInRange(0x2F) && !KindInRange(0x30) &&
                                       !KindInRange(-1));
    Check("layout: a few bad is fine", !LayoutLooksWrong(100, 5));
    Check("layout: a quarter bad is not", LayoutLooksWrong(60, 40));
    Check("layout: too few to judge", !LayoutLooksWrong(2, 3));
}

}  // namespace

void TestNode() {
    // A warcamp's liberation node as the owner's dump 40 has its head: type 0 at +8, slot 0x442
    // at +0xA, runtime index 0x3493 at +0x32, mission kind 20 (Warcamp) at +0x40.
    Task t;
    t.set = t.read = t.headRead = true;
    const uint8_t head[0x48] = {0x45, 0x46, 0x01, 0x02, 0xC2, 0x72, 0xD9, 0x84, 0x00, 0x00, 0x42, 0x04, 0xFF, 0xFF,
                                0x00, 0x00, 0xC7, 0xDB, 0xC7, 0xC3, 0x00, 0x11, 0xD5, 0x48, 0xC3, 0x1D, 0x8B, 0x45,
                                0x00, 0x00, 0x00, 0x00, 0,    0,    0,    0,    0,    0,    0,    0,    0,    0,
                                0,    0,    0,    0,    0,    0,    0x01, 0x00, 0x93, 0x34, 0xA8, 0x34, 0x93, 0x34,
                                0xA9, 0x34, 0,    0,    0,    0,    0,    0,    0x14, 0x00, 0x00, 0x00, 0x04, 0x00,
                                0x00, 0x00};
    std::memcpy(t.head, head, sizeof(head));
    Check("node: the mission kind at +0x40", NodeMissionKind(t) == 20);
    Check("node: the runtime index at +0x32", NodeIndex(t) == 0x3493);
    t.head[kNodeType] = 1;
    Check("node: not a task node", NodeIndex(t) == -1);
    t.headRead = false;
    Check("node: not read", NodeMissionKind(t) == -1 && NodeIndex(t) == -1);
    Task none;
    Check("node: none", NodeMissionKind(none) == -1 && NodeIndex(none) == -1);
}

int main() {
    TestParse();
    TestPlan();
    TestStoryGuards();
    TestCsv();
    TestTaskLine();
    TestLoadWatch();
    TestHold();
    TestLayout();
    TestNode();
    std::printf("occupation_selftest: %d checks, %d failures\n", g_checks, g_failures);
    return g_failures == 0 ? 0 : 1;
}
