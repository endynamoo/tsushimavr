// Offline checks for either blade in either hand, held either way (src/game/DualWield.h and
// HeldBlade.h; docs/DUAL-WIELD.md): dual_wield.txt, the grip chosen at the take by the hand's
// way along the handle, the wrist-roll flip, the left hand's grip frame (the game's own
// two-hand left grip, slid up to where the right hand holds), the katana and the tanto each
// forward and reverse in each hand, the hand put back on a blade's handle, and who may take
// what.
//
//   build\bin\dual_wield_selftest.exe

#include <cmath>
#include <cstdio>
#include <cstring>

#include "game/DualWield.h"
#include "game/HeldBlade.h"

using namespace tsv;
namespace dw = tsv::dualwield;
namespace hb = tsv::heldblade;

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

constexpr float kIdentity[16] = {1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1};

float MostApart(const float a[16], const float b[16]) {
    float most = 0.0f;
    for (int i = 0; i < 16; ++i) {
        most = std::fmax(most, std::fabs(a[i] - b[i]) * (i >= 12 ? 0.1f : 1.0f));
    }
    return most;
}

void Point(const float m[16], float z, float out[3]) {
    const float at[3] = {0.0f, 0.0f, z};
    nativedraw::ToModel(at, m, out);
}

// A hand joint somewhere, turned: rows of a rotation about an odd axis, and a place.
void SomeHand(float angle, float out[16]) {
    float axis[3] = {0.3f, -0.5f, 0.8f};
    nativearms::Normalize(axis);
    const float c = std::cos(angle), s = std::sin(angle), t = 1.0f - c;
    const float x = axis[0], y = axis[1], z = axis[2];
    const float r[9] = {t * x * x + c,     t * x * y + s * z, t * x * z - s * y,
                        t * x * y - s * z, t * y * y + c,     t * y * z + s * x,
                        t * x * z + s * y, t * y * z - s * x, t * z * z + c};
    for (int row = 0; row < 3; ++row) {
        for (int k = 0; k < 3; ++k) {
            out[row * 4 + k] = r[row * 3 + k];
        }
        out[row * 4 + 3] = 0.0f;
    }
    out[12] = 12.0f;
    out[13] = -20.0f;
    out[14] = 110.0f;
    out[15] = 1.0f;
}

void TestParse() {
    const dw::Config none = dw::Parse(false, "");
    Check("parse: no file is ON with the defaults", none.on && !none.exists && none.flip &&
                                                        none.gripChoice && none.left);
    Check("parse: the default flip", none.flipAngle == 140.0f && none.flipTime == 0.4f &&
                                         none.flipStill == 100.0f && none.flipRest == 0.8f);
    Check("parse: the default grip axis and pass", none.gripAxis == 0.5f && none.pass == 12.0f);
    const dw::Config off = dw::Parse(true, "off\n");
    Check("parse: off", !off.on && off.exists);
    const dw::Config words = dw::Parse(true, "NoFlip nogripchoice\nnoleft flip_angle 170, flip_time 0.5 "
                                             "flip_still 60 flip_rest 1.5 grip_axis 0.7 pass 20");
    Check("parse: words", words.on && !words.flip && !words.gripChoice && !words.left);
    Check("parse: numbers", words.flipAngle == 170.0f && words.flipTime == 0.5f &&
                                words.flipStill == 60.0f && words.flipRest == 1.5f &&
                                std::fabs(words.gripAxis - 0.7f) < 1e-6f && words.pass == 20.0f);
    const dw::Config bad = dw::Parse(true, "flip_angle 20 flip_time x grip_axis 3 pass 99");
    Check("parse: numbers out of range are kept at the defaults",
          bad.flipAngle == 140.0f && bad.flipTime == 0.4f && bad.gripAxis == 0.5f &&
              bad.pass == 12.0f);
    char text[256];
    dw::Describe(none, text, sizeof(text));
    Check("parse: described", std::strstr(text, "ON") != nullptr && std::strstr(text, "140") != nullptr);
    dw::Describe(off, text, sizeof(text));
    Check("parse: described off", std::strncmp(text, "off", 3) == 0);
}

