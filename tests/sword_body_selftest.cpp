// Offline checks for the drawn katana that stops at Jin's own body (SwordBody.h). Run:
//   build\bin\sword_body_selftest.exe

#include <cmath>
#include <cstdio>
#include <cstring>
#include <limits>

#include "game/SwordBody.h"

using namespace tsv::swordbody;
namespace bt = tsv::bladetouch;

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

constexpr float kDt = 1.0f / 90.0f;
constexpr float kHandZ = 1.75f;

// A sword whose hand point is at `hand`, its blade along `way` (a unit vector), and its Y
// at right angles to that.
void MakeSword(const float hand[3], const float way[3], float out[16]) {
    float other[3] = {0.0f, 0.0f, 1.0f};
    if (std::fabs(way[2]) > 0.9f) {
        other[0] = 1.0f;
        other[2] = 0.0f;
    }
    float x[3], y[3];
    bt::Cross(other, way, x);
    const float size = std::sqrt(bt::Dot(x, x));
    for (int k = 0; k < 3; ++k) {
        x[k] /= size;
    }
    bt::Cross(way, x, y);
    for (int k = 0; k < 3; ++k) {
        out[k] = x[k];
        out[4 + k] = y[k];
        out[8 + k] = way[k];
        out[12 + k] = hand[k] - way[k] * kHandZ;
    }
    out[3] = out[7] = out[11] = 0.0f;
    out[15] = 1.0f;
}

// Jin standing at the origin, facing +X, his hips at 100 cm and his chest at 140.
Joints Standing() {
    Joints j;
    j.torso = true;
    const float hips[3] = {0, 0, 100}, chest[3] = {0, 0, 140};
    std::memcpy(j.hips, hips, sizeof(hips));
    std::memcpy(j.chest, chest, sizeof(chest));
    j.legs = true;
    for (int side = 0; side < 2; ++side) {
        const float y = side == 0 ? 10.0f : -10.0f;
        const float leg[3][3] = {{0, y, 95}, {2, y, 50}, {0, y, 8}};
        std::memcpy(j.leg[side], leg, sizeof(leg));
    }
    return j;
}

// The drawn sword's places, with the correction.
void Drawn(const float sword[16], const Shape& shape, const Correction& fix,
           float out[kSamples][3]) {
    float pivot[3];
    bt::ToWorld(shape.hand, sword, pivot);
    for (int i = 0; i < kSamples; ++i) {
        float p[3];
        bt::ToWorld(shape.local[i], sword, p);
        bt::Place(fix, pivot, p, out[i]);
    }
}

// How far the drawn blade is inside any capsule (cm, 0 when out of all).
float Into(const float drawn[kSamples][3], const Shape& shape, const Capsule* caps, int count) {
    float most = 0.0f;
    for (int c = 0; c < count; ++c) {
        if (!Present(caps[c])) {
            continue;
        }
        for (int i = 0; i < kSamples; ++i) {
            most = std::fmax(most, caps[c].radius + shape.radius[i] - FromAxis(drawn[i], caps[c]));
        }
    }
    return most;
}

float Size(const Correction& c) {
    return std::sqrt(bt::Dot(c.move, c.move)) + 30.0f * bt::Angle(c);
}

