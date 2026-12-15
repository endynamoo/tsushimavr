// Offline checks for physical blocks (src/game/BladeBlock.h), and for enemies who guard
// (src/game/EnemyGuard.h).

#include <cmath>
#include <cstdio>
#include <initializer_list>
#include <limits>
#include <string>

#include "game/BladeBlock.h"
#include "game/DodgeCounter.h"
#include "game/PoleParry.h"
#include "game/SlowMotion.h"
#include "game/Clash.h"
#include "game/EnemyGuard.h"
#include "game/ParriesOnly.h"
#include "game/Recoil.h"
#include "game/Sides.h"
#include "xr/PadHold.h"
#include "xr/SwordButtons.h"

using namespace tsv::blade;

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

bool Near(float a, float b) { return std::fabs(a - b) < 0.05f; }

constexpr float kNan = std::numeric_limits<float>::quiet_NaN();

// The game's parry: held still is a block, however good the angle; speed makes the parry.
void TestClassifySwing() {
    (void)0;
    Check("swing: held still at a right angle is a block",
          ClassifySwing(0.0f, 0.0f, true) == Guard::Block);
    Check("swing: a quick swing is a soft parry", ClassifySwing(30.0f, 1500.0f, true) == Guard::Soft);
    Check("swing: a fast swing with both hands is perfect",
          ClassifySwing(20.0f, 3000.0f, true) == Guard::Perfect);
    Check("swing: one hand parries as well as two (2026-12-06)",
          ClassifySwing(5.0f, 9000.0f, false) == Guard::Perfect &&
              ClassifySwing(30.0f, 1500.0f, false) == Guard::Soft);
    Check("swing: 30% easier: 30% slower swings and 30% wider angles parry",
          ClassifySwing(44.0f, 1700.0f, true) == Guard::Perfect &&
              ClassifySwing(5.0f, 850.0f, true) == Guard::Soft &&
              ClassifySwing(5.0f, 830.0f, true) == Guard::Block);
    Check("swing: past 45 degrees, nothing", ClassifySwing(50.0f, 300.0f, true) == Guard::None);
    Check("swing: not a number, nothing", ClassifySwing(std::nanf(""), 300.0f, true) == Guard::None &&
                                             ClassifySwing(5.0f, std::nanf(""), true) == Guard::None);
    Check("swing: a fast swing that does not turn the blade is not perfect",
          ClassifySwing(5.0f, 9000.0f, true, kSoftSwing, kPerfectSwing, 30.0f) == Guard::Soft &&
              ClassifySwing(5.0f, 9000.0f, true, kSoftSwing, kPerfectSwing, 46.0f) ==
                  Guard::Perfect);
    {
        const float down[3] = {0.0f, 0.0f, -800.0f}, up[3] = {0.0f, 0.0f, 900.0f},
                    across[3] = {900.0f, 0.0f, 0.0f}, still[3] = {};
        Check("against: swinging up into a downward attack parries",
              Against(Guard::Perfect, up, down) == Guard::Perfect &&
                  Against(Guard::Soft, up, down) == Guard::Soft);
        Check("against: swinging down with it is a block",
              Against(Guard::Perfect, down, down) == Guard::Block);
        Check("against: across it is a block", Against(Guard::Soft, across, down) == Guard::Block);
        Check("against: an attack's way not known is a block",
              Against(Guard::Soft, up, still) == Guard::Block);
        Check("against: a block stays one, and none stays none",
              Against(Guard::Block, up, down) == Guard::Block &&
                  Against(Guard::None, up, down) == Guard::None);
    }
    Check("swing: its own speeds", ClassifySwing(5.0f, 300.0f, true, 100.0f, 400.0f) == Guard::Soft &&
                                       ClassifySwing(5.0f, 90.0f, true, 100.0f, 400.0f) == Guard::Block);
}

void TestClassify() {
    struct Case {
        float off;
        Guard two;
        Guard one;
    };
    const Case cases[] = {
        {0.0f, Guard::Perfect, Guard::Perfect}, {12.9f, Guard::Perfect, Guard::Perfect},
        {13.0f, Guard::Perfect, Guard::Perfect}, {13.1f, Guard::Soft, Guard::Soft},
        {32.5f, Guard::Soft, Guard::Soft},     {32.6f, Guard::Block, Guard::Block},
        {45.0f, Guard::Block, Guard::Block},   {45.1f, Guard::None, Guard::None},
        {90.0f, Guard::None, Guard::None},     {-1.0f, Guard::None, Guard::None},
        {kNan, Guard::None, Guard::None}};
    for (const Case& c : cases) {
        Check("classify: with both hands", Classify(c.off, true) == c.two);
        Check("classify: with one", Classify(c.off, false) == c.one);
    }
}

void TestCross() {
    // The enemy's blade comes down, 100 cm long. The player's is level, and turned.
    const float e0[3] = {0.0f, 0.0f, 200.0f}, e1[3] = {0.0f, 0.0f, 100.0f};
    for (const float turn : {0.0f, 8.0f, 20.0f, 40.0f, 60.0f, 90.0f}) {
        for (const float apart : {0.0f, 12.0f, 40.0f}) {
            const float r = turn / 57.29578f;
            const float way[3] = {std::cos(r), 0.0f, std::sin(r)};
            float p0[3], p1[3];
            for (int k = 0; k < 3; ++k) {
                const float middle = k == 1 ? apart : k == 2 ? 150.0f : 0.0f;
                p0[k] = middle - 40.0f * way[k];
                p1[k] = middle + 40.0f * way[k];
            }
            const Crossing c = Cross(e0, e1, p0, p1);
            Check("cross: how far apart", std::fabs(c.distance - apart) < 0.01f);
            Check("cross: how far from a right angle", std::fabs(c.off - turn) < 0.1f);
            const Crossing back = Cross(p1, p0, e1, e0);
            Check("cross: the same the other way round",
                  std::fabs(back.distance - c.distance) < 0.01f &&
                      std::fabs(back.off - c.off) < 0.1f);
        }
    }
    // Past an end, it is the end that counts, and not the line.
    const float p0[3] = {30.0f, 0.0f, 150.0f}, p1[3] = {110.0f, 0.0f, 150.0f};
    Check("cross: past its end", std::fabs(Cross(e0, e1, p0, p1).distance - 30.0f) < 0.01f);
    const float q0[3] = {0.0f, 0.0f, 240.0f}, q1[3] = {50.0f, 0.0f, 240.0f};
    Check("cross: past the other's end",
          std::fabs(Cross(e0, e1, q0, q1).distance - 40.0f) < 0.01f);
    // Side by side, exactly and nearly, next to each other and one after the other.
    for (const float lean : {0.0f, 0.001f}) {
        const float s0[3] = {15.0f, 0.0f, 180.0f}, s1[3] = {15.0f + lean, 0.0f, 120.0f};
        const Crossing beside = Cross(e0, e1, s0, s1);
        Check("cross: side by side",
              std::fabs(beside.distance - 15.0f) < 0.01f && beside.off > 89.0f);
        const float n0[3] = {0.0f, 0.0f, 70.0f}, n1[3] = {lean, 0.0f, 10.0f};
        Check("cross: one after the other",
              std::fabs(Cross(e0, e1, n0, n1).distance - 30.0f) < 0.01f);
    }
    // Both ends count at once.
    const float d0[3] = {30.0f, 0.0f, 60.0f}, d1[3] = {90.0f, 0.0f, 0.0f};
    const float want = std::sqrt(30.0f * 30.0f + 40.0f * 40.0f);
    Check("cross: past both ends", std::fabs(Cross(e0, e1, d0, d1).distance - want) < 0.01f);
    // Nearly all ways and places, against a search.
    float worst = 0.0f;
    for (int n = 0; n < 300; ++n) {
        const auto r = [n](int k) {
            return 60.0f * std::sin(static_cast<float>(n * 7 + k * 13) * 1.7f);
        };
        const float a0[3] = {r(0), r(1), r(2)}, a1[3] = {r(3), r(4), r(5)};
        const float b0[3] = {r(6), r(7), r(8)}, b1[3] = {r(9), r(10), r(11)};
        float least = 1.0e9f;
        for (int i = 0; i <= 100; ++i) {
            for (int j = 0; j <= 100; ++j) {
                float size = 0.0f;
                for (int k = 0; k < 3; ++k) {
                    const float apart = a0[k] + (a1[k] - a0[k]) * 0.01f * static_cast<float>(i) -
                                        b0[k] - (b1[k] - b0[k]) * 0.01f * static_cast<float>(j);
                    size += apart * apart;
                }
                least = std::fmin(least, size);
            }
        }
        least = std::sqrt(least);
        const float found = Cross(a0, a1, b0, b1).distance;
        worst = std::fmax(worst, std::fmax(found - least, least - found - 1.6f));
    }
    Check("cross: as near as a search finds", worst < 0.01f);
    const float bad[3] = {kNan, 0.0f, 0.0f};
    for (const Crossing& c : {Cross(e0, e0, p0, p1), Cross(e0, e1, p0, p0),
                              Cross(bad, e1, p0, p1), Cross(e0, e1, p0, bad)}) {
        Check("cross: no blade, or an unreadable one, is far away",
              c.distance > 1000.0f && Classify(c.off, true) == Guard::None);
    }
}

