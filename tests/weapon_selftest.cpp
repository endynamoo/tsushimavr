// Offline checks for the weapon system's core (src/game/Weapon.h, src/game/HandAttach.h): the
// katana and the tanto as data put the blade exactly where HeldBlade.h always did (W1 changes
// nothing), one grip rule for both hands with the weapon's last grip, the blend into the hand,
// and a third weapon that plugs in as data.
//
//   build\bin\weapon_selftest.exe

#include <cmath>
#include <cstdio>
#include <random>

#include "game/Scabbard.h"
#include "game/Weapon.h"

using namespace tsv;
namespace w = tsv::weapon;
namespace hb = tsv::heldblade;
using G = tsv::dualwield::Grip;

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

// A random rigid joint: a turn from a random unit quaternion, at a random place.
void RandomJoint(std::mt19937& rng, float out[16]) {
    std::normal_distribution<float> n(0.0f, 1.0f);
    std::uniform_real_distribution<float> at(-80.0f, 80.0f);
    float q[4] = {n(rng), n(rng), n(rng), n(rng)};
    const float l = std::sqrt(q[0] * q[0] + q[1] * q[1] + q[2] * q[2] + q[3] * q[3]);
    for (float& c : q) {
        c /= l;
    }
    const float x = q[0], y = q[1], z = q[2], ww = q[3];
    const float m[16] = {1 - 2 * (y * y + z * z), 2 * (x * y + z * ww), 2 * (x * z - y * ww), 0,
                         2 * (x * y - z * ww), 1 - 2 * (x * x + z * z), 2 * (y * z + x * ww), 0,
                         2 * (x * z + y * ww), 2 * (y * z - x * ww), 1 - 2 * (x * x + y * y), 0,
                         at(rng), at(rng), 100.0f + at(rng), 1};
    for (int i = 0; i < 16; ++i) {
        out[i] = m[i];
    }
}

float Apart(const float a[16], const float b[16]) {
    float most = 0.0f;
    for (int i = 0; i < 16; ++i) {
        const float tol = i >= 12 ? 1.0f : 100.0f;  // the places in cm, the axes unit
        most = std::fmax(most, std::fabs(a[i] - b[i]) * tol / 100.0f);
    }
    return most;
}

// W1 changes nothing: for both hands, both grips and slides along the hilt, the weapon system
// puts the katana and the tanto where HeldBlade.h FromHand does, and HandOnWeapon is its
// inverse.
void TestEquivalence() {
    std::mt19937 rng(1);
    float worst = 0.0f, worstBack = 0.0f;
    int cases = 0;
    for (int n = 0; n < 300; ++n) {
        float hand[16];
        RandomJoint(rng, hand);
        for (int side = 0; side < 2; ++side) {
            for (int g = 0; g < 2; ++g) {
                const G grip = g == 0 ? G::Forward : G::Reverse;
                for (const float slide : {0.0f, -4.0f, -9.5f, hilt::kLowest, 3.0f}) {
                    const w::WeaponDef katana = w::KatanaDef();
                    hb::Spec spec = hb::InHand(hb::Katana(slide), side, grip);
                    float old[16], now[16];
                    const bool a = hb::FromHand(spec, hand, old);
                    const bool b = w::FrameFromHand(katana, side, grip, slide, hand, now);
                    Check("equivalence: the katana both ways", a && b);
                    worst = std::fmax(worst, Apart(old, now));
                    float back[16];
                    if (w::HandOnWeapon(katana, side, grip, slide, now, back)) {
                        worstBack = std::fmax(worstBack, Apart(back, hand));
                    }
                    ++cases;
                }
                const w::WeaponDef tanto = w::TantoDef(-4.7f, 36.1f, tanto::kGripDefault, tanto::kWeightDefault);
                hb::Spec t = hb::InHand(hb::Tanto(-4.7f, 36.1f, tanto::kGripDefault, tanto::kWeightDefault), side, grip);
                float old[16], now[16];
                const bool a = hb::FromHand(t, hand, old);
                const bool b = w::FrameFromHand(tanto, side, grip, 0.0f, hand, now);
                Check("equivalence: the tanto both ways", a && b);
                worst = std::fmax(worst, Apart(old, now));
                ++cases;
            }
        }
    }
    std::printf("  equivalence: %d cases, %.2g at most apart (cm or a hundredth of an axis)\n",
                cases, static_cast<double>(worst));
    Check("equivalence: the weapon system's frames are HeldBlade's within 1e-4", worst < 1e-4f);
    Check("equivalence: HandOnWeapon is FrameFromHand's inverse", worstBack < 1e-4f);
}