void TestChooseGrip() {
    const float along[3] = {0.0f, 0.0f, 1.0f};
    const float tilt[3] = {0.0f, 0.6f, 0.8f};
    const float back[3] = {0.0f, 0.6f, -0.8f};
    const float across[3] = {1.0f, 0.0f, 0.0f};
    float dot = 0.0f;
    Check("grip: the thumb toward the guard is forward",
          dw::ChooseGrip(tilt, along, dw::Grip::Reverse, 0.5f, &dot) == dw::Grip::Forward &&
              std::fabs(dot - 0.8f) < 1e-5f);
    Check("grip: the thumb toward the pommel is reverse",
          dw::ChooseGrip(back, along, dw::Grip::Forward, 0.5f) == dw::Grip::Reverse);
    Check("grip: across the handle, the blade's own (forward)",
          dw::ChooseGrip(across, along, dw::Grip::Forward, 0.5f) == dw::Grip::Forward);
    Check("grip: across the handle, the blade's own (reverse)",
          dw::ChooseGrip(across, along, dw::Grip::Reverse, 0.5f) == dw::Grip::Reverse);
    Check("grip: unknown is the blade's own",
          dw::ChooseGrip(nullptr, along, dw::Grip::Reverse, 0.5f, &dot) == dw::Grip::Reverse &&
              std::isnan(dot));
    Check("grip: flipped", dw::Flipped(dw::Grip::Forward) == dw::Grip::Reverse &&
                               dw::Flipped(dw::Grip::Reverse) == dw::Grip::Forward);
}

// The left hand's joint as PoseJinArms builds it (like joint 513), and the right one's.
void TestHandJoints() {
    nativearms::HandTarget t{};
    t.wrist[0] = 5.0f;
    t.wrist[1] = 6.0f;
    t.wrist[2] = 7.0f;
    t.fingers[0] = 1.0f;
    t.thumb[1] = 0.6f;
    t.thumb[2] = 0.8f;
    float left[16], right[16], old[16];
    Check("joints: both made", dw::HandJoint(0, t, left) && dw::HandJoint(1, t, right) &&
                                   hilt::HandJoint(t, old));
    Check("joints: the right one is hilt::HandJoint", MostApart(right, old) < 1e-6f);
    Check("joints: the left one's X along the fingers, Z away from the thumb",
          std::fabs(left[0] - 1.0f) < 1e-5f && std::fabs(left[9] + 0.6f) < 1e-5f &&
              std::fabs(left[10] + 0.8f) < 1e-5f && left[12] == 5.0f);
}

// The left hand alone holds the katana with the game's own two-hand left grip, slid up to where
// the right hand holds it, and its blade out of the thumb's side.
void TestLeftGrip() {
    nativearms::HandTarget grip{};
    float joint[16], sword[16];
    const float slide = dw::LeftAloneSlide(0.0f);
    Check("left: the grip of the game", hilt::LeftGrip(kIdentity, slide, 0.0f, &grip) &&
                                            dw::HandJoint(0, grip, joint));
    Check("left: the sword from that hand is where it was",
          dw::GripFrame(0, joint, 0.0f, sword) && MostApart(sword, kIdentity) < 1e-4f);
    Check("left: its fingers' middle where the right hand's is",
          std::fabs(dw::kLeftMiddle + slide - hilt::Middle(0.0f)) < 1e-5f);
    Check("left: below the guard (9 cm), above the hilt's end",
          dw::kLeftMiddle + slide + 3.0f < 9.0f && dw::kLeftMiddle + slide - 3.0f > hilt::kBottom);
    Check("left: the blade out of the thumb's side", nativearms::Dot(grip.thumb, kIdentity + 8) > 0.5f);
    // Slid down the hilt as the right hand would be.
    float low[16];
    Check("left: slid", dw::GripFrame(0, joint, -6.0f, low) && std::fabs(low[14] - 6.0f) < 1e-3f);
    // The right hand as before.
    float hand[16], a[16], b[16];
    SomeHand(0.7f, hand);
    Check("right: the game's grip", dw::GripFrame(1, hand, -3.0f, a) &&
                                        hilt::SwordFromHand(hand, -3.0f, b) && MostApart(a, b) < 1e-6f);
}

