// Offline checks for the right hand on the hilt (HiltAnchor.h). Run:
//   build\bin\hilt_anchor_selftest.exe

#include <cmath>
#include <cstdio>
#include <cstring>
#include <initializer_list>
#include <limits>

#include "game/HiltAnchor.h"
#include "game/NativeWeight.h"

using namespace tsv;
using nativearms::HandTarget;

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

bool Near(float a, float b, float tolerance) { return std::fabs(a - b) <= tolerance; }

float Apart(const float a[3], const float b[3]) {
    return std::hypot(a[0] - b[0], a[1] - b[1], a[2] - b[2]);
}

void Pose(float yaw, float pitch, float x, float y, float z, float out[16]) {
    const float cy = std::cos(yaw), sy = std::sin(yaw);
    const float cp = std::cos(pitch), sp = std::sin(pitch);
    const float m[16] = {cy * cp, sy * cp, -sp, 0.0f, -sy, cy, 0.0f, 0.0f,
                         cy * sp, sy * sp, cp,  0.0f, x,   y,  z,    1.0f};
    std::memcpy(out, m, sizeof(m));
}

void TestSlide() {
    Check("slide: at the game's place", hilt::SlideFor(hilt::kWrist[2]) == 0.0f);
    Check("slide: no higher than that", hilt::SlideFor(20.0f) == 0.0f);
    Check("slide: along the hilt", Near(hilt::SlideFor(hilt::kWrist[2] - 8.0f), -8.0f, 0.001f));
    Check("slide: no lower than its bottom", hilt::SlideFor(-60.0f) == hilt::kLowest);
    Check("slide: the little finger stays on it",
          Near(hilt::kLittleFinger + hilt::kLowest, -20.0f, 0.001f) && hilt::kLowest < -10.0f);
    Check("slide: unreadable is the game's place",
          hilt::SlideFor(std::numeric_limits<float>::quiet_NaN()) == 0.0f);
}

void TestGrip() {
    for (const float yaw : {0.0f, 0.9f, -2.4f}) {
        for (const float pitch : {0.0f, 1.1f, 2.9f}) {
            float sword[16];
            Pose(yaw, pitch, 12.0f, -30.0f, 95.0f, sword);
            for (const float slide : {0.0f, -5.0f, hilt::kLowest}) {
                HandTarget hand{};
                Check("grip: a hand", hilt::Grip(sword, slide, &hand));
                float local[3];
                Check("grip: can be read back", nativedraw::ToLocal(hand.wrist, sword, local));
                Check("grip: at its place on the sword",
                      Near(local[0], -3.13f, 0.01f) && Near(local[1], 6.89f, 0.01f) &&
                          Near(local[2], -2.98f + slide, 0.01f));
                Check("grip: the fingers and thumb are at right angles",
                      Near(nativearms::Dot(hand.fingers, hand.fingers), 1.0f, 0.001f) &&
                          Near(nativearms::Dot(hand.thumb, hand.thumb), 1.0f, 0.001f) &&
                          Near(nativearms::Dot(hand.fingers, hand.thumb), 0.0f, 0.02f));
                // From the wrist toward the hilt, and up it.
                float to[3];
                for (int k = 0; k < 3; ++k) {
                    to[k] = hand.wrist[k] + hand.fingers[k] * 9.0f;
                }
                nativedraw::ToLocal(to, sword, local);
                Check("grip: the knuckles are beside the hilt",
                      std::hypot(local[0], local[1]) < 4.5f && local[2] > -2.98f + slide);
            }
        }
    }
    HandTarget hand{};
    float bad[16];
    Pose(0.3f, 0.2f, 0.0f, 0.0f, 0.0f, bad);
    bad[0] = 0.0f;
    Check("grip: not for a sword that is not rigid", !hilt::Grip(bad, 0.0f, &hand));
    Pose(0.3f, 0.2f, 0.0f, 0.0f, 0.0f, bad);
    Check("grip: not for an unreadable slide",
          !hilt::Grip(bad, std::numeric_limits<float>::quiet_NaN(), &hand));
}