void TestBuild() {
    Capsule caps[kMostCapsules];
    Joints j = Standing();
    Build(j, caps);
    Check("build: torso", Present(caps[kTorsoLeft]) && Present(caps[kTorsoRight]) &&
                              caps[kTorsoLeft].radius == kTorso);
    Check("build: torso side by side",
          std::fabs(caps[kTorsoLeft].a[1] - kTorsoAcross) < 1e-4f &&
              std::fabs(caps[kTorsoRight].a[1] + kTorsoAcross) < 1e-4f &&
              std::fabs(caps[kTorsoLeft].a[0] - kTorsoForward) < 1e-4f);
    Check("build: torso below the hips", std::fabs(caps[kTorsoLeft].a[2] - (100 - kTorsoBelowHips)) < 1e-4f &&
                                             std::fabs(caps[kTorsoLeft].b[2] - 140) < 1e-4f);
    Check("build: legs", Present(caps[kThighLeft]) && Present(caps[kShinLeft]) &&
                             Present(caps[kThighRight]) && Present(caps[kShinRight]) &&
                             caps[kThighLeft].radius == kThigh && caps[kShinRight].radius == kShin);
    Check("build: no arms when not known", !Present(caps[kUpperArmLeft]) &&
                                               !Present(caps[kForearmLeft]) &&
                                               !Present(caps[kPalmLeft]) &&
                                               !Present(caps[kUpperArmRight]));
    j.upperArm[0] = j.upperArm[1] = true;
    j.forearm[0] = true;
    const float shoulder[3] = {0, 20, 145}, elbow[3] = {5, 25, 115}, wrist[3] = {25, 20, 105};
    const float fingers[3] = {1, 0, 0};
    std::memcpy(j.shoulder[0], shoulder, sizeof(shoulder));
    std::memcpy(j.elbow[0], elbow, sizeof(elbow));
    std::memcpy(j.wrist[0], wrist, sizeof(wrist));
    std::memcpy(j.fingers[0], fingers, sizeof(fingers));
    std::memcpy(j.shoulder[1], shoulder, sizeof(shoulder));
    std::memcpy(j.elbow[1], elbow, sizeof(elbow));
    Build(j, caps);
    Check("build: arms", Present(caps[kUpperArmLeft]) && Present(caps[kForearmLeft]) &&
                             Present(caps[kPalmLeft]) && Present(caps[kUpperArmRight]) &&
                             !Present(caps[kForearmRight]) && !Present(caps[kPalmRight]));
    Check("build: palm in front of the wrist",
          std::fabs(caps[kPalmLeft].a[0] - (25 + kPalmAlong)) < 1e-4f &&
              caps[kPalmLeft].radius == kPalm);
    Joints none;
    Build(none, caps);
    bool any = false;
    for (const Capsule& c : caps) {
        any = any || Present(c);
    }
    Check("build: nothing known, nothing there", !any);
}

void TestMeet() {
    Capsule c;
    const float a[3] = {0, 0, 0}, b[3] = {0, 0, 50};
    std::memcpy(c.a, a, sizeof(a));
    std::memcpy(c.b, b, sizeof(b));
    c.radius = 5.0f;
    float at[3], out[3];
    const float from[3] = {20, 0, 25}, to[3] = {-20, 0, 25};
    Check("meet: through it", Meet(from, to, c, 1.0f, at, out));
    Check("meet: on the near side", std::fabs(at[0] - 5.0f) < 0.05f && out[0] > 0.99f);
    const float past[3] = {20, 30, 25};
    Check("meet: past it", !Meet(from, past, c, 1.0f, at, out));
    const float inside[3] = {0, 3, 25};
    Check("meet: inside, the nearest way out", Meet(inside, to, c, 1.0f, at, out) &&
                                                   out[1] > 0.99f &&
                                                   std::fabs(at[1] - 5.0f) < 1e-3f);
    const float over[3] = {0, 0, 70}, down[3] = {0, 0, 40};
    Check("meet: the end", Meet(over, down, c, 1.0f, at, out) && out[2] > 0.99f &&
                               std::fabs(at[2] - 55.0f) < 0.05f);
    const float still[3] = {20, 0, 25};
    Check("meet: not moving and out", !Meet(from, still, c, 1.0f, at, out));
}