void TestRecent() {
    const auto at = [](float distance, float off) {
        Crossing c;
        c.distance = distance;
        c.off = off;
        return c;
    };
    Crossing found;
    Recent recent;
    Check("recent: nothing yet", Meet(recent, 10.0, true, &found) == Guard::None);
    recent.Add(10.00, at(60.0f, 70.0f));
    recent.Add(10.05, at(8.0f, 5.0f));
    recent.Add(10.10, at(65.0f, 30.0f));
    Check("recent: where they were nearest",
          Meet(recent, 10.12, true, &found) == Guard::Perfect && found.distance == 8.0f);
    Check("recent: one hand parries as well (2026-12-06)", Meet(recent, 10.12, false, &found) == Guard::Perfect);
    Check("recent: still", Meet(recent, 10.29, true, &found) == Guard::Perfect);
    Check("recent: not for long", Meet(recent, 10.32, true, &found) == Guard::None);
    Check("recent: what it is now counts too, and not how it was",
          (recent.Add(10.40, at(59.9f, 33.0f)), Meet(recent, 10.40, true, &found)) ==
              Guard::Block);
    recent.Add(10.80, at(60.1f, 0.0f));
    Check("recent: too far away", Meet(recent, 10.80, true, &found) == Guard::None);
    recent.Add(11.20, at(1.0f, 60.0f));
    Check("recent: side by side", Meet(recent, 11.20, true, &found) == Guard::None);
    Check("recent: not what comes later", Meet(recent, 11.10, true, &found) == Guard::None);
    Recent later;
    later.Add(11.20, at(1.0f, 0.0f));
    Check("recent: nor when it would be a parry",
          Meet(later, 11.10, true, &found) == Guard::None &&
              Meet(later, 11.20, true, &found) == Guard::Perfect);
    recent.Add(2.0, at(50.0f, 0.0f));
    recent.Add(2.1, at(3.0f, 20.0f));
    Check("recent: time went back", Meet(recent, 2.1, true, &found) == Guard::Soft);
    Check("recent: and what was before it is gone",
          Meet(recent, 11.20, true, &found) == Guard::None && found.distance > 1000.0f);
    recent.Add(2.2, at(kNan, 0.0f));
    recent.Add(2.2, at(1.0f, kNan));
    recent.Add(std::numeric_limits<double>::quiet_NaN(), at(0.0f, 0.0f));
    Check("recent: unreadable ones are left out",
          Meet(recent, 2.2, true, &found) == Guard::Soft && found.distance == 3.0f);
    Recent many;
    for (int i = 0; i < 500; ++i) {
        many.Add(20.0 + i / 240.0, at(i == 450 ? 2.0f : 80.0f, 0.0f));
    }
    Check("recent: at a high frame rate",
          Meet(many, 20.0 + 499 / 240.0, true, &found) == Guard::Perfect &&
              found.distance == 2.0f);
    many.Clear();
    Check("recent: cleared", Meet(many, 22.0, true, &found) == Guard::None);
}

void TestOffMove() {
    const float hilt[3] = {10.0f, 20.0f, 30.0f};
    for (const float turn : {0.0f, 9.0f, 30.0f, 60.0f, 90.0f}) {
        const float r = turn / 57.29578f;
        const float tip[3] = {10.0f + 80.0f * std::sin(r), 20.0f + 80.0f * std::cos(r), 30.0f};
        for (const float speed : {150.0f, -4000.0f}) {
            const float move[3] = {speed, 0.0f, 0.0f};
            Check("move: how far from a right angle, either way and however fast",
                  std::fabs(OffMove(move, hilt, tip) - turn) < 0.1f);
        }
    }
    const float none[3] = {}, bad[3] = {kNan, 1.0f, 0.0f}, move[3] = {500.0f, 0.0f, 0.0f};
    Check("move: none, or an unreadable one, is never a block",
          OffMove(none, hilt, move) == 90.0f && OffMove(bad, hilt, move) == 90.0f &&
              OffMove(move, hilt, hilt) == 90.0f && OffMove(move, bad, hilt) == 90.0f);
}

// An enemy's blade points at Jin (along -X), and comes down, as an overhead cut does.
void TestAttack() {
    const float way[3] = {-1.0f, 0.0f, 0.0f};
    float v[3];
    for (const float rate : {72.0f, 90.0f, 240.0f}) {
        for (const int images : {1, 2}) {  // both images of a pair can have the same place
            Motion motion;
            Check("attack: not known at first", !motion.At(0.0f, v));
            float hilt[3] = {100.0f, 0.0f, 250.0f}, tip[3] = {0.0f, 0.0f, 250.0f};
            for (int i = 0; i < 24; ++i) {
                const double time = 5.0 + i / static_cast<double>(rate);
                const float z = 250.0f - 2000.0f * static_cast<float>(i / images * images) / rate;
                hilt[2] = tip[2] = z;
                motion.Add(time, hilt, way);
                if (i == 0) {
                    Check("attack: nor from one place", !motion.At(50.0f, v));
                }
            }
            Check("attack: how it moves", motion.At(50.0f, v) && v[2] < -1000.0f &&
                                              v[2] > -3500.0f && std::fabs(v[0]) < 1.0f);
            // Blades across it, from side to side, at the enemy's, and straight up.
            struct Case {
                float way[3];
                float off;
                float blades;
            };
            const Case cases[] = {{{0, 1, 0}, 0.0f, 0.0f},
                                  {{1, 0, 0}, 0.0f, 90.0f},
                                  {{0, 0, 1}, 90.0f, 0.0f},
                                  {{0, 0.7071f, 0.7071f}, 45.0f, 0.0f}};
            for (const Case& c : cases) {
                float b0[3], b1[3];
                for (int k = 0; k < 3; ++k) {
                    const float middle = k == 0 ? 50.0f : k == 2 ? hilt[2] - 10.0f : 0.0f;
                    b0[k] = middle - 40.0f * c.way[k];
                    b1[k] = middle + 40.0f * c.way[k];
                }
                const Crossing x = Cross(motion, hilt, tip, b0, b1);
                Check("attack: against the way it moves", std::fabs(x.off - c.off) < 0.2f);
                Check("attack: and the blades are kept too", std::fabs(x.blades - c.blades) < 0.2f);
            }
        }
    }
    // It turns round its hilt: each place along it moves its own way.
    Motion turns;
    for (int i = 0; i < 6; ++i) {
        const float angle = 0.1f * static_cast<float>(i - 5);
        const float hilt[3] = {}, point[3] = {std::cos(angle), std::sin(angle), 0.0f};
        turns.Add(1.0 + i * 0.01, hilt, point);
    }
    float tip[3], middle[3], still[3];
    Check("attack: more at the tip, and nothing at the hilt",
          turns.At(100.0f, tip) && turns.At(50.0f, middle) && turns.At(0.0f, still) &&
              std::fabs(tip[1] - 2.0f * middle[1]) < 1.0f && tip[1] > 850.0f &&
              tip[1] < 1050.0f && std::fabs(still[1]) < 0.01f);
    const float h[3] = {}, t[3] = {100.0f, 0.0f, 0.0f};
    const float low[3] = {98.0f, 0.0f, -40.0f}, high[3] = {98.0f, 0.0f, 40.0f};
    const float aside[3] = {98.0f, -40.0f, 3.0f}, over[3] = {98.0f, 40.0f, 3.0f};
    Check("attack: where on it they are nearest",
          std::fabs(Cross(turns, h, t, low, high).along - 0.98f) < 0.01f);
    Check("attack: upright meets a cut from the side, and level does not",
          Cross(turns, h, t, low, high).off < 5.0f && Cross(turns, h, t, aside, over).off > 70.0f);
    // Too slow, and with nothing known yet, it is the angle between the blades.
    for (const float speed : {95.0f, 105.0f}) {
        Motion slow;
        float hilt[3] = {100.0f, 0.0f, 0.0f}, end[3] = {};
        for (int i = 0; i < 6; ++i) {
            hilt[2] = end[2] = -speed * 0.01f * static_cast<float>(i);
            slow.Add(1.0 + i * 0.01, hilt, way);
        }
        const float b0[3] = {50.0f, 0.0f, hilt[2] - 60.0f}, b1[3] = {50.0f, 0.0f, hilt[2] - 5.0f};
        const Crossing x = Cross(slow, hilt, end, b0, b1);
        Check("attack: below 100 cm/s, it is between the blades",
              std::fabs(x.off - (speed < 100.0f ? 0.0f : 90.0f)) < 0.5f);
        Check("attack: and with no motion",
              std::fabs(Cross(Motion(), hilt, end, b0, b1).off) < 0.5f);
    }
    // Old places, time that goes back, and unreadable ones do not count.
    const float a[3] = {0.0f, 0.0f, 100.0f}, b[3] = {0.0f, 0.0f, 80.0f}, bad[3] = {kNan, 0, 0};
    Motion old;
    old.Add(1.0, a, way);
    old.Add(1.06, b, way);
    Check("attack: not from an old place", !old.At(0.0f, v));
    old.Add(1.065, b, way);
    Check("attack: nor from one that is too new", !old.At(0.0f, v) && v[2] == 0.0f);
    old.Add(1.08, a, way);
    Check("attack: 20 cm in 0.02 s", old.At(0.0f, v) && std::fabs(v[2] - 1000.0f) < 1.0f);
    old.Add(1.09, bad, way);
    old.Add(std::numeric_limits<double>::quiet_NaN(), b, way);
    Check("attack: unreadable ones are left out",
          old.At(0.0f, v) && std::fabs(v[2] - 1000.0f) < 1.0f);
    old.Add(0.5, b, way);
    Check("attack: not when time goes back", !old.At(0.0f, v));
    old.Add(0.52, a, way);
    Check("attack: and then it starts again", old.At(0.0f, v) && std::fabs(v[2] - 1000.0f) < 1.0f);
    Check("attack: no blade is still far away",
          Cross(turns, h, h, low, high).distance > 1000.0f &&
              Cross(turns, h, t, bad, high).distance > 1000.0f);
}

