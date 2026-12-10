// Offline checks for the weapon kit (src/game/WeaponKit.h, src/game/DrawSheathe.h, Weapon.h
// ScabbardInHand, ScabbardDef.h MirrorHold, Grab.h Item::holder): what makes the katana feel
// good, as shared functions over a WeaponDef. Old against new on the katana (its own functions,
// HiltAnchor.h, HeldBlade.h and NativeDraw.h's numbers, give the same answers), the tanto through
// the same functions (its old Tanto.h answers unchanged), and the two bout-234 fixes: the
// tanto's sheath in the right hand (the left hand's grip, mirrored) and the tanto drawn from its
// sheath held in the other hand.
//
//   build\bin\weapon_kit_selftest.exe

#include <cmath>
#include <cstdio>
#include <cstring>
#include <random>

#include "game/Grab.h"
#include "game/Scabbard.h"
#include "game/WeaponKit.h"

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
    std::memcpy(out, m, sizeof(m));
}

bool SameHand(const nativearms::HandTarget& a, const nativearms::HandTarget& b) {
    return std::memcmp(&a, &b, sizeof(a)) == 0;  // bit for bit
}

float Degrees(const float a[3], const float b[3]) {
    const float d = a[0] * b[0] + a[1] * b[1] + a[2] * b[2];
    return std::acos(std::fmax(-1.0f, std::fmin(1.0f, d))) * 57.29578f;
}

// --- The hand on the handle: the katana, old against new --------------------------------------
void TestKatanaAnchor() {
    const w::WeaponDef katana = w::KatanaDef();
    bool middle = true, slide = true;
    float worstSlide = 0.0f;
    for (int i = -260; i <= 60; ++i) {
        const float s = 0.1f * static_cast<float>(i);  // -26 to 6 cm, past both ends
        middle = middle && w::FingersAt(katana, s) == hilt::Middle(s);
        const float wrist = hilt::kWrist[2] + s;
        worstSlide = std::fmax(worstSlide, std::fabs(w::SlideFor(katana, wrist) - hilt::SlideFor(wrist)));
    }
    slide = worstSlide < 1.0e-4f;
    Check("katana: the fingers' middle is hilt::Middle, bit for bit, -26 to 6 cm", middle);
    Check("katana: the slide down the hilt is hilt::SlideFor (within 0.1 mm)", slide);
    Check("katana: its slide for an unknown wrist is 0, as hilt::SlideFor",
          w::SlideFor(katana, NAN) == 0.0f && hilt::SlideFor(NAN) == 0.0f);
    Check("katana: the wrist at the top of the hilt is the game's (hilt::kWrist)",
          std::fabs(w::WristAt(katana, 0.0f) - hilt::kWrist[2]) < 1.0e-4f);

    // The drawing hand kept on the hilt: HeldBlade.h HandFor of the katana's spec, both hands,
    // both grips, slides along the hilt, random frames.
    std::mt19937 rng(7);
    bool same = true;
    int cases = 0;
    for (int n = 0; n < 200; ++n) {
        float frame[16];
        RandomJoint(rng, frame);
        for (int side = 0; side < 2; ++side) {
            for (const G g : {G::Forward, G::Reverse}) {
                for (const float s : {0.0f, -3.0f, -9.5f, hilt::kLowest}) {
                    nativearms::HandTarget before{}, after{};
                    const bool a = hb::HandFor(hb::InHand(hb::Katana(s), side, g), frame, &before);
                    const bool b = w::HandOnHandle(katana, side, g, s, frame, &after);
                    same = same && a == b && (!a || SameHand(before, after));
                    ++cases;
                }
            }
        }
    }
    char name[128];
    std::snprintf(name, sizeof(name), "katana: the hand on its hilt is HeldBlade.h's, bit for bit (%d cases)", cases);
    Check(name, same);

    bool share = true;
    for (int i = 0; i <= 20; ++i) {
        const float place = 0.05f * static_cast<float>(i);
        for (const float weight : {0.0f, 0.3f, 1.0f}) {
            share = share && w::DrawnHandShare(true, place, weight) == hilt::HandShare(true, place, weight) &&
                    w::DrawnHandShare(false, place, weight) == hilt::HandShare(false, place, weight);
        }
    }
    Check("katana: the drawn hand's share on the hilt is hilt::HandShare", share);
}

