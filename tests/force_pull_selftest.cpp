// Offline checks for the weapon system's force pull (src/game/ForcePull.h): one choice over
// every loose thing by the hand's aim, no fixed order of weapons, and the same answer for the
// left hand as for the right in a mirrored scene. The cases are bout 226's log lines.
//
//   build\bin\force_pull_selftest.exe

#include <cmath>
#include <cstdio>
#include <cstring>
#include <random>
#include <string>

#include "game/ForcePull.h"

using namespace tsv;
namespace w = tsv::weapon;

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

enum { kKatana = 0, kScabbard = 1, kTanto = 2, kSheath = 3, kCount = 4 };

float Cos(float degrees) { return std::cos(degrees * 3.14159265f / 180.0f); }

w::PullItem Loose(const char* name, float distance, float offDeg, float aimDeg = w::kAimDefaultDeg) {
    w::PullItem t;
    t.name = name;
    t.loose = true;
    t.distance = distance;
    t.aim = Cos(offDeg);
    t.aimDeg = aimDeg;
    return t;
}

void Scene(w::PullItem (&items)[kCount]) {
    for (w::PullItem& t : items) {
        t = w::PullItem{};
    }
    items[kKatana].name = "the katana";
    items[kScabbard].name = "the katana's scabbard";
    items[kTanto].name = "the tanto";
    items[kSheath].name = "the tanto's sheath";
}

// Bout 226: the katana 165 to 200 cm away, pointed at; the tanto at 44 cm and 78 to 92
// degrees off. The old rule gave the press to the tanto (within 45 cm, any aim), and its claim
// made the katana yield. Now the katana.
void TestAimBeatsOrder() {
    w::PullItem items[kCount];
    Scene(items);
    items[kKatana] = Loose("the katana", 193.0f, 12.0f);
    items[kTanto] = Loose("the tanto", 44.0f, 85.0f, 40.0f);
    w::PullGate gate;
    w::PullVerdict v = w::Choose(items, kCount, gate);
    Check("bout 226: the katana pointed at, the tanto at 44 cm 85 deg off: the katana",
          v.target == kKatana);
    Check("bout 226: the tanto's reason is its aim", v.why[kTanto] == w::Why::AimWide);
    // The tanto 120 cm at 40 deg, the katana 190 cm at 30: the katana (no fixed order: by
    // score, 30 + 9.5 against 40 + 6).
    items[kKatana] = Loose("the katana", 190.0f, 30.0f);
    items[kTanto] = Loose("the tanto", 120.0f, 39.0f, 40.0f);
    v = w::Choose(items, kCount, gate);
    Check("score: aim and distance, katana at 30 deg beats the tanto at 39", v.target == kKatana);
    Check("score: the tanto beaten", v.why[kTanto] == w::Why::Beaten);
    // Swap the aims: the tanto.
    items[kKatana] = Loose("the katana", 190.0f, 39.0f);
    items[kTanto] = Loose("the tanto", 120.0f, 20.0f, 40.0f);
    v = w::Choose(items, kCount, gate);
    Check("score: the tanto pointed at more nearly wins", v.target == kTanto);
    // Swap the indices round: the same answer (no order of the list).
    w::PullItem swapped[kCount];
    Scene(swapped);
    swapped[kKatana] = items[kTanto];
    swapped[kTanto] = items[kKatana];
    v = w::Choose(swapped, kCount, gate);
    Check("score: no fixed order: the list's order changes nothing", v.target == kKatana);
}

