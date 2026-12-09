// Offline checks for a change of main hand with both hands on a weapon (src/game/Regrip.h,
// bout 243: "I grip the bottom of the hilt and then the top, and it glitched my orientation,
// and it would snap my hands up"): the pass and the hand-over keep the blade where it is
// (within 1 mm and 0.5 degrees), the bottom-then-top grips never turn it over, chains of
// hand-overs do not drift, a turn round the handle survives HandFor, and what is left over is
// eased out over kEase.
//
//   build\bin\regrip_selftest.exe

#include <cmath>
#include <cstdio>
#include <cstring>

#include "game/Regrip.h"

using namespace tsv;
namespace hb = tsv::heldblade;
namespace dw = tsv::dualwield;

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

constexpr float kMm = 0.1f;     // cm
constexpr float kDeg = 0.5f;

// A rigid frame turned `deg` about the unit `axis`, at `at`.
void Turned(const float axis[3], float deg, const float at[3], float out[16]) {
    const float r = deg * 0.017453292f, c = std::cos(r), s = std::sin(r), t = 1.0f - c;
    const float x = axis[0], y = axis[1], z = axis[2];
    // Rows are the frame's axes.
    const float m[3][3] = {{t * x * x + c, t * x * y + s * z, t * x * z - s * y},
                           {t * x * y - s * z, t * y * y + c, t * y * z + s * x},
                           {t * x * z + s * y, t * y * z - s * x, t * z * z + c}};
    for (int row = 0; row < 3; ++row) {
        for (int k = 0; k < 3; ++k) {
            out[row * 4 + k] = m[row][k];
        }
        out[row * 4 + 3] = 0.0f;
    }
    for (int k = 0; k < 3; ++k) {
        out[12 + k] = at[k];
    }
    out[15] = 1.0f;
}

// `frame` turned further by `deg` about the world axis `axis` through its own point.
void TurnBy(float frame[16], const float axis[3], float deg) {
    const float zero[3] = {0.0f, 0.0f, 0.0f};
    float turn[16], out[16];
    Turned(axis, deg, zero, turn);
    for (int row = 0; row < 3; ++row) {
        for (int k = 0; k < 3; ++k) {
            out[row * 4 + k] = frame[row * 4] * turn[k] + frame[row * 4 + 1] * turn[4 + k] +
                               frame[row * 4 + 2] * turn[8 + k];
        }
        out[row * 4 + 3] = 0.0f;
    }
    for (int k = 0; k < 4; ++k) {
        out[12 + k] = frame[12 + k];
    }
    std::memcpy(frame, out, sizeof(out));
}

// The blade where it is, `a`, against where the new main hand puts it, `b`: the same within
// 1 mm (at its pommel, hand, guard and tip) and 0.5 degrees.
bool Same(const float a[16], const float b[16], float* worstCm = nullptr, float* worstDeg = nullptr) {
    float cm = 0.0f;
    for (float along : {-20.0f, 0.0f, 9.0f, 85.0f}) {
        cm = std::fmax(cm, regrip::PointApart(a, b, along));
    }
    const float deg = regrip::FrameAngle(a, b);
    if (worstCm) {
        *worstCm = std::fmax(*worstCm, cm);
    }
    if (worstDeg) {
        *worstDeg = std::fmax(*worstDeg, deg);
    }
    return cm <= kMm && deg <= kDeg;
}

// The second hand of `side` posed on the blade `sword` as PoseJinArms poses it (the fingers'
// middle at `spot`, turned `turnDeg` round the handle), and its joint.
bool PosedSecond(int side, const float sword[16], float spot, float turnDeg, float joint[16]) {
    float at[16];
    std::memcpy(at, sword, sizeof(at));
    const float by = spot - hilt::Middle(0.0f);
    for (int k = 0; k < 3; ++k) {
        at[12 + k] += sword[8 + k] * by;
    }
    dw::RollAboutZ(at, turnDeg);
    nativearms::HandTarget hand{};
    const bool ok = side == 1 ? hilt::Grip(at, 0.0f, &hand)
                              : hilt::LeftGrip(at, dw::LeftAloneSlide(0.0f), 0.0f, &hand);
    return ok && dw::HandJoint(side, hand, joint);
}