// The sword from the hand, and the hand from the sword, have to agree.
void TestSword() {
    for (const float yaw : {0.0f, 1.3f, -2.0f}) {
        for (const float slide : {0.0f, -6.0f, -14.0f, hilt::kLowest}) {
            float sword[16], hand[16], again[16];
            Pose(yaw, 0.8f, 5.0f, 40.0f, 110.0f, sword);
            HandTarget grip{};
            hilt::Grip(sword, slide, &grip);
            Check("sword: a hand's joint", hilt::HandJoint(grip, hand));
            Check("sword: from the hand", hilt::SwordFromHand(hand, slide, again));
            float most = 0.0f;
            for (int i = 0; i < 16; ++i) {
                most = std::fmax(most, std::fabs(again[i] - sword[i]));
            }
            Check("sword: it is the same sword", most < 0.01f);
            Check("sword: it is rigid", nativesword::Rigid(again));
            // The grab that gave this slide gives it again.
            float local[3];
            nativedraw::ToLocal(grip.wrist, again, local);
            Check("sword: the same slide again", Near(hilt::SlideFor(local[2]), slide, 0.01f));
        }
    }
    float hand[16], top[16], bottom[16], out[16];
    Pose(0.4f, 0.2f, 1.0f, 2.0f, 3.0f, hand);
    hilt::SwordFromHand(hand, 0.0f, top);
    hilt::SwordFromHand(hand, hilt::kLowest, bottom);
    Check("sword: never past the ends of the hilt",
          hilt::SwordFromHand(hand, 9.0f, out) && Apart(out + 12, top + 12) < 0.001f &&
              hilt::SwordFromHand(hand, -500.0f, out) &&
              Apart(out + 12, bottom + 12) < 0.001f);
    Check("sword: further down the hilt, it is further up",
          (bottom[12] - top[12]) * top[8] + (bottom[13] - top[13]) * top[9] +
                  (bottom[14] - top[14]) * top[10] > 17.0f);
    Check("sword: not for an unreadable slide",
          !hilt::SwordFromHand(hand, std::numeric_limits<float>::quiet_NaN(), out));
    hand[0] = 0.0f;
    Check("sword: not for a hand that is not rigid", !hilt::SwordFromHand(hand, 0.0f, out));
}

// The right hand's joint as it was recorded in the game, on a sword that is not turned.
void TestRecorded() {
    constexpr float kIdentity[16] = {1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1};
    const float recorded[16] = {-0.01f, 0.64f,  -0.77f, 0.0f, -1.00f, -0.01f, 0.00f, 0.0f,
                                -0.01f, 0.77f,  0.64f,  0.0f, -3.13f, 6.89f,  -2.98f, 1.0f};
    HandTarget grip{};
    float joint[16], sword[16];
    Check("recorded: the grip", hilt::Grip(kIdentity, 0.0f, &grip));
    Check("recorded: its joint", hilt::HandJoint(grip, joint));
    for (int row = 0; row < 3; ++row) {
        Check("recorded: turned as in the game",
              Apart(joint + row * 4, recorded + row * 4) < 0.03f);
    }
    Check("recorded: in the same place", Apart(joint + 12, recorded + 12) < 0.01f);
    // And the game's own hand gives the game's own sword.
    Check("recorded: the hand's sword", hilt::SwordFromHand(recorded, 0.0f, sword));
    for (int row = 0; row < 3; ++row) {
        Check("recorded: the sword is turned as in the game",
              Apart(sword + row * 4, kIdentity + row * 4) < 0.05f);
    }
    Check("recorded: the sword is in the same place", Apart(sword + 12, kIdentity + 12) < 0.5f);
}

