#pragma once

// The blade in Jin's right hand, as numbers: the katana, or the tanto in its reverse grip.
// Everything that the drawn katana does physically (BladeTouch.h at walls, trees, props and
// the ground, SwordBody.h at Jin's own body, NativeWeight.h's weight, Recoil.h's push, the
// blocks and real hits of BlockHit.cpp and RealHit.cpp, NativeDrop.h's fall) is made from one
// of these, so the tanto has all of it with its own length, handle, hand place and weight
// (the owner, after bout 156: "copied one-to-one from the katana"). No game code here, so it
// can be tested on its own (held_blade_selftest).
//
// A blade's space is its own: +Z from the handle to the tip. The katana's is joint 637's
// (HiltAnchor.h: its 0 is not the guard, which is about 9 cm up); the tanto's is its carried
// thing's (Tanto.h: the guard at 0, a GUESS). The reverse grip is all in FromHand: the tanto's
// frame is the katana's grip turned half way round (tanto::ReverseInGrip), so its +Z runs
// down out of the little finger's side. Every stop, push and speed below is then found in the
// world from that frame, and so turns with it: nothing else needs to know which way it is held.

#include <cmath>

#include "game/BladeTouch.h"
#include "game/HiltAnchor.h"
#include "game/NativeDraw.h"
#include "game/NativeDrop.h"
#include "game/NativeSword.h"
#include "game/Swing.h"
#include "game/SwordBody.h"
#include "game/Tanto.h"