void TestReasons() {
    w::PullItem items[kCount];
    Scene(items);
    w::PullGate gate;
    items[kKatana] = Loose("the katana", 260.0f, 5.0f);  // over the 250 cm reach (bout 232)
    w::PullVerdict v = w::Choose(items, kCount, gate);
    Check("reason: out of reach", v.target < 0 && v.why[kKatana] == w::Why::OutOfReach);
    Check("reason: not loose", v.why[kTanto] == w::Why::NotLoose);
    items[kTanto].held = true;
    v = w::Choose(items, kCount, gate);
    Check("reason: in a hand", v.why[kTanto] == w::Why::Held);
    items[kKatana] = Loose("the katana", 150.0f, 70.0f);
    v = w::Choose(items, kCount, gate);
    Check("reason: aim too wide", v.target < 0 && v.why[kKatana] == w::Why::AimWide);
    items[kKatana].aim = -2.0f;
    v = w::Choose(items, kCount, gate);
    Check("reason: aim not known beyond the touch", v.why[kKatana] == w::Why::AimUnknown);
    items[kKatana].distance = 15.0f;
    v = w::Choose(items, kCount, gate);
    Check("touch: aim not known, at the hand: taken", v.target == kKatana);
    items[kKatana] = Loose("the katana", 150.0f, 30.0f);
    gate.bodyDistance = 5.0f;
    v = w::Choose(items, kCount, gate);
    Check("reason: at his body", v.why[kKatana] == w::Why::AtBody);
    gate = w::PullGate{};
    gate.realistic = true;
    v = w::Choose(items, kCount, gate);
    Check("reason: realistic", v.why[kKatana] == w::Why::Realistic);
    gate = w::PullGate{};
    gate.open = false;
    v = w::Choose(items, kCount, gate);
    Check("reason: the gate", v.why[kKatana] == w::Why::GateClosed);
    gate = w::PullGate{};
    gate.busy = true;
    v = w::Choose(items, kCount, gate);
    Check("reason: busy", v.why[kKatana] == w::Why::HandBusy);
    gate = w::PullGate{};
    items[kKatana].handMay = false;
    v = w::Choose(items, kCount, gate);
    Check("reason: not for this hand", v.why[kKatana] == w::Why::HandMayNot);
    items[kKatana].handMay = true;
    items[kKatana].cooldown = 0.2f;
    v = w::Choose(items, kCount, gate);
    Check("reason: cooldown", v.why[kKatana] == w::Why::Cooldown);
    items[kKatana].cooldown = 0.0f;
    items[kKatana].stuck = true;
    v = w::Choose(items, kCount, gate);
    Check("stuck: pulled as if lying", v.target == kKatana);
    gate = w::PullGate{};
    items[kKatana].stuck = false;
    items[kKatana].pull = false;
    v = w::Choose(items, kCount, gate);
    Check("reason: its pull is off beyond the near reach", v.why[kKatana] == w::Why::NoPull);
    items[kKatana].distance = 40.0f;
    items[kKatana].aim = Cos(50.0f);
    v = w::Choose(items, kCount, gate);
    Check("near: within 45 cm the cone is 60 deg, even with its pull off", v.target == kKatana);
    // The pull check's line names the target and each other thing's reason.
    items[kKatana] = Loose("the katana", 153.0f, 12.0f);
    items[kTanto] = Loose("the tanto", 44.0f, 85.0f, 40.0f);
    items[kTanto].held = false;
    v = w::Choose(items, kCount, gate);
    char line[512];
    w::Describe(items, kCount, v, line, sizeof(line));
    const std::string s = line;
    Check("line: names the target", s.find("-> the katana (153 cm, 12 deg off;") == 0);
    Check("line: the tanto's reason", s.find("the tanto: aim too wide (44 cm, 85 deg, over 70;") !=
                                          std::string::npos);
    Check("line: the scabbard not loose", s.find("the katana's scabbard: not loose") != std::string::npos);
    w::PullItem none[kCount];
    Scene(none);
    v = w::Choose(none, kCount, gate);
    w::Describe(none, kCount, v, line, sizeof(line));
    Check("line: no pull", std::string(line).find("-> no pull") == 0);
    char tiny[8];
    w::Describe(items, kCount, v, tiny, sizeof(tiny));
    Check("line: never past its buffer", std::strlen(tiny) < sizeof(tiny));
}