// The blade held level in front of him, its hand at his right, moved into his belly.
void TestSwingIntoTorso() {
    Capsule caps[kMostCapsules];
    Build(Standing(), caps);
    const Shape shape = Straight(kHandZ);
    Stopper stopper;
    const float way[3] = {0, 1, 0};
    float worst = 0.0f;
    bool touched = false;
    Correction fix;
    float sword[16];
    for (int step = 0; step <= 40; ++step) {
        const float hand[3] = {40.0f - step, -35.0f, 115.0f};
        MakeSword(hand, way, sword);
        fix = stopper.Update(sword, shape, caps, kMostCapsules, nullptr, 0, true, kDt,
                             bt::kTurnLength);
        float drawn[kSamples][3];
        Drawn(sword, shape, fix, drawn);
        worst = std::fmax(worst, Into(drawn, shape, caps, kMostCapsules));
        touched = touched || stopper.touching();
    }
    Check("torso: touched", touched && stopper.touching() && stopper.planes() > 0);
    Check("torso: never in him", worst < 0.2f);
    Check("torso: held off", Size(fix) > 5.0f);
    // Held there, it does not shake: the same pose gives the same, image after image, and
    // twice for the two eyes.
    for (int step = 0; step < 20; ++step) {  // it settles on the curve of his belly
        fix = stopper.Update(sword, shape, caps, kMostCapsules, nullptr, 0, true, kDt,
                             bt::kTurnLength);
    }
    Correction before = fix;
    float change = 0.0f;
    for (int step = 0; step < 60; ++step) {
        fix = stopper.Update(sword, shape, caps, kMostCapsules, nullptr, 0, true,
                             step % 2 ? 1.0e-4f : kDt, bt::kTurnLength);
        float d[3] = {fix.move[0] - before.move[0], fix.move[1] - before.move[1],
                      fix.move[2] - before.move[2]};
        float t[3] = {fix.turn[0] - before.turn[0], fix.turn[1] - before.turn[1],
                      fix.turn[2] - before.turn[2]};
        change = std::fmax(change, std::sqrt(bt::Dot(d, d)) + 30.0f * std::sqrt(bt::Dot(t, t)));
        before = fix;
    }
    Check("torso: still, no jitter", change < 0.01f);
    // Back out: it lets go, and glides to the player's sword.
    for (int step = 0; step < 60; ++step) {
        const float hand[3] = {40.0f + step, -35.0f, 115.0f};
        MakeSword(hand, way, sword);
        fix = stopper.Update(sword, shape, caps, kMostCapsules, nullptr, 0, true, kDt,
                             bt::kTurnLength);
    }
    Check("torso: let go", !stopper.touching() && stopper.planes() == 0 && Size(fix) < 0.1f);
}

// One fast swing through his thin upper arm, in one image: stays on the near side.
void TestFastThroughArm() {
    Capsule caps[kMostCapsules] = {};
    const float a[3] = {0, 0, 0}, b[3] = {0, 0, 30};
    Set(a, b, kUpperArm, &caps[kUpperArmLeft]);
    const Shape shape = Straight(kHandZ);
    Stopper stopper;
    const float way[3] = {1, 0, 0};
    float sword[16];
    const float start[3] = {-20, -12, 15};
    MakeSword(start, way, sword);
    stopper.Update(sword, shape, caps, kMostCapsules, nullptr, 0, true, kDt, bt::kTurnLength);
    const float end[3] = {-20, 12, 15};  // the blade goes from y -12 to 12 through the arm
    MakeSword(end, way, sword);
    const Correction fix =
        stopper.Update(sword, shape, caps, kMostCapsules, nullptr, 0, true, kDt, bt::kTurnLength);
    float drawn[kSamples][3];
    Drawn(sword, shape, fix, drawn);
    Check("fast: stopped", stopper.touching());
    Check("fast: not in it", Into(drawn, shape, caps, kMostCapsules) < 0.2f);
    bool near = true;
    for (int i = 0; i < kSamples; ++i) {
        if (drawn[i][0] > -6.0f && drawn[i][0] < 6.0f) {
            near = near && drawn[i][1] < 0.0f;
        }
    }
    Check("fast: on the near side", near);
}

