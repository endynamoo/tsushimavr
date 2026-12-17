// Offline checks for either blade in either hand, held either way (src/game/DualWield.h and
// HeldBlade.h; docs/DUAL-WIELD.md): dual_wield.txt, the grip chosen at the take by the hand's
// way along the handle (the classic rule, each hand's own default: the left hand's katana
// reverse), the left hand's fist on the katana's hilt in its scabbard (not its mouth), the
// toss and the catch, the left hand's grip frame (the game's own two-hand left grip, slid up
// to where the right hand holds), the katana and the tanto each forward and reverse in each
// hand, the hand put back on a blade's handle, who may take what, and a reverse-held katana
// across a downward cut: a block, and swept into it by the forearm a parry (BladeBlock.h).
//
//   build\bin\dual_wield_selftest.exe

#include <cmath>
#include <cstdio>
#include <cstring>

#include "game/BladeBlock.h"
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
    Check("parse: no file is ON with the defaults", none.on && !none.exists && none.gripChoice &&
                                                        none.left && none.toss);
    Check("parse: the default grip axis and pass", none.gripAxis == 0.5f && none.pass == 12.0f);
    Check("parse: the default catch", none.catchReach == 25.0f && none.catchTime == 1.5f);
    const dw::Config off = dw::Parse(true, "off\n");
    Check("parse: off", !off.on && off.exists);
    const dw::Config words = dw::Parse(true, "NoGripChoice\nnoleft notoss grip_axis 0.7, pass 20 "
                                             "catch 30 catch_time 2");
    Check("parse: words", words.on && !words.gripChoice && !words.left && !words.toss);
    Check("parse: numbers", std::fabs(words.gripAxis - 0.7f) < 1e-6f && words.pass == 20.0f &&
                                words.catchReach == 30.0f && words.catchTime == 2.0f);
    // The old flip's words are read and do nothing.
    const dw::Config old = dw::Parse(true, "noflip flip_angle 170 flip_time 0.5 flip_still 60 flip_rest 1.5");
    Check("parse: the flip's words do nothing", old.on && old.gripChoice && old.left && old.toss);
    const dw::Config bad = dw::Parse(true, "grip_axis 3 pass 99 catch 2 catch_time x");
    Check("parse: numbers out of range are kept at the defaults",
          bad.gripAxis == 0.5f && bad.pass == 12.0f && bad.catchReach == 25.0f &&
              bad.catchTime == 1.5f);
    char text[320];
    dw::Describe(none, text, sizeof(text));
    Check("parse: described", std::strstr(text, "ON") != nullptr && std::strstr(text, "25") != nullptr &&
                                  std::strstr(text, "no flip") != nullptr);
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
    // Each hand's own grip, when its way says nothing (the owner, 2026-12-06: "Left hand pulls
    // it out in reverse grip by default ... and vice versa with the tanto").
    Check("own: the katana forward in the right hand", hb::OwnGrip(hb::Kind::Katana, 1) == dw::Grip::Forward);
    Check("own: the katana REVERSE in the left hand", hb::OwnGrip(hb::Kind::Katana, 0) == dw::Grip::Reverse);
    Check("own: the tanto reverse in either", hb::OwnGrip(hb::Kind::Tanto, 0) == dw::Grip::Reverse &&
                                                   hb::OwnGrip(hb::Kind::Tanto, 1) == dw::Grip::Reverse);
    Check("own: the katana's default is the right hand's", hb::OwnGrip(hb::Kind::Katana) == dw::Grip::Forward);
    Check("grip: the left hand across the katana's handle is reverse",
          dw::ChooseGrip(across, along, hb::OwnGrip(hb::Kind::Katana, 0), 0.5f) == dw::Grip::Reverse);
    Check("grip: the left hand with its thumb toward the guard is forward",
          dw::ChooseGrip(tilt, along, hb::OwnGrip(hb::Kind::Katana, 0), 0.5f) == dw::Grip::Forward);
}

