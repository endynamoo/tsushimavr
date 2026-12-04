// Offline checks for the native arm solver (src/game/NativeArms.h).
//
//   build\bin\native_arms_selftest.exe

#include <cmath>
#include <cstdio>
#include <cstring>
#include <initializer_list>
#include <vector>

#include "game/NativeArms.h"

using namespace tsv::nativearms;

namespace {

constexpr uint32_t kCount = 655;
int g_checks = 0;
int g_failures = 0;

void Check(const char* name, bool ok, float value = 0.0f) {
    ++g_checks;
    if (!ok) {
        ++g_failures;
        if (g_failures <= 20) {
            std::printf("FAIL %s value=%.5f\n", name, value);
        }
    }
}

float Distance(const float* a, const float* b) {
    const float d[3] = {a[0] - b[0], a[1] - b[1], a[2] - b[2]};
    return std::sqrt(Dot(d, d));
}

float* At(std::vector<float>& joints, uint32_t joint) {
    return joints.data() + joint * 16;
}

// Live values (2026-11-29) in Jin's root frame: position, then local X, Y, Z.
struct Sample {
    uint32_t joint;
    float v[12];
};
const Sample kSamples[] = {
    {499, {10.2f, 14.0f, 143.5f, -0.127f, 0.417f, -0.900f, -0.601f, -0.754f, -0.264f,
           -0.789f, 0.507f, 0.346f}},
    {505, {6.5f, 26.2f, 117.3f, 0.432f, -0.018f, -0.902f, -0.600f, -0.752f, -0.273f,
           -0.673f, 0.659f, -0.336f}},
    {513, {17.1f, 25.7f, 95.6f, 0.519f, -0.154f, -0.841f, -0.627f, -0.737f, -0.252f,
           -0.581f, 0.658f, -0.479f}},
    {546, {-0.2f, -20.7f, 144.3f, 0.251f, 0.344f, 0.905f, 0.367f, -0.899f, 0.240f,
           0.895f, 0.272f, -0.352f}},
    {553, {-7.6f, -30.7f, 117.9f, -0.344f, 0.116f, 0.932f, 0.368f, -0.897f, 0.247f,
           0.864f, 0.427f, 0.266f}},
    {561, {1.0f, -33.5f, 95.5f, -0.498f, -0.068f, 0.864f, 0.480f, -0.852f, 0.209f,
           0.722f, 0.519f, 0.457f}},
};

std::vector<float> MakeSkeleton() {
    std::vector<float> joints(kCount * 16, 0.0f);
    for (uint32_t j = 0; j < kCount; ++j) {
        float* m = At(joints, j);
        m[0] = m[5] = m[10] = m[15] = 1.0f;
        m[12] = static_cast<float>(j % 7);
        m[14] = static_cast<float>(j % 11);
    }
    for (const Sample& s : kSamples) {
        float* m = At(joints, s.joint);
        for (int i = 0; i < 3; ++i) {
            m[12 + i] = s.v[i];
            m[i] = s.v[3 + i];
            m[4 + i] = s.v[6 + i];
            m[8 + i] = s.v[9 + i];
        }
    }
    // Helpers and fingers: rigidly offset from the joint whose block they are in.
    for (const ArmJoints& arm : kArms) {
        for (uint32_t j = arm.upper + 1; j <= arm.last; ++j) {
            const uint32_t owner =
                j >= arm.hand ? arm.hand : (j >= arm.forearm ? arm.forearm : arm.upper);
            if (j == owner) {
                continue;
            }
            const float* parent = At(joints, owner);
            float* m = At(joints, j);
            std::memcpy(m, parent, 16 * sizeof(float));
            const float k = static_cast<float>(j - owner);
            for (int i = 0; i < 3; ++i) {
                m[12 + i] += parent[i] * 0.4f * k + parent[4 + i] * 0.1f * k;
            }
        }
    }
    return joints;
}

void CheckRigid(const std::vector<float>& before, const std::vector<float>& after, int side) {
    const ArmJoints& arm = kArms[side];
    for (uint32_t j = 0; j < kCount; ++j) {
        const float* a = before.data() + j * 16;
        const float* b = after.data() + j * 16;
        if (j < arm.upper || j > arm.last) {
            Check("joints outside the arm untouched", std::memcmp(a, b, 64) == 0);
            continue;
        }
        bool finite = true;
        for (int i = 0; i < 16; ++i) {
            finite = finite && std::isfinite(b[i]);
        }
        Check("finite", finite);
        for (int r = 0; r < 3; ++r) {
            Check("axis lengths kept",
                  std::fabs(Dot(b + r * 4, b + r * 4) - Dot(a + r * 4, a + r * 4)) < 2.0e-3f);
        }
        float crossBefore[3], crossAfter[3];
        Cross(a, a + 4, crossBefore);
        Cross(b, b + 4, crossAfter);
        Check("not mirrored", Dot(crossBefore, a + 8) * Dot(crossAfter, b + 8) > 0.0f);
        const uint32_t owner =
            j >= arm.hand ? arm.hand : (j >= arm.forearm ? arm.forearm : arm.upper);
        const float error = Distance(a + 12, before.data() + owner * 16 + 12) -
                            Distance(b + 12, after.data() + owner * 16 + 12);
        Check("moves rigidly with its piece", std::fabs(error) < 0.02f, error);
    }
}

}  // namespace