// Drawn out of the scabbard across his belly, it begins in him: not stopped until it is out,
// and then stopped again.
void TestStartsInside() {
    Capsule caps[kMostCapsules];
    Build(Standing(), caps);
    const Shape shape = Straight(kHandZ);
    Stopper stopper;
    const float way[3] = {0, 1, 0};
    float sword[16];
    const float inside[3] = {5, -35, 115};
    MakeSword(inside, way, sword);
    Correction fix =
        stopper.Update(sword, shape, caps, kMostCapsules, nullptr, 0, true, kDt, bt::kTurnLength);
    Check("start: not stopped", Size(fix) < 1e-3f && stopper.passing() != 0 &&
                                    stopper.started() == 1);
    for (int step = 0; step <= 30; ++step) {
        const float hand[3] = {5.0f + step, -35.0f, 115.0f};
        MakeSword(hand, way, sword);
        fix = stopper.Update(sword, shape, caps, kMostCapsules, nullptr, 0, true, kDt,
                             bt::kTurnLength);
    }
    Check("start: out of it", stopper.passing() == 0 && Size(fix) < 1e-3f);
    float worst = 0.0f;
    for (int step = 0; step <= 30; ++step) {
        const float hand[3] = {35.0f - step, -35.0f, 115.0f};
        MakeSword(hand, way, sword);
        fix = stopper.Update(sword, shape, caps, kMostCapsules, nullptr, 0, true, kDt,
                             bt::kTurnLength);
        float drawn[kSamples][3];
        Drawn(sword, shape, fix, drawn);
        worst = std::fmax(worst, Into(drawn, shape, caps, kMostCapsules));
    }
    Check("start: then stopped again", stopper.touching() && worst < 0.2f);
}

// Near the scabbard's path it is never stopped, so that it goes in at his hip.
void TestScabbard() {
    Capsule caps[kMostCapsules];
    Build(Standing(), caps);
    const Shape shape = Straight(kHandZ);
    Capsule skip;
    const float a[3] = {0, 0, 105}, b[3] = {-10, 60, 105};
    std::memcpy(skip.a, a, sizeof(a));
    std::memcpy(skip.b, b, sizeof(b));
    skip.radius = 200.0f;  // all of the blade
    Stopper stopper;
    const float way[3] = {0, 1, 0};
    float sword[16];
    Correction fix;
    for (int step = 0; step <= 40; ++step) {
        const float hand[3] = {40.0f - step, -35.0f, 115.0f};
        MakeSword(hand, way, sword);
        fix = stopper.Update(sword, shape, caps, kMostCapsules, &skip, 1, true, kDt,
                             bt::kTurnLength);
    }
    Check("scabbard: not stopped there", !stopper.touching() && Size(fix) < 1e-3f);
}

// Off (a finisher, sheathing): nothing once it has glided back.
void TestInactive() {
    Capsule caps[kMostCapsules];
    Build(Standing(), caps);
    const Shape shape = Straight(kHandZ);
    Stopper stopper;
    const float way[3] = {0, 1, 0};
    float sword[16];
    Correction fix;
    for (int step = 0; step <= 30; ++step) {
        const float hand[3] = {40.0f - step, -35.0f, 115.0f};
        MakeSword(hand, way, sword);
        fix = stopper.Update(sword, shape, caps, kMostCapsules, nullptr, 0, true, kDt,
                             bt::kTurnLength);
    }
    const float held = Size(fix);
    fix = stopper.Update(sword, shape, caps, kMostCapsules, nullptr, 0, false, kDt,
                         bt::kTurnLength);
    Check("off: glides, no jump", held > 1.0f && Size(fix) > 0.5f * held && !stopper.touching());
    for (int step = 0; step < 90; ++step) {
        fix = stopper.Update(sword, shape, caps, kMostCapsules, nullptr, 0, false, kDt,
                             bt::kTurnLength);
    }
    Check("off: nothing after the glide", Size(fix) < 0.01f);
    float bad[16];
    std::memcpy(bad, sword, sizeof(bad));
    bad[12] = std::numeric_limits<float>::quiet_NaN();
    fix = stopper.Update(bad, shape, caps, kMostCapsules, nullptr, 0, true, kDt,
                         bt::kTurnLength);
    Check("off: not a number", Size(fix) == 0.0f && !stopper.touching());
}