// The left hand's fist on the katana's hilt in its scabbard, or on the scabbard's mouth.
void TestLeftFist() {
    float along = 0.0f, off = 0.0f;
    const float onHilt[3] = {3.0f, -2.0f, -6.0f};
    Check("fist: on the hilt", dw::LeftFistOnHilt(onHilt, &along, &off) && along == -6.0f &&
                                   std::fabs(off - std::hypot(3.0f, 2.0f)) < 1e-5f);
    const float mouth[3] = {4.0f, -3.0f, 14.0f};
    Check("fist: on the scabbard's mouth, past the guard, is not", !dw::LeftFistOnHilt(mouth));
    const float guard[3] = {0.0f, 0.0f, 9.0f};
    Check("fist: at the guard is the scabbard's", !dw::LeftFistOnHilt(guard));
    const float end[3] = {0.0f, 0.0f, -22.0f}, past[3] = {0.0f, 0.0f, -25.0f};
    Check("fist: at the hilt's end, not past it", dw::LeftFistOnHilt(end) && !dw::LeftFistOnHilt(past));
    const float wide[3] = {9.0f, 6.0f, 0.0f};
    Check("fist: too far off its line", !dw::LeftFistOnHilt(wide));
    const float bad[3] = {NAN, 0.0f, 0.0f};
    Check("fist: unknown is not", !dw::LeftFistOnHilt(bad));
    // Its place along the hilt: its fingers' middle where the fist is, within the hilt.
    Check("fist: the slide", std::fabs(hilt::Middle(dw::LeftSlideOnHilt(-6.0f)) + 6.0f) < 1e-5f &&
                                 dw::LeftSlideOnHilt(5.0f) == 0.0f &&
                                 dw::LeftSlideOnHilt(-40.0f) == hilt::kLowest &&
                                 dw::LeftSlideOnHilt(NAN) == 0.0f);
    // From a real left hand: the game's own left grip on the katana, alone, finds its fist on
    // the hilt (the frame's middle of the fingers, as DriveDraw looks for it).
    nativearms::HandTarget grip{};
    float joint[16], frame[16], fist[3];
    const float middle[3] = {0.0f, 0.0f, hilt::Middle(0.0f)};
    Check("fist: the game's left grip", hilt::LeftGrip(kIdentity, dw::LeftAloneSlide(-4.0f), 0.0f, &grip) &&
                                            dw::HandJoint(0, grip, joint) &&
                                            dw::GripFrame(0, joint, 0.0f, frame));
    nativedraw::ToModel(middle, frame, fist);
    Check("fist: found on the hilt, 4 cm down", dw::LeftFistOnHilt(fist, &along) &&
                                                    std::fabs(dw::LeftSlideOnHilt(along) + 4.0f) < 1e-3f);
    // The same hand 14 cm further up, on the scabbard: not the hilt.
    joint[14] += 14.0f;
    dw::GripFrame(0, joint, 0.0f, frame);
    nativedraw::ToModel(middle, frame, fist);
    Check("fist: 14 cm further up is the scabbard's", !dw::LeftFistOnHilt(fist));
}

// The toss: a blade let go, caught in the air by a free gripping hand.
void TestToss() {
    const dw::Config c = dw::Parse(false, "");
    Check("catch: in the air, the grip down, near", dw::Catches(true, 0.3f, c.catchTime, true, true, 18.0f, c.catchReach));
    Check("catch: let go with the other hand gripping 20 cm away, at once",
          dw::Catches(true, 0.0f, c.catchTime, true, true, 20.0f, c.catchReach));
    Check("catch: not landed", !dw::Catches(false, 0.3f, c.catchTime, true, true, 10.0f, c.catchReach));
    Check("catch: not with the grip up", !dw::Catches(true, 0.3f, c.catchTime, false, true, 10.0f, c.catchReach));
    Check("catch: not with the hand full", !dw::Catches(true, 0.3f, c.catchTime, true, false, 10.0f, c.catchReach));
    Check("catch: not too far", !dw::Catches(true, 0.3f, c.catchTime, true, true, 30.0f, c.catchReach));
    Check("catch: not too late", !dw::Catches(true, 2.0f, c.catchTime, true, true, 10.0f, c.catchReach));
    Check("catch: not unknown", !dw::Catches(true, 0.3f, c.catchTime, true, true, NAN, c.catchReach) &&
                                    !dw::Catches(true, NAN, c.catchTime, true, true, 10.0f, c.catchReach));
    const float handle[3] = {0.0f, 0.0f, 100.0f}, other[3] = {40.0f, 0.0f, 105.0f};
    const float toward[3] = {150.0f, 0.0f, 40.0f}, away[3] = {-150.0f, 0.0f, 40.0f};
    const float down[3] = {0.0f, 0.0f, -10.0f}, slow[3] = {20.0f, 0.0f, 0.0f};
    Check("toss: thrown toward the other hand", dw::IsToss(toward, handle, other, false, c.catchReach));
    Check("toss: thrown away is a drop", !dw::IsToss(away, handle, other, false, c.catchReach));
    Check("toss: too slow is a drop", !dw::IsToss(slow, handle, other, false, c.catchReach));
    Check("toss: let go beside the other hand gripping", dw::IsToss(down, handle, other, true, 45.0f) &&
                                                             !dw::IsToss(down, handle, other, true, c.catchReach));
    const float distant[3] = {120.0f, 0.0f, 100.0f};
    Check("toss: the other hand too far away is a drop", !dw::IsToss(toward, handle, distant, false, c.catchReach));
}