hb::Spec Tanto() { return hb::Tanto(-4.7f, 36.1f, tanto::kGripDefault, tanto::kWeightDefault); }

void TestBlades() {
    float hand[16];
    SomeHand(1.1f, hand);
    const float fist[3] = {0.0f, 0.0f, 0.0f};
    (void)fist;
    for (int side = 0; side < 2; ++side) {
        char name[128];
        const hb::Spec katana = hb::InHand(hb::Katana(0.0f), side, dw::Grip::Forward);
        const hb::Spec reverse = hb::InHand(hb::Katana(0.0f), side, dw::Grip::Reverse);
        float f[16], r[16];
        std::snprintf(name, sizeof(name), "%s: the katana both ways", dw::SideName(side));
        Check(name, hb::FromHand(katana, hand, f) && hb::FromHand(reverse, hand, r));
        // The fingers' middle is the same place both ways, and the tip goes the other way.
        float midF[3], midR[3], tipF[3], tipR[3];
        Point(f, hilt::Middle(0.0f), midF);
        Point(r, hilt::Middle(0.0f), midR);
        Point(f, katana.tip, tipF);
        Point(r, katana.tip, tipR);
        std::snprintf(name, sizeof(name), "%s: the katana reversed round the fist", dw::SideName(side));
        Check(name, bladetouch::Distance(midF, midR) < 1e-3f);
        float wayF[3], wayR[3];
        for (int k = 0; k < 3; ++k) {
            wayF[k] = tipF[k] - midF[k];
            wayR[k] = tipR[k] - midR[k];
        }
        std::snprintf(name, sizeof(name), "%s: the reversed katana's tip the other way", dw::SideName(side));
        Check(name, nativearms::Dot(wayF, wayR) < -0.99f * nativearms::Dot(wayF, wayF));
        std::snprintf(name, sizeof(name), "%s: the reversed katana's edge on the same side", dw::SideName(side));
        Check(name, nativearms::Dot(f + 4, r + 4) > 0.999f);
        // The tanto forward: the same way as the katana's blade; reverse: the other.
        const hb::Spec tf = hb::InHand(Tanto(), side, dw::Grip::Forward);
        const hb::Spec tr = hb::InHand(Tanto(), side, dw::Grip::Reverse);
        float a[16], b[16];
        std::snprintf(name, sizeof(name), "%s: the tanto both ways", dw::SideName(side));
        Check(name, hb::FromHand(tf, hand, a) && hb::FromHand(tr, hand, b));
        std::snprintf(name, sizeof(name), "%s: the forward tanto along the katana's way", dw::SideName(side));
        Check(name, nativearms::Dot(a + 8, f + 8) > 0.999f && nativearms::Dot(b + 8, f + 8) < -0.999f);
        // Its hand place is at the fingers' middle both ways.
        float handF[3], handR[3];
        Point(a, tf.hand, handF);
        Point(b, tr.hand, handR);
        std::snprintf(name, sizeof(name), "%s: the tanto's hand place in the fist", dw::SideName(side));
        Check(name, bladetouch::Distance(handF, midF) < 1e-3f && bladetouch::Distance(handR, midF) < 1e-3f);
        // The hand put back on each blade where FromHand put it is the same hand.
        const hb::Spec all[4] = {katana, reverse, tf, tr};
        const float* frames[4] = {f, r, a, b};
        for (int i = 0; i < 4; ++i) {
            nativearms::HandTarget back{};
            float joint[16];
            std::snprintf(name, sizeof(name), "%s: the hand back on blade %d", dw::SideName(side), i);
            Check(name, hb::HandFor(all[i], frames[i], &back) && dw::HandJoint(side, back, joint) &&
                            MostApart(joint, hand) < 2e-3f);
        }
    }
    // As before in the right hand: the katana's frame is SwordFromHand's, the tanto's the
    // reverse grip composed on it.
    float old[16], now[16], katana[16], reverse[16], composed[16];
    Check("right: the katana as before", hb::FromHand(hb::Katana(-4.0f), hand, now) &&
                                             hilt::SwordFromHand(hand, -4.0f, old) &&
                                             MostApart(now, old) < 1e-6f);
    hilt::SwordFromHand(hand, 0.0f, katana);
    tanto::ReverseInGrip(-4.7f, tanto::kGripDefault, reverse);
    nativedraw::Compose(reverse, katana, composed);
    Check("right: the tanto as before", hb::FromHand(Tanto(), hand, now) &&
                                            MostApart(now, composed) < 1e-6f);
    Check("defaults: the katana forward in the right hand",
          hb::Katana(0.0f).side == 1 && hb::Katana(0.0f).way == dw::Grip::Forward);
    Check("defaults: the tanto reverse in the right hand",
          Tanto().side == 1 && Tanto().way == dw::Grip::Reverse &&
              hb::OwnGrip(hb::Kind::Tanto) == dw::Grip::Reverse);
    // A katana slid down the hilt, reversed: still turned round the fist.
    float rf[16], rr[16], m1[3], m2[3];
    const hb::Spec low = hb::Katana(-8.0f);
    hb::FromHand(low, hand, rf);
    hb::FromHand(hb::InHand(low, 1, dw::Grip::Reverse), hand, rr);
    Point(rf, hilt::Middle(-8.0f), m1);
    Point(rr, hilt::Middle(-8.0f), m2);
    Check("slid: reversed round the fist", bladetouch::Distance(m1, m2) < 1e-3f);
}