// Pushed far through him, it lets the body through rather than bend his wrist round.
void TestThrough() {
    Capsule caps[kMostCapsules];
    Build(Standing(), caps);
    const Shape shape = Straight(kHandZ);
    Stopper stopper;
    const float way[3] = {0, 1, 0};
    float sword[16];
    Correction fix;
    for (int step = 0; step <= 90; ++step) {
        const float hand[3] = {40.0f - step, -35.0f, 115.0f};
        MakeSword(hand, way, sword);
        fix = stopper.Update(sword, shape, caps, kMostCapsules, nullptr, 0, true, kDt,
                             bt::kTurnLength);
    }
    Check("through: let through", stopper.through() >= 1);
    for (int step = 0; step < 90; ++step) {
        fix = stopper.Update(sword, shape, caps, kMostCapsules, nullptr, 0, true, kDt,
                             bt::kTurnLength);
    }
    Check("through: then with the player's", Size(fix) < 0.01f && !stopper.touching());
}

// His thigh moves onto the still blade (walking): pushed out the near way.
void TestLimbMoves() {
    Capsule caps[kMostCapsules] = {};
    const Shape shape = Straight(kHandZ);
    Stopper stopper;
    const float way[3] = {0, 0, -1};  // pointing down beside his leg
    float sword[16];
    const float hand[3] = {20, -12, 100};
    MakeSword(hand, way, sword);
    float worst = 0.0f;
    Correction fix;
    for (int step = 0; step <= 20; ++step) {
        const float x = 0.8f * step;  // the knee comes forward to x = 16
        const float hip[3] = {0, -12, 95}, knee[3] = {x, -12, 50};
        Set(hip, knee, kThigh, &caps[kThighRight]);
        fix = stopper.Update(sword, shape, caps, kMostCapsules, nullptr, 0, true, kDt,
                             bt::kTurnLength);
        float drawn[kSamples][3];
        Drawn(sword, shape, fix, drawn);
        worst = std::fmax(worst, Into(drawn, shape, caps, kMostCapsules));
    }
    float drawn[kSamples][3];
    Drawn(sword, shape, fix, drawn);
    Check("limb: pushed", stopper.touching() && worst < 1.0f);
    Check("limb: to the front", drawn[kSamples - 1][0] > 20.5f);
}

// His armour (2026-12-10): the capsules stand out by the pads, the shoulder guards and the
// skirt are there, bare is as before, and the arm exemptions carry to the guards.
Joints WithArms() {
    Joints j = Standing();
    j.upperArm[0] = j.upperArm[1] = true;
    j.forearm[0] = true;
    for (int side = 0; side < 2; ++side) {
        const float y = side == 0 ? 20.0f : -20.0f;
        const float shoulder[3] = {0, y, 145}, elbow[3] = {0, y, 115}, wrist[3] = {20, y, 105};
        const float fingers[3] = {1, 0, 0};
        std::memcpy(j.shoulder[side], shoulder, sizeof(shoulder));
        std::memcpy(j.elbow[side], elbow, sizeof(elbow));
        std::memcpy(j.wrist[side], wrist, sizeof(wrist));
        std::memcpy(j.fingers[side], fingers, sizeof(fingers));
    }
    return j;
}