// A reverse-held katana across a downward cut (the owner, 2026-12-06: "Katana reverse grip
// should be good at defense but it's currently not"). The right hand at head height, its
// forearm level across the face (the elbow to the player's left), the katana reversed in it:
// its blade out of the little finger's side runs back along the forearm and on past the elbow.
// An enemy's blade comes straight down across it.
void TestReverseDefence() {
    // The katana held forward would point to the player's right (+X), along the hand's way past
    // the thumb; with its edge forward (-Y). Its grip frame here, the hand from it.
    float forward[16] = {0, 0, -1, 0,  // X down
                         0, -1, 0, 0,  // Y forward... a right-handed frame:
                         1, 0, 0, 0,   // Z to the right
                         0, 0, 0, 1};
    // Make it right-handed: Y = Z x X.
    const float* x = forward;
    const float* z = forward + 8;
    float y[3];
    nativearms::Cross(z, x, y);
    for (int k = 0; k < 3; ++k) {
        forward[4 + k] = y[k];
    }
    forward[12] = 0.0f;
    forward[13] = 0.0f;
    forward[14] = 170.0f;  // head height
    nativearms::HandTarget target{};
    float hand[16];
    Check("reverse: a hand on that grip", hilt::Grip(forward, 0.0f, &target) && dw::HandJoint(1, target, hand));
    const hb::Spec spec = hb::InHand(hb::Katana(0.0f), 1, dw::Grip::Reverse);
    float frame[16];
    Check("reverse: the katana reversed in it", hb::FromHand(spec, hand, frame));
    // Real hits and blocks follow its swing points (CameraProbe.cpp ShowBlade: z 5 to 85 in the
    // frame written to joint 637 from FromHand): from the fist back along the forearm.
    float hiltAt[3], tipAt[3], fist[3];
    Point(frame, hb::SwingZ(hb::Katana(0.0f), 0), hiltAt);
    Point(frame, hb::SwingZ(hb::Katana(0.0f), swing::kPoints - 1), tipAt);
    Point(forward, hilt::Middle(0.0f), fist);
    Check("reverse: its segment starts at the fist", bladetouch::Distance(hiltAt, fist) < 6.0f);
    Check("reverse: and runs back along the forearm (to the left), level",
          tipAt[0] < hiltAt[0] - 75.0f && std::fabs(tipAt[2] - hiltAt[2]) < 2.0f);
    // The enemy's blade: straight down through where the forearm is, 25 cm left of the fist.
    blade::Motion motion;
    blade::Recent recent;
    for (int i = 0; i <= 12; ++i) {
        const double t = i * 0.011;
        const float top = 240.0f - 600.0f * static_cast<float>(t);  // coming down at 6 m/s
        const float way[3] = {0.0f, 0.0f, -1.0f};
        const float from[3] = {fist[0] - 25.0f, -3.0f, top};
        motion.Add(t, from, way);
        const float to[3] = {from[0], from[1], top - 80.0f};
        recent.Add(t, blade::Cross(motion, from, to, hiltAt, tipAt));
    }
    blade::Crossing at;
    const blade::Guard met = blade::Meet(recent, 0.132, false, &at);
    Check("reverse: a downward cut meets it", at.distance < blade::kNear && met != blade::Guard::None);
    Check("reverse: at a right angle to the cut", at.off < 5.0f);
    Check("reverse: where it meets, near the fist", at.mine > 0.15f && at.mine < 0.45f);
    // Held still: a block, one hand or both, as a forward blade.
    Check("reverse: held still it is a block",
          blade::ClassifySwing(at.off, 0.0f, false) == blade::Guard::Block &&
              blade::ClassifySwing(at.off, 0.0f, true) == blade::Guard::Block);
    // Swept up into the cut by the forearm, round the elbow 27 cm from the fist along the blade,
    // at 24 rad/s (a snap of the forearm; a forward blade needs as fast a turn for its perfect
    // parry): the fist goes up, the tip (past the elbow) down.
    float elbow[3];
    for (int k = 0; k < 3; ++k) {
        elbow[k] = hiltAt[k] + (tipAt[k] - hiltAt[k]) * (27.0f / 80.0f);
    }
    const float spin[3] = {0.0f, -24.0f, 0.0f};  // round -Y: +X goes up
    float hiltMove[3], tipMove[3], rel[3];
    for (int k = 0; k < 3; ++k) {
        rel[k] = hiltAt[k] - elbow[k];
    }
    nativearms::Cross(spin, rel, hiltMove);
    for (int k = 0; k < 3; ++k) {
        rel[k] = tipAt[k] - elbow[k];
    }
    nativearms::Cross(spin, rel, tipMove);
    Check("reverse: the sweep, the fist up and the tip down", hiltMove[2] > 100.0f && tipMove[2] < -100.0f);
    float tipRound[3];
    for (int k = 0; k < 3; ++k) {
        tipRound[k] = tipMove[k] - hiltMove[k];
    }
    const float swingSpeed = std::hypot(tipRound[0], tipRound[1], tipRound[2]);
    const blade::Guard bySwing = blade::ClassifySwing(at.off, swingSpeed, false, blade::kSoftSwing,
                                                      blade::kPerfectSwing, 60.0f);
    Check("reverse: the sweep is fast enough for a parry, one hand", bySwing == blade::Guard::Perfect);
    // Before: only its tip round its hilt was asked, which goes DOWN with the cut: a block.
    Check("reverse: by its tip alone it was only a block (the old rule)",
          blade::Against(bySwing, tipRound, at.move) == blade::Guard::Block);
    // Now: where it meets, round the elbow it turns about, it goes UP into the cut: a parry.
    float mine[3];
    blade::MotionAt(hiltAt, tipAt, hiltMove, tipMove, at.mine, mine);
    Check("reverse: where it meets it moves up into the cut", mine[2] > 0.0f);
    Check("reverse: swept into the cut it is a perfect parry, as a forward blade's",
          blade::Against(bySwing, mine, at.move) == blade::Guard::Perfect);
    Check("reverse: both hands the same", blade::Against(blade::ClassifySwing(at.off, swingSpeed, true,
                                                                              blade::kSoftSwing,
                                                                              blade::kPerfectSwing, 60.0f),
                                                         mine, at.move) == blade::Guard::Perfect);
    // A slower sweep: a soft parry; swept the other way (down with the cut): a block.
    const blade::Guard soft = blade::ClassifySwing(at.off, 0.6f * swingSpeed, false, blade::kSoftSwing,
                                                   blade::kPerfectSwing, 60.0f);
    Check("reverse: a slower sweep is a soft parry", blade::Against(soft, mine, at.move) == blade::Guard::Soft);
    float back[3] = {-mine[0], -mine[1], -mine[2]};
    Check("reverse: swept down with the cut it is a block", blade::Against(bySwing, back, at.move) == blade::Guard::Block);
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
    dw::g_leftRoll.store(0.0f);  // the game's own left grip, unturned (left_roll 0)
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

// left_roll (owner, bout 230): the left hand's blade turned about its handle, and the hand put
// back on a rolled frame lands where it held it.
void TestLeftRoll() {
    Check("left_roll: default -90 (bout 232)", dw::Parse(false, "").leftRoll == -90.0f);
    Check("left_roll: 90 read", dw::Parse(true, "left_roll 90").leftRoll == 90.0f);
    Check("left_roll: 0 read", dw::Parse(true, "left_roll 0").leftRoll == 0.0f);
    Check("left_roll: out of range ignored", dw::Parse(true, "left_roll 400").leftRoll == -90.0f);
    float m[16] = {1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1, 0, 5, 6, 7, 1};
    dw::RollAboutZ(m, 90.0f);
    Check("roll: X turns to Y, Z and the place stay",
          std::fabs(m[0]) < 1e-5f && std::fabs(m[1] - 1.0f) < 1e-5f && m[10] == 1.0f && m[12] == 5.0f &&
              m[13] == 6.0f && m[14] == 7.0f);
    dw::RollAboutZ(m, -90.0f);
    Check("roll: and back", std::fabs(m[0] - 1.0f) < 1e-5f && std::fabs(m[1]) < 1e-5f);
    float hand[16];
    SomeHand(0.9f, hand);
    for (float roll : {0.0f, 90.0f, -90.0f}) {
        dw::g_leftRoll.store(roll);
        float frame[16];
        const bool ok = dw::GripFrame(0, hand, -6.0f, frame);
        nativearms::HandTarget back{};
        const bool ok2 = ok && dw::HandOnFrame(0, frame, -6.0f, &back);
        Check("left roll: the frame is made", ok && ok2);
        float frame0[16];
        dw::g_leftRoll.store(0.0f);
        dw::GripFrame(0, hand, -6.0f, frame0);
        const float along = frame[8] * frame0[8] + frame[9] * frame0[9] + frame[10] * frame0[10];
        const float side = frame[0] * frame0[0] + frame[1] * frame0[1] + frame[2] * frame0[2];
        Check("left roll: the handle keeps its line", along > 0.9999f);
        Check("left roll: turned by the roll", std::fabs(side - std::cos(roll * 0.017453292f)) < 1e-3f);
    }
    dw::g_leftRoll.store(90.0f);
    Check("flip_spin: default 1.76", dw::Parse(false, "").flipSpin == 1.76f);
    Check("flip_spin: 0 read", dw::Parse(true, "flip_spin 0").flipSpin == 0.0f);
    using G = dw::Grip;
    Check("catch: a spun toss flips forward to reverse", dw::CatchGrip(G::Forward, G::Forward, 11.0f, 4.0f) == G::Reverse);
    Check("catch: a spun toss flips reverse to forward", dw::CatchGrip(G::Reverse, G::Reverse, 5.5f, 4.0f) == G::Forward);
    Check("catch: a gentle toss keeps the hand's way", dw::CatchGrip(G::Reverse, G::Forward, 2.0f, 4.0f) == G::Reverse);
    Check("catch: flip_spin 0 never flips", dw::CatchGrip(G::Forward, G::Forward, 30.0f, 0.0f) == G::Forward);
    Check("catch: no spin known keeps the way", dw::CatchGrip(G::Forward, G::Forward, NAN, 4.0f) == G::Forward);
}

// Two blades in one hand, the pinch (bout 230).
void TestPinch() {
    Check("pinch: on by default", dw::Parse(false, "").pinch);
    Check("pinch: nopinch", !dw::Parse(true, "nopinch").pinch);
    Check("pinch: the other grip", dw::PinchGrip(dw::Grip::Reverse) == dw::Grip::Forward &&
                                       dw::PinchGrip(dw::Grip::Forward) == dw::Grip::Reverse);
    Check("pinch: one press takes one blade", !dw::OnePressOneTake(1, 1) && dw::OnePressOneTake(1, 0) &&
                                                  dw::OnePressOneTake(-1, 1) && dw::OnePressOneTake(-1, -1));
    Check("pinch: the gesture", dw::PinchTakes(true, 1, false, true, true, true, true));
    Check("pinch: not the press that took the katana", !dw::PinchTakes(true, 1, true, true, true, true, true));
    Check("pinch: only with the grip down", !dw::PinchTakes(true, 1, false, false, true, true, true));
    Check("pinch: only on a trigger press", !dw::PinchTakes(true, 1, false, true, false, true, true));
    Check("pinch: only in reach", !dw::PinchTakes(true, 1, false, true, true, true, false));
    Check("pinch: no katana held", !dw::PinchTakes(true, -1, false, true, true, true, true));
    Check("pinch: the left hand only with blades in the left",
          dw::PinchTakes(true, 0, false, true, true, true, true) &&
              !dw::PinchTakes(true, 0, false, true, true, false, true));
    Check("pinch: off", !dw::PinchTakes(false, 1, false, true, true, true, true));
    Check("pinch: held by grip and trigger", dw::PinchHolds(true, true) && !dw::PinchHolds(true, false) &&
                                                 !dw::PinchHolds(false, true));
}

int main() {
    Check("left_roll: the live default is -90 too (bout 232)", dw::g_leftRoll.load() == -90.0f);
    TestParse();
    TestChooseGrip();
    TestHandJoints();
    TestLeftGrip();
    dw::g_leftRoll.store(90.0f);
    TestBlades();
    TestLeftFist();
    TestToss();
    TestReverseDefence();
    TestHolds();
    TestLeftRoll();
    TestPinch();
    std::printf("dual_wield_selftest: %d checks, %d failures\n", g_checks, g_failures);
    return g_failures == 0 ? 0 : 1;
}