// --- The draw and sheathe numbers: the katana's, old against new ------------------------------
void TestKatanaSheathe() {
    const w::SheatheDef k = w::KatanaSheathe();
    Check("katana: its blade past the mouth is NativeDraw.h kClear", w::kKatanaClear == nativedraw::kClear);
    Check("katana: free at NativeDraw.h kFree", w::FreeAt(k, nativedraw::kClear) == nativedraw::kFree);
    Check("katana: let go deep enough at NativeDraw.h kDeep", w::DeepAt(k, nativedraw::kClear) == nativedraw::kDeep);
    Check("katana: its turn into the hand is NativeDraw.h kTurn", k.turnTime == nativedraw::kTurn);
    Check("katana: its escape is NativeDraw.h kEscapeMs",
          k.escapeTime == static_cast<float>(nativedraw::kEscapeMs) / 1000.0f);
    Check("katana: a held scabbard let go past NativeDraw.h kHip falls", k.dropFrom == nativedraw::kHip);
    // SwordDraw's kArmMs (700) and kPointsIn (cos 90) are private to its machine: the numbers.
    Check("katana: armed after SwordDraw's 700 ms, a tip that points in (cos 90)",
          k.armTime == 0.7f && k.alignHeld == 0.0f);
    bool rules = true;
    for (int i = 0; i <= 1000; ++i) {
        const float travel = 0.1f * static_cast<float>(i);  // 0 to 100 cm
        rules = rules && w::Freed(k, travel, nativedraw::kClear) == (travel >= nativedraw::kFree) &&
                w::PutAwayOnRelease(k, travel, nativedraw::kClear) == (travel <= nativedraw::kDeep);
    }
    Check("katana: free and put away exactly where NativeDraw.h compares, 0 to 100 cm", rules);
    Check("katana: the escape after a second at the mouth",
          !w::EscapeDue(k, 0.99f) && w::EscapeDue(k, 1.0f));
}

// --- The tanto through the same functions: its old answers unchanged ---------------------------
// Tanto.h's AnchorWeight before the kit (2026-12-08), for the comparison.
float OldAnchorWeight(tanto::State state, float turn, float was, float dt) {
    // 2026-12-10: the drawing hand locks on in 0.06 s (was 0.12: "tightened up").
    const float step = dt > 0.0f && dt <= 0.5f ? dt / 0.06f : 0.0f;
    switch (state) {
        case tanto::State::Sliding:
        case tanto::State::Inserting: return std::fmin(1.0f, was + step);
        case tanto::State::Held: return std::fmin(was, std::fmax(0.0f, 1.0f - turn));
        case tanto::State::Returning:
        case tanto::State::Dropped:
        case tanto::State::Stored: return std::fmax(0.0f, was - step);
    }
    return 0.0f;
}