// The left hand, next to the right one, as it was recorded: its fingers are from -15.1 to
// -9.2, and the right hand's from -1.8 to +5.3. Each is 1.6 cm thick.
void TestLeft() {
    constexpr float kIdentity[16] = {1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1};
    HandTarget grip{};
    Check("left: a grip", hilt::LeftGrip(kIdentity, 0.0f, 0.0f, &grip));
    const float x[3] = {-0.73f, 0.07f, 0.68f}, z[3] = {-0.65f, 0.24f, -0.72f};
    const float at[3] = {5.97f, -3.13f, -15.91f};
    const float thumb[3] = {-grip.thumb[0], -grip.thumb[1], -grip.thumb[2]};
    Check("left: as recorded", Apart(grip.wrist, at) < 0.01f &&
                                   Apart(grip.fingers, x) < 0.03f && Apart(thumb, z) < 0.03f);
    bool below = false, above = false;
    for (float right = 0.0f; right > -17.5f; right -= 0.25f) {
        for (float wrist = -60.0f; wrist < 40.0f; wrist += 1.0f) {
            const float r = std::fmax(right, hilt::kLowest);
            const float slide = hilt::LeftSlideFor(wrist, r);
            const float left[2] = {-15.9f + slide, -8.4f + slide};
            const float other[2] = {-2.6f + r, 6.1f + r};
            Check("left: the fingers never overlap",
                  left[1] <= other[0] + 0.01f || left[0] >= other[1] - 0.01f);
            Check("left: never off the hilt", left[0] >= -20.01f && left[1] <= 6.11f);
            below = below || left[1] <= other[0] + 0.01f;
            above = above || left[0] >= other[1] - 0.01f;
        }
    }
    Check("left: both below and above", below && above);
    Check("left: the game's place, with the hand there",
          Near(hilt::LeftSlideFor(-15.91f, 0.0f), 0.0f, 0.001f));
    Check("left: nearest to the hand", Near(hilt::LeftSlideFor(-13.91f, 0.0f), 2.0f, 0.001f));
    // Half way down there is room on both sides: the player's hand chooses.
    Check("left: the hand chooses the side", hilt::LeftSlideFor(-30.0f, -9.0f) < 0.0f &&
                                                 hilt::LeftSlideFor(10.0f, -9.0f) > 12.0f);
    Check("left: unreadable is still on the hilt",
          std::isfinite(hilt::LeftSlideFor(std::numeric_limits<float>::quiet_NaN(),
                                           std::numeric_limits<float>::quiet_NaN())));
    float turned[16];
    Pose(0.7f, 0.4f, 10.0f, 20.0f, 100.0f, turned);
    float local[3];
    const float want[3] = {5.97f, -3.13f, -18.91f};
    Check("left: goes with the sword", hilt::LeftGrip(turned, -3.0f, 0.0f, &grip) &&
                                           nativedraw::ToLocal(grip.wrist, turned, local) &&
                                           Apart(local, want) < 0.01f);
    turned[0] = 5.0f;
    Check("left: not for a sword that is not rigid", !hilt::LeftGrip(turned, 0.0f, 0.0f, &grip));
}

void TestLeftHold() {
    const float dt = 1.0f / 72.0f;
    const float at[3] = {5.97f, -3.13f, -15.91f};
    const float near_[3] = {18.0f, -8.0f, -18.0f}, away[3] = {30.0f, -3.0f, -16.0f};
    const float lost[3] = {60.0f, -3.0f, -16.0f};
    const float unknown[3] = {std::numeric_limits<float>::quiet_NaN(), 0.0f, 0.0f};
    hilt::LeftHold hold;
    hold.Update(true, true, at, 0.0f, 0.0f, dt);
    Check("hold: not a grip that was already held", !hold.hold() && hold.weight() == 0.0f);
    hold.Update(true, false, near_, 0.0f, 0.0f, dt);
    Check("hold: knows how far it is",
          Near(hold.distance(), std::hypot(12.03f, 4.87f, 0.0f), 0.05f));
    hold.Update(true, true, away, 0.0f, 0.0f, dt);
    Check("hold: not from too far", !hold.hold());
    hold.Update(true, true, at, 0.0f, 0.0f, dt);
    Check("hold: it has to be pressed there", !hold.hold());
    hold.Update(true, false, near_, 0.0f, 0.0f, dt);
    hold.Update(true, true, near_, 0.0f, 0.0f, dt);
    Check("hold: takes it", hold.hold() && Near(hold.slide(), -2.09f, 0.01f));
    float last = hold.weight(), step = 0.0f, time = dt;
    while (hold.weight() < 1.0f && time < 2.0f) {
        hold.Update(true, true, near_, 0.0f, 0.0f, dt);
        step = std::fmax(step, hold.weight() - last);
        last = hold.weight();
        time += dt;
    }
    Check("hold: glides there in about 0.15 s", step < 0.2f && Near(time, 0.15f, 0.03f));
    hold.Update(true, true, away, 0.0f, 0.0f, dt);
    Check("hold: the place does not change, and it keeps holding from further away",
          hold.hold() && Near(hold.slide(), -2.09f, 0.01f));
    hold.Update(true, true, lost, 0.0f, 0.0f, dt);
    Check("hold: lets go when the hand is too far", !hold.hold() && hold.weight() > 0.8f);
    hold.Update(true, true, at, 0.0f, 0.0f, dt);
    Check("hold: and does not take it again by itself", !hold.hold());
    for (int i = 0; i < 25; ++i) {
        hold.Update(true, false, at, 0.0f, 0.0f, dt);
    }
    Check("hold: back at the player's hand", hold.weight() == 0.0f);
    for (const int why : {0, 1, 2}) {
        hold.Update(true, false, at, 0.0f, 0.0f, dt);
        hold.Update(true, true, at, 0.0f, 0.0f, dt);
        Check("hold: takes it again", hold.hold());
        hold.Update(why != 0, why != 1, why == 2 ? unknown : at, 0.0f, 0.0f, dt);
        Check("hold: ends without the sword, the grip or the hand", !hold.hold());
    }
    hold.Update(false, false, at, 0.0f, 0.0f, dt);
    hold.Update(false, true, at, 0.0f, 0.0f, dt);
    Check("hold: not without the sword",
          !hold.hold() && hold.distance() == hilt::LeftHold::kNone);
}