// A wrong angle where they are nearest, and a right one just before: a block, not a parry.
void TestBest() {
    const auto at = [](float distance, float off) {
        Crossing c;
        c.distance = distance;
        c.off = off;
        return c;
    };
    Crossing found;
    Recent recent;
    recent.Add(5.00, at(30.0f, 4.0f));
    recent.Add(5.05, at(20.0f, 30.0f));
    recent.Add(5.10, at(8.0f, 50.0f));
    Check("best: a block, also with both hands",
          Meet(recent, 5.12, true, &found) == Guard::Block && found.off == 4.0f &&
              found.distance == 30.0f);
    Check("best: only while it is recent", Meet(recent, 5.28, true, &found) == Guard::Block &&
                                               found.off == 30.0f);
    Check("best: and then not", Meet(recent, 5.31, true, &found) == Guard::None &&
                                    found.off == 50.0f && found.distance == 8.0f);
    Recent away;
    away.Add(5.00, at(60.1f, 4.0f));
    away.Add(5.10, at(8.0f, 50.0f));
    Check("best: not from too far away", Meet(away, 5.12, true, &found) == Guard::None);
    Recent parry;
    parry.Add(5.00, at(30.0f, 4.0f));
    parry.Add(5.10, at(8.0f, 20.0f));
    Check("best: a good nearest one is not made better",
          Meet(parry, 5.12, true, &found) == Guard::Soft && found.off == 20.0f);
    Check("best: nor one that comes later", Meet(recent, 5.04, true, &found) == Guard::Perfect &&
                                                found.off == 4.0f);
    // Where they met, and how the enemy's blade moved there.
    const float e0[3] = {0, 0, 200}, e1[3] = {0, 0, 100};
    const float p0[3] = {-40, 12, 150}, p1[3] = {40, 12, 150};
    const Crossing c = Cross(e0, e1, p0, p1);
    Check("best: where they met", std::fabs(c.at[0]) < 0.01f && std::fabs(c.at[1] - 6.0f) < 0.01f &&
                                      std::fabs(c.at[2] - 150.0f) < 0.01f);
    Motion motion;
    const float way[3] = {0, 0, -1};
    for (int i = 0; i < 6; ++i) {
        const float hilt[3] = {0.0f, 8.0f * static_cast<float>(i - 5), 200.0f};
        motion.Add(1.0 + i * 0.01, hilt, way);
    }
    const Crossing moving = Cross(motion, e0, e1, p0, p1);
    Check("best: and how it moved", std::fabs(moving.move[1] - 800.0f) < 2.0f &&
                                        std::fabs(moving.move[0]) < 1.0f && c.move[1] == 0.0f);
}

void TestRecoil() {
    using namespace tsv::recoil;
    // The old push (without recoil.txt), by its angle alone.
    const auto old = [](float angle) {
        Kick kick;
        kick.angle = angle;
        kick.spring = kSpring;
        kick.damping = kDamping;
        return kick;
    };
    const float degree = 0.01745329f;
    Check("push: stronger for a worse block",
          std::fabs(AngleFor(Guard::Block, false) - 18 * degree) < 1e-5f &&
              std::fabs(AngleFor(Guard::Soft, false) - 12 * degree) < 1e-5f &&
              std::fabs(AngleFor(Guard::Perfect, false) - 5 * degree) < 1e-5f &&
              AngleFor(Guard::None, false) == 0.0f);
    Check("push: less with both hands",
          std::fabs(AngleFor(Guard::Block, true) - 10.8f * degree) < 1e-5f);
    const float way[3] = {0, 0, 1}, move[3] = {2500, 0, 0};
    float turn[3];
    for (const float rate : {72.0f, 90.0f, 240.0f}) {
        for (const float angle : {5 * degree, 18 * degree}) {
            Recoil r;
            Check("push: none at first", !r.Update(1.0f / rate, turn) && turn[0] == 0.0f);
            Check("push: can be", r.Push(way, move, old(angle)));
            float most = 0.0f, back = 0.0f, when = 0.0f;
            bool ended = false;
            for (int i = 1; i <= static_cast<int>(1.5f * rate); ++i) {
                ended = !r.Update(1.0f / rate, turn);
                float blade[3] = {0, 0, 1};
                tsv::nativeweight::Turn(turn, blade);
                const float lean = std::atan2(blade[0], blade[2]);  // the way it was pushed
                if (lean > most) {
                    most = lean;
                    when = static_cast<float>(i) / rate;
                }
                back = std::fmin(back, lean);
                Check("push: only that way", std::fabs(blade[1]) < 1e-5f);
            }
            Check("push: as far as it should", std::fabs(most - angle) < 0.06f * angle);
            Check("push: soon", when > 0.02f && when < 0.09f);
            Check("push: hardly past the middle on its way back", back > -0.04f * angle);
            Check("push: and then it is over", ended && turn[0] == 0.0f && turn[1] == 0.0f);
        }
    }
    Recoil many;
    float most = 0.0f;
    for (int i = 0; i < 60; ++i) {
        many.Push(way, move, old(18 * degree));
        many.Update(1.0f / 90.0f, turn);
        most = std::fmax(most, std::sqrt(tsv::nativeweight::Dot(turn, turn)));
    }
    Check("push: many of them have an end", most <= kMost + 1e-4f && most > 0.9f * kMost);
    int until = 0;
    while (many.Update(1.0f / 90.0f, turn) && until < 200) {
        ++until;
    }
    Check("push: also those come back", until > 10 && until < 100);
    Recoil r;
    const float none[3] = {}, along[3] = {0, 0, -900}, nearly[3] = {20, 0, -900};
    const float bad[3] = {kNan, 0, 1};
    Check("push: not along the blade, or by nothing",
          !r.Push(way, along, old(0.2f)) && !r.Push(way, nearly, old(0.2f)) &&
              !r.Push(way, none, old(0.2f)) && !r.Push(none, move, old(0.2f)));
    Check("push: nor by something unreadable, or too far",
          !r.Push(way, bad, old(0.2f)) && !r.Push(bad, move, old(0.2f)) &&
              !r.Push(way, move, old(kNan)) && !r.Push(way, move, old(0.0f)) &&
              !r.Push(way, move, old(3.0f)));
    Check("push: so nothing moved", !r.Update(0.01f, turn));
    r.Push(way, move, old(0.2f));
    r.Update(0.02f, turn);
    Check("push: a gap ends it", !r.Update(2.0f, turn) && !r.Update(0.01f, turn));
    r.Push(way, move, old(0.2f));
    Check("push: and so does an unreadable time", !r.Update(kNan, turn) && !r.Update(0.01f, turn));

    // The grip stays where the hand is, and the sword stays a sword.
    float sword[16] = {0, 1, 0, 0, 0, 0, 1, 0, 1, 0, 0, 0, 40, -70, 130, 1};
    const float before[16] = {0, 1, 0, 0, 0, 0, 1, 0, 1, 0, 0, 0, 40, -70, 130, 1};
    const float grip[3] = {0, 0, -14}, tip[3] = {0, 0, 85};
    float held[3], now[3], tipWas[3], tipNow[3];
    tsv::nativedraw::ToModel(grip, before, held);
    tsv::nativedraw::ToModel(tip, before, tipWas);
    const float kick[3] = {0, 0, 0.3f};
    Apply(kick, -14.0f, sword);
    tsv::nativedraw::ToModel(grip, sword, now);
    tsv::nativedraw::ToModel(tip, sword, tipNow);
    float moved = 0.0f, gripMoved = 0.0f;
    for (int k = 0; k < 3; ++k) {
        moved += (tipNow[k] - tipWas[k]) * (tipNow[k] - tipWas[k]);
        gripMoved += std::fabs(now[k] - held[k]);
    }
    Check("push: the grip stays in the hand", gripMoved < 0.001f);
    Check("push: the tip moves as far as it should",
          std::fabs(std::sqrt(moved) - 2.0f * 99.0f * std::sin(0.15f)) < 0.01f);
    Check("push: it stays a sword", tsv::nativesword::Rigid(sword));
}

void TestClash() {
    using namespace tsv::clash;
    const Guard all[3] = {Guard::Block, Guard::Soft, Guard::Perfect};
    float lastLong = 0.0f, lastSum = 0.0f;
    for (const Guard guard : all) {
        Check("clash: a hard hit at once, at full strength",
              Strength(0.0f, guard) == 1.0f && Strength(0.019f, guard) == 1.0f);
        Check("clash: and then weaker", Strength(0.021f, guard) < 0.9f &&
                                             Strength(0.021f, guard) > 0.4f);
        float sum = 0.0f, longest = 0.0f, most = 0.0f, before = 1.0f;
        int rises = 0;
        bool rising = false;
        for (float age = 0.0f; age < 1.0f; age += 0.001f) {
            const float now = Strength(age, guard);
            Check("clash: from 0 to 1", now >= 0.0f && now <= 1.0f);
            sum += now * 0.001f;
            longest = now > 0.0f ? age : longest;
            most = age > 0.1f ? std::fmax(most, now) : most;
            if (now > before && !rising) {
                ++rises;
            }
            rising = now > before;
            before = now;
        }
        Check("clash: it rings, and beats more than once", rises >= 2);
        Check("clash: it fades", most < 0.5f);
        Check("clash: longer for a better one", longest > lastLong + 0.05f &&
                                                    sum > 1.3f * lastSum);
        lastLong = longest;
        lastSum = sum;
        // Each beat is strongest again after 1/18 s, by how much it has faded.
        const Ring ring = RingFor(guard);
        const float beat = 1.0f / kBeat;
        Check("clash: how it fades",
              std::fabs(Strength(kHit + beat, guard) - ring.strength * std::exp(-beat / ring.fade)) <
                  0.001f);
        Check("clash: weaker between two beats",
              std::fabs(Strength(kHit + 0.5f * beat, guard) -
                        (1.0f - kDepth) * ring.strength * std::exp(-0.5f * beat / ring.fade)) <
                  0.001f);
        // At the controllers' 90 updates a second, some land on and some between the beats.
        float high = 0.0f, low = 1.0f;
        for (int i = 2; i < 8; ++i) {
            const float now = Strength(static_cast<float>(i) / 90.0f, guard) *
                              std::exp((static_cast<float>(i) / 90.0f - kHit) / ring.fade);
            high = std::fmax(high, now);
            low = std::fmin(low, now);
        }
        Check("clash: the beat can be felt", high > 2.0f * low);
    }
    Check("clash: a perfect one lasts 0.4 to 0.6 s", lastLong > 0.4f && lastLong < 0.6f);
    Check("clash: nothing without a block, before it, or at an unreadable time",
          Strength(0.0f, Guard::None) == 0.0f && Strength(-0.01f, Guard::Perfect) == 0.0f &&
              Strength(kNan, Guard::Perfect) == 0.0f && Strength(5.0f, Guard::Perfect) == 0.0f);
}

