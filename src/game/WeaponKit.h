#pragma once

// The weapon kit: what makes the katana feel good in the hand, as shared functions over a
// WeaponDef (Weapon.h) and its SheatheDef (DrawSheathe.h), so that a weapon calls them instead
// of coding its own copy (the owner, bout 234, 2026-12-08: "look at what makes the katana so
// good and decouple it from the katana, so that we just call the functions and stop coding the
// same function over and over"). The audit behind it: captures/WEAPON-DECOUPLE-AUDIT-2026-12-08.md.
// No game code here, so it can be tested on its own (weapon_kit_selftest: every function against
// the katana's own code, old against new, and the tanto through the same).
//
// The hand on the handle (the anchor). A WeaponDef's grip poses put the weapon in the hand's grip
// frame (the katana's forward grip at the top of its hilt, the game's own, measured 2026-12-01);
// from that, for ANY weapon:
//   - FingersAt: where along the weapon the middle of the fingers is (the katana's hilt::Middle,
//     the tanto's Tanto.h HandOn);
//   - WristAt / SlideFor: where the wrist is on it, and how far a hand slides down a handle that
//     slides (the katana's hilt::SlideFor; 0 for one that does not);
//   - HandOnHandle: the hand's target on the handle of a weapon at a frame (the drawing hand kept
//     on its handle while it slides out or in: HeldBlade.h HandFor for the katana and the tanto);
//   - DrawnHandShare: how much of the katana's hand is on its hilt while it is drawn
//     (hilt::HandShare), next to DrawSheathe.h KeptOnHandle (the tanto's, by its draw's phase).
// The scabbard in the other hand: Weapon.h ScabbardInHand (either hand, the right mirrored),
// DrawSheathe.h HolderAllows (never drawn by the hand that holds its scabbard), Grab.h
// Item::holder (the other hand's hover goes to the weapon, not the held scabbard).

#include <cmath>

#include "game/DrawSheathe.h"
#include "game/HeldBlade.h"
#include "game/HiltAnchor.h"
#include "game/Weapon.h"

namespace tsv::weapon {

// The spec of `d` held by the hand of `side`, `g`, slid `slide` along a handle that slides: the
// katana's hilt::Middle moves with the slide (heldblade::Katana); one that does not slide keeps
// its own hand place.
inline heldblade::Spec SpecHeld(const WeaponDef& d, int side, Grip g, float slide) {
    heldblade::Spec s = heldblade::InHand(d.spec, side, g);
    if (d.slides) {
        const float at = ClampSlide(d, slide);
        s.hand = d.spec.hand + (at - ClampSlide(d, d.spec.slide));
        s.slide = slide;  // as heldblade::Katana keeps it (HandFor's hand clamps its own)
    }
    return s;
}

// Where along the weapon's own Z the middle of the fingers is, `slide` along its handle.
inline float FingersAt(const WeaponDef& d, float slide) {
    return SpecHeld(d, 1, d.defaultGrip, slide).hand;
}

// Where along its Z the right hand's wrist (its joint's place) is, held forward at `slide`: from
// the def's forward grip pose through the right hand's calibration (Weapon.h HandOnWeapon).
inline float WristAt(const WeaponDef& d, float slide) {
    float hand[16];
    if (!HandOnWeapon(d, 1, Grip::Forward, slide, attach::kIdentity, hand)) {
        return NAN;
    }
    return hand[14];
}

// How far down its handle a hand whose wrist is at `wristZ` on the weapon slides from its
// place at the top (0 to the def's slideLow; 0 for a handle that does not slide).
inline float SlideFor(const WeaponDef& d, float wristZ) {
    if (!d.slides || !std::isfinite(wristZ)) {
        return 0.0f;
    }
    return ClampSlide(d, wristZ - WristAt(d, 0.0f));
}

// The hand of `side` on the handle of `d` at `frame` (the weapon's frame, any space), held `g`
// `slide` along: its target (wrist, fingers, thumb) in the same space.
inline bool HandOnHandle(const WeaponDef& d, int side, Grip g, float slide, const float frame[16],
                         nativearms::HandTarget* out) {
    return heldblade::HandFor(SpecHeld(d, side, g, slide), frame, out);
}

// How much the katana's drawing hand is on its hilt (NativeDraw.h): once free (`held`), as much
// as it is out (`place`, 0 to 1); before, the draw's own weight (its ease onto the hilt).
inline float DrawnHandShare(bool held, float place, float weight) { return held ? place : weight; }

// The weapon and its scabbard in the two hands together (DrawSheathe.h HolderAllows): whether
// the hand of `side` may draw `d` from its scabbard now. `holderSide` is the hand that holds the
// scabbard (-1 none), `weaponIn` whether the weapon is in it, `handFree` whether that hand holds
// nothing else.
inline bool MayDrawFromScabbard(int holderSide, int side, bool weaponIn, bool handFree) {
    return weaponIn && handFree && HolderAllows(holderSide, side);
}

}  // namespace tsv::weapon