// The left hand stays on the hilt as the right one does (SecondGrip.h, 2026-12-18): the
// let-gos of the live log of 2026-12-18 09:00 and bout 378, replayed.
void TestLeftHoldStays() {
    namespace g = tsv::secondgrip;
    const g::Config rule;
    const float dt = 1.0f / 72.0f;
    const float at[3] = {5.97f, -3.13f, -15.91f};
    const float swung[3] = {50.0f, -3.0f, -16.0f};  // 44 cm from its place: the shown hilt swung away
    const float unknown[3] = {std::numeric_limits<float>::quiet_NaN(), 0.0f, 0.0f};
    g::Input stay;
    stay.dt = dt;
    stay.apart = 15.0f;
    hilt::LeftHold hold;
    g::Tally tally;
    const auto press = [&]() {
        stay.grip = false;
        stay.value = 0.0f;
        hold.Update(true, true, stay, at, 0.0f, 0.0f, rule, &tally);
        stay.grip = true;
        stay.value = 1.0f;
        hold.Update(true, true, stay, at, 0.0f, 0.0f, rule, &tally);
    };
    press();
    Check("stays: takes it", hold.hold() && tally.taken == 1 && Near(hold.distance(), 0.0f, 0.01f));
    for (int i = 0; i < 72; ++i) hold.Update(true, true, stay, swung, 0.0f, 0.0f, rule, &tally);
    Check("stays: 44 cm from its place on the shown hilt, the hands 15 cm apart (09:00:14.367: 54.2 cm)",
          hold.hold() && hold.why() == g::Cause::None && tally.pastOld == 1);
    hold.Update(true, false, stay, at, 0.0f, 0.0f, rule, &tally);
    Check("stays: where it may not be taken (the game's arms), no distance for the both-hands read",
          hold.hold() && hold.distance() == hilt::LeftHold::kNone);
    stay.gameArms = true;
    for (int i = 0; i < 72; ++i) hold.Update(true, false, stay, at, 0.0f, 0.0f, rule, &tally);
    Check("stays: through 1 s of the game's arms", hold.hold());
    stay.gameArms = false;
    for (int i = 0; i < 144; ++i) hold.Update(true, true, stay, unknown, 0.0f, 0.0f, rule, &tally);
    Check("stays: a lost hand, as the right one", hold.hold() && Near(hold.slide(), 0.0f, 0.01f));
    // Bout 378 13:29:55.097: the grip up about 0.15 s, then down again.
    stay.grip = false;
    stay.value = 0.1f;
    for (int i = 0; i < 11; ++i) hold.Update(true, true, stay, at, 0.0f, 0.0f, rule, &tally);
    stay.grip = true;
    stay.value = 1.0f;
    hold.Update(true, true, stay, at, 0.0f, 0.0f, rule, &tally);
    Check("stays: a grip up for 0.15 s (bout 378, 13:29:55.097)", hold.hold() && tally.dips == 1);
    stay.grip = false;
    stay.value = 0.1f;
    int images = 0;
    while (hold.hold() && images < 40) {
        hold.Update(true, true, stay, at, 0.0f, 0.0f, rule, &tally);
        ++images;
    }
    Check("lets go: its grip up for 0.25 s", !hold.hold() && hold.why() == g::Cause::Grip &&
                                                 hold.number() >= 0.25f && images >= 18 && images <= 19 && hold.weight() > 0.8f);
    press();
    Check("stays: takes it again", hold.hold());
    stay.apart = 90.0f;
    images = 0;
    while (hold.hold() && images < 40) {
        hold.Update(true, true, stay, at, 0.0f, 0.0f, rule, &tally);
        ++images;
    }
    Check("lets go: the hands pulled 90 cm apart for 0.12 s", !hold.hold() && hold.why() == g::Cause::Apart &&
                                                                  hold.number() == 90.0f && images == 9);
    stay.apart = 15.0f;
    press();
    hold.Update(false, false, stay, at, 0.0f, 0.0f, rule, &tally);
    Check("lets go: the sword left the right hand: at once", !hold.hold() && hold.why() == g::Cause::Main);
    // second_grip.txt old: the rule before, through the new path.
    g::Config old;
    old.old = true;
    stay.grip = false;
    hold.Update(true, true, stay, at, 0.0f, 0.0f, old, &tally);
    stay.grip = true;
    hold.Update(true, true, stay, at, 0.0f, 0.0f, old, &tally);
    Check("old: takes it", hold.hold());
    hold.Update(true, true, stay, swung, 0.0f, 0.0f, old, &tally);
    Check("old: lets go 44 cm from its place", !hold.hold() && hold.why() == g::Cause::OldAway &&
                                                   Near(hold.number(), 44.0f, 0.5f));
    Check("tally: the let-gos counted", tally.let[static_cast<int>(g::Cause::Grip)] == 1 &&
                                            tally.let[static_cast<int>(g::Cause::Apart)] == 1 &&
                                            tally.let[static_cast<int>(g::Cause::Main)] == 1 &&
                                            tally.let[static_cast<int>(g::Cause::OldAway)] == 1);
}

