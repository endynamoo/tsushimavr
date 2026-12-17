#pragma once

// The bow with the grips, the way the sword is held (vr_bow.txt's 6th number, bow_grips.txt).
// No game or OpenXR code here, so it is tested on its own (tests/bow_grips_selftest.cpp).
//
//   take the bow   the left grip where Jin carries it (his back, or behind the left
//                  shoulder) takes it into the left hand: the mod holds LT, the game's way
//                  to bring the bow out. It stays while the left grip is held; letting go
//                  anywhere puts it away (LT up), as the right grip keeps the sword
//   an arrow       the right grip at the quiver (the game's quiver at his right hip, or
//                  behind the right shoulder) takes an arrow into the right hand. Both are
//                  reached behind him: a grip in front of him (kBowFront, kQuiverFront), or
//                  the right hand at the sheathed sword's hilt, is the sword's, not refused.
//                  With none of the bow's arrow kind left (quiver_mesh.txt, QuiverMesh.h) it
//                  takes nothing: a short empty buzz, as a gadget with none left
//   nock           the arrow hand within 25 cm of the bowstring (its middle 70 cm, 20 cm
//                  behind the arrow rest), behind the bow, its line within 65 degrees of
//                  square to the bow (BowNock.h, bow_nock.txt): a tick in both hands. The
//                  arrow then snaps onto its line, between the left index and middle fingers
//                  (ArrowNock.h, with vr_bow.txt's 7th number 3)
//   draw           pull back: past 20 cm from the rest, behind the bow (bownock::DrawLength),
//                  the mod holds RT (the game's draw), 36 cm is full (bow_nock.txt's start
//                  and full);
//                  the string's middle follows the right hand (StringFinder, PullString), and
//                  the bow bends as far as it is pulled (arrownock::BowBend)
//   loose          let go of the right grip: past the start the mod lets go of RT and the game
//                  shoots (RT is held for at least 0.18 s); before that, the arrow is let
//                  down and no shot is made. The game itself shoots an arrow drawn about
//                  4.1 s (kGameHoldMs): the draw hand trembles before it, and the shot ends
//                  the draw (RT up, the grip holds nothing until it takes a new arrow)
//
// A grip that took the bow or an arrow does not reach the game (LB and RB), and while the
// bow is held neither grip does. The player's right trigger does not reach the game while
// the bow is held either, so a stray press cannot shoot.
//
// Jin's model space: cm, X forward, Y left, Z up, from his root (between his feet).

#include <cmath>
#include <cstdint>

#include "game/BowNock.h"
#include "game/TorsoGadgets.h"
#include "game/VrBow.h"

