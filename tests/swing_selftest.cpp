// Offline checks for swings of the drawn blade (src/game/Swing.h).

#include <cmath>
#include <cstdio>
#include <initializer_list>
#include <limits>

#include "game/Swing.h"

using namespace tsv::swing;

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

// A blade that turns round its hilt, as in a swing. The tip is 85 cm out.
struct Blade {
    Swing swing;
    float angle = 0.0f;
    float points[kPoints][3] = {};

    void Place() {
        for (int i = 0; i < kPoints; ++i) {
            const float r = 5.0f + 10.0f * static_cast<float>(i);
            points[i][0] = r * std::cos(angle);
            points[i][1] = r * std::sin(angle);
            points[i][2] = 100.0f;
        }
    }
    // `tip` in cm/s. `images`: how many updates each place is there for.
    void Move(float tip, int updates, int images = 1, float dt = kDt) {
        for (int n = 0; n < updates; ++n) {
            if (n % images == 0) {
                angle += tip * dt * static_cast<float>(images) / 85.0f;
            }
            Place();
            swing.Update(points, dt);
        }
    }
};

void TestStartAndEnd() {
    for (const int images : {1, 2}) {
        Blade slow;
        slow.Move(0.0f, 4);
        slow.Move(230.0f, 60, images);
        Check("start: not too slowly", !slow.swing.active() && slow.swing.number() == 0);
        Blade b;
        b.Move(0.0f, 4);
        Check("start: not when it is still", !b.swing.active());
        b.Move(600.0f, 12, images);
        Check("start: a fast one is a swing", b.swing.active() && b.swing.number() == 1);
        Check("start: the right speed at the tip",
              std::fabs(b.swing.speed(kPoints - 1) - 600.0f) < 12.0f);
        Check("start: and near the hilt", std::fabs(b.swing.speed(0) - 600.0f * 5 / 85) < 3.0f);
        b.Move(150.0f, 20, images);
        Check("end: still the same swing a little slower",
              b.swing.active() && b.swing.number() == 1);
        b.Move(100.0f, 8, images);
        Check("end: too slow", !b.swing.active());
        b.Move(200.0f, 20, images);
        Check("end: a little faster is not a new one",
              !b.swing.active() && b.swing.number() == 1);
        b.Move(-600.0f, 12, images);
        Check("end: the swing back is a new one", b.swing.active() && b.swing.number() == 2);
    }
}

// The two images of a pair have the same place. The swing does not stop, or start again.
void TestPairs() {
    Blade b;
    b.Move(0.0f, 4);
    b.Move(800.0f, 4, 2);
    Check("pairs: a swing", b.swing.active());
    bool always = true;
    for (int i = 0; i < 30; ++i) {
        b.Move(800.0f, 2, 2);
        always = always && b.swing.active() && b.swing.speed(kPoints - 1) > 700.0f;
        b.swing.Update(b.points, 0.002f);  // and a third one
        always = always && b.swing.active();
        b.swing.Stop();
        b.Move(800.0f, 6, 2);
        always = always && b.swing.active();
    }
    Check("pairs: no stop in between", always);
    Blade one;
    one.Move(0.0f, 4);
    one.Move(800.0f, 60, 2);
    Check("pairs: it is one swing", one.swing.number() == 1 && one.swing.active());
    for (int i = 0; i < 3; ++i) {
        one.swing.Update(one.points, kDt);
    }
    Check("pairs: not at once when it stops", one.swing.active());
    for (int i = 0; i < 4; ++i) {
        one.swing.Update(one.points, kDt);
    }
    Check("pairs: but soon", !one.swing.active() && one.swing.speed(kPoints - 1) == 0.0f);
}

void TestHit() {
    Blade b;
    b.Move(0.0f, 4);
    Check("hit: not without a swing", !b.swing.Hit(7, kPoints - 1));
    b.Move(600.0f, 10);
    Check("hit: not where it is slow", !b.swing.Hit(7, 0) && b.swing.speed(0) < kTouch);
    Check("hit: no target", !b.swing.Hit(0, kPoints - 1));
    Check("hit: no such point", !b.swing.Hit(7, -1) && !b.swing.Hit(7, kPoints));
    Check("hit: a slow point did not use it up", b.swing.Hit(7, kPoints - 1));
    Check("hit: once", !b.swing.Hit(7, kPoints - 1) && !b.swing.Hit(7, kPoints - 2));
    Check("hit: another one, in the same swing", b.swing.Hit(8, kPoints - 2));
    b.Move(600.0f, 10);
    Check("hit: still once", !b.swing.Hit(7, kPoints - 1) && !b.swing.Hit(8, kPoints - 1));
    b.Move(50.0f, 5);
    Check("hit: not when it rests on someone", !b.swing.Hit(9, kPoints - 1));
    b.Move(-600.0f, 10);
    Check("hit: again in the next swing", b.swing.Hit(7, kPoints - 1));
    for (uintptr_t t = 20; t < 20 + kMostTargets - 1; ++t) {
        Check("hit: several", b.swing.Hit(t, kPoints - 1));
    }
    Check("hit: not without end", !b.swing.Hit(99, kPoints - 1));
}

