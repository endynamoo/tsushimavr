#pragma once

// The weapon system's core (docs/WEAPON-SYSTEM.md, W1): a weapon is DATA (WeaponDef: its
// geometry, its two authored grips, its handle, its class, its throw and pull numbers) and a
// per-weapon STATE (WeaponState: which hand, which grip, its last grip). The katana and the
// tanto are two WeaponDefs; a future weapon is a third one plus a thin game adapter. No game
// code here, so it can be tested on its own (weapon_selftest).
//
// The owner, 2026-12-07: "if we need to start decoupling this code and making it more of a
// weapon system class that it calls and inherits, let's do it like that instead. [...] let's
// get a good forward grip and a good reverse grip. That way the weapon auto rotates to the
// correct orientation when gripped the correct way, both for the katana and the tanto." And
// "the force pull should respect the last grip you had on both the katana and the tanto. And
// any other weapons that we add".
//
// How a weapon sits in a hand (HandAttach.h): the hand's joint, through that hand's
// calibration, is its GRIP FRAME (the katana's forward grip frame at the top of the hilt:
// dualwield::GripFrame(side, identity, 0)); the weapon is at its grip's pose in that frame,
// slid `slide` cm along its own Z. The poses are W1's numbers, made from today's derived frames
// (heldblade::InGrip), so the weapon is exactly where it was; W3 makes them tunable.
//
// The grip rule (DecideGrip), one rule for both hands: the grip frame's Z along the weapon's
// Z. Clearly toward its guard (at least the pose's snapCos): FORWARD; clearly toward its pommel:
// REVERSE; across, not known, or the hand never met the handle (a force pull from afar): the
// weapon's LAST grip (its default before its first take). There is no hand in the rule.

#include <cmath>
#include <cstdint>
#include <cstring>

#include "game/CollisionSpec.h"
#include "game/DualWield.h"
#include "game/HandAttach.h"
#include "game/HeldBlade.h"
#include "game/ScabbardDef.h"
#include "game/ThumbPress.h"
#include "game/TwoHand.h"