namespace tsv::bowgrips {

// Where the arrows are taken from (bow_grips.txt's first number).
enum class Quiver {
    Hip = 0,       // the game's quiver (type 13 in Jin's things), or a spot at the right hip
    Shoulder = 1,  // a spot behind the right shoulder
    None = 2,      // no quiver: the right grip at the string nocks an arrow at once
};

inline const char* QuiverName(Quiver quiver) {
    switch (quiver) {
        case Quiver::Hip: return "at the right hip";
        case Quiver::Shoulder: return "behind the right shoulder";
        case Quiver::None: return "none (the right grip at the string nocks)";
    }
    return "?";
}

struct Config {
    Quiver quiver = Quiver::Hip;
    // cm from the left wrist to the bow on his back, or its spot, with the sword away (bout
    // 23: four reaches over the shoulder 44 to 59 cm away were refused at 30).
    float bowReach = 45.0f;
    // cm from the right wrist to the quiver, or its spot: 25 until bout 108 (the owner: "an
    // easier way to pull it, as easy as the katana now").
    float quiverReach = 30.0f;
    // The string's middle in the bow's own skeleton: 0 the joint that the game's own draw
    // moves the most (found in the first draw), N that joint, -1 the string is left alone.
    int stringJoint = 0;
    float maxDraw = 70.0f;      // cm the string can be pulled from where it rests
    bool arrowInQuiver = true;  // the arrow (joint 637) waits in the quiver until taken
    // The player's own LT (7th number): false (the default) keeps it from the game, so only
    // the left grip at the bow brings it out; true lets it raise the bow as in the game.
    bool playerLT = false;
    // With the sword in his hand (8th number): true (the default) the grips still take the
    // bow and an arrow, and the game puts the sword away as it does for its LT; false they
    // take nothing until the sword is put away (bout 22's build).
    bool withSword = true;
    // How far the nocked arrow may turn about its rest, off the bow's line (9th number,
    // degrees; ArrowNock.h, with vr_bow.txt's 7th number 3). 12 lets the draw hand move about
    // 13 cm to the side at a 60 cm draw, the spread from the chin to the ear, before the
    // arrow stops turning; 0 keeps it on the bow's line, 90 lets it go anywhere.
    float pivot = 12.0f;
    // The nock (bow_nock.txt, BowNock.h): its zone, angle and snap.
    bownock::Config nock;
};

// bow_grips.txt: "<quiver 0 hip / 1 shoulder / 2 none> <bow reach cm> <quiver reach cm>
// <string joint -1 off / 0 found / N> <max draw cm> <arrow in the quiver 0/1> <player's LT
// 0 kept / 1 passes> <with the sword 1 takes / 0 not> <pivot degrees 0-90>", all optional.
// Out-of-range numbers keep the default.
inline Config Parse(const float* numbers, int count) {
    Config config;
    if (count > 0 && numbers[0] >= 0.0f && numbers[0] <= 2.0f) {
        config.quiver = static_cast<Quiver>(static_cast<int>(numbers[0]));
    }
    if (count > 1 && numbers[1] >= 5.0f && numbers[1] <= 80.0f) {
        config.bowReach = numbers[1];
    }
    if (count > 2 && numbers[2] >= 5.0f && numbers[2] <= 80.0f) {
        config.quiverReach = numbers[2];
    }
    if (count > 3 && numbers[3] >= -1.0f && numbers[3] <= 255.0f) {
        config.stringJoint = static_cast<int>(numbers[3]);
    }
    if (count > 4 && numbers[4] >= 10.0f && numbers[4] <= 120.0f) {
        config.maxDraw = numbers[4];
    }
    if (count > 5) {
        config.arrowInQuiver = numbers[5] != 0.0f;
    }
    if (count > 6) {
        config.playerLT = numbers[6] != 0.0f;
    }
    if (count > 7) {
        config.withSword = numbers[7] != 0.0f;
    }
    if (count > 8 && numbers[8] >= 0.0f && numbers[8] <= 90.0f) {
        config.pivot = numbers[8];
    }
    return config;
}

// ---------------------------------------------------------------------------------------
// The places, in Jin's model space.

// Spots on the body, each a child of one of the gadgets' anchors (torsogadgets::AnchorFrame):
// cm forward, left and up in that anchor's frame. So each follows his body as the gourd and
// the kunai do, and is grabbed from one place on him (the owner, 2026-12-03: "a child to an
// anchor that drives its movement"). The bow and the shoulder quiver hang on the chest
// (joint 10, leaning and twisting with it); the hip quiver on the belt (the hips, joint 3,
// along the chest's heading made level), as the gourd does.
//
// Until 2026-12-03 they were offsets from the eye (the view's anchor) along his root's axes:
// the bow's {-12, 16, -22}, the shoulder quiver's {-12, -16, -22} and the hip quiver's
// {-10, -22, -68}. Those moved with the camera's boom to his head, but not with his lean or
// the chest's twist. The offsets below put the spots where those were with Jin at rest
// (torsogadgets::RestBody; tests/bow_grips_selftest.cpp checks it to 0.5 cm).
//
// At rest, beside the gadgets (torsogadgets::kPlaces; the gourd on the belt is 26 cm forward
// of the hips and 9 to their right, the kunai on the chest strap 23 forward of the chest
// joint and 9 to its left):
//   the bow             (since 2026-12-16 12 cm behind the chest joint, 16 to its left and 22
//                       above it: over the left shoulder, below) until then 3 cm behind the chest
//                       joint (near his back), 16 to its left and 18
//                       above it: behind the left shoulder. 36 cm from the kunai, 26 behind
//                       it, 24 higher and 7 further left
//   the shoulder quiver the bow's spot on his right: 35 cm from the sticky bomb
//   the hip quiver      2 cm behind the hips, 22 to their right and 3 above: on the right hip,
//                       a little back. 31 cm from the gourd, 28 behind it, 13 further right,
//                       about as high (1 cm); 28 from the smoke bomb
// The reaches overlap there: the quiver's 25 cm (from the wrist) and the gourd's 17 (from the
// grip), settled by torsogadgets::GourdFirst; and the kunai's place is inside the bow's 45 cm,
// so with the bow's grips on a left hand at the kunai is at the bow first.
struct Spot {
    torsogadgets::Anchor anchor;
    float offset[3];  // cm: forward, left, up from the anchor
};

// 2026-12-16 (the owner, 12:35: "The bow needs to be a TOP-LEFT grab anchor"; 13:20, after the
// spot went to 12 behind and 22 over the chest joint: "Bow still bottom-left, needs to be
// top-left"). Where the owner's left grip goes over the shoulder for it, in the chest's frame:
// the four presses of 13:14 at {-2.6, 9.8, 59.1}, {-4.1, 7.6, 57.4}, {-2.2, 25.2, 54.1} and
// {5.6, 16.0, 59.9} (refused: 35 to 40 cm from the spot, out of the grab system's 35), and the
// takes of bouts 1xx at 43 and 46 over it. The three takes of 13:14 to 13:18 were low, at 4 to 7
// over the chest joint (mid-back, or in front of the left armpit), 17 to 21 cm from the old spot.
// So: 5 behind the chest joint, 15 left, 48 over it (about the side of his head), and nothing
// lower than kBowAbove takes it; at 14:00 it took the bow there (LG pressed at chest {-4.3, 12.6,
// 53.3}, 6 cm from it). It is THE place the bow is taken from: the bow's own object in the middle
// of his back does not count (MeasureBowReach).
// fix/bow-visible-spot (2026-12-16): the bow now SITS there (BowPlace.h, back_slot.txt's bow_*
// words), its grip on this spot, so the hand goes where the bow is seen: 11 cm further back than
// the take's spot (behind the head, so the bow's lower limb crosses behind it and the neck, not
// through them) and 1 lower; the 13:14 presses are 17 to 25 cm from it and the 14:00 take 14, in
// the grab system's 35. Live, the spot is the bow's grip as the game draws it (MoveBow): this
// one is bow_offset's default and the spot when the bow is not placed.
inline constexpr Spot kBowSpot = {torsogadgets::Anchor::Chest, {-16.0f, 15.0f, 47.0f}};
// A left grip lower than this over the chest joint (cm, along the chest's up) is not over the
// shoulder: it does not take the bow (Refusal::Below), so the old low places never do.
inline constexpr float kBowAbove = 30.0f;
// With the bow placed elsewhere (back_slot.txt's bow_offset), the floor is this far under its grip
// when that is lower than kBowAbove (cm): the default grip, 47 over the chest joint, keeps 30.
inline constexpr float kBowUnderGrip = 17.0f;
inline float BowFloor(float gripUp) {
    return std::isfinite(gripUp) ? std::fmin(kBowAbove, gripUp - kBowUnderGrip) : kBowAbove;
}
inline constexpr Spot kShoulderQuiver = {torsogadgets::Anchor::Chest, {-3.0f, -16.0f, 18.0f}};
// Bout 121: where the owner's right grip pressed for it (three presses, within 2 cm).
inline constexpr Spot kHipQuiver = {torsogadgets::Anchor::Belt, {-17.7f, -11.1f, 13.6f}};

// With the sword out, the bow only from a left hand this close (cm): LG is also the guard.
inline constexpr float kSwordOutReach = 15.0f;

// What hangs on his back is reached behind him, not in front (bouts 100-199, the "gadget
// spot" lines of every press against what that press did): the reaches' spheres (45 cm round
// the bow, 30 round the quiver) also cover the front of his body, where the hands go for the
// hilt and the scabbard. Of the 518 refused presses whose place was logged, 419 were in front
// (the right hand at the hilt or the belly, +13 to +25 cm forward of the hips; the left one at
// the scabbard, the hilt or the guard, +10 to +50 cm forward of the chest), 90 more at the
// scabbard, the hilt or the gourd, and one a reach 30 cm from the quiver taken 6 ms later
// (closed short of it); every arrow taken with the bow out was
// pressed at -32 to -0.4 cm (the grip), and the bow at -4 to +8.5. Six presses at the hilt
// took an arrow too (+5.8 to +14 cm), and one in front of the chest (+38) took the bow.
// So a grip further forward than this (cm, in the belt's frame for the quiver, the chest's
// for the bow; the controller's grip) is not reaching for them.
inline constexpr float kQuiverFront = 4.0f;
inline constexpr float kBowFront = 15.0f;

// How far forward of an anchor a point is (cm along its forward), or false if the anchor is
// not known.
inline bool Forward(const torsogadgets::Body& body, torsogadgets::Anchor anchor,
                    const float point[3], float* out) {
    torsogadgets::Frame frame;
    if (!torsogadgets::AnchorFrame(body, anchor, &frame)) {
        return false;
    }
    *out = (point[0] - frame.at[0]) * frame.forward[0] +
           (point[1] - frame.at[1]) * frame.forward[1] +
           (point[2] - frame.at[2]) * frame.forward[2];
    return true;
}

// Whether a grip at `grip` (Jin's model space) is in front of him for the thing at `spot`:
// the quiver's (hip or shoulder) or the bow's. False when it cannot be told.
inline bool InFront(const torsogadgets::Body& body, const Spot& spot, const float grip[3],
                    bool bow) {
    float forward = 0.0f;
    return Forward(body, spot.anchor, grip, &forward) &&
           forward > (bow ? kBowFront : kQuiverFront);
}

// How far a point (Jin's model space) is over his chest joint along the chest's up (cm), or NAN.
inline float OverChest(const torsogadgets::Body& body, const float point[3]) {
    torsogadgets::Frame frame;
    if (!point || !torsogadgets::AnchorFrame(body, torsogadgets::Anchor::Chest, &frame)) {
        return NAN;
    }
    return (point[0] - frame.at[0]) * frame.up[0] + (point[1] - frame.at[1]) * frame.up[1] +
           (point[2] - frame.at[2]) * frame.up[2];
}

// Whether a left grip at `grip` (Jin's model space) is lower than `floor` (kBowAbove, or BowFloor
// of the bow's grip as it sits) over his chest joint, along the chest's up: not over the
// shoulder, so not the bow's. False when it cannot be told.
inline bool BelowShoulder(const torsogadgets::Body& body, const float grip[3], float floor = kBowAbove) {
    const float up = OverChest(body, grip);
    return std::isfinite(up) && up < floor;
}

// The quiver's spot for bow_grips.txt's choice (Hip or Shoulder).
inline const Spot& QuiverSpot(Quiver quiver) {
    return quiver == Quiver::Shoulder ? kShoulderQuiver : kHipQuiver;
}

// A spot in Jin's model space. False if its anchor is not known.
inline bool SpotPoint(const torsogadgets::Body& body, const Spot& spot, float out[3]) {
    return torsogadgets::AnchorPoint(body, spot.anchor, spot.offset, out);
}

inline float Distance(const float a[3], const float b[3]) {
    const float d[3] = {a[0] - b[0], a[1] - b[1], a[2] - b[2]};
    return std::sqrt(d[0] * d[0] + d[1] * d[1] + d[2] * d[2]);
}

// How far a wrist is from a thing that may be in two places: the game's object (when it
// can be read) and a spot on the body. -1 for one that is not known.
struct Reach {
    float object = -1.0f;
    float spot = -1.0f;
    bool in = false;
};

inline Reach Measure(const float wrist[3], bool objectKnown, const float object[3],
                     bool spotKnown, const float spot[3], float radius) {
    Reach reach;
    if (objectKnown) {
        reach.object = Distance(wrist, object);
        reach.in = reach.object <= radius;
    }
    if (spotKnown) {
        reach.spot = Distance(wrist, spot);
        reach.in = reach.in || reach.spot <= radius;
    }
    return reach;
}

// What the pose thread measured for the grips, read by the input thread.
struct Reaches {
    bool known = false;
    Reach bow;       // the left wrist to the bow on his back, and to its spot (kBowSpot)
    Reach quiver;    // the right wrist to the game's quiver, and to the quiver's spot
    bool swordOut = false;  // the sword is in his hand (drawn, held or on its way out)
    bool scabbardFirst = false;  // the left hand is in reach of the scabbard: that goes first
    bool gourdFirst = false;     // the right hand is nearer the gourd than the quiver
                                 // (torsogadgets::GourdFirst): the gourd goes first
    bool hiltFirst = false;      // the right hand is in reach of the sheathed sword's hilt
                                 // and nearer it than the quiver: the sword's draw goes first
    bool bowInFront = false;     // the left grip is in front of his chest (kBowFront)
    bool bowBelow = false;       // the left grip is lower than kBowAbove over his chest joint
    bool quiverInFront = false;  // the right grip is in front of the quiver's anchor
    // Jin has none of the arrow kind the half bow is set to (quiver_mesh.txt, QuiverMesh.h):
    // the quiver gives nothing. Not known is not empty.
    bool quiverEmpty = false;
    // Ki pays for the arrows and there is too little for one (GadgetKiGame.h CanPay): none is taken
    // and none is nocked.
    bool unpaid = false;
    // grab_system.txt's selection (phase 3): the grab system does not hover the quiver for the
    // right hand now (it hovers another thing, or nothing yet: a hand still sweeping in, faster
    // than its hover follows). Its word goes before the old choosers' (the hilt, in front).
    bool quiverNotHovered = false;
};

// Whether the right hand at the hilt goes to the sword first: within the hilt's reach
// (`hiltIn`, the sword's own test, only while it is sheathed) and not nearer the quiver
// (cm, -1 not known), as the scabbard does for the bow.
inline bool HiltFirst(bool hiltIn, float hiltCm, float quiverCm) {
    return hiltIn && !(hiltCm >= 0.0f && quiverCm >= 0.0f && quiverCm < hiltCm);
}

// Why a grip took nothing.
enum class Refusal {
    None,
    NotKnown,       // the pose thread measured nothing lately
    HandLost,       // that hand is not tracked
    OutOfReach,
    ScabbardFirst,  // the left hand is at the scabbard (the sword's draw goes first)
    SwordOut,       // the sword is in his hand and bow_grips.txt's 8th number is 0
    SwordOutNear,   // the sword is out and the hand is not right at the bow
    GourdFirst,     // the right hand is nearer the gourd on the belt than the quiver
    HiltFirst,      // the right hand is at the sheathed sword's hilt (its draw goes first)
    InFront,        // the grip is in front of him, not behind him where these hang
    Below,          // the left grip is not over the shoulder (kBowAbove): not the bow's
    Empty,          // at the quiver, but none of the arrows the bow is set to are left
    Unpaid,         // too little Ki for an arrow (GadgetKi.h): at the quiver, or as it would nock
    NotHovered,     // grab_system.txt: the grab system hovers another thing (or nothing yet)
};

// A refusal for a grip meant for something else (the sword, the gourd, the guard): no
// double buzz and no "REFUSED", the other thing takes it.
inline bool MeantElsewhere(Refusal why) {
    return why == Refusal::ScabbardFirst || why == Refusal::HiltFirst ||
           why == Refusal::InFront || why == Refusal::GourdFirst ||
           why == Refusal::SwordOutNear || why == Refusal::NotHovered || why == Refusal::Below;
}

inline const char* RefusalName(Refusal why) {
    switch (why) {
        case Refusal::None: return "none";
        case Refusal::HiltFirst: return "the hand is at the sword's hilt: the sword goes first";
        case Refusal::InFront: return "the hand is in front of him, not reaching behind";
        case Refusal::Below: return "the hand is not up over the left shoulder (the bow is taken there)";
        case Refusal::NotKnown: return "the places are not measured (no pose lately)";
        case Refusal::HandLost: return "the hand is not tracked";
        case Refusal::OutOfReach: return "out of reach";
        case Refusal::ScabbardFirst: return "the scabbard is in reach and goes first";
        case Refusal::SwordOut: return "the sword is out (bow_grips.txt's 8th number is 0)";
        case Refusal::GourdFirst: return "the gourd is nearer and goes first";
        case Refusal::Empty: return "no arrows left";
        case Refusal::Unpaid: return "too little Ki for an arrow";
        case Refusal::NotHovered:
            return "the grab system does not hover the quiver yet (another thing, or nothing: "
                   "with the bow held it takes the arrow while RG stays closed, once it does)";
        case Refusal::SwordOutNear:
            return "the sword is out: the left hand must be within 15 cm of the bow";
    }
    return "?";
}

// Whether a grip pressed at `reach` takes the thing, and why not.
inline Refusal Take(const Reaches& r, const Reach& reach, bool left, const Config& config) {
    if (!r.known) {
        return Refusal::NotKnown;
    }
    if (reach.object < 0.0f && reach.spot < 0.0f) {
        return Refusal::HandLost;
    }
    if (left && r.scabbardFirst) {
        return Refusal::ScabbardFirst;
    }
    // The grab system's word first (grab_system.txt): with its selection on, the old choosers'
    // rules (the hilt, in front) only stand where it hovers the quiver.
    if (!left && r.quiverNotHovered) {
        return Refusal::NotHovered;
    }
    if (!left && r.hiltFirst) {
        return Refusal::HiltFirst;
    }
    if (left && r.bowBelow) {
        return Refusal::Below;
    }
    if (left ? r.bowInFront : r.quiverInFront) {
        return Refusal::InFront;
    }
    if (!left && r.gourdFirst) {
        return Refusal::GourdFirst;
    }
    if (!reach.in) {
        return Refusal::OutOfReach;
    }
    // None left (quiver_mesh.txt): as a gadget with none left, the quiver gives nothing.
    if (!left && r.unpaid) {
        return Refusal::Unpaid;
    }
    if (!left && r.quiverEmpty) {
        return Refusal::Empty;
    }
    if (r.swordOut && !config.withSword) {
        return Refusal::SwordOut;
    }
    // With the sword out a left grip near the shoulder took the bow by mistake (bout 23, when
    // that grip was still the game's guard; it no longer is, SwordButtons.h, but the left hand
    // still goes there for the hilt and the blade): then only a hand right at it, within half
    // the reach.
    if (left && r.swordOut) {
        const float tight = kSwordOutReach;
        const bool close = (reach.object >= 0.0f && reach.object <= tight) ||
                           (reach.spot >= 0.0f && reach.spot <= tight);
        if (!close) {
            return Refusal::SwordOutNear;
        }
    }
    return Refusal::None;
}

// Within twice the reach, by the object or the spot: a press there is meant for the thing.
inline bool Near(const Reach& reach, float radius) {
    return (reach.object >= 0.0f && reach.object <= 2.0f * radius) ||
           (reach.spot >= 0.0f && reach.spot <= 2.0f * radius);
}

// ---------------------------------------------------------------------------------------
// The grips.

enum class Event {
    None,
    TookBow,       // the left grip took the bow
    BowMissed,     // the left grip took nothing (`refusal`; it reaches the game)
    PutAway,       // the left grip let go of the bow
    TookArrow,     // the right grip took an arrow from the quiver
    ArrowMissed,   // the right grip took no arrow (`refusal`; without the bow it reaches the
                   // game)
    Nocked,
    NockRefused,   // the arrow hand came into the nock zone along the stave (`nockAngle`)
    Drawing,       // RT down
    Full,
    Loose,         // the right grip let go past the draw: RT up, the game shoots
    LetDown,       // the right grip let go of a nocked arrow before the draw: no shot
    Dropped,       // the right grip let go of an arrow that was not nocked
    GameShot,      // the game shot the drawn arrow by itself (its hold limit): the draw ends
};

// The game shoots a drawn arrow by itself when RT has been held this long (ms): bouts 106,
// 108, 122, 193, 197 (twice), 198 and 199, the arrow launched 4087 to 4106 ms after the mod
// pressed RT, with the right grip still closed; RT up is the only other way it shoots. Not
// stopped here: the game's own. While its launch is watched (Input::launchWatched) the shot
// itself ends the draw; without it, this and kGameShotLate.
inline constexpr uint64_t kGameHoldMs = 4090;
inline constexpr uint64_t kGameShotLate = 150;  // ms after it, unwatched: taken as shot
// The draw hand is warned this long before it (ms): a tremble that grows to the shot.
inline constexpr uint64_t kHoldWarnMs = 900;

inline const char* EventName(Event event) {
    switch (event) {
        case Event::None: return "none";
        case Event::TookBow: return "took the bow";
        case Event::BowMissed: return "bow missed";
        case Event::PutAway: return "put away";
        case Event::TookArrow: return "took an arrow";
        case Event::ArrowMissed: return "arrow missed";
        case Event::Nocked: return "nocked";
        case Event::NockRefused: return "nock refused";
        case Event::Drawing: return "drawing";
        case Event::Full: return "full";
        case Event::Loose: return "loose";
        case Event::LetDown: return "let down";
        case Event::Dropped: return "dropped";
        case Event::GameShot: return "the game shot";
    }
    return "?";
}

struct Input {
    bool grip[2] = {};       // the player's grips, before anything else uses them
    Reaches reach;           // fresh, or `known` false
    bool tracked = false;    // both hands
    float bowHand[3] = {};   // metres, any space
    float drawHand[3] = {};
    float bowTurn[4] = {0.0f, 0.0f, 0.0f, 1.0f};  // the bow hand's grip turn (x, y, z, w)
    bool turnKnown = false;
    uint64_t now = 0;        // ms
    // The game launched one of Jin's arrows since the last update (the launch hook), and
    // whether that hook is in at all (else kGameHoldMs stands for it).
    bool gameShot = false;
    bool launchWatched = false;
};

struct Output {
    vrbow::Stage stage = vrbow::Stage::Idle;  // Idle without the bow
    Event event = Event::None;
    bool bow = false;        // the left hand has the bow
    bool arrow = false;      // the right hand has an arrow
    bool holdLT = false;     // the game's LT: its bow is out
    bool waitingSword = false;  // the bow is taken, LT waits for the sword to leave the hand
    bool swordGone = false;     // this update: the sword left the hand, LT goes down
    bool holdRT = false;     // the game's RT: its draw
    bool takeLeft = false;   // LB does not reach the game
    bool takeRight = false;  // RB does not reach the game
    float apart = 0.0f;      // metres between the hands
    float tension = 0.0f;    // 0 at the start of the draw, 1 at full draw
    float loosed = 0.0f;     // with Loose: the most tension of that draw
    uint64_t heldMs = 0;     // with Loose and GameShot: how long RT was held
    uint64_t rtMs = 0;       // while RT is held for the draw: how long so far (0 otherwise)
    Refusal refusal = Refusal::None;  // with BowMissed and ArrowMissed
    bool swordOut = false;   // with TookBow and TookArrow: the sword was in his hand
    // The nock (BowNock.h): with Nocked and NockRefused, now; with Dropped, the nearest the
    // arrow came to the string while the bow was held (`nockCm` -1 if it never was).
    float nockCm = -1.0f;    // cm to the string's zone line (or between the hands, snap 0)
    float nockPointCm = -1.0f;  // cm to the nocking point (snap 1)
    float nockBehindCm = 0.0f;  // cm behind the bow's plane (negative: in front)
    float nockAngle = 0.0f;
    bool nockString = false;    // measured to the string (snap 1, the bow's turn known)
    bool nockFront = false;     // with NockRefused: the hand was in front of the bow
    float draw = 0.0f;       // m: the draw, from the rest back to the hand (DrawLength)
    float drawFrom = 0.0f;   // m of draw where the draw (RT) starts
};

class Grips {
public:
    Output Update(const vrbow::Config& bowConfig, const Config& config, const Input& in) {
        Output out;
        bownock::Check nock;
        if (in.tracked) {
            apart_ = Distance(in.drawHand, in.bowHand);
            nock = bownock::Measure(config.nock, bowConfig.nockRadius, in.bowHand, in.bowTurn,
                                    in.turnKnown, in.drawHand);
            draw_ = nock.draw;  // 0 in front of the bow: never a backward draw
        }
        const bool pressed[2] = {in.grip[0] && !was_[0], in.grip[1] && !was_[1]};
        const bool released[2] = {!in.grip[0] && was_[0], !in.grip[1] && was_[1]};
        was_[0] = in.grip[0];
        was_[1] = in.grip[1];

        // The left grip: the bow.
        if (pressed[0] && !bow_) {
            out.refusal = Take(in.reach, in.reach.bow, true, config);
            if (out.refusal == Refusal::None) {
                bow_ = true;
                leftTaken_ = true;
                out.event = Event::TookBow;
                out.swordOut = in.reach.swordOut;
                // With the sword still in the right hand the bow waits: letting go of RG drops
                // the sword (NativeDraw), and only then is LT held (the owner, bout 23).
                waitSword_ = in.reach.swordOut;
            } else {
                out.event = Event::BowMissed;
            }
        }
        if (waitSword_ && in.reach.known && !in.reach.swordOut) {
            waitSword_ = false;
            out.swordGone = true;  // dropped or put away: LT now
        }
        if (released[0] && bow_) {
            bow_ = false;
            waitSword_ = false;
            out.event = Event::PutAway;
            if (stage_ != vrbow::Stage::Idle) {
                stage_ = vrbow::Stage::Idle;  // the arrow goes with it
            }
            arrow_ = false;
            rtDown_ = false;  // the game cancels a shot when the bow is lowered
        }
        leftTaken_ = leftTaken_ && in.grip[0];

        // The game shot the drawn arrow by itself (bout 193: at its hold limit, kGameHoldMs,
        // with the right grip still closed; the mod then held RT 19.5 s and took the next
        // arrow for a drawn one). That arrow is gone: the draw ends, RT goes up, and the grip
        // that held it holds nothing until it is let go and takes a new arrow at the quiver.
        // A launch after the player's own release (RT kept down to the least hold) comes
        // with no arrow in the hand, and is left alone.
        const bool drawing = stage_ == vrbow::Stage::Drawing || stage_ == vrbow::Stage::Full;
        const bool overHeld = !in.launchWatched && rtDown_ &&
                              in.now - rtSince_ >= kGameHoldMs + kGameShotLate;
        if (arrow_ && drawing && rtDown_ && (in.gameShot || overHeld)) {
            arrow_ = false;
            rtDown_ = false;
            stage_ = vrbow::Stage::Ready;
            out.event = Event::GameShot;
            out.loosed = most_;
            out.heldMs = in.now - rtSince_;
        }

        // The right grip: an arrow.
        if (pressed[1] && !arrow_) {
            const bool atString = bow_ && in.tracked && nock.nock;
            if (config.quiver == Quiver::None) {
                if (atString && in.reach.unpaid) {
                    rightTaken_ = true;
                    out.event = Event::ArrowMissed;
                    out.refusal = Refusal::Unpaid;
                } else if (atString) {
                    arrow_ = true;
                    rightTaken_ = true;
                    stage_ = vrbow::Stage::Nocked;
                    out.event = Event::Nocked;
                } else if (bow_) {
                    rightTaken_ = true;
                    out.event = Event::ArrowMissed;
                }
            } else if ((out.refusal = Take(in.reach, in.reach.quiver, false, config)) ==
                       Refusal::None) {
                arrow_ = true;
                rightTaken_ = true;
                out.event = Event::TookArrow;
                out.swordOut = in.reach.swordOut;
            } else {
                rightTaken_ = rightTaken_ || bow_;  // with the bow out RB never reaches the game
                out.event = Event::ArrowMissed;
                // As the katana's grip does: closed short of it, it takes the arrow as the hand
                // gets there, for as long as the grip is held (only with the bow out: else the
                // grip was meant for something else).
                // Not for a grip meant for something else (the hilt, the gourd, in front). With
                // grab_system.txt's selection, also a grip pressed before its hover came to the
                // quiver (2026-12-16 12:19:38: RG pressed 17 cm from the mouth, the hand at 109
                // cm/s, the hover on the quiver 200 ms later at 8 cm: nothing taken).
                reachingQuiver_ = bow_ && config.quiver != Quiver::None &&
                                  (out.refusal == Refusal::OutOfReach ||
                                   out.refusal == Refusal::NotHovered);
            }
        } else if (reachingQuiver_ && in.grip[1] && !arrow_ && bow_) {
            const Refusal late = Take(in.reach, in.reach.quiver, false, config);
            if (late == Refusal::None) {
                reachingQuiver_ = false;
                arrow_ = true;
                rightTaken_ = true;
                out.event = Event::TookArrow;
                out.swordOut = in.reach.swordOut;
            } else if (late == Refusal::Empty || late == Refusal::Unpaid) {
                reachingQuiver_ = false;  // got there: none left (or to be paid), said once
                out.event = Event::ArrowMissed;
                out.refusal = late;
            }
        }
        if (released[1] && arrow_) {
            arrow_ = false;
            if (stage_ == vrbow::Stage::Drawing || stage_ == vrbow::Stage::Full) {
                out.event = Event::Loose;
                out.loosed = most_;
                out.heldMs = in.now - rtSince_;
                releaseAt_ = rtSince_ + bowConfig.minHoldMs;  // RT goes up then, not sooner
            } else if (stage_ == vrbow::Stage::Nocked) {
                out.event = Event::LetDown;
            } else {
                out.event = Event::Dropped;
                out.nockCm = closest_ >= 0.0f ? closest_ * 100.0f : -1.0f;
                out.nockPointCm = closest_ >= 0.0f ? closestPoint_ * 100.0f : -1.0f;
                out.nockBehindCm = closestBehind_ * 100.0f;
                out.nockAngle = closestAngle_;
                out.nockString = closestString_;
            }
        }
        rightTaken_ = rightTaken_ && in.grip[1];
        reachingQuiver_ = reachingQuiver_ && in.grip[1] && bow_ && !arrow_;

        // The stage.
        if (!bow_) {
            stage_ = vrbow::Stage::Idle;
        } else if (!arrow_) {
            stage_ = vrbow::Stage::Ready;
        } else if (stage_ == vrbow::Stage::Idle) {
            stage_ = vrbow::Stage::Ready;  // the bow came to an arrow already in the hand
        } else if (stage_ == vrbow::Stage::Ready) {
            if (in.tracked && (closest_ < 0.0f || nock.distance < closest_)) {
                closest_ = nock.distance;
                closestPoint_ = nock.toNock;
                closestBehind_ = nock.behind;
                closestAngle_ = nock.angle;
                closestString_ = nock.string;
            }
            if (in.tracked && nock.nock && in.reach.unpaid) {
                if (!unpaidSaid_ && out.event == Event::None) {
                    unpaidSaid_ = true;  // once each time it comes to the string
                    out.event = Event::ArrowMissed;
                    out.refusal = Refusal::Unpaid;
                }
            } else if (in.tracked && nock.nock && out.event == Event::None) {
                stage_ = vrbow::Stage::Nocked;
                out.event = Event::Nocked;
            } else if (in.tracked && nock.inZone && !nock.angleOk && !refused_ &&
                       out.event == Event::None) {
                out.event = Event::NockRefused;  // once each time it comes into the zone
            }
            refused_ = in.tracked ? nock.inZone && !nock.angleOk : refused_;
            unpaidSaid_ = unpaidSaid_ && (!in.tracked || nock.nock);
        } else if (stage_ == vrbow::Stage::Nocked) {
            nearest_ = std::fmin(nearest_, draw_);
            if (draw_ >= bownock::DrawStart(bowConfig.drawStart, nearest_, config.nock.margin) &&
                out.event == Event::None) {
                stage_ = vrbow::Stage::Drawing;
                out.event = Event::Drawing;
                rtDown_ = true;
                rtSince_ = in.now;
                most_ = 0.0f;
            }
        } else if (stage_ == vrbow::Stage::Drawing && draw_ >= bowConfig.fullDraw) {
            stage_ = vrbow::Stage::Full;
            if (out.event == Event::None) {
                out.event = Event::Full;
            }
        } else if (stage_ == vrbow::Stage::Full && draw_ < vrbow::FullEased(bowConfig)) {
            stage_ = vrbow::Stage::Drawing;  // eased off: the next full draw clicks again
        }
        if (rtDown_ && stage_ != vrbow::Stage::Drawing && stage_ != vrbow::Stage::Full &&
            (!bow_ || in.now >= releaseAt_)) {
            rtDown_ = false;
        }

        const float span = bowConfig.fullDraw - bowConfig.drawStart;
        if (stage_ == vrbow::Stage::Drawing || stage_ == vrbow::Stage::Full) {
            const float t = span > 0.0f ? (draw_ - bowConfig.drawStart) / span : 1.0f;
            out.tension = t < 0.0f ? 0.0f : (t > 1.0f ? 1.0f : t);
            most_ = std::fmax(most_, out.tension);
        }
        out.stage = stage_;
        out.bow = bow_;
        out.arrow = arrow_;
        out.holdLT = bow_ && !waitSword_;
        out.waitingSword = bow_ && waitSword_;
        out.holdRT = rtDown_;
        out.rtMs = rtDown_ && in.now >= rtSince_ ? in.now - rtSince_ : 0;
        out.takeLeft = bow_ || leftTaken_;
        out.takeRight = bow_ || rightTaken_;
        if (out.event == Event::Nocked) {
            nearest_ = draw_;
        }
        if (out.event == Event::Nocked || out.event == Event::NockRefused) {
            out.nockCm = nock.distance * 100.0f;
            out.nockPointCm = nock.string ? nock.toNock * 100.0f : -1.0f;
            out.nockBehindCm = nock.behind * 100.0f;
            out.nockAngle = nock.angle;
            out.nockString = nock.string;
            out.nockFront = nock.front;
        }
        if (!bow_ || !arrow_ || stage_ != vrbow::Stage::Ready) {
            closest_ = -1.0f;  // a new arrow, or the bow, measures afresh
            refused_ = false;
            unpaidSaid_ = false;
        }
        out.drawFrom = stage_ == vrbow::Stage::Nocked
                           ? bownock::DrawStart(bowConfig.drawStart, nearest_, config.nock.margin)
                           : bowConfig.drawStart;
        out.apart = apart_;
        out.draw = draw_;
        return out;
    }