void TestTanto() {
    bool fingers = true, noSlide = true;
    for (const float handle : {-4.7f, -3.0f, -8.0f}) {
        for (const float grip : {-20.0f, 0.0f, 2.5f, 7.0f, 20.0f}) {
            const w::WeaponDef t = w::TantoDef(handle, 36.1f, grip, tanto::kWeightDefault);
            fingers = fingers && w::FingersAt(t, 0.0f) == tanto::HandOn(handle, grip) &&
                      w::FingersAt(t, -6.0f) == tanto::HandOn(handle, grip);
            noSlide = noSlide && w::SlideFor(t, -12.0f) == 0.0f && w::SlideFor(t, 3.0f) == 0.0f;
        }
    }
    Check("tanto: the fingers' middle is Tanto.h HandOn (grip toward the guard)", fingers);
    Check("tanto: its handle does not slide", noSlide);

    // The hand on its handle: HeldBlade.h HandFor of its spec (CameraProbe.cpp TantoHandle).
    std::mt19937 rng(11);
    bool same = true;
    for (int n = 0; n < 100; ++n) {
        float frame[16];
        RandomJoint(rng, frame);
        for (int side = 0; side < 2; ++side) {
            for (const G g : {G::Forward, G::Reverse}) {
                const w::WeaponDef t = w::TantoDef(-4.7f, 36.1f, 2.5f, 0.35f);
                nativearms::HandTarget before{}, after{};
                const bool a = hb::HandFor(hb::InHand(hb::Tanto(-4.7f, 36.1f, 2.5f, 0.35f), side, g), frame, &before);
                const bool b = w::HandOnHandle(t, side, g, 0.0f, frame, &after);
                same = same && a == b && (!a || SameHand(before, after));
            }
        }
    }
    Check("tanto: the hand on its handle is HeldBlade.h's, bit for bit", same);

    const w::SheatheDef s = w::TantoSheathe();
    // 2026-12-10, "a little bit more magnetic": the mouth 6 to 8 cm, the line cos 35 to cos 45,
    // drawn in at 30 cm/s once caught (DrawSheathe.h TantoSheathe).
    Check("tanto: its draw numbers (0.6, 0.4, 8, 14, cos 45, 0.16 s, 120 cm/s, 4 cm, in at 30 cm/s)",
          s.freeShare == 0.6f && s.deepShare == 0.4f && s.mouth == 8.0f && s.nearMouth == 14.0f &&
              s.align == w::kTantoSheatheAlign && s.turnTime == 0.16f && s.backSpeed == 120.0f &&
              s.outPast == 4.0f && s.pullIn == 30.0f);
    Check("tanto: its escape and held-sheath numbers (10 cm, 1 s, cos 90, 20 cm, 0.7 s, 14, 8)",
          s.escapeReach == 10.0f && s.escapeTime == 1.0f && s.alignHeld == 0.0f && s.armAway == 20.0f &&
              s.armTime == 0.7f && s.mouthHeld == 14.0f && s.mouthHeldDepth == 8.0f);
    Check("katana: no magnet (its own machine)", w::KatanaSheathe().pullIn == 0.0f);
    Check("tanto: the katana's shares and times, a short blade's mouth",
          s.freeShare == w::KatanaSheathe().freeShare && s.deepShare == w::KatanaSheathe().deepShare &&
              s.turnTime == w::KatanaSheathe().turnTime && s.escapeTime == w::KatanaSheathe().escapeTime &&
              s.armTime == w::KatanaSheathe().armTime);
    Check("tanto: Tanto.h's names read the def", tanto::kFree == s.freeShare && tanto::kDeep == s.deepShare &&
                                                      tanto::kTurnTime == s.turnTime &&
                                                      tanto::kEscapeTime == s.escapeTime &&
                                                      tanto::kArmTime == s.armTime);
    bool anchor = true;
    const tanto::State states[] = {tanto::State::Stored,    tanto::State::Sliding, tanto::State::Held,
                                   tanto::State::Inserting, tanto::State::Returning, tanto::State::Dropped};
    for (const tanto::State st : states) {
        for (const float turn : {0.0f, 0.3f, 1.0f}) {
            for (const float was : {0.0f, 0.4f, 1.0f}) {
                for (const float dt : {-1.0f, 0.0f, 0.011f, 0.05f, 0.6f}) {
                    anchor = anchor && tanto::AnchorWeight(st, turn, was, dt) == OldAnchorWeight(st, turn, was, dt);
                }
            }
        }
    }
    Check("tanto: its hand kept on the handle (KeptOnHandle) as its old AnchorWeight, at 0.06 s", anchor);

    // Its machine on the kit's numbers: a draw frees at 60% of the blade, a release at 40%
    // puts it away, the escape after a second, as before.
    tanto::Draw d;
    tanto::Draw::Input in;
    in.dt = 1.0f / 90.0f;
    in.known = true;
    in.grip = true;
    in.take = true;
    in.handValid = true;
    in.length = 30.0f;
    tanto::Draw::Output out = d.Update(in);
    Check("tanto draw: taken", out.event == tanto::Event::Took && out.state == tanto::State::Sliding);
    in.take = false;
    in.hand[2] = -17.9f;
    out = d.Update(in);
    Check("tanto draw: not free at 17.9 of 30 cm", out.state == tanto::State::Sliding);
    in.hand[2] = -18.0f;
    out = d.Update(in);
    Check("tanto draw: free at 18 of 30 cm (60%)", out.event == tanto::Event::Freed);
    tanto::Draw custom(w::KatanaSheathe());
    Check("tanto draw: any SheatheDef runs the same machine", custom.def().freeShare == 0.6f &&
                                                                 std::strcmp(custom.def().name, "the katana's") == 0);
    // A reset (back in its sheath) keeps its numbers.
    in.take = true;
    in.hand[2] = 0.0f;
    custom.Update(in);
    in.known = false;
    custom.Update(in);
    Check("tanto draw: put back, it keeps its numbers", std::strcmp(custom.def().name, "the katana's") == 0);
}