namespace tsv::weapon {

using Grip = dualwield::Grip;

// One authored grip: the weapon in the grip frame at slide 0, how clearly along the handle the
// hand must lie to snap to it, and its blend into the hand (W3).
struct GripPose {
    float pose[16] = {1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1};
    float snapCos = 0.2f;  // the grab core's `across` (Grab.h)
    float blend = 0.10f;   // s
    bool allowed = true;
};

// A piece of the hand's own arm that a bladeless weapon (the bare hands, Unarmed.h) hits or
// guards with: a capsule from `from` to `to` cm along a way of the arm, `radius` cm round it.
struct ArmSegment {
    float from = 0.0f;
    float to = 0.0f;
    float radius = 0.0f;
};

// A grab anchor (2026-12-10, the owner: "the grab anchors ... They just need to be done. But it
// should be something that is decoupled from the actual weapon, so when we instantiate these
// weapons, they can inherit those properties from the class"): a stretch of the weapon's own Z
// (cm) where a hand may close, how thick it is there, how far from it a palm still takes it,
// and where the fingers' middle sits when the hand never met it (a pull from afar). A def's
// anchors come from its handle (DefaultAnchors) unless it authors its own; the take picks one
// and the place on it (PickAnchor) for any weapon, so a new weapon gets them by its def alone.
struct GrabAnchor {
    const char* name = "";
    float from = 0.0f;    // cm along its Z: the pommel's end of the stretch
    float to = 0.0f;      // the guard's end
    float radius = 1.5f;  // cm round its axis
    float reach = 15.0f;  // cm from the palm to its surface: within this the hand met it
    float at = 0.0f;      // the fingers' middle for a take that never met it
};
inline constexpr int kMaxAnchors = 3;
// The fist's half width along a handle (the right hand on the katana's hilt: ScabbardDef.h
// kHiltFingerHalf) and the room left under a guard.
inline constexpr float kFistHalf = kHiltFingerHalf;
inline constexpr float kAnchorGuardRoom = kGuardRoom;

struct WeaponDef {
    const char* name = "";
    // False for the bare hands (Unarmed.h HandsDef): no blade and nothing held; `strike` (along
    // the fingers from the wrist: the knuckles) hits, and `guard` (along the forearm from the
    // elbow, `to` past the wrist) guards. A bladed weapon has neither.
    bool bladed = true;
    ArmSegment strike;
    ArmSegment guard;
    heldblade::Spec spec;          // its geometry, mass, balance, drop body (HeldBlade.h)
    WeaponClass cls{};             // ThumbPress.h: the katana class's thumb slide-up
    GripPose grips[2];             // [Forward], [Reverse]
    Grip defaultGrip = Grip::Forward;  // its last grip before its first take: the weapon's
    HandleSpan handle{};           // TwoHand.h: where a hand can hold it
    bool slides = false;           // the hand slides along its handle (the katana's hilt)
    float slideLow = 0.0f;         // and how far (hilt::kLowest)
    float meetReach = 15.0f;       // cm: a take from further never met the handle (W2)
    float throwScale = 1.0f;       // ThrowRelease.h: of the hand's speed and spin
    GrabAnchor anchors[kMaxAnchors];  // where hands close on it (DefaultAnchors: its handle)
    int anchorCount = 0;
    // docs/MORE-WEAPONS.md P1, poles: with two hands on it, its line is the line through both
    // palms (TwoHand.h BothPalmsFrame), its roll the real hand's, and the second hand slides
    // along the haft. False (every sword and the tanto): the owner's grip roles, the second hand
    // only posed on it, never steering.
    bool steersWithBoth = false;
    // cm along its Z where its head begins (a pole's blade or point; NAN: it has no head apart
    // from its blade). Real hits ahead of it are the head's, behind it the haft's.
    float headFrom = NAN;
    // Its collision layer (CollisionLayer.h, docs/COLLISION-LAYER-AUDIT.md): left as it is, its
    // collider comes from `spec` by today's formulas; a pole, a heavy or a shield says so here.
    collisionlayer::CollisionSpec collision;
};

// Its handle as its one anchor: the whole handle span, the def's own hand place for a pull.
inline void DefaultAnchors(WeaponDef& d, const char* name = "handle") {
    GrabAnchor a;
    a.name = name;
    a.from = std::fmin(d.handle.from, d.handle.to);
    a.to = std::fmax(d.handle.from, d.handle.to);
    a.radius = d.spec.handRadius > 0.0f ? d.spec.handRadius : 1.5f;
    a.reach = d.meetReach;
    a.at = std::isfinite(d.spec.hand) ? std::fmax(a.from, std::fmin(a.to, d.spec.hand)) : 0.5f * (a.from + a.to);
    d.anchors[0] = a;
    d.anchorCount = 1;
}

// Where a hand closes on a weapon: which anchor, the fingers' middle along the weapon's Z (on
// that anchor, the fist kept whole on it and kAnchorGuardRoom under its guard end), how far the
// palm was from its axis, and whether that counts as having met it.
struct AnchorPick {
    int index = -1;
    float along = 0.0f;     // cm along its Z: the fingers' middle
    float off = 1.0e9f;     // cm from the palm to the anchor's surface
    bool met = false;
};
// `palm`: the fingers' middle in the weapon's own frame (null: not known: the anchor's `at`).
inline AnchorPick PickAnchor(const WeaponDef& d, const float* palm) {
    AnchorPick p;
    for (int i = 0; i < d.anchorCount && i < kMaxAnchors; ++i) {
        const GrabAnchor& a = d.anchors[i];
        float low = a.from + kFistHalf, high = a.to - kFistHalf - kAnchorGuardRoom;
        if (low > high) {
            low = high = 0.5f * (a.from + a.to);
        }
        float along = a.at, off = 1.0e9f;
        if (palm && std::isfinite(palm[0]) && std::isfinite(palm[1]) && std::isfinite(palm[2])) {
            const float z = std::fmax(a.from, std::fmin(a.to, palm[2]));
            off = std::fmax(0.0f, std::sqrt(palm[0] * palm[0] + palm[1] * palm[1] +
                                            (palm[2] - z) * (palm[2] - z)) - a.radius);
            along = palm[2];
        }
        along = std::fmax(low, std::fmin(high, along));
        if (p.index < 0 || off < p.off) {
            p.index = i;
            p.along = along;
            p.off = off;
            p.met = off <= a.reach;
        }
    }
    if (p.index >= 0 && !p.met) {
        const GrabAnchor& a = d.anchors[p.index];
        float low = a.from + kFistHalf, high = a.to - kFistHalf - kAnchorGuardRoom;
        if (low > high) {
            low = high = 0.5f * (a.from + a.to);
        }
        p.along = std::fmax(low, std::fmin(high, a.at));  // never met: its authored place
    }
    return p;
}

// The last grip a take falls back on (DecideGrip's `last`): the weapon's own once it has been
// taken; a weapon never taken (an enemy's sword picked up for the first time) the grip this
// HAND last took a blade with, so a pull from afar arrives as that hand last held a blade; else
// the weapon's default. (2026-12-10: every enemy weapon shared one static last grip, Forward
// until a near take changed it, so pulled swords always came forward.)
inline Grip LastGripFor(bool weaponTaken, Grip weaponLast, bool handKnown, Grip handLast, Grip def) {
    return weaponTaken ? weaponLast : handKnown ? handLast : def;
}

// The last grips of the lent weapons (by the game's object), a few at a time.
struct LentGrips {
    static constexpr int kKept = 8;
    uintptr_t id[kKept] = {};
    Grip grip[kKept] = {};
    int next = 0;
    bool Find(uintptr_t w, Grip* out) const {
        for (int i = 0; i < kKept; ++i) {
            if (w != 0 && id[i] == w) {
                *out = grip[i];
                return true;
            }
        }
        return false;
    }
    void Note(uintptr_t w, Grip g) {
        if (w == 0) {
            return;
        }
        for (int i = 0; i < kKept; ++i) {
            if (id[i] == w) {
                grip[i] = g;
                return;
            }
        }
        id[next] = w;
        grip[next] = g;
        next = (next + 1) % kKept;
    }
};

inline const GripPose& PoseOf(const WeaponDef& d, Grip g) {
    return d.grips[g == Grip::Reverse ? 1 : 0];
}

// The katana (W1: today's frames). `slide` as hilt::Middle's.
inline WeaponDef KatanaDef(float slide = 0.0f) {
    WeaponDef d;
    d.name = "the katana";
    d.spec = heldblade::Katana(slide);
    d.cls = kKatanaClass;
    for (int g = 0; g < 2; ++g) {
        heldblade::Spec s = heldblade::InHand(heldblade::Katana(0.0f), 1, g == 0 ? Grip::Forward : Grip::Reverse);
        heldblade::InGrip(s, d.grips[g].pose);
    }
    d.defaultGrip = Grip::Forward;
    d.handle = HandleSpan{hilt::kBottom, hilt::kRightHigh};
    d.slides = true;
    d.slideLow = hilt::kLowest;
    DefaultAnchors(d, "hilt");
    return d;
}

// The tanto (Tanto.h): its handle's middle, its length, tanto.txt's grip and weight.
inline WeaponDef TantoDef(float handle, float length, float grip, float mass) {
    WeaponDef d;
    d.name = "the tanto";
    d.spec = heldblade::Tanto(handle, length, grip, mass);
    d.cls = kTantoClass;
    for (int g = 0; g < 2; ++g) {
        heldblade::Spec s = heldblade::InHand(d.spec, 1, g == 0 ? Grip::Forward : Grip::Reverse);
        heldblade::InGrip(s, d.grips[g].pose);
    }
    d.defaultGrip = Grip::Reverse;  // bout 155
    d.handle = HandleSpan{d.spec.pommel, d.spec.guard};
    d.slides = false;
    DefaultAnchors(d, "handle");
    return d;
}

// --- The hand's calibration and the frames --------------------------------------------------
// Each hand's joint to its grip frame (the katana's forward grip at the top of the hilt).
inline bool Calibration(int side, float out[16]) {
    return dualwield::GripFrame(side == 0 ? 0 : 1, attach::kIdentity, 0.0f, out);
}

inline float ClampSlide(const WeaponDef& d, float slide) {
    if (!d.slides || !std::isfinite(slide)) {
        return 0.0f;
    }
    return std::fmax(d.slideLow, std::fmin(0.0f, slide));
}

// The weapon's offset in the grip frame: its grip's pose, slid `slide` along its own Z.
inline void Offset(const WeaponDef& d, Grip g, float slide, float out[16]) {
    float along[16];
    attach::AlongZ(-ClampSlide(d, slide), along);
    nativedraw::Compose(along, PoseOf(d, g).pose, out);
}

// The weapon's frame from the hand of `side` (its joint, `hand`), held `g` at `slide`.
inline bool FrameFromHand(const WeaponDef& d, int side, Grip g, float slide, const float hand[16],
                          float out[16]) {
    float calibration[16], grip[16], offset[16];
    if (!Calibration(side, calibration) || !attach::GripFrame(calibration, hand, grip)) {
        return false;
    }
    Offset(d, g, slide, offset);
    return attach::Attach(offset, grip, out);
}

// The inverse: the hand's joint of `side` that holds the weapon at `frame`.
inline bool HandOnWeapon(const WeaponDef& d, int side, Grip g, float slide, const float frame[16],
                         float out[16]) {
    float calibration[16], offset[16];
    if (!Calibration(side, calibration)) {
        return false;
    }
    Offset(d, g, slide, offset);
    return attach::HandFor(calibration, offset, frame, out);
}

// --- Scabbards (ScabbardDef.h) ---------------------------------------------------------------
// The scabbard in the joint's space of the hand of `side`, held by its def's grip, its joint
// turned `turn` round its Z (GripHand). The grip is authored as the left hand's (the game's own
// on the katana's scabbard), so the left gets it exactly; the right gets the same hold, mirrored
// (ScabbardDef.h MirrorHold): one rule for both hands. Not through the two hands' blade frames
// (Calibration): those differ by dualwield.txt's left_roll, a turn for blades, not for hands
// (bout 234: the tanto's sheath sat 43 degrees off in the right hand).
// A LikeHilt scabbard (the tanto's sheath, bout 240) is instead where that hand holds the
// katana's hilt (HandGripFrame: no left_roll, a turn for a blade's edge), end for end: its X
// kept, its Y and Z turned over, so its mouth is toward the hilt's tip, on the thumb's side; the
// hilt's fingers' middle (hilt::Middle) is `gripAt` below its mouth; its axis moved out from the
// palm by how much thicker it is than the hilt. Each hand by its own grip: no mirror, no `turn`
// (it is round).
inline bool LikeHiltInHand(const ScabbardDef& d, int side, float out[16]) {
    float g[16];
    if (!dualwield::HandGripFrame(side == 0 ? 0 : 1, attach::kIdentity, 0.0f, g)) {
        return false;
    }
    const float mid = hilt::Middle(0.0f);
    float fingers[3], normal[3];
    for (int k = 0; k < 3; ++k) {
        fingers[k] = g[12 + k] + g[8 + k] * mid;  // on the hilt's axis, in the hand's space
    }
    // Out of the palm: from the wrist (the joint's place, 0) across the axis to it.
    const float along = fingers[0] * g[8] + fingers[1] * g[9] + fingers[2] * g[10];
    for (int k = 0; k < 3; ++k) {
        normal[k] = fingers[k] - g[8 + k] * along;
    }
    const float size = std::sqrt(normal[0] * normal[0] + normal[1] * normal[1] + normal[2] * normal[2]);
    const float thicker = std::fmax(0.0f, d.radius - kHiltRadius);
    for (int k = 0; k < 3; ++k) {
        out[k] = g[k];
        out[4 + k] = -g[4 + k];
        out[8 + k] = -g[8 + k];
        out[12 + k] = fingers[k] + (size > 1.0e-3f ? normal[k] / size * thicker : 0.0f) +
                      g[8 + k] * d.gripAt;
    }
    out[3] = out[7] = out[11] = 0.0f;
    out[15] = 1.0f;
    return nativesword::Rigid(out);
}

inline bool ScabbardInHand(const ScabbardDef& d, int side, float turn, float out[16]) {
    if (d.gripKind == GripKind::LikeHilt) {
        return LikeHiltInHand(d, side, out);
    }
    float hand[16], left[16];
    GripHand(d, turn, hand);
    if (!nativesword::Carry(attach::kIdentity, hand, attach::kIdentity, left)) {  // its inverse
        return false;
    }
    if (side == 0) {
        std::memcpy(out, left, sizeof(left));
        return true;
    }
    MirrorHold(left, out);
    return nativesword::Rigid(out);
}

// The scabbard's frame, held by the hand of `side` at its joint `hand` (the same space).
inline bool ScabbardFromHand(const ScabbardDef& d, int side, float turn, const float hand[16],
                             float out[16]) {
    float in[16];
    if (!ScabbardInHand(d, side, turn, in) || !nativesword::Rigid(hand)) {
        return false;
    }
    nativedraw::Compose(in, hand, out);
    return nativesword::Rigid(out);
}

// The hand's joint of `side` in the scabbard's space, by its grip (ScabbardInHand's inverse).
inline bool HandInScabbard(const ScabbardDef& d, int side, float turn, float out[16]) {
    float in[16];
    return ScabbardInHand(d, side, turn, in) &&
           nativesword::Carry(attach::kIdentity, in, attach::kIdentity, out);
}

// --- The grip at a take ---------------------------------------------------------------------
enum class GripWhy : uint8_t {
    ThumbToGuard,   // clearly forward
    ThumbToPommel,  // clearly reverse
    Across,         // the hand across the handle: the last grip
    NotMet,         // the hand never met the handle (a force pull from afar): the last grip
    Unknown,        // the hand or the weapon not known: the last grip
    OnlyOne,        // the weapon allows one grip
};

inline const char* GripWhyName(GripWhy w) {
    switch (w) {
        case GripWhy::ThumbToGuard: return "the thumb toward its guard";
        case GripWhy::ThumbToPommel: return "the thumb toward its pommel";
        case GripWhy::Across: return "across the handle: its last grip";
        case GripWhy::NotMet: return "the hand never met the handle: its last grip";
        case GripWhy::Unknown: return "the hand not known: its last grip";
        case GripWhy::OnlyOne: return "its only grip";
    }
    return "?";
}

// `along`: the grip frame's Z on the weapon's Z (their dot; NAN unknown). `met`: the hand met
// the handle (a draw, a pass, a catch, a pick-up within meetReach), not a pull from afar.
inline Grip DecideGrip(const WeaponDef& d, float along, bool met, Grip last, GripWhy* why = nullptr) {
    GripWhy w;
    Grip g = last;
    const bool forward = d.grips[0].allowed, reverse = d.grips[1].allowed;
    if (forward != reverse) {
        g = forward ? Grip::Forward : Grip::Reverse;
        w = GripWhy::OnlyOne;
    } else if (!met) {
        w = GripWhy::NotMet;
    } else {
        attach::Snap snap;
        const int way = attach::SnapAlong(along, along >= 0.0f ? d.grips[0].snapCos : d.grips[1].snapCos,
                                          last == Grip::Reverse ? -1 : 1, &snap);
        g = way < 0 ? Grip::Reverse : Grip::Forward;
        w = snap == attach::Snap::Plus    ? GripWhy::ThumbToGuard
            : snap == attach::Snap::Minus ? GripWhy::ThumbToPommel
            : snap == attach::Snap::Across ? GripWhy::Across
                                           : GripWhy::Unknown;
    }
    if (why) {
        *why = w;
    }
    return g;
}

// --- The state of one weapon ----------------------------------------------------------------
struct WeaponState {
    int hand = -1;        // -1 in no hand
    Grip grip = Grip::Forward;
    Grip lastGrip = Grip::Forward;  // kept across release, drop, sheathe, pull, death, load
    bool taken = false;   // taken at least once (lastGrip is a take's, not the default)
    float slide = 0.0f;

    static WeaponState For(const WeaponDef& d) {
        WeaponState s;
        s.grip = s.lastGrip = d.defaultGrip;
        return s;
    }
    // A take: the hand and the grip, which becomes the last grip.
    void Take(int side, Grip g, float at = 0.0f) {
        hand = side;
        grip = lastGrip = g;
        taken = true;
        slide = at;
    }
    void Release() { hand = -1; }  // the last grip stays
};

}  // namespace tsv::weapon