// The left hand turns around the hilt with the player's, and stays the same grip.
void TestLeftTurn() {
    for (const float yaw : {0.0f, 1.1f, -2.4f}) {
        float sword[16];
        Pose(yaw, 0.6f, 5.0f, 40.0f, 110.0f, sword);
        HandTarget plain{};
        hilt::LeftGrip(sword, -2.0f, 0.0f, &plain);
        for (float turn = -3.0f; turn <= 3.0f; turn += 0.5f) {
            HandTarget grip{};
            Check("turn: a grip", hilt::LeftGrip(sword, -2.0f, turn, &grip));
            // A hand turned like the grip asks for that turn, wherever its wrist is.
            HandTarget real = grip;
            real.wrist[0] += 20.0f;
            Check("turn: as the player's hand", Near(hilt::LeftTurnFor(sword, real, 0.0f), turn,
                                                     0.02f));
            float p[3], q[3];
            nativedraw::ToLocal(plain.wrist, sword, p);
            nativedraw::ToLocal(grip.wrist, sword, q);
            Check("turn: only around the hilt",
                  Near(p[2], q[2], 0.01f) &&
                      Near(std::hypot(p[0], p[1]), std::hypot(q[0], q[1]), 0.01f) &&
                      Near(std::remainder(std::atan2(q[1], q[0]) - std::atan2(p[1], p[0]) - turn,
                                          6.2831853f),
                           0.0f, 0.01f));
            Check("turn: the same tilt",
                  Near(nativearms::Dot(grip.fingers, sword + 8),
                       nativearms::Dot(plain.fingers, sword + 8), 0.001f) &&
                      Near(nativearms::Dot(grip.thumb, sword + 8),
                           nativearms::Dot(plain.thumb, sword + 8), 0.001f) &&
                      Near(nativearms::Dot(grip.thumb, grip.fingers),
                           nativearms::Dot(plain.thumb, plain.fingers), 0.001f));
            // No other turn brings it nearer to a hand that cannot be matched.
            HandTarget other = grip;
            other.fingers[0] += 0.5f;
            nativearms::Normalize(other.fingers);
            const float best = hilt::LeftTurnFor(sword, other, 0.0f);
            const auto fit = [&](float by) {
                HandTarget g{};
                hilt::LeftGrip(sword, -2.0f, by, &g);
                return nativearms::Dot(g.fingers, other.fingers) +
                       nativearms::Dot(g.thumb, other.thumb);
            };
            Check("turn: the nearest one",
                  fit(best) >= fit(best + 0.1f) && fit(best) >= fit(best - 0.1f));
        }
        HandTarget along{};
        for (int k = 0; k < 3; ++k) {
            along.fingers[k] = along.thumb[k] = sword[8 + k];
        }
        Check("turn: along the hilt, the last one stays",
              hilt::LeftTurnFor(sword, along, 0.7f) == 0.7f);
        along.fingers[0] = std::numeric_limits<float>::quiet_NaN();
        Check("turn: and for an unreadable hand", hilt::LeftTurnFor(sword, along, 0.7f) == 0.7f);
        HandTarget none{};
        Check("turn: not an unreadable one",
              !hilt::LeftGrip(sword, 0.0f, std::numeric_limits<float>::quiet_NaN(), &none));
    }

    const float dt = 1.0f / 72.0f;
    hilt::LeftHold hold;
    float at[3], across[3];
    const float place[3] = {5.97f, -3.13f, -15.91f};
    hilt::AroundHilt(place, 3.0f, at);
    hilt::AroundHilt(place, -3.0f, across);
    hold.Update(true, false, at, 0.0f, 3.0f, dt);
    Check("turn: it can be taken from any side", hold.distance() < 0.1f);
    hold.Update(true, true, at, 0.0f, 3.0f, dt);
    Check("turn: taken there", hold.hold() && Near(hold.turn(), 3.0f, 0.001f));
    float step = 0.0f, last = hold.turn(), furthest = 3.2f;
    for (int i = 0; i < 40; ++i) {  // 16 degrees the short way, and not 344 the long way
        hold.Update(true, true, across, 0.0f, -3.0f, dt);
        step = std::fmax(step, std::fabs(std::remainder(hold.turn() - last, 6.2831853f)));
        last = hold.turn();
        furthest = std::fmin(furthest, std::fabs(last));
    }
    Check("turn: the short way, and smoothly",
          Near(hold.turn(), -3.0f, 0.01f) && step < 0.1f && furthest > 2.9f);
    hold.Update(true, true, across, 0.0f, std::numeric_limits<float>::quiet_NaN(), dt);
    Check("turn: stays without one", Near(hold.turn(), -3.0f, 0.01f) && hold.hold());
}

