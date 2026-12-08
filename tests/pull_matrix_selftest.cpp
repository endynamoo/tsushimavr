// Offline checks for the weapon system's force pull as every weapon class calls it (ForcePull.h
// PullSpec, MakeItem, HandHolds, PullMemory, HolsterYields, PointingAxis), and for where a
// dropped tanto is measured from (bout 232). The owner, bout 232:
//   - "I threw the tanto down and I was able to pick it back up, but I had to put my hand next
//     to the scabbard to pick it up";
//   - "When I force pull the tanto with the left hand while the katana is in the right hand, it
//     doesn't work";
//   - "I can't force pull the KATANA with my left hand when it's dropped on the ground either";
//   - "Palm up or palm down, the force pull should work."
//
//   build\bin\pull_matrix_selftest.exe

#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstring>

#include "game/ForcePull.h"
#include "game/NativeDrop.h"
#include "game/Tanto.h"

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

constexpr float kPi = 3.14159265f;
float Cos(float degrees) { return std::cos(degrees * kPi / 180.0f); }

// --- The classes ------------------------------------------------------------------------------
enum Class { kKatana, kScabbard, kTanto, kSheath, kForeign, kHandWeapon, kClasses };
const char* const kNames[kClasses] = {"katana", "scabbard", "tanto", "sheath", "foreign", "hand weapon"};

w::PullSpec SpecOf(int c) {
    switch (c) {
        case kKatana: return w::KatanaPull();
        case kScabbard: return w::ScabbardPull();
        case kTanto: return w::TantoPull();
        case kSheath: return w::SheathPull();
        case kForeign: return w::ForeignWeaponPull();
        default: return w::HandWeaponPull();
    }
}

w::HandHolds Holding(int c) {
    w::HandHolds h;
    if (c == kScabbard || c == kSheath) {
        h.holster = true;
    } else if (c >= 0) {
        h.weapon = true;
    }
    return h;
}

void TestClassesShareOneRule() {
    for (int c = 0; c < kClasses; ++c) {
        const w::PullSpec s = SpecOf(c);
        Check("classes: one cone for every class (45)", s.aimDeg == w::kAimDefaultDeg);
        Check("classes: one reach for every class (250 cm)", s.reach == w::kReachDefault &&
                                                                  s.reach == nativedrop::kPullReach);
        Check("classes: one near cone", s.nearAimDeg == w::kNearAimDeg);
    }
    Check("classes: tanto.txt's default aim is the katana's cone", tanto::kAimDefault == w::kAimDefaultDeg);
    Check("classes: the tanto's old far limit is the pull's reach", tanto::kPullFar == nativedrop::kPullReach);
}

// Every class x either hand x the other hand empty or holding each other class x lying, stuck
// or thrown: the hand pulls it when it points at it, and nothing the OTHER hand holds refuses it.
void TestMatrix() {
    int cases = 0, pulled = 0;
    for (int target = 0; target < kClasses; ++target) {
        for (int hand = 0; hand < 2; ++hand) {
            for (int other = -1; other < kClasses; ++other) {
                if (other == target) {
                    continue;  // it is in the other hand: not loose
                }
                for (int how = 0; how < 3; ++how) {  // lying, stuck, thrown (in the air)
                    for (const float distance : {15.0f, 40.0f, 150.0f, 240.0f}) {
                        for (const float off : {5.0f, 30.0f, 44.0f}) {
                            w::PullItem items[2][w::kMostItems];
                            w::PullGate gates[2];
                            for (int s = 0; s < 2; ++s) {
                                for (int c = 0; c < kClasses; ++c) {
                                    w::PullSeen seen;
                                    seen.loose = c == target;
                                    seen.held = c == other;
                                    seen.stuck = c == target && how == 1;
                                    seen.distance = s == hand ? distance : 400.0f;
                                    seen.aim = s == hand ? Cos(off) : Cos(170.0f);
                                    items[s][c] = w::MakeItem(SpecOf(c), seen);
                                }
                                gates[s].busy = w::Busy(Holding(s == hand ? -1 : other));
                            }
                            w::PullVerdict v[2];
                            w::ChooseBoth(items, kClasses, gates, v);
                            ++cases;
                            pulled += v[hand].target == target;
                            if (v[hand].target != target) {
                                std::printf("  matrix: %s, the %s hand, the other holding %s, how %d, "
                                            "%.0f cm, %.0f deg: %s\n",
                                            kNames[target], hand == 0 ? "left" : "right",
                                            other < 0 ? "nothing" : kNames[other], how, distance, off,
                                            w::WhyName(v[hand].why[target]));
                            }
                            // The other hand never takes it: it points away and is far.
                            if (v[1 - hand].target == target) {
                                Check("matrix: the other hand never takes it", false);
                            }
                        }
                    }
                }
            }
        }
    }
    Check("matrix: every class, either hand, whatever the other hand holds, lying, stuck or "
          "thrown: pulled",
          pulled == cases);
    std::printf("  matrix: %d cases\n", cases);
}