// Bout 229: the tanto stuck 8.8 cm in the grass at his feet; aiming down at it put the right
// hand by his hip, near the katana's hilt, and every press 59 to 135 cm away was refused (the
// 30 cm zone at his body). The owner: a loose weapon can ALWAYS be force pulled, lying, stuck in
// the ground or in a tree, every weapon. Bout 163 stays: a re-grip at the belt, not pointing at
// the loose tanto, never pulls it.
void TestAlwaysPullable() {
    for (int kind : {kTanto, kKatana, kScabbard, kSheath}) {
        const std::string name = kind == kTanto ? "the tanto" : kind == kKatana ? "the katana"
                                 : kind == kScabbard ? "the scabbard" : "the sheath";
        w::PullItem items[kCount];
        Scene(items);
        w::PullGate gate;
        // Stuck at his feet, the hand by the hip 14 to 28 cm from the hilt, pointed at it.
        items[kind] = Loose(name.c_str(), 110.0f, 26.0f, 40.0f);
        items[kind].stuck = true;
        for (float body : {14.0f, 20.0f, 28.0f}) {
            gate.bodyDistance = body;
            const w::PullVerdict v = w::Choose(items, kCount, gate);
            Check(("bout 229: " + name + " stuck at his feet, the hand by the hip pointing: pulled")
                      .c_str(),
                  v.target == kind);
        }
        // The hand right on the hilt (6 cm) but pointing clearly at it: pulled.
        items[kind].aim = Cos(12.0f);
        gate.bodyDistance = 6.0f;
        Check(("at the hilt, a clear point at " + name + ": pulled").c_str(),
              w::Choose(items, kCount, gate).target == kind);
        // Bout 163: the hand on the belt (6 cm), not pointing at it: a re-grip, no pull.
        items[kind] = Loose(name.c_str(), 130.0f, 30.0f, 40.0f);
        w::PullVerdict v = w::Choose(items, kCount, gate);
        Check(("bout 163: " + name + ", the hand on the belt not pointing: no pull").c_str(),
              v.target < 0 && v.why[kind] == w::Why::AtBody);
        items[kind].aim = Cos(80.0f);
        v = w::Choose(items, kCount, gate);
        Check(("bout 163: " + name + ", the hand on the belt pointing away: no pull").c_str(),
              v.target < 0);
        // Its aim not known at the belt: no pull.
        items[kind].aim = -2.0f;
        Check(("at the belt, the aim not known: no pull of " + name).c_str(),
              w::Choose(items, kCount, gate).target < 0);
        // Stuck in a tree (beside him, at chest height): pulled as a lying one, the hand free.
        items[kind] = Loose(name.c_str(), 150.0f, 15.0f, 40.0f);
        items[kind].stuck = true;
        gate.bodyDistance = -1.0f;
        Check(("stuck in a tree: " + name + " pulled").c_str(),
              w::Choose(items, kCount, gate).target == kind);
        items[kind].stuck = false;
        Check(("lying: " + name + " pulled the same").c_str(),
              w::Choose(items, kCount, gate).target == kind);
        // Within the near reach the body never refuses.
        items[kind] = Loose(name.c_str(), 42.0f, 50.0f, 40.0f);
        items[kind].stuck = true;
        gate.bodyDistance = 4.0f;
        Check(("within 45 cm at the belt: " + name + " taken").c_str(),
              w::Choose(items, kCount, gate).target == kind);
    }
    // The line says a stuck target is pulled out, and why a re-grip is refused.
    w::PullItem items[kCount];
    Scene(items);
    items[kTanto] = Loose("the tanto", 110.0f, 26.0f, 40.0f);
    items[kTanto].stuck = true;
    w::PullGate gate;
    gate.bodyDistance = 20.0f;
    w::PullVerdict v = w::Choose(items, kCount, gate);
    char line[512];
    w::Describe(items, kCount, v, line, sizeof(line), gate.bodyDistance);
    Check("line: stuck, pulled out", std::string(line).find("-> the tanto (110 cm, 26 deg off, stuck: "
                                                             "pulled out; pointing 26, reach -1)") == 0);
    items[kTanto].aim = Cos(30.0f);
    gate.bodyDistance = 5.0f;
    v = w::Choose(items, kCount, gate);
    w::Describe(items, kCount, v, line, sizeof(line), gate.bodyDistance);
    Check("line: the re-grip's reason and the body distance",
          std::string(line).find("the tanto: the hand is at his body (110 cm, 30 deg; the hand 5 cm "
                                 "from a handle on his body)") != std::string::npos);
    // AtBodyRegrip itself.
    Check("regrip: none at his body", !w::AtBodyRegrip(-1.0f, 90.0f));
    Check("regrip: beyond 12 cm never", !w::AtBodyRegrip(12.5f, 90.0f));
    Check("regrip: within 12 cm not pointing", w::AtBodyRegrip(12.0f, 25.0f));
    Check("regrip: within 12 cm pointing", !w::AtBodyRegrip(3.0f, 20.0f));
    Check("regrip: within 12 cm, aim not known", w::AtBodyRegrip(3.0f, NAN));
}

