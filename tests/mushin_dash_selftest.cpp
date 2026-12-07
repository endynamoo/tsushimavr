// Offline checks for Mushin's first dash and groups (src/game/Mushin.h PlanDash, OwnDash.h
// SlackMs; the owner, 2026-12-07: "double it or triple it ... But account for enemies that are
// closely grouped together. This is really only more for the first dash in to close the
// distance"): the first dash's longer reach, the edge of a group met on the way, the stop short of
// a group beyond reach, the long dash's time, and mushin.txt's "reach first".
//
//   build\bin\mushin_dash_selftest.exe

#include <cmath>
#include <cstdio>

#include "game/Mushin.h"

using namespace tsv::mushin;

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

bool Near(float a, float b, float tolerance = 0.5f) { return std::fabs(a - b) < tolerance; }

constexpr float kReach = kReachDefault;            // 8 m
constexpr float kFirst = kReachFirstDefault;       // 20 m
const uintptr_t kWho[8] = {0x100, 0x200, 0x300, 0x400, 0x500, 0x600, 0x700, 0x800};

DashPlan Plan(const Foe* foes, int n, bool first, const StruckList& struck = StruckList()) {
    return PlanDash(foes, kWho, n, struck, true, 0.0f, kReach, kFirst, first);
}

void TestReach() {
    const Foe one[] = {{1500.0f, 0.0f}};
    DashPlan p = Plan(one, 1, true);
    Check("reach: the first dash reaches 15 m", p.pick == 0 && p.kind == DashKind::Normal &&
                                                     Near(p.apart, 1500.0f));
    p = Plan(one, 1, false);
    Check("reach: a later dash does not", p.pick < 0 && p.kind == DashKind::None);
    const Foe far[] = {{2100.0f, 0.0f}};
    Check("reach: not past reach first", Plan(far, 1, true).pick < 0);
    const Foe near[] = {{600.0f, 0.0f}};
    Check("reach: within 8 m both", Plan(near, 1, true).pick == 0 && Plan(near, 1, false).pick == 0);
    const Foe behind[] = {{-1000.0f, 0.0f}};
    Check("reach: never behind", Plan(behind, 1, true).pick < 0);
}

void TestGroup() {
    // Beyond reach, another 2 m beside him: stop short, outside the group.
    const Foe group[] = {{1500.0f, 0.0f}, {1600.0f, 200.0f}, {1700.0f, -150.0f}};
    DashPlan p = Plan(group, 3, true);
    Check("group: beyond reach, stops short", p.pick == 0 && p.kind == DashKind::Short &&
                                                  p.crowd == 2 && p.stopAt == kStandoffCm);
    Check("group: short of the group's radius", kStandoffCm > kGroupCm);
    // A later dash into the same group (now within reach): the strike.
    const Foe close[] = {{450.0f, 0.0f}, {550.0f, 200.0f}};
    p = Plan(close, 2, false);
    Check("group: later, the strike", p.pick == 0 && p.kind == DashKind::Normal);
    // A first dash within reach into a group: as before, the strike.
    p = Plan(close, 2, true);
    Check("group: within reach the first is the strike", p.pick == 0 && p.kind == DashKind::Normal &&
                                                             p.crowd == 1);
    // Apart (over 3 m from each other): no group.
    const Foe apart[] = {{1500.0f, 0.0f}, {1500.0f, 700.0f}};
    p = Plan(apart, 2, true);
    Check("group: 7 m apart is no group", p.kind == DashKind::Normal && p.crowd == 0);
    // One already struck is no group.
    StruckList struck;
    struck.Add(kWho[1]);
    p = Plan(group, 2, true, struck);
    Check("group: the struck are left out", p.kind == DashKind::Normal && p.crowd == 0);
}

