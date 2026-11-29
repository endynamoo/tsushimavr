// Offline checks for crouching (src/game/NativeLegs.h).
//
//   build\bin\native_legs_selftest.exe

#include <cmath>
#include <cstdio>
#include <cstring>
#include <initializer_list>
#include <vector>

#include "game/NativeLegs.h"

using namespace tsv::nativelegs;
using tsv::nativearms::Cross;
using tsv::nativearms::Dot;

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

const float* At(const std::vector<float>& joints, uint32_t joint) {
    return joints.data() + joint * 16 + 12;
}

float Distance(const float* a, const float* b) {
    const float d[3] = {a[0] - b[0], a[1] - b[1], a[2] - b[2]};
    return std::sqrt(Dot(d, d));
}

// Live positions (2026-11-29) in Jin's root frame; every other joint is filler.
std::vector<float> MakeSkeleton(bool straight) {
    std::vector<float> joints(kCount * 16, 0.0f);
    for (uint32_t j = 0; j < kCount; ++j) {
        float* m = joints.data() + j * 16;
        m[0] = m[5] = m[10] = m[15] = 1.0f;
        m[12] = static_cast<float>(j % 13) - 6.0f;
        m[13] = static_cast<float>(j % 17) - 8.0f;
        m[14] = 60.0f + static_cast<float>(j % 23);
    }
    const struct {
        uint32_t joint;
        float p[3];
    } live[] = {{3, {6.52f, -4.79f, 98.06f}},    {595, {9.99f, 4.57f, 86.92f}},
                {596, {18.03f, 6.93f, 47.69f}},  {597, {7.48f, 16.78f, 9.28f}},
                {598, {22.06f, 15.60f, 3.11f}},  {616, {-0.92f, -12.03f, 87.27f}},
                {617, {-4.58f, -18.29f, 47.82f}}, {618, {-15.82f, -14.03f, 8.60f}},
                {619, {-8.80f, -26.64f, 1.98f}}};
    for (const auto& item : live) {
        std::memcpy(joints.data() + item.joint * 16 + 12, item.p, sizeof(item.p));
    }
    if (straight) {
        for (const LegJoints& leg : kLegs) {
            const float x = At(joints, leg.hip)[0], y = At(joints, leg.hip)[1];
            const float z[4] = {90.1f, 50.0f, 9.0f, 3.0f};
            const uint32_t chain[4] = {leg.hip, leg.knee, leg.ankle, leg.toe};
            for (int i = 0; i < 4; ++i) {
                float* p = joints.data() + chain[i] * 16 + 12;
                p[0] = x + (i == 3 ? 14.6f : 0.0f);
                p[1] = y;
                p[2] = z[i];
            }
        }
    }
    return joints;
}

void CheckPose(const std::vector<float>& before, const std::vector<float>& after, float used) {
    for (uint32_t j = 0; j < kCount; ++j) {
        const float* a = before.data() + j * 16;
        const float* b = after.data() + j * 16;
        const bool foot = IsFoot(kLegs[0], j) || IsFoot(kLegs[1], j);
        if (j < kHips || j > kBodyLast || foot) {
            Check("root, feet and other joints untouched", std::memcmp(a, b, 64) == 0);
        } else if (j < kLegs[0].hip) {
            Check("upper body keeps its rotation", std::memcmp(a, b, 48) == 0);
            const float error = std::fabs(a[12] - b[12]) + std::fabs(a[13] - b[13]) +
                                std::fabs(a[14] - used - b[14]);
            Check("upper body goes straight down", error < 1.0e-3f, error);
        } else {
            float cross[3];
            Cross(b, b + 4, cross);
            Check("still a rotation", std::fabs(Dot(cross, b + 8) - 1.0f) < 1.0e-3f);
        }
    }
    for (const LegJoints& leg : kLegs) {
        const float thigh = Distance(At(after, leg.hip), At(after, leg.knee)) -
                            Distance(At(before, leg.hip), At(before, leg.knee));
        const float shin = Distance(At(after, leg.knee), At(after, leg.ankle)) -
                           Distance(At(before, leg.knee), At(before, leg.ankle));
        Check("thigh length kept", std::fabs(thigh) < 0.02f, thigh);
        Check("shin length kept", std::fabs(shin) < 0.02f, shin);
        Check("hip goes down with the body",
              std::fabs(At(before, leg.hip)[2] - At(after, leg.hip)[2] - used) < 1.0e-3f);
        // Joints on each bone stay rigid with it, including the twist joints.
        for (uint32_t j = leg.hip; j <= leg.last; ++j) {
            if (IsFoot(leg, j)) {
                continue;
            }
            const bool shinJoint = j >= leg.knee && j <= leg.kneeLast;
            const uint32_t anchor = shinJoint ? leg.knee : leg.hip;
            const uint32_t end = shinJoint ? leg.ankle : leg.knee;
            const float a = Distance(At(after, j), At(after, anchor)) -
                            Distance(At(before, j), At(before, anchor));
            const float b = Distance(At(after, j), At(after, end)) -
                            Distance(At(before, j), At(before, end));
            Check("leg joints stay on their bone", std::fabs(a) + std::fabs(b) < 0.05f,
                  std::fabs(a) + std::fabs(b));
        }
    }
}

}  // namespace