// The weight turns the blade where the hand holds it, so the hilt stays in the fingers.
void TestWeight() {
    for (const float slide : {0.0f, -8.0f, hilt::kLowest}) {
        nativeweight::Blade blade;
        float furthest = 0.0f, trailed = 0.0f;
        for (int i = 0; i < 200; ++i) {
            const float angle = 0.7f * std::sin(6.2831853f * 2.0f * i / 72.0f);
            float sword[16], shown[16], p[3], q[3];
            Pose(0.0f, angle, 0.0f, 0.0f, 100.0f, sword);
            if (!blade.Update(sword, 0.0f, 1.0f, true, 1.0f / 72.0f, shown,
                              hilt::Middle(slide))) {
                continue;
            }
            // The middle of the game's fingers on it, which are from -1.8 to +5.3.
            const float at[3] = {0.0f, 0.0f, 1.75f + slide};
            nativedraw::ToModel(at, sword, p);
            nativedraw::ToModel(at, shown, q);
            furthest = std::fmax(furthest, Apart(p, q));
            trailed = std::fmax(trailed, blade.trail());
        }
        Check("weight: the blade still trails", trailed > 0.2f);
        Check("weight: the hilt stays in the fingers", furthest < 0.01f);
    }
}

// Out of the scabbard, the hand and the sword go to the player's hand together.
void TestLeave() {
    for (const float slide : {0.0f, -10.0f}) {
        for (const bool fixed : {false, true}) {
            float scabbard[16];
            Pose(0.3f, 1.9f, 10.0f, 25.0f, 95.0f, scabbard);
            const HandTarget real = {{45.0f, -20.0f, 105.0f}, {0.6f, 0.8f, 0.0f},
                                     {0.0f, 0.0f, 1.0f}};
            float apart = 0.0f, jump = 0.0f, last[16] = {};
            for (int i = 0; i <= 60; ++i) {
                const float place = 1.0f - static_cast<float>(i) / 60.0f;
                HandTarget grip{}, hand = real;
                hilt::Grip(scabbard, slide, &grip);
                // The old way let the hand go at once, and only then moved the sword.
                hilt::Glide(grip, fixed ? hilt::HandShare(true, place, 0.0f) : 0.4f * place,
                            &hand);
                float joint[16], held[16], sword[16];
                hilt::HandJoint(hand, joint);
                hilt::SwordFromHand(joint, slide, held);
                if (!nativedraw::Blend(held, scabbard,
                                       fixed ? hilt::SwordShare(place) : place, sword)) {
                    Check("leave: a sword", false);
                    continue;
                }
                float a[3], b[3];
                const float at[3] = {0.0f, 0.0f, hilt::Middle(slide)};
                nativedraw::ToModel(at, held, a);
                nativedraw::ToModel(at, sword, b);
                apart = std::fmax(apart, Apart(a, b));
                jump = i > 0 ? std::fmax(jump, Apart(sword + 12, last + 12)) : 0.0f;
                std::memcpy(last, sword, sizeof(last));
            }
            if (fixed) {
                Check("leave: the sword stays in the hand", apart < 4.0f);
                Check("leave: without a jump", jump < 4.0f);
            } else {
                Check("leave: the old way did not", apart > 20.0f);
            }
        }
    }
    Check("leave: holding on, the hand is on the sword",
          hilt::HandShare(false, 1.0f, 0.5f) == 0.5f);
    Check("leave: the sword is all the scabbard's, then all the hand's",
          hilt::SwordShare(1.0f) == 1.0f && hilt::SwordShare(0.79f) == 0.0f);
}