// A hand that holds something of its own pulls nothing; the other hand's holding never counts.
void TestBusyIsThisHandsOwn() {
    for (int c = 0; c < kClasses; ++c) {
        Check("busy: a hand that holds a thing is busy", w::Busy(Holding(c)));
    }
    Check("busy: an empty hand is free", !w::Busy(w::HandHolds{}));
    w::HandHolds h;
    h.fakeGrip = true;
    Check("busy: the fake second grip keeps the hand", w::Busy(h));
    // Bout 232 (12:56:23-27): the left grip, the katana in the RIGHT hand, the tanto 115 to 140
    // cm away, 42 to 50 degrees off: refused on its cone (40). Now 45, and the press's grace.
    w::PullItem items[2][w::kMostItems];
    w::PullGate gates[2];
    gates[1].busy = w::Busy(Holding(kKatana));
    for (int s = 0; s < 2; ++s) {
        w::PullSeen katana;
        katana.held = true;
        items[s][kKatana] = w::MakeItem(w::KatanaPull(), katana);
        w::PullSeen tantoSeen;
        tantoSeen.loose = true;
        tantoSeen.distance = 121.0f;
        tantoSeen.aim = Cos(44.0f);
        items[s][1] = w::MakeItem(w::TantoPull(), tantoSeen);
    }
    w::PullVerdict v[2];
    w::ChooseBoth(items, 2, gates, v);
    Check("bout 232: the left pulls the tanto at 44 deg with the katana in the right", v[0].target == 1);
    Check("bout 232: the right, holding the katana, does not", v[1].target < 0 &&
                                                              v[1].why[1] == w::Why::HandBusy);
}

void TestPressGrace() {
    w::PullMemory memory;
    w::PullSeen seen;
    seen.loose = true;
    seen.distance = 140.0f;
    seen.aim = Cos(40.0f);
    w::PullItem item = w::MakeItem(w::TantoPull(), seen);
    w::PullVerdict v = w::Choose(&item, 1, w::PullGate{});
    Check("grace: ready at 40 deg", v.target == 0);
    memory.Note(v.target, 1000);
    // The press turns the controller: 50 deg, 100 ms later.
    seen.aim = Cos(50.0f);
    seen.recent = memory.Recent(0, 1100);
    item = w::MakeItem(w::TantoPull(), seen);
    v = w::Choose(&item, 1, w::PullGate{});
    Check("grace: the press 50 deg off, 100 ms after ready: pulled", v.target == 0);
    seen.recent = memory.Recent(0, 1400);
    item = w::MakeItem(w::TantoPull(), seen);
    v = w::Choose(&item, 1, w::PullGate{});
    Check("grace: 400 ms later it is gone: aim too wide", v.target < 0 && v.why[0] == w::Why::AimWide);
    seen.aim = Cos(60.0f);
    seen.recent = memory.Recent(0, 1100);
    item = w::MakeItem(w::TantoPull(), seen);
    v = w::Choose(&item, 1, w::PullGate{});
    Check("grace: only 10 deg: 60 off is too wide", v.target < 0);
    Check("grace: a claim of nothing keeps the last thing", (memory.Note(-1, 1150), memory.Recent(0, 1200)));
    Check("grace: another thing is not recent", !memory.Recent(1, 1100));
}