// A change of main hand to `side`, whose joint is `joint`, at its `spot` on the handle: the
// katana's spec as KeepOnRegrip makes it, and the blade from it.
hb::Spec Regrip(int side, const float joint[16], float spot, dw::Grip chosen, const float sword[16],
                regrip::Kept* kept, float out[16]) {
    const float slide = regrip::KatanaSlideAt(spot);
    hb::Spec spec = hb::InHand(hb::Katana(slide), side, chosen);
    *kept = regrip::Keep(&spec, joint, sword);
    hb::FromHand(spec, joint, out);
    return spec;
}

void TestNumbers() {
    Check("slide at the right's own place is 0", std::fabs(regrip::KatanaSlideAt(hilt::Middle(0.0f))) < 1e-5f);
    Check("slide at -10 is -10 - Middle(0)",
          std::fabs(regrip::KatanaSlideAt(-10.0f) - (-10.0f - hilt::Middle(0.0f))) < 1e-5f);
    Check("slide below the lowest is clamped", regrip::KatanaSlideAt(-40.0f) == hilt::kLowest);
    Check("slide above the top is clamped", regrip::KatanaSlideAt(30.0f) == 0.0f);
    Check("slide not a number is 0", regrip::KatanaSlideAt(NAN) == 0.0f);
    Check("way: toward the guard forward", regrip::KeepWay(0.2f, dw::Grip::Reverse) == dw::Grip::Forward);
    Check("way: toward the pommel reverse", regrip::KeepWay(-0.2f, dw::Grip::Forward) == dw::Grip::Reverse);
    Check("way: across still keeps the blade's way (no last grip)",
          regrip::KeepWay(-0.05f, dw::Grip::Forward) == dw::Grip::Reverse);
    Check("way: unknown keeps the fallback", regrip::KeepWay(NAN, dw::Grip::Reverse) == dw::Grip::Reverse);
}

// HandFor undoes FromHand with a turn round the handle, either hand, either way.
void TestRollInverse() {
    const float axis[3] = {0.48f, 0.6f, 0.64f};
    const float at[3] = {12.0f, -30.0f, 110.0f};
    float joint[16];
    Turned(axis, 63.0f, at, joint);
    for (int side = 0; side < 2; ++side) {
        for (dw::Grip way : {dw::Grip::Forward, dw::Grip::Reverse}) {
            for (float roll : {0.0f, 37.0f, -121.0f, 180.0f}) {
                hb::Spec spec = hb::InHand(hb::Katana(-6.0f), side, way);
                spec.roll = roll;
                float sword[16], back[16], joint2[16];
                nativearms::HandTarget hand{};
                const bool ok = hb::FromHand(spec, joint, sword) && hb::HandFor(spec, sword, &hand) &&
                                dw::HandJoint(side, hand, joint2) && hb::FromHand(spec, joint2, back);
                char name[96];
                std::snprintf(name, sizeof(name), "HandFor undoes FromHand (%s, %s, roll %.0f)",
                              dw::SideName(side), dw::GripName(way), roll);
                Check(name, ok && Same(sword, back));
                // The roll turns the blade round its own line: its Z and its points on it stay.
                hb::Spec flat = spec;
                flat.roll = 0.0f;
                float unrolled[16];
                hb::FromHand(flat, joint, unrolled);
                std::snprintf(name, sizeof(name), "the roll keeps the blade's line (%s, %s, %.0f)",
                              dw::SideName(side), dw::GripName(way), roll);
                Check(name, regrip::AxisAngle(sword, unrolled) < 0.01f &&
                                regrip::PointApart(sword, unrolled, 50.0f) < 0.01f);
            }
        }
    }
}

