// Offline checks for the forearm twist (src/game/ForearmTwist.h, forearm-twist).
//
//   build\bin\forearm_twist_selftest.exe

#include <cmath>
#include <cstdio>
#include <cstring>
#include <vector>

#include "game/ForearmTwist.h"

using namespace tsv;
using namespace tsv::forearmtwist;

namespace {

constexpr uint32_t kCount = 655;
int g_checks = 0;
int g_failures = 0;

void Check(const char* name, bool ok, float value = 0.0f) {
    ++g_checks;
    if (!ok) {
        ++g_failures;
        if (g_failures <= 30) {
            std::printf("FAIL %s value=%.5f\n", name, value);
        }
    }
}

float* At(std::vector<float>& joints, uint32_t joint) {
    return joints.data() + joint * 16;
}

// An arm in Jin's root frame, as the live skeleton gave it (native_arms_selftest kSamples), with
// every helper copying the orientation of its bone (the bind pose's identity local rotations).
std::vector<float> MakeSkeleton() {
    struct Sample {
        uint32_t joint;
        float v[12];
    };
    const Sample samples[] = {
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
    std::vector<float> joints(kCount * 16, 0.0f);
    for (uint32_t j = 0; j < kCount; ++j) {
        float* m = At(joints, j);
        m[0] = m[5] = m[10] = m[15] = 1.0f;
    }
    for (const Sample& s : samples) {
        float* m = At(joints, s.joint);
        for (int i = 0; i < 3; ++i) {
            m[12 + i] = s.v[i];
            m[i] = s.v[3 + i];
            m[4 + i] = s.v[6 + i];
            m[8 + i] = s.v[9 + i];
        }
    }
    for (const nativearms::ArmJoints& arm : nativearms::kArms) {
        for (uint32_t j = arm.upper + 1; j <= arm.last; ++j) {
            const uint32_t owner =
                j >= arm.hand ? arm.hand : (j >= arm.forearm ? arm.forearm : arm.upper);
            if (j == owner) {
                continue;
            }
            const uint32_t next =
                owner == arm.upper ? arm.forearm : (owner == arm.forearm ? arm.hand : 0);
            std::memcpy(At(joints, j), At(joints, owner), 16 * sizeof(float));
            float* m = At(joints, j);
            // Chain joints along the bone; fingers a little out.
            const float t = 0.1f * static_cast<float>((j - owner) % 8);
            for (int i = 0; i < 3; ++i) {
                m[12 + i] = next ? joints[owner * 16 + 12 + i] +
                                       (joints[next * 16 + 12 + i] - joints[owner * 16 + 12 + i]) * t
                                 : m[12 + i] + m[i] * t * 10.0f;
            }
        }
    }
    return joints;
}

void Rotate(float rows[3][3], const float axis[3], float angle) {
    for (int r = 0; r < 3; ++r) {
        RollVector(rows[r], axis, std::cos(angle), std::sin(angle), rows[r]);
    }
}

float Wrap(float a) {
    return std::remainder(a, 2.0f * kPi);
}

}  // namespace

int main() {
    // 1. Swing-twist decomposition: a twist after any swing is recovered exactly.
    {
        float from[3][3] = {{0.6f, 0.0f, 0.8f}, {0.0f, 1.0f, 0.0f}, {-0.8f, 0.0f, 0.6f}};
        const float axis[3] = {0.6f, 0.0f, 0.8f};
        float worst = 0.0f;
        for (int deg = -179; deg <= 179; deg += 7) {
            for (int swing = 0; swing <= 80; swing += 20) {
                float to[3][3];
                std::memcpy(to, from, sizeof(to));
                Rotate(to, axis, static_cast<float>(deg) * kDeg);
                const float side[3] = {0.0f, 1.0f, 0.0f};  // perpendicular to the axis
                Rotate(to, side, static_cast<float>(swing) * kDeg);
                const float got = TwistAbout(from, to, axis);
                worst = std::fmax(worst, std::fabs(Wrap(got - static_cast<float>(deg) * kDeg)));
            }
        }
        Check("twist recovered under swing", worst < 0.2f * kDeg, worst / kDeg);
        float none[3][3];
        std::memcpy(none, from, sizeof(none));
        const float side[3] = {0.0f, 1.0f, 0.0f};
        Rotate(none, side, 60.0f * kDeg);
        Check("pure swing has no twist", std::fabs(TwistAbout(from, none, axis)) < 1.0e-4f,
              TwistAbout(from, none, axis));
        Check("identity has no twist", std::fabs(TwistAbout(from, from, axis)) < 1.0e-5f);
        float half[3][3];
        std::memcpy(half, from, sizeof(half));
        Rotate(half, axis, kPi);
        Check("180 degrees reads as 180", std::fabs(std::fabs(TwistAbout(from, half, axis)) - kPi) < 1.0e-3f,
              TwistAbout(from, half, axis) / kDeg);
    }

    // 2. Unwrapping: continuous through +-180, limited, fresh when stale.
    {
        Memory memory;
        const float limit = 200.0f * kDeg;
        float worstStep = 0.0f, previous = 0.0f;
        bool followed = true;
        uint64_t tick = 1000;
        for (int deg = 0; deg <= 199; ++deg) {
            const float raw = Wrap(static_cast<float>(deg) * kDeg);
            const float got = Unwrap(raw, tick, &memory, limit);
            tick += 11;
            if (deg > 0) {
                worstStep = std::fmax(worstStep, std::fabs(got - previous));
            }
            followed = followed && std::fabs(got - static_cast<float>(deg) * kDeg) < 1.0e-3f;
            previous = got;
        }
        Check("unwrap follows past 180", followed);
        Check("unwrap has no flip", worstStep < 1.1f * kDeg, worstStep / kDeg);
        // Past the limit it takes the other way round.
        const float past = Unwrap(Wrap(205.0f * kDeg), tick, &memory, limit);
        Check("past the limit wraps", std::fabs(past - (-155.0f * kDeg)) < 1.0e-3f, past / kDeg);
        // Back down the negative side through -180 too.
        float low = past;
        for (int deg = -156; deg >= -199; --deg) {
            tick += 11;
            low = Unwrap(Wrap(static_cast<float>(deg) * kDeg), tick, &memory, limit);
        }
        Check("unwrap follows past -180", std::fabs(low - (-199.0f * kDeg)) < 1.0e-3f, low / kDeg);
        // Stale memory: the hand starts afresh.
        const float fresh = Unwrap(Wrap(170.0f * kDeg), tick + kStaleMs + 1, &memory, limit);
        Check("stale memory starts afresh", std::fabs(fresh - 170.0f * kDeg) < 1.0e-3f, fresh / kDeg);
        Check("NaN keeps the last", Unwrap(NAN, tick + kStaleMs + 2, &memory, limit) == fresh);
        Check("no memory is the raw twist", Unwrap(0.5f, 0, nullptr, limit) == 0.5f);
    }

    // 3. The split: sums to the total, a smooth profile, the wrist within its range.
    {
        const Settings s;
        bool sums = true, profile = true, wristOk = true, forearmOk = true;
        for (int deg = -200; deg <= 200; deg += 5) {
            const float total = static_cast<float>(deg) * kDeg;
            const Split split = Distribute(total, s);
            sums = sums && std::fabs(split.upper + split.forearm + split.wrist - total) < 1.0e-4f;
            const float sign = total >= 0.0f ? 1.0f : -1.0f;
            const float steps[5] = {split.upper * sign, split.chain[0] * sign,
                                    split.chain[1] * sign, split.chain[2] * sign, total * sign};
            for (int k = 1; k < 5; ++k) {
                profile = profile && steps[k] + 1.0e-5f >= steps[k - 1];
            }
            wristOk = wristOk && std::fabs(split.wrist) <= s.wristMax + 1.0e-4f;
            forearmOk = forearmOk && std::fabs(split.forearm) <= s.forearmMax + 1.0e-4f;
        }
        Check("split sums to the total", sums);
        Check("twist grows along the arm", profile);
        Check("wrist within its range", wristOk);
        Check("forearm within its range", forearmOk);
        const Split mid = Distribute(150.0f * kDeg, s);
        Check("150: upper arm 10%", std::fabs(mid.upper - 15.0f * kDeg) < 1.0e-4f, mid.upper / kDeg);
        Check("150: wrist a quarter of the rest", std::fabs(mid.wrist - 33.75f * kDeg) < 1.0e-4f,
              mid.wrist / kDeg);
        // 180: the forearm is at its 160 and the upper arm takes the rest.
        const Split half = Distribute(kPi, s);
        Check("180: forearm at its limit", std::fabs(half.upper + half.forearm + half.wrist - kPi) < 1.0e-4f &&
              std::fabs(half.upper - 20.0f * kDeg) < 1.0e-4f, half.upper / kDeg);
        Settings tight;
        tight.wristMax = 10.0f * kDeg;
        const Split clamped = Distribute(kPi, tight);
        Check("wrist clamp holds", std::fabs(clamped.wrist - 10.0f * kDeg) < 1.0e-4f, clamped.wrist / kDeg);
        Check("clamped still sums",
              std::fabs(clamped.upper + clamped.forearm + clamped.wrist - kPi) < 1.0e-4f);
        Check("zero splits to zero", Distribute(0.0f, s).chain[2] == 0.0f);
        Check("NaN splits to zero", Distribute(NAN, s).total == 0.0f);
    }

    // 4. On the arm, after PoseArm: the hand rolled about the forearm by 0..199 degrees and back.
    const std::vector<float> rest = MakeSkeleton();
    for (int side = 0; side < 2; ++side) {
        const nativearms::ArmJoints& arm = nativearms::kArms[side];
        const TwistJoints& tj = kTwist[side];
        const float sign = side == 0 ? 1.0f : -1.0f;
        const float out = side == 0 ? 1.0f : -1.0f;
        const nativearms::ElbowGuide guide = {{-0.30f, 0.70f * out, -0.65f},
                                              {0.0f, out, 1.0f},
                                              {0.0f, 0.0f, 1.0f}};
        // A first solve to find the forearm for this wrist.
        nativearms::HandTarget target{};
        const float* shoulder = rest.data() + arm.upper * 16 + 12;
        for (int i = 0; i < 3; ++i) {
            target.wrist[i] = shoulder[i];
        }
        target.wrist[0] += 25.0f;
        target.wrist[2] -= 25.0f;
        std::vector<float> first = rest;
        target.fingers[0] = 1.0f;
        target.thumb[1] = 1.0f;
        Check("first solve", nativearms::PoseArm(first.data(), kCount, side, target, guide));
        const float* f0 = At(first, arm.forearm);
        float axis[3];
        for (int i = 0; i < 3; ++i) {
            axis[i] = first[arm.hand * 16 + 12 + i] - f0[12 + i];
        }
        nativearms::Normalize(axis);
        float neutralFingers[3], neutralThumb[3];
        for (int i = 0; i < 3; ++i) {
            neutralFingers[i] = sign * f0[i];
            neutralThumb[i] = -sign * f0[8 + i];
        }
        Memory memory;
        uint64_t tick = 5000;
        float worstTotal = 0.0f, worstChain = 0.0f, worstUpper = 0.0f, worstStep = 0.0f;
        float previousChain = 0.0f;
        bool handKept = true, idempotent = true, finite = true;
        float worstWrist = 0.0f;
        for (int step = 0; step <= 398; ++step) {
            const int deg = step <= 199 ? step : 398 - step;  // up to 199 and back
            const float angle = static_cast<float>(deg) * kDeg;
            RollVector(neutralFingers, axis, std::cos(angle), std::sin(angle), target.fingers);
            RollVector(neutralThumb, axis, std::cos(angle), std::sin(angle), target.thumb);
            std::vector<float> posed = rest;
            if (!nativearms::PoseArm(posed.data(), kCount, side, target, guide)) {
                Check("rolled solve", false, static_cast<float>(deg));
                continue;
            }
            const std::vector<float> solved = posed;
            Split split;
            tick += 11;
            Check("apply", Apply(posed.data(), kCount, side, Settings{}, &memory, tick, &split));
            worstTotal = std::fmax(worstTotal, std::fabs(split.total - angle));
            // The hand block is untouched: the hand stays on the controller.
            handKept = handKept && std::memcmp(solved.data() + arm.hand * 16,
                                               posed.data() + arm.hand * 16,
                                               (arm.last + 1 - arm.hand) * 64) == 0;
            // Each chain joint carries its share relative to the solved forearm.
            float foreRows[3][3], rows[3][3];
            Rows(solved.data() + arm.forearm * 16, foreRows);
            for (int k = 0; k < 3; ++k) {
                Rows(posed.data() + tj.foreChain[k] * 16, rows);
                worstChain = std::fmax(worstChain,
                                       std::fabs(Wrap(TwistAbout(foreRows, rows, axis) - split.chain[k])));
            }
            Rows(posed.data() + arm.forearm * 16, rows);
            worstUpper = std::fmax(worstUpper, std::fabs(Wrap(TwistAbout(foreRows, rows, axis) - split.upper)));
            // Wrist: the twist left between the last chain joint and the hand.
            float last[3][3], handRows[3][3];
            Rows(posed.data() + tj.foreChain[2] * 16, last);
            Rows(posed.data() + arm.hand * 16, handRows);
            worstWrist = std::fmax(worstWrist, std::fabs(TwistAbout(last, handRows, axis)));
            if (step > 0) {
                worstStep = std::fmax(worstStep, std::fabs(split.chain[1] - previousChain));
            }
            previousChain = split.chain[1];
            // Posing and twisting the same skeleton again changes nothing (PoseArm can run
            // twice on one skeleton, as the late left arm does).
            std::vector<float> again = posed;
            Memory copy = memory;
            nativearms::PoseArm(again.data(), kCount, side, target, guide);
            Apply(again.data(), kCount, side, Settings{}, &copy, tick, nullptr);
            for (uint32_t j = arm.upper; j <= arm.last; ++j) {
                for (int i = 0; i < 16; ++i) {
                    idempotent = idempotent && std::fabs(again[j * 16 + i] - posed[j * 16 + i]) < 2.0e-3f;
                    finite = finite && std::isfinite(posed[j * 16 + i]);
                }
            }
        }
        Check("total follows the hand to 199 and back", worstTotal < 0.5f * kDeg, worstTotal / kDeg);
        Check("chain joints carry their share", worstChain < 0.5f * kDeg, worstChain / kDeg);
        Check("elbow bone rolls by the upper share", worstUpper < 0.5f * kDeg, worstUpper / kDeg);
        Check("wrist twist stays small", worstWrist < 55.0f * kDeg, worstWrist / kDeg);
        Check("no flip across 180", worstStep < 2.0f * kDeg, worstStep / kDeg);
        Check("hand untouched", handKept);
        Check("idempotent", idempotent);
        Check("finite", finite);
        Check("bad side refused", !Apply(first.data(), kCount, 2, Settings{}, nullptr, 0, nullptr));
        Check("short skeleton refused", !Apply(first.data(), arm.last, side, Settings{}, nullptr, 0, nullptr));
    }

    std::printf("forearm_twist_selftest: %d checks, %d failures\n", g_checks, g_failures);
    return g_failures == 0 ? 0 : 1;
}