// A hand that rolls its wrist round its fingers' way by `degrees` in `seconds`, while its wrist
// goes `speed` cm/s along X. Returns the number of flips.
int Roll(dw::RollFlip& flip, const dw::Config& c, float degrees, float seconds, float speed,
         dw::RollFlip::Output* last = nullptr, float startDegrees = 0.0f) {
    const float dt = 1.0f / 90.0f;
    const int steps = static_cast<int>(seconds / dt + 0.5f);
    const float fingers[3] = {0.0f, 1.0f, 0.0f};
    int flips = 0;
    static float x = 0.0f;
    for (int i = 0; i <= steps; ++i) {
        const float a = (startDegrees + degrees * static_cast<float>(i) / static_cast<float>(steps)) /
                        57.2957795f;
        const float thumb[3] = {std::sin(a), 0.0f, std::cos(a)};
        x += speed * dt;
        const float wrist[3] = {x, 0.0f, 100.0f};
        const dw::RollFlip::Output out = flip.Update(c, fingers, thumb, wrist, dt);
        flips += out.flip ? 1 : 0;
        if (last && (out.flip || out.nearMiss)) {
            *last = out;
        }
    }
    return flips;
}

void Hold(dw::RollFlip& flip, const dw::Config& c, float seconds, float at) {
    Roll(flip, c, 0.0f, seconds, 0.0f, nullptr, at);
}

