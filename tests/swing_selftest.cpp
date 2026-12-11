// Offline checks for swings of the drawn blade (src/game/Swing.h).

#include <cmath>
#include <cstdio>
#include <cstring>
#include <initializer_list>
#include <limits>
#include <string>

#include "game/BladeReach.h"
#include "game/CombatPace.h"
#include "game/Damage.h"
#include "game/HitRefusals.h"
#include "game/Swing.h"
#include "game/GameMove.h"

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
constexpr float kNan = std::numeric_limits<float>::quiet_NaN();

// A blade that turns round its hilt, as in a swing. The tip is 85 cm out.
struct Blade {
    Swing swing;
    float angle = 0.0f;
    float arm = 0.0f;  // cm from what it turns round to the hilt: 0 is only the wrist
    float points[kPoints][3] = {};

    void Place() {
        for (int i = 0; i < kPoints; ++i) {
            const float r = arm + 5.0f + 10.0f * static_cast<float>(i);
            points[i][0] = r * std::cos(angle);
            points[i][1] = r * std::sin(angle);
            points[i][2] = 100.0f;
        }
    }
    // `tip` in cm/s. `images`: how many updates each place is there for.
    void Move(float tip, int updates, int images = 1, float dt = kDt) {
        for (int n = 0; n < updates; ++n) {
            if (n % images == 0) {
                angle += tip * dt * static_cast<float>(images) / (arm + 85.0f);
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
        slow.Move(290.0f, 60, images);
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
        b.Move(110.0f, 8, images);
        Check("end: too slow", !b.swing.active());
        b.Move(280.0f, 20, images);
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
    b.Move(100.0f, 5);
    Check("hit: not when it rests on someone", !b.swing.Hit(9, kPoints - 1));
    b.Move(-600.0f, 10);
    Check("hit: not again so soon, also in the next swing",
          b.swing.active() && !b.swing.Hit(7, kPoints - 1));
    b.Move(-600.0f, 18);
    Check("hit: again after 0.4 s", b.swing.active() && b.swing.Hit(7, kPoints - 1));
    for (uintptr_t t = 20; t < 20 + kMostTargets - 1; ++t) {
        Check("hit: several", b.swing.Hit(t, kPoints - 1));
    }
    Check("hit: not without end", !b.swing.Hit(99, kPoints - 1) && !b.swing.MayMeet(99, kPoints - 1));
}

// MayMeet says what Hit and Guarded would, and takes nothing (the deflect at contact).
void TestMayMeet() {
    Blade b;
    b.Move(0.0f, 4);
    Check("may meet: not without a swing", !b.swing.MayMeet(7, kPoints - 1));
    b.Move(600.0f, 10);
    Check("may meet: not where it is slow, nor nobody",
          !b.swing.MayMeet(7, 0) && !b.swing.MayMeet(0, kPoints - 1));
    Check("may meet: yes, and again: it takes nothing",
          b.swing.MayMeet(7, kPoints - 1) && b.swing.MayMeet(7, kPoints - 1));
    Check("may meet: then Hit takes it", b.swing.Hit(7, kPoints - 1) && !b.swing.MayMeet(7, kPoints - 1));
    Check("may meet: another one still", b.swing.MayMeet(8, kPoints - 1));
    Check("may meet: a guard spends the stroke", b.swing.Guarded(8, kPoints - 1) &&
                                                     !b.swing.MayMeet(9, kPoints - 1));
    b.Move(-600.0f, 10);
    Check("may meet: not again so soon, in the next swing either",
          b.swing.active() && !b.swing.MayMeet(7, kPoints - 1) && b.swing.MayMeet(9, kPoints - 1));
}

void TestGuarded() {
    Blade b;
    b.Move(0.0f, 4);
    Check("guarded: not without a swing", !b.swing.Guarded(7, kPoints - 1) && !b.swing.spent());
    b.Move(600.0f, 10);
    Check("guarded: not where it is slow", !b.swing.Guarded(7, 0) && !b.swing.spent());
    Check("guarded: no target", !b.swing.Guarded(0, kPoints - 1) && !b.swing.spent());
    Check("guarded: someone before it is hit", b.swing.Hit(6, kPoints - 1));
    Check("guarded: not who was hit already", !b.swing.Guarded(6, kPoints - 1) &&
                                                  !b.swing.spent());
    const uint32_t number = b.swing.number();
    Check("guarded: it stops the stroke", b.swing.Guarded(7, kPoints - 1) && b.swing.spent());
    Check("guarded: which hits nobody else",
          b.swing.active() && !b.swing.Hit(8, kPoints - 1) && !b.swing.Guarded(8, kPoints - 1));
    b.Move(600.0f, 6);
    Check("guarded: nor later in it", b.swing.active() && b.swing.spent() &&
                                          b.swing.number() == number &&
                                          !b.swing.Hit(8, kPoints - 1));
    b.Move(-600.0f, 6);
    Check("guarded: the next stroke can hit", b.swing.number() == number + 1 &&
                                                  !b.swing.spent() &&
                                                  b.swing.Hit(8, kPoints - 1));
    Check("guarded: but not who guarded, so soon", !b.swing.Hit(7, kPoints - 1));
    b.Move(-600.0f, 30);
    Check("guarded: who guarded, after 0.4 s", b.swing.Hit(7, kPoints - 1));
    Check("guarded: once more", b.swing.Guarded(9, kPoints - 1) && b.swing.spent());
    b.swing.Stop();
    Check("guarded: not after it was put away", !b.swing.spent());
}

// A straight blade that moves by `move` (cm/s) in Jin's space.
struct Straightly {
    Swing swing;
    float points[kPoints][3] = {};
    float at[3] = {0.0f, 0.0f, 120.0f};

    void Move(const float move[3], int updates, int images = 1) {
        for (int n = 0; n < updates; ++n) {
            for (int k = 0; k < 3 && n % images == 0; ++k) {
                at[k] += move[k] * kDt * static_cast<float>(images);
            }
            for (int i = 0; i < kPoints; ++i) {
                points[i][0] = at[0] + 5.0f + 10.0f * static_cast<float>(i);  // points along X
                points[i][1] = at[1];
                points[i][2] = at[2];
            }
            swing.Update(points, kDt);
        }
    }
};

void TestThrust() {
    const float none[3] = {}, forward[3] = {450.0f, 0.0f, 0.0f}, back[3] = {-450.0f, 0.0f, 0.0f};
    for (const int images : {1, 2}) {
        Straightly b;  // 5 cm an update
        b.Move(none, 4);
        b.Move(forward, 4, images);
        Check("thrust: a poke is a thrust", b.swing.active() && b.swing.thrust());
        Check("thrust: under 15 cm of reach and 11 of the hand is only a poke",
              b.swing.travel() <= 25.5f &&
                  b.swing.MayHit(80.0f) ==
                      (b.swing.travel() >= kThrust &&
                       std::fmax(b.swing.hand(), b.swing.thrustHand()) >= kThrustHand));
        b.Move(forward, 16, images);
        Check("thrust: how far it went", std::fabs(b.swing.travel() - 100.0f) < 0.5f);
        Check("thrust: far enough and deep enough", b.swing.MayHit(7.1f));
        Check("thrust: near enough, the tip short of him", b.swing.MayHit(-29.9f));
        Check("thrust: not further", !b.swing.MayHit(-30.1f) && !b.swing.MayHit(-60.0f) &&
                                         !b.swing.MayHit(kNan));
        b.Move(back, 4, images);
        Check("thrust: not when it is pulled out",
              b.swing.active() && b.swing.thrust() && b.swing.travel() == 0.0f &&
                  !b.swing.MayHit(80.0f));
        b.Move(forward, 3, images);
        Check("thrust: the next one starts again",
              b.swing.travel() <= 25.5f &&
                  b.swing.MayHit(80.0f) ==
                      (b.swing.travel() >= kThrust &&
                       std::fmax(b.swing.hand(), b.swing.thrustHand()) >= kThrustHand));
    }
    {
        // A wobbly stab: forward, a little to the side, forward again. It adds up.
        const float side[3] = {0.0f, 150.0f, 0.0f}, slant[3] = {450.0f, 120.0f, 0.0f};
        Straightly w;
        w.Move(none, 4);
        w.Move(forward, 2);
        w.Move(slant, 1);
        w.Move(side, 1);
        w.Move(forward, 3);
        Check("thrust: a wobbly stab still adds up", w.swing.thrust() && w.swing.travel() >= 20.0f);
        w.Move(back, 1);
        Check("thrust: pulling back starts it again", w.swing.travel() == 0.0f);
    }
    Straightly edge;  // under 15 cm, and past it
    edge.Move(none, 4);
    edge.Move(forward, 2);
    Check("thrust: not at 10 cm", !edge.swing.MayHit(50.0f));
    edge.Move(forward, 3);
    Check("thrust: at 25 cm", edge.swing.MayHit(50.0f));
    // Some to the side is still a thrust. More to the side than forward is a cut.
    for (const float turn : {0.0f, 30.0f, 44.0f, 46.0f, 60.0f, 90.0f}) {
        for (const float way : {1.0f, -1.0f}) {
            const float r = turn / 57.29578f;
            const float move[3] = {450.0f * std::cos(r) * way, 450.0f * std::sin(r), 0.0f};
            Straightly b;
            b.Move(none, 4);
            b.Move(move, 4);
            Check("thrust: up to 45 degrees, and cuts from there on",
                  b.swing.thrust() == (turn < 45.0f));
            // After a rest, the first place looks too slow: the swing starts at the second.
            Check("cut: 15 cm is only a flick", std::fabs(b.swing.swept() - 15.0f) < 0.1f &&
                                                    !b.swing.MayHit(-60.0f));
            b.Move(move, 4);
            Check("cut: so is 35 cm", std::fabs(b.swing.swept() - 35.0f) < 0.1f &&
                                          !b.swing.MayHit(-60.0f));
            b.Move(move, 8);
            Check("cut: and 75 cm", std::fabs(b.swing.swept() - 75.0f) < 0.1f &&
                                         !b.swing.MayHit(-60.0f));
            b.Move(move, 2);
            Check("cut: 85 cm may hit, with the long reach too, and a thrust may not",
                  b.swing.MayHit(-60.0f) == (turn > 45.0f));
        }
    }
    // A slash, as before, turns round the hilt: it is never a thrust.
    Blade slash;
    slash.arm = 45.0f;
    slash.Move(0.0f, 4);
    bool cut = true;
    int first = 0;
    for (int i = 1; i <= 40; ++i) {  // 8.9 cm an update, and the swing starts at the second
        slash.Move(800.0f, 1);
        const bool may = slash.swing.MayHit(-60.0f);
        if (may && !first) first = i;
        cut = cut && !slash.swing.thrust() && (may == (first && i >= first));
    }
    Check("cut: a slash is one, from 85 cm on", cut && first >= 10 && first <= 13);
    slash.Move(0.0f, 12);
    slash.Move(-800.0f, first - 1);
    Check("cut: the swing back needs its own 85 cm",
          slash.swing.active() && !slash.swing.MayHit(0.0f));
    slash.Move(-800.0f, 1);
    Check("cut: and then it may", slash.swing.MayHit(0.0f));
    Blade slow;  // too slow for a swing, and then a flick
    slow.Move(0.0f, 4);
    slow.Move(250.0f, 60);
    Check("cut: what is too slow for a swing does not count", slow.swing.swept() == 0.0f);
    slow.Move(450.0f, 4);
    Check("cut: so a flick after it is still a flick",
          slow.swing.active() && !slow.swing.MayHit(0.0f));
    slow.swing.Stop();
    Check("cut: not after it was put away", slow.swing.swept() == 0.0f);
    // After a rest, or when it is put away, the way before it does not count.
    Straightly rest;
    rest.Move(none, 4);
    rest.Move(forward, 2);
    rest.Move(none, 12);
    Check("thrust: a rest ends it", rest.swing.travel() == 0.0f && !rest.swing.thrust());
    rest.Move(forward, 2);
    Check("thrust: 10 and 10 cm with a rest in between are two pokes",
          !rest.swing.MayHit(80.0f));
    rest.Move(forward, 5);
    rest.swing.Stop();
    Check("thrust: not after it was put away",
          rest.swing.travel() == 0.0f && !rest.swing.thrust());
}

// Thrusts that did not land in bouts 80 to 104, and what must still not land (2026-12-03).
void TestEasierThrust() {
    const float none[3] = {}, side[3] = {0.0f, 450.0f, 0.0f};
    const float slow[3] = {200.0f, 0.0f, 0.0f}, fast[3] = {450.0f, 0.0f, 0.0f};
    const float back[3] = {-450.0f, 0.0f, 0.0f};
    {
        // Bout 84, 12:02:17: a thrust that starts below kStart, so its stroke starts late:
        // 24 cm forward, the tip 61 cm in him, but 10 cm by the hand since the stroke began.
        Straightly b;
        b.Move(none, 4);
        b.Move(slow, 6);  // 13 cm, too slow for a swing
        Check("easier thrust: no swing yet", !b.swing.active());
        b.Move(fast, 2);  // 10 cm more, in a swing
        Check("easier thrust: the stroke began late",
              b.swing.active() && b.swing.thrust() && b.swing.travel() > 22.0f &&
                  b.swing.hand() < kThrustHand && b.swing.thrustHand() > 22.0f);
        const Judged in = b.swing.Judge(61.0f);
        Check("easier thrust: the hand counts from where the thrust began",
              in.stroke == Stroke::Thrust && in.lateStroke && !in.reach && !in.sideways);
        // Then the hand wobbles to the side, the tip in him: before, a cut, and a flick.
        b.Move(side, 1);
        const Judged wobble = b.swing.Judge(61.0f);
        Check("easier thrust: still the thrust when its tip goes sideways in him",
              !b.swing.thrust() && b.swing.swept() < kCutRunning &&
                  wobble.stroke == Stroke::Thrust && wobble.sideways);
        Check("easier thrust: but only with the tip in him",
              b.swing.Judge(kDeep - 0.1f).stroke == Stroke::None &&
                  !b.swing.MayHit(-20.0f) && !b.swing.MayHit(kNan));
        // Pulled out: nothing, also when the hand then goes sideways with the tip in him.
        b.Move(back, 2);
        b.Move(side, 1);
        Check("easier thrust: not when it was pulled out",
              b.swing.travel() == 0.0f && !b.swing.MayHit(61.0f));
    }
    {
        // Bout 98, 15:41:13 (the bear): 17 cm forward, 8 by the hand since the stroke began,
        // 49 cm in him, judged as a cut of 27 cm. Jin died 54 ms later.
        const float push[3] = {400.0f, 0.0f, 0.0f};
        Straightly b;
        b.Move(none, 4);
        b.Move(slow, 4);
        b.Move(push, 2);
        b.Move(side, 1);
        Check("easier thrust: the bear's",
              b.swing.travel() > 16.0f && b.swing.hand() < kThrustHand &&
                  b.swing.Judge(49.0f).stroke == Stroke::Thrust);
    }
    {
        // Bouts 80 to 104: a thrust had to be 7 cm in him; a cut reaches 90 cm past its tip.
        // A thrust of 20 cm now lands with its tip up to 30 cm short.
        Straightly b;
        b.Move(none, 4);
        b.Move(fast, 4);
        const Judged shy = b.swing.Judge(-25.0f);
        Check("easier thrust: its tip 25 cm short of him",
              shy.stroke == Stroke::Thrust && shy.reach && !shy.lateStroke);
        Check("easier thrust: 7 cm in him is no news", !b.swing.Judge(7.0f).reach);
        Check("easier thrust: but not 31 cm short", !b.swing.MayHit(-31.0f));
    }
    {
        // Bout 84, 12:01:55: 1 and 9 cm forward with the tip 29 and 88 cm in him. Still pokes.
        Straightly b;
        b.Move(none, 4);
        b.Move(fast, 2);
        Check("easier thrust: a poke of 10 cm in him is still a poke",
              b.swing.thrust() && b.swing.travel() < kThrust && !b.swing.MayHit(88.0f));
        b.Move(side, 1);
        Check("easier thrust: and so is its wobble", !b.swing.MayHit(88.0f));
    }
    {
        // Holding the blade out while Jin walks into him: in Jin's space it hardly moves.
        Straightly b;
        bool may = false;
        for (int n = 0; n < 90; ++n) {
            const float shake = (n % 3 == 0 ? 0.03f : n % 3 == 1 ? -0.02f : -0.01f) / kDt;
            const float jitter[3] = {shake, -shake, 0.5f * shake};
            b.Move(jitter, 1);
            may = may || b.swing.MayHit(80.0f) || b.swing.active();
        }
        Check("easier thrust: a blade held out never thrusts", !may && b.swing.travel() < 1.0f);
    }
    {
        // A slow push forward, slower than the end of a swing, and then a quick jab of 10 cm:
        // the push is a rest, and the jab only a poke.
        const float drift[3] = {100.0f, 0.0f, 0.0f};
        Straightly b;
        b.Move(none, 4);
        b.Move(drift, 45);  // 50 cm in 0.5 s
        b.Move(fast, 2);
        Check("easier thrust: a slow push does not add up",
              b.swing.active() && b.swing.travel() < kThrust && !b.swing.MayHit(80.0f));
        // A thrust, a slow stretch, and another 10 cm: two pokes.
        Straightly c;
        c.Move(none, 4);
        c.Move(fast, 2);
        c.Move(drift, 9);
        c.Move(fast, 2);
        Check("easier thrust: a slow stretch is a rest",
              c.swing.travel() < kThrust && !c.swing.MayHit(80.0f));
    }
}

// Shaking the controller, however fast and however long, is not a cut.
void TestShake() {
    for (const int images : {1, 2}) {
        for (const float tip : {700.0f, 2000.0f, 3500.0f}) {
            // Only the wrist: up to 78 cm at the tip each way, and 5 cm at the hand.
            Blade wrist;
            wrist.Move(0.0f, 4);
            bool may = false, active = false;
            for (int n = 0; n < 60; ++n) {
                wrist.Move(n % 2 == 0 ? tip : -tip, 2 * images, images);
                may = may || wrist.swing.MayHit(80.0f) || wrist.swing.MayHit(-60.0f);
                active = active || wrist.swing.active();
            }
            Check("shake: the wrist is fast enough for a swing", active);
            Check("shake: the wrist never hits", !may);
            Check("shake: each way is a stroke of its own", wrist.swing.number() > 40);
        }
        // All of the hand, 40 cm each way.
        const float side[3] = {0.0f, 1800.0f, 0.0f}, back[3] = {0.0f, -1800.0f, 0.0f};
        Straightly hand;
        bool may = false;
        for (int n = 0; n < 60; ++n) {
            hand.Move(n % 2 == 0 ? side : back, 2, images);
            may = may || hand.swing.MayHit(-60.0f);
        }
        Check("shake: 40 cm each way never adds up", !may && hand.swing.swept() < 41.0f);
    }
    // The wrist, far enough for one cut: it needs the hand.
    Blade wrist;
    wrist.Move(0.0f, 4);
    wrist.Move(900.0f, 18);
    Check("shake: 140 cm by the wrist alone is not a cut",
          wrist.swing.swept() > 135.0f && wrist.swing.hand() < 10.0f &&
              !wrist.swing.MayHit(0.0f));
    Blade arm;
    arm.arm = 45.0f;
    arm.Move(0.0f, 4);
    arm.Move(900.0f, 18);
    Check("shake: with the arm it is one", arm.swing.hand() > 30.0f && arm.swing.MayHit(0.0f));
    // All the way round is still one stroke, and it keeps how far it got.
    Blade round;
    round.arm = 45.0f;
    round.Move(0.0f, 4);
    round.Move(1500.0f, 60);
    Check("shake: a circle is one stroke", round.swing.number() == 1 && round.swing.MayHit(0.0f));
    // Nearly back where it started (833 cm of the 817 cm round): what it reached still counts.
    Blade closed;
    closed.arm = 45.0f;
    closed.Move(0.0f, 4);
    closed.Move(1500.0f, 50);
    Check("shake: a whole circle keeps how far it got",
          closed.swing.number() == 1 && closed.swing.swept() > 250.0f &&
              closed.swing.MayHit(0.0f));
    // One swing hits each target once, also when it lasts longer than the pause.
    Blade longer;
    longer.arm = 45.0f;
    longer.Move(0.0f, 4);
    longer.Move(1500.0f, 8);
    Check("again: a long swing hits", longer.swing.Hit(7, kPoints - 1));
    longer.Move(1500.0f, 45);  // 0.5 s
    Check("again: and only once",
          longer.swing.number() == 1 && !longer.swing.Hit(7, kPoints - 1) &&
              longer.swing.Hit(8, kPoints - 1));
    // Small circles with all of the hand: no turn is sharp, so it is one stroke. It is fast,
    // and goes a long way, but never gets further than 40 cm.
    for (const float speed : {450.0f, 900.0f}) {
        Straightly small;
        bool may = false;
        float angle = 0.0f;
        for (int n = 0; n < 200; ++n) {
            angle += speed * kDt / 20.0f;
            const float move[3] = {0.0f, speed * std::cos(angle), speed * std::sin(angle)};
            small.Move(move, 1);
            may = may || small.swing.MayHit(-60.0f);
        }
        Check("shake: small circles are one stroke",
              small.swing.active() && small.swing.number() == 1);
        Check("shake: and never a cut", !may && small.swing.swept() < 45.0f);
    }
    // A turn of less than 90 degrees is too. More than that is not.
    for (const float turn : {80.0f, 100.0f}) {
        const float r = turn / 57.29578f;
        const float first[3] = {0.0f, 900.0f, 0.0f};
        const float then[3] = {0.0f, 900.0f * std::cos(r), 900.0f * std::sin(r)};
        Straightly b;
        b.Move(first, 14);
        b.Move(then, 1);
        Check("shake: a turn of more than 90 degrees is a new stroke",
              b.swing.active() && b.swing.number() == (turn < 90.0f ? 1u : 2u) &&
                  b.swing.MayHit(-60.0f) == (turn < 90.0f));
    }
    // Many targets: the pause is for each of them, and the oldest is forgotten first.
    Straightly many;
    const float side[3] = {0.0f, 900.0f, 0.0f};
    many.Move(side, 8);
    Check("again: one", many.swing.Hit(1, 8) && !many.swing.Hit(1, 8));
    many.swing.Stop();
    many.Move(side, 4);
    Check("again: not in a new swing", many.swing.active() && !many.swing.Hit(1, 8));
    Check("again: another one at once", many.swing.Hit(2, 8));
    many.Move(side, 33);
    many.swing.Stop();
    many.Move(side, 4);
    Check("again: after 0.4 s", many.swing.Hit(1, 8) && many.swing.Hit(2, 8));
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
    almost.Move(290.0f, 10);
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
    Check("jump: the next number", stop.swing.number() == 2 && !stop.swing.Hit(7, kPoints - 1) &&
                                           stop.swing.Hit(9, kPoints - 1));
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

float Length(const float a[3], const float b[3]) {
    const float d[3] = {a[0] - b[0], a[1] - b[1], a[2] - b[2]};
    return std::sqrt(d[0] * d[0] + d[1] * d[1] + d[2] * d[2]);
}

// From the hilt along `way`, 5 to 85 cm, as the mod gives it.
void Straight(const float hilt[3], const float way[3], float out[kPoints][3]) {
    for (int i = 0; i < kPoints; ++i) {
        for (int k = 0; k < 3; ++k) {
            out[i][k] = hilt[k] + way[k] * (5.0f + 10.0f * static_cast<float>(i));
        }
    }
}

// Whether any ray passes within `radius` of a point.
bool Meets(const Ray* rays, int count, const float at[3], float radius) {
    for (int n = 0; n < count; ++n) {
        float d[3], to[3], size = 0.0f, dot = 0.0f;
        for (int k = 0; k < 3; ++k) {
            d[k] = rays[n].to[k] - rays[n].from[k];
            to[k] = at[k] - rays[n].from[k];
            size += d[k] * d[k];
            dot += d[k] * to[k];
        }
        const float t = size > 1.0e-6f ? std::fmax(0.0f, std::fmin(1.0f, dot / size)) : 0.0f;
        const float near_[3] = {rays[n].from[0] + d[0] * t, rays[n].from[1] + d[1] * t,
                                rays[n].from[2] + d[2] * t};
        if (Length(near_, at) <= radius) {
            return true;
        }
    }
    return false;
}

void TestReach() {
    const float hilt[3] = {100.0f, 200.0f, 120.0f}, forward[3] = {1.0f, 0.0f, 0.0f};
    float now[kPoints][3], extended[kReach][3];
    Straight(hilt, forward, now);
    Check("reach: can be extended", Extend(now, extended));
    Check("reach: the drawn part stays the same", std::memcmp(extended, now, sizeof(now)) == 0);
    Check("reach: 90 cm further", std::fabs(extended[kReach - 1][0] - (185.0f + 90.0f)) < 0.01f &&
                                       std::fabs(extended[kReach - 1][1] - 200.0f) < 0.01f);
    for (int i = 1; i < kReach; ++i) {
        Check("reach: without a big gap", Length(extended[i], extended[i - 1]) < 15.1f);
    }
    // A cut to the left, one down, one askew, and a thrust.
    const float moves[4][3] = {{0, 20, 0}, {0, 0, -20}, {3, 14, -14}, {20, 0, 0}};
    for (int m = 0; m < 4; ++m) {
        const bool thrust = m == 3;
        float last[kPoints][3];
        Straight(hilt, forward, now);
        for (int i = 0; i < kPoints; ++i) {
            for (int k = 0; k < 3; ++k) {
                last[i][k] = now[i][k] - moves[m][k];
            }
        }
        Ray rays[kMostRays];
        const int count = Rays(last, now, rays);
        Check("rays: all of them", count == kMostRays);
        bool good = true;
        for (int n = 0; n < count; ++n) {
            for (int k = 0; k < 3; ++k) {
                good = good && std::isfinite(rays[n].from[k] + rays[n].to[k]);
            }
            good = good && rays[n].point >= 0 && rays[n].point < kPoints;
        }
        Check("rays: readable, and from the drawn blade", good);
        Check("rays: the tip first", rays[0].point == kPoints - 1 &&
                                         std::fabs(rays[0].to[0] - 275.0f) < 0.01f);
        Check("rays: the last ones for the swept part are at the hilt",
              rays[3 * kReach - 1].point == 0);
        // In the middle of what it passed, also past the tip.
        for (const float x : {150.0f, 260.0f}) {
            const float middle[3] = {x - 0.5f * moves[m][0], 200.0f - 0.5f * moves[m][1],
                                     120.0f - 0.5f * moves[m][2]};
            Check("rays: meet what it passed", Meets(rays, count, middle, 8.0f));
        }
        const float far_[3] = {292.0f, 200.0f, 120.0f};
        Check("rays: not further than that", !Meets(rays, count, far_, 10.0f));
        // 20 cm to each side, across the move. For a thrust, to all four sides.
        const float flatten = std::hypot(moves[m][1], moves[m][2]);
        const float y = thrust ? 0.0f : -moves[m][2] / flatten;
        const float z = thrust ? 1.0f : moves[m][1] / flatten;
        for (const float way : {1.0f, -1.0f}) {
            // Where it was is out of reach of the rays along where it is now. Between two
            // points, the swept rays are up to 7.5 cm away, so these are at points.
            for (const float x : {135.0f, 275.0f}) {
                const float was[3] = {x - moves[m][0], 200.0f - moves[m][1],
                                      120.0f - moves[m][2]};
                const float beside[3] = {was[0], was[1] + y * way * 20.0f,
                                         was[2] + z * way * 20.0f};
                Check("rays: from where it was", thrust || Meets(rays, count, was, 1.0f));
                Check("rays: and to both sides of that",
                      thrust || Meets(rays, count, beside, 1.0f));
            }
            for (const float x : {140.0f, 265.0f}) {
                const float side[3] = {x, 200.0f + y * way * 20.0f, 120.0f + z * way * 20.0f};
                const float out[3] = {x, 200.0f + y * way * 32.0f, 120.0f + z * way * 32.0f};
                Check("rays: 20 cm to each side", Meets(rays, count, side, 1.0f));
                Check("rays: and no wider", !Meets(rays, count, out, 11.0f));
            }
            if (thrust) {
                const float other[3] = {160.0f, 200.0f + way * 20.0f, 120.0f};
                Check("rays: to all four sides in a thrust", Meets(rays, count, other, 1.0f));
            }
        }
    }
    // A blade without a length, or unreadable.
    float none[kPoints][3] = {}, bad[kPoints][3];
    Ray rays[kMostRays];
    Check("rays: none without a blade", Rays(none, now, rays) == 0 && Rays(now, none, rays) == 0);
    Straight(hilt, forward, bad);
    bad[kPoints - 1][1] = std::numeric_limits<float>::quiet_NaN();
    Check("rays: none for an unreadable one", Rays(now, bad, rays) == 0);
    bad[kPoints - 1][1] = std::numeric_limits<float>::infinity();
    Check("rays: none for one without an end", Rays(now, bad, rays) == 0);
    // One that does not move still has the rays along it.
    Check("rays: one that does not move", Rays(now, now, rays) == kMostRays);
    const float along[3] = {212.0f, 200.0f, 120.0f};
    Check("rays: along it, past the tip", Meets(rays, kMostRays, along, 1.0f));
    const float at[3] = {171.0f, 203.0f, 118.0f}, past[3] = {240.0f, 200.0f, 120.0f};
    Check("nearest: on the blade", Nearest(now, at) == 7);
    Check("nearest: past the tip it is the tip", Nearest(now, past) == kPoints - 1);
}

}  // namespace

// Damage by how hard and where (damage_by_hit.txt).
void TestDamage() {
    using namespace tsv::damage;
    Check("damage: a firm cut to the body is the weapon's own",
          std::fabs(Amount(25.0f, 2500.0f, 110.0f) - 25.0f) < 0.01f);
    Check("damage: a light one 0.6 of it",
          std::fabs(Amount(25.0f, 1000.0f, 110.0f) - 15.0f) < 0.01f &&
              std::fabs(Amount(25.0f, 300.0f, 110.0f) - 15.0f) < 0.01f);
    Check("damage: a hard one 1.5, and no more",
          std::fabs(Amount(25.0f, 5000.0f, 110.0f) - 37.5f) < 0.01f &&
              std::fabs(Amount(25.0f, 9000.0f, 110.0f) - 37.5f) < 0.01f);
    Check("damage: it rises with speed",
          Amount(25.0f, 1500.0f, 110.0f) < Amount(25.0f, 2000.0f, 110.0f) &&
              Amount(25.0f, 3000.0f, 110.0f) < Amount(25.0f, 4000.0f, 110.0f));
    Check("damage: the head takes twice", std::fabs(Amount(25.0f, 2500.0f, 170.0f) - 50.0f) < 0.01f);
    Check("damage: the neck is still the body", PartAt(153.0f) == Part::Body);
    Check("damage: the legs three quarters",
          std::fabs(Amount(25.0f, 2500.0f, 50.0f) - 18.75f) < 0.01f);
    Check("damage: the parts' edges", PartAt(159.9f) == Part::Body && PartAt(160.0f) == Part::Head &&
                                          PartAt(84.9f) == Part::Legs && PartAt(85.0f) == Part::Body);
    Check("damage: not a number is the body, and the lightest",
          PartAt(kNan) == Part::Body && std::fabs(Amount(25.0f, kNan, kNan) - 15.0f) < 0.01f);
    Check("damage: always at least 1",
          Amount(0.0f, 2500.0f, 110.0f) == 1.0f && Amount(kNan, 2500.0f, 110.0f) == 1.0f);
}

// Combat pace and the finisher pull (CombatPace.h).
void TestCombatPace() {
    using namespace tsv::combatpace;
    const float dt = 1.0f / 60.0f;
    {
        Pace pace;
        float step[2] = {0.0f, 0.0f};
        for (int i = 0; i < 120; ++i) {
            step[0] = 150.0f * dt;
            step[1] = 0.0f;
            pace.Update(step, dt, 1.0f, true, true);
        }
        Check("pace: a 1.5 m/s combat walk becomes 4.5 m/s", std::fabs(step[0] / dt - 450.0f) < 5.0f &&
                                                              std::fabs(step[1]) < 1e-6f);
    }
    {
        Pace pace;
        float step[2] = {0.0f, 0.0f};
        step[0] = 150.0f * dt;
        pace.Update(step, dt, 1.0f, true, true);
        Check("pace: eased in, not at once", step[0] / dt > 150.0f && step[0] / dt < 300.0f);
    }
    {
        Pace pace;
        float step[2];
        for (int i = 0; i < 120; ++i) {
            step[0] = 0.0f;
            step[1] = 150.0f * dt;
            pace.Update(step, dt, 0.5f, true, true);
        }
        Check("pace: half the stick, half the pace", std::fabs(step[1] / dt - 225.0f) < 5.0f);
    }
    {
        Pace pace;
        float step[2];
        for (int i = 0; i < 120; ++i) {
            step[0] = 100.0f * dt;
            step[1] = 0.0f;
            pace.Update(step, dt, 1.0f, true, true);
        }
        Check("pace: at most 3 times", std::fabs(step[0] / dt - 300.0f) < 5.0f);
    }
    {
        Pace pace;
        float step[2];
        for (int i = 0; i < 120; ++i) {
            step[0] = 150.0f * dt;
            step[1] = 0.0f;
            pace.Update(step, dt, 1.0f, true, true);
        }
        step[0] = 600.0f * dt;
        pace.Update(step, dt, 1.0f, true, true);
        Check("pace: a dodge is left alone, even while easing", std::fabs(step[0] / dt - 600.0f) < 0.5f);
    }
    {
        Pace calm, busy, still, idle;
        float a[2] = {150.0f * dt, 0.0f}, b[2] = {150.0f * dt, 0.0f};
        float c[2] = {5.0f * dt, 0.0f}, d[2] = {150.0f * dt, 0.0f};
        for (int i = 0; i < 60; ++i) {
            a[0] = b[0] = d[0] = 150.0f * dt;
            c[0] = 5.0f * dt;
            calm.Update(a, dt, 1.0f, false, true);
            busy.Update(b, dt, 1.0f, true, false);
            still.Update(c, dt, 1.0f, true, true);
            idle.Update(d, dt, 0.1f, true, true);
        }
        Check("pace: not out of combat", std::fabs(a[0] / dt - 150.0f) < 0.5f);
        Check("pace: not in a finisher or on the horse", std::fabs(b[0] / dt - 150.0f) < 0.5f);
        Check("pace: not standing", std::fabs(c[0] / dt - 5.0f) < 0.5f);
        Check("pace: not without the stick", std::fabs(d[0] / dt - 150.0f) < 0.5f);
    }
    {
        Pace pace;
        float step[2] = {kNan, 0.0f};
        pace.Update(step, dt, kNan, true, true);
        Check("pace: not a number changes nothing", pace.scale() == 1.0f);
    }
    // 2026-12-02: the game's own steps jump from frame to frame. Judged by the frame, each
    // jump set the stretch back to 1, and in two fights it never got past 1.25.
    {
        Pace pace;
        const float game = 1.0f / 120.0f;
        double moved = 0.0, time = 0.0;
        for (int i = 0; i < 480; ++i) {
            float step[2] = {(i % 2 ? 300.0f : 0.0f) * game, 0.0f};  // every other frame
            pace.Update(step, game, 1.0f, true, true);
            if (i >= 240) {
                moved += step[0];
                time += game;
            }
        }
        Check("pace: moved only every other frame, still 4.5 m/s",
              std::fabs(moved / time - 450.0) < 15.0);
    }
    {
        // Backing away at 150 cm/s, with the frames' times uneven (single frames of 273
        // and 103 cm/s by the clock), a frame without a move and one that catches up.
        Pace pace;
        const float game = 1.0f / 120.0f;
        const float times[10] = {1.0f, 1.0f, 0.55f, 1.45f, 1.0f, 1.0f, 1.0f, 0.6f, 1.4f, 1.0f};
        const float moves[10] = {1.0f, 1.0f, 1.0f, 1.0f, 0.0f, 2.0f, 1.0f, 1.0f, 1.0f, 1.0f};
        double moved = 0.0, time = 0.0;
        bool kept = true;
        for (int i = 0; i < 600; ++i) {
            float step[2] = {0.0f, -150.0f * game * moves[i % 10]};
            pace.Update(step, game * times[i % 10], 1.0f, true, true);
            if (i >= 300) {
                moved -= step[1];
                time += game * times[i % 10];
                kept = kept && pace.scale() > 2.5f;
            }
        }
        Check("pace: uneven frames keep the stretch", kept);
        Check("pace: uneven frames, still 4.5 m/s", std::fabs(moved / time - 450.0) < 15.0);
    }
    {
        Pace pace;
        double moved = 0.0, time = 0.0;
        for (int i = 0; i < 240; ++i) {
            const float half = 75.0f * dt;  // the frame's move, in two updates
            float a[2] = {half, 0.0f}, b[2] = {half, 0.0f};
            pace.Update(a, dt - 0.00001f, 1.0f, true, true);
            pace.Update(b, 0.00001f, 1.0f, true, true);
            if (i >= 120) {
                moved += a[0] + b[0];
                time += dt;
            }
        }
        Check("pace: two updates in a frame are one frame's move",
              std::fabs(moved / time - 450.0) < 15.0);
    }
    {
        Pace pace;
        float step[2];
        for (int i = 0; i < 120; ++i) {
            step[0] = 150.0f * dt;
            step[1] = 0.0f;
            pace.Update(step, dt, 1.0f, true, true);
        }
        bool alone = true;
        for (int i = 0; i < 30; ++i) {
            step[0] = 700.0f * dt;
            step[1] = 0.0f;
            pace.Update(step, dt, 1.0f, true, true);
            alone = alone && std::fabs(step[0] / dt - 700.0f) < 0.5f;
        }
        Check("pace: a whole dodge from a stretched walk is left alone", alone);
        for (int i = 0; i < 120; ++i) {
            step[0] = 150.0f * dt;
            step[1] = 0.0f;
            pace.Update(step, dt, 1.0f, true, true);
        }
        Check("pace: after it, the stretch comes back", std::fabs(step[0] / dt - 450.0f) < 5.0f);
    }
    {
        Pace pace;
        float step[2] = {2000.0f, 0.0f};
        pace.Update(step, dt, 1.0f, true, true);
        Check("pace: a jump of the game's (a load) is left alone", step[0] == 2000.0f &&
                                                                    pace.speed() == 0.0f);
    }
    {
        const float jin[2] = {0.0f, 0.0f}, near[2] = {800.0f, 600.0f}, far[2] = {2000.0f, 0.0f};
        const float bad[2] = {kNan, 0.0f};
        Check("fight: an enemy 10 m away who attacked 2 s ago", FoeNear(2.0f, jin, near));
        Check("fight: not 9 s later", !FoeNear(9.0f, jin, near));
        Check("fight: not 20 m away", !FoeNear(1.0f, jin, far));
        Check("fight: not a number is no fight", !FoeNear(kNan, jin, near) &&
                                                    !FoeNear(1.0f, jin, bad) &&
                                                    !FoeNear(-1.0f, jin, near));
    }
    {
        const float jin[2] = {0.0f, 0.0f}, foe[2] = {300.0f, 0.0f};
        float j[2], f[2];
        Pull(jin, foe, dt, true, j, f);
        Check("pull: toward each other, half each", j[0] > 0.0f && f[0] < 0.0f &&
                                                       std::fabs(j[0] + f[0]) < 1e-4f &&
                                                       std::fabs(j[1]) < 1e-6f);
        Check("pull: no faster than 6 m/s", (j[0] - f[0]) / dt <= kPullFastest + 0.5f);
        Pull(jin, foe, dt, false, j, f);
        Check("pull: Jin all the way if the enemy cannot be moved", j[0] > 0.0f && f[0] == 0.0f);
        float a[2] = {0.0f, 0.0f}, b[2] = {300.0f, 0.0f};
        for (int i = 0; i < 300; ++i) {
            Pull(a, b, dt, true, j, f);
            a[0] += j[0];
            b[0] += f[0];
        }
        Check("pull: they meet at kContact, and stop", std::fabs(b[0] - a[0] - kContact) < 0.5f &&
                                                          b[0] - a[0] >= kContact - 1e-3f);
        const float near[2] = {100.0f, 0.0f};
        Pull(jin, near, dt, true, j, f);
        Check("pull: nothing once they are close", j[0] == 0.0f && f[0] == 0.0f);
        const float bad[2] = {kNan, 0.0f};
        Pull(jin, bad, dt, true, j, f);
        Check("pull: not a number, nothing", j[0] == 0.0f && f[0] == 0.0f);
    }
    // Bouts 95 and 96: when the game took his body the stretch eased out over half a second,
    // and the game's paired alignment was made up to three times as long.
    {
        Pace pace;
        float step[2];
        for (int i = 0; i < 120; ++i) {
            step[0] = 150.0f * dt;
            step[1] = 0.0f;
            pace.Update(step, dt, 1.0f, true, true);
        }
        Check("pace: stretched before the hand-over", pace.scale() > 2.9f);
        step[0] = 150.0f * dt;
        step[1] = 0.0f;
        const float used = pace.Update(step, dt, 1.0f, true, false);
        Check("pace: the game takes his body: its step as it is, at once",
              used == 1.0f && pace.scale() == 1.0f && std::fabs(step[0] / dt - 150.0f) < 1e-3f);
        bool kept = true;
        for (int i = 0; i < 30; ++i) {  // half a second of a pair's alignment, the stick held
            step[0] = 0.0f;
            step[1] = 120.0f * dt;
            pace.Update(step, dt, 1.0f, true, false);
            kept = kept && std::fabs(step[1] / dt - 120.0f) < 1e-3f;
        }
        Check("pace: never stretched while the game has him", kept);
        step[0] = 150.0f * dt;
        step[1] = 0.0f;
        pace.Update(step, dt, 1.0f, true, true);
        Check("pace: free again, eased in from 1, not at once",
              step[0] / dt > 150.0f && step[0] / dt < 300.0f);
        for (int i = 0; i < 120; ++i) {
            step[0] = 150.0f * dt;
            step[1] = 0.0f;
            pace.Update(step, dt, 1.0f, true, true);
        }
        Check("pace: and back to the player's pace", std::fabs(step[0] / dt - 450.0f) < 5.0f);
    }
    {
        PairPause pause;
        Check("pair pause: none at first", !pause.Update(false, false, dt) && !pause.game());
        Check("pair pause: a pair the arbiter follows", pause.Update(true, false, dt));
        Check("pair pause: his own pair state", pause.Update(false, true, dt));
        Check("pair pause: both", pause.Update(true, true, dt));
        for (int i = 0; i < 30; ++i) {
            pause.Update(false, true, dt);
        }
        // From the update after the first: 32 updates of dt.
        Check("pair pause: it counts how long the game moved him",
              std::fabs(pause.gameTime() - 32.0f * dt) < 1e-3f);
        Check("pair pause: let go, and the time is kept for the log",
              !pause.Update(false, false, dt) && !pause.game() &&
                  std::fabs(pause.gameTime() - 32.0f * dt) < 1e-3f);
    }
    {
        PairPause pause;
        bool held = true;
        const int frames = static_cast<int>(kMostPairPause / dt) - 2;
        for (int i = 0; i < frames; ++i) {
            held = held && pause.Update(false, true, dt);
        }
        Check("pair pause: a long pair of the game's still pauses", held && !pause.stale());
        for (int i = 0; i < 10; ++i) {
            pause.Update(false, true, dt);
        }
        Check("pair pause: a pair state left set past the most is stale: his own moves again",
              pause.stale() && !pause.game() && !pause.Update(false, true, dt));
        Check("pair pause: a pair the arbiter follows still counts then",
              pause.Update(true, true, dt) && pause.stale());
        Check("pair pause: once it clears, a new pair pauses again",
              !pause.Update(false, false, dt) && pause.Update(false, true, dt) && !pause.stale());
    }
    {
        PairPause pause;
        pause.Update(false, true, dt);
        Check("pair pause: a gap or a load does not count toward stale",
              pause.Update(false, true, 5.0f) && !pause.stale() && pause.gameTime() == 0.0f);
        Check("pair pause: not a number is no time", pause.Update(false, true, kNan) &&
                                                        !pause.stale());
    }
}

// Which hits were meant (Swing.h Meant), from the log of 2026-12-02.
void TestMeant() {
    using tsv::swing::Meant;
    const unsigned long long never = ~0ULL;
    Check("meant: a firm cut", Meant(1034.0f, false, never, false));
    Check("meant: a swing at 600 cm/s lands", Meant(600.0f, false, never, false));
    Check("meant: not a drift at 400", !Meant(400.0f, false, never, false));
    Check("meant: not 372 cm/s just after a guard", !Meant(372.0f, false, 580, false) &&
                                                       !Meant(945.0f, false, 300, false));
    Check("meant: not even a hard cut right after a guard", !Meant(3212.0f, false, 180, false) &&
                                                         !Meant(3019.0f, true, 240, false));
    Check("meant: a hard cut later in the guard's 700 ms lands (bout 81)",
          Meant(3899.0f, false, 400, false) && Meant(5430.0f, false, 650, false) &&
              Meant(3019.0f, true, 630, false) && !Meant(800.0f, false, 400, false));
    Check("meant: a hard cut once the guard is over", Meant(2647.0f, false, 800, false));
    Check("meant: a counter in the slow motion right after the guard",
          Meant(900.0f, false, 20, true));
    Check("meant: a thrust keeps the low bar", Meant(452.0f, true, never, false) &&
                                                  !Meant(200.0f, true, never, false));
    Check("meant: not a number is no hit", !Meant(kNan, false, never, false));
}

// A guard's no-hit time is only for the one it was for (bout 96: LB for 5C5B9455000, and a
// cut at 4,430 cm/s into 5C5B9482000 141 ms later was dropped).
void TestGuardFor() {
    using tsv::swing::GuardFor;
    using tsv::swing::GuardFoes;
    using tsv::swing::Meant;
    Check("guard for: the same foe, right after it, no hit",
          !Meant(4430.0f, false, 141, false, GuardFor::This) &&
              !Meant(4430.0f, true, 240, false, GuardFor::This));
    Check("guard for: another foe, right after it, a clear cut lands",
          Meant(4430.0f, false, 141, false, GuardFor::Another) &&
              Meant(1000.0f, false, 0, false, GuardFor::Another));
    Check("guard for: another foe, right after it, not a slow one",
          !Meant(600.0f, false, 141, false, GuardFor::Another) &&
              !Meant(999.0f, false, 200, false, GuardFor::Another) &&
              !Meant(600.0f, true, 141, false, GuardFor::Another));
    Check("guard for: nobody known, right after it, no hit",
          !Meant(4430.0f, false, 141, false, GuardFor::Unknown) &&
              !Meant(4430.0f, false, 141, false));
    Check("guard for: 250 to 700 ms as before, whoever it was for",
          Meant(3899.0f, false, 400, false, GuardFor::This) &&
              Meant(3899.0f, false, 400, false, GuardFor::Another) &&
              !Meant(800.0f, false, 400, false, GuardFor::This) &&
              !Meant(800.0f, false, 400, false, GuardFor::Another) &&
              !Meant(800.0f, false, 400, false, GuardFor::Unknown));
    Check("guard for: after 700 ms as before, whoever it was for",
          Meant(600.0f, false, 800, false, GuardFor::This) &&
              Meant(600.0f, false, 800, false, GuardFor::Another) &&
              Meant(600.0f, false, 800, false, GuardFor::Unknown) &&
              !Meant(400.0f, false, 800, false, GuardFor::Another));
    Check("guard for: the counter as before",
          Meant(900.0f, false, 20, true, GuardFor::This) &&
              Meant(900.0f, false, 20, true, GuardFor::Unknown));

    const uintptr_t a = 0x5C5B9455000, b = 0x5C5B9482000, c = 0x5C5B946E000;
    uintptr_t foe = 1;
    GuardFoes none;
    Check("guard foes: nothing noted, nobody known",
          none.For(a, 79821, &foe) == GuardFor::Unknown && foe == 0);
    GuardFoes foes;
    foes.Note(a, 79814);  // "parry: LB for an attack by 5C5B9455000", 7 ms before the pad
    Check("guard foes: the press was for him",
          foes.For(a, 79821, &foe) == GuardFor::This && foe == a);
    Check("guard foes: another enemy, with whom it was for",
          foes.For(b, 79821, &foe) == GuardFor::Another && foe == a);
    Check("guard foes: a block that became a parry, 40 ms later",
          foes.For(b, 79814 + 47) == GuardFor::Another &&
              foes.For(a, 79814 + 47) == GuardFor::This);
    Check("guard foes: a press long before is another guard's",
          foes.For(a, 79814 + 500, &foe) == GuardFor::Unknown && foe == 0 &&
              foes.For(b, 79814 + 500) == GuardFor::Unknown);
    Check("guard foes: noted after LB went down, it did not put it down",
          foes.For(b, 79800) == GuardFor::Unknown);
    Check("guard foes: no press, nobody known", foes.For(a, 0) == GuardFor::Unknown);
    foes.Note(b, 79900);  // LB still down: the game's guard is for him too
    Check("guard foes: a second attack while LB is down is his too",
          foes.For(b, 79821) == GuardFor::This && foes.For(a, 79821) == GuardFor::This &&
              foes.For(c, 79821, &foe) == GuardFor::Another && foe == a);
    Check("guard foes: no target, nobody known", foes.For(0, 79821) == GuardFor::Unknown);
    foes.Note(0, 79950);
    Check("guard foes: nobody noted changes nothing", foes.For(c, 79821) == GuardFor::Another);
    for (int i = 0; i < tsv::swing::kGuardFoes; ++i) {
        foes.Note(c, 90000 + i);
    }
    Check("guard foes: the oldest go", foes.For(a, 79821) == GuardFor::Unknown &&
                                           foes.For(c, 90000) == GuardFor::This);

    // The mod's own LB for a plain block is no guard of the player's (bout 160, 19:55:02.216).
    GuardFoes blocks;
    blocks.Note(a, 1000, true);
    Check("only blocks: the mod's block press", blocks.OnlyBlocks(1005));
    Check("only blocks: not a press it did not put down", !blocks.OnlyBlocks(1200) &&
                                                             !blocks.OnlyBlocks(990) &&
                                                             !blocks.OnlyBlocks(0));
    blocks.Note(b, 1002, false);  // a parry pressed with it
    Check("only blocks: a parry with it is a guard", !blocks.OnlyBlocks(1005));
    GuardFoes parries;
    parries.Note(a, 2000);
    Check("only blocks: a parry press is a guard", !parries.OnlyBlocks(2005));
    Check("only blocks: the player's own LB is a guard", !GuardFoes().OnlyBlocks(3000));
}

// Jin's own guard keeps the blade off the one it was against for 600 ms (BlockHit.cpp), and
// off another enemy only for a cut that is not clearly meant: for each way it starts.
void TestGuarding() {
    using tsv::swing::GuardFor;
    using tsv::swing::Guarding;
    using tsv::swing::GuardingFoes;
    using tsv::swing::GuardingWhy;
    using tsv::swing::MayHitWhileGuarding;
    const uintptr_t a = 0x5C5B9455000, b = 0x5C5B9482000, c = 0x5C5B946E000;
    const unsigned long long t = 79814;
    Check("guarding: none, any hit", !Guarding().on() && MayHitWhileGuarding(600.0f, false, Guarding()));
    for (const GuardingWhy why : {GuardingWhy::Parry, GuardingWhy::Met, GuardingWhy::Landed}) {
        char name[96];
        std::snprintf(name, sizeof(name), "guarding (%s):", tsv::swing::Name(why));
        GuardingFoes foes;
        foes.Start(why, a, t);
        const Guarding other = foes.For(b, t + 141);
        Check((std::string(name) + " another enemy, with whom it was against").c_str(),
              other.on() && other.guardFor == GuardFor::Another && other.foe == a &&
                  other.why == why && other.since == 141);
        Check((std::string(name) + " another enemy, a clear cut counts").c_str(),
              MayHitWhileGuarding(4430.0f, false, other) &&
                  MayHitWhileGuarding(1000.0f, false, other) &&
                  MayHitWhileGuarding(1000.0f, true, other));
        Check((std::string(name) + " another enemy, not a slow one").c_str(),
              !MayHitWhileGuarding(600.0f, false, other) &&
                  !MayHitWhileGuarding(999.0f, false, other) &&
                  !MayHitWhileGuarding(600.0f, true, other) &&
                  !MayHitWhileGuarding(kNan, false, other));
        const Guarding same = foes.For(a, t + 141);
        Check((std::string(name) + " the same enemy, no hit at first").c_str(),
              same.on() && same.guardFor == GuardFor::This &&
                  !MayHitWhileGuarding(4430.0f, false, same) &&
                  !MayHitWhileGuarding(4430.0f, false, foes.For(a, t + 149)));
        // A guard with the blade keeps him off kPhysicalNoHitMs, a parry kParryNoHitMs (all
        // of kGuardingMs until bout 237); then a clearly meant counter-cut lands (bout 160,
        // 19:55:02).
        const bool parry = why == GuardingWhy::Parry;
        const Guarding later = foes.For(a, t + 200);
        Check((std::string(name) + " the same enemy at 200 ms: a parry keeps him off, the "
                                   "blade's guard lets a clear cut through").c_str(),
              MayHitWhileGuarding(1029.0f, false, later) == !parry &&
                  tsv::swing::GuardKeepsOff(later, 1029.0f) == parry);
        Check((std::string(name) + " the same enemy past 300 ms: a clear cut lands").c_str(),
              MayHitWhileGuarding(4430.0f, false, foes.For(a, t + 599)) &&
                  MayHitWhileGuarding(1029.0f, false, foes.For(a, t + 300)) &&
                  (MayHitWhileGuarding(1029.0f, false, foes.For(a, t + 299)) == !parry));
        Check((std::string(name) + " the same enemy later: never a slow one").c_str(),
              !MayHitWhileGuarding(999.0f, false, later) &&
                  tsv::swing::GuardKeepsOff(later, 999.0f) &&
                  tsv::swing::GuardKeepsOff(later, kNan));
        // The tanto (bout 237): a short blade's clear cut is half as fast.
        const Guarding past = foes.For(a, t + 400);
        const float tanto = tsv::swing::BladeScale(26.0f);
        Check((std::string(name) + " the tanto's counter: 500 cm/s is clear, 499 is not").c_str(),
              MayHitWhileGuarding(500.0f, true, past, tanto) &&
                  !MayHitWhileGuarding(499.0f, true, past, tanto) &&
                  !MayHitWhileGuarding(500.0f, true, past) &&
                  tsv::swing::GuardKeepsOff(foes.For(a, t + 100), 5000.0f, tanto));
        GuardingFoes nobody;
        nobody.Start(why, 0, t);
        const Guarding unknown = nobody.For(b, t + 141);
        Check((std::string(name) + " nobody known, no hit").c_str(),
              unknown.on() && unknown.guardFor == GuardFor::Unknown &&
                  !MayHitWhileGuarding(4430.0f, false, unknown));
        Check((std::string(name) + " over after 600 ms, for everyone").c_str(),
              !foes.For(a, t + 600).on() && MayHitWhileGuarding(600.0f, false, foes.For(a, t + 600)) &&
                  MayHitWhileGuarding(600.0f, false, nobody.For(b, t + 600)));
    }
    GuardingFoes foes;
    foes.Start(GuardingWhy::Parry, a, t);
    foes.Start(GuardingWhy::Met, b, t + 100);
    const Guarding third = foes.For(c, t + 200);
    Check("guarding: two at once, each is kept off",
          foes.For(a, t + 200).guardFor == GuardFor::This &&
              foes.For(b, t + 200).guardFor == GuardFor::This &&
              foes.For(a, t + 200).since == 200 && foes.For(b, t + 200).since == 100);
    Check("guarding: two at once, a third by the newest",
          third.guardFor == GuardFor::Another && third.foe == b && third.why == GuardingWhy::Met &&
              third.since == 100);
    Check("guarding: the first is over, the second goes on",
          foes.For(a, t + 650).guardFor == GuardFor::Another && foes.For(a, t + 650).foe == b &&
              !foes.For(c, t + 700).on());
    Check("guarding: no target, nobody known",
          foes.For(0, t + 200).guardFor == GuardFor::Unknown);
    foes.Start(GuardingWhy::Landed, 0, t + 150);
    Check("guarding: one against nobody known keeps everyone off",
          foes.For(c, t + 200).guardFor == GuardFor::Unknown &&
              !MayHitWhileGuarding(4430.0f, false, foes.For(c, t + 200)) &&
              foes.For(a, t + 200).guardFor == GuardFor::This);
    // Bout 96 with a parry: LB for 9455 and Jin's guard against him; the cut into 9482.
    GuardFoes pressed;
    pressed.Note(a, t);
    GuardingFoes parry;
    parry.Start(GuardingWhy::Parry, a, t);
    const unsigned long long press = t + 7, now = press + 141;
    const GuardFor pressFor = pressed.For(b, press);
    Check("guarding: bout 96 with a parry, the clear cut into the other counts",
          tsv::swing::Meant(4430.0f, false, now - press, false, pressFor) &&
              MayHitWhileGuarding(4430.0f, false, parry.For(b, now)));
    Check("guarding: bout 96 with a parry, not into the one parried",
          !tsv::swing::Meant(4430.0f, false, now - press, false, pressed.For(a, press)) &&
              !MayHitWhileGuarding(4430.0f, false, parry.For(a, now)));
}

void TestBladeScale() {
    using tsv::swing::BladeScale;
    using tsv::swing::GuardedTouch;
    Check("blade scale: a katana (75 cm) and longer keep the gates",
          BladeScale(75.0f) == 1.0f && BladeScale(60.0f) == 1.0f && BladeScale(200.0f) == 1.0f);
    Check("blade scale: the tanto (26 cm) at the floor, half",
          BladeScale(26.0f) == tsv::swing::kLeastBladeScale && BladeScale(26.0f) == 0.5f);
    Check("blade scale: 45 cm is 0.75", std::fabs(BladeScale(45.0f) - 0.75f) < 1e-5f);
    Check("blade scale: unknown keeps the gates",
          BladeScale(kNan) == 1.0f && BladeScale(0.0f) == 1.0f && BladeScale(-5.0f) == 1.0f);
    Check("guarded touch: 1000 for a katana, 500 for the tanto",
          GuardedTouch(1.0f) == 1000.0f && GuardedTouch(0.5f) == 500.0f &&
              GuardedTouch(kNan) == 1000.0f && GuardedTouch(3.0f) == 1000.0f);
    Check("meant: just after LB the tanto's 600 cm/s stab is clear, the katana's is not",
          tsv::swing::Meant(600.0f, true, 400, false, tsv::swing::GuardFor::Unknown, 0.5f) &&
              !tsv::swing::Meant(600.0f, true, 400, false, tsv::swing::GuardFor::Unknown));
    // A cut that sweeps 44 cm with 29 by the hand (bout 237, 16:39:08, 71 needed): a flick for
    // the katana, a cut for the tanto (35.5 needed).
    const float none[3] = {}, side[3] = {0.0f, 440.0f, 0.0f};
    Straightly b;
    b.Move(none, 4);
    b.Move(side, 12);
    const float swept = b.swing.swept();
    Check("cut: the test sweep is between the tanto's and the katana's need",
          swept > 42.5f && swept < 85.0f && b.swing.hand() >= tsv::swing::kHand);
    Check("cut: a flick for the katana", !b.swing.MayHit(0.0f, 0.0f));
    Check("cut: a cut for the tanto",
          b.swing.Judge(0.0f, 0.0f, BladeScale(26.0f)).stroke == tsv::swing::Stroke::Cut);
    Check("cut: running lowers the tanto's need too (to 30 cm at most speed)",
          tsv::swing::CutNeeded(10000.0f) * BladeScale(26.0f) == 30.0f);
}

// The bandits, 2026-12-11 16:09: cuts that swept enough while Jin ran were called flicks for the
// hand (139 cm with 6 by the hand at 719 cm/s, 102 with 8 at 397, 90 with 18 at 344, 145 with 18
// at 131). Running, the hand may move less for a sweep of a standing cut's length at least; a
// wrist shake, short sweeps and a wrist turn standing still stay refused.
void TestRunningHand() {
    using tsv::swing::HandNeeded;
    using tsv::swing::CutNeeded;
    Check("run hand: standing still needs the whole hand", HandNeeded(0.0f, 139.0f) == kHand);
    Check("run hand: a short sweep needs the whole hand running too",
          HandNeeded(719.0f, 84.0f) == kHand && HandNeeded(719.0f, 54.0f) == kHand &&
              HandNeeded(719.0f, kNan) == kHand);
    Check("run hand: never under kHandRunning", HandNeeded(100000.0f, 200.0f) == tsv::swing::kHandRunning &&
                                                   HandNeeded(kNan, 139.0f) == kHand);
    struct Logged {
        float swept, hand, run;
    };
    const Logged cuts[] = {{139.0f, 6.0f, 719.0f}, {102.0f, 8.0f, 397.0f}, {90.0f, 18.0f, 344.0f},
                           {145.0f, 18.0f, 131.0f}};
    for (const Logged& c : cuts) {
        Check("run hand: the bandits' refused cuts now pass",
              c.swept >= CutNeeded(c.run) && c.hand >= HandNeeded(c.run, c.swept));
    }
    // Refused flicks of the same fight stay flicks (16:07:55, 16:08:01, 16:09:34 to 16:09:40).
    const Logged flicks[] = {{32.0f, 13.0f, 500.0f}, {10.0f, 4.0f, 687.0f}, {54.0f, 6.0f, 641.0f},
                             {33.0f, 15.0f, 578.0f}, {12.0f, 6.0f, 546.0f}};
    for (const Logged& f : flicks) {
        Check("run hand: the short flicks stay flicks",
              !(f.swept >= CutNeeded(f.run) && f.hand >= HandNeeded(f.run, f.swept)));
    }
    // The swing itself: 140 cm by the wrist alone (hand under 10 cm) is no cut standing, and a
    // cut sprinting at 719 cm/s.
    Blade wrist;
    wrist.Move(0.0f, 4);
    wrist.Move(900.0f, 18);
    Check("run hand: the wrist's 140 cm", wrist.swing.swept() > 135.0f && wrist.swing.hand() > 5.0f &&
                                             wrist.swing.hand() < 10.0f);
    Check("run hand: no cut standing still", !wrist.swing.MayHit(0.0f, 0.0f));
    Check("run hand: no cut walking (100 cm/s)", !wrist.swing.MayHit(0.0f, 100.0f));
    Check("run hand: a cut sprinting (719 cm/s)",
          wrist.swing.Judge(0.0f, 719.0f).stroke == tsv::swing::Stroke::Cut);
    // A shake of the wrist, however fast he runs, never hits.
    for (const float tip : {700.0f, 2000.0f, 3500.0f}) {
        Blade shake;
        shake.Move(0.0f, 4);
        bool may = false;
        for (int n = 0; n < 60; ++n) {
            shake.Move(n % 2 == 0 ? tip : -tip, 2);
            may = may || shake.swing.MayHit(80.0f, 719.0f) || shake.swing.MayHit(-60.0f, 719.0f);
        }
        Check("run hand: a wrist shake never hits running", !may);
    }
}

// A finisher of the game's that started and missed: the player's hit is made after it (the
// bandits, 2026-12-11 16:07:55 and 16:08:01: 20.33 to 20.33 and 3.28 to 3.28 health).
void TestLateHitAfterMiss() {
    namespace gm = tsv::gamemove;
    Check("late hit: a missed finisher makes the player's hit",
          gm::LateHitAfterMiss(gm::Kind::Finisher, true, true));
    Check("late hit: the counter and the dash strike too",
          gm::LateHitAfterMiss(gm::Kind::Counter, true, true) &&
              gm::LateHitAfterMiss(gm::Kind::DodgeDash, true, true));
    Check("late hit: Mushin, Kage-Kubi and the backstab as before",
          gm::LateHitAfterMiss(gm::Kind::Mushin, true, true) &&
              gm::LateHitAfterMiss(gm::Kind::KageKubi, true, true) &&
              gm::LateHitAfterMiss(gm::Kind::Backstab, true, true));
    Check("late hit: not the execution (paired) or ending his suffering",
          !gm::LateHitAfterMiss(gm::Kind::Execution, true, true) &&
              !gm::LateHitAfterMiss(gm::Kind::EndSuffering, true, true));
    Check("late hit: only after a start, with a hit to make",
          !gm::LateHitAfterMiss(gm::Kind::Finisher, false, true) &&
              !gm::LateHitAfterMiss(gm::Kind::Finisher, true, false));
}

void TestRefusals() {
    tsv::hitrefusals::Tally t;
    Check("refusals: the first call starts the clock", !t.Due(1000));
    t.Add("only a flick");
    t.Add("Jin guarded just now, against him");
    t.Add("only a flick");
    Check("refusals: counted", t.total() == 3 && t.count("only a flick") == 2 &&
                                   t.count("Jin guarded just now, against him") == 1);
    Check("refusals: not due before 10 s", !t.Due(10999));
    Check("refusals: due at 10 s", t.Due(11000));
    char text[256];
    t.Format(text, sizeof(text));
    Check("refusals: the most first",
          std::strcmp(text, "only a flick 2, Jin guarded just now, against him 1") == 0);
    t.Clear(11000);
    Check("refusals: nothing to say after the summary", t.total() == 0 && !t.Due(30000));
    static const char* names[20] = {"a", "b", "c", "d", "e", "f", "g", "h", "i", "j",
                                    "k", "l", "m", "n", "o", "p", "q", "r", "s", "t"};
    for (const char* n : names) t.Add(n);
    t.Format(text, sizeof(text));
    Check("refusals: more reasons than kept go to other",
          t.total() == 20 && std::strstr(text, "other 4") != nullptr);
    char small[8];
    t.Format(small, sizeof(small));
    Check("refusals: a small buffer stays a string", std::strlen(small) < sizeof(small));
}

int main() {
    TestDamage();
    TestMeant();
    TestGuardFor();
    TestGuarding();
    TestBladeScale();
    TestRefusals();
    Check("run: standing still needs the whole sweep", tsv::swing::CutNeeded(0.0f) == tsv::swing::kCut);
    Check("run: a sprint at 550 cm/s lets 111 cm through", tsv::swing::CutNeeded(550.0f) <= 111.0f);
    Check("run: never less than 80 cm", tsv::swing::CutNeeded(5000.0f) == tsv::swing::kCutRunning &&
                                           tsv::swing::CutNeeded(kNan) == tsv::swing::kCut);
    TestCombatPace();
    TestStartAndEnd();
    TestPairs();
    TestHit();
    TestMayMeet();
    TestGuarded();
    TestThrust();
    TestEasierThrust();
    TestShake();
    TestJumps();
    TestBad();
    TestReach();
    TestRunningHand();
    TestLateHitAfterMiss();
    std::printf("swing: %d checks, %d failures\n", g_checks, g_failures);
    return g_failures == 0 ? 0 : 1;
}
