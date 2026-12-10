#pragma once

// The weapon system's draw and sheathe, as DATA and shared rules (docs/WEAPON-SYSTEM.md,
// captures/WEAPON-DECOUPLE-AUDIT-2026-12-08.md). No game code and no other header, so the
// tanto's machine (Tanto.h Draw), the weapon kit (WeaponKit.h) and the tests can all use it
// (weapon_kit_selftest).
//
// The owner, bout 234 (2026-12-08): "With these weapon systems, we need to look at what makes
// the katana so good and decouple it from the katana, so that we just call the functions and
// stop coding the same function over and over."
//
// What made the katana's draw feel good, as numbers (NativeDraw.h, tuned over bouts 125 to
// 229): it comes free at 60% of its blade out; let go with at most 40% out it goes all the way
// in; it turns from the scabbard's line into the hand in 0.16 s; its tip held at the mouth for
// a second puts it away (never stuck); beside a HELD scabbard it goes in only once it has been
// away from the mouth, or 0.7 s in the hand, and only a tip that points in (cos 90 degrees); a
// held scabbard let go further than 35 cm from the belt falls. A SheatheDef carries those
// numbers; KatanaSheathe() is the katana's (weapon_kit_selftest checks them against
// NativeDraw.h's own constants, and the rules below against its comparisons), TantoSheathe()
// the tanto's (Tanto.h's, unchanged). The katana's own machine (NativeDraw.h SwordDraw) still
// runs on its own constants: these are the same numbers, proven equal.
//
// Also here, because they are the same for every weapon with a scabbard:
//   - KeptOnHandle: how much the drawing hand is kept on the handle (the anchor's weight) while
//     the weapon slides out or in, eased in, and let go as it turns into the hand;
//   - the hold rules for a weapon and its scabbard in the two hands together (the katana's
//     draw from a scabbard in the left hand, now any weapon's from either hand): HolderAllows.

#include <cmath>
#include <cstdint>