// The right hand holds it, the left joins as the second, the right lets go (the PASS): the
// blade stays, at every place and turn of the left on the handle.
void TestPassKeeps() {
    const float axis[3] = {0.0f, 0.6f, 0.8f};
    const float at[3] = {20.0f, 10.0f, 120.0f};
    float right[16];
    Turned(axis, 40.0f, at, right);
    float worstCm = 0.0f, worstDeg = 0.0f;
    int bad = 0, flips = 0;
    for (float rightSlide : {0.0f, -4.0f, -9.0f}) {
        const hb::Spec main = hb::InHand(hb::Katana(rightSlide), 1, dw::Grip::Forward);
        float sword[16];
        hb::FromHand(main, right, sword);
        for (float spot : {-15.5f, -12.0f, -8.0f, -3.0f, 1.5f}) {
            for (float turn : {-90.0f, -40.0f, 0.0f, 35.0f, 120.0f}) {
                float left[16];
                if (!PosedSecond(0, sword, spot, turn, left)) {
                    ++bad;
                    continue;
                }
                regrip::Kept kept;
                float after[16];
                const hb::Spec spec = Regrip(0, left, spot, dw::Grip::Reverse, sword, &kept, after);
                if (!kept.ok || !Same(sword, after, &worstCm, &worstDeg)) {
                    ++bad;
                }
                if (spec.way != dw::Grip::Forward || regrip::AxisAngle(sword, after) > 90.0f) {
                    ++flips;
                }
            }
        }
    }
    std::printf("pass to the left: worst %.4f cm, %.4f deg\n", worstCm, worstDeg);
    Check("the pass keeps the blade within 1 mm and 0.5 deg, every place and turn", bad == 0);
    Check("the pass never turns it over (a 'last grip' reverse is not taken)", flips == 0);
}

// The left holds it, the right joins, the left lets go (the HAND-OVER): the right stays where
// its fist is on the handle (not the draw's place, slide 0) and the blade stays.
void TestHandOverKeeps() {
    const float axis[3] = {0.8f, 0.0f, 0.6f};
    const float at[3] = {-5.0f, 25.0f, 100.0f};
    float left[16];
    Turned(axis, -70.0f, at, left);
    float worstCm = 0.0f, worstDeg = 0.0f;
    int bad = 0;
    for (float leftSlide : {-17.4f, -10.0f, 0.0f}) {
        for (dw::Grip way : {dw::Grip::Forward, dw::Grip::Reverse}) {
            const hb::Spec main = hb::InHand(hb::Katana(leftSlide), 0, way);
            float sword[16];
            hb::FromHand(main, left, sword);
            for (float spot : {-15.0f, -6.0f, 0.3f, 1.7f}) {
                for (float turn : {-150.0f, -20.0f, 0.0f, 60.0f}) {
                    float right[16];
                    // The right's thumb lies toward wherever the blade's guard is.
                    if (!PosedSecond(1, sword, spot, turn, right)) {
                        ++bad;
                        continue;
                    }
                    regrip::Kept kept;
                    float after[16];
                    const hb::Spec spec = Regrip(1, right, spot, dw::Grip::Reverse, sword, &kept, after);
                    if (!kept.ok || !Same(sword, after, &worstCm, &worstDeg) ||
                        std::fabs(spec.hand - spot) > 0.01f) {
                        ++bad;
                    }
                }
            }
        }
    }
    std::printf("hand-over to the right: worst %.4f cm, %.4f deg\n", worstCm, worstDeg);
    Check("the hand-over keeps the blade and the right's place on the handle", bad == 0);
}