void TestArmourBuild() {
    const Armour armour;
    Capsule bare[kMostCapsules], worn[kMostCapsules];
    Build(WithArms(), bare);
    Build(WithArms(), worn, armour);
    Check("armour: bare has no guards", !Present(bare[kShoulderLeft]) && !Present(bare[kSkirtLeft]) &&
                                            !Present(bare[kShoulderRight]) && !Present(bare[kSkirtRight]));
    Check("armour: bare radii as before", bare[kTorsoLeft].radius == kTorso && bare[kThighLeft].radius == kThigh &&
                                              bare[kForearmLeft].radius == kForearm);
    Check("armour: torso padded", std::fabs(worn[kTorsoLeft].radius - (kTorso + armour.Pad(kRegionTorso))) < 1e-4f);
    Check("armour: breastplate forward",
          std::fabs(worn[kTorsoLeft].a[0] - (kTorsoForward + armour.Pad(kRegionChest))) < 1e-4f);
    // The front of him is where the gadgets were measured on the armour (19 to 21 cm).
    const float front = worn[kTorsoLeft].b[0] + worn[kTorsoLeft].radius;
    Check("armour: the front at the measured armour", front >= 19.0f && front <= 22.0f);
    Check("armour: bracer measured", std::fabs(worn[kForearmLeft].radius - 6.5f) < 1e-4f);
    Check("armour: limbs padded", worn[kThighLeft].radius > kThigh && worn[kShinRight].radius > kShin &&
                                      worn[kUpperArmRight].radius > kUpperArm);
    Check("armour: palm not padded", worn[kPalmLeft].radius == kPalm);
    Check("armour: shoulder guards", Present(worn[kShoulderLeft]) && Present(worn[kShoulderRight]) &&
                                         worn[kShoulderLeft].radius > worn[kUpperArmLeft].radius &&
                                         std::fabs(worn[kShoulderLeft].a[2] - (145 - kShoulderFrom)) < 1e-3f &&
                                         std::fabs(worn[kShoulderLeft].b[2] - (145 - kShoulderTo)) < 1e-3f);
    Check("armour: skirt round the hips", Present(worn[kSkirtLeft]) && Present(worn[kSkirtRight]) &&
                                              worn[kSkirtLeft].radius > worn[kThighLeft].radius &&
                                              worn[kSkirtLeft].a[2] == 95.0f &&
                                              worn[kSkirtLeft].b[2] < 95.0f && worn[kSkirtLeft].b[2] > 50.0f);
    // An arm that is no stop (the hand's own in reverse, ArmStopsFor) has no guard either.
    Joints j = WithArms();
    j.upperArm[1] = false;
    Build(j, worn, armour);
    Check("armour: no guard on an exempt arm", !Present(worn[kUpperArmRight]) && !Present(worn[kShoulderRight]) &&
                                                   Present(worn[kShoulderLeft]));
    j.forearm[1] = false;
    Check("armour: no forearm for the hand on it", !Present(worn[kForearmRight]) && !Present(worn[kPalmRight]));
    Armour off = armour;
    off.on = false;
    Build(WithArms(), worn, off);
    bool same = true;
    for (int c = 0; c < kMostCapsules; ++c) {
        same = same && worn[c].radius == bare[c].radius;
    }
    Check("armour: off is bare", same && Same(off, Armour::Bare()) && !Same(armour, Armour::Bare()) && off.Pad(kRegionTorso) == 0.0f);
    Armour wild = armour;
    wild.pad[kRegionThigh] = 500.0f;
    wild.pad[kRegionShin] = std::numeric_limits<float>::quiet_NaN();
    wild.pad[kRegionArm] = -4.0f;
    Check("armour: pads held in range", wild.Pad(kRegionThigh) == kMostPad && wild.Pad(kRegionShin) == 0.0f &&
                                            wild.Pad(kRegionArm) == 0.0f);
    Check("armour: names", RegionOf("skirt") == kRegionSkirt && RegionOf("nope") < 0 &&
                               RegionOfPart(kShoulderLeft) == kRegionShoulder && RegionOfPart(kPalmLeft) < 0 &&
                               std::strcmp(PartName(kShoulderLeft), "his left shoulder guard") == 0);
}