void TestEdge() {
    // The nearest in front at 15 m; one beside the way (2.8 m off it, 2.5 m along, outside the
    // 45 degree cone): he is met first, the dash goes to him.
    const Foe way[] = {{1500.0f, 0.0f}, {250.0f, 280.0f}};
    DashPlan p = Plan(way, 2, true);
    Check("edge: the one on the way is struck first",
          p.pick == 1 && p.kind == DashKind::Edge && p.wanted == 0 && Near(p.apart, 375.4f));
    Check("edge: later dashes do not look", Plan(way, 2, false).pick < 0);
    // Several on the way: the first met.
    const Foe two[] = {{1500.0f, 0.0f}, {250.0f, 280.0f}, {200.0f, -250.0f}};
    p = Plan(two, 3, true);
    Check("edge: the first met of two", p.pick == 2 && p.kind == DashKind::Edge);
    // Beside the target, not on the way before it: the group around him (short).
    const Foe beside[] = {{1500.0f, 0.0f}, {1550.0f, 250.0f}};
    p = Plan(beside, 2, true);
    Check("edge: beside the target is his group, not the way", p.pick == 0 &&
                                                                  p.kind == DashKind::Short);
    // Far off the way (4 m): nothing.
    const Foe off[] = {{1500.0f, 0.0f}, {600.0f, 700.0f}};
    Check("edge: 7 m off the way is not on it", Plan(off, 2, true).kind == DashKind::Normal);
    // The edge enemy himself beyond reach in a group: stop short of him.
    const Foe edgeGroup[] = {{1800.0f, 0.0f}, {1000.0f, 280.0f}, {1100.0f, 450.0f}};
    p = Plan(edgeGroup, 3, true);
    Check("edge: an edge beyond reach in a group: short of him",
          p.pick == 1 && p.kind == DashKind::Short && p.crowd >= 1);
    Check("edge: names", DashKindName(DashKind::Edge)[0] && DashKindName(DashKind::Short)[0]);
}

void TestOnTheWay() {
    const Foe t{1000.0f, 0.0f};
    Check("way: on it", Near(OnTheWay(Foe{400.0f, 100.0f}, t), 400.0f));
    Check("way: not behind Jin", OnTheWay(Foe{-100.0f, 0.0f}, t) < 0.0f);
    Check("way: not at the target's end", OnTheWay(Foe{950.0f, 0.0f}, t) < 0.0f);
    Check("way: not too far aside", OnTheWay(Foe{400.0f, 310.0f}, t) < 0.0f);
    Check("way: no target, nothing", OnTheWay(Foe{1.0f, 0.0f}, Foe{0.0f, 0.0f}) < 0.0f);
}

void TestSlack() {
    using namespace tsv::owndash;
    Check("slack: none within 8 m", SlackMs(800.0f) == 0 && SlackMs(300.0f) == 0);
    Check("slack: 20 m gets the pull's time", SlackMs(2000.0f) == 545);
    Check("slack: not known, none", SlackMs(-1.0f) == 0 && SlackMs(NAN) == 0);
    Check("slack: taken off the dash's time", SinceLessSlack(600, 545) == 55 &&
                                                  SinceLessSlack(300, 545) == 0);
    // A 20 m dash: no hit "in time" at 0.45 s from wherever he is.
    Check("slack: no early hit far away",
          StepAt(1100.0f, SinceLessSlack(450, SlackMs(2000.0f))) == Step::Pull);
}

void TestWords() {
    Settings s = Parse(true, "");
    Check("words: defaults 8 and 20", s.reach == 800.0f && s.reachFirst == 2000.0f);
    s = Parse(true, "reach first 25 reach 6");
    Check("words: reach first 25, reach 6", s.reachFirst == 2500.0f && s.reach == 600.0f);
    s = Parse(true, "reach first 40");
    Check("words: reach first past 30 leaves the default", s.reachFirst == kReachFirstDefault);
    s = Parse(true, "reach 20");
    Check("words: reach 20 is the later dashes' (as before)", s.reach == 2000.0f &&
                                                                s.reachFirst == kReachFirstDefault);
}

}  // namespace

int main() {
    TestReach();
    TestGroup();
    TestEdge();
    TestOnTheWay();
    TestSlack();
    TestWords();
    std::printf("mushin_dash_selftest: %d checks, %d failures\n", g_checks, g_failures);
    return g_failures ? 1 : 0;
}