void TestHolsterYields() {
    // Bout 232, 12:58:53 and 12:58:58: the left pointed down at the katana, the scabbard at
    // its hip took the press.
    Check("holster: a pull on a loose weapon beats the scabbard at the hip",
          w::HolsterYields(true, 15.0f));
    Check("holster: not with the hand on its grip spot", !w::HolsterYields(true, 4.0f));
    Check("holster: the grip spot not known: the pull", w::HolsterYields(true, -1.0f));
    Check("holster: no pull claim: the holster", !w::HolsterYields(false, 15.0f));
}

// --- Roll: the same pointing at any roll gives the same aim, for either hand -----------------
void Rotate(const float axis[3], float angle, const float v[3], float out[3]) {
    const float c = std::cos(angle), s = std::sin(angle);
    const float d = axis[0] * v[0] + axis[1] * v[1] + axis[2] * v[2];
    const float x[3] = {axis[1] * v[2] - axis[2] * v[1], axis[2] * v[0] - axis[0] * v[2],
                        axis[0] * v[1] - axis[1] * v[0]};
    for (int k = 0; k < 3; ++k) {
        out[k] = v[k] * c + x[k] * s + axis[k] * d * (1.0f - c);
    }
}

void TestRollInvariant() {
    // A runtime's aim pose pitched 40 deg from the grip's -Y (toward -Z), as touch controllers.
    const float t = 40.0f * kPi / 180.0f;
    const float aimInGrip[3] = {0.0f, -std::cos(t), -std::sin(t)};
    const float wrist[3] = {0.0f, 0.0f, 100.0f};
    for (int side = 0; side < 2; ++side) {
        const float m = side == 0 ? -1.0f : 1.0f;  // the left's scene is the mirror
        // On the ground, ahead of the hand (mirrored for the left).
        const float from[3] = {m * 80.0f, -10.0f, 0.0f}, to[3] = {m * 80.0f, 10.0f, 0.0f};
        // The grip's axes as a pointing ray `p` straight at the tanto, rolled about it.
        float p[3] = {m * 80.0f, 0.0f, -100.0f};
        const float n = std::sqrt(p[0] * p[0] + p[2] * p[2]);
        p[0] /= n;
        p[2] /= n;
        // Grip axes at roll 0: aim = a1 * gy + a2 * gz with gy, gz in a plane holding p.
        float side90[3] = {0.0f, 1.0f, 0.0f};
        float up[3] = {p[1] * side90[2] - p[2] * side90[1], p[2] * side90[0] - p[0] * side90[2],
                       p[0] * side90[1] - p[1] * side90[0]};
        float gy0[3], gz0[3];
        for (int k = 0; k < 3; ++k) {
            // aim = -cos t * gy - sin t * gz = p; take gy, gz orthonormal: gy = -(cos t p + sin t up),
            // gz = -(sin t p - cos t up).
            gy0[k] = -(std::cos(t) * p[k] + std::sin(t) * up[k]);
            gz0[k] = -(std::sin(t) * p[k] - std::cos(t) * up[k]);
        }
        float gx0[3] = {gy0[1] * gz0[2] - gy0[2] * gz0[1], gy0[2] * gz0[0] - gy0[0] * gz0[2],
                        gy0[0] * gz0[1] - gy0[1] * gz0[0]};
        float most = 0.0f, least = 180.0f, oldMost = 0.0f, oldLeast = 180.0f;
        for (const float rollDeg : {0.0f, 45.0f, 90.0f, 135.0f, 180.0f, -90.0f, -45.0f}) {
            const float r = rollDeg * kPi / 180.0f;
            float gx[3], gy[3], gz[3], way[3], fingers[3];
            Rotate(p, r, gx0, gx);
            Rotate(p, r, gy0, gy);
            Rotate(p, r, gz0, gz);
            Check("roll: the pointing axis", w::PointingAxis(aimInGrip, gx, gy, gz, way));
            float d = 0.0f, aim = 0.0f;
            w::Measure(wrist, way, from, to, &d, &aim);
            const float off = w::OffDegrees(aim);
            most = std::fmax(most, off);
            least = std::fmin(least, off);
            // The old aim: the fingers' way (-Y of the grip) swings with the roll.
            w::PointingAxis(nullptr, gx, gy, gz, fingers);
            w::Measure(wrist, fingers, from, to, &d, &aim);
            oldMost = std::fmax(oldMost, w::OffDegrees(aim));
            oldLeast = std::fmin(oldLeast, w::OffDegrees(aim));
        }
        Check(side == 0 ? "roll: the left hand: palm up, down or sideways, the same aim (within 0.5 deg)"
                        : "roll: the right hand: palm up, down or sideways, the same aim (within 0.5 deg)",
              most - least <= 0.5f && most <= 1.0f);
        // The old aim, the controller pointed straight at it: 40 deg off at every roll (the
        // bout 232 break: a 40 deg cone, and presses 42 to 50 off).
        Check("roll: the old fingers' way was the controller's offset off (40 deg)",
              oldLeast >= 39.5f && oldMost <= 40.5f);
        // And with the fingers' way on it palm down, rolling palm up about the pointing ray
        // swung the old aim 80 deg off; the pointing ray stays where it was.
        float target[3];
        for (int k = 0; k < 3; ++k) {
            target[k] = wrist[k] - gy0[k] * 120.0f;  // along the fingers, 120 cm
        }
        const float a2[3] = {target[0], target[1] - 10.0f, target[2]};
        const float b2[3] = {target[0], target[1] + 10.0f, target[2]};
        float gx[3], gy[3], gz[3], way[3], fingers[3], d = 0.0f, aim = 0.0f;
        Rotate(p, kPi, gx0, gx);
        Rotate(p, kPi, gy0, gy);
        Rotate(p, kPi, gz0, gz);
        w::PointingAxis(nullptr, gx, gy, gz, fingers);
        w::Measure(wrist, fingers, a2, b2, &d, &aim);
        const float oldUp = w::OffDegrees(aim);
        w::PointingAxis(aimInGrip, gx, gy, gz, way);
        w::Measure(wrist, way, a2, b2, &d, &aim);
        const float newUp = w::OffDegrees(aim);
        w::PointingAxis(aimInGrip, gx0, gy0, gz0, way);
        w::Measure(wrist, way, a2, b2, &d, &aim);
        const float newDown = w::OffDegrees(aim);
        Check("roll: palm up, the old aim swung far off", oldUp >= 70.0f);
        Check("roll: palm up or down, the pointing ray's aim the same", std::fabs(newUp - newDown) <= 0.5f);
    }
    // No aim pose: the fingers' way, as before.
    const float gx[3] = {1, 0, 0}, gy[3] = {0, 1, 0}, gz[3] = {0, 0, 1};
    float way[3];
    w::PointingAxis(nullptr, gx, gy, gz, way);
    Check("roll: without the aim pose, the grip's -Y", way[1] == -1.0f && way[0] == 0.0f);
}