namespace tsv::heldblade {

enum class Kind { Katana, Tanto };

inline const char* KindName(Kind k) { return k == Kind::Tanto ? "the tanto" : "the katana"; }

struct Spec {
    Kind kind = Kind::Katana;
    // Along its Z (cm).
    float pommel = 0.0f;  // the handle's end
    float hand = 0.0f;    // the middle of the fingers: what it turns round
    float guard = 0.0f;
    float tip = 0.0f;
    // How thick it is (cm): at the pommel, the fist, the guard, the blade and the tip.
    float pommelRadius = 0.0f;
    float handRadius = 0.0f;
    float guardRadius = 0.0f;
    float bladeRadius = 0.0f;
    float tipRadius = 0.0f;
    float mass = 1.0f;     // of the katana's: its weight (NativeWeight.h)
    float balance = 0.0f;  // along its Z: where it balances, as it falls (NativeDrop.h)
    bool curved = false;   // the katana's curve (nativedraw::CurveY) on its points
    // Where real hits and blocks follow it (swing::kPoints, from `swingFrom` to the tip).
    float swingFrom = 0.0f;
    float swingTo = 0.0f;
    // The tanto: its handle's middle and the hand's place on it (Tanto.h ReverseInGrip). The
    // katana: how far the hand slid down its hilt (hilt::Middle).
    float handle = 0.0f;
    float grip = 0.0f;
    float slide = 0.0f;
};

// The katana's points: BladeTouch.h's kAlong (the pommel -20, the guard 9, the tip 85) and
// SwordBody.h's (the guard to the tip), its radii, real hits from 5 to 85 (CameraProbe.cpp's
// ShowBlade), and NativeDrop.h's kKatana. `slide` as hilt::Middle.
inline Spec Katana(float slide) {
    Spec s;
    s.kind = Kind::Katana;
    s.pommel = bladetouch::kAlong[0];
    s.hand = hilt::Middle(slide);
    s.guard = bladetouch::kAlong[2];
    s.tip = bladetouch::kAlong[bladetouch::kTip];
    s.pommelRadius = bladetouch::kRadius[0];
    s.handRadius = bladetouch::kRadius[bladetouch::kHand];
    s.guardRadius = bladetouch::kRadius[2];
    s.bladeRadius = bladetouch::kRadius[3];
    s.tipRadius = bladetouch::kRadius[bladetouch::kTip];
    s.mass = 1.0f;
    s.balance = nativedrop::kKatana.balance;
    s.curved = true;
    s.swingFrom = 5.0f;
    s.swingTo = 85.0f;
    s.slide = slide;
    return s;
}

// The tanto (Tanto.h): `handle` its handle's middle (tanto::HandleMiddle, below 0), `length`
// its tip (tanto::TipOf), `grip` tanto.txt's, `mass` tanto.txt's `weight`. A short blade with
// a small guard; the same fist round the hand.
inline constexpr float kTantoPommelRadius = 2.0f;
inline constexpr float kTantoGuardRadius = 2.0f;
inline constexpr float kTantoBladeRadius = 1.0f;
inline constexpr float kTantoTipRadius = 0.6f;

inline Spec Tanto(float handle, float length, float grip, float mass) {
    Spec s;
    s.kind = Kind::Tanto;
    const float h = std::isfinite(handle) && handle < 0.0f ? handle : 0.5f * tanto::kHandleEnd;
    const float l = std::isfinite(length) && length > 8.0f ? length : tanto::kTipEnd;
    s.pommel = 2.0f * h;  // its handle's end: the middle is half way
    s.hand = tanto::HandOn(h, grip);
    s.guard = tanto::kGuardZ;
    s.tip = l;
    s.pommelRadius = kTantoPommelRadius;
    s.handRadius = bladetouch::kRadius[bladetouch::kHand];
    s.guardRadius = kTantoGuardRadius;
    s.bladeRadius = kTantoBladeRadius;
    s.tipRadius = kTantoTipRadius;
    s.mass = std::isfinite(mass) && mass >= 0.0f && mass <= 2.0f ? mass : tanto::kWeightDefault;
    s.balance = 0.3f * l;  // most of its weight is in the blade, near the guard
    s.curved = false;
    s.swingFrom = s.guard + 1.0f;
    s.swingTo = l;
    s.handle = h;
    s.grip = grip;
    return s;
}

// The blade's frame in Jin's model space, from his drawn right hand (its joint): the katana's
// own grip (hilt::SwordFromHand), or for the tanto that grip turned half way round.
inline bool FromHand(const Spec& s, const float hand[16], float out[16]) {
    float katana[16];
    if (!hilt::SwordFromHand(hand, s.kind == Kind::Katana ? s.slide : 0.0f, katana)) {
        return false;
    }
    if (s.kind == Kind::Katana) {
        for (int i = 0; i < 16; ++i) {
            out[i] = katana[i];
        }
        return true;
    }
    float reverse[16];
    tanto::ReverseInGrip(s.handle, s.grip, reverse);
    nativedraw::Compose(reverse, katana, out);
    return nativesword::Rigid(out);
}

// BladeTouch.h's points: the pommel, the hand, the guard, two on the blade and the tip. The
// two on the blade are where the katana's are (35 and 60 of its guard 9 to tip 85), on any
// blade's own length.
inline constexpr float kBladeAt[2] = {(35.0f - 9.0f) / (85.0f - 9.0f),
                                      (60.0f - 9.0f) / (85.0f - 9.0f)};

inline bladetouch::Shape TouchShape(const Spec& s) {
    bladetouch::Shape shape;
    const float z[bladetouch::kPoints] = {s.pommel,
                                          s.hand,
                                          s.guard,
                                          s.guard + (s.tip - s.guard) * kBladeAt[0],
                                          s.guard + (s.tip - s.guard) * kBladeAt[1],
                                          s.tip};
    const float r[bladetouch::kPoints] = {s.pommelRadius, s.handRadius,  s.guardRadius,
                                          s.bladeRadius,  s.bladeRadius, s.tipRadius};
    for (int i = 0; i < bladetouch::kPoints; ++i) {
        shape.local[i][2] = z[i];
        shape.radius[i] = r[i];
    }
    return shape;
}

// SwordBody.h's places along the blade (the guard to the tip) and the hand.
inline swordbody::Shape BodyShape(const Spec& s) {
    swordbody::Shape shape;
    for (int i = 0; i < swordbody::kSamples; ++i) {
        shape.local[i][2] =
            s.guard + (s.tip - s.guard) * static_cast<float>(i) / (swordbody::kSamples - 1);
        shape.radius[i] = i == 0                        ? s.guardRadius
                          : i == swordbody::kSamples - 1 ? s.tipRadius
                                                         : s.bladeRadius;
    }
    shape.hand[2] = s.hand;
    return shape;
}

// The places real hits and blocks follow (swing::kPoints, the tip last): BlockHit.cpp's
// segment is the first to the last, so for the tanto it is its own blade below the fist.
inline float SwingZ(const Spec& s, int i) {
    return s.swingFrom +
           (s.swingTo - s.swingFrom) * static_cast<float>(i) / static_cast<float>(swing::kPoints - 1);
}

// What it falls as (NativeDrop.h): all of it, where it balances, and whether its point can
// stick in the ground.
inline nativedrop::Body DropBody(const Spec& s, bool point) {
    nativedrop::Body body{{s.pommel, s.tip}, s.balance, point};
    body.curved = s.curved;
    return body;
}
// The part that can be taken hold of again.
inline nativedrop::Part Handle(const Spec& s) { return {s.pommel, s.guard}; }

// NativeWeight.h's weight (WeightFor) for this blade: lighter, it trails less and comes back
// faster.
inline float Weight(const Spec& s, float base) {
    const float w = base * s.mass;
    return std::isfinite(w) && w >= 0.0f ? w : base;
}

}  // namespace tsv::heldblade
