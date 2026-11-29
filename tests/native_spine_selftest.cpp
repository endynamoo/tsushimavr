// Offline checks for the upper-body follow (src/game/NativeSpine.h).
//
//   build\bin\native_spine_selftest.exe

#include <cmath>
#include <cstdio>
#include <cstring>
#include <initializer_list>
#include <vector>

#include "game/NativeSpine.h"

using namespace tsv::nativespine;
using tsv::nativearms::Cross;
using tsv::nativearms::Dot;

namespace {

constexpr uint32_t kCount = 655;
constexpr float kDegrees = 57.2957795f;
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

const float* Joint(const std::vector<float>& joints, uint32_t joint) {
    return joints.data() + joint * 16;
}

float Distance(const float* a, const float* b) {
    const float d[3] = {a[0] - b[0], a[1] - b[1], a[2] - b[2]};
    return std::sqrt(Dot(d, d));
}

// Live positions (2026-11-29) in Jin's root frame; every other joint is filler.
std::vector<float> MakeSkeleton() {
    std::vector<float> joints(kCount * 16, 0.0f);
    for (uint32_t j = 0; j < kCount; ++j) {
        float* m = joints.data() + j * 16;
        m[0] = m[5] = m[10] = m[15] = 1.0f;
        m[12] = static_cast<float>(j % 13) - 6.0f;
        m[13] = static_cast<float>(j % 17) - 8.0f;
        m[14] = j > 12 && j <= 590 ? 130.0f + static_cast<float>(j % 23) : 60.0f;
    }
    const struct {
        uint32_t joint;
        float p[3];
    } live[] = {{3, {6.14f, -4.86f, 98.08f}},    {4, {6.21f, -4.88f, 99.36f}},
                {5, {6.61f, -4.95f, 104.89f}},   {7, {7.00f, -4.72f, 116.10f}},
                {10, {5.93f, -3.50f, 128.79f}},  {12, {5.41f, -2.49f, 150.54f}},
                {498, {10.20f, 0.71f, 145.88f}}, {545, {4.49f, -8.43f, 146.17f}}};
    for (const auto& item : live) {
        std::memcpy(joints.data() + item.joint * 16 + 12, item.p, sizeof(item.p));
    }
    return joints;
}

void CheckStructure(const std::vector<float>& before, const std::vector<float>& after) {
    for (uint32_t j = 0; j < kCount; ++j) {
        const float* a = Joint(before, j);
        const float* b = Joint(after, j);
        if (j < kSpine[0].joint || j > kSpine[0].last) {
            Check("hips, legs and root untouched", std::memcmp(a, b, 64) == 0);
            continue;
        }
        float cross[3];
        Cross(b, b + 4, cross);
        Check("still a rotation", std::fabs(Dot(cross, b + 8) - 1.0f) < 2.0e-3f,
              Dot(cross, b + 8));
        if (j > kSpine[3].joint && j <= kSpine[3].last) {
            const float change = Distance(b + 12, Joint(after, 10) + 12) -
                                 Distance(a + 12, Joint(before, 10) + 12);
            Check("chest, arms and head move as one piece", std::fabs(change) < 0.02f, change);
        }
    }
    Check("hip joint fixed", Distance(Joint(before, 4) + 12, Joint(after, 4) + 12) < 1.0e-4f);
    const uint32_t chain[] = {4, 5, 7, 10, 12};
    for (int i = 0; i < 4; ++i) {
        const float change =
            Distance(Joint(after, chain[i]) + 12, Joint(after, chain[i + 1]) + 12) -
            Distance(Joint(before, chain[i]) + 12, Joint(before, chain[i + 1]) + 12);
        Check("spine bone lengths kept", std::fabs(change) < 0.02f, change);
    }
}

}  // namespace