// One rule, both hands, the last grip.
void TestDecide() {
    const w::WeaponDef katana = w::KatanaDef();
    const w::WeaponDef tanto = w::TantoDef(-4.7f, 36.1f, tanto::kGripDefault, tanto::kWeightDefault);
    w::GripWhy why;
    Check("decide: along the guard: forward", w::DecideGrip(katana, 0.8f, true, G::Reverse, &why) == G::Forward &&
                                                  why == w::GripWhy::ThumbToGuard);
    Check("decide: toward the pommel: reverse", w::DecideGrip(katana, -0.8f, true, G::Forward, &why) == G::Reverse &&
                                                    why == w::GripWhy::ThumbToPommel);
    Check("decide: snapCos 0.2: 0.25 is forward", w::DecideGrip(katana, 0.25f, true, G::Reverse) == G::Forward);
    Check("decide: across: the last grip, reverse", w::DecideGrip(katana, 0.1f, true, G::Reverse, &why) == G::Reverse &&
                                                        why == w::GripWhy::Across);
    Check("decide: across: the last grip, forward", w::DecideGrip(katana, -0.1f, true, G::Forward) == G::Forward);
    Check("decide: not known: the last grip", w::DecideGrip(tanto, NAN, true, G::Forward, &why) == G::Forward &&
                                                  why == w::GripWhy::Unknown);
    // The force pull: the hand never met the handle: the last grip, whatever the hand.
    Check("decide: pulled from afar keeps reverse", w::DecideGrip(katana, 0.95f, false, G::Reverse, &why) == G::Reverse &&
                                                        why == w::GripWhy::NotMet);
    Check("decide: pulled from afar keeps forward", w::DecideGrip(tanto, -0.95f, false, G::Forward) == G::Forward);
    // Last grip: take reverse, drop, pull: reverse. Take forward, sheathe, pull: forward.
    w::WeaponState s = w::WeaponState::For(katana);
    Check("state: a fresh katana's last grip is its default", s.lastGrip == G::Forward && !s.taken);
    Check("state: a fresh tanto's is reverse", w::WeaponState::For(tanto).lastGrip == G::Reverse);
    s.Take(0, w::DecideGrip(katana, -0.9f, true, s.lastGrip), 0.0f);
    s.Release();
    const G pulled = w::DecideGrip(katana, 0.9f, false, s.lastGrip);
    s.Take(1, pulled);
    Check("last grip: taken reverse, dropped, pulled by the other hand: reverse", pulled == G::Reverse);
    s.Take(1, w::DecideGrip(katana, 0.9f, true, s.lastGrip));
    s.Release();
    Check("last grip: taken forward, sheathed, pulled: forward", w::DecideGrip(katana, -0.9f, false, s.lastGrip) == G::Forward);
    // The mirror: no side in the rule. A palm and its mirror image (X to -X) lie the same way
    // along a mirrored blade: the same grip, for 4,000 random cases.
    std::mt19937 rng(7);
    std::normal_distribution<float> n(0.0f, 1.0f);
    int same = 0;
    for (int i = 0; i < 4000; ++i) {
        float p[3] = {n(rng), n(rng), n(rng)}, b[3] = {n(rng), n(rng), n(rng)};
        const float lp = std::sqrt(p[0] * p[0] + p[1] * p[1] + p[2] * p[2]);
        const float lb = std::sqrt(b[0] * b[0] + b[1] * b[1] + b[2] * b[2]);
        const float along = (p[0] * b[0] + p[1] * b[1] + p[2] * b[2]) / (lp * lb);
        const float mirrored = (-p[0] * -b[0] + p[1] * b[1] + p[2] * b[2]) / (lp * lb);
        const G last = i % 2 ? G::Forward : G::Reverse;
        same += w::DecideGrip(tanto, along, true, last) == w::DecideGrip(tanto, mirrored, true, last);
    }
    Check("mirror: 4,000 mirrored hands, the same grip", same == 4000);
}

