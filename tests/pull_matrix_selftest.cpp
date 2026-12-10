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

// --- Any roll, 0 to 2 pi (bout 243) -----------------------------------------------------------
// The owner, bout 243: "I have to force my hands into specific orientations to pull the weapon
// in: up, down, left, right. It should work at ANY orientation - the complete unit circle." The
// log: the katana 61, 64, 56 deg off the pointing ray at 246, 155, 138 cm; the tanto 63, 77, 52
// at 212, 214, 160. That runtime's pointing ray, in the grip's axes: (0 -0.87 -0.5), 30 deg off
// the grip's -Y and 60 off its -Z. A wrist rolls about the forearm, not about that ray.
void Unit(float v[3]) {
    const float n = std::sqrt(v[0] * v[0] + v[1] * v[1] + v[2] * v[2]);
    for (int k = 0; k < 3; ++k) {
        v[k] /= n;
    }
}

void Cross3(const float a[3], const float b[3], float out[3]) {
    out[0] = a[1] * b[2] - a[2] * b[1];
    out[1] = a[2] * b[0] - a[0] * b[2];
    out[2] = a[0] * b[1] - a[1] * b[0];
}

// One press: `item` measured by pointing ray `way` and reach `reach` (null: not known) from
// `wrist`, the thing lying from `a` to `b`. Its verdict: the target (0) or not (-1), and why.
w::PullVerdict Press(const float wrist[3], const float* way, const float* reach, const float a[3],
                     const float b[3], w::PullSpec spec = w::KatanaPull()) {
    w::PullSeen seen;
    seen.loose = true;
    float aim = -2.0f, reachAim = -2.0f;
    w::Measure(wrist, way, a, b, &seen.distance, &aim);
    float d = 0.0f;
    w::Measure(wrist, reach, a, b, &d, &reachAim);
    seen.aim = aim;
    seen.reachAim = reachAim;
    const w::PullItem item = w::MakeItem(spec, seen);
    return w::Choose(&item, 1, w::PullGate{});
}