// The snap and the catch (the owner, 2026-12-07: "a little quicker when you hit the grab
// button ... it waits a little bit to actually start grabbing it"). Bout 229's tosses: the
// katana 11 cm from the left wrist 150 ms before the take, which came at 5 cm.
void TestSnapAndCatch() {
    Check("snap: at the hand 50 ms", std::fabs(w::SnapSeconds(0.0f) - 0.05f) < 1e-6f);
    Check("snap: at 45 cm 80 ms", std::fabs(w::SnapSeconds(45.0f) - 0.08f) < 1e-6f);
    Check("snap: never past 80 ms", w::SnapSeconds(300.0f) == w::kSnapMost &&
                                        w::SnapSeconds(NAN) == w::kSnapMost);
    Check("snap: never under 50 ms", w::SnapSeconds(-10.0f) == w::kSnapLeast);
    Check("snap: nearer is sooner", w::SnapSeconds(10.0f) < w::SnapSeconds(30.0f));
    // A press with the toss within the catch reach (25 cm) is the catch's.
    Check("catch: 11 cm from a free hand: the press catches", w::CatchTakesPress(true, 11.0f, 25.0f, false));
    Check("catch: 24 cm: the press catches", w::CatchTakesPress(true, 24.0f, 25.0f, false));
    Check("catch: 29 cm, coming: the press catches", w::CatchTakesPress(true, 29.0f, 25.0f, false));
    Check("catch: 40 cm: not yet", !w::CatchTakesPress(true, 40.0f, 25.0f, false));
    Check("catch: lying, not in the air: not a catch", !w::CatchTakesPress(false, 10.0f, 25.0f, false));
    Check("catch: the hand holds something: not", !w::CatchTakesPress(true, 10.0f, 25.0f, true));
    Check("catch: not measured: not", !w::CatchTakesPress(true, NAN, 25.0f, false) &&
                                          !w::CatchTakesPress(true, -1.0f, 25.0f, false));
}

void TestTouch() {
    w::PullItem items[kCount];
    Scene(items);
    w::PullGate gate;
    items[kKatana] = Loose("the katana", 150.0f, 2.0f);
    items[kTanto] = Loose("the tanto", 8.0f, 120.0f, 40.0f);
    const w::PullVerdict v = w::Choose(items, kCount, gate);
    Check("touch: a thing at the hand beats any pull", v.target == kTanto);
    items[kScabbard] = Loose("the katana's scabbard", 5.0f, 150.0f);
    Check("touch: the nearest at the hand", w::Choose(items, kCount, gate).target == kScabbard);
}