void TestCover() {
    Cover cover;
    Check("cover: not before an attack was met", !cover.Covers(0.0) && !cover.Covers(5.0) &&
                                                     !cover.Clashes(0.0));
    cover.Set(5.0);
    Check("cover: the rest of the attack",
          cover.Covers(5.0) && cover.Covers(5.16) && cover.Covers(5.199));
    Check("cover: not the next one", !cover.Covers(5.21) && !cover.Covers(5.48));
    Check("cover: not if time goes back", !cover.Covers(4.99) && !cover.Clashes(4.99));
    Check("cover: the attacker is not hit for longer",
          cover.Clashes(5.0) && cover.Clashes(5.399) && !cover.Clashes(5.41));
    cover.Set(6.0);
    Check("cover: the next one that is met", cover.Covers(6.1) && !cover.Covers(5.1));
    cover.Set(std::numeric_limits<double>::quiet_NaN());
    Check("cover: not at an unreadable time", !cover.Covers(6.1) && !cover.Clashes(6.1));
}

// Bout 227: an attack the mod met stays the mod's until its window shuts; a dodge after LB
// ends the game's guard.
void TestMetHolds() {
    Check("met: held right after the meeting", MetAttackHolds(0.0, false) &&
                                                   MetAttackHolds(0.06, false));
    Check("met: held through kCover even if the window reads shut", MetAttackHolds(0.15, true));
    Check("met: held while the window stays open (the 60 ms LB of bout 227)",
          MetAttackHolds(0.3, false) && MetAttackHolds(1.4, false));
    Check("met: not after the window shut", !MetAttackHolds(0.3, true));
    Check("met: never past kMetHolds", !MetAttackHolds(1.6, false));
    Check("met: nothing for no meeting or a bad time",
          !MetAttackHolds(-0.1, false) && !MetAttackHolds(std::nan(""), false));
    Check("dodge: a block held after B does not count",
          !PressCounts(Guard::Block, 1.3, true, true) && PressCounts(Guard::Block, 1.3, true, false));
    Check("dodge: nor a parry", !PressCounts(Guard::Soft, 0.2, true, true));
}

// Bout 227: a still blade across a thrust's line is a parry; a small flick into the shaft a
// perfect one; along with the thrust only a block.
void TestPoleParry() {
    const PoleParry p;
    const float still[3] = {0.0f, 0.0f, 0.0f};
    const float thrust[3] = {0.0f, 700.0f, 0.0f};    // along the shaft, toward Jin
    const float across[3] = {500.0f, 0.0f, 0.0f};    // a flick across the shaft
    const float along[3] = {0.0f, 500.0f, 0.0f};     // the blade going with the thrust
    Check("pole: a still guard across the line is a soft parry",
          ClassifyPoleThrust(30.0f, 0.0f, 0.0f, still, thrust, p) == Guard::Soft &&
              ClassifyPoleThrust(44.0f, 50.0f, 2.0f, still, thrust, p) == Guard::Soft);
    Check("pole: a small flick into the shaft is a perfect parry",
          ClassifyPoleThrust(20.0f, 480.0f, 10.0f, across, thrust, p) == Guard::Perfect);
    Check("pole: the same flick for a sword's grade is only a block",
          ClassifySwing(20.0f, 480.0f, false, kSoftSwing, kPerfectSwing, 10.0f) == Guard::Block);
    Check("pole: a flick along with the thrust is no perfect parry",
          ClassifyPoleThrust(20.0f, 480.0f, 10.0f, along, thrust, p) == Guard::Soft);
    Check("pole: wider than a sword's 45 degrees still meets it",
          ClassifyPoleThrust(48.0f, 0.0f, 0.0f, still, thrust, p) == Guard::Block &&
              ClassifyPoleThrust(55.0f, 0.0f, 0.0f, still, thrust, p) == Guard::None);
    Check("pole: not a number meets nothing",
          ClassifyPoleThrust(kNan, 0.0f, 0.0f, still, thrust, p) == Guard::None);
    PoleParry off = ParsePoleParry("still 0\n");
    Check("pole: still 0 makes a still guard a block",
          ClassifyPoleThrust(30.0f, 0.0f, 0.0f, still, thrust, off) == Guard::Block);
    Check("pole: a swing into it is still soft with still 0",
          ClassifyPoleThrust(30.0f, 600.0f, 2.0f, across, thrust, off) == Guard::Soft);
    Check("pole: LB at contact for a parry, early for a block",
          Near(PoleLead(Guard::Soft, p, 1.2f), 0.20f) && Near(PoleLead(Guard::Perfect, p, 1.2f), 0.12f) &&
              Near(PoleLead(Guard::Block, p, 1.2f), 1.2f));
    const PoleParry read = ParsePoleParry(
        "# poles\nacross = 40\nPERFECT_SWING: 300\nperfect_turn 5\nreach 1.5\nsoft_lead 0.15\n"
        "perfect_lead 0.08\nblock_off 99\nbogus 3\n");
    Check("pole: the file's numbers", Near(read.across, 40.0f) && Near(read.perfectSwing, 300.0f) &&
                                          Near(read.perfectTurn, 5.0f) && Near(read.reach, 1.5f) &&
                                          Near(read.softLead, 0.15f) &&
                                          Near(read.perfectLead, 0.08f) && Near(read.blockOff, 70.0f));
    const PoleParry empty = ParsePoleParry("");
    Check("pole: no file, the defaults", SamePoleParry(empty, p) && Near(p.reach, 1.30f) &&
                                             p.reach > kPoleReach);
    Check("pole: thrust timing by the wider reach",
          ThrustTiming(75.0f, 0.2f, 1.30f) && !ThrustTiming(75.0f, 0.2f));
}

// Bout 227: after a perfect dodge a swing at an enemy 2 to 4 m away asks the dash strike.
void TestDodgeCounter() {
    using namespace tsv::dodgecounter;
    const Config c;
    Check("dodge counter: on, 600 cm/s, 5 m, 70 deg by default",
          c.on && c.speed == 600.0f && c.reach == 500.0f && c.cone == 70.0f && !c.slashKey);
    Check("dodge counter: asks in a dodge's window with a real swing",
          Gate(c, true, true, false, false, 700.0f) == Why::Ask);
    Check("dodge counter: not without the window", Gate(c, false, true, false, false, 900.0f) ==
                                                       Why::NoWindow);
    Check("dodge counter: not after a perfect parry", Gate(c, true, false, false, false, 900.0f) ==
                                                          Why::NotDodge);
    Check("dodge counter: once a swing", Gate(c, true, true, true, false, 900.0f) == Why::Asked);
    Check("dodge counter: not while a move plays", Gate(c, true, true, false, true, 900.0f) ==
                                                       Why::Moving);
    Check("dodge counter: a slow swing waits", Gate(c, true, true, false, false, 300.0f) == Why::Slow &&
                                                   Gate(c, true, true, false, false, kNan) == Why::Slow);
    Check("dodge counter: off", Gate(Parse("off"), true, true, false, false, 900.0f) == Why::Off);
    // Bout 227's: 2.6 m ahead, and one 3.1 m off to the side.
    const Foe foes[3] = {{258.0f, 30.0f}, {0.0f, 310.0f}, {700.0f, 0.0f}};
    float apart = 0.0f, off = 0.0f;
    Check("dodge counter: the one in front within 5 m", Pick(foes, 3, true, 0.0f, 500.0f, 70.0f,
                                                             &apart, &off) == 0 &&
                                                            Near(apart, 259.7f) && off < 10.0f);
    Check("dodge counter: 90 deg off is outside a 70 deg cone",
          Pick(foes + 1, 1, true, 0.0f, 500.0f, 70.0f) == -1 &&
              Pick(foes + 1, 1, true, 0.0f, 500.0f, 95.0f) == 0);
    Check("dodge counter: 7 m is out of reach", Pick(foes + 2, 1, true, 0.0f, 500.0f, 70.0f) == -1);
    Check("dodge counter: no view known, the nearest", Pick(foes, 3, false, 0.0f, 500.0f, 70.0f) == 0);
    const Config set = Parse("speed 400 reach 450 cone 90 thrust_key 0x9D0BD26E2ABECFEF slash_key zz");
    Check("dodge counter: the file's numbers", set.speed == 400.0f && set.reach == 450.0f &&
                                                   set.cone == 90.0f &&
                                                   set.thrustKey == 0x9D0BD26E2ABECFEFull &&
                                                   set.slashKey == 0);
    Check("dodge counter: clamped", Parse("speed 1").speed == 100.0f && Parse("reach 5000").reach == 1000.0f);
    char text[400];
    Check("dodge counter: described", Describe(c, text, sizeof(text)) > 0 && Describe(Parse("off"), text, sizeof(text)) > 0);
}

void TestGuardTypes() {
    using namespace tsv::enemyguard;
    const int shields[] = {17, 18, 56};
    const int weapons[] = {7, 8, 9, 15, 16, 33, 44, 45, 46, 47, 48, 49, 50, 53, 54, 59};  // WeaponTypes.h
    for (int type = -2; type <= 80; ++type) {
        bool shield = false, weapon = false;
        for (const int t : shields) {
            shield |= t == type;
        }
        for (const int t : weapons) {
            weapon |= t == type;
        }
        Check("guard: which are shields", IsShield(type) == shield);
        Check("guard: which are weapons", IsWeapon(type) == weapon);
    }
}

