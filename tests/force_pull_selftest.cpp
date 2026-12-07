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
    items[kKatana] = Loose("the katana", 230.0f, 5.0f);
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
    items[kKatana] = Loose("the katana", 150.0f, 10.0f);
    gate.atBody = true;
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
    Check("stuck: pulled as before without the yank gate", v.target == kKatana);
    gate.yank = true;
    v = w::Choose(items, kCount, gate);
    Check("reason: stuck, needs a yank", v.why[kKatana] == w::Why::Stuck);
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
    Check("line: names the target", s.find("-> the katana (153 cm, 12 deg off)") == 0);
    Check("line: the tanto's reason", s.find("the tanto: aim too wide (44 cm, 85 deg, over 60)") !=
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
    TestTouch();
    TestBoth();
    TestMirror();
    TestMeasure();
    std::printf("force_pull_selftest: %d checks, %d failed\n", g_checks, g_failures);
    return g_failures == 0 ? 0 : 1;
}