int main() {
    const float up[3] = {0.0f, 0.0f, 1.0f};

    for (const bool straight : {false, true}) {
        const std::vector<float> rest = MakeSkeleton(straight);
        for (const float drop : {0.0f, -10.0f}) {
            std::vector<float> posed = rest;
            Check("no crouch accepted", PoseLegs(posed.data(), kCount, drop, up));
            Check("no crouch changes nothing", posed == rest);
        }

        std::vector<float> previous = rest;
        float largest = 0.0f;
        float lastUsed = 0.0f;
        for (int mm = 1; mm <= 800; ++mm) {
            std::vector<float> posed = rest;
            float used = 0.0f;
            const float drop = static_cast<float>(mm) * 0.1f;
            Check("crouch accepted", PoseLegs(posed.data(), kCount, drop, up, &used));
            Check("never more than asked", used <= drop + 1.0e-4f, used);
            Check("crouch never reverses", used >= lastUsed - 1.0e-4f, used);
            if (drop < 45.0f) {
                Check("small crouches are exact", std::fabs(used - drop) < 1.0e-3f, used);
            }
            Check("crouch is limited", used <= kMaxDrop + 1.0e-4f, used);
            if (mm % 20 == 0) {
                CheckPose(rest, posed, used);
            }
            for (const LegJoints& leg : kLegs) {
                // A straight knee moves fast at first (a square root), so skip 2 cm.
                if (mm > 20) {
                    largest = std::fmax(largest,
                                        Distance(At(posed, leg.knee), At(previous, leg.knee)));
                }
                if (mm > 50) {
                    const float* ankle = At(posed, leg.ankle);
                    const float* knee = At(posed, leg.knee);
                    const float* toe = At(posed, leg.toe);
                    const float ahead = (knee[0] - ankle[0]) * (toe[0] - ankle[0]) +
                                        (knee[1] - ankle[1]) * (toe[1] - ankle[1]);
                    Check("knee bends toward the toes", ahead > 0.0f, ahead);
                    Check("knee stays above the ankle", knee[2] > ankle[2] + 5.0f, knee[2]);
                }
            }
            lastUsed = used;
            previous = posed;
        }
        Check("no knee jump (cm per mm)", largest < 0.6f, largest);
    }

    // A tiny crouch barely changes a bent leg: no pop when crouching starts.
    {
        const std::vector<float> rest = MakeSkeleton(false);
        std::vector<float> posed = rest;
        PoseLegs(posed.data(), kCount, 0.01f, up);
        for (const LegJoints& leg : kLegs) {
            const float moved = Distance(At(posed, leg.knee), At(rest, leg.knee));
            Check("no pop at the start", moved < 0.1f, moved);
        }
    }

    // Goal: only height the spine did not use, past a small dead zone.
    Check("standing needs nothing", DropGoal(0.0f, 0.0f) == 0.0f);
    Check("tiptoe needs nothing", DropGoal(-10.0f, 0.0f) == 0.0f);
    Check("small changes ignored", DropGoal(2.9f, 0.0f) == 0.0f);
    Check("crouch counts", std::fabs(DropGoal(33.0f, 0.0f) - 30.0f) < 1.0e-4f);
    Check("a lean is not a crouch", DropGoal(12.0f, 11.0f) == 0.0f);
    Check("goal limit", DropGoal(200.0f, 0.0f) == kMaxDrop);
    Check("bad height ignored", DropGoal(NAN, 0.0f) == 0.0f && DropGoal(5.0f, NAN) == 0.0f);

    // Pose gate.
    {
        const std::vector<float> rest = MakeSkeleton(false);
        Check("standing pose accepted", FeetUnderBody(rest.data(), kCount, up));
        Check("straight pose accepted", FeetUnderBody(MakeSkeleton(true).data(), kCount, up));
        const float tilted[3] = {0.6f, 0.0f, 0.8f};
        Check("tilted body refused", !FeetUnderBody(rest.data(), kCount, tilted));
        Check("short skeleton refused", !FeetUnderBody(rest.data(), 600, up));
        std::vector<float> raised = rest;
        raised[kLegs[0].ankle * 16 + 14] = 40.0f;
        Check("raised foot refused", !FeetUnderBody(raised.data(), kCount, up));
        std::vector<float> wide = rest;
        wide[kLegs[1].ankle * 16 + 13] = -70.0f;
        Check("wide leg refused", !FeetUnderBody(wide.data(), kCount, up));
        std::vector<float> hanging = rest;
        hanging[kLegs[1].ankle * 16 + 14] = -20.0f;
        Check("hanging foot refused", !FeetUnderBody(hanging.data(), kCount, up));
    }

    // Standing-still weight at several frame rates.
    for (const float fps : {60.0f, 72.0f, 144.0f}) {
        const float dt = 1.0f / fps;
        StillWeight still;
        float root[3] = {1000.0f, 2000.0f, 300.0f};
        float weight = still.Update(root, true, dt);
        Check("weight starts at 0", weight == 0.0f);
        float largest = 0.0f;
        const auto run = [&](float seconds, float speed, bool feet) {
            for (int i = 0; i < static_cast<int>(seconds * fps); ++i) {
                root[0] += speed * dt;
                const float next = still.Update(root, feet, dt);
                largest = std::fmax(largest, std::fabs(next - weight));
                weight = next;
            }
        };
        run(2.0f, 0.0f, true);
        Check("full when still", weight > 0.98f, weight);
        run(0.4f, 300.0f, true);
        Check("lets go when moving", weight < 0.02f, weight);
        run(2.0f, 0.0f, true);
        Check("comes back", weight > 0.98f, weight);
        run(0.4f, 0.0f, false);
        Check("lets go when the pose is not standing", weight < 0.02f, weight);
        Check("weight never jumps", largest < 0.25f, largest);
        run(2.0f, 0.0f, true);
        Check("a long gap starts again", still.Update(root, true, 1.0f) == 0.0f);
        still.Reset();
        Check("reset", still.Update(root, true, dt) == 0.0f);
    }

    // The refused pose logged at 16:25:23 on 2026-11-29: a straight left leg that the
    // game had stretched by 5%. It must be accepted, with its lengths and feet kept.
    Check("stretched leg accepted", LegLengthsOk(42.13f, 43.07f));
    Check("normal leg accepted", LegLengthsOk(40.12f, 41.02f));
    Check("uneven stretch refused", !LegLengthsOk(42.13f, 41.0f));
    Check("too long refused", !LegLengthsOk(45.0f, 46.0f));
    Check("too short refused", !LegLengthsOk(37.0f, 38.0f));
    Check("NaN length refused", !LegLengthsOk(NAN, 41.0f) && !LegLengthsOk(40.0f, NAN));
    for (const float drop : {0.01f, 1.0f, 10.0f, 30.0f}) {
        std::vector<float> rest = MakeSkeleton(false);
        const LegJoints& leg = kLegs[0];
        const float* hip = At(rest, leg.hip);
        for (int i = 0; i < 3; ++i) {
            rest[leg.knee * 16 + 12 + i] = hip[i] - (i == 2 ? 42.13f : 0.0f);
            rest[leg.ankle * 16 + 12 + i] = hip[i] - (i == 2 ? 85.20f : 0.0f);
            rest[leg.toe * 16 + 12 + i] =
                hip[i] - (i == 2 ? 91.0f : 0.0f) + (i == 0 ? 14.0f : 0.0f);
        }
        std::vector<float> posed = rest;
        float used = 0.0f;
        Check("stretched straight leg crouches", PoseLegs(posed.data(), kCount, drop, up, &used));
        Check("by what was asked", std::fabs(used - drop) < 1.0e-3f, used);
        CheckPose(rest, posed, used);
    }

    // Bad input changes nothing.
    {
        const std::vector<float> rest = MakeSkeleton(false);
        std::vector<float> posed = rest;
        const float notUnit[3] = {0.0f, 0.0f, 2.0f};
        Check("NaN drop refused", !PoseLegs(posed.data(), kCount, NAN, up));
        Check("bad up refused", !PoseLegs(posed.data(), kCount, 20.0f, notUnit));
        Check("short skeleton refused", !PoseLegs(posed.data(), 636, 20.0f, up));
        Check("refusals change nothing", posed == rest);
        std::vector<float> odd = rest;
        odd[kLegs[1].knee * 16 + 12] += 30.0f;
        const std::vector<float> copy = odd;
        Check("odd leg refused", !PoseLegs(odd.data(), kCount, 20.0f, up));
        Check("one odd leg moves neither", odd == copy);
    }

    std::printf("nativelegs: self-test %s checks=%d failures=%d\n",
                g_failures ? "FAILED" : "PASSED", g_checks, g_failures);
    return g_failures ? 1 : 0;
}
