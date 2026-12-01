// Offline checks for fingers that bend round things (FingerPose.h). Run:
//   build\bin\finger_pose_selftest.exe

#include <cmath>
#include <cstdio>
#include <cstring>
#include <limits>
#include <vector>

#include "game/FingerPose.h"

using namespace tsv;
using namespace tsv::fingers;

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

// A made-up skeleton with flat, straight hands. Left: fingers +X, palm +Y, thumb -Z. The
// right one is the same turned half way round, as Jin's are, so its own X points back.
struct Skeleton {
    std::vector<float> m = std::vector<float>(655 * 16, 0.0f);

    Skeleton() {
        for (int side = 0; side < 2; ++side) {
            for (uint32_t j = 0; j < 25; ++j) {
                float* a = At(side, j);
                a[0] = a[5] = a[10] = a[15] = 1.0f;
            }
            const float z[kFingers] = {0.3f, 2.3f, 4.2f, 5.7f, -2.5f};
            for (int f = 0; f < kFingers; ++f) {
                const float start = f == kThumb ? 3.3f : 9.7f;
                const float x[4] = {f == kThumb ? 0.0f : 3.0f, start, start + 4.0f,
                                    start + 6.6f};
                for (int i = 0; i < 4; ++i) {
                    if (f == kThumb && i == 0) {
                        continue;  // that is the hand itself
                    }
                    float* a = At(side, kChain[f][i]);
                    const float s = side == 0 ? 1.0f : -1.0f;
                    a[12] = s * x[i];
                    a[13] = 0.0f;
                    a[14] = s * z[f];
                    // Its Y is across the finger. It closes toward the palm.
                    const float own[9] = {1, 0, 0, 0, 0, 1, 0, -1, 0};
                    const float thumb[9] = {1, 0, 0, 0, -1, 0, 0, 0, -1};
                    for (int row = 0; row < 3; ++row) {
                        std::memcpy(a + row * 4, (f == kThumb ? thumb : own) + row * 3,
                                    3 * sizeof(float));
                    }
                }
            }
        }
    }

    float* At(int side, uint32_t joint) { return m.data() + (kHands[side] + joint) * 16; }

    Finger Get(int side, int finger) {
        Finger out{};
        Check("read: a finger", Read(m.data(), side, finger, &out));
        return out;
    }
};

float PalmY(int side) { return side == 0 ? 1.0f : -1.0f; }

void TestBend() {
    for (int side = 0; side < 2; ++side) {
        for (int f = 0; f < kFingers; ++f) {
            Skeleton s;
            const Finger straight = s.Get(side, f);
            Check("bend: straight to start with", f == kThumb ||
                                                      (std::fabs(straight.bend[0]) < 0.01f &&
                                                       std::fabs(straight.bend[1]) < 0.01f &&
                                                       std::fabs(straight.bend[2]) < 0.01f));
            const float before[3] = {straight.tip[0], straight.tip[1], straight.tip[2]};
            float turn[3], points[kPoints][3];
            TurnsFor(straight, f, 0.5f, turn);
            Points(straight, turn, points);
            Apply(s.m.data(), side, f, straight, 0.5f);
            const Finger bent = s.Get(side, f);
            Check("bend: the joints go where the points were",
                  std::hypot(points[4][0] - bent.tip[0], points[4][1] - bent.tip[1],
                             points[4][2] - bent.tip[2]) < 0.01f &&
                      std::hypot(points[3][0] - bent.joint[3][0],
                                 points[3][1] - bent.joint[3][1],
                                 points[3][2] - bent.joint[3][2]) < 0.01f);
            if (f == kThumb) {
                Check("bend: the thumb goes toward the fingers",
                      (bent.tip[2] - before[2]) * (side == 0 ? 1.0f : -1.0f) > 1.0f);
            } else {
                Check("bend: a finger goes toward the palm",
                      (bent.tip[1] - before[1]) * PalmY(side) > 3.0f);
                for (int i = 0; i < 3; ++i) {
                    Check("bend: it reads as much as it was bent",
                          std::fabs(bent.bend[i] - 0.5f * kMostBend[0][i]) < 0.01f);
                }
            }
            for (int i = 1; i < 3; ++i) {
                const auto length = [](const Finger& a, int k) {
                    return std::hypot(a.joint[k + 1][0] - a.joint[k][0],
                                      a.joint[k + 1][1] - a.joint[k][1],
                                      a.joint[k + 1][2] - a.joint[k][2]);
                };
                Check("bend: bones keep their length",
                      std::fabs(length(bent, i) - length(straight, i)) < 0.01f);
            }
            Check("bend: the knuckle stays where it is",
                  std::memcmp(bent.joint[1], straight.joint[1], sizeof(bent.joint[1])) == 0);
            // And straight again.
            Apply(s.m.data(), side, f, bent, -1.0f);
            const Finger again = s.Get(side, f);
            if (f != kThumb) {
                Check("bend: and straight again",
                      std::hypot(again.tip[0] - before[0], again.tip[1] - before[1],
                                 again.tip[2] - before[2]) < 0.01f);
            }
        }
    }
}

