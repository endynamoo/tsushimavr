// Offline checks for the right hand on the hilt (HiltAnchor.h). Run:
//   build\bin\hilt_anchor_selftest.exe

#include <cmath>
#include <cstdio>
#include <cstring>
#include <initializer_list>
#include <limits>

#include "game/HiltAnchor.h"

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

// The sword in the game's grip, then slid: the same hand has to fit the new place.
void TestSword() {
    for (const float yaw : {0.0f, 1.3f, -2.0f}) {
        for (const float slide : {0.0f, -6.0f, -14.0f, hilt::kLowest}) {
            float sword[16];
            Pose(yaw, 0.8f, 5.0f, 40.0f, 110.0f, sword);
            HandTarget before{}, after{};
            hilt::Grip(sword, 0.0f, &before);
            Check("sword: slides", hilt::SlideSword(slide, sword));
            hilt::Grip(sword, slide, &after);
            Check("sword: the hand does not move when it slides",
                  Apart(before.wrist, after.wrist) < 0.01f &&
                      Apart(before.fingers, after.fingers) < 0.001f &&
                      Apart(before.thumb, after.thumb) < 0.001f);
            Check("sword: stays rigid", nativesword::Rigid(sword));
            // The grab that gave this slide gives it again.
            float local[3];
            nativedraw::ToLocal(before.wrist, sword, local);
            Check("sword: the same slide again", Near(hilt::SlideFor(local[2]), slide, 0.01f));
        }
    }
    float sword[16], same[16];
    Pose(0.0f, 0.0f, 0.0f, 0.0f, 0.0f, sword);
    std::memcpy(same, sword, sizeof(same));
    Check("sword: never further than the hilt",
          hilt::SlideSword(-500.0f, sword) && Near(sword[14], -hilt::kLowest, 0.001f));
    Check("sword: never up past the game's place",
          hilt::SlideSword(5.0f, same) && same[14] == 0.0f);
    Check("sword: unreadable does nothing",
          !hilt::SlideSword(std::numeric_limits<float>::quiet_NaN(), same) && same[14] == 0.0f);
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
    TestGlide();
    std::printf("hilt_anchor: %d checks, %d failures\n", g_checks, g_failures);
    return g_failures == 0 ? 0 : 1;
}