// Both hands: one claim per thing, the better score keeps it.
void TestBoth() {
    w::PullItem items[2][w::kMostItems];
    for (int s = 0; s < 2; ++s) {
        for (w::PullItem& t : items[s]) {
            t = w::PullItem{};
        }
    }
    items[0][kKatana] = Loose("the katana", 150.0f, 30.0f);
    items[1][kKatana] = Loose("the katana", 150.0f, 10.0f);
    items[0][kTanto] = Loose("the tanto", 100.0f, 35.0f, 40.0f);
    items[1][kTanto] = Loose("the tanto", 100.0f, 30.0f, 40.0f);
    const w::PullGate gates[2];
    w::PullVerdict v[2];
    w::ChooseBoth(items, kCount, gates, v);
    Check("both: the right points better at the katana: it keeps it", v[1].target == kKatana);
    Check("both: the left takes its next best, the tanto", v[0].target == kTanto);
    Check("both: the left's katana reason", v[0].why[kKatana] == w::Why::OtherHand);
    // Mirror the hands: the left keeps it.
    std::swap(items[0], items[1]);
    w::ChooseBoth(items, kCount, gates, v);
    Check("both: mirrored, the left keeps the katana", v[0].target == kKatana && v[1].target == kTanto);
}

// The mirror: a left hand in a scene mirrored left to right (X to -X) gets the same answer as
// the right hand, for every weapon, from Measure through Choose. 4,000 random scenes.
void TestMirror() {
    std::mt19937 rng(226);
    std::uniform_real_distribution<float> place(-250.0f, 250.0f), unit(-1.0f, 1.0f);
    int same = 0, targets = 0;
    for (int n = 0; n < 4000; ++n) {
        float wrist[3] = {place(rng) * 0.2f, place(rng) * 0.2f, 100.0f + place(rng) * 0.2f};
        float fingers[3] = {unit(rng), unit(rng), unit(rng)};
        float from[kCount][3], to[kCount][3];
        for (int i = 0; i < kCount; ++i) {
            from[i][0] = place(rng);
            from[i][1] = place(rng);
            from[i][2] = std::fabs(place(rng)) * 0.3f;
            for (int k = 0; k < 3; ++k) {
                to[i][k] = from[i][k] + unit(rng) * 20.0f;
            }
        }
        w::PullVerdict v[2];
        for (int side = 0; side < 2; ++side) {
            const float m = side == 0 ? -1.0f : 1.0f;  // the left's scene is the mirror
            const float wr[3] = {m * wrist[0], wrist[1], wrist[2]};
            const float fi[3] = {m * fingers[0], fingers[1], fingers[2]};
            w::PullItem items[kCount];
            Scene(items);
            for (int i = 0; i < kCount; ++i) {
                const float f[3] = {m * from[i][0], from[i][1], from[i][2]};
                const float t[3] = {m * to[i][0], to[i][1], to[i][2]};
                items[i].loose = true;
                items[i].aimDeg = i >= kTanto ? 40.0f : w::kAimDefaultDeg;
                w::Measure(wr, fi, f, t, &items[i].distance, &items[i].aim);
            }
            v[side] = w::Choose(items, kCount, w::PullGate{});
        }
        same += v[0].target == v[1].target;
        targets += v[1].target >= 0;
        bool reasons = true;
        for (int i = 0; i < kCount; ++i) {
            reasons = reasons && v[0].why[i] == v[1].why[i];
        }
        if (!reasons) {
            Check("mirror: the same reasons for both hands", false);
            break;
        }
    }
    Check("mirror: 4,000 mirrored scenes, the same target for either hand", same == 4000);
    Check("mirror: the scenes do pull something", targets > 400);
}