// A guard stops only what comes from in front of him.
void TestGuardFront() {
    using namespace tsv::enemyguard;
    const float forward[3] = {1.0f, 0.0f, 0.0f};  // he faces +X
    const float place[3] = {100.0f, 50.0f, 0.0f};
    const float ahead[3] = {200.0f, 50.0f, 150.0f};
    const float side[3] = {100.0f, 150.0f, 150.0f};
    const float wide[3] = {90.0f, 150.0f, 150.0f};    // 96 degrees
    const float behind[3] = {0.0f, 50.0f, 150.0f};
    const float back[3] = {50.0f, 100.0f, 150.0f};    // 135 degrees
    Check("front: straight ahead", FromFront(forward, place, ahead));
    Check("front: from the side", FromFront(forward, place, side));
    Check("front: a little past it", FromFront(forward, place, wide));
    Check("front: not from behind", !FromFront(forward, place, behind));
    Check("front: nor behind a shoulder", !FromFront(forward, place, back));
    Check("front: height does not matter",
          FromFront(forward, place, ahead) && !FromFront(forward, place, behind));
    const float up[3] = {0.0f, 0.0f, 1.0f};
    const float nan3[3] = {kNan, 0.0f, 0.0f};
    Check("front: no facing, as before", FromFront(up, place, behind) &&
                                             FromFront(nan3, place, behind));
    Check("front: on top of him, as before", FromFront(forward, place, place));
    Check("front: a narrower one", !FromFront(forward, place, side, 60.0f));
}

void TestGuardCutWords() {
    using tsv::enemyguard::Parse;
    namespace enemyguard = tsv::enemyguard;
    Check("guard cut: empty is the default", Parse("").cut == enemyguard::kCutDefault);
    Check("guard cut: default 0 (every swing, as before)", enemyguard::kCutDefault == 0.0f);
    Check("guard cut: cut 1.3", Parse("cut 1.3\n").cut == 1.3f);
    Check("guard cut: cut 0 (every swing)", Parse("cut 0").cut == 0.0f);
    Check("guard cut: out of range kept", Parse("cut 9").cut == enemyguard::kCutDefault &&
                                              Parse("cut -1").cut == enemyguard::kCutDefault);
    Check("guard cut: not a number kept", Parse("cut hard").cut == enemyguard::kCutDefault);
    Check("guard cut: CRLF and case", Parse("CUT 0.8\r\n").cut == 0.8f);
    // The guard rework (`ai`, 2026-12-15).
    Check("ai: off without the word", !Parse("").ai && !Parse("cut 1").ai);
    Check("ai: the word, a firm swing cuts", Parse("ai\n").ai && Parse("ai\n").cut == enemyguard::kAiCutDefault);
    Check("ai: its cut can be set", Parse("ai\ncut 1.4").cut == 1.4f && Parse("cut 0 ai").cut == 0.0f &&
                                        Parse("AI\r\n").ai);
    using enemyguard::AiUp;
    using enemyguard::AiVerdict;
    using enemyguard::DecideAi;
    Check("ai up: open now", AiUp(1, ~0ull));
    Check("ai up: a closed frame just after", AiUp(0, 100) && AiUp(2, enemyguard::kAiHoldMs));
    Check("ai up: closed longer: down", !AiUp(0, enemyguard::kAiHoldMs + 1) && !AiUp(0, ~0ull));
    Check("ai up: unknown: down", !AiUp(-1, 0));
    Check("ai: his raised guard stops a soft swing", DecideAi(true, true, true, false) == AiVerdict::Stopped);
    Check("ai: a firm swing cuts through", DecideAi(true, true, true, true) == AiVerdict::CutThrough);
    Check("ai: his weapon outside a guard stops nothing", DecideAi(true, true, false, false) == AiVerdict::GuardDown);
    Check("ai: a blade past his guard lands", DecideAi(true, false, true, false) == AiVerdict::Lands);
    Check("ai: he cannot guard: lands", DecideAi(false, true, true, false) == AiVerdict::Lands);
}

void TestGuardEnds() {
    using namespace tsv::enemyguard;
    // Its Z points along world X, and it is at 10, 20, 130.
    const float m[16] = {0, 1, 0, 0, 0, 0, 1, 0, 1, 0, 0, 0, 10, 20, 130, 1};
    float a[3], b[3];
    Check("guard: a halberd's ends", Ends(m, -115.0f, 139.6f, a, b));
    // Only 80 cm each way from its place (the hands) guards.
    Check("guard: its low end, near the hands", Near(a[0], -70.0f) && Near(a[1], 20.0f) &&
                                                     Near(a[2], 130.0f));
    Check("guard: its high end, near the hands", Near(b[0], 90.0f) && Near(b[1], 20.0f) &&
                                                      Near(b[2], 130.0f));
    Check("guard: a pole held at one end still guards near the hands",
          Ends(m, 0.0f, 255.0f, a, b) && Near(a[0], 10.0f) && Near(b[0], 90.0f));
    Check("guard: a saber's ends", Ends(m, -14.2f, 76.7f, a, b) && Near(a[0], -4.2f) &&
                                       Near(b[0], 86.7f));
    Check("guard: no box, as a sheath has", !Ends(m, 0.0f, 0.0f, a, b));
    Check("guard: a box the wrong way round", !Ends(m, 50.0f, -50.0f, a, b));
    Check("guard: 30 cm is enough", Ends(m, 0.0f, 30.0f, a, b) && !Ends(m, 0.0f, 29.9f, a, b));
    Check("guard: 400 cm is the most",
          Ends(m, -200.0f, 200.0f, a, b) && !Ends(m, -200.0f, 200.1f, a, b));
    Check("guard: a box that is not a number", !Ends(m, kNan, 50.0f, a, b));
    for (const float size : {0.4f, 2.1f, kNan}) {
        float bad[16];
        for (int i = 0; i < 16; ++i) {
            bad[i] = m[i];
        }
        bad[8] = size;
        Check("guard: not a matrix", !Ends(bad, -14.2f, 76.7f, a, b));
    }
    for (const int at : {12, 13, 14}) {
        float bad[16];
        for (int i = 0; i < 16; ++i) {
            bad[i] = m[i];
        }
        bad[at] = kNan;
        Check("guard: no place", !Ends(bad, -14.2f, 76.7f, a, b));
    }
}

void TestGuards() {
    using namespace tsv::enemyguard;
    // The player's blade points along X, from the hilt to where it would hit. The weapon is
    // in front of the target, and `off` degrees from a right angle to the cut.
    const float hilt[3] = {0.0f, 0.0f, 130.0f}, at[3] = {120.0f, 0.0f, 130.0f};
    const float down[3] = {0.0f, 0.0f, -900.0f};
    tsv::blade::Crossing out;
    const auto weapon = [&](float off, float apart, float x, const float move[3]) {
        const float r = off / 57.29578f;
        const float way[3] = {0.0f, std::cos(r), std::sin(r)};
        float a[3], b[3];
        for (int k = 0; k < 3; ++k) {
            const float middle = k == 0 ? x : k == 2 ? 130.0f : 0.0f;
            a[k] = middle - 45.0f * way[k];
            b[k] = middle + 45.0f * way[k];
        }
        for (float* end : {a, b}) {
            end[0] += apart;
        }
        return Guards(a, b, hilt, at, move, &out);
    };
    Check("guard: level, against a cut from above", weapon(0.0f, 0.0f, 80.0f, down));
    Check("guard: where they cross", Near(out.distance, 0.0f) && Near(out.at[0], 80.0f) &&
                                         Near(out.at[1], 0.0f) && Near(out.at[2], 130.0f));
    Check("guard: 44 degrees", weapon(44.0f, 0.0f, 80.0f, down) && Near(out.off, 44.0f));
    Check("guard: -44 degrees", weapon(-44.0f, 0.0f, 80.0f, down) && Near(out.off, 44.0f));
    Check("guard: not 46 degrees", !weapon(46.0f, 0.0f, 80.0f, down) && Near(out.off, 46.0f));
    Check("guard: not along the cut", !weapon(90.0f, 0.0f, 80.0f, down));
    // Past the place that is hit: as far behind the target as this.
    Check("guard: 24.9 cm away", weapon(0.0f, 24.9f, 120.0f, down) && Near(out.distance, 24.9f));
    Check("guard: not 25.1 cm away", !weapon(0.0f, 25.1f, 120.0f, down));
    Check("guard: not behind the player's hand", !weapon(0.0f, -30.0f, 0.0f, down));
    const float across[3] = {0.0f, 900.0f, 0.0f};
    Check("guard: an upright one, against a cut from the side",
          weapon(90.0f, 0.0f, 80.0f, across));
    Check("guard: a level one does not stop that", !weapon(0.0f, 0.0f, 80.0f, across));
    const float thrust[3] = {900.0f, 0.0f, 0.0f};
    Check("guard: either stops a thrust", weapon(0.0f, 0.0f, 80.0f, thrust) &&
                                              weapon(90.0f, 0.0f, 80.0f, thrust));
    const float still[3] = {}, bad[3] = {kNan, 0.0f, 0.0f};
    Check("guard: no move", !weapon(0.0f, 0.0f, 80.0f, still));
    Check("guard: a move that is not a number", !weapon(0.0f, 0.0f, 80.0f, bad));
    // A halberd's end far from its middle.
    const float a[3] = {90.0f, -230.0f, 130.0f}, b[3] = {90.0f, 20.0f, 130.0f};
    Check("guard: the end of a long one", Guards(a, b, hilt, at, down, &out));
    Check("guard: no length of its own", !Guards(a, a, hilt, at, down, &out));
    Check("guard: no blade", !Guards(a, b, hilt, hilt, down, &out));
}