    bool bow() const { return bow_; }
    bool arrow() const { return arrow_; }

private:
    vrbow::Stage stage_ = vrbow::Stage::Idle;
    bool was_[2] = {};
    bool bow_ = false;
    bool arrow_ = false;
    bool leftTaken_ = false;
    bool waitSword_ = false;  // the bow taken with the sword out: LT waits for it to go
    bool rightTaken_ = false;
    bool unpaidSaid_ = false;      // the arrow at the string could not be paid for: said
    bool reachingQuiver_ = false;  // the right grip closed short of the quiver, still held
    bool rtDown_ = false;
    uint64_t rtSince_ = 0;
    uint64_t releaseAt_ = 0;
    float apart_ = 0.0f;
    float draw_ = 0.0f;          // m: the draw (bownock::DrawLength)
    float most_ = 0.0f;
    float nearest_ = 0.0f;       // m of draw, the nearest since the nock
    float closest_ = -1.0f;      // m, the nearest to the string while ready with an arrow
    float closestPoint_ = 0.0f;  // m to the nocking point there
    float closestBehind_ = 0.0f; // m behind the bow's plane there
    float closestAngle_ = 0.0f;  // degrees off square there
    bool closestString_ = false; // measured to the string there
    bool refused_ = false;       // in the zone, refused for the angle (said once)
};

// ---------------------------------------------------------------------------------------
// The string.

// Finds the string's middle in the bow's own skeleton: the joint that the game's own draw
// moves the most from where it rests. `matrices` are the bow's model-space joints, 16
// floats each with the place at 12 to 14, as the game posed them (before any edit).
class StringFinder {
public:
    static constexpr int kMax = 64;
    static constexpr float kFound = 5.0f;  // cm it must move to be the string