void TestSurface() {
    for (int side = 0; side < 2; ++side) {
        const float palm = PalmY(side);
        for (int f = 0; f < kThumb; ++f) {
            for (const float curl : {0.2f, 0.5f, 0.9f}) {
                // A wall on the palm's side: a curled finger straightens until it is out.
                for (const float gap : {1.0f, 2.0f, 4.0f}) {
                    Skeleton s;
                    Apply(s.m.data(), side, f, s.Get(side, f), curl);
                    const Finger curled = s.Get(side, f);
                    const auto wall = [palm, gap](const float p[3]) {
                        return gap - p[1] * palm;
                    };
                    const float before = Gap(curled, f, 0.0f, wall);
                    const float share = Avoid(curled, f, wall);
                    Check("surface: only when it has to",
                          (before >= 0.0f) == (share == 0.0f));
                    Check("surface: straightens, and does not close",
                          share <= 0.0f);
                    Check("surface: ends up out of it",
                          Gap(curled, f, share, wall) > -0.001f);
                    Check("surface: and no further than needed",
                          before >= 0.0f || Gap(curled, f, share, wall) < 0.2f);
                    Apply(s.m.data(), side, f, curled, share);
                    Check("surface: also once it is applied",
                          Gap(s.Get(side, f), f, 0.0f, wall) > -0.01f);
                }
            }
            // A wall behind a straight finger: it closes out of it.
            Skeleton back;
            const Finger straight = back.Get(side, f);
            const auto behind = [palm](const float p[3]) { return p[1] * palm + 0.6f; };
            const float share = Avoid(straight, f, behind);
            Check("surface: closes away from something behind it",
                  share > 0.0f && Gap(straight, f, share, behind) >
                                      Gap(straight, f, 0.0f, behind));
            // Nothing to get out of.
            Check("surface: nothing there, nothing moves",
                  Avoid(straight, f, [](const float*) { return 100.0f; }) == 0.0f);
            Check("surface: unreadable, nothing moves",
                  Avoid(straight, f, [](const float*) {
                      return std::numeric_limits<float>::quiet_NaN();
                  }) == 0.0f);
            // Inside everywhere: the least bad place, and it ends.
            const float stuck = Avoid(straight, f, [](const float*) { return -50.0f; });
            Check("surface: no way out still gives a place", std::fabs(stuck) <= 1.0f);
        }
    }
}