namespace tsv::weapon {

struct SheatheDef {
    const char* name = "";
    float freeShare = 0.6f;   // of the blade drawn out of the mouth: it comes free
    float deepShare = 0.4f;   // let go with at most this much out: it goes all the way in
    float turnTime = 0.16f;   // s from the scabbard's line into the hand (and back)
    float escapeTime = 1.0f;  // s with its tip held at the mouth: it goes in (never stuck)
    // Beside a scabbard held in the other hand: only once armed (away from the mouth by
    // `armAway` cm, or `armTime` s all the way in the hand since drawn or since the scabbard was
    // taken), and only a tip that points into the mouth (its line within acos(alignHeld)).
    float armAway = 20.0f;    // cm
    float armTime = 0.7f;     // s
    float alignHeld = 0.0f;   // cos 90 degrees
    // On the belt: lined up within acos(align), the tip within `mouth` cm of the mouth's line.
    float align = 0.82f;      // cos 35 degrees
    float mouth = 6.0f;       // cm
    float mouthHeld = 12.0f;  // cm, the scabbard in a hand
    float mouthHeldDepth = 8.0f;  // cm before or inside the mouth, the scabbard in a hand
    float nearMouth = 14.0f;  // cm: the mouth lights up
    float outPast = 4.0f;     // cm past the tip: pulled back out of the mouth
    float backSpeed = 120.0f; // cm/s back into the scabbard by itself
    float escapeReach = 10.0f;  // cm: the tip this near the mouth counts for the escape
    float dropFrom = 35.0f;   // cm: its scabbard let go further than this from the belt falls
    float anchorIn = 0.12f;   // s to ease the drawing hand onto the handle (KeptOnHandle)
    // The magnet (2026-12-10): once its tip has gone in at the mouth, it is drawn on in by
    // itself this fast (cm/s) while the hand still holds it; the hand pulling out against it
    // still takes it back out. 0: the hand alone (the katana's).
    float pullIn = 0.0f;
};

// The katana's numbers (NativeDraw.h: kFree / kClear, kDeep / kClear, kTurn, kEscapeMs,
// SwordDraw::kArmMs, kPointsIn, kHip). Its belt acceptance is NativeDraw.h Enters' own (by
// angle and distance along its curve), not `align` and `mouth`: those are the tanto's.
inline constexpr float kKatanaClear = 86.0f;  // nativedraw::kClear: its blade past the mouth
inline constexpr SheatheDef KatanaSheathe() {
    SheatheDef d;
    d.name = "the katana's";
    d.freeShare = 0.6f;
    d.deepShare = 0.4f;
    d.turnTime = 0.16f;
    d.escapeTime = 1.0f;
    d.armTime = 0.7f;
    d.alignHeld = 0.0f;
    d.dropFrom = 35.0f;
    return d;
}

// The tanto's (Tanto.h, bouts 152 to 230): the katana's shares and times, a short blade's mouth.
// 2026-12-10 (the owner, in the headset: "make the tanto a little bit easier to put in when
// you're holding it upright ... and the wrist twist, and that's fine because you do have to twist
// the blade ... It just needs to be a little bit more magnetic"): the mouth's catch wider (6 to 8
// cm on the belt, 12 to 14 held), the line it must keep looser (35 to 45 degrees: still some
// twist), and once in, drawn on in at 30 cm/s. tanto.txt `sheathe_mouth`, `sheathe_align` and
// `sheathe_pull` set them live (TuneSheathe).
inline constexpr float kTantoSheatheMouth = 8.0f;     // cm (was 6)
inline constexpr float kTantoSheatheAlign = 0.7071f;  // cos 45 degrees (was cos 35)
inline constexpr float kTantoSheathePull = 30.0f;     // cm/s (was none)
inline constexpr SheatheDef TantoSheathe() {
    SheatheDef d;
    d.name = "the tanto's";
    d.mouth = kTantoSheatheMouth;
    d.mouthHeld = 14.0f;  // was 12
    d.align = kTantoSheatheAlign;
    d.pullIn = kTantoSheathePull;
    // The drawing hand locked onto the handle faster (the owner, 2026-12-10: "the hilt grab
    // anchor needed to be tightened up as well"): 0.06 s, was the katana's 0.12.
    d.anchorIn = 0.06f;
    return d;
}


// tanto.txt's words over a def: the mouth's catch (cm; the held sheath's grows with it, 6 cm
// wider), the line (degrees off the sheath's), the magnet (cm/s). NAN or out of range: kept.
inline SheatheDef TuneSheathe(SheatheDef d, float mouthCm, float alignDeg, float pullCmS) {
    if (std::isfinite(mouthCm) && mouthCm >= 2.0f && mouthCm <= 20.0f) {
        d.mouth = mouthCm;
        d.mouthHeld = mouthCm + 6.0f;
    }
    if (std::isfinite(alignDeg) && alignDeg >= 5.0f && alignDeg <= 85.0f) {
        d.align = std::cos(alignDeg * 0.0174532925f);
    }
    if (std::isfinite(pullCmS) && pullCmS >= 0.0f && pullCmS <= 200.0f) {
        d.pullIn = pullCmS;
    }
    return d;
}

// --- The rules (one for every weapon with a scabbard) ----------------------------------------
// `length` is how far its blade runs past the mouth (the katana's kClear, the tanto's tip).

// Drawn this far (cm), it comes free of the mouth.
inline float FreeAt(const SheatheDef& d, float length) { return d.freeShare * length; }
inline bool Freed(const SheatheDef& d, float travel, float length) {
    return travel >= FreeAt(d, length);
}
// Let go with at most this much out (cm), it goes all the way in.
inline float DeepAt(const SheatheDef& d, float length) { return d.deepShare * length; }
inline bool PutAwayOnRelease(const SheatheDef& d, float travel, float length) {
    return travel <= DeepAt(d, length);
}
// Beside a held scabbard: armed once away from the mouth or long enough in the hand.
inline bool Armed(const SheatheDef& d, bool was, float heldFor, bool tipKnown, float tipFromMouth) {
    return was || heldFor >= d.armTime || (tipKnown && tipFromMouth >= d.armAway);
}
// Its tip held at the mouth this long (s): it goes in, whatever its angle.
inline bool EscapeDue(const SheatheDef& d, float atMouth) { return atMouth >= d.escapeTime; }
// Its turn into the hand after `dt` s (0 on the scabbard's line, 1 in the hand), over `time`.
inline float TurnIn(float turn, float dt, float time) {
    return std::fmin(1.0f, turn + dt / (time > 0.0f ? time : 0.16f));
}
inline float TurnOut(float turn, float dt, float time) {
    return std::fmax(0.0f, turn - dt / (time > 0.0f ? time : 0.16f));
}

// --- The drawing hand kept on the handle ----------------------------------------------------
// How much the drawing hand is kept on its handle (0 to 1): from the take until the weapon is
// free and turned into the hand, and on its way in (the owner, bout 152: "my hand slid right
// through it"). Eased in over `easeIn` s, out as it turns into the hand; lying, stored or going
// back by itself it lets go over the same time.
enum class DrawPhase : uint8_t { Stored, Sliding, Held, Inserting, Returning, Dropped };
inline float KeptOnHandle(DrawPhase phase, float turn, float was, float dt, float easeIn) {
    const float step = dt > 0.0f && dt <= 0.5f && easeIn > 0.0f ? dt / easeIn : 0.0f;
    switch (phase) {
        case DrawPhase::Sliding:
        case DrawPhase::Inserting: return std::fmin(1.0f, was + step);
        case DrawPhase::Held: return std::fmin(was, std::fmax(0.0f, 1.0f - turn));
        case DrawPhase::Returning:
        case DrawPhase::Dropped:
        case DrawPhase::Stored: return std::fmax(0.0f, was - step);
    }
    return 0.0f;
}

// --- A weapon and its scabbard in the two hands together ------------------------------------
// The katana's way (NativeDraw.h): the left hand holds the scabbard, the right draws the sword
// from it, and the scabbard is never taken by the hand that draws. For any weapon: the hand
// that holds its scabbard (`holderSide`, -1 none: on the belt or on the ground) never draws the
// weapon from it, and any other free hand may. The other hand never takes the held scabbard
// itself (there is no pass of a scabbard between hands): Grab.h Item::holder keeps its hover
// for the weapon in it (bout 234: the left hand hovered the right hand's held sheath, 13:50:34
// to 13:50:43, and seven left grips at the tanto's handle took nothing).
inline bool HolderAllows(int holderSide, int hand) {
    return holderSide < 0 || (hand != holderSide && (hand == 0 || hand == 1));
}

// A weapon drawn from a scabbard held in the OTHER hand (the tanto's sheath held like the
// katana's hilt; the owner, 2026-12-10: "when you're pulling out [of] the scabbard, the grab
// anchor for the offhand that's holding the scabbard currently floats up to the hilt when it
// should be at the top of the scabbard under the guard"): the holding hand is pinned to its own
// grip on the scabbard for the whole draw, from the take until the weapon has turned into the
// drawing hand, whatever else moved it. `holderSide` the hand on the scabbard (-1 none),
// `weaponSide` the hand drawing.
inline bool HolderPinned(int holderSide, int weaponSide, DrawPhase phase, float turn) {
    if (holderSide < 0 || weaponSide < 0 || holderSide == weaponSide) {
        return false;
    }
    return phase == DrawPhase::Sliding || phase == DrawPhase::Inserting ||
           (phase == DrawPhase::Held && turn < 1.0f);
}

}  // namespace tsv::weapon