    // Each pose of the bow. `drawn`: the game is drawing (RT down for a while).
    void Update(const float* matrices, int count, bool drawn) {
        if (count <= 0 || count > kMax) {
            return;
        }
        if (count != count_) {
            count_ = count;
            rested_ = false;
            for (int j = 0; j < kMax; ++j) {
                moved_[j] = 0.0f;
            }
        }
        if (!drawn) {
            for (int j = 0; j < count; ++j) {
                for (int k = 0; k < 3; ++k) {
                    rest_[j][k] = matrices[j * 16 + 12 + k];
                }
            }
            rested_ = true;
            return;
        }
        if (!rested_) {
            return;
        }
        for (int j = 0; j < count; ++j) {
            const float d = Distance(matrices + j * 16 + 12, rest_[j]);
            if (std::isfinite(d) && d > moved_[j]) {
                moved_[j] = d;
            }
        }
    }

    // The joint that moved the most, or -1 if none moved kFound. `second` the next one.
    int Best(float* moved, int* second, float* secondMoved) const {
        int best = -1, next = -1;
        for (int j = 0; j < count_; ++j) {
            if (best < 0 || moved_[j] > moved_[best]) {
                next = best;
                best = j;
            } else if (next < 0 || moved_[j] > moved_[next]) {
                next = j;
            }
        }
        *moved = best >= 0 ? moved_[best] : 0.0f;
        *second = next;
        *secondMoved = next >= 0 ? moved_[next] : 0.0f;
        return best >= 0 && moved_[best] >= kFound ? best : -1;
    }