int main() {
    const std::vector<float> rest = MakeSkeleton();

    // The solver's axis assumptions hold for the measured pose on both arms.
    for (int side = 0; side < 2; ++side) {
        const ArmJoints& arm = kArms[side];
        const float* u = rest.data() + arm.upper * 16;
        const float* f = rest.data() + arm.forearm * 16;
        const float* h = rest.data() + arm.hand * 16;
        float du[3], df[3], hinge[3];
        for (int i = 0; i < 3; ++i) {
            du[i] = f[12 + i] - u[12 + i];
            df[i] = h[12 + i] - f[12 + i];
        }
        Cross(du, df, hinge);
        Normalize(du);
        Normalize(hinge);
        const float sign = side == 0 ? 1.0f : -1.0f;
        Check("bone axis", sign * Dot(du, u) > 0.99f, Dot(du, u));
        Check("hinge axis", Dot(hinge, u + 4) > 0.99f, Dot(hinge, u + 4));
    }

    // Reachable and unreachable targets all around both shoulders.
    for (int side = 0; side < 2; ++side) {
        const ArmJoints& arm = kArms[side];
        const float out = side == 0 ? 1.0f : -1.0f;
        const ElbowGuide pole = {{-0.30f, 0.70f * out, -0.65f},
                                 {0.0f, out, 1.0f},
                                 {0.0f, 0.0f, 1.0f}};
        const float* shoulder = rest.data() + arm.upper * 16 + 12;
        for (const float radius : {2.0f, 20.0f, 35.0f, 50.0f, 80.0f}) {
            for (int yaw = 0; yaw < 12; ++yaw) {
                for (int pitch = -2; pitch <= 2; ++pitch) {
                    const float a = static_cast<float>(yaw) * 0.5236f;
                    const float p = static_cast<float>(pitch) * 0.7f;
                    const float dir[3] = {std::cos(p) * std::cos(a), std::cos(p) * std::sin(a),
                                          std::sin(p)};
                    HandTarget target{};
                    for (int i = 0; i < 3; ++i) {
                        target.wrist[i] = shoulder[i] + dir[i] * radius;
                    }
                    target.fingers[0] = 0.6f;
                    target.fingers[2] = 0.8f;
                    target.thumb[1] = 1.0f;
                    std::vector<float> posed = rest;
                    Check("solves", PoseArm(posed.data(), kCount, side, target, pole));
                    CheckRigid(rest, posed, side);
                    const float* u = At(posed, arm.upper);
                    const float* f = At(posed, arm.forearm);
                    const float* h = At(posed, arm.hand);
                    Check("shoulder fixed", Distance(u + 12, shoulder) < 1.0e-3f);
                    {
                        // Never above both the shoulder and the line to the wrist.
                        float line[3], toElbow[3];
                        for (int i = 0; i < 3; ++i) {
                            line[i] = h[12 + i] - u[12 + i];
                            toElbow[i] = f[12 + i] - u[12 + i];
                        }
                        Normalize(line);
                        const float above = toElbow[2] - line[2] * Dot(toElbow, line);
                        const float limit = std::fmin(above, toElbow[2]);
                        Check("elbow stays below its limit", limit < 0.05f, limit);
                    }
                    Check("upper length",
                          std::fabs(Distance(u + 12, f + 12) -
                                    Distance(shoulder, rest.data() + arm.forearm * 16 + 12)) <
                              0.02f);
                    Check("forearm length",
                          std::fabs(Distance(f + 12, h + 12) -
                                    Distance(rest.data() + arm.forearm * 16 + 12,
                                             rest.data() + arm.hand * 16 + 12)) < 0.02f);
                    if (radius >= 20.0f && radius <= 50.0f) {
                        Check("wrist on target", Distance(h + 12, target.wrist) < 0.05f,
                              Distance(h + 12, target.wrist));
                    }
                    // Fingers and thumb follow the controller on both hands.
                    Check("fingers aligned", out * Dot(h, target.fingers) > 0.998f,
                          out * Dot(h, target.fingers));
                    Check("thumb aligned", -out * Dot(h + 8, target.thumb) > 0.998f,
                          -out * Dot(h + 8, target.thumb));
                    // The joints' own axes still describe the solved arm.
                    float du[3], df[3], hinge[3];
                    for (int i = 0; i < 3; ++i) {
                        du[i] = f[12 + i] - u[12 + i];
                        df[i] = h[12 + i] - f[12 + i];
                    }
                    Cross(du, df, hinge);
                    Normalize(du);
                    Check("bone axis kept", out * Dot(du, u) > 0.99f, out * Dot(du, u));
                    if (Normalize(hinge)) {
                        Check("elbow bends the right way", Dot(hinge, u + 4) > 0.99f,
                              Dot(hinge, u + 4));
                    }
                }
            }
        }
    }

    // Asking for the current hand pose, with the elbow where it is, changes nothing.
    for (int side = 0; side < 2; ++side) {
        const ArmJoints& arm = kArms[side];
        const float sign = side == 0 ? 1.0f : -1.0f;
        HandTarget same{};
        ElbowGuide guide = {};  // no up vector: the bottom-half limit is off here
        for (int i = 0; i < 3; ++i) {
            const float* h = rest.data() + arm.hand * 16;
            same.wrist[i] = h[12 + i];
            same.fingers[i] = sign * h[i];
            same.thumb[i] = -sign * h[8 + i];
            guide.natural[i] = rest[arm.forearm * 16 + 12 + i] - rest[arm.upper * 16 + 12 + i];
        }
        std::vector<float> posed = rest;
        Check("identity solves", PoseArm(posed.data(), kCount, side, same, guide));
        float worst = 0.0f;
        for (uint32_t j = arm.upper; j <= arm.last; ++j) {
            worst = std::fmax(worst, Distance(At(posed, j) + 12, rest.data() + j * 16 + 12));
        }
        Check("identity keeps the pose", worst < 0.5f, worst);
    }

    // Elbow raise ("chicken flap"): hand in front of the chest, turned step by step
    // from in line with the natural forearm toward pointing inward.
    for (int side = 0; side < 2; ++side) {
        const ArmJoints& arm = kArms[side];
        const float out = side == 0 ? 1.0f : -1.0f;
        const ElbowGuide guide = {{-0.30f, 0.70f * out, -0.65f},
                                  {0.0f, out, 1.0f},
                                  {0.0f, 0.0f, 1.0f}};
        const float* shoulder = rest.data() + arm.upper * 16 + 12;
        HandTarget target{};
        target.wrist[0] = shoulder[0] + 24.0f;
        target.wrist[1] = shoulder[1] - 6.0f * out;
        target.wrist[2] = shoulder[2] - 16.0f;

        // The natural forearm direction, from a solve whose hand is in line with it.
        float fore[3] = {1.0f, 0.0f, 0.0f};
        for (int pass = 0; pass < 8; ++pass) {
            for (int i = 0; i < 3; ++i) {
                target.fingers[i] = fore[i];
            }
            const float thumbHint[3] = {0.1f, 0.2f, 1.0f};
            for (int i = 0; i < 3; ++i) {
                target.thumb[i] = thumbHint[i];
            }
            std::vector<float> posed = rest;
            Check("natural solve", PoseArm(posed.data(), kCount, side, target, guide));
            for (int i = 0; i < 3; ++i) {
                fore[i] = At(posed, arm.hand)[12 + i] - At(posed, arm.forearm)[12 + i];
            }
            Normalize(fore);
        }

        // Bend inward, in the plane of the forearm and the inward direction.
        const float inward[3] = {0.0f, -out, 0.0f};
        Basis plane;
        Check("bend plane", MakeBasis(fore, inward, &plane));
        float previousLift = 0.0f, lift = 0.0f, startZ = 0.0f, liftAtFull = 0.0f;
        float previousElbow[3]{};
        float largestStep = 0.0f, liftBelowStart = 0.0f;
        bool monotonic = true;
        float highest = -1.0e9f;
        for (int degrees = 0; degrees <= 150; ++degrees) {
            const float angle = static_cast<float>(degrees) * 0.0174532925f;
            for (int i = 0; i < 3; ++i) {
                target.fingers[i] = plane.row[0][i] * std::cos(angle) +
                                    plane.row[1][i] * std::sin(angle);
                target.thumb[i] = plane.row[2][i];
            }
            std::vector<float> posed = rest;
            Check("flap solve", PoseArm(posed.data(), kCount, side, target, guide, &lift));
            const float* elbow = At(posed, arm.forearm) + 12;
            if (degrees == 0) {
                startZ = elbow[2];
            } else {
                largestStep = std::fmax(largestStep, Distance(elbow, previousElbow));
                monotonic = monotonic && lift >= previousLift - 1.0e-3f;
            }
            if (degrees <= 24) {
                liftBelowStart = std::fmax(liftBelowStart, lift);
            }
            if (degrees == 80) {
                liftAtFull = lift;
            }
            highest = std::fmax(highest, elbow[2]);
            previousLift = lift;
            for (int i = 0; i < 3; ++i) {
                previousElbow[i] = elbow[i];
            }
            Check("hand still follows the controller",
                  Distance(At(posed, arm.hand) + 12, target.wrist) < 0.05f);
        }
        Check("no lift below 25 degrees", liftBelowStart < 1.0e-4f, liftBelowStart);
        Check("fully raised at 80 degrees", liftAtFull > 0.98f, liftAtFull);
        Check("lift grows with the bend", monotonic);
        Check("elbow rises far", highest - startZ > 12.0f, highest - startZ);
        Check("elbow reaches shoulder height", highest > shoulder[2] - 2.0f,
              highest - shoulder[2]);
        Check("elbow never passes the shoulder", highest < shoulder[2] + 0.05f, highest - shoulder[2]);
        Check("no elbow jump (cm per degree)", largestStep < 5.0f, largestStep);
    }

    // The lift eases in and out: no jump, no sudden change of speed, modest top speed.
    {
        constexpr int kSteps = 1000;
        constexpr float kStep = 1.0f / kSteps;
        float previous = EaseLift(0.0f);
        float previousSpeed = 0.0f;
        float topSpeed = 0.0f;
        float largestChange = 0.0f;
        bool rising = true;
        for (int i = 1; i <= kSteps; ++i) {
            const float value = EaseLift(static_cast<float>(i) * kStep);
            const float speed = (value - previous) / kStep;
            rising = rising && value >= previous - 1.0e-6f;
            topSpeed = std::fmax(topSpeed, speed);
            largestChange = std::fmax(largestChange, std::fabs(speed - previousSpeed));
            previous = value;
            previousSpeed = speed;
        }
        Check("ease starts at 0", EaseLift(0.0f) == 0.0f && EaseLift(-1.0f) == 0.0f);
        Check("ease ends at 1", EaseLift(1.0f) == 1.0f && EaseLift(2.0f) == 1.0f);
        Check("ease handles NaN", EaseLift(NAN) == 0.0f);
        Check("ease halfway", std::fabs(EaseLift(0.5f) - 0.5f) < 1.0e-4f, EaseLift(0.5f));
        Check("ease never reverses", rising);
        Check("ease top speed", topSpeed < 1.27f, topSpeed);
        Check("ease has no speed jolt", largestChange < 0.05f, largestChange);
        Check("ease stops gently", previousSpeed < 0.05f, previousSpeed);
    }

    // Grip frames. Thumb up, fingers forward: -Z is up, +X is right, so +Y is back.
    // Game axes: forward +X, left +Y, up +Z.
    const float position[3] = {0.0f, 0.0f, 0.0f};
    const float gripX[3] = {0.0f, -1.0f, 0.0f};
    const float gripZ[3] = {0.0f, 0.0f, -1.0f};
    float gripY[3];
    Cross(gripZ, gripX, gripY);
    for (int side = 0; side < 2; ++side) {
        const HandTarget t = TargetFromGrip(side, position, gripX, gripY, gripZ, 7.0f, 3.0f);
        Check("fingers forward", t.fingers[0] > 0.999f, t.fingers[0]);
        Check("thumb up", t.thumb[2] > 0.999f, t.thumb[2]);
        Check("wrist behind the grip", std::fabs(t.wrist[0] + 7.0f) < 1.0e-4f, t.wrist[0]);
        // Palms face each other, so each wrist sits on the outer side.
        const float outer = side == 0 ? 3.0f : -3.0f;
        Check("wrist on the back of the hand", std::fabs(t.wrist[1] - outer) < 1.0e-4f,
              t.wrist[1]);
    }

    // Bad input changes nothing.
    {
        std::vector<float> broken = rest;
        At(broken, 505)[12] += 30.0f;
        const std::vector<float> copy = broken;
        HandTarget target{};
        target.wrist[0] = 30.0f;
        target.wrist[2] = 120.0f;
        target.fingers[0] = target.thumb[2] = 1.0f;
        const ElbowGuide pole = {
            {0.0f, 0.0f, -1.0f}, {0.0f, 1.0f, 0.0f}, {0.0f, 0.0f, 1.0f}};
        Check("wrong bone length refused", !PoseArm(broken.data(), kCount, 0, target, pole));
        Check("refusal changes nothing", broken == copy);
        std::vector<float> fine = rest;
        target.wrist[0] = NAN;
        Check("NaN refused", !PoseArm(fine.data(), kCount, 0, target, pole));
        Check("short skeleton refused", !PoseArm(fine.data(), 500, 0, target, pole));
        Check("NaN changes nothing", fine == rest);
    }

    // Handing an arm over: 0 is the hand as it is, 1 is the target, and no value in
    // between is unusable, even for opposite directions.
    for (int side = 0; side < 2; ++side) {
        const float* hand = rest.data() + kArms[side].hand * 16;
        const float sign = side == 0 ? 1.0f : -1.0f;
        for (int flip = 0; flip < 3; ++flip) {
            HandTarget wanted{};
            for (int i = 0; i < 3; ++i) {
                wanted.wrist[i] = hand[12 + i] + 10.0f;
                // As it is, then the opposite way round, then the two swapped.
                wanted.fingers[i] = flip == 2 ? -sign * hand[8 + i]
                                              : sign * hand[i] * (flip ? -1.0f : 1.0f);
                wanted.thumb[i] = flip == 2 ? sign * hand[i]
                                            : -sign * hand[8 + i] * (flip ? -1.0f : 1.0f);
            }
            for (int step = 0; step <= 20; ++step) {
                const float u = static_cast<float>(step) / 20.0f;
                HandTarget mixed = wanted;
                Check("blend accepted", BlendFromHand(rest.data(), kCount, side, u, &mixed));
                Check("wrist blends evenly",
                      std::fabs(mixed.wrist[0] - hand[12] - 10.0f * u) < 1e-3f, mixed.wrist[0]);
                Basis basis;
                Check("blended hand is usable", MakeBasis(mixed.fingers, mixed.thumb, &basis));
                if (step == 20) {
                    Check("1 is the target", std::memcmp(&mixed, &wanted, sizeof(mixed)) == 0);
                }
                if (step == 0) {
                    float apart = 0.0f;
                    for (int i = 0; i < 3; ++i) {
                        apart += std::fabs(mixed.fingers[i] - sign * hand[i]) +
                                 std::fabs(mixed.thumb[i] + sign * hand[8 + i]);
                    }
                    Check("0 is the hand as it is", apart < 0.01f, apart);
                }
            }
        }
        HandTarget any{};
        Check("NaN blend refused", !BlendFromHand(rest.data(), kCount, side, NAN, &any));
        Check("short skeleton refused", !BlendFromHand(rest.data(), 500, side, 0.5f, &any));
    }

    // The reach buffer: nothing changes within reach, it starts without a jump, hits
    // the target exactly while it lasts, and stops at its limit.
    for (int side = 0; side < 2; ++side) {
        const ArmJoints& arm = kArms[side];
        const float out = side == 0 ? 1.0f : -1.0f;
        ElbowGuide rigid = {{-0.30f, 0.70f * out, -0.65f}, {0.0f, out, 1.0f}, {0.0f, 0.0f, 1.0f}};
        ElbowGuide buffer = rigid;
        buffer.stretch = kReachBuffer;
        const float* shoulder = rest.data() + arm.upper * 16 + 12;
        const float l1 = Distance(shoulder, rest.data() + arm.forearm * 16 + 12);
        const float l2 = Distance(rest.data() + arm.forearm * 16 + 12,
                                  rest.data() + arm.hand * 16 + 12);
        const float longest = (l1 + l2) * 0.995f;
        for (int yaw = 0; yaw < 12; ++yaw) {
            const float a = static_cast<float>(yaw) * 0.5236f;
            const float dir[3] = {0.95f * std::cos(a), 0.95f * std::sin(a), -0.3122499f};
            std::vector<float> previous;
            for (int mm = 400; mm <= 800; ++mm) {
                const float radius = static_cast<float>(mm) * 0.1f;
                HandTarget target{};
                for (int i = 0; i < 3; ++i) {
                    target.wrist[i] = shoulder[i] + dir[i] * radius;
                }
                target.fingers[0] = 0.6f;
                target.fingers[2] = 0.8f;
                target.thumb[1] = 1.0f;
                std::vector<float> posed = rest;
                Check("buffer solves", PoseArm(posed.data(), kCount, side, target, buffer));
                if (radius <= longest) {
                    std::vector<float> plain = rest;
                    PoseArm(plain.data(), kCount, side, target, rigid);
                    Check("within reach nothing changes", posed == plain);
                }
                const float* elbow = posed.data() + arm.forearm * 16 + 12;
                const float* wrist = posed.data() + arm.hand * 16 + 12;
                const float upperRatio = Distance(shoulder, elbow) / l1;
                const float foreRatio = Distance(elbow, wrist) / l2;
                Check("both bones stretch alike", std::fabs(upperRatio - foreRatio) < 2e-3f,
                      upperRatio - foreRatio);
                Check("never longer than the buffer",
                      upperRatio < 1.0f + kReachBuffer + 2e-3f && upperRatio > 1.0f - 2e-3f,
                      upperRatio);
                if (radius <= longest * (1.0f + kReachBuffer)) {
                    Check("hand meets the target", Distance(wrist, target.wrist) < 0.05f,
                          Distance(wrist, target.wrist));
                } else {
                    Check("then stops at its limit",
                          std::fabs(Distance(shoulder, wrist) -
                                    longest * (1.0f + kReachBuffer)) < 0.05f,
                          Distance(shoulder, wrist));
                }
                // Fingers are part of the hand, and must never stretch.
                for (uint32_t j = arm.hand; j <= arm.last; ++j) {
                    Check("hand keeps its size",
                          std::fabs(Distance(posed.data() + j * 16 + 12, wrist) -
                                    Distance(rest.data() + j * 16 + 12,
                                             rest.data() + arm.hand * 16 + 12)) < 0.02f);
                }
                if (!previous.empty()) {
                    // 1 mm steps. Near straight, an elbow always moves faster than
                    // the hand, so it gets more room.
                    const float hand = Distance(wrist, previous.data() + arm.hand * 16 + 12);
                    Check("hand does not jump", hand < 0.15f, hand);
                    const float bend =
                        Distance(elbow, previous.data() + arm.forearm * 16 + 12);
                    Check("elbow does not jump", bend < 1.2f, bend);
                }
                previous = posed;
            }
        }
    }

    // One-hand guard (LeftArmKeep): in a pair the left arm stays the player's, unless his
    // left hand held the hilt when the game took the body.
    {
        const float dt = 1.0f / 72.0f;
        LeftArmKeep one;
        Check("keep: no pair, the arms as they are", one.Update(1.0f, false, false, dt) == 1.0f &&
                                                        one.Update(0.4f, false, false, dt) == 0.4f);
        one = LeftArmKeep();
        one.Update(1.0f, false, false, dt);
        float least = 1.0f;
        for (int i = 10; i >= 0; --i) {  // the game takes him
            least = std::fmin(least, one.Update(0.1f * static_cast<float>(i), true, false, dt));
        }
        Check("keep: one hand: the left arm never leaves the player", least == 1.0f, least);
        Check("keep: still his with the arms all the game's",
              one.Update(0.0f, true, false, dt) == 1.0f);
        // The pair lets go into the game's finisher: the left glides to the game's.
        float after = one.Update(0.0f, false, false, dt);
        Check("keep: no jump when it ends", after > 0.85f && after < 1.0f, after);
        for (int i = 0; i < 20; ++i) {
            after = one.Update(0.0f, false, false, dt);
        }
        Check("keep: then the game's", after == 0.0f, after);

        LeftArmKeep two;
        two.Update(1.0f, false, true, dt);  // both hands on the hilt
        // The left lets go of the hilt as soon as the arms are not all his: still two hands.
        const float a = two.Update(0.8f, true, false, dt);
        const float b = two.Update(0.0f, true, false, dt);
        Check("keep: two hands: both arms are the game's",
              a == 0.8f && b == 0.0f && two.twoHands());

        // A pair that began while the game already had his arms (a climb): it glides in.
        LeftArmKeep late;
        late.Update(0.0f, false, false, dt);
        const float first = late.Update(0.0f, true, false, dt);
        Check("keep: from the game's, it glides", first > 0.0f && first < 0.2f, first);
        Check("keep: not a number stays one", std::isnan(late.Update(NAN, true, false, dt)));
    }

    std::printf("nativearms: self-test %s checks=%d failures=%d\n",
                g_failures ? "FAILED" : "PASSED", g_checks, g_failures);
    return g_failures ? 1 : 0;
}
