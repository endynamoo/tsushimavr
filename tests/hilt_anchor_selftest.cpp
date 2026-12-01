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
    TestWeight();
    TestLeave();
    TestGlide();
    std::printf("hilt_anchor: %d checks, %d failures\n", g_checks, g_failures);
    return g_failures == 0 ? 0 : 1;
}