// Bout 243: the bottom of the hilt, then the top, again and again (the left at the pommel
// below the right, the pass, the right on top, the hand-over, ...): every change keeps it, it
// never turns over, and nothing drifts over the chain.
void TestBottomThenTopChain() {
    const float axis[3] = {0.36f, 0.48f, 0.8f};
    const float at[3] = {0.0f, 30.0f, 130.0f};
    float hand[16];
    Turned(axis, 25.0f, at, hand);
    hb::Spec spec = hb::InHand(hb::Katana(0.0f), 1, dw::Grip::Forward);
    float first[16], sword[16];
    hb::FromHand(spec, hand, first);
    std::memcpy(sword, first, sizeof(sword));
    float worstCm = 0.0f, worstDeg = 0.0f;
    int bad = 0;
    // The second hand's place and turn at each change: the pommel end, then the top.
    const float spots[8] = {-15.6f, 0.3f, -14.0f, 1.0f, -15.0f, -2.0f, -12.0f, 1.7f};
    const float turns[8] = {-35.0f, 50.0f, 10.0f, -80.0f, 95.0f, 0.0f, -10.0f, 140.0f};
    for (int i = 0; i < 8; ++i) {
        const int to = 1 - spec.side;
        float joint[16];
        if (!PosedSecond(to, sword, spots[i], turns[i], joint)) {
            ++bad;
            continue;
        }
        regrip::Kept kept;
        float after[16];
        spec = Regrip(to, joint, spots[i], dw::Grip::Reverse, sword, &kept, after);
        if (!kept.ok || !Same(sword, after, &worstCm, &worstDeg) || spec.way != dw::Grip::Forward) {
            std::printf("  change %d to the %s at %.1f, turned %.0f: %s, %.4f deg, %.4f cm, roll %.1f\n",
                        i, dw::SideName(to), spots[i], turns[i], dw::GripName(spec.way),
                        regrip::FrameAngle(sword, after), regrip::PointApart(sword, after, 85.0f),
                        kept.roll);
            ++bad;
        }
        // The hand moves on a little before the next change, the blade with it.
        const float move[3] = {0.0f, 0.6f, 0.8f};  // a unit axis
        TurnBy(joint, move, 7.0f);
        joint[12] += 3.0f;
        hb::FromHand(spec, joint, sword);
        std::memcpy(hand, joint, sizeof(hand));
    }
    // Moved and turned with the hand all along; checked against the hand's own motion.
    std::printf("bottom then top, 8 changes: worst %.4f cm, %.4f deg\n", worstCm, worstDeg);
    Check("bottom then top: every change keeps the blade, and never turns it over", bad == 0);
    Check("bottom then top: the blade still points the first way", regrip::AxisAngle(first, sword) < 60.0f);
}

// A second hand whose thumb lies toward the pommel (it holds the other way round): the blade
// is kept, now held REVERSE in that hand.
void TestReverseKeeps() {
    const float axis[3] = {0.0f, 0.0f, 1.0f};
    const float at[3] = {10.0f, 10.0f, 100.0f};
    float right[16];
    Turned(axis, 15.0f, at, right);
    const hb::Spec main = hb::InHand(hb::Katana(-3.0f), 1, dw::Grip::Forward);
    float sword[16], flipped[16];
    hb::FromHand(main, right, sword);
    // The same blade turned end over end about its Y through the left's spot: posed on that,
    // the left's thumb points to the pommel of the real one.
    const float spot = -10.0f;
    hb::Spec turn = hb::InHand(hb::Katana(regrip::KatanaSlideAt(spot)), 0, dw::Grip::Forward);
    float in[16];
    hb::InGrip(hb::InHand(turn, 0, dw::Grip::Reverse), in);
    nativedraw::Compose(in, sword, flipped);
    float left[16];
    const bool ok = PosedSecond(0, flipped, spot, 30.0f, left);
    regrip::Kept kept;
    float after[16];
    const hb::Spec spec = Regrip(0, left, spot, dw::Grip::Forward, sword, &kept, after);
    Check("a hand the other way round takes it REVERSE", ok && spec.way == dw::Grip::Reverse);
    Check("and keeps the blade", ok && kept.ok && Same(sword, after));
}

// The tanto, held reverse in the right, the left interlocked on it: the hand-over keeps it.
void TestTantoKeeps() {
    const float axis[3] = {0.6f, 0.8f, 0.0f};
    const float at[3] = {5.0f, 0.0f, 90.0f};
    float right[16];
    Turned(axis, 50.0f, at, right);
    const hb::Spec tanto = hb::Tanto(-4.7f, 36.1f, tanto::kGripDefault, tanto::kWeightDefault);
    const hb::Spec main = hb::InHand(tanto, 1, dw::Grip::Reverse);
    float sword[16];
    hb::FromHand(main, right, sword);
    nativearms::HandTarget posed{};
    float left[16];
    const bool ok = hb::HandFor(hb::InHand(tanto, 0, dw::Grip::Reverse), sword, &posed) &&
                    dw::HandJoint(0, posed, left);
    hb::Spec spec = hb::InHand(tanto, 0, dw::Grip::Forward);
    const regrip::Kept kept = regrip::Keep(&spec, left, sword);
    float after[16];
    hb::FromHand(spec, left, after);
    Check("the tanto's hand-over keeps it REVERSE", ok && kept.ok && spec.way == dw::Grip::Reverse);
    Check("the tanto's hand-over keeps it", ok && kept.ok && Same(sword, after));
}