void TestGuardNext() {
    using namespace tsv::enemyguard;
    const float from[3] = {10.0f, 0.0f, 100.0f}, to[3] = {110.0f, 0.0f, 100.0f};
    float out[3] = {};
    const float at[3] = {50.0f, 3.0f, 99.0f};
    Check("guard: on from there, on the line", Next(from, to, at, out) && Near(out[0], 55.0f) &&
                                                   Near(out[1], 0.0f) && Near(out[2], 100.0f));
    const float behind[3] = {0.0f, 0.0f, 100.0f};
    Check("guard: never back", Next(from, to, behind, out) && Near(out[0], 15.0f));
    const float close[3] = {105.1f, 0.0f, 100.0f}, before[3] = {104.9f, 0.0f, 100.0f};
    Check("guard: not past the end", !Next(from, to, close, out) && Next(from, to, before, out));
    const float bad[3] = {kNan, 0.0f, 0.0f};
    Check("guard: no way, or not a number",
          !Next(from, from, at, out) && !Next(from, to, bad, out) && !Next(from, bad, at, out));
}

}  // namespace

// The game's slow motion (SlowMotion.h).
void TestSlowMotion() {
    using tsv::slowmotion::Window;
    {
        Window w;
        w.Update(1.0f, 1000, 900);
        Check("slow motion: not at full speed", !w.open() && !w.slow());
        Check("slow motion: opens 200 ms after LB or B", w.Update(0.1f, 1100, 900) && w.open() &&
                                                            w.fromPress() == 200);
        w.Update(0.1f, 1500, 900);
        Check("slow motion: stays open while slow", w.open());
        w.Use();
        Check("slow motion: once", !w.open() && w.slow());
        w.Update(1.0f, 2600, 900);
        Check("slow motion: closes at full speed", !w.open() && !w.slow());
        Check("slow motion: a new one opens again", w.Update(0.1f, 5000, 4800) && w.open());
    }
    {
        Window w;
        w.Update(1.0f, 1000, 0);
        Check("slow motion: not without a press", !w.Update(0.1f, 1100, 0) && !w.open() && w.slow());
        Window late;
        late.Update(1.0f, 1000, 500);
        Check("slow motion: not long after it", !late.Update(0.1f, 1100, 500) && !late.open());
    }
    {
        Window w;
        w.Update(1.0f, 1000, 900);
        w.Update(0.1f, 1100, 900);
        w.Update(0.0f, 1200, 900);
        Check("slow motion: a pause changes nothing", w.open());
        w.Update(kNan, 1300, 900);
        Check("slow motion: not a number is full speed", !w.open() && !w.slow());
    }
}

// A spear's thrust: guarded, timed by its point (BladeBlock.h Approach, ThrustTiming).
void TestPoleDodge() {
    using namespace tsv::blade;
    Approach a;
    float eta = 0.0f;
    for (int i = 0; i <= 12; ++i) {
        eta = a.Update(i / 60.0, 300.0f - 600.0f * i / 60.0f);  // 6 m/s toward the blade
    }
    Check("pole: a thrust's time to arrive", std::fabs(eta - 0.3f) < 0.05f);
    Approach still;
    for (int i = 0; i <= 12; ++i) {
        eta = still.Update(i / 60.0, 200.0f);
    }
    Check("pole: a still spear never arrives", eta >= Approach::kNever);
    Check("pole: a thrust along a line close to the blade is timed by its point",
          ThrustTiming(29.0f, 0.13f));
    Check("pole: not a line far from the blade", !ThrustTiming(90.0f, 0.13f));
    Check("pole: its reach is 15% bigger (69 cm, 2026-12-06)",
          ThrustTiming(68.0f, 0.13f) && !ThrustTiming(70.0f, 0.13f));
    Check("pole: not a point that is not coming", !ThrustTiming(29.0f, Approach::kNever));
    Check("pole: not a number", !ThrustTiming(kNan, 0.2f) && !ThrustTiming(30.0f, kNan));
    const float hilt[3] = {0, 0, 0}, tip[3] = {100, 0, 0};
    const float beside[3] = {50, 30, 0}, past[3] = {140, 0, 30};
    Check("pole: a point beside the blade", std::fabs(PointToBlade(beside, hilt, tip) - 30.0f) < 0.01f);
    Check("pole: a point past its tip", std::fabs(PointToBlade(past, hilt, tip) - 50.0f) < 0.01f);
    // Bout 133: a block waits for the attack's hit window; parries and a pole's thrust do not.
    Check("early: no block before the window", !MayPressBeforeWindow(Guard::Block, false, false));
    Check("early: a block once the window is open", MayPressBeforeWindow(Guard::Block, true, false));
    Check("early: a pole's thrust by its point", MayPressBeforeWindow(Guard::Block, false, true));
    Check("early: a soft parry does not wait", MayPressBeforeWindow(Guard::Soft, false, false));
    Check("early: a perfect parry does not wait", MayPressBeforeWindow(Guard::Perfect, false, false));
}

// LB's hold on the pad, and when a press still lets the game guard (the parry slips of
// bouts 14 to 21).
void TestPadHold() {
    namespace hold = tsv::input::hold;
    Check("hold: a block's 1600 ms from 1000", hold::Extend(0, 1000, 1600) == 2600);
    Check("hold: a parry's 150 ms does not cut a block short",
          hold::Extend(2600, 1200, 150) == 2600);
    Check("hold: a later block goes on longer", hold::Extend(2600, 2000, 1600) == 3600);
    const hold::Repress soft = hold::ReleaseThenHold(2600, 1500, 40, 150, true);
    Check("hold: a soft parry lets go for 40 ms", soft.releaseUntil == 1540);
    Check("hold: and the block goes on after it", soft.holdUntil == 2600);
    const hold::Repress perfect = hold::ReleaseThenHold(2600, 1500, 40, 150, false);
    Check("hold: a perfect parry holds 150 ms only", perfect.holdUntil == 1690);
    const hold::Repress late = hold::ReleaseThenHold(1600, 1500, 40, 150, true);
    Check("hold: kept, but never shorter than the press", late.holdUntil == 1690);
    Check("hold: none left while let go", hold::Left(2600, 1540, 1520) == 0);
    Check("hold: what is left", hold::Left(2600, 1540, 2000) == 600);
    Check("hold: none after it", hold::Left(2600, 1540, 2600) == 0 && hold::Left(0, 0, 5) == 0);

    Check("press: a block with LB down counts", PressCounts(Guard::Block, 1.2, true));
    Check("press: a block with LB up does not (bout 14, 4095 ms)",
          !PressCounts(Guard::Block, 4.095, false));
    Check("press: a block just pressed but LB up does not", !PressCounts(Guard::Block, 0.1, false));
    Check("press: a parry's short press counts after it is let go",
          PressCounts(Guard::Soft, 0.3, false) && PressCounts(Guard::Perfect, 0.2, false));
    Check("press: not long after", !PressCounts(Guard::Soft, 0.6, false));
    Check("press: a parry still held counts", PressCounts(Guard::Soft, 1.1, true));
    Check("press: none, or not a number, does not",
          !PressCounts(Guard::None, 0.1, true) && !PressCounts(Guard::Block, kNan, true) &&
              !PressCounts(Guard::Block, -0.1, true));

    Check("slip: health lost 0.3 s after a guard", IsSlip(0.3, 47.5f, 5.0f, false));
    Check("slip: the sword left the hand", IsSlip(0.9, 100.0f, 100.0f, true));
    Check("slip: no loss is no slip", !IsSlip(0.3, 100.0f, 100.0f, false));
    Check("slip: a gain is no slip", !IsSlip(0.3, 155.0f, 175.0f, false));
    Check("slip: too long after the guard", !IsSlip(1.2, 100.0f, 50.0f, true));
    Check("slip: not before it", !IsSlip(-0.1, 100.0f, 50.0f, true));
    Check("slip: not numbers", !IsSlip(kNan, 100.0f, 50.0f, true) &&
                                   !IsSlip(0.3, kNan, 50.0f, false) &&
                                   !IsSlip(0.3, 100.0f, kNan, false));
}

// Allies by the game's sides (Sides.h): the side that attacks Jin is the enemies'.
void TestSides() {
    using tsv::sides::Hostile;
    Hostile h;
    Check("sides: nothing known at first", h.hostile() == 0 && !h.Ally(1) && !h.Ally(2));
    h.NoteAttacker(0xA000, 2);
    h.NoteAttacker(0xA000, 2);  // one attack asks for its hit many times
    Check("sides: one attacker is not sure", h.hostile() == 0 && !h.Ally(1));
    Check("sides: a second attacker makes it known", h.NoteAttacker(0xB000, 2) && h.hostile() == 2);
    Check("sides: the other side is Jin's", h.Ally(1) && !h.Ally(2));
    Check("sides: no team and heroes are never allies", !h.Ally(0) && !h.Ally(3) && !h.Ally(4));
    Check("sides: not known twice", !h.NoteAttacker(0xC000, 2) && h.attackers(2) == 3);
    Check("sides: unreadable sides say nothing", !h.NoteAttacker(0xD000, -1) && h.hostile() == 2);
    // Somebody of the other side attacked Jin too: nobody is taken for an ally any more.
    h.NoteAttacker(0xE000, 1);
    Check("sides: both sides attacking: not known", h.hostile() == 0 && !h.Ally(1) && !h.Ally(2));
    h.Reset();
    Check("sides: reset", h.hostile() == 0 && h.attackers(2) == 0);
    for (uintptr_t who = 1; who <= 20; ++who) {
        h.NoteAttacker(who * 0x1000, 1);
    }
    Check("sides: many attackers are kept to a few", h.attackers(1) == Hostile::kKept && h.Ally(2));
    Check("sides: nobody is nobody", !h.NoteAttacker(0, 1));
}