void TestGlide() {
    float sword[16];
    Pose(0.6f, 0.9f, 20.0f, 10.0f, 100.0f, sword);
    HandTarget grip{};
    hilt::Grip(sword, -4.0f, &grip);
    const HandTarget real = {{32.0f, -5.0f, 108.0f}, {0.0f, 1.0f, 0.0f}, {0.0f, 0.0f, 1.0f}};
    HandTarget hand = real;
    hilt::Glide(grip, 0.0f, &hand);
    Check("glide: starts at the hand", std::memcmp(&hand, &real, sizeof(hand)) == 0);
    hand = real;
    hilt::Glide(grip, 1.0f, &hand);
    Check("glide: ends at the grip", Apart(hand.wrist, grip.wrist) < 0.001f &&
                                         Apart(hand.fingers, grip.fingers) < 0.001f &&
                                         Apart(hand.thumb, grip.thumb) < 0.001f);
    float most = 0.0f, turned = 0.0f;
    HandTarget last = real;
    for (int i = 1; i <= 100; ++i) {
        hand = real;
        hilt::Glide(grip, static_cast<float>(i) / 100.0f, &hand);
        most = std::fmax(most, Apart(hand.wrist, last.wrist));
        turned = std::fmax(turned, Apart(hand.fingers, last.fingers));
        Check("glide: directions stay 1 long",
              Near(nativearms::Dot(hand.fingers, hand.fingers), 1.0f, 0.001f) &&
                  Near(nativearms::Dot(hand.thumb, hand.thumb), 1.0f, 0.001f));
        last = hand;
    }
    Check("glide: no jump on the way",
          most < 0.011f * Apart(real.wrist, grip.wrist) + 0.001f && turned < 0.1f);
    // The opposite way round: it still gives a usable hand.
    HandTarget opposite = grip;
    for (int k = 0; k < 3; ++k) {
        opposite.fingers[k] = -grip.fingers[k];
        opposite.thumb[k] = -grip.thumb[k];
    }
    hilt::Glide(grip, 0.5f, &opposite);
    Check("glide: from the opposite way round",
          Near(nativearms::Dot(opposite.fingers, opposite.fingers), 1.0f, 0.001f) &&
              Near(nativearms::Dot(opposite.fingers, opposite.thumb), 0.0f, 0.02f));
    // Fingers and thumb the other way about: half way, both would point the same way.
    HandTarget swapped = grip;
    std::memcpy(swapped.fingers, grip.thumb, sizeof(swapped.fingers));
    std::memcpy(swapped.thumb, grip.fingers, sizeof(swapped.thumb));
    hilt::Glide(grip, 0.5f, &swapped);
    Check("glide: fingers and thumb never point the same way",
          std::fabs(nativearms::Dot(swapped.fingers, swapped.thumb)) < 0.9f);
    hand = real;
    hilt::Glide(grip, std::numeric_limits<float>::quiet_NaN(), &hand);
    Check("glide: unreadable does nothing", std::memcmp(&hand, &real, sizeof(hand)) == 0);
}

}  // namespace

int main() {
    TestSlide();
    TestGrip();
    TestSword();
    TestRecorded();
    TestLeft();
    TestLeftHold();
    TestLeftHoldStays();
    TestLeftTurn();
    TestWeight();
    TestLeave();
    TestGlide();
    std::printf("hilt_anchor: %d checks, %d failures\n", g_checks, g_failures);
    return g_failures == 0 ? 0 : 1;
}