// --- The scabbard in either hand: the right holds it as the left, mirrored ---------------------
void TestMirror() {
    // The mirror of the left hand's two-hand grip on the hilt is the right hand's own grip on it:
    // the two hands' joints are mirror images (the check of MirrorHold on the game's grips).
    dualwield::g_leftRoll.store(0.0f);
    float left[16], right[16], mirrored[16];
    w::Calibration(0, left);
    w::Calibration(1, right);
    w::MirrorHold(left, mirrored);
    const float place = std::hypot(mirrored[12] - right[12], mirrored[13] - right[13], mirrored[14] - right[14]);
    std::printf("  the left's hilt grip mirrored: %.1f cm and %.1f deg (axis) from the right's own\n", place,
                Degrees(mirrored + 8, right + 8));
    Check("mirror: the left's hilt grip, mirrored, is the right's own (within 2 cm, 12 deg)",
          place < 2.0f && Degrees(mirrored + 8, right + 8) < 12.0f);
    Check("mirror: a proper turn", nativesword::Rigid(mirrored));

    // The tanto's sheath (bout 240, 18:51:07-18:51:13): it was the katana scabbard's measured
    // left grip turned "square" and, in the right hand, mirrored; in the recording its handle
    // lay across the right palm and the fingers never wrapped it. The game's own grip on the
    // katana's scabbard lies along the line the left fist closes on (the hilt's), end for end:
    // so the sheath is now held on that line in each hand (ScabbardDef.h GripKind::LikeHilt).
    {
        float scab[16], hiltLeft[16];
        w::ScabbardInHand(w::KatanaScabbardDef(), 0, 0.0f, scab);
        dualwield::HandGripFrame(0, attach::kIdentity, 0.0f, hiltLeft);
        const float minus[3] = {-hiltLeft[8], -hiltLeft[9], -hiltLeft[10]};
        const float off = Degrees(scab + 8, minus);
        std::printf("  the game's katana scabbard grip: %.0f deg off the left hilt's line, end for end\n", off);
        Check("sheath: the game's own scabbard grip lies along the fist's hilt line, end for end (within 25 deg)",
              off < 25.0f);
    }
    for (const float length : {26.0f, 36.1f}) {
        const w::ScabbardDef sheath = w::TantoSheathDef(length);
        float in[2][3][16];
        int k = 0;
        for (const float roll : {-90.0f, 0.0f, 90.0f}) {
            dualwield::g_leftRoll.store(roll);
            for (int side = 0; side < 2; ++side) {
                w::ScabbardInHand(sheath, side, 0.0f, in[side][k]);
            }
            ++k;
        }
        dualwield::g_leftRoll.store(-90.0f);
        bool rollFree = true;
        for (int side = 0; side < 2; ++side) {
            for (int i = 0; i < 16; ++i) {
                rollFree = rollFree && in[side][0][i] == in[side][1][i] && in[side][1][i] == in[side][2][i];
            }
        }
        Check("sheath: neither hand's grip turns with dual_wield.txt's left_roll", rollFree);
        for (int side = 0; side < 2; ++side) {
            const float* m = in[side][0];
            char name[160];
            std::snprintf(name, sizeof(name), "sheath %.0f, %s hand: a proper turn", length, side ? "right" : "left");
            Check(name, nativesword::Rigid(m));
            // On the hilt's line of that hand's own grip (the katana's, in that hand), its mouth
            // toward the hilt's tip (the thumb's side), the fingers' middle in the fist.
            float cal[16];
            dualwield::HandGripFrame(side, attach::kIdentity, 0.0f, cal);
            const float minus[3] = {-cal[8], -cal[9], -cal[10]};
            const float off = Degrees(m + 8, minus);
            std::snprintf(name, sizeof(name), "sheath %.0f, %s hand: along its fist's hilt line, end for end (%.2f deg)",
                          length, side ? "right" : "left", off);
            Check(name, off < 0.1f);
            float fr[3];
            for (int i = 0; i < 3; ++i) {
                fr[i] = m[12 + i] + m[8 + i] * sheath.gripAt;
            }
            const float rel[3] = {fr[0] - cal[12], fr[1] - cal[13], fr[2] - cal[14]};
            const float along = rel[0] * cal[8] + rel[1] * cal[9] + rel[2] * cal[10];
            const float fromLine = std::sqrt(std::fmax(0.0f, rel[0] * rel[0] + rel[1] * rel[1] + rel[2] * rel[2] - along * along));
            std::snprintf(name, sizeof(name), "sheath %.0f, %s hand: its grip spot in the fist (%.1f cm off the line, %.1f along)",
                          length, side ? "right" : "left", fromLine, along);
            Check(name, fromLine < 1.0f && std::fabs(along - hilt::Middle(0.0f)) < 1.0e-3f);
            // ScabbardFromHand: the hand on it is the grip.
            const float joint[16] = {1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1, 0, 10, 20, 100, 1};
            float frame[16], want[16];
            nativedraw::Compose(m, joint, want);
            bool at = w::ScabbardFromHand(sheath, side, 0.0f, joint, frame);
            for (int i = 0; i < 16; ++i) {
                at = at && std::fabs(frame[i] - want[i]) < 1.0e-4f;
            }
            std::snprintf(name, sizeof(name), "sheath %.0f, %s hand: from the hand, it is at the grip", length,
                          side ? "right" : "left");
            Check(name, at);
        }
    }
    // The katana's scabbard in the left hand: the game's grip, unchanged (NativeDraw.h HoldHand).
    for (const float turn : {0.0f, 3.1415927f}) {
        float own[16], inverse[16], in[16];
        nativedraw::HoldHand(turn, own);
        nativesword::Carry(attach::kIdentity, own, attach::kIdentity, inverse);
        w::ScabbardInHand(w::KatanaScabbardDef(), 0, turn, in);
        bool same = true;
        for (int i = 0; i < 16; ++i) {
            same = same && std::fabs(in[i] - inverse[i]) < 1.0e-6f;
        }
        Check("katana: its scabbard in the left hand is NativeDraw.h's grip, unchanged", same);
    }
}