// The guard is only the sword's pose (the owner, 2026-12-04): no grip or button guards. The
// player's LB (the left grip) never reaches the game while the sword is known, and the blade
// makes a guard only where an attack meets it.
void TestNoGuardWithoutPose() {
    using tsv::input::GamepadState;
    using tsv::xr::SwordButtons;
    using tsv::xr::SwordState;
    SwordState drawn;
    drawn.known = true;  // in his hand: not stored, not on its way
    for (int reach = 0; reach < 4; ++reach) {
        SwordButtons buttons;
        SwordState sword = drawn;
        sword.inReach[0] = (reach & 1) != 0;
        sword.inReach[1] = (reach & 2) != 0;
        GamepadState pad;
        pad.leftShoulder = pad.rightShoulder = pad.x = pad.y = pad.b = true;
        pad.leftTrigger = pad.rightTrigger = 1.0f;
        buttons.Update(sword, &pad);
        Check("pose only: the left grip is no guard with the sword drawn", !pad.leftShoulder);
        Check("pose only: the rest still reaches the game (never the right grip's RB)",
              !pad.rightShoulder && pad.x && pad.y && pad.b);
        pad = GamepadState();
        pad.leftShoulder = true;
        buttons.Update(sword, &pad);
        Check("pose only: nor while it is held on", !pad.leftShoulder);
    }
    {
        SwordButtons buttons;
        SwordState sword = drawn;
        sword.stored = true;
        GamepadState pad;
        pad.leftShoulder = true;
        buttons.Update(sword, &pad);
        Check("pose only: nor with the sword put away", !pad.leftShoulder);
        sword.draw = true;  // the mod's draw (not a guard) still presses it
        pad = GamepadState();
        buttons.Update(sword, &pad);
        Check("pose only: the draw still presses LB", pad.leftShoulder);
    }
    // The blade: an attack that never comes near it, or meets it side by side, is no guard.
    const auto at = [](float distance, float off) {
        Crossing c;
        c.distance = distance;
        c.off = off;
        return c;
    };
    Crossing found;
    float eta = 0.0f;
    Recent none;
    Check("pose only: no blade near, no guard",
          Meet(none, 1.0, true, &found) == Guard::None && !none.Closing(1.0, &found, &eta));
    Recent far;
    for (int i = 0; i < 30; ++i) {
        far.Add(1.0 + i / 120.0, at(150.0f, 0.0f));  // 1.5 m away, square on, not closing
    }
    Check("pose only: an attack that stays away is no guard",
          Meet(far, 1.25, true, &found) == Guard::None && !(found.distance <= kNear));
    {
        Recent pole;
        for (int i = 0; i < 30; ++i) {
            pole.Add(3.0 + i / 120.0, at(65.0f, 5.0f));  // 65 cm out: past a sword's 60
        }
        Check("pole: a thrust 65 cm out meets the blade, a sword's does not",
              Meet(pole, 3.25, true, &found, kPoleReach) == Guard::Perfect &&
                  Meet(pole, 3.25, true, &found) == Guard::None);
    }
    float farEta = 0.0f;
    Check("pose only: and it is not closing",
          !far.Closing(1.25, &found, &farEta) || farEta > 1.0e8f);
    Recent along;
    for (int i = 0; i < 30; ++i) {
        along.Add(2.0 + i / 120.0, at(2.0f, 70.0f));  // side by side, not across
    }
    Check("pose only: a blade along the attack is no guard",
          Meet(along, 2.25, true, &found) == Guard::None &&
              ClassifySwing(70.0f, 3000.0f, true) == Guard::None);
}

// Where the player's blade meets an attack, how it moves round the place it turns about
// (BladeBlock.h MotionAt): a forward blade swung round its hilt moves with its tip; a reverse
// one swept round the elbow (along it, 27 of 80 cm from the hilt) moves with the fist before
// the elbow, with the tip past it (the owner, 2026-12-06: "Katana reverse grip should be good
// at defense but it's currently not").
void TestMotionAt() {
    const float hilt[3] = {0.0f, 0.0f, 0.0f}, tip[3] = {-80.0f, 0.0f, 0.0f};
    float out[3];
    // Round the hilt: everything moves with the tip.
    const float still[3] = {0.0f, 0.0f, 0.0f}, down[3] = {0.0f, 0.0f, -800.0f};
    MotionAt(hilt, tip, still, down, 0.3f, out);
    Check("motion: round the hilt, with the tip", out[2] < -200.0f && std::fabs(out[0]) < 1e-3f);
    // Round a place 27 cm along: the hilt up 270, the tip down 530.
    const float up[3] = {0.0f, 0.0f, 270.0f}, tipDown[3] = {0.0f, 0.0f, -530.0f};
    MotionAt(hilt, tip, up, tipDown, 0.2f, out);
    Check("motion: before the elbow, with the fist", out[2] > 0.0f);
    MotionAt(hilt, tip, up, tipDown, 0.6f, out);
    Check("motion: past the elbow, with the tip", out[2] < 0.0f);
    MotionAt(hilt, tip, up, tipDown, 27.0f / 80.0f, out);
    Check("motion: at the elbow, nothing", std::fabs(out[2]) < 1.0f);
    // A push (no turn) is no motion; along the blade does not count.
    const float push[3] = {0.0f, 0.0f, 500.0f};
    MotionAt(hilt, tip, push, push, 0.5f, out);
    Check("motion: a push is none", out[0] == 0.0f && out[1] == 0.0f && out[2] == 0.0f);
    const float slide[3] = {300.0f, 0.0f, 0.0f};
    MotionAt(hilt, tip, slide, slide, 0.5f, out);
    Check("motion: along itself is none", out[2] == 0.0f);
    // Unknown blade: none.
    MotionAt(hilt, hilt, up, tipDown, 0.5f, out);
    Check("motion: no blade, none", out[0] == 0.0f && out[1] == 0.0f && out[2] == 0.0f);
    // The crossing says where on the player's blade it meets.
    const float a0[3] = {-20.0f, 0.0f, 50.0f}, a1[3] = {-20.0f, 0.0f, -50.0f};
    const Crossing at = Cross(a0, a1, hilt, tip);
    Check("motion: where on the player's blade it meets", std::fabs(at.mine - 0.25f) < 1e-4f &&
                                                             std::fabs(at.along - 0.5f) < 1e-4f);
}

// Live 2026-12-11 12:25:47-:49 (the owner: "I think I parried and died at the same time"),
// several spearmen at once. The hit-time rules (BlockHit.cpp Meets and Press).
void TestParryAtTheHit() {
    const PoleParry p;
    const float poleMeet = kNear * p.reach;  // a pole's reach, as Meets grades it
    // :48.254, the spear's red thrust, first seen at its hit: one sample, 28.2 cm, 45.9 deg.
    Recent spear;
    Crossing hit;
    hit.distance = 28.2f;
    hit.off = 45.9f;
    spear.Add(48.254, hit);
    Crossing at;
    const Guard meet = Meet(spear, 48.254, false, &at, p.reach);
    Check("hit: the sword's 45-degree gate says none for the spear at 45.9 deg", meet == Guard::None);
    Check("hit: a pole within its reach goes on to the pole's rule",
          GradeAtHit(meet, true, at.distance, poleMeet));
    const float still[3] = {0.0f, 0.0f, 0.0f}, unknown[3] = {0.0f, 0.0f, 0.0f};
    Check("hit: the pole's rule meets it (45.9 deg is inside its 50)",
          ClassifyPoleThrust(45.9f, 328.0f, 15.0f, still, unknown, p) != Guard::None);
    Check("hit: a sword at the same place is not graded on (its own gate)",
          !GradeAtHit(meet, false, at.distance, kNear));
    Check("hit: a pole out of its reach is not graded on", !GradeAtHit(Guard::None, true, 80.0f, poleMeet));
    Check("hit: a pole not read is not graded on", !GradeAtHit(Guard::None, true, -1.0f, poleMeet) &&
                                                       !GradeAtHit(Guard::None, true, kNan, poleMeet));
    Check("hit: a guard Meet found is graded on, as before", GradeAtHit(Guard::Block, false, 30.0f, kNear));
    // :48.827, the sword that downed Jin: 60.2 cm at its hit, closing (12.2 cm 48 ms later).
    Recent sword;
    Crossing c;
    c.off = 6.9f;
    c.distance = 90.2f;
    sword.Add(48.797, c);
    c.distance = 60.2f;
    sword.Add(48.827, c);
    Check("hit: 0.2 cm past the reach, the angle gate says none", Meet(sword, 48.827, false, &at) == Guard::None);
    Crossing latest;
    float eta = 0.0f;
    Check("hit: the sword's blade is closing", sword.Closing(48.827, &latest, &eta) && latest.distance == 60.2f);
    Check("hit: a frame or two from meeting it: met", MeetsSoon(latest.distance, eta, kNear));
    Check("hit: already within the reach is met", MeetsSoon(30.0f, 0.03f, kNear));
    Check("hit: 100 ms from the reach is a miss", !MeetsSoon(160.0f, 0.16f, kNear));  // 1000 cm/s
    Check("hit: just inside the look-ahead", MeetsSoon(100.0f, 0.1f, kNear) && !MeetsSoon(111.0f, 0.111f, kNear));
    Check("hit: not closing, or unknown, is a miss",
          !MeetsSoon(61.0f, 1.0e9f, kNear) && !MeetsSoon(61.0f, kNan, kNear) &&
              !MeetsSoon(kNan, 0.01f, kNear) && !MeetsSoon(61.0f, 0.0f, kNear));
    // :48.287, a "perfect parry" judged 33 ms after the spear's unmet hit: too late now.
    Check("press: 33 ms after an unmet hit no guard is judged", HitCameUnmet(48.287 - 48.254));
    Check("press: 48 ms after the sword's unmet hit, none either", HitCameUnmet(48.875 - 48.827));
    Check("press: the next attack of a series (0.48 s) may be guarded", !HitCameUnmet(0.48));
    Check("press: no unmet hit (below 0) does not stop it", !HitCameUnmet(1000.0 - (-1.0)) &&
                                                               !HitCameUnmet(-0.01) &&
                                                               !HitCameUnmet(std::nan("")));
    // :48.245 the mod's counter killed him (36.9 health, 50 dealt); his hit at :48.254 is none.
    Check("hit: a dead attacker's hit is dropped", DeadAttacker(0.0f, 70.0f) && DeadAttacker(-13.1f, 70.0f));
    Check("hit: a living one's hurts", !DeadAttacker(36.9f, 70.0f) && !DeadAttacker(0.01f, 70.0f));
    Check("hit: health not read does not drop it", !DeadAttacker(0.0f, 0.0f) && !DeadAttacker(kNan, 70.0f));
}

