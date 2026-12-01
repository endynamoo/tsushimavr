// Offline checks for physical blocks (src/game/BladeBlock.h).

#include <cmath>
#include <cstdio>
#include <initializer_list>
#include <limits>

#include "game/BladeBlock.h"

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

constexpr float kNan = std::numeric_limits<float>::quiet_NaN();

void TestClassify() {
    struct Case {
        float off;
        Guard two;
        Guard one;
    };
    const Case cases[] = {
        {0.0f, Guard::Perfect, Guard::Soft},   {9.9f, Guard::Perfect, Guard::Soft},
        {10.0f, Guard::Perfect, Guard::Soft},  {10.1f, Guard::Soft, Guard::Soft},
        {25.0f, Guard::Soft, Guard::Soft},     {25.1f, Guard::Block, Guard::Block},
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
    Check("recent: with one hand", Meet(recent, 10.12, false, &found) == Guard::Soft);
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

}  // namespace

int main() {
    TestClassify();
    TestCross();
    TestRecent();
    TestOffMove();
    TestAttack();
    TestCover();
    std::printf("block: %d checks, %d failures\n", g_checks, g_failures);
    return g_failures == 0 ? 0 : 1;
}