// --- The dropped tanto: measured where it LIES, never at a hand, his hip or joint 639 ---------
void Pose(float x, float y, float z, float out[16]) {
    // The blade lying flat along X (its +Z along the world's +X).
    const float m[16] = {0, 0, -1, 0, 0, 1, 0, 0, 1, 0, 0, 0, x, y, z, 1};
    std::memcpy(out, m, sizeof(m));
}

void TestDroppedTantoPlace() {
    const nativedrop::Part handle{2.0f * 0.5f * tanto::kHandleEnd, tanto::kGuardZ};
    // Held in the right hand 97 cm above his feet (bout 232, 12:55:25.750), let go at rest.
    float held[16];
    Pose(30.0f, -20.0f, 97.0f, held);
    const float still[3] = {0.0f, 0.0f, 0.0f};
    nativedrop::Fallen fallen;
    Check("drop: it falls", fallen.Drop(held, still, 0.0f) && fallen.active());
    // The pull measures fallen.place(): at the drop it is where the hand let it go.
    const float handThere[3] = {30.0f, -20.0f, 97.0f};
    Check("drop: at the drop, the handle at the hand that let it go",
          nativedrop::PartDistance(fallen.place(), handThere, handle) < 15.0f);
    float time = 0.0f;
    while (time < 3.0f && !fallen.resting()) {
        fallen.Update(1.0f / 72.0f);
        time += 1.0f / 72.0f;
    }
    Check("land: it rests", fallen.resting());
    Check("land: on the ground, not in the hand", fallen.place()[14] < 10.0f);
    // A near grip at its real handle, on the ground, takes it whatever the aim.
    float handle0[3], handle1[3];
    const float a[3] = {0.0f, 0.0f, handle.from}, b[3] = {0.0f, 0.0f, handle.to};
    for (int k = 0; k < 3; ++k) {
        handle0[k] = fallen.place()[12 + k] + a[2] * fallen.place()[8 + k];
        handle1[k] = fallen.place()[12 + k] + b[2] * fallen.place()[8 + k];
    }
    const float atHandle[3] = {0.5f * (handle0[0] + handle1[0]), 0.5f * (handle0[1] + handle1[1]),
                               0.5f * (handle0[2] + handle1[2]) + 6.0f};
    const float lying = nativedrop::PartDistance(fallen.place(), atHandle, handle);
    Check("land: a hand 6 cm over its handle is within reach of it", lying <= 8.0f);
    for (const float off : {0.0f, 90.0f, 179.0f}) {
        w::PullSeen seen;
        seen.loose = fallen.active();
        seen.distance = lying;
        seen.aim = Cos(off);
        const w::PullItem item = w::MakeItem(w::TantoPull(), seen);
        const w::PullVerdict v = w::Choose(&item, 1, w::PullGate{});
        Check("pick-up: a grip at the lying handle takes it, whatever the aim", v.target == 0);
    }
    // At his hip (where the sheath and the held tanto's joint 639 were), 95 cm above it: the
    // stale places measure far, and the hand there takes it only by pointing at it.
    const float hip[3] = {handThere[0] - 10.0f, handThere[1] + 25.0f, 95.0f};
    const float fromHip = nativedrop::PartDistance(fallen.place(), hip, handle);
    Check("stale: the hip is far from where it lies", fromHip > 80.0f);
    Check("stale: the hand's old place is far from where it lies",
          nativedrop::PartDistance(fallen.place(), handThere, handle) > 80.0f);
    {
        w::PullSeen seen;
        seen.loose = true;
        seen.distance = fromHip;
        seen.aim = Cos(80.0f);
        const w::PullItem item = w::MakeItem(w::TantoPull(), seen);
        const w::PullVerdict v = w::Choose(&item, 1, w::PullGate{});
        Check("stale: a hand at the hip pointing away does not take it", v.target < 0);
    }
    // Picked up: the fall is cleared; nothing lies there to be measured.
    fallen.Clear();
    Check("pick-up: cleared, it is not loose", !fallen.active());
    Check("pick-up: cleared, no distance to it", fallen.Distance(atHandle, handle) >= 1.0e8f);
}

void TestShownLine() {
    Check("shown line: not every second (lying, on its place)", !tanto::ShownLineDue(false, 0.0f, 1000));
    Check("shown line: a change of state", tanto::ShownLineDue(true, 0.0f, 10));
    Check("shown line: shown off its place", tanto::ShownLineDue(false, 20.4f, 1000));
    Check("shown line: off its place, at most once a second", !tanto::ShownLineDue(false, 20.4f, 500));
    Check("shown line: every 30 s", tanto::ShownLineDue(false, 0.0f, 30000));
}

}  // namespace

int main() {
    TestClassesShareOneRule();
    TestMatrix();
    TestBusyIsThisHandsOwn();
    TestPressGrace();
    TestHolsterYields();
    TestRollInvariant();
    TestDroppedTantoPlace();
    TestShownLine();
    std::printf("pull_matrix_selftest: %d checks, %d failures\n", g_checks, g_failures);
    return g_failures == 0 ? 0 : 1;
}