// --- A weapon and its scabbard in the two hands together --------------------------------------
void TestTogether() {
    Check("hold: nobody holds the scabbard: either hand draws", w::HolderAllows(-1, 0) && w::HolderAllows(-1, 1));
    Check("hold: the scabbard in the left: the right draws, not the left",
          w::HolderAllows(0, 1) && !w::HolderAllows(0, 0));
    Check("hold: the scabbard in the right: the left draws, not the right (bout 234)",
          w::HolderAllows(1, 0) && !w::HolderAllows(1, 1));
    Check("hold: only a free hand, only with the weapon in it",
          w::MayDrawFromScabbard(1, 0, true, true) && !w::MayDrawFromScabbard(1, 0, false, true) &&
              !w::MayDrawFromScabbard(1, 0, true, false) && !w::MayDrawFromScabbard(1, 1, true, true));

    // The grab core (bout 234, 13:50:31 to 13:50:43): the tanto's sheath in the RIGHT hand with
    // the tanto in it; the left hand at the tanto's handle, by the mouth. It hovered the sheath's
    // body (held by the other hand: "takes it over"), so seven left grips took nothing. Now the
    // held sheath is not the left's to hover: the tanto's handle is.
    namespace gs = tsv::grabsys;
    gs::Reaches reaches;
    float frame[16];
    gs::Identity(frame);
    frame[12] = 20.0f;
    frame[13] = -10.0f;
    frame[14] = 100.0f;  // the sheath, its mouth at its 0, the tanto's handle toward -Z
    gs::Item items[2];
    items[0] = gs::Tanto(frame, gs::State::InSlot, -4.7f, false, reaches);
    items[1] = gs::Sheath(frame, gs::State::Held, 36.1f, reaches);
    items[1].heldBy = 1;
    // The left palm round the handle just above the mouth: 1 cm from the mouth, across it.
    const float fist[3] = {20.0f, -10.0f + 2.0f, 99.0f};
    const float axis[3] = {0.0f, 0.0f, 1.0f};
    const float wrist[3] = {20.0f, -10.0f + 7.0f, 99.0f};
    gs::Hand left;
    gs::MakeHand(0, fist, axis, wrist, &left);
    const gs::Weights weights;
    const gs::Ranking r = gs::Rank(left, items, 2, weights);
    Check("grab: the left hand at the handle hovers the tanto, not the sheath in the right hand",
          r.best.valid() && r.best.item == 0);
    bool secondary = false;
    Check("grab: a held sheath is never the other hand's to hover",
          !gs::MayHover(left, items[1], items[1].handles[0], &secondary));
    // Its owner hand still has it; on the belt it is either hand's, as before.
    items[1].state = gs::State::InSlot;
    items[1].heldBy = -1;
    Check("grab: the sheath on the belt is the left's to take, as before",
          gs::MayHover(left, items[1], items[1].handles[0], &secondary));
    // Bout 240 (18:51:09-18:51:13): the left hand at the tanto held up in the right never
    // hovered it within the belt's 9 cm. Held in a hand, its sheath is drawn from as the katana's
    // scabbard in the left hand is: within the katana's hilt reach.
    {
        const float far[3] = {20.0f, -10.0f + 13.0f, 99.0f};  // 13 cm off the handle's axis
        const float farWrist[3] = {20.0f, -10.0f + 20.0f, 99.0f};
        gs::Hand reach;
        gs::MakeHand(0, far, axis, farWrist, &reach);
        gs::Item held[2] = {gs::Tanto(frame, gs::State::InSlot, -4.7f, false, reaches, true),
                            gs::Sheath(frame, gs::State::Held, 36.1f, reaches)};
        held[1].heldBy = 1;
        const gs::Ranking near = gs::Rank(reach, held, 2, weights);
        gs::Item belt[2] = {gs::Tanto(frame, gs::State::InSlot, -4.7f, false, reaches),
                            gs::Sheath(frame, gs::State::InSlot, 36.1f, reaches)};
        const gs::Ranking onBelt = gs::Rank(reach, belt, 2, weights);
        Check("grab: its sheath in the other hand, the tanto within the katana's hilt reach (13 cm)",
              near.best.valid() && near.best.item == 0 && held[0].handles[0].reach == reaches.hilt);
        Check("grab: on the belt its reach is the tanto's own, as before",
              belt[0].handles[0].reach == reaches.tanto && !(onBelt.best.valid() && onBelt.best.item == 0));
    }
    // The katana's scabbard is not marked (its behaviour unchanged).
    Check("grab: the katana's scabbard unchanged (not a holder in the core yet)",
          !gs::Scabbard(frame, gs::State::Held, reaches).holder && gs::Sheath(frame, gs::State::Held, 30.0f, reaches).holder);
}