int main() {
    const std::vector<float> rest = MakeSkeleton();
    const float up[3] = {0.0f, 0.0f, 1.0f};
    const float none[3] = {0.0f, 0.0f, 0.0f};

    // No input, or only a height change, changes nothing.
    for (const float height : {0.0f, -40.0f, 25.0f}) {
        std::vector<float> posed = rest;
        const float lean[3] = {0.0f, 0.0f, height};
        Check("still pose accepted", PoseSpine(posed.data(), kCount, lean, 0.0f, up));
        Check("still pose unchanged", posed == rest);
    }

    // Leans in every direction, with and without a twist.
    for (int direction = 0; direction < 12; ++direction) {
        const float a = static_cast<float>(direction) * kPi / 6.0f;
        for (const float size : {5.0f, 15.0f, 25.0f, 60.0f, 150.0f}) {
            for (const float twist : {0.0f, 0.6f, -1.0f}) {
                std::vector<float> posed = rest;
                const float lean[3] = {std::cos(a) * size, std::sin(a) * size, -10.0f};
                Check("lean accepted", PoseSpine(posed.data(), kCount, lean, twist, up));
                CheckStructure(rest, posed);
                const float* before = Joint(rest, kNeckBase) + 12;
                const float* after = Joint(posed, kNeckBase) + 12;
                const float error = std::hypot(after[0] - before[0] - lean[0],
                                               after[1] - before[1] - lean[1]);
                if (size <= 25.0f) {
                    Check("neck follows the head", error < 1.0f, error);
                }
                const float tilt = std::acos(std::fmin(1.0f, Joint(posed, 10)[10]));
                Check("bend is limited", tilt <= kMaxLean + 0.02f, tilt * kDegrees);
            }
        }
    }

    // A pure twist turns the chest by that angle, left positive, and keeps it level.
    for (const float twist : {0.3f, -0.3f, 1.0f, -1.0f, 2.5f, -2.5f}) {
        std::vector<float> posed = rest;
        Check("twist accepted", PoseSpine(posed.data(), kCount, none, twist, up));
        CheckStructure(rest, posed);
        const float* chest = Joint(posed, 10);
        const float expected = std::fmax(-kMaxTwist, std::fmin(kMaxTwist, twist));
        Check("chest turns by the twist",
              std::fabs(std::atan2(chest[1], chest[0]) - expected) < 1.0e-3f,
              std::atan2(chest[1], chest[0]) - expected);
        Check("chest stays level", std::fabs(chest[2]) < 1.0e-3f);
        const float moved = Distance(Joint(posed, kNeckBase) + 12, Joint(rest, kNeckBase) + 12);
        Check("twist barely moves the neck", moved < 4.0f, moved);
    }

    // A small change in lean gives a small change in pose.
    {
        std::vector<float> previous;
        float largest = 0.0f;
        for (int step = -800; step <= 800; ++step) {
            std::vector<float> posed = rest;
            const float lean[3] = {static_cast<float>(step) * 0.1f, 6.0f, 0.0f};
            PoseSpine(posed.data(), kCount, lean, 0.4f, up);
            if (!previous.empty()) {
                largest = std::fmax(largest, Distance(Joint(posed, kNeckBase) + 12,
                                                      Joint(previous, kNeckBase) + 12));
            }
            previous = posed;
        }
        Check("no jump while leaning (cm per mm)", largest < 0.6f, largest);
    }

    // Twist goal: free glances, then following, limited, and no flip behind Jin.
    {
        float largest = 0.0f;
        float highest = 0.0f;
        float previous = TwistGoal(-2.0f * kPi);
        for (int step = -7200; step <= 7200; ++step) {
            const float gaze = static_cast<float>(step) * 0.05f / kDegrees;
            const float goal = TwistGoal(gaze);
            if (step > -7200) {
                largest = std::fmax(largest, std::fabs(goal - previous));
            }
            highest = std::fmax(highest, std::fabs(goal));
            Check("left and right match", std::fabs(goal + TwistGoal(-gaze)) < 1.0e-3f,
                  goal + TwistGoal(-gaze));
            previous = goal;
        }
        Check("goal has no jump", largest * kDegrees < 0.2f, largest * kDegrees);
        Check("goal limit", highest <= kMaxTwist + 1.0e-4f, highest * kDegrees);
        Check("glance is free", TwistGoal(34.0f / kDegrees) == 0.0f);
        Check("follows past 35 degrees",
              std::fabs(TwistGoal(65.0f / kDegrees) * kDegrees - 30.0f) < 0.01f,
              TwistGoal(65.0f / kDegrees) * kDegrees);
        Check("full at 95 degrees",
              std::fabs(TwistGoal(96.0f / kDegrees) - kMaxTwist) < 1.0e-4f);
        Check("zero straight behind", std::fabs(TwistGoal(kPi)) < 1.0e-4f &&
                                          std::fabs(TwistGoal(-kPi)) < 1.0e-4f);
        Check("bad gaze is ignored", TwistGoal(NAN) == 0.0f && TwistGoal(INFINITY) == 0.0f);
    }

    // Turning or nodding the head about the neck is not a lean; moving it is. The
    // head may be turned or tilted while recentering.
    {
        const float neck[3] = {1000.0f, -2000.0f, 300.0f};
        const auto makeView = [&neck](float yaw, float pitch, float move, float view[16]) {
            const float cy = std::cos(yaw), sy = std::sin(yaw);
            const float cp = std::cos(pitch), sp = std::sin(pitch);
            const float rows[16] = {cy * cp, sy * cp, sp, 0, -sy, cy, 0, 0,
                                    -cy * sp, -sy * sp, cp, 0, 0, 0, 0, 1};
            std::memcpy(view, rows, sizeof(rows));
            for (int i = 0; i < 3; ++i) {
                view[12 + i] = neck[i] + view[i] * kNeckBack + view[8 + i] * kNeckDown;
            }
            view[12] += move;
        };
        for (int restYaw = -2; restYaw <= 2; ++restYaw) {
            for (int restPitch = -2; restPitch <= 2; ++restPitch) {
                float still[16];
                makeView(restYaw * 1.2f, restPitch * 0.4f, 0.0f, still);
                for (int yawStep = -3; yawStep <= 3; ++yawStep) {
                    for (int pitchStep = -3; pitchStep <= 3; ++pitchStep) {
                        const float yaw = restYaw * 1.2f + yawStep * 0.5f;
                        for (const float move : {0.0f, 20.0f, 400.0f}) {
                            float view[16], lean[3];
                            makeView(yaw, pitchStep * 0.5f, move, view);
                            NeckLean(view, still, lean);
                            const float expected = std::fmin(move, kMaxReach);
                            const float error =
                                std::hypot(lean[0] - expected, lean[1]) + std::fabs(lean[2]);
                            Check("only neck movement is a lean", error < 0.01f, error);
                            const float turn =
                                std::remainder(GazeHeading(view) - yaw, 2.0f * kPi);
                            Check("gaze heading ignores pitch", std::fabs(turn) < 1.0e-4f,
                                  turn);
                        }
                    }
                }
            }
        }
    }

    // Elbow directions come from the drawn chest and move with it.
    {
        std::vector<float> start = rest;
        const float live[3][3] = {{-0.0200f, 0.0500f, 0.9986f},
                                  {-0.5300f, -0.8473f, 0.0318f},
                                  {0.8477f, -0.5286f, 0.0435f}};
        for (int row = 0; row < 3; ++row) {
            std::memcpy(start.data() + kChest * 16 + row * 4, live[row], sizeof(live[row]));
        }
        Torso before;
        Check("torso found", ReadTorso(start.data(), kCount, &before));
        float shoulders[3];
        for (int i = 0; i < 3; ++i) {
            shoulders[i] = Joint(start, 498)[12 + i] - Joint(start, 545)[12 + i];
        }
        const float match = Dot(shoulders, before.left) / std::sqrt(Dot(shoulders, shoulders));
        Check("left runs along the shoulders", match > 0.99f, match);
        Check("up runs up the spine", before.up[2] > 0.99f, before.up[2]);

        for (int a = 0; a < 8; ++a) {
            for (const float twist : {-1.0f, 0.0f, 0.7f}) {
                std::vector<float> posed = start;
                const float lean[3] = {std::cos(a * 0.785f) * 20.0f,
                                       std::sin(a * 0.785f) * 20.0f, 0.0f};
                PoseSpine(posed.data(), kCount, lean, twist, up);
                Torso after;
                Check("torso found after a bend", ReadTorso(posed.data(), kCount, &after));
                for (int side = 0; side < 2; ++side) {
                    tsv::nativearms::ElbowGuide was, now;
                    TorsoElbows(before, side, &was);
                    TorsoElbows(after, side, &now);
                    const float* pairs[3][2] = {{was.natural, now.natural},
                                                {was.raised, now.raised},
                                                {was.up, now.up}};
                    for (const auto& pair : pairs) {
                        // Same direction relative to the chest before and after.
                        const float d =
                            std::fabs(Dot(pair[0], before.forward) - Dot(pair[1], after.forward)) +
                            std::fabs(Dot(pair[0], before.left) - Dot(pair[1], after.left)) +
                            std::fabs(Dot(pair[0], before.up) - Dot(pair[1], after.up));
                        Check("elbow guide turns with the chest", d < 2.0e-2f, d);
                    }
                    const float out = side == 0 ? 1.0f : -1.0f;
                    Check("relaxed elbow: outward and down",
                          out * Dot(now.natural, after.left) > 0.6f &&
                              Dot(now.natural, after.up) < -0.6f);
                    Check("raised elbow: outward and up",
                          out * Dot(now.raised, after.left) > 0.9f &&
                              Dot(now.raised, after.up) > 0.9f);
                }
            }
        }
        std::vector<float> broken = start;
        broken[kChest * 16] = 3.0f;
        Check("bad chest refused", !ReadTorso(broken.data(), kCount, &before));
    }

    // Bad input changes nothing.
    {
        std::vector<float> posed = rest;
        const float bad[3] = {NAN, 0.0f, 0.0f};
        const float far[3] = {500.0f, 0.0f, 0.0f};
        const float notUnit[3] = {0.0f, 0.0f, 3.0f};
        Check("NaN lean refused", !PoseSpine(posed.data(), kCount, bad, 0.0f, up));
        Check("huge lean refused", !PoseSpine(posed.data(), kCount, far, 0.0f, up));
        Check("NaN twist refused", !PoseSpine(posed.data(), kCount, none, NAN, up));
        Check("bad up refused", !PoseSpine(posed.data(), kCount, none, 0.2f, notUnit));
        Check("short skeleton refused", !PoseSpine(posed.data(), 500, none, 0.2f, up));
        Check("refusals change nothing", posed == rest);
    }

    std::printf("nativespine: self-test %s checks=%d failures=%d\n",
                g_failures ? "FAILED" : "PASSED", g_checks, g_failures);
    return g_failures ? 1 : 0;
}