// The blend into the hand (HandAttach.h): reaches the target in its time, never more than a
// third of the turn in one image at 90 Hz, and a caught thing leaves at its own speed.
void TestBlend() {
    float from[16], to[16];
    std::mt19937 rng(3);
    RandomJoint(rng, from);
    RandomJoint(rng, to);
    attach::Blend b;
    Check("blend: starts", b.Start(from, 0.10f));
    float out[16], last[16];
    std::memcpy(last, from, sizeof(last));
    int images = 0;
    float biggest = 0.0f;
    while (b.Update(1.0f / 90.0f, to, out) && images < 100) {
        float d = 0.0f;
        for (int k = 0; k < 9; ++k) {
            d = std::fmax(d, std::fabs(out[k] - last[k]));
        }
        biggest = std::fmax(biggest, d);
        std::memcpy(last, out, sizeof(last));
        ++images;
    }
    Check("blend: there in 0.1 s (8 or 9 images at 90 Hz)", images >= 8 && images <= 9 && !b.active());
    float whole = 0.0f;
    for (int k = 0; k < 9; ++k) {
        whole = std::fmax(whole, std::fabs(to[k] - from[k]));
    }
    Check("blend: no image takes more than a third of the turn", biggest <= whole / 3.0f + 1e-4f);
    // The catch: leaves at the flight's speed.
    float still[16] = {1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1, 0, 0, 0, 100, 1};
    float hand[16] = {1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1, 0, 10, 0, 100, 1};
    const float v[3] = {300.0f, 0.0f, 0.0f};
    const float seconds = attach::GlideSeconds(10.0f, 300.0f);
    Check("glide: 10 cm at 300 cm/s: 0.04 s (the least)", std::fabs(seconds - 0.04f) < 1e-5f);
    Check("glide: never longer than 0.08 s (the snap)",
          attach::GlideSeconds(100.0f, 0.0f) == attach::kGlideMost && attach::kGlideMost == 0.08f);
    b.Start(still, 0.1f, v);
    b.Update(0.001f, hand, out);
    const float speed = (out[12] - still[12]) / 0.001f;
    Check("catch: leaves at its flight's speed, never stopped in mid-air", std::fabs(speed - 300.0f) < 15.0f);
    attach::Blend eased;
    eased.Start(still, 0.1f);
    eased.Update(0.001f, hand, out);
    Check("catch: the old ease starts from a standstill", std::fabs(out[12] - still[12]) / 0.001f < 5.0f);
    // The snap (HandAttach.h): the fallback when across.
    attach::Snap why;
    Check("snap: plus", attach::SnapAlong(0.5f, 0.2f, -1, &why) == 1 && why == attach::Snap::Plus);
    Check("snap: across keeps the fallback", attach::SnapAlong(0.0f, 0.2f, -1, &why) == -1 && why == attach::Snap::Across);
    // Offset and attach round trip.
    float grip[16], thing[16], offset[16], again[16];
    RandomJoint(rng, grip);
    RandomJoint(rng, thing);
    Check("offset: round trip", attach::OffsetOf(thing, grip, offset) && attach::Attach(offset, grip, again) &&
                                    Apart(again, thing) < 1e-4f);
}