void TestJumps() {
    // Drawn, picked up or moved in one go.
    Blade b;
    b.Move(0.0f, 4);
    for (int i = 0; i < kPoints; ++i) {
        b.points[i][0] += 150.0f;
    }
    b.swing.Update(b.points, kDt);
    Check("jump: is not a swing", !b.swing.active() && b.swing.number() == 0);
    b.swing.Update(b.points, kDt);
    Check("jump: nor after it", !b.swing.active());

    // These are all too small to be a jump.
    Blade almost;
    almost.Move(0.0f, 4);
    almost.Move(200.0f, 10);
    Check("jump: fast enough to touch, but not a swing",
          almost.swing.speed(kPoints - 1) > kTouch && !almost.swing.Hit(7, kPoints - 1));
    Blade paused;
    paused.Move(0.0f, 4);
    paused.angle += 20.0f / 85.0f;
    paused.Place();
    paused.swing.Update(paused.points, 1.0f);
    Check("jump: a small move in a long pause is not a swing", paused.swing.number() == 0);
    Blade again;
    again.Move(0.0f, 4);
    again.swing.Stop();
    again.angle += 10.0f / 85.0f;
    again.Place();
    again.swing.Update(again.points, kDt);
    Check("jump: nor is a small move while it was away", again.swing.number() == 0);

    Blade quick;
    quick.Move(600.0f, 10);
    for (int i = 0; i < kPoints; ++i) {
        quick.points[i][0] += 100.0f;  // not too far, but much too fast
    }
    quick.swing.Update(quick.points, kDt);
    Check("jump: too fast is one too", !quick.swing.active());

    // A swing straight after a long rest counts from its first places.
    Blade rest;
    rest.Move(0.0f, 200);
    rest.angle += 20.0f / 85.0f;
    rest.Place();
    rest.swing.Update(rest.points, kDt);
    Check("jump: a rest does not make it slower",
          rest.swing.active() && std::fabs(rest.swing.speed(kPoints - 1) - 400.0f) < 5.0f);

    Blade gap;
    gap.Move(0.0f, 4);
    gap.Move(600.0f, 10);
    gap.angle += 2.0f;
    gap.Place();
    gap.swing.Update(gap.points, 1.0f);
    Check("jump: a long pause ends it", !gap.swing.active());
    gap.swing.Update(gap.points, kDt);
    Check("jump: and what it did in between does not count",
          !gap.swing.active() && gap.swing.number() == 1);

    Blade stop;
    stop.Move(600.0f, 10);
    stop.swing.Hit(7, kPoints - 1);
    stop.swing.Stop();
    Check("jump: put away", !stop.swing.active() && !stop.swing.Hit(8, kPoints - 1) &&
                                stop.swing.speed(kPoints - 1) == 0.0f);
    stop.angle += 1.0f;
    stop.Move(0.0f, 1);
    Check("jump: not when it is drawn again", !stop.swing.active());
    stop.Move(600.0f, 10);
    Check("jump: the next number", stop.swing.number() == 2 && stop.swing.Hit(7, kPoints - 1));
}

void TestBad() {
    const float nan = std::numeric_limits<float>::quiet_NaN();
    for (const int what : {0, 1, 2, 3}) {
        Blade b;
        b.Move(600.0f, 10);
        Check("bad: was a swing", b.swing.active());
        Blade other = b;
        other.angle += 0.05f;
        other.Place();
        if (what == 0) {
            other.points[4][1] = nan;
        }
        b.swing.Update(other.points, what == 1 ? nan : what == 2 ? 0.0f : what == 3 ? -1.0f : kDt);
        Check("bad: no swing and no hit", !b.swing.active() && !b.swing.Hit(7, kPoints - 1));
        b.Move(0.0f, 5);
        b.Move(600.0f, 10);
        Check("bad: it works again after that", b.swing.active() && b.swing.Hit(7, kPoints - 1));
    }
}

}  // namespace

int main() {
    TestStartAndEnd();
    TestPairs();
    TestHit();
    TestJumps();
    TestBad();
    std::printf("swing: %d checks, %d failures\n", g_checks, g_failures);
    return g_failures == 0 ? 0 : 1;
}