// The owner's report: a blade that passed into his bare body's margin (inside the armour)
// now stops at the armour's surface, not 6 cm inside it.
void TestArmourStops() {
    const Armour armour;
    Capsule caps[kMostCapsules];
    Build(Standing(), caps, armour);
    const Shape shape = Straight(kHandZ);
    Stopper stopper;
    // Level across his front, at chest height, moved back toward him.
    const float way[3] = {0, 1, 0};
    float sword[16];
    Correction fix;
    float worst = 0.0f, nearest = 1.0e9f;
    for (int step = 0; step <= 40; ++step) {
        const float hand[3] = {45.0f - step, -35.0f, 125.0f};
        MakeSword(hand, way, sword);
        fix = stopper.Update(sword, shape, caps, kMostCapsules, nullptr, 0, true, kDt, bt::kTurnLength);
        float drawn[kSamples][3];
        Drawn(sword, shape, fix, drawn);
        worst = std::fmax(worst, Into(drawn, shape, caps, kMostCapsules));
        for (int i = 0; i < kSamples; ++i) {
            if (std::fabs(drawn[i][1]) < 5.0f) {
                nearest = std::fmin(nearest, drawn[i][0]);
            }
        }
    }
    Check("armour stop: touched", stopper.touching());
    Check("armour stop: never in the armour", worst < 0.2f);
    // The blade's middle stays outside the breastplate (19 cm and more in front of the spine),
    // where the bare body let it come to 14.5 + its own radius.
    Check("armour stop: held at the breastplate", nearest > 19.0f);
    // A blade along his side, moved in onto his left shoulder guard from outside.
    Build(WithArms(), caps, armour);
    stopper.Reset();
    const float down[3] = {1, 0, 0};
    worst = 0.0f;
    bool guard = false;
    for (int step = 0; step <= 30; ++step) {
        const float hand[3] = {-20.0f, 50.0f - step, 140.0f};
        MakeSword(hand, down, sword);
        fix = stopper.Update(sword, shape, caps, kMostCapsules, nullptr, 0, true, kDt, bt::kTurnLength);
        float drawn[kSamples][3];
        Drawn(sword, shape, fix, drawn);
        worst = std::fmax(worst, Into(drawn, shape, caps, kMostCapsules));
        guard = guard || (stopper.met() & (1u << kShoulderLeft)) != 0;
    }
    Check("armour stop: the shoulder guard stops it", guard && worst < 0.2f);
}

// Two hands on the hilt (the left on it: no forearm), the blade held up in front: the armour
// does not lock it, and it is not stopped where it starts.
void TestArmourTwoHands() {
    const Armour armour;
    Joints j = WithArms();
    j.forearm[0] = false;  // the second hand on the hilt
    Capsule caps[kMostCapsules];
    Build(j, caps, armour);
    const Shape shape = Straight(kHandZ);
    Stopper stopper;
    const float up[3] = {0.6f, 0.0f, 0.8f};
    float sword[16];
    Correction fix;
    for (int step = 0; step <= 30; ++step) {
        const float hand[3] = {35.0f, -5.0f + 0.3f * step, 110.0f};
        MakeSword(hand, up, sword);
        fix = stopper.Update(sword, shape, caps, kMostCapsules, nullptr, 0, true, kDt, bt::kTurnLength);
    }
    Check("armour two hands: free in front of him", !stopper.touching() && Size(fix) < 1e-3f &&
                                                        stopper.started() == 0);
}

void TestMoveHand() {
    Correction fix;
    fix.turn[2] = 0.5f;
    fix.move[0] = 3.0f;
    const float pivot[3] = {1, 2, 3};
    float wrist[3] = {5, 2, 3}, fingers[3] = {1, 0, 0}, thumb[3] = {0, 1, 0};
    float want[3];
    bt::Place(fix, pivot, wrist, want);
    MoveHand(fix, pivot, wrist, fingers, thumb);
    Check("hand: wrist", bt::Distance(want, wrist) < 1e-4f);
    Check("hand: turned", std::fabs(fingers[0] - std::cos(0.5f)) < 1e-4f &&
                              std::fabs(fingers[1] - std::sin(0.5f)) < 1e-4f &&
                              std::fabs(bt::Dot(fingers, thumb)) < 1e-4f);
}

}  // namespace

int main() {
    TestBuild();
    TestMeet();
    TestSwingIntoTorso();
    TestFastThroughArm();
    TestStartsInside();
    TestScabbard();
    TestInactive();
    TestThrough();
    TestLimbMoves();
    TestMoveHand();
    TestArmourBuild();
    TestArmourStops();
    TestArmourTwoHands();
    std::printf("sword_body_selftest: %d checks, %d failed\n", g_checks, g_failures);
    return g_failures == 0 ? 0 : 1;
}