// A third weapon plugs in as data: a spear with one long handle, forward only.
void TestPlugIn() {
    w::WeaponDef spear;
    spear.name = "a spear";
    spear.spec = hb::Katana(0.0f);
    spear.spec.tip = 180.0f;
    spear.grips[1].allowed = false;
    spear.defaultGrip = G::Forward;
    spear.handle = w::HandleSpan{-60.0f, 60.0f};
    w::GripWhy why;
    Check("plug-in: a forward-only weapon is always forward",
          w::DecideGrip(spear, -0.9f, true, G::Forward, &why) == G::Forward && why == w::GripWhy::OnlyOne);
    float hand[16] = {1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1, 0, 0, 0, 100, 1}, out[16];
    Check("plug-in: its frame from either hand", w::FrameFromHand(spear, 0, G::Forward, 0.0f, hand, out) &&
                                                     w::FrameFromHand(spear, 1, G::Forward, 0.0f, hand, out));
    Check("plug-in: two hands fit on its handle", w::HandsFit(spear.handle, 0.0f));
    Check("plug-in: the katana's class has the slide-up, the spear's (default) not",
          w::KatanaDef().cls.thumbSlideUp && !spear.cls.thumbSlideUp);
}

// The scabbards (ScabbardDef.h): the katana's grip is the verified one, unchanged; the tanto's
// sheath is held the same way, scaled to it, near its mouth below the tanto's guard; either hand
// by the same rule; SheathHold glides into it.
void TestScabbards() {
    const w::ScabbardDef katana = w::KatanaScabbardDef();
    Check("scabbard: the katana's numbers are Scabbard.h's and NativeDraw.h's",
          katana.length == scabbard::kKatanaTo && katana.radius == scabbard::kKatanaRadius &&
              katana.holster == nativedraw::kScabbard && katana.gripAt == nativedraw::kHoldMiddle &&
              std::fabs(katana.gripAt - 16.74f) < 0.01f);
    const float turns[2] = {0.0f, 3.1415927f};
    float worst = 0.0f;
    for (float turn : turns) {
        float own[16], inverse[16], in[16];
        nativedraw::HoldHand(turn, own);
        nativesword::Carry(attach::kIdentity, own, attach::kIdentity, inverse);
        w::ScabbardInHand(katana, 0, turn, in);
        worst = std::fmax(worst, Apart(in, inverse));
    }
    Check("scabbard: the katana's in the left hand is the game's grip, unchanged", worst < 1e-6f);
    // As recorded (NativeDraw.h's test): the wrist and its fingers' way.
    float hand[16];
    w::GripHand(katana, 0.0f, hand);
    Check("scabbard: the katana's grip as recorded",
          std::fabs(hand[12] - 6.65f) < 0.02f && std::fabs(hand[13] + 4.82f) < 0.02f &&
              std::fabs(hand[14] - 19.40f) < 0.02f && std::fabs(hand[0] + 0.42f) < 0.02f);

    for (float length : {26.0f, 36.1f}) {
        const w::ScabbardDef sheath = w::TantoSheathDef(length);
        char name[96];
        std::snprintf(name, sizeof(name), "sheath %.0f: Scabbard.h's and Tanto.h's numbers", length);
        Check(name, sheath.length == length + scabbard::kTantoMore &&
                        sheath.radius == scabbard::kTantoRadius && sheath.holster == tanto::kJoint &&
                        !sheath.curved);
        // Its own grip (bout 230): the fist right up under the guard, its fingers square round
        // the sheath, the thumb up it toward the mouth, the wrist nearer the thinner axis.
        std::snprintf(name, sizeof(name), "sheath %.0f: gripped right under the guard", length);
        Check(name, std::fabs(sheath.gripAt - (w::kFingerHalf + w::kGuardRoom)) < 1e-4f);
        float k[16], t[16];
        w::GripHand(katana, 0.0f, k);
        w::GripHand(sheath, 0.0f, t);
        std::snprintf(name, sizeof(name), "sheath %.0f: the fingers square round it, the thumb up it", length);
        Check(name, std::fabs(t[2]) < 1e-4f && t[10] > 0.9f && nativesword::Rigid(t));
        const float outK = std::hypot(k[12], k[13]), outT = std::hypot(t[12], t[13]);
        std::snprintf(name, sizeof(name), "sheath %.0f: the wrist beside the fist, nearer the axis", length);
        Check(name, outT < outK && outT > 5.0f && std::fabs(t[14] - sheath.gripAt) < 4.0f);
        // The same hand, turned: as far from the middle of its fingers as on the katana's
        // (less the thinner sheath).
        const float fromK = std::hypot(k[12], k[13], k[14] - katana.gripAt);
        const float fromT = std::hypot(t[12], t[13], t[14] - sheath.gripAt);
        std::snprintf(name, sizeof(name), "sheath %.0f: the same hand, rigidly turned", length);
        Check(name, fromT < fromK && fromT > fromK - (katana.radius - sheath.radius) - 0.05f);
        // One rule for both hands: the right holds it as the left does, mirrored (ScabbardDef.h
        // MirrorHold; bout 234: not through the blade frames, which dual_wield.txt's left_roll
        // turns). weapon_kit_selftest checks the mirror against the game's own grips.
        float in[2][16], mirrored[16];
        bool ok = true;
        for (int side = 0; side < 2; ++side) {
            ok = ok && w::ScabbardInHand(sheath, side, 0.0f, in[side]) && nativesword::Rigid(in[side]);
        }
        w::MirrorHold(in[0], mirrored);
        std::snprintf(name, sizeof(name), "sheath %.0f: one grip for both hands (mirrored)", length);
        Check(name, ok && Apart(in[1], mirrored) < 1e-6f);
        // From a hand: where ScabbardFromHand puts it, the hand holds it by the grip.
        float joint[16] = {1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1, 0, 10, 20, 100, 1}, frame[16], back[16];
        std::snprintf(name, sizeof(name), "sheath %.0f: the hand on it is the grip", length);
        Check(name, w::ScabbardFromHand(sheath, 0, 0.0f, joint, frame) &&
                        nativesword::Carry(joint, frame, attach::kIdentity, back) && Apart(back, t) < 1e-4f);
    }

    // SheathHold: taken, it glides from where it was taken into the grip, then follows the hand.
    const w::ScabbardDef sheath = w::TantoSheathDef(26.0f);
    scabbard::SheathHold hold;
    scabbard::SheathHold::Input in;
    in.dt = 1.0f / 90.0f;
    in.side = 1;
    in.grip = true;
    in.take = true;
    in.handValid = true;
    in.homeValid = true;
    const float home[16] = {1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1, 0, 20, -10, 100, 1};
    const float handAt[16] = {1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1, 0, 25, -12, 95, 1};
    std::memcpy(in.home, home, sizeof(home));
    std::memcpy(in.hand, handAt, sizeof(handAt));
    in.gripKnown = w::ScabbardInHand(sheath, 1, 0.0f, in.gripPose);
    scabbard::SheathHold::Output out = hold.Update(in);
    Check("sheath hold: taken where it was (its glide just begun)", out.taken && Apart(out.pose, home) < 0.2f);
    in.take = false;
    for (int i = 0; i < 30; ++i) {
        out = hold.Update(in);
    }
    float want[16];
    w::ScabbardFromHand(sheath, 1, 0.0f, handAt, want);
    Check("sheath hold: glided into the grip", out.held && Apart(out.pose, want) < 1e-4f);
    scabbard::SheathHold plain;
    in.take = true;
    in.gripKnown = false;
    plain.Update(in);
    in.take = false;
    out = plain.Update(in);
    Check("sheath hold: without the grip, held where it was taken (as before)", Apart(out.pose, home) < 1e-4f);
}

}  // namespace

int main() {
    TestEquivalence();
    TestDecide();
    TestBlend();
    TestPlugIn();
    TestScabbards();
    std::printf("weapon_selftest: %d checks, %d failed\n", g_checks, g_failures);
    return g_failures == 0 ? 0 : 1;
}