void TestGrip() {
    for (int side = 0; side < 2; ++side) {
        const float s1 = side == 0 ? 1.0f : -1.0f;
        for (int f = 0; f < kThumb; ++f) {
            for (const float radius : {1.5f, 2.2f, 3.0f}) {
                // A handle across the palm, at the knuckles.
                const float y = PalmY(side) * (radius + 0.9f);
                const float a[3] = {s1 * 11.0f, y, -30.0f}, b[3] = {s1 * 11.0f, y, 30.0f};
                const auto handle = [&a, &b, radius](const float p[3]) {
                    return ToSegment(p, a, b) - radius;
                };
                Skeleton s;
                const Finger finger = s.Get(side, f);
                float share = 0.0f;
                Check("grip: reaches the handle", Grip(finger, f, handle, &share));
                Check("grip: closes", share > 0.05f);
                Check("grip: touches it", std::fabs(Gap(finger, f, share, handle)) < 0.05f);
                Check("grip: does not go in", Gap(finger, f, share, handle) >= -0.001f);
                // From a fist, it is the same place.
                Apply(s.m.data(), side, f, finger, 0.9f);
                const Finger fist = s.Get(side, f);
                float again = 0.0f;
                Check("grip: from a fist too", Grip(fist, f, handle, &again));
                Apply(s.m.data(), side, f, fist, again);
                Check("grip: and touches it",
                      std::fabs(Gap(s.Get(side, f), f, 0.0f, handle)) < 0.4f);
            }
            // Too far away: the game's pose stays.
            Skeleton s;
            float share = 1.0f;
            const auto away = [](const float p[3]) {
                const float a[3] = {60.0f, 60.0f, 0.0f}, b[3] = {60.0f, 60.0f, 30.0f};
                return ToSegment(p, a, b) - 2.0f;
            };
            Check("grip: out of reach, nothing moves",
                  !Grip(s.Get(side, f), f, away, &share) && share == 0.0f);
            Check("grip: unreadable, nothing moves",
                  !Grip(s.Get(side, f), f, [](const float*) {
                      return std::numeric_limits<float>::quiet_NaN();
                  }, &share) && share == 0.0f);
        }
    }
}

void TestEachOther() {
    // The other hand's finger is in the way of a curled one.
    Skeleton s;
    Apply(s.m.data(), 0, 1, s.Get(0, 1), 0.6f);
    const Finger finger = s.Get(0, 1);
    float a[3], b[3];
    for (int k = 0; k < 3; ++k) {
        a[k] = finger.tip[k] + (k == 2 ? -5.0f : 0.0f);
        b[k] = finger.tip[k] + (k == 2 ? 5.0f : 0.0f);
    }
    const auto other = [&a, &b](const float p[3]) { return ToSegment(p, a, b) - kRadius; };
    Check("each other: was in it", Gap(finger, 1, 0.0f, other) < -1.0f);
    const float share = Avoid(finger, 1, other);
    Check("each other: gets out of it", Gap(finger, 1, share, other) > -0.001f);
    Check("each other: by a little", std::fabs(share) < 0.7f);
}