void TestFlip() {
    const dw::Config c = dw::Parse(false, "");
    {
        dw::RollFlip flip;
        Hold(flip, c, 0.3f, 0.0f);
        dw::RollFlip::Output out;
        Check("flip: a quick roll of 170 deg with the hand still", Roll(flip, c, 170.0f, 0.25f, 20.0f, &out) == 1);
        Check("flip: its numbers", out.flip && std::fabs(out.rolled) >= 140.0f && out.within <= 0.4f &&
                                       out.speed < 100.0f);
        Hold(flip, c, 0.2f, 170.0f);
        Check("flip: rolled straight back is too soon", Roll(flip, c, -170.0f, 0.25f, 20.0f, nullptr, 170.0f) == 0);
        Hold(flip, c, 1.0f, 0.0f);
        Check("flip: the other way round, later", Roll(flip, c, -170.0f, 0.25f, 20.0f) == 1);
    }
    {
        dw::RollFlip flip;
        Hold(flip, c, 0.3f, 0.0f);
        dw::RollFlip::Output out;
        Check("flip: 120 deg is not enough", Roll(flip, c, 120.0f, 0.25f, 20.0f, &out) == 0);
        Check("flip: a near miss, not far enough", out.nearMiss && std::strstr(out.why, "far") != nullptr);
    }
    {
        dw::RollFlip flip;
        Hold(flip, c, 0.3f, 0.0f);
        dw::RollFlip::Output out;
        Check("flip: a roll in a swing is none", Roll(flip, c, 170.0f, 0.25f, 400.0f, &out) == 0);
        Check("flip: a near miss, too fast", out.nearMiss && std::strstr(out.why, "fast") != nullptr);
    }
    {
        dw::RollFlip flip;
        Hold(flip, c, 0.3f, 0.0f);
        Check("flip: a slow roll of 170 deg in 1.5 s is none", Roll(flip, c, 170.0f, 1.5f, 10.0f) == 0);
    }
    {
        // Tracking jitter: small turns back and forth for 3 s.
        dw::RollFlip flip;
        const float fingers[3] = {0.0f, 1.0f, 0.0f};
        int flips = 0;
        for (int i = 0; i < 270; ++i) {
            const float a = (i % 2 ? 6.0f : -6.0f) / 57.2957795f;
            const float thumb[3] = {std::sin(a), 0.0f, std::cos(a)};
            const float wrist[3] = {0.0f, 0.0f, 100.0f};
            flips += flip.Update(c, fingers, thumb, wrist, 1.0f / 90.0f).flip ? 1 : 0;
        }
        Check("flip: jitter is none", flips == 0);
    }
    {
        // A lost image (dt too long, or not finite) starts again.
        dw::RollFlip flip;
        Hold(flip, c, 0.2f, 0.0f);
        Roll(flip, c, 100.0f, 0.15f, 10.0f);
        const float fingers[3] = {0.0f, 1.0f, 0.0f}, thumb[3] = {NAN, 0.0f, 1.0f}, wrist[3] = {};
        flip.Update(c, fingers, thumb, wrist, 1.0f / 90.0f);
        Check("flip: a lost hand starts again", Roll(flip, c, 100.0f, 0.15f, 10.0f, nullptr, 100.0f) == 0);
    }
}

void TestHolds() {
    dw::Holds h;
    Check("holds: an empty hand takes the katana", dw::MayTake(h, 1, dw::Item::Katana));
    Check("holds: the left too", dw::MayTake(h, 0, dw::Item::Katana));
    Check("holds: not with noleft", !dw::MayTake(h, 0, dw::Item::Tanto, false) &&
                                        dw::MayTake(h, 0, dw::Item::Scabbard, false));
    h.hand[1] = dw::Item::Katana;
    Check("holds: the katana in one hand only", !dw::MayTake(h, 0, dw::Item::Katana));
    Check("holds: the tanto in the other", dw::MayTake(h, 0, dw::Item::Tanto));
    Check("holds: not a second thing in a full hand", !dw::MayTake(h, 1, dw::Item::Tanto));
    Check("holds: the scabbard in the other hand", dw::MayTake(h, 0, dw::Item::Scabbard));
    Check("holds: nothing is never taken", !dw::MayTake(h, 0, dw::Item::None));
    Check("pass: the other hand's grip near the handle", dw::PassTo(true, 9.0f, 12.0f, true));
    Check("pass: not too far, not held, not a full hand",
          !dw::PassTo(true, 15.0f, 12.0f, true) && !dw::PassTo(false, 5.0f, 12.0f, true) &&
              !dw::PassTo(true, 5.0f, 12.0f, false) && !dw::PassTo(true, NAN, 12.0f, true));
    Check("first: the katana whenever it is held", dw::FirstBlade(true, true) == dw::First::Katana &&
                                                       dw::FirstBlade(true, false) == dw::First::Katana);
    Check("first: else the tanto", dw::FirstBlade(false, true) == dw::First::Tanto &&
                                       dw::FirstBlade(false, false) == dw::First::None);
}

}  // namespace

int main() {
    TestParse();
    TestChooseGrip();
    TestHandJoints();
    TestLeftGrip();
    TestBlades();
    TestFlip();
    TestHolds();
    std::printf("dual_wield_selftest: %d checks, %d failures\n", g_checks, g_failures);
    return g_failures == 0 ? 0 : 1;
}