// The player's hand off the handle (tilted 20 degrees, 3 cm off): what is left is eased, from
// the blade where it was (share 1) to the hand's own (0) over kEase, the blade rigid with the
// hand meanwhile.
void TestGlide() {
    const float axis[3] = {0.0f, 1.0f, 0.0f};
    const float at[3] = {0.0f, 0.0f, 100.0f};
    float right[16];
    Turned(axis, 30.0f, at, right);
    const hb::Spec main = hb::InHand(hb::Katana(-2.0f), 1, dw::Grip::Forward);
    float sword[16];
    hb::FromHand(main, right, sword);
    float left[16];
    PosedSecond(0, sword, -12.0f, 20.0f, left);
    const float tilt[3] = {1.0f, 0.0f, 0.0f};
    TurnBy(left, tilt, 20.0f);
    left[13] += 3.0f;
    regrip::Kept kept;
    float after[16];
    const hb::Spec spec = Regrip(0, left, -12.0f, dw::Grip::Forward, sword, &kept, after);
    Check("off the handle, the rest is known", kept.ok && kept.angle > 15.0f && kept.angle < 25.0f);
    regrip::Glide glide;
    Check("the glide starts", glide.Start(0, left, sword));
    float kept0[16];
    Check("at the change the blade is where it was", glide.Kept(left, kept0) && Same(sword, kept0));
    Check("at the change it is all the glide's", std::fabs(glide.Share() - 1.0f) < 1e-6f);
    // The hand held there puts the blade there (HandFor then FromHand).
    nativearms::HandTarget hold{};
    float holdJoint[16], fromHold[16];
    Check("the held hand holds it there",
          hb::HandFor(spec, kept0, &hold) && dw::HandJoint(0, hold, holdJoint) &&
              hb::FromHand(spec, holdJoint, fromHold) && Same(sword, fromHold));
    // The player moves: the blade goes with the hand, rigid.
    float moved[16], keptMoved[16], swordMoved[16];
    std::memcpy(moved, left, sizeof(moved));
    TurnBy(moved, axis, 12.0f);
    moved[12] += 5.0f;
    nativesword::Carry(sword, left, moved, swordMoved);
    Check("the kept blade goes with the hand", glide.Kept(moved, keptMoved) && Same(swordMoved, keptMoved));
    float last = 1.0f;
    bool falls = true;
    for (int i = 0; i < 20; ++i) {
        glide.Advance(1.0f / 90.0f);
        const float s = glide.Share();
        falls = falls && s <= last + 1e-6f;
        last = s;
    }
    Check("its share falls all the way", falls);
    Check("and is over after kEase", !glide.active() && glide.Share() == 0.0f);
    regrip::Glide half;
    half.Start(0, left, sword);
    half.Advance(0.5f * regrip::kEase);
    Check("half way, half", std::fabs(half.Share() - 0.5f) < 1e-3f);
    half.Advance(0.0f);
    half.Advance(NAN);
    Check("no time, no change", std::fabs(half.Share() - 0.5f) < 1e-3f);
    regrip::Glide none;
    const float bad[16] = {};
    Check("no glide from an unknown blade", !none.Start(0, left, bad) && none.Share() == 0.0f);
}

}  // namespace

int main() {
    TestNumbers();
    TestRollInverse();
    TestPassKeeps();
    TestHandOverKeeps();
    TestBottomThenTopChain();
    TestReverseKeeps();
    TestTantoKeeps();
    TestGlide();
    std::printf("regrip_selftest: %d checks, %d failed\n", g_checks, g_failures);
    return g_failures == 0 ? 0 : 1;
}