// Whatever pose the game has, an open hand ends at the same relaxed one.
void TestOpen() {
    // Degrees, as they were chosen: knuckle, middle and tip.
    const float want[kFingers][3] = {
        {9, 14, 8}, {11, 18, 9}, {13, 22, 10}, {15, 26, 11}, {14, 5, 12}};
    for (int side = 0; side < 2; ++side) {
        for (int f = 0; f < kFingers; ++f) {
            for (const float start : {0.0f, 0.5f, 1.0f}) {  // straight, half and closed
                Skeleton s;
                Apply(s.m.data(), side, f, s.Get(side, f), start);
                const Finger before = s.Get(side, f);
                float turn[3];
                OpenTurns(before, f, 0.0f, turn);
                Check("open: 0 changes nothing",
                      turn[0] == 0.0f && turn[1] == 0.0f && turn[2] == 0.0f);
                OpenTurns(before, f, 0.5f, turn);
                Skeleton half = s;
                ApplyTurns(half.m.data(), side, f, before, turn);
                const Finger middle = half.Get(side, f);
                OpenTurns(before, f, 1.0f, turn);
                ApplyTurns(s.m.data(), side, f, before, turn);
                const Finger after = s.Get(side, f);
                for (int i = 0; i < 3; ++i) {
                    Check("open: bent as it was chosen",
                          std::fabs(after.bend[i] * 57.29578f - want[f][i]) < 0.1f);
                    Check("open: half way between",
                          std::fabs(middle.bend[i] -
                                    0.5f * (before.bend[i] + after.bend[i])) < 0.002f);
                    float a = 0.0f, b = 0.0f;
                    for (int k = 0; k < 3; ++k) {
                        const float p = before.joint[i + 1][k] - before.joint[i][k];
                        const float q = after.joint[i + 1][k] - after.joint[i][k];
                        a += p * p;
                        b += q * q;
                    }
                    Check("open: the bones keep their length",
                          std::fabs(std::sqrt(a) - std::sqrt(b)) < 0.01f);
                }
                Check("open: the first knuckle stays in its place",
                      std::fabs(after.joint[1][0] - before.joint[1][0]) < 0.001f &&
                          std::fabs(after.joint[1][1] - before.joint[1][1]) < 0.001f &&
                          std::fabs(after.joint[1][2] - before.joint[1][2]) < 0.001f);
                if (f != kThumb) {
                    const float* palm = s.At(side, 0);
                    Check("open: a little toward the palm, and not back",
                          (after.tip[1] - palm[13]) * PalmY(side) > 0.5f);
                }
            }
        }
    }
    Skeleton s;
    float turn[3] = {1.0f, 1.0f, 1.0f};
    OpenTurns(s.Get(0, 0), 0, std::numeric_limits<float>::quiet_NaN(), turn);
    Check("open: not a number changes nothing",
          turn[0] == 0.0f && turn[1] == 0.0f && turn[2] == 0.0f);

    OpenEase ease;
    float last = 0.0f, step = 0.0f, time = 0.0f;
    Check("open: starts as the game has it", ease.Update(false, 0.01f) == 0.0f);
    while (last < 1.0f && time < 1.0f) {
        const float now = ease.Update(true, 1.0f / 72.0f);
        step = std::fmax(step, now - last);
        last = now;
        time += 1.0f / 72.0f;
    }
    Check("open: smoothly, in about 0.15 s", step < 0.2f && std::fabs(time - 0.15f) < 0.03f);
    Check("open: a long gap changes nothing", ease.Update(false, 9.0f) == 1.0f);
    for (int i = 0; i < 12; ++i) {
        last = ease.Update(false, 1.0f / 72.0f);
    }
    Check("open: and back again", last == 0.0f);
}

void TestEase() {
    Ease ease;
    float value = 0.0f, most = 0.0f;
    for (int i = 0; i < 12; ++i) {
        const float next = ease.Update(-1.0f, 1.0f / 72.0f);
        most = std::fmax(most, std::fabs(next - value));
        value = next;
    }
    Check("ease: out quickly", value < -0.95f && most < 0.7f);
    value = ease.Update(0.0f, 1.0f / 72.0f);
    Check("ease: back slowly", value < -0.75f);
    for (int i = 0; i < 200; ++i) {
        value = ease.Update(0.0f, 1.0f / 72.0f);
    }
    Check("ease: all the way back", value == 0.0f);
    Check("ease: unreadable is 0",
          ease.Update(std::numeric_limits<float>::quiet_NaN(), 0.01f) == 0.0f);
}

void TestBad() {
    Skeleton s;
    Finger finger{};
    s.At(0, 5)[12] = std::numeric_limits<float>::quiet_NaN();
    Check("bad: an unreadable joint", !Read(s.m.data(), 0, 0, &finger));
    Skeleton same;
    std::memcpy(same.At(0, 5) + 12, same.At(0, 4) + 12, 3 * sizeof(float));
    Check("bad: joints in the same place", !Read(same.m.data(), 0, 0, &finger));
    Skeleton flat;
    std::memset(flat.At(1, 10) + 4, 0, 3 * sizeof(float));
    Check("bad: a joint without an axis", !Read(flat.m.data(), 1, 1, &finger));
}

}  // namespace

int main() {
    TestBend();
    TestSurface();
    TestGrip();
    TestEachOther();
    TestOpen();
    TestEase();
    TestBad();
    std::printf("finger_pose: %d checks, %d failures\n", g_checks, g_failures);
    return g_failures == 0 ? 0 : 1;
}