// The press-aware contest (2026-12-10, 13:30:12-20: six right presses at a saber, each "the other
// hand takes it" for the LEFT hand, which was not pressing). The same scene for each hand,
// mirrored: the presser always gets it, either hand, and the result is the same.
void TestPressing() {
    for (int presser = 0; presser < 2; ++presser) {
        const int idle = 1 - presser;
        w::PullItem items[2][w::kMostItems];
        items[presser][kKatana] = Loose("an enemy's saber", 154.0f, 38.0f);  // the presser, worse aim
        items[idle][kKatana] = Loose("an enemy's saber", 183.0f, 15.0f);     // the idle hand, better
        const w::PullGate gates[2];
        w::PullVerdict plain[2], v[2];
        w::ChooseBoth(items, kCount, gates, plain);
        Check("pressing: the plain contest gives it the idle hand (the bug)", plain[idle].target == kKatana &&
                                                                                 plain[presser].target < 0);
        bool pressing[2] = {};
        pressing[presser] = true;
        w::ChooseBoth(items, kCount, gates, v, pressing);
        Check(presser ? "pressing: the right press takes it" : "pressing: the left press takes it",
              v[presser].target == kKatana);
        Check("pressing: the idle hand is told the other hand takes it",
              v[idle].target < 0 && v[idle].why[kKatana] == w::Why::OtherHand);
        const bool none[2] = {false, false};
        w::ChooseBoth(items, kCount, gates, v, none);
        Check("pressing: neither presses: both keep their own claim",
              v[0].target == kKatana && v[1].target == kKatana);
        const bool both[2] = {true, true};
        w::ChooseBoth(items, kCount, gates, v, both);
        Check("pressing: both press: the plain contest", v[idle].target == kKatana && v[presser].target < 0);
    }
}

// The body's handles, one list for both hands, and the fight line.
void TestBodyAndFight() {
    const float right[4] = {-1.0f, 22.0f, 9.0f, -1.0f};
    const float left[3] = {22.0f, 9.0f, -1.0f};
    Check("body: the nearest handle", w::NearestOnBody(right, 4) == 9.0f && w::NearestOnBody(left, 3) == 9.0f);
    const float none[2] = {-1.0f, NAN};
    Check("body: none there", w::NearestOnBody(none, 2) < 0.0f);
    for (int side = 0; side < 2; ++side) {
        w::PullItem items[w::kMostItems];
        items[kKatana] = Loose("an enemy's saber", 150.0f, 60.0f);
        w::PullGate gate;
        gate.bodyDistance = 8.0f;
        const w::PullVerdict v = w::Choose(items, kCount, gate);
        char line[400];
        Check("fight: a refused press is told", w::Fights(items, kCount, v, line, sizeof(line)) &&
                                                     std::strstr(line, "an enemy's saber") != nullptr);
        items[kKatana] = Loose("an enemy's saber", 150.0f, 10.0f);
        const w::PullVerdict ok = w::Choose(items, kCount, gate);
        Check("fight: a press that pulls is not", !w::Fights(items, kCount, ok, line, sizeof(line)));
    }
}

void TestMeasure() {
    const float wrist[3] = {0.0f, 0.0f, 100.0f};
    const float fingers[3] = {1.0f, 0.0f, 0.0f};
    const float from[3] = {150.0f, -10.0f, 100.0f}, to[3] = {150.0f, 10.0f, 100.0f};
    float d = 0.0f, aim = 0.0f;
    w::Measure(wrist, fingers, from, to, &d, &aim);
    Check("measure: the distance to the handle's nearest point", std::fabs(d - 150.0f) < 1e-3f);
    Check("measure: pointed straight at it", std::fabs(aim - 1.0f) < 1e-5f);
    w::Measure(wrist, nullptr, from, to, &d, &aim);
    Check("measure: no fingers, aim not known", aim < -1.0f);
}

}  // namespace

int main() {
    TestAimBeatsOrder();
    TestReasons();
    TestAlwaysPullable();
    TestSnapAndCatch();
    TestTouch();
    TestBoth();
    TestMirror();
    TestMeasure();
    TestPressing();
    TestBodyAndFight();
    std::printf("force_pull_selftest: %d checks, %d failed\n", g_checks, g_failures);
    return g_failures == 0 ? 0 : 1;
}