void TestAnyRoll() {
    const float aimInGrip[3] = {0.0f, -0.87f, -0.5f};  // bout 243's runtime (09:32:38.536)
    for (int side = 0; side < 2; ++side) {
        const float m = side == 0 ? -1.0f : 1.0f;
        const char* hand = side == 0 ? "left" : "right";
        const float shoulder[3] = {m * 18.0f, 0.0f, 140.0f};
        // The katana lying 2 m ahead, a little to this hand's side; one behind him too.
        const float a[3] = {m * 40.0f, 190.0f, 0.0f}, b[3] = {m * 40.0f, 290.0f, 0.0f};
        const float ba[3] = {m * 40.0f, -190.0f, 0.0f}, bb[3] = {m * 40.0f, -290.0f, 0.0f};
        const float mid[3] = {m * 40.0f, 240.0f, 0.0f};
        // The arm out at it: the wrist 60 cm from the shoulder toward it.
        float out[3] = {mid[0] - shoulder[0], mid[1] - shoulder[1], mid[2] - shoulder[2]};
        Unit(out);
        float wrist[3];
        for (int k = 0; k < 3; ++k) {
            wrist[k] = shoulder[k] + out[k] * 60.0f;
        }
        float reach[3];
        Check("any roll: the arm out, a reach", w::ReachWay(shoulder, wrist, reach));
        // Each axis a wrist may roll about: the forearm along the reach as the grip's -Z (the
        // worst: 60 deg off the pointing ray), as its -Y (30 off), and the pointing ray itself.
        for (int axisCase = 0; axisCase < 3; ++axisCase) {
            float gx0[3], gy0[3], gz0[3], about[3];
            float lift[3] = {0.0f, 0.0f, 1.0f};
            if (axisCase == 0) {  // forearm = -Z
                for (int k = 0; k < 3; ++k) gz0[k] = -reach[k];
                Cross3(gz0, lift, gx0);  // x = y cross z needs y; take x across, y = z cross x
                Unit(gx0);
                Cross3(gz0, gx0, gy0);
                std::memcpy(about, reach, sizeof(about));
            } else if (axisCase == 1) {  // forearm = -Y
                for (int k = 0; k < 3; ++k) gy0[k] = -reach[k];
                Cross3(lift, gy0, gx0);
                Unit(gx0);
                Cross3(gx0, gy0, gz0);
                std::memcpy(about, reach, sizeof(about));
            } else {  // rolled about the pointing ray, which is on the katana
                for (int k = 0; k < 3; ++k) gy0[k] = -reach[k];
                Cross3(lift, gy0, gx0);
                Unit(gx0);
                Cross3(gx0, gy0, gz0);
                // Turn the grip so the pointing ray lies along the reach: about gx by -30 deg.
                float way0[3];
                w::PointingAxis(aimInGrip, gx0, gy0, gz0, way0);
                float turnAxis[3];
                Cross3(way0, reach, turnAxis);
                const float sinA = std::sqrt(turnAxis[0] * turnAxis[0] + turnAxis[1] * turnAxis[1] +
                                             turnAxis[2] * turnAxis[2]);
                const float angle = std::atan2(sinA, way0[0] * reach[0] + way0[1] * reach[1] +
                                                         way0[2] * reach[2]);
                if (sinA > 1.0e-6f) {
                    Unit(turnAxis);
                    float t[3];
                    Rotate(turnAxis, angle, gx0, t); std::memcpy(gx0, t, sizeof(t));
                    Rotate(turnAxis, angle, gy0, t); std::memcpy(gy0, t, sizeof(t));
                    Rotate(turnAxis, angle, gz0, t); std::memcpy(gz0, t, sizeof(t));
                }
                w::PointingAxis(aimInGrip, gx0, gy0, gz0, about);
            }
            bool alwaysPulled = true, behindNever = true, pointOnlyMissed = false;
            float pointMost = 0.0f;
            for (int step = 0; step <= 36; ++step) {  // 0 to 360 deg in 10 deg steps
                const float r = static_cast<float>(step) * 10.0f * kPi / 180.0f;
                float gx[3], gy[3], gz[3], way[3];
                Rotate(about, r, gx0, gx);
                Rotate(about, r, gy0, gy);
                Rotate(about, r, gz0, gz);
                w::PointingAxis(aimInGrip, gx, gy, gz, way);
                const w::PullVerdict v = Press(wrist, way, reach, a, b);
                alwaysPulled = alwaysPulled && v.target == 0;
                pointMost = std::fmax(pointMost, v.pointDeg[0]);
                behindNever = behindNever && Press(wrist, way, reach, ba, bb).target < 0;
                pointOnlyMissed = pointOnlyMissed || Press(wrist, way, nullptr, a, b).target < 0;
            }
            char name[160];
            const char* const axes[3] = {"the grip's -Z (forearm)", "the grip's -Y", "the pointing ray"};
            std::snprintf(name, sizeof(name), "any roll: the %s hand rolled about %s, 0 to 360 by 10: "
                          "pulled at every roll", hand, axes[axisCase]);
            Check(name, alwaysPulled);
            std::snprintf(name, sizeof(name), "any roll: the %s hand about %s: one behind him never",
                          hand, axes[axisCase]);
            Check(name, behindNever);
            if (axisCase == 0) {
                // The bug: by the pointing ray alone some rolls were too wide (the ray sweeps a 60 deg cone).
                std::snprintf(name, sizeof(name), "any roll: the %s hand about the forearm: the "
                              "pointing ray alone missed (%.0f deg off at worst)", hand, pointMost);
                Check(name, pointOnlyMissed && pointMost > 45.0f);
            }
        }
        // A hand hanging at his side does not reach.
        const float hanging[3] = {shoulder[0], shoulder[1], shoulder[2] - 25.0f};
        float r2[3];
        Check("any roll: the arm not out 30 cm, no reach", !w::ReachWay(shoulder, hanging, r2));
    }
    // The bout 243 presses: each was refused by the pointing ray alone; reaching at it pulls.
    struct Case {
        const char* name;
        float distance, pointDeg;
        bool tanto;
    };
    const Case cases[] = {{"the katana", 246.0f, 61.0f, false}, {"the katana", 155.0f, 64.0f, false},
                          {"the katana", 138.0f, 56.0f, false}, {"the tanto", 212.0f, 63.0f, true},
                          {"the tanto", 214.0f, 77.0f, true},   {"the tanto", 160.0f, 52.0f, true}};
    for (const Case& c : cases) {
        for (const float reachDeg : {-1.0f, 15.0f, 44.0f, 60.0f}) {
            w::PullSeen seen;
            seen.loose = true;
            seen.distance = c.distance;
            seen.aim = Cos(c.pointDeg);
            seen.reachAim = reachDeg < 0.0f ? -2.0f : Cos(reachDeg);
            const w::PullItem item = w::MakeItem(c.tanto ? w::TantoPull() : w::KatanaPull(), seen);
            const w::PullVerdict v = w::Choose(&item, 1, w::PullGate{});
            const bool pulls = reachDeg >= 0.0f && reachDeg <= 45.0f;
            char name[160];
            std::snprintf(name, sizeof(name), "bout 243: %s %.0f cm, pointing %.0f, reach %.0f: %s",
                          c.name, c.distance, c.pointDeg, reachDeg, pulls ? "pulled" : "aim too wide");
            Check(name, pulls ? v.target == 0 : (v.target < 0 && v.why[0] == w::Why::AimWide));
            char line[256];
            w::Describe(&item, 1, v, line, sizeof(line));
            char want[64];
            std::snprintf(want, sizeof(want), "pointing %.0f, reach %.0f", c.pointDeg, reachDeg);
            std::snprintf(name, sizeof(name), "bout 243: the line logs both angles (%s)", want);
            Check(name, std::strstr(line, want) != nullptr);
        }
    }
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
    TestAnyRoll();
    TestDroppedTantoPlace();
    TestShownLine();
    std::printf("pull_matrix_selftest: %d checks, %d failures\n", g_checks, g_failures);
    return g_failures == 0 ? 0 : 1;
}