// Live 2026-12-11 14:11:53.894 and :54.121: Jin's stab at a Shieldman judged a perfect parry with
// the blades 62.0 cm apart 100 ms before meeting, and 87.9 cm 177 ms before: the dash-kill
// through his guard followed. A perfect needs the blades to meet and an attack coming at Jin.
void TestPerfectGeometry() {
    using tsv::blade::PerfectMeets;
    using tsv::blade::PerfectWhy;
    const float fast = 600.0f;  // cm/s of the attacker's blade toward Jin
    Check("perfect: 62.0 cm apart, 100 ms before (live :53.894) is not",
          PerfectMeets(62.0f, 0.100f, 1.0f, false, true, fast) == PerfectWhy::Apart);
    Check("perfect: 87.9 cm apart, 177 ms before (live :54.121) is not",
          PerfectMeets(87.9f, 0.177f, 1.0f, false, true, fast) == PerfectWhy::Apart);
    Check("perfect: 62.0 cm even 20 ms before is not",
          PerfectMeets(62.0f, 0.020f, 1.0f, false, true, fast) == PerfectWhy::Apart);
    Check("perfect: the blades meeting (12 cm) is",
          PerfectMeets(12.0f, 0.015f, 1.0f, false, true, fast) == PerfectWhy::Meets);
    Check("perfect: 25 cm is, 26 is not yet",
          PerfectMeets(25.0f, 0.2f, 1.0f, false, true, fast) == PerfectWhy::Meets &&
              PerfectMeets(26.0f, 0.2f, 1.0f, false, true, fast) == PerfectWhy::Apart);
    Check("perfect: 40 cm closing fast, meeting in 25 ms (between two frames), is",
          PerfectMeets(40.0f, 0.025f, 1.0f, false, true, fast) == PerfectWhy::Meets);
    Check("perfect: a pole's reach scales it (28 cm at 1.15)",
          PerfectMeets(28.0f, 0.2f, 1.15f, false, true, fast) == PerfectWhy::Meets &&
              PerfectMeets(28.0f, 0.2f, 1.0f, false, true, fast) == PerfectWhy::Apart);
    Check("perfect: a thrust by its point, by its line only",
          PerfectMeets(20.0f, 0.3f, 1.15f, true, true, fast) == PerfectWhy::Meets &&
              PerfectMeets(40.0f, 0.02f, 1.15f, true, true, fast) == PerfectWhy::Apart);
    Check("perfect: no attack (no window, no grade) is not, even meeting",
          PerfectMeets(10.0f, 0.01f, 1.0f, false, false, fast) == PerfectWhy::NoAttack);
    Check("perfect: a held blade (Jin's swing into a guard) is not, even meeting",
          PerfectMeets(10.0f, 0.01f, 1.0f, false, true, 30.0f) == PerfectWhy::NotAtJin &&
              PerfectMeets(10.0f, 0.01f, 1.0f, false, true, -400.0f) == PerfectWhy::NotAtJin &&
              PerfectMeets(10.0f, 0.01f, 1.0f, false, true, std::nanf("")) == PerfectWhy::NotAtJin);
    Check("perfect: at the hit only the distance is asked",
          PerfectMeets(20.0f, 1.0e9f, 1.0f, false, true, tsv::blade::kTowardNotAsked) == PerfectWhy::Meets &&
              PerfectMeets(55.0f, 1.0e9f, 1.0f, false, true, tsv::blade::kTowardNotAsked) == PerfectWhy::Apart);
    Check("perfect: unreadable distances are not",
          PerfectMeets(std::nanf(""), 0.01f, 1.0f, false, true, fast) == PerfectWhy::Apart &&
              PerfectMeets(-1.0f, 0.01f, 1.0f, false, true, fast) == PerfectWhy::Apart);
    const float at[3] = {0.0f, 100.0f, 150.0f}, chest[3] = {0.0f, 0.0f, 130.0f};
    const float toward[3] = {0.0f, -800.0f, 0.0f}, away[3] = {0.0f, 800.0f, 0.0f}, across[3] = {800.0f, 0.0f, 0.0f};
    Check("toward: a cut at Jin comes toward him",
          tsv::blade::TowardPoint(at, toward, chest) > 700.0f &&
              tsv::blade::TowardPoint(at, away, chest) < -700.0f &&
              std::fabs(tsv::blade::TowardPoint(at, across, chest)) < 1.0f);
    Check("toward: at his chest itself, not known",
          std::isnan(tsv::blade::TowardPoint(chest, toward, chest)));
}

// Parries only (ParriesOnly.h, physical_blocks.txt, the owner 2026-12-11): a guard held still
// blocks nothing; only a parry counts.
void TestParriesOnly() {
    Check("parries only: the default (an empty file)", ParseParriesOnly(""));
    Check("parries only: its own word", ParseParriesOnly("parries_only\n"));
    Check("parries only: guard brings plain blocks back", !ParseParriesOnly("guard\n"));
    Check("parries only: guard on, and blocks, too", !ParseParriesOnly("Guard on") && !ParseParriesOnly("blocks"));
    Check("parries only: a word that only holds guard is not it", ParseParriesOnly("guarding_foes 1"));
    // The sword at the hit: held still at a right angle was a block; now nothing, the hit lands.
    const Guard still = ClassifySwing(0.0f, 0.0f, true);
    Check("parries only: a still blade was a block", still == Guard::Block);
    Check("parries only: a still blade is no guard",
          ParriesOnlyGrade(still, 0.0f, kSoftSwing) == Guard::None);
    Check("parries only: a slow blade is no guard",
          ParriesOnlyGrade(ClassifySwing(10.0f, 500.0f, true), 500.0f, kSoftSwing) == Guard::None);
    Check("parries only: with guard, a still blade still blocks",
          ParriesOnlyGrade(still, 0.0f, kSoftSwing, false) == Guard::Block);
    // A swing into it at the soft speed is a soft parry, a perfect stays perfect.
    const Guard soft = ClassifySwing(10.0f, kSoftSwing + 10.0f, true);
    Check("parries only: a soft parry stays", soft == Guard::Soft &&
          ParriesOnlyGrade(soft, kSoftSwing + 10.0f, kSoftSwing) == Guard::Soft);
    Check("parries only: a perfect stays",
          ParriesOnlyGrade(Guard::Perfect, kPerfectSwing, kSoftSwing) == Guard::Perfect);
    Check("parries only: nothing stays nothing",
          ParriesOnlyGrade(Guard::None, 0.0f, kSoftSwing) == Guard::None);
    Check("parries only: a dropped guard is said", ParriesOnlyDropped(Guard::Block, Guard::None) &&
          !ParriesOnlyDropped(Guard::None, Guard::None) && !ParriesOnlyDropped(Guard::Soft, Guard::Soft));
    // A forearm held across a pole was a soft parry, held still: no more; swung into it, it is.
    Check("parries only: a still forearm's soft is none",
          ParriesOnlyGrade(Guard::Soft, 20.0f, 300.0f) == Guard::None);
    Check("parries only: a swung forearm's soft stays",
          ParriesOnlyGrade(Guard::Soft, 350.0f, 300.0f) == Guard::Soft);
    Check("parries only: not a number is still", ParriesOnlyGrade(Guard::Soft, kNan, 300.0f) == Guard::None &&
          std::string(NotParryWhy(kNan, 300.0f)) == "still");
    Check("parries only: the log's reasons", std::string(NotParryWhy(20.0f, 840.0f)) == "still" &&
          std::string(NotParryWhy(500.0f, 840.0f)) == "slow" &&
          std::string(NotParryWhy(900.0f, 840.0f)) == "not into the attack");
    // A pole's thrust: a blade held still across its line was a soft parry; now a block, so none.
    const PoleParry pole;
    const float noMove[3] = {0.0f, 0.0f, 0.0f};
    const float thrust[3] = {0.0f, 400.0f, 0.0f};
    Check("parries only: a still blade across a pole was soft",
          ClassifyPoleThrust(10.0f, 0.0f, 0.0f, noMove, thrust, pole) == Guard::Soft);
    const PoleParry only = ParriesOnlyPole(pole);
    const Guard held = ClassifyPoleThrust(10.0f, 0.0f, 0.0f, noMove, thrust, only);
    Check("parries only: a still blade across a pole is no guard",
          ParriesOnlyGrade(held, 0.0f, kSoftSwing) == Guard::None);
    const float flick[3] = {400.0f, 0.0f, 0.0f};
    Check("parries only: a flick into the shaft stays perfect",
          ClassifyPoleThrust(10.0f, 600.0f, 20.0f, flick, thrust, only) == Guard::Perfect);
    Check("parries only: a swing into the shaft stays soft",
          ClassifyPoleThrust(10.0f, 600.0f, 2.0f, flick, thrust, only) == Guard::Soft);
    Check("parries only: with guard, the pole rule is kept", ParriesOnlyPole(pole, false).still);
}

int main() {
    TestNoGuardWithoutPose();
    TestSides();
    TestPadHold();
    TestSlowMotion();
    TestPoleDodge();
    TestClassifySwing();
    TestGuardTypes();
    TestGuardFront();
    TestGuardEnds();
    TestGuardCutWords();
    TestGuards();
    TestGuardNext();
    TestClassify();
    TestCross();
    TestRecent();
    TestOffMove();
    TestAttack();
    TestBest();
    TestRecoil();
    TestClash();
    TestCover();
    TestMetHolds();
    TestPoleParry();
    TestDodgeCounter();
    TestMotionAt();
    TestParryAtTheHit();
    TestPerfectGeometry();
    TestParriesOnly();
    std::printf("block: %d checks, %d failures\n", g_checks, g_failures);
    return g_failures == 0 ? 0 : 1;
}