    // Where a joint rests (before the draw), or false.
    bool Rest(int joint, float out[3]) const {
        if (!rested_ || joint < 0 || joint >= count_) {
            return false;
        }
        for (int k = 0; k < 3; ++k) {
            out[k] = rest_[joint][k];
        }
        return true;
    }

    int count() const { return count_; }

private:
    int count_ = 0;
    bool rested_ = false;
    float rest_[kMax][3] = {};
    float moved_[kMax] = {};
};

// Where the string's middle goes: to `hand` from where it rests, at most `maxDraw` cm away.
// Returns how far it is pulled.
inline float PullString(const float rest[3], const float hand[3], float maxDraw, float out[3]) {
    float d[3] = {hand[0] - rest[0], hand[1] - rest[1], hand[2] - rest[2]};
    float size = std::sqrt(d[0] * d[0] + d[1] * d[1] + d[2] * d[2]);
    if (!std::isfinite(size)) {
        for (int k = 0; k < 3; ++k) {
            out[k] = rest[k];
        }
        return 0.0f;
    }
    if (size > maxDraw && size > 0.0f) {
        for (int k = 0; k < 3; ++k) {
            d[k] *= maxDraw / size;
        }
        size = maxDraw;
    }
    for (int k = 0; k < 3; ++k) {
        out[k] = rest[k] + d[k];
    }
    return size;
}

}  // namespace tsv::bowgrips
