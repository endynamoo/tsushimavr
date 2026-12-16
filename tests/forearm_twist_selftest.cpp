// Offline checks for the forearm twist (src/game/ForearmTwist.h, forearm-twist).
//
//   build\bin\forearm_twist_selftest.exe

#include <cmath>
#include <cstdio>
#include <cstring>
#include <vector>

#include "game/ForearmTwist.h"
#include "game/TorsoGadgets.h"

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

    // 5. fix/forearm-kunai-twist: a thing worn on the forearm (the kunai, TorsoGadgets.h kPlaces)
    // rides the skin: with the hand rolled -90..+90 about the forearm, the kunai stays at one spot
    // round the forearm's skin at its place (the forearm joints' share there, interpolated from
    // the split), and turns the same way as the twist joints, by less than the hand. The old anchor
    // (the back of the hand) drifted by a third of the hand's roll.
    for (int side = 0; side < 2; ++side) {
        namespace tg = torsogadgets;
        const nativearms::ArmJoints& arm = nativearms::kArms[side];
        const float sign = side == 0 ? 1.0f : -1.0f;
        const float out = side == 0 ? 1.0f : -1.0f;
        const nativearms::ElbowGuide guide = {{-0.30f, 0.70f * out, -0.65f},
                                              {0.0f, out, 1.0f},
                                              {0.0f, 0.0f, 1.0f}};
        nativearms::HandTarget target{};
        const float* shoulder = rest.data() + arm.upper * 16 + 12;
        for (int i = 0; i < 3; ++i) {
            target.wrist[i] = shoulder[i];
        }
        target.wrist[0] += 25.0f;
        target.wrist[2] -= 25.0f;
        target.fingers[0] = 1.0f;
        target.thumb[1] = 1.0f;
        std::vector<float> first = rest;
        nativearms::PoseArm(first.data(), kCount, side, target, guide);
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
        const tg::Place& kunai = tg::kPlaces[static_cast<int>(tg::Item::Kunai)];
        float baseNew = NAN, baseOld = NAN, startNew = NAN;
        float driftNew = 0.0f, driftOld = 0.0f, worstTop = 0.0f;
        bool known = true, sameSign = true, lessThanHand = true, upIsTop = true;
        for (int n = -1; n <= 36; ++n) {
            const int deg = n < 0 ? 0 : -90 + 5 * n;  // the neutral hand first, then -90..+90
            const float angle = static_cast<float>(deg) * kDeg;
            RollVector(neutralFingers, axis, std::cos(angle), std::sin(angle), target.fingers);
            RollVector(neutralThumb, axis, std::cos(angle), std::sin(angle), target.thumb);
            std::vector<float> posed = rest;
            if (!nativearms::PoseArm(posed.data(), kCount, side, target, guide)) {
                known = false;
                continue;
            }
            const std::vector<float> solved = posed;
            Split split;
            if (!Apply(posed.data(), kCount, side, Settings{}, nullptr, 0, &split)) {
                known = false;
                continue;
            }
            const float* hand = At(posed, arm.hand);
            const float* fore = At(posed, arm.forearm);
            float line[3];
            for (int i = 0; i < 3; ++i) {
                line[i] = hand[12 + i] - fore[12 + i];
            }
            const float length = std::sqrt(nativearms::Dot(line, line));
            nativearms::Normalize(line);
            float top[3];
            known = known && WornBack(posed.data(), kCount, side, kWornFromWristCm, top);
            // The skin's roll at the kunai's place from the solved forearm bone: the split's
            // shares at the skinned joints (0 the elbow's, 25/50/75% the chain, 1 the hand),
            // interpolated to its place.
            const float a = 1.0f - kWornFromWristCm / length;
            const float at[5] = {0.0f, kAlong[0], kAlong[1], kAlong[2], 1.0f};
            const float share[5] = {split.upper, split.chain[0], split.chain[1], split.chain[2],
                                    split.total};
            int k = 0;
            while (k < 3 && a > at[k + 1]) ++k;
            const float t = (a - at[k]) / (at[k + 1] - at[k]);
            const float skin = share[k] + (share[k + 1] - share[k]) * t;
            float solvedBack[3];
            BackOf(solved.data() + arm.forearm * 16, side, solvedBack);
            // The skin's own top as WornBack read it: at its share.
            worstTop = std::fmax(worstTop,
                                 std::fabs(Wrap(RollBetween(solvedBack, top, line) - skin)));
            tg::Body body;
            body.wristKnown = body.elbowKnown = body.wristUpKnown = true;
            for (int i = 0; i < 3; ++i) {
                body.wrist[i] = hand[12 + i];
                body.elbow[i] = fore[12 + i];
                body.wristForward[i] = sign * hand[i];
            }
            BackOf(hand, side, body.wristUp);
            const auto roll = [&](const tg::Body& b) {
                float p[3], r[3];
                if (!tg::PlacePoint(b, kunai, p)) return NAN;
                for (int i = 0; i < 3; ++i) r[i] = p[i] - fore[12 + i];
                return RollBetween(solvedBack, r, line);
            };
            const float old = roll(body);  // the back of the hand
            body.forearmTopKnown = true;
            std::memcpy(body.forearmTop, top, sizeof(top));
            const float now = roll(body);  // the skin's top
            tg::Frame frame;
            upIsTop = upIsTop && tg::AnchorFrame(body, tg::Anchor::Wrist, &frame) &&
                      std::fabs(RollBetween(top, frame.up, line)) < 0.5f * kDeg;
            if (!std::isfinite(baseNew)) {
                baseNew = Wrap(now - skin);
                baseOld = Wrap(old - skin);
            }
            if (n < 0) startNew = now;
            driftNew = std::fmax(driftNew, std::fabs(Wrap(now - skin - baseNew)));
            driftOld = std::fmax(driftOld, std::fabs(Wrap(old - skin - baseOld)));
            if (deg != 0 && std::isfinite(startNew)) {
                const float moved = Wrap(now - startNew);
                sameSign = sameSign && (moved > 0.0f) == (split.chain[2] > 0.0f) &&
                           (moved > 0.0f) == (deg > 0);
                lessThanHand = lessThanHand && std::fabs(moved) < std::fabs(split.total);
            }
        }
        Check("worn: skin known", known);
        Check("worn: WornBack is the skin's share", worstTop < 1.0f * kDeg, worstTop / kDeg);
        Check("worn: the anchor's up is the skin's top", upIsTop);
        Check("worn: kunai keeps its spot on the skin, wrist +-90", driftNew < 1.0f * kDeg,
              driftNew / kDeg);
        Check("worn: the hand's back drifted (the old anchor)", driftOld > 20.0f * kDeg,
              driftOld / kDeg);
        Check("worn: kunai turns the twist joints' way", sameSign);
        Check("worn: kunai turns less than the hand", lessThanHand);
        // Off the skeleton: nothing.
        float none[3];
        Check("worn: short skeleton refused", !WornBack(rest.data(), arm.last, side, 9.0f, none));
        Check("worn: bad side refused", !WornBack(rest.data(), kCount, 2, 9.0f, none));
    }

    // 6. RollBetween: signed about the axis, right-handed.
    {
        const float x[3] = {1.0f, 0.0f, 0.0f}, y[3] = {0.0f, 1.0f, 0.0f}, z[3] = {0.0f, 0.0f, 1.0f};
        Check("roll x to y about z is +90", std::fabs(RollBetween(x, y, z) - 0.5f * kPi) < 1.0e-5f);
        Check("roll y to x about z is -90", std::fabs(RollBetween(y, x, z) + 0.5f * kPi) < 1.0e-5f);
        Check("roll along the axis is 0", RollBetween(z, x, z) == 0.0f);
    }

    // 7. FaceTheEye (bout 363, "always stays behind the forearm"): the kunai worn on the forearm
    // stays within 45 deg of the eye's side of it, round its line; within that it rides the skin.
    {
        namespace tg = torsogadgets;
        const tg::Place& kunai = tg::kPlaces[static_cast<int>(tg::Item::Kunai)];
        const float eye[3] = {-10.0f, -15.0f, 45.0f};  // above and toward his middle
        float worst = 0.0f, worstSquare = 0.0f, worstKept = 0.0f;
        bool slidSome = false, keptSome = false;
        for (int deg = -180; deg < 180; deg += 5) {
            tg::Body body;
            body.wristKnown = body.elbowKnown = body.forearmTopKnown = true;
            body.wrist[0] = 24.0f;  // the forearm along +X, elbow at the origin
            const float a = static_cast<float>(deg) * kDeg;
            body.forearmTop[1] = std::sin(a);
            body.forearmTop[2] = std::cos(a);
            float free[3], held[3];
            tg::PlacePoint(body, kunai, free);
            body.eyeKnown = true;
            std::memcpy(body.eye, eye, sizeof(eye));
            tg::PlacePoint(body, kunai, held);
            tg::Frame frame;
            tg::AnchorFrame(body, tg::Anchor::Wrist, &frame);
            // The kunai's way out from the line and the eye's, across it.
            const float line[3] = {1.0f, 0.0f, 0.0f};
            const float out[3] = {0.0f, held[1], held[2]};
            const float toEye[3] = {0.0f, eye[1], eye[2] - body.wrist[2]};
            const float apart = std::fabs(RollBetween(toEye, out, line));
            worst = std::fmax(worst, apart);
            worstSquare = std::fmax(worstSquare,
                                    std::fabs(nativearms::Dot(frame.up, frame.left)) +
                                        std::fabs(nativearms::Dot(frame.up, frame.forward)) +
                                        std::fabs(std::sqrt(nativearms::Dot(frame.up, frame.up)) - 1.0f));
            const float freeOut[3] = {0.0f, free[1], free[2]};
            const float freeApart = std::fabs(RollBetween(toEye, freeOut, line));
            const float moved = std::hypot(held[0] - free[0], held[1] - free[1], held[2] - free[2]);
            if (freeApart < 44.0f * kDeg) {
                keptSome = true;
                worstKept = std::fmax(worstKept, moved);
            } else if (freeApart > 46.0f * kDeg) {
                slidSome = slidSome || moved > 0.5f;
            }
            // Its distance from the line is kept (it slides along the skin).
            Check("face the eye: still 6.5 cm from the line",
                  std::fabs(std::hypot(held[1], held[2]) - 6.5f) < 0.05f, std::hypot(held[1], held[2]));
            Check("face the eye: as far up the arm", std::fabs(held[0] - free[0]) < 1.0e-3f, held[0]);
        }
        Check("face the eye: always within 45 deg of the eye's side", worst < 45.5f * kDeg, worst / kDeg);
        Check("face the eye: within it, it rides the skin", keptSome && worstKept < 1.0e-3f, worstKept);
        Check("face the eye: past it, it slides", slidSome);
        Check("face the eye: the frame stays square", worstSquare < 1.0e-4f, worstSquare);
        // No eye: as on the skin (section 5's test is without one).
        tg::Frame plain;
        plain.forward[0] = 1.0f;
        const float behind[3] = {0.0f, 0.0f, -50.0f};  // below the arm: the kunai on top slides down
        tg::Frame turned = plain;
        const float turn = tg::FaceTheEye(behind, &turned);
        Check("face the eye: an eye below turns it", std::fabs(turn) > 90.0f * kDeg, turn / kDeg);
        const float within[3] = {0.0f, 0.5f * 50.0f, 0.866f * 50.0f};  // along the kunai's way out
        tg::Frame same = plain;
        Check("face the eye: an eye along it turns nothing", tg::FaceTheEye(within, &same) == 0.0f);
    }

    std::printf("forearm_twist_selftest: %d checks, %d failures\n", g_checks, g_failures);
    return g_failures == 0 ? 0 : 1;
}