// --- Harder to grab the sheath, easier the tanto (the owner, 2026-12-08) -----------------------
// A fist walked down the tanto and its sheath on the belt (its mouth at 0, the handle toward -Z,
// the sheath toward +Z), the palm `off` cm from the axis, the fist along it (`axisZ` 1) or
// across it (0): the first Z where the grab core's best is the sheath (NAN: never). `old`: the
// core before (no preference, the sheath's body from its mouth).
float SheathFrom(bool old, float off, float axisZ, bool* stays = nullptr) {
    namespace gs = tsv::grabsys;
    gs::Reaches reaches;
    float frame[16];
    gs::Identity(frame);
    gs::Item items[2] = {gs::Tanto(frame, gs::State::InSlot, -4.7f, false, reaches),
                         gs::Sheath(frame, gs::State::InSlot, 36.1f, reaches)};
    if (old) {
        items[0].handles[0].prefer = 0.0f;
        items[1].handles[0].prefer = 0.0f;
        items[1].handles[0].to[2] = 0.0f;
    }
    const gs::Weights weights;
    float from = NAN;
    if (stays) {
        *stays = true;
    }
    for (int i = -40; i <= 120; ++i) {
        const float z = 0.25f * static_cast<float>(i);  // -10 to 30 cm
        const float fist[3] = {off, 0.0f, z};
        // Along: the fist's axis down the sheath; across: at a right angle to it and to the palm.
        const float a[3] = {0.0f, axisZ > 0.5f ? 0.0f : 1.0f, axisZ > 0.5f ? 1.0f : 0.0f};
        const float wrist[3] = {off + 5.0f, 0.0f, z};
        gs::Hand h;
        if (!gs::MakeHand(0, fist, a, wrist, &h)) {
            continue;
        }
        const gs::Ranking r = gs::Rank(h, items, 2, weights);
        const bool sheath = r.best.valid() && r.best.item == 1;
        if (sheath && !std::isfinite(from)) {
            from = z;
        }
        if (std::isfinite(from) && !sheath && z <= 30.0f && stays) {
            *stays = false;  // the tanto again further down the sheath
        }
    }
    return from;
}

