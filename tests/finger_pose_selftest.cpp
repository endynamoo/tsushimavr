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
            // All the way back, past straight: 60, 0 and 12 degrees.
            Apply(s.m.data(), side, f, bent, -1.0f);
            const Finger back = s.Get(side, f);
            if (f != kThumb) {
                const float want[3] = {-60.0f, 0.0f, -12.0f};
                for (int i = 0; i < 3; ++i) {
                    Check("bend: back past straight, and no further",
                          std::fabs(back.bend[i] * 57.29578f - want[i]) < 0.5f);
                }
                // And straight again.
                const float undo[3] = {-back.bend[0], -back.bend[1], -back.bend[2]};
                ApplyTurns(s.m.data(), side, f, back, undo);
                const Finger again = s.Get(side, f);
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

// A hand that comes closer to a wall, from far away to 3 cm in it.
void TestReact() {
    Check("react: far away, the same", WantedGap(2.0f) == 2.0f && WantedGap(7.0f) == 7.0f);
    Check("react: far in it, touching", WantedGap(-2.0f) == 0.0f && WantedGap(-9.0f) == 0.0f);
    float last = WantedGap(-3.0f);
    bool rises = true, smooth = true;
    for (float g = -3.0f; g <= 3.0f; g += 0.05f) {
        const float w = WantedGap(g);
        rises = rises && w >= last - 1.0e-5f && w >= std::fmax(0.0f, g) - 1.0e-5f;
        smooth = smooth && w - last < 0.0501f;
        last = w;
    }
    Check("react: never in it, and smooth", rises && smooth);

    // A fist (2026-12-06): grip and trigger with no weapon close the hand to kFist.
    for (int side = 0; side < 2; ++side) {
        Skeleton s;
        const float none[kGripCount] = {};
        const bool changed = PoseHand(s.m.data(), side, 1.0f, none, 0.0f, 1.0f);
        bool closed = changed;
        for (int f = 0; f < kFingers; ++f) {
            Finger after;
            closed = closed && Read(s.m.data(), side, f, &after);
            for (int k = 0; k < 3 && closed; ++k) {
                closed = std::fabs(after.bend[k] - kFist[f][k]) < 3.0f * kDegree;
            }
        }
        Check("fist: grip and trigger close the hand", closed);
        Skeleton t;
        Check("fist: nothing at 0", !PoseHand(t.m.data(), side, 0.0f, none, 0.0f, 0.0f));
        Skeleton u;
        PoseHand(u.m.data(), side, 1.0f, none, 0.0f, 1.0f, true);
        bool points = true;
        for (int f = 0; f < kFingers; ++f) {
            Finger after;
            points = points && Read(u.m.data(), side, f, &after);
            for (int k = 0; k < 3 && points; ++k) {
                const float want = kPointing[f] ? kOpen[f][k] : kFist[f][k];
                points = std::fabs(after.bend[k] - want) < 3.0f * kDegree;
            }
        }
        Check("fist: the grip alone points the index and raises the thumb", points);
    }

    for (int side = 0; side < 2; ++side) {
        const float palm = PalmY(side);
        for (int f = 0; f < kThumb; ++f) {
            Skeleton s;  // an open hand, as it is when it reacts
            const float none[kGripCount] = {};
            PoseHand(s.m.data(), side, 1.0f, none);
            const Finger open = s.Get(side, f);
            float depth = 0.0f;  // where the wall just touches the finger
            {
                const auto at0 = [palm](const float p[3]) { return -p[1] * palm; };
                depth = -Gap(open, f, 0.0f, at0);
            }
            float share = 0.0f, step = 0.0f, start = -99.0f;
            bool straight = true, out = true, enough = true;
            for (float gap = 4.0f; gap >= -1.0f; gap -= 0.05f) {
                const auto wall = [palm, depth, gap](const float p[3]) {
                    return depth + gap - p[1] * palm;
                };
                const float now = React(open, f, share, wall);
                step = std::fmax(step, std::fabs(now - share));
                straight = straight && now <= 0.0f;
                if (now != 0.0f && start < -90.0f) {
                    start = gap;
                }
                // What a straight finger cannot get out of is for the hand itself.
                const float best = Gap(open, f, -1.0f, wall);
                out = out && Gap(open, f, now, wall) > std::fmin(WantedGap(gap), best) - 0.02f;
                if (now != 0.0f && best > WantedGap(gap) + 0.05f) {
                    enough = enough && Gap(open, f, now, wall) < WantedGap(gap) + 0.01f;
                }
                share = now;
            }
            Check("react: starts about 2 cm away", start > 1.7f && start <= 2.0f);
            Check("react: straightens, and does not close", straight);
            Check("react: as far out as it should be", out);
            Check("react: and no further than that", enough);
            Check("react: without a jump", step < 0.12f);
            // Much too deep to get out of: as far out as it can be, and not left as it is.
            const auto deep = [palm, depth](const float p[3]) {
                return depth - 6.0f - p[1] * palm;
            };
            const float most = React(open, f, 0.0f, deep);
            Check("react: no way out is still as good as it can be",
                  most < -0.9f && Gap(open, f, most, deep) > Gap(open, f, 0.0f, deep) + 0.5f);
            // By the knuckle's angle, as its range changed: 0.1 of the first one, 0.52.
            float closest[3];
            TurnsFor(open, f, share, closest);
            Check("react: more the closer it is",
                  closest[0] < -0.1f * (open.bend[0] + 0.52f));
            Check("react: nothing near", React(open, f, 0.0f, [](const float*) {
                      return 50.0f;
                  }) == 0.0f);
            Check("react: unreadable", React(open, f, 0.0f, [](const float*) {
                      return std::numeric_limits<float>::quiet_NaN();
                  }) == 0.0f);
            // Poked with the fingertip: it bends, which makes it shorter.
            const float sign = side == 0 ? 1.0f : -1.0f;
            const float tip = open.tip[0] * sign;
            const auto ahead = [sign, tip](const float p[3]) {
                return tip + 0.3f - p[0] * sign;
            };
            const float poke = React(open, f, 0.0f, ahead);
            Check("react: a poked finger bends", poke > 0.0f);
            Check("react: out of what it poked",
                  Gap(open, f, poke, ahead) > WantedGap(Gap(open, f, 0.0f, ahead)) - 0.02f);
        }
    }
    // Something beside the finger that either way gets out of: it keeps to one of them.
    Skeleton s;
    Apply(s.m.data(), 0, 1, s.Get(0, 1), 0.5f);
    const Finger finger = s.Get(0, 1);
    float way[2] = {};
    int changes = 0;
    for (const int from : {0, 1}) {
        float share = from ? 0.3f : -0.3f, first = 0.0f;
        for (int i = 0; i < 40; ++i) {
            const float wobble = 0.05f * std::sin(1.7f * static_cast<float>(i));
            const auto rod = [&finger, wobble](const float p[3]) {
                const float a[3] = {finger.tip[0] + wobble, finger.tip[1], finger.tip[2] - 5.0f};
                const float b[3] = {finger.tip[0] + wobble, finger.tip[1], finger.tip[2] + 5.0f};
                return ToSegment(p, a, b) - kRadius;
            };
            const float now = React(finger, 1, share, rod);
            changes += i > 0 && now * share < 0.0f;
            first = i == 0 ? now : first;
            share = now;
        }
        way[from] = first;
    }
    Check("react: it does not flicker", changes == 0 && way[0] != 0.0f && way[1] != 0.0f);
    // Somewhere, both ways are about as good. There, the one from before decides.
    int decided = 0, wrong = 0;
    for (float aside = -2.0f; aside <= 2.0f; aside += 0.05f) {
        const auto rod = [&finger, aside](const float p[3]) {
            const float a[3] = {finger.tip[0] + aside, finger.tip[1], finger.tip[2] - 5.0f};
            const float b[3] = {finger.tip[0] + aside, finger.tip[1], finger.tip[2] + 5.0f};
            return ToSegment(p, a, b) - kRadius;
        };
        const float straighter = React(finger, 1, -0.3f, rod);
        const float closer = React(finger, 1, 0.3f, rod);
        decided += straighter < 0.0f && closer > 0.0f;
        wrong += straighter > 0.0f && closer < 0.0f;
    }
    Check("react: between two good ways, it keeps to the last one",
          decided > 0 && wrong == 0);
    // The same when neither way gets it out: a ball that is too big.
    decided = wrong = 0;
    for (float up = -10.0f; up <= 8.0f; up += 0.05f) {
        const auto ball = [&finger, up](const float p[3]) {
            return std::hypot(p[0] - finger.tip[0], p[1] - finger.tip[1] - up,
                              p[2] - finger.tip[2]) - 25.0f;
        };
        const float straighter = React(finger, 1, -0.3f, ball);
        const float closer = React(finger, 1, 0.3f, ball);
        decided += straighter < 0.0f && closer > 0.0f;
        wrong += straighter > 0.0f && closer < 0.0f;
    }
    Check("react: also when neither gets it out", decided > 0 && wrong == 0);
}

// A hand that comes to a wall with its palm and stops there, as the hand does in the mod:
// where its knuckles are 3 cm from it, and a straight fingertip 1.5.
void TestPrepare() {
    for (int side = 0; side < 2; ++side) {
        const float palm = PalmY(side);
        for (int f = 0; f < kThumb; ++f) {
            Skeleton s;
            const float none[kGripCount] = {};
            PoseHand(s.m.data(), side, 1.0f, none);
            const Finger open = s.Get(side, f);
            float tip = 0.0f;
            // The wall is `high` from the hand's middle line, on the palm's side.
            const auto run = [&](float high, float last, bool ready) {
                const float clear = high - 3.0f;
                const float stop = std::fmin(high, 3.0f);
                const auto there = [palm, stop](const float p[3]) { return stop - p[1] * palm; };
                const auto now = [palm, high](const float p[3]) { return high - p[1] * palm; };
                return Prepare(open, f, last, ready ? clear : 1.0e6f, there, now, &tip);
            };
            float share = 0.0f, step = 0.0f, first = -1.0f, half = 0.0f;
            float tipFirst = -1.0f, tipHalf = 0.0f, tipStep = 0.0f, tipLast = 0.0f;
            bool out = true, grows = true, ahead = true;
            int halves = 0;
            for (float high = 26.0f; high >= 3.0f; high -= 0.1f) {
                const float next = run(high, share, true);
                float turn[3];
                TurnsFor(open, f, next, tip, turn);
                tipStep = std::fmax(tipStep, std::fabs(tip - tipLast));
                tipLast = tip;
                ahead = ahead && tip <= next + 0.001f &&
                        GapOf(open, turn, [palm, high](const float p[3]) {
                            return high - p[1] * palm;
                        }) > -0.01f;
                if (tip < -0.001f && tipFirst < 0.0f) {
                    tipFirst = high - 3.0f;
                }
                if (high > 12.95f && high < 13.05f) {
                    tipHalf = tip;
                }
                const auto now = [palm, high](const float p[3]) { return high - p[1] * palm; };
                step = std::fmax(step, std::fabs(next - share));
                out = out && Gap(open, f, next, now) > -0.01f;
                grows = grows && next <= share + 0.001f;
                if (next < -0.001f && first < 0.0f) {
                    first = high - 3.0f;
                }
                if (high > 12.95f && high < 13.05f) {
                    ++halves;
                    half = next;
                }
                share = next;
            }
            const auto wall = [palm](const float p[3]) { return 3.0f - p[1] * palm; };
            const float need = Solve(open, f, 0.0f, 0.0f, wall);
            Check("prepare: it is as it has to be when the hand stops",
                  std::fabs(share - need) < 0.02f && Gap(open, f, share, wall) > -0.01f);
            if (need < -0.01f) {
                Check("prepare: starts well before that", first > 16.0f && first <= 20.0f);
                Check("prepare: half of it half way",
                      halves == 1 && std::fabs(half / need - 0.5f) < 0.06f);
                Check("prepare: the tip starts from as far",
                      tipFirst > 16.0f && tipFirst <= 20.0f &&
                          std::fabs(tipHalf / need - 0.5f) < 0.06f);
                Check("prepare: the tip ends with the rest", std::fabs(tipLast - share) < 0.02f);
                Check("prepare: and it touches, and does not stay away",
                      Gap(open, f, share, wall) < 0.05f);
            }
            Check("prepare: never in it, steadily, and without a jump",
                  out && grows && step < 0.04f);
            Check("prepare: the tip is ahead, never in it, and does not jump",
                  ahead && tipStep < 0.04f);
            Check("prepare: not when it cannot get closer",
                  run(40.0f, 0.0f, true) == 0.0f);
            // A hand that did not stop, such as after it was let go.
            const float deep = run(1.0f, 0.0f, true);
            const auto in = [palm](const float p[3]) { return 1.0f - p[1] * palm; };
            Check("prepare: out of it now, however the hand is", Gap(open, f, deep, in) > -0.01f);
            Check("prepare: also without a warning",
                  Gap(open, f, run(1.0f, 0.0f, false), in) > -0.01f);
            Check("prepare: unreadable changes nothing",
                  Prepare(open, f, 0.0f, std::numeric_limits<float>::quiet_NaN(), wall,
                          [](const float*) { return 50.0f; }, &tip) == 0.0f && tip == 0.0f);
            Check("prepare: what it would do there, when it can be read",
                  need == 0.0f || Prepare(open, f, 0.0f, 0.0f, wall,
                                          [](const float*) { return 50.0f; }, &tip) < 0.0f);
            // Something that only a tip on its way would be in: it waits for the rest.
            const auto fine = [](const float*) { return 50.0f; };
            Prepare(open, f, 0.0f, 12.0f, wall, fine, &tip);
            if (tip < -0.02f) {
                float turn[3], points[kPoints][3];
                TurnsFor(open, f, 0.0f, tip, turn);
                Points(open, turn, points);
                const float at[3] = {points[4][0], points[4][1], points[4][2]};
                float still[kPoints][3];
                const float none_[3] = {};
                Points(open, none_, still);
                const float moved = std::hypot(at[0] - still[4][0], at[1] - still[4][1],
                                               at[2] - still[4][2]);
                const auto bead = [&at, moved](const float p[3]) {
                    return std::hypot(p[0] - at[0], p[1] - at[1], p[2] - at[2]) - 0.5f * moved +
                           kRadius;
                };
                const float rest = Prepare(open, f, 0.0f, 12.0f, wall, bead, &tip);
                Check("prepare: the tip does not go into something to be ahead", tip == rest);
            }

            // Bent back, as far as it can go: 60 degrees at the knuckle, and not more.
            float turn[3];
            TurnsFor(open, f, -1.0f, turn);
            Skeleton back = s;
            ApplyTurns(back.m.data(), side, f, open, turn);
            const Finger bent = back.Get(side, f);
            Check("prepare: the knuckle bends back 60 degrees",
                  std::fabs(bent.bend[0] * 57.29578f + 60.0f) < 1.0f &&
                      std::fabs(bent.bend[1]) < 0.01f);
            Check("prepare: the tip is then behind the hand", (bent.tip[1]) * palm < -2.0f);
        }
    }
}

void TestPatch() {
    const float at[3] = {1.0f, 2.0f, 3.0f}, out[3] = {0.0f, 1.0f, 0.0f};
    const float above[3] = {1.0f, 6.0f, 3.0f}, inside[3] = {2.0f, 1.0f, 3.0f};
    const float aside[3] = {11.0f, 2.0f, 3.0f}, deep[3] = {11.0f, -3.0f, 3.0f};
    Check("patch: above it", std::fabs(ToPatch(above, at, out) - 4.0f) < 0.001f);
    Check("patch: in it", std::fabs(ToPatch(inside, at, out) + 1.0f) < 0.001f);
    Check("patch: beside it, it is not an endless wall",
          std::fabs(ToPatch(aside, at, out) - 7.0f) < 0.001f && ToPatch(deep, at, out) > 0.0f);
    float last = ToPatch(inside, at, out), step = 0.0f;
    for (float x = 2.0f; x < 12.0f; x += 0.05f) {
        const float p[3] = {x, 1.0f, 3.0f};
        const float now = ToPatch(p, at, out);
        step = std::fmax(step, std::fabs(now - last));
        last = now;
    }
    Check("patch: without a jump at its edge", step < 0.06f);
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

// The same bends and thumb as were measured, from any pose, and smooth between them.
void TestGripPoses() {
    // Degrees, as they were measured in the game.
    const float want[kGripCount][kFingers][3] = {
        {{41, 46, 86}, {63, 81, 40}, {70, 71, 35}, {80, 57, 33}, {18, 34, 37}},
        {{61, 61, 50}, {74, 51, 51}, {82, 40, 51}, {79, 17, 59}, {16, 52, 60}},
        {{23, 50, 55}, {31, 69, 33}, {34, 59, 33}, {42, 31, 24}, {0, 20, 40}},
        {{30, 45, 30}, {35, 50, 30}, {40, 55, 35}, {45, 55, 40}, {10, 25, 30}},
        // Not measured: the arrow pinched, and the string hooked (ArrowHand.h).
        {{35, 65, 30}, {45, 70, 35}, {55, 75, 35}, {65, 75, 35}, {25, 20, 15}},
        {{15, 85, 55}, {15, 90, 55}, {45, 85, 45}, {60, 85, 45}, {10, 10, 10}},
        // Round the tanto's sheath, held where each hand holds the hilt (bout 240): the hilt's.
        {{61, 61, 50}, {74, 51, 51}, {82, 40, 51}, {79, 17, 59}, {16, 52, 60}},
        {{41, 46, 86}, {63, 81, 40}, {70, 71, 35}, {80, 57, 33}, {18, 34, 37}}};
    // The base of the left thumb, in the hand's space. The scabbard's is wrapped.
    const float along[2][3] = {{0.789f, 0.570f, -0.230f}, {0.731f, 0.564f, -0.385f}};
    const float hinge[2][3] = {{0.614f, -0.721f, 0.322f}, {0.628f, -0.776f, 0.055f}};
    const int sides[kGripCount] = {1, 0, 0, 0, 1, 1, 0, 1};
    for (int g = 0; g < kGripCount; ++g) {
        const int side = sides[g];
        for (const float start : {0.0f, 0.5f, 1.0f}) {
            for (const float open : {0.0f, 1.0f}) {  // the open hand must not show through
                Skeleton s;
                for (int f = 0; f < kFingers; ++f) {
                    Apply(s.m.data(), side, f, s.Get(side, f), start);
                }
                const std::vector<float> before = s.m;
                float grip[kGripCount] = {};
                grip[g] = 1.0f;
                Check("grip pose: changes the hand", PoseHand(s.m.data(), side, open, grip));
                for (int f = 0; f < kFingers; ++f) {
                    const Finger after = s.Get(side, f);
                    for (int i = 0; i < 3; ++i) {
                        if (f == kThumb && i == 0 && kGripPoses[g].base) {
                            continue;  // its base is checked below
                        }
                        Check("grip pose: bent as it was measured",
                              std::fabs(after.bend[i] * 57.29578f - want[g][f][i]) < 0.1f);
                    }
                }
                if (kGripPoses[g].base && side == 0) {
                    float a[3], y[3], expect[3];
                    const float* first = s.At(side, kChain[kThumb][1]);
                    const float* second = s.At(side, kChain[kThumb][2]);
                    for (int k = 0; k < 3; ++k) {  // the skeleton's hand is not turned
                        a[k] = second[12 + k] - first[12 + k];
                        y[k] = first[4 + k];
                    }
                    tsv::nativearms::Normalize(a);
                    const int base = g == kLeftScabbard ? 1 : 0;  // the sheath's is the hilt's
                    std::memcpy(expect, along[base], sizeof(expect));
                    tsv::nativearms::Normalize(expect);
                    Check("grip pose: the base of the thumb points as measured",
                          std::acos(std::fmin(1.0f, tsv::nativearms::Dot(a, expect))) <
                              0.5f * kDegree * 2.0f);
                    Check("grip pose: and so does its hinge",
                          tsv::nativearms::Dot(y, hinge[base]) > 0.999f);
                }
                for (int f = 0; f < kFingers; ++f) {
                    for (int i = 1; i < 3; ++i) {
                        const uint32_t p = (kHands[side] + kChain[f][i]) * 16;
                        const uint32_t q = (kHands[side] + kChain[f][i + 1]) * 16;
                        float was = 0.0f, is = 0.0f;
                        for (int k = 12; k < 15; ++k) {
                            was += (before[q + k] - before[p + k]) * (before[q + k] - before[p + k]);
                            is += (s.m[q + k] - s.m[p + k]) * (s.m[q + k] - s.m[p + k]);
                        }
                        Check("grip pose: the bones keep their length",
                              std::fabs(std::sqrt(was) - std::sqrt(is)) < 0.01f);
                    }
                    const uint32_t knuckle = (kHands[side] + kChain[f][1]) * 16;
                    Check("grip pose: the knuckles stay in their places",
                          std::fabs(before[knuckle + 12] - s.m[knuckle + 12]) < 0.001f &&
                              std::fabs(before[knuckle + 14] - s.m[knuckle + 14]) < 0.001f);
                }
                // The other hand has not been touched, and nor has the hand itself.
                bool same = true;
                for (uint32_t k = kHands[1 - side] * 16; k < (kHands[1 - side] + 25) * 16; ++k) {
                    same = same && s.m[k] == before[k];
                }
                for (uint32_t k = kHands[side] * 16; k < (kHands[side] + 1) * 16; ++k) {
                    same = same && s.m[k] == before[k];
                }
                Check("grip pose: nothing else moves", same);
            }
        }
    }
    const float nan = std::numeric_limits<float>::quiet_NaN();
    for (int side = 0; side < 2; ++side) {  // nothing, what cannot be read, the other hand's
        for (const int how : {0, 1, 2}) {
            Skeleton s;
            const std::vector<float> before = s.m;
            float grip[kGripCount] = {};
            for (int g = 0; g < kGripCount; ++g) {
                grip[g] = how == 1 ? nan : how == 2 && sides[g] != side ? 1.0f : 0.0f;
            }
            Check("grip pose: and then nothing changes",
                  !PoseHand(s.m.data(), side, how == 1 ? nan : 0.0f, grip) && s.m == before);
        }
    }
    // From open to each grip, and from one grip of the left hand to the other.
    for (const int how : {0, 1, 2, 3}) {
        const int side = how == 0 ? 1 : 0;
        float last[kFingers][3] = {}, step = 0.0f;
        for (int n = 0; n <= 40; ++n) {
            Skeleton s;
            const float u = static_cast<float>(n) / 40.0f;
            float grip[kGripCount] = {};
            if (how == 3) {
                grip[kLeftHilt] = 1.0f - u;
                grip[kLeftScabbard] = u;
            } else {
                grip[how] = u;
            }
            PoseHand(s.m.data(), side, 1.0f, grip);
            for (int f = 0; f < kFingers; ++f) {
                const Finger now = s.Get(side, f);
                float moved = 0.0f;
                for (int k = 0; k < 3; ++k) {
                    moved += (now.tip[k] - last[f][k]) * (now.tip[k] - last[f][k]);
                    last[f][k] = now.tip[k];
                }
                step = n > 0 ? std::fmax(step, std::sqrt(moved)) : 0.0f;
            }
        }
        Check("grip pose: never a jump", step < 0.8f);
    }
    // Two grips at once never add up to more than one.
    Skeleton both, one;
    const float two[kGripCount] = {0.0f, 1.0f, 1.0f}, halves[kGripCount] = {0.0f, 0.5f, 0.5f};
    PoseHand(both.m.data(), 0, 1.0f, two);
    PoseHand(one.m.data(), 0, 1.0f, halves);
    float apart = 0.0f;
    for (size_t k = 0; k < both.m.size(); ++k) {
        apart = std::fmax(apart, std::fabs(both.m[k] - one.m[k]));
    }
    Check("grip pose: two grips share the hand", apart < 0.001f);
    // Half way to a grip from open is between the two, and not from the game's pose.
    Skeleton s;
    const float half[kGripCount] = {0.5f, 0.0f, 0.0f};
    PoseHand(s.m.data(), 1, 1.0f, half);
    Check("grip pose: half way from the open hand",
          std::fabs(s.Get(1, 0).bend[0] * 57.29578f - 25.0f) < 0.1f);
}

// The thumb on the scabbard: wrapped, ready, flat, and what is between them.
void TestThumb() {
    const float bends[3][2] = {{20, 40}, {40, 50}, {-10, -10}};
    const float along[3][3] = {
        {0.731f, 0.564f, -0.385f}, {0.425f, 0.043f, -0.904f}, {0.827f, 0.104f, -0.553f}};
    const float grip[kGripCount] = {0.0f, 0.0f, 1.0f};
    for (int level = 0; level < 3; ++level) {
        Skeleton s;
        PoseHand(s.m.data(), 0, 1.0f, grip, static_cast<float>(level));
        const Finger thumb = s.Get(0, kThumb);
        float a[3], expect[3];
        for (int k = 0; k < 3; ++k) {
            a[k] = thumb.joint[2][k] - thumb.joint[1][k];
            expect[k] = along[level][k];
        }
        tsv::nativearms::Normalize(a);
        tsv::nativearms::Normalize(expect);
        Check("thumb: its base", tsv::nativearms::Dot(a, expect) > 0.9998f);
        Check("thumb: its bends", std::fabs(thumb.bend[1] * 57.29578f - bends[level][0]) < 0.1f &&
                                      std::fabs(thumb.bend[2] * 57.29578f - bends[level][1]) <
                                          0.1f);
    }
    // Smooth all the way, the other fingers stay, and the hilt's thumb is not changed.
    Skeleton first;
    PoseHand(first.m.data(), 0, 1.0f, grip, 0.0f);
    float last[3] = {}, step = 0.0f;
    bool still = true;
    for (int n = 0; n <= 80; ++n) {
        Skeleton s;
        PoseHand(s.m.data(), 0, 1.0f, grip, n / 40.0f);
        const Finger thumb = s.Get(0, kThumb);
        float moved = 0.0f;
        for (int k = 0; k < 3; ++k) {
            moved += (thumb.tip[k] - last[k]) * (thumb.tip[k] - last[k]);
            last[k] = thumb.tip[k];
        }
        step = n > 0 ? std::fmax(step, std::sqrt(moved)) : 0.0f;
        for (int f = 0; f < kThumb; ++f) {
            const Finger was = first.Get(0, f), now = s.Get(0, f);
            still = still && std::fabs(was.tip[0] - now.tip[0]) < 0.001f &&
                    std::fabs(was.tip[1] - now.tip[1]) < 0.001f;
        }
    }
    Check("thumb: smooth", step < 0.4f);
    Check("thumb: the other fingers stay", still);
    const float hilt[kGripCount] = {0.0f, 1.0f, 0.0f};
    Skeleton a, b;
    PoseHand(a.m.data(), 0, 1.0f, hilt, 0.0f);
    PoseHand(b.m.data(), 0, 1.0f, hilt, 2.0f);
    Check("thumb: only on the scabbard", a.m == b.m);
    Skeleton c, e;
    PoseHand(c.m.data(), 0, 1.0f, grip, std::numeric_limits<float>::quiet_NaN());
    PoseHand(e.m.data(), 0, 1.0f, grip, 9.0f);
    Skeleton flat;
    PoseHand(flat.m.data(), 0, 1.0f, grip, 2.0f);
    Check("thumb: unreadable is wrapped, and it goes no further than flat",
          c.m == first.m && e.m == flat.m);

    Check("thumb goal: wrapped, ready and flat",
          ThumbGoal(false, 0.0f, false, false) == 0.0f &&
              ThumbGoal(false, 0.0f, false, true) == 1.0f &&
              ThumbGoal(false, 0.0f, true, true) == 2.0f);
    Check("thumb goal: it goes with the guard, whatever the stick does",
          ThumbGoal(true, 1.0f, false, false) == 2.0f &&
              ThumbGoal(true, 0.25f, true, true) == 1.25f);
    Check("thumb goal: a click that is still held does not hold a guard that went down",
          ThumbGoal(true, 0.0f, true, true) == 1.0f &&
              ThumbGoal(true, 0.0f, false, false) == 0.0f);
    ThumbEase ease;
    float value = 0.0f, time = 0.0f;
    bool ready = false;
    while (value < 1.95f && time < 1.0f) {
        const float now = ease.Update(2.0f, 1.0f / 72.0f);
        ready = ready || (now > 0.75f && now < 1.25f);
        value = now;
        time += 1.0f / 72.0f;
    }
    Check("thumb ease: a quick kick, through the ready pose", ready && time > 0.06f && time < 0.2f);
    Check("thumb ease: what cannot be read changes nothing",
          ease.Update(std::numeric_limits<float>::quiet_NaN(), 0.01f) == value &&
              ease.Update(0.0f, 9.0f) == value);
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

// Interlocked fingers on the tanto's short handle (bout 230): sine for the real hand, cosine for
// the second, a quarter cycle apart.
void TestInterlock() {
    Check("interlock: the real hand's sine", InterlockBend(false, 0) == 0.0f &&
                                                 std::fabs(InterlockBend(false, 1) - kInterlockDeg) < 1e-4f &&
                                                 InterlockBend(false, 2) == 0.0f &&
                                                 std::fabs(InterlockBend(false, 3) + kInterlockDeg) < 1e-4f);
    Check("interlock: the second hand's cosine", std::fabs(InterlockBend(true, 0) - kInterlockDeg) < 1e-4f &&
                                                     InterlockBend(true, 1) == 0.0f &&
                                                     std::fabs(InterlockBend(true, 2) + kInterlockDeg) < 1e-4f &&
                                                     InterlockBend(true, 3) == 0.0f);
    // The pinch (2026-12-10): forward between the index and middle, reverse the ring and little.
    Check("pinch: forward is the index and middle", PinchPairFor(false) == PinchPair::IndexMiddle);
    Check("pinch: reverse is the ring and little", PinchPairFor(true) == PinchPair::RingLittle);
    Check("pinch: forward lifts the index over the blade, tucks the middle",
          PinchBend(PinchPair::IndexMiddle, 0, 1.0f) == -kPinchLiftDeg &&
              PinchBend(PinchPair::IndexMiddle, 1, 1.0f) == kPinchTuckDeg &&
              PinchBend(PinchPair::IndexMiddle, 2, 1.0f) == 0.0f && PinchBend(PinchPair::IndexMiddle, 3, 1.0f) == 0.0f);
    Check("pinch: reverse lifts the little finger, tucks the ring",
          PinchBend(PinchPair::RingLittle, 3, 1.0f) == -kPinchLiftDeg &&
              PinchBend(PinchPair::RingLittle, 2, 1.0f) == kPinchTuckDeg &&
              PinchBend(PinchPair::RingLittle, 0, 1.0f) == 0.0f && PinchBend(PinchPair::RingLittle, 1, 1.0f) == 0.0f);
    Check("pinch: eased in with the blade, never the thumb, NAN is none",
          std::fabs(PinchBend(PinchPair::IndexMiddle, 0, 0.5f) + 0.5f * kPinchLiftDeg) < 1e-4f &&
              PinchBend(PinchPair::IndexMiddle, kThumb, 1.0f) == 0.0f &&
              PinchBend(PinchPair::RingLittle, 3, NAN) == 0.0f);
    Check("interlock: never the thumb", InterlockBend(false, kThumb) == 0.0f && InterlockBend(true, kThumb) == 0.0f);
    bool apart = true;
    for (int f = 0; f < kThumb; ++f) {
        apart = apart && (InterlockBend(false, f) == 0.0f) != (InterlockBend(true, f) == 0.0f);
    }
    Check("interlock: each finger moved in exactly one hand", apart);
    // On the hilt grip, the first joints bend by it, the rest as the grip.
    for (const bool second : {false, true}) {
        Skeleton plain, locked;
        float grip[kGripCount] = {};
        grip[kRightHilt] = 1.0f;
        float extra[kFingers];
        for (int f = 0; f < kFingers; ++f) {
            extra[f] = InterlockBend(second, f);
        }
        PoseHand(plain.m.data(), 1, 0.0f, grip);
        PoseHand(locked.m.data(), 1, 0.0f, grip, 0.0f, 0.0f, false, extra);
        bool ok = true;
        for (int f = 0; f < kFingers; ++f) {
            const Finger a = plain.Get(1, f), b = locked.Get(1, f);
            ok = ok && std::fabs((b.bend[0] - a.bend[0]) * 57.29578f - extra[f]) < 0.2f &&
                 std::fabs(b.bend[1] - a.bend[1]) < 1e-3f && std::fabs(b.bend[2] - a.bend[2]) < 1e-3f;
        }
        Check(second ? "interlock: the second hand's fingers on the hilt grip"
                     : "interlock: the real hand's fingers on the hilt grip", ok);
    }
}

int main() {
    TestBend();
    TestSurface();
    TestGrip();
    TestReact();
    TestPrepare();
    TestPatch();
    TestEachOther();
    TestOpen();
    TestGripPoses();
    TestInterlock();
    TestThumb();
    TestEase();
    TestBad();
    std::printf("finger_pose: %d checks, %d failures\n", g_checks, g_failures);
    return g_failures == 0 ? 0 : 1;
}