void TestPreferWeapon() {
    const float grip = w::TantoSheathDef(36.1f).gripAt;  // the middle of the fingers on its grip
    for (const float off : {0.0f, 2.0f, 4.0f}) {
        for (const float along : {1.0f, 0.0f}) {
            bool stays = false;
            const float was = SheathFrom(true, off, along), now = SheathFrom(false, off, along, &stays);
            std::printf("  a fist %.0f cm off the axis, %s: the sheath from Z %.2f (was %.2f; its grip spot %.1f)\n",
                        off, along > 0.5f ? "along it" : "across it", now, was, grip);
            char name[160];
            std::snprintf(name, sizeof(name),
                          "prefer: %.0f cm off, %s: the sheath only below the handle, by its grip spot (%.2f)",
                          off, along > 0.5f ? "along" : "across", now);
            Check(name, std::isfinite(now) && now > 0.5f && now <= grip);
            std::snprintf(name, sizeof(name), "prefer: %.0f cm off, %s: the sheath all the way down from there",
                          off, along > 0.5f ? "along" : "across");
            Check(name, stays);
            std::snprintf(name, sizeof(name), "prefer: %.0f cm off, %s: the tanto's further down than before",
                          off, along > 0.5f ? "along" : "across");
            Check(name, !std::isfinite(was) || now >= was);
        }
    }
    const w::ScabbardDef t = w::TantoSheathDef(26.0f), k = w::KatanaScabbardDef();
    Check("prefer: data on the ScabbardDef, as the grab core has it",
          t.grab.weapon == w::kTantoGrabPrefer && t.grab.holder == w::kTantoSheathGrabPenalty &&
              t.grab.holderFrom == w::kTantoSheathGrabFrom);
    // The katana and its scabbard: verified (the hilt and the mouth), left as they were.
    namespace gs = tsv::grabsys;
    gs::Reaches reaches;
    float frame[16];
    gs::Identity(frame);
    const gs::Item katana = gs::Katana(frame, gs::State::InSlot, reaches);
    const gs::Item scabbard = gs::Scabbard(frame, gs::State::InSlot, reaches);
    Check("prefer: the katana's are 0 (its verified hilt-and-mouth choice unchanged)",
          k.grab.weapon == 0.0f && k.grab.holder == 0.0f && katana.handles[0].prefer == 0.0f &&
              scabbard.handles[0].prefer == 0.0f && scabbard.handles[0].to[2] == 10.0f);
}

}  // namespace

int main() {
    TestKatanaAnchor();
    TestKatanaSheathe();
    TestTanto();
    TestMirror();
    TestTogether();
    TestPreferWeapon();
    std::printf("weapon_kit_selftest: %d checks, %d failed\n", g_checks, g_failures);
    return g_failures == 0 ? 0 : 1;
}
