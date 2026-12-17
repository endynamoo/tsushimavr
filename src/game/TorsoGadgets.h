#pragma once

// Gadgets and healing taken from places on Jin's body with the grips (torso_gadgets.txt,
// docs/TORSO-GADGETS.md). No game or OpenXR code here, so it is tested on its own
// (tests/torso_gadgets_selftest.cpp).
//
//   near       a hand comes within reach of a place, its grip not held: a light tick
//   take       the grip pressed there takes the thing into that hand (a firmer pulse); the
//              grip then does not reach the game (LB, RB) until it is let go
//   drink      the gourd held at the mouth: the trigger of the hand that holds it (RG/RT or
//              LG/LT) presses the game's heal (D-pad down), once per press, and that trigger
//              does not reach the game while it is there
//   throw      a kunai, a sticky bomb or a smoke bomb let go while the hand moves fast
//              (1.2 m/s) is made at the hand on the game's next frame and launched along the
//              hand (the direct throw, SmokeAtPoint.h "Thrown from the hand"); let go slower,
//              it is put back. The owner, 2026-12-06: "All gadgets need to be dejanked and
//              release/trigger when you let go of the grip button." Without the direct throw
//              (its code not found, or torso_gadgets.txt's 10th number 0) the old way: the
//              tool made the game's selected one, then RB and the game's throw animation,
//              whose launch is turned along the hand (AimThrow), about 0.8 s after the let-go.
//
// The sword comes first (a hand in its reach takes the hilt or the scabbard), then the
// bow (while it is held, both grips are its own; the right grip at the quiver takes an
// arrow), then these. Places are measured in Jin's model space (cm, X forward, Y left,
// Z up) by the pose thread; the hands, the head and the throw in the player's room
// (metres, OpenXR's stage space: +Y up) by the input thread.

#include <cmath>
#include <cctype>
#include <cstdint>
#include <cstdlib>
#include <cstring>

namespace tsv::torsogadgets {

// ---------------------------------------------------------------------------------------
// The body map.

enum class Item { Gourd, Kunai, Sticky, Powder, Smoke, Darts, Chime, None };
inline constexpr int kItems = 7;

inline const char* ItemName(Item item) {
    switch (item) {
        case Item::Gourd: return "the gourd";
        case Item::Kunai: return "a kunai";
        case Item::Sticky: return "a sticky bomb";
        case Item::Powder: return "a black powder bomb";
        case Item::Smoke: return "a smoke bomb";
        case Item::Darts: return "a dart";
        case Item::Chime: return "the wind chime";
        case Item::None: return "nothing";
    }
    return "?";
}

inline const char* Noun(Item item) {
    switch (item) {
        case Item::Gourd: return "gourd";
        case Item::Kunai: return "kunai";
        case Item::Sticky: return "sticky bomb";
        case Item::Powder: return "black powder bomb";
        case Item::Smoke: return "smoke bomb";
        case Item::Darts: return "dart";
        case Item::Chime: return "wind chime";
        case Item::None: return "nothing";
    }
    return "?";
}

// What a place is measured from.
enum class Anchor {
    Chest,  // joint 10, along its own axes (it leans and twists with him)
    Belt,   // joint 3 (his hips), along the chest's heading made level
    Wrist,  // the left wrist (the right hand takes from the left forearm)
};

struct Place {
    Item item;
    Anchor anchor;
    float offset[3];  // cm: forward, left, up from the anchor
    bool built;       // false: on the map, but the grip there still reaches the game
    const char* where;
};

// Starting points, to be moved in the headset with the "gadgets: reach" lines. Kept off the
// left hip (the scabbard and the hilt, both grips), the right hip a little back (the
// quiver), and behind the shoulders (the bow, the other quiver); those spots hang on the same
// anchors (BowGrips.h's kBowSpot, kHipQuiver). On the armour's outside:
// in bout 68 the markers at 14 cm (chest) and 16 (belt) forward were inside his body. Bout
// 101, with meshes on them: pushed off the armour another 2 to 4 cm (the owner: "push off the
// torso armor").
// Bout 106 (the owner): "the gadgets on his torso should be farther right so it rarely ever
// or never can interact with a katana grab and interrupt it": all of them on his right side,
// away from the hilt (which lies across his belly from the left hip), the gourd still out of
// the hip quiver's 25 cm reach (BowGrips.h).
inline constexpr Place kPlaces[kItems] = {
    // Bout 121: where the owner's grip pressed to take it ("gadget spot:" in the log, three
    // presses each, within 2 cm).
    {Item::Gourd, Anchor::Belt, {3.7f, -23.3f, -5.7f}, true, "low on his right hip"},
    // Bout 107 (the owner): "perhaps put kunai on a forearm": on the left forearm, taken by
    // the right hand across the body, far from the hilt at his left hip. Bout 108: "anchored on
    // both ends and on the left side of the left forearm"; bout 109: "lay flat, anchored
    // completely to the arms". Bout 112, where the owner's right hand pressed to take it (six
    // presses, "kunai spot" in the log): 8.5 cm up the forearm from the wrist, 46 to 67 deg
    // round from the back of the hand toward his body. So flat on the forearm there (kKunaiRound
    // round, 4.5 cm from its line), rolling with it, the pair from 1 cm behind the wrist to 21,
    // its middle 9 cm up.
    // Bout 114: a quarter turn round the forearm from there (kKunaiRound). Bout 116-118: it
    // sank into his armoured forearm (sleeve and bracer, thicker than the bare arm), and 5 cm
    // higher floated (the owner: "probably wasn't that, we need additional occluders"): on the
    // bracer's surface, 6.5 cm from its line, with occluders as thick as the armoured arm.
    {Item::Kunai, Anchor::Wrist, {-3.0f, 3.25f, 5.63f}, true, "on the left forearm"},
    // 2026-12-14 (the owner): "left side of the gourd on the waist as well, and we move the
    // other bomb down that low and one more left": the belt line from the right hip going left
    // is the gourd, the smoke bomb, then the sticky bomb, at the gourd's height, about 12 cm
    // apart round the front of the belt (was on the right chest, {19.2, -17.1, 6.2} Chest).
    {Item::Sticky, Anchor::Belt, {15.0f, -3.5f, -5.0f}, true, "on the belt, front right"},
    // The black powder bomb is not one of the game's quick-fire tools (see QuickFireAmmo):
    // on the map, not built, until its own throw is known (gadget_probe.txt).
    {Item::Powder, Anchor::Belt, {-15.0f, 0.0f, 6.0f}, false, "on the belt at the back"},
    // 2026-12-14 (the owner): from over the right shoulder ({-6.6, -12.9, 34.4} Chest, now the
    // back slot's, BackSlot.h) to the belt just left of the gourd, at its height.
    {Item::Smoke, Anchor::Belt, {12.0f, -14.5f, -5.0f}, true, "on the belt, left of the gourd"},
    {Item::Darts, Anchor::Wrist, {-8.0f, 0.0f, 0.0f}, false, "on the left forearm"},
    {Item::Chime, Anchor::Belt, {-13.0f, 11.0f, 4.0f}, false, "on the belt, back left"},
};

inline bool Throwable(Item item) {
    return item != Item::Gourd && item != Item::None;
}

// How near a hand must be to take a thing: the gourd a little further than the rest (bout
// 97: the right grip 14 cm from it, on the belt by the quiver's spot, took an arrow instead).
inline constexpr float kGourdExtraCm = 5.0f;
// The bombs on the belt beside the gourd (2026-12-14), about 12 cm apart: a reach of their own,
// two thirds of the base reach (8 cm of the default 12), so a hand at one is not within the next
// one's; a wider base (the missed press's twice) widens it alike.
inline constexpr float kBeltBombShare = 2.0f / 3.0f;
inline constexpr float kBeltBombReach = 12.0f * kBeltBombShare;  // at the default reach
inline bool OnBelt(Item item) { return item == Item::Gourd || item == Item::Smoke || item == Item::Sticky; }
// A place's reach from the base reach (torso_gadgets.txt's, or the grab system's gadget reach).
inline float PlaceReach(float base, Item item) {
    if (item == Item::Gourd) return base + kGourdExtraCm;
    if (item == Item::Smoke || item == Item::Sticky) return base * kBeltBombShare;
    return base;
}
struct Config;
float ItemReach(const Config& config, Item item);

// Whether the right hand at the belt is nearer the gourd than the quiver (cm, -1 not known):
// then the gourd goes first, and the quiver takes nothing (the owner, 2026-12-03: "nearest
// wins").
inline bool GourdFirst(float gourdCm, float quiverCm, float reach) {
    return gourdCm >= 0.0f && gourdCm <= reach + kGourdExtraCm &&
           (!(quiverCm >= 0.0f) || gourdCm < quiverCm);
}

// Which hand takes a thing (0 left, 1 right). The gourd either: the hand that holds it heals
// with its own trigger (the owner, 2026-12-03: "RG/RT or LG/LT"). The darts on the left
// forearm only the right. The rest either.
inline bool HandTakes(Item item, int side) {
    switch (item) {
        case Item::Darts: return side == 1;
        case Item::Kunai: return side == 1;  // on the left forearm
        case Item::None: return false;
        default: return true;
    }
}

// The game's quick-fire ammo (the tool RB throws, on its wheel): an enum of 31 kinds whose
// names are at .data +0x17BC980 ("Arrow", ... "ThrowingDagger" 18, "SmokeBomb" 19,
// "StickyBomb" 20, "FireBlade" 21, ...). The wheel holds 18 to 21 (+0x1140B98) and the
// game's own keys select them (+0x901686). -1: not a quick-fire tool. The black powder bomb
// (FireBombHero, 17) has no ability to unlock it as quick fire (+0x180B690), so the game
// never takes it there.
inline constexpr int kAmmoKunai = 18;
inline constexpr int kAmmoSmoke = 19;
inline constexpr int kAmmoSticky = 20;
inline constexpr int kAmmoFireBlade = 21;

inline int QuickFireAmmo(Item item) {
    switch (item) {
        case Item::Kunai: return kAmmoKunai;
        case Item::Smoke: return kAmmoSmoke;
        case Item::Sticky: return kAmmoSticky;
        default: return -1;
    }
}

// The craft item that counts a thing (InfiniteArrows.h KindName): 15 the kunai
// (AmmoThrowingDagger), 16 the smoke bomb, 17 the sticky bomb; -1 not counted there (the
// gourd's charges are the game's heal).
inline int CraftKind(Item item) {
    switch (item) {
        case Item::Kunai: return 15;
        case Item::Smoke: return 16;
        case Item::Sticky: return 17;
        default: return -1;
    }
}

// The owner (2026-12-05): "when Jin has 0 of a gadget, its model on his body must not render
// and must not be grabbable, until he gets more". None left (0) is not on him; a count not
// known (-1: not counted, or not read) is, as before.
inline bool OnHim(int count) { return count != 0; }

// What a new reading of a count is to the log (CountWatch).
enum class CountChange {
    None,    // the same
    First,   // the first reading
    Hidden,  // down to none: not shown, not taken
    Shown,   // up from none
    Other,   // more or fewer, still some
};

// The last reading of each thing's count, for the log's "gadgets: kunai 0, hidden".
class CountWatch {
public:
    CountChange Update(Item item, int count, int* was) {
        const int i = static_cast<int>(item);
        if (i < 0 || i >= kItems) {
            return CountChange::None;
        }
        *was = last_[i];
        if (seen_[i] && count == last_[i]) {
            return CountChange::None;
        }
        const bool first = !seen_[i];
        seen_[i] = true;
        last_[i] = count;
        if (first) {
            return CountChange::First;
        }
        if (OnHim(*was) != OnHim(count)) {
            return OnHim(count) ? CountChange::Shown : CountChange::Hidden;
        }
        return CountChange::Other;
    }

private:
    bool seen_[kItems] = {};
    int last_[kItems] = {};
};

inline const char* AmmoName(int ammo) {
    static const char* const kNames[31] = {
        "Arrow", "FireArrow", "FireArrowNoDamage", "PoisonArrow", "SpiritArrow",
        "OniArrowMortar", "OniArrowMortarFragment", "HwachaArrow", "MongolFlashBomb",
        "MongolGrenade", "FlashBomb", "FireBomb", "FireBombLethalShockwave",
        "FireBombNoDamage", "CannonProjectile", "ThrowingDaggerMongol", "ThrowingBottleMongol",
        "FireBombHero", "ThrowingDagger", "SmokeBomb", "StickyBomb", "FireBlade",
        "LegendsPickup", "Caltrop", "HealingGourd", "DirtThrow", "OniShieldMolotov",
        "WeakenBurst", "ThrowingDaggerSpirit", "ThrowingDaggerHeavy", "ThrowingDaggerFire"};
    if (ammo == -1) {
        return "none";
    }
    return ammo >= 0 && ammo < 31 ? kNames[ammo] : "?";
}

// Where the anchors are, in Jin's model space.
struct Body {
    float chest[3] = {};     // joint 10
    float hips[3] = {};      // joint 3
    float forward[3] = {1.0f, 0.0f, 0.0f};  // the chest's axes
    float left[3] = {0.0f, 1.0f, 0.0f};
    float up[3] = {0.0f, 0.0f, 1.0f};
    bool wristKnown = false;
    float wrist[3] = {};     // the left wrist
    float wristForward[3] = {1.0f, 0.0f, 0.0f};  // along the left hand's fingers
    // The left elbow as posed (joint 505): with it the forearm's own line, elbow to wrist,
    // is the wrist anchor's forward, so a thing on the forearm is held at both ends (the
    // owner, bout 108: "anchored on both ends").
    bool elbowKnown = false;
    float elbow[3] = {};
    // The back of the left hand (out of its palm): the forearm's own top, which turns with it.
    // With it a thing on the forearm rolls with the arm, locked to it (the owner, bout 109:
    // "lay flat, anchored completely to the arms"); without it his up is the top.
    bool wristUpKnown = false;
    float wristUp[3] = {0.0f, 0.0f, 1.0f};
    // The forearm's own top where things are worn on it, from the posed skeleton (ForearmTwist.h
    // WornBack: the skinned forearm joints' back, 9 cm up from the wrist): the skin and the sleeve
    // roll with it, by only their share of the hand's roll. When known it is the wrist anchor's up
    // instead of the back of the hand, so a thing on the forearm stays at one spot of the skin
    // however the wrist turns (fix/forearm-kunai-twist, the owner 2026-12-16: "it rotates around
    // my wrist BEFORE I pick it up - I have to guess where it's going to go").
    bool forearmTopKnown = false;
    float forearmTop[3] = {0.0f, 0.0f, 1.0f};
    // The view (his model space), when known: what is worn on the forearm stays on the side of it
    // that faces the eye (FaceTheEye). Only the gadgets' own body sets it (MeasureGadgets).
    bool eyeKnown = false;
    float eye[3] = {};
    // cm the belt's gadgets (OnBelt) sit above their kPlaces height over joint 3: the belt line
    // raised from his hip joint to the waist (BeltLift). Only those three: the hip quiver and the
    // rest keep their spots.
    float beltLift = 0.0f;
};

// Jin standing at rest, the player upright, as the pose thread logged it in bouts 98 to 100
// ("gadgets: places in Jin's model space", the same in each): the chest (joint 10) 6 cm
// forward of his root and 129 up, the hips (joint 3) 7 forward and 98 up, and the eye (the
// view's anchor) 15 forward and 169 up. The log had them 3 to 5 cm to his right, his idle
// sway; here they are centred so that left and right mirror, and the axes are his own.
// The game never uses it: the bow's and the quivers' spots (BowGrips.h) were moved from the
// eye onto the anchors with it, and the selftests measure the places on it.
inline constexpr float kRestEye[3] = {15.0f, 0.0f, 169.0f};

inline Body RestBody() {
    Body body;
    body.chest[0] = 6.0f;
    body.chest[2] = 129.0f;
    body.hips[0] = 7.0f;
    body.hips[2] = 98.0f;
    return body;
}

inline float Length(const float v[3]) {
    return std::sqrt(v[0] * v[0] + v[1] * v[1] + v[2] * v[2]);
}

inline float Distance(const float a[3], const float b[3]) {
    const float d[3] = {a[0] - b[0], a[1] - b[1], a[2] - b[2]};
    return Length(d);
}

// A press this near a gadget's place is meant for it, however fast the hand came (cm).
inline constexpr float kSureCm = 6.0f;

// How far round the left forearm the kunai lies, from the back of the hand toward his left
// (negative: toward his body), as its place in kPlaces: +30 deg (cos 0.866 up, sin 0.5 left).
// Bout 112's presses were at -60; bout 114 (the owner): "-pi/2 from the z axis of the center
// of the bone", a quarter turn round the forearm's line (elbow to wrist), to +30.
inline constexpr float kKunaiRoundCos = 0.8660254f;
inline constexpr float kKunaiRoundSin = 0.5f;

// The kunai stays within this much of the eye's side of the forearm, round its line (FaceTheEye).
// The owner, 2026-12-16 (bout 363): "Always stays behind the forearm." Riding the skin, the kunai
// goes where the skin goes, and with the left hand turned palm up (the log's twist -98 as the right
// hand hovered it; the frames: the fan of kunai sticking out from under both edges of the arm) the
// skin's top faces down and away: it lay under the arm, and the game's depth rightly hid it there.
// So it rides the skin within 45 deg of the eye's side and, past that, slides along the skin to
// stay at its edge: always on the forearm, always in view. The whole fan (its kunai spread 5 cm
// either way) then lies on the half of the arm that the eye sees, clear of its curve.
inline constexpr float kFaceEyeMostCos = 0.70710678f;  // 45 deg
inline constexpr float kFaceEyeMostSin = 0.70710678f;

// An elbow this near the wrist, or this far, is not his forearm (its 24 cm, NativeArms.h).
inline constexpr float kForearmLeast = 12.0f;
inline constexpr float kForearmMost = 40.0f;

// An anchor's frame in his model space: its point and its axes. A thing worn there is its
// child: it keeps its place and turn in this frame (the owner, 2026-12-03: "a child to an
// anchor that drives its movement").
struct Frame {
    float at[3] = {};
    float forward[3] = {1.0f, 0.0f, 0.0f};
    float left[3] = {0.0f, 1.0f, 0.0f};
    float up[3] = {0.0f, 0.0f, 1.0f};
};

// Turns a wrist anchor's frame round its forward (the forearm's line) as little as it can so that
// the kunai's way out from the line (kKunaiRound: its up and left) lies within kFaceEyeMost of the
// way to `eye`. Within it nothing turns, so the kunai rides the skin; the frame stays square.
// Returns the turn (radians, + right-handed about forward; 0 when none).
inline float FaceTheEye(const float eye[3], Frame* frame) {
    float e[3];
    for (int i = 0; i < 3; ++i) {
        e[i] = eye[i] - frame->at[i];
    }
    const float* f = frame->forward;
    const float along = e[0] * f[0] + e[1] * f[1] + e[2] * f[2];
    for (int i = 0; i < 3; ++i) {
        e[i] -= f[i] * along;
    }
    const float el = Length(e);
    if (!(el > 1.0e-3f) || !std::isfinite(el)) {
        return 0.0f;
    }
    float d[3];
    for (int i = 0; i < 3; ++i) {
        e[i] /= el;
        d[i] = kKunaiRoundCos * frame->up[i] + kKunaiRoundSin * frame->left[i];
    }
    // The kunai's angle from the eye's side, + right-handed about forward.
    float c[3];
    c[0] = e[1] * d[2] - e[2] * d[1];
    c[1] = e[2] * d[0] - e[0] * d[2];
    c[2] = e[0] * d[1] - e[1] * d[0];
    const float angle = std::atan2(c[0] * f[0] + c[1] * f[1] + c[2] * f[2],
                                   e[0] * d[0] + e[1] * d[1] + e[2] * d[2]);
    const float most = std::atan2(kFaceEyeMostSin, kFaceEyeMostCos);
    if (!(std::fabs(angle) > most)) {
        return 0.0f;
    }
    const float turn = (angle > 0.0f ? most : -most) - angle;
    const float cs = std::cos(turn), sn = std::sin(turn);
    // Rodrigues about the unit forward; up and left are across it.
    float* const axes[2] = {frame->up, frame->left};
    for (float* v : axes) {
        float x[3];
        x[0] = f[1] * v[2] - f[2] * v[1];
        x[1] = f[2] * v[0] - f[0] * v[2];
        x[2] = f[0] * v[1] - f[1] * v[0];
        for (int i = 0; i < 3; ++i) {
            v[i] = v[i] * cs + x[i] * sn;
        }
    }
    return turn;
}

inline bool AnchorFrame(const Body& body, Anchor anchor, Frame* out) {
    switch (anchor) {
        case Anchor::Chest:  // joint 10, along its own axes (it leans and twists with him)
            for (int i = 0; i < 3; ++i) {
                out->at[i] = body.chest[i];
                out->forward[i] = body.forward[i];
                out->left[i] = body.left[i];
                out->up[i] = body.up[i];
            }
            return true;
        case Anchor::Belt: {
            // The chest's heading, level: the belt turns with him but does not lean.
            float f[3] = {body.forward[0], body.forward[1], 0.0f};
            float size = Length(f);
            if (!(size > 0.2f)) {  // bent far over: the chest's up, level, points forward
                f[0] = body.up[0];
                f[1] = body.up[1];
                size = Length(f);
                if (!(size > 0.2f)) {
                    f[0] = 1.0f;
                    f[1] = 0.0f;
                    size = 1.0f;
                }
            }
            f[0] /= size;
            f[1] /= size;
            const float l[3] = {-f[1], f[0], 0.0f};
            for (int i = 0; i < 3; ++i) {
                out->at[i] = body.hips[i];
                out->forward[i] = f[i];
                out->left[i] = l[i];
                out->up[i] = i == 2 ? 1.0f : 0.0f;
            }
            return true;
        }
        case Anchor::Wrist: {
            if (!body.wristKnown) {
                return false;
            }
            // Along the forearm, elbow to wrist (along the fingers without the elbow); its up the
            // forearm's own top as posed (forearmTop), else the back of the hand, else as near his
            // up as can be.
            float f[3] = {body.wristForward[0], body.wristForward[1], body.wristForward[2]};
            if (body.elbowKnown) {
                const float arm[3] = {body.wrist[0] - body.elbow[0], body.wrist[1] - body.elbow[1],
                                      body.wrist[2] - body.elbow[2]};
                const float al = Length(arm);
                if (al > kForearmLeast && al < kForearmMost) {
                    for (int i = 0; i < 3; ++i) {
                        f[i] = arm[i];
                    }
                }
            }
            const float fl = Length(f);
            if (!(fl > 1.0e-3f)) {
                return false;
            }
            float u[3] = {0.0f, 0.0f, 1.0f};
            if (body.forearmTopKnown) {
                for (int i = 0; i < 3; ++i) {
                    u[i] = body.forearmTop[i];
                }
            } else if (body.wristUpKnown) {
                for (int i = 0; i < 3; ++i) {
                    u[i] = body.wristUp[i];
                }
            }
            for (int i = 0; i < 3; ++i) {
                f[i] /= fl;
            }
            const float along = u[0] * f[0] + u[1] * f[1] + u[2] * f[2];
            for (int i = 0; i < 3; ++i) {
                u[i] -= f[i] * along;
            }
            const float ul = Length(u);
            if (!(ul > 1.0e-3f)) {
                u[0] = 1.0f;
                u[1] = u[2] = 0.0f;
            } else {
                for (float& v : u) {
                    v /= ul;
                }
            }
            for (int i = 0; i < 3; ++i) {
                out->at[i] = body.wrist[i];
                out->forward[i] = f[i];
                out->up[i] = u[i];
            }
            out->left[0] = u[1] * f[2] - u[2] * f[1];
            out->left[1] = u[2] * f[0] - u[0] * f[2];
            out->left[2] = u[0] * f[1] - u[1] * f[0];
            if (body.eyeKnown) {
                FaceTheEye(body.eye, out);
            }
            return true;
        }
    }
    return false;
}

// A point that is a child of an anchor: `offset` cm forward, left and up in its frame, in
// his model space. False if the anchor is not known. Everything the grips take from his body
// is placed this way: the gadgets here, and the bow and the quivers (BowGrips.h).
inline bool AnchorPoint(const Body& body, Anchor anchor, const float offset[3], float out[3]) {
    Frame frame;
    if (!AnchorFrame(body, anchor, &frame)) {
        return false;
    }
    for (int i = 0; i < 3; ++i) {
        out[i] = frame.at[i] + offset[0] * frame.forward[i] + offset[1] * frame.left[i] +
                 offset[2] * frame.up[i];
    }
    return true;
}

// A place in Jin's model space. False if its anchor is not known.
inline bool PlacePoint(const Body& body, const Place& place, float out[3]) {
    if (place.anchor == Anchor::Belt && OnBelt(place.item) && body.beltLift != 0.0f) {
        const float lifted[3] = {place.offset[0], place.offset[1], place.offset[2] + body.beltLift};
        return AnchorPoint(body, place.anchor, lifted, out);
    }
    return AnchorPoint(body, place.anchor, place.offset, out);
}

// ---------------------------------------------------------------------------------------
// The belt line (fix/belt-height, the owner 2026-12-14: "The waist belt feels more like an
// ankle belt, can you raise it up?"). Joint 3 is his hip JOINT (the pelvis root, 98 cm up at
// rest, 0.58 of his 169 cm eye height): about where the thigh bones meet, not where a belt or an
// obi is worn. The gourd and the bombs hung 5 to 6 cm below it, at the top of his thighs. The
// hands are placed from the head (the controllers' offsets from the headset, 1:1 from his eye),
// so a real belt lies as far below Jin's eye as the player's waist lies below the player's own.
//
// The waist (the belt line, at the top of the hip bones) is about 0.60 of one's stature and the
// eye about 0.936 of it (Drillis and Contini's segment proportions, 1966; e.g. Winter,
// "Biomechanics and Motor Control of Human Movement", 4th ed., fig. 4.1: eye 0.936 H, hip joint
// 0.530 H): the belt line is 0.64 of the eye height above the floor, 0.36 of it below the eye.
// The places' heights in kPlaces stay as they were, now measured from the belt line: their order
// and spacing are the same, all lifted together.
inline constexpr float kBeltShareOfEye = 0.64f;
inline constexpr float kRestHipsUp = 98.0f;  // joint 3 over his root at rest (RestBody)
inline constexpr float kEyeLeast = 100.0f;   // a calibrated eye height outside these: not used
inline constexpr float kEyeMost = 230.0f;
inline constexpr float kStatureToEye = 0.936f;
inline constexpr float kLiftLeast = 0.0f;    // never below the hip joint's old places
inline constexpr float kLiftMost = 25.0f;
inline constexpr float kBeltUpMost = 30.0f;  // belt_up's range, either way (cm)

// How far below the eye the player's belt line is (cm), from their standing eye height above the
// floor (0 or out of range: Jin's own, kRestEye).
inline float BeltBelowEye(float playerEyeCm) {
    const float eye = playerEyeCm >= kEyeLeast && playerEyeCm <= kEyeMost ? playerEyeCm : kRestEye[2];
    return (1.0f - kBeltShareOfEye) * eye;
}

// The belt's lift over joint 3 (cm): Jin's eye-to-hips at rest less the player's eye-to-belt,
// within kLiftLeast..kLiftMost, then belt_up's fine-tuning on top (within +-kBeltUpMost).
// Jin's own (no calibration): 71 - 60.8 = 10.2; a 166 cm eye height: 11.2.
inline float BeltLift(float playerEyeCm, float beltUp) {
    float lift = (kRestEye[2] - kRestHipsUp) - BeltBelowEye(playerEyeCm);
    lift = lift < kLiftLeast ? kLiftLeast : (lift > kLiftMost ? kLiftMost : lift);
    if (std::isfinite(beltUp)) {
        lift += beltUp < -kBeltUpMost ? -kBeltUpMost : (beltUp > kBeltUpMost ? kBeltUpMost : beltUp);
    }
    return lift;
}

// "belt_up <cm>" anywhere in torso_gadgets.txt (after its numbers; a word ends them): the belt
// raised (or, negative, lowered) that much more. 0 when not there or not a number in range.
inline float ParseBeltUp(const char* text) {
    if (!text) return 0.0f;
    static constexpr char kWord[] = "belt_up";
    for (const char* p = text; *p; ++p) {
        bool match = true;
        for (int i = 0; kWord[i]; ++i) {
            if (p[i] != kWord[i]) {
                match = false;
                break;
            }
        }
        if (!match || (p > text && (std::isalnum(static_cast<unsigned char>(p[-1])) || p[-1] == '_'))) continue;
        const char* q = p + sizeof(kWord) - 1;
        if (*q != ' ' && *q != '\t' && *q != '=' && *q != ':') continue;
        while (*q == ' ' || *q == '\t' || *q == '=' || *q == ':') ++q;
        char* end = nullptr;
        const double v = std::strtod(q, &end);
        if (end == q || !std::isfinite(v) || v < -kBeltUpMost || v > kBeltUpMost) return 0.0f;
        return static_cast<float>(v);
    }
    return 0.0f;
}

// calibration.ini's standing eye height (AutoCalibrate.h RecordText): eye_height_cm, else
// height_from_span_cm (a stature) times kStatureToEye. 0 when neither.
inline float CalibratedEyeHeight(const char* ini) {
    if (!ini) return 0.0f;
    const auto value = [&](const char* key, float* out) {
        const size_t n = std::strlen(key);
        for (const char* p = ini; *p; ++p) {
            if ((p == ini || p[-1] == '\n' || p[-1] == '\r') && std::strncmp(p, key, n) == 0 && p[n] == '=') {
                char* end = nullptr;
                const double v = std::strtod(p + n + 1, &end);
                if (end == p + n + 1 || !std::isfinite(v)) return false;
                *out = static_cast<float>(v);
                return true;
            }
        }
        return false;
    };
    float v = 0.0f;
    if (value("eye_height_cm", &v) && v >= kEyeLeast && v <= kEyeMost) return v;
    if (value("height_from_span_cm", &v)) {
        v *= kStatureToEye;
        if (v >= kEyeLeast && v <= kEyeMost) return v;
    }
    return 0.0f;
}

// A worn thing's own place and turn (its +Z, X and Y; his model space), as a child of its
// anchor: the gourd upright with its net's loop out in front, away from the armour; the kunai
// pair flat on the chest strap, points down and a little to his right; a bomb upright.
struct Pose {
    float at[3] = {};
    float x[3] = {1.0f, 0.0f, 0.0f};
    float y[3] = {0.0f, 1.0f, 0.0f};
    float z[3] = {0.0f, 0.0f, 1.0f};
};

inline void Cross(const float a[3], const float b[3], float out[3]) {
    out[0] = a[1] * b[2] - a[2] * b[1];
    out[1] = a[2] * b[0] - a[0] * b[2];
    out[2] = a[0] * b[1] - a[1] * b[0];
}

inline bool Unit(float v[3]) {
    const float l = Length(v);
    if (!(l > 1.0e-4f) || !std::isfinite(l)) {
        return false;
    }
    for (int i = 0; i < 3; ++i) {
        v[i] /= l;
    }
    return true;
}

inline bool WornPose(Item item, const Frame& f, const float place[3], Pose* out) {
    float z[3], x[3], y[3];
    for (int i = 0; i < 3; ++i) {
        out->at[i] = place[i];
    }
    if (item == Item::Kunai) {
        // Along the left forearm, points toward the elbow, flat on it kKunaiRound round: the
        // pair's width (its X) along the forearm's surface there.
        for (int i = 0; i < 3; ++i) {
            z[i] = -f.forward[i];
            x[i] = -kKunaiRoundSin * f.up[i] + kKunaiRoundCos * f.left[i];
        }
        if (!Unit(z)) {
            return false;
        }
        const float along = x[0] * z[0] + x[1] * z[1] + x[2] * z[2];
        for (int i = 0; i < 3; ++i) {
            x[i] -= z[i] * along;
        }
        if (!Unit(x)) {
            return false;
        }
        Cross(z, x, y);
    } else if (item == Item::Gourd) {
        for (int i = 0; i < 3; ++i) {
            z[i] = f.up[i];
            y[i] = -f.forward[i];  // its loop is to its -Y: out in front
        }
        Cross(y, z, x);
    } else {
        for (int i = 0; i < 3; ++i) {
            z[i] = f.up[i];
            x[i] = f.forward[i];
        }
        Cross(z, x, y);
    }
    for (int i = 0; i < 3; ++i) {
        out->x[i] = x[i];
        out->y[i] = y[i];
        out->z[i] = z[i];
    }
    return std::isfinite(place[0]) && std::isfinite(place[1]) && std::isfinite(place[2]);
}

// A long thing is taken anywhere along it (bout 104: the hand closed on the kunai pair 13 to
// 15 cm from its place, on the blades hanging below the handles, and took nothing): the
// stretch of it a hand may close on, from `pose`, or false for a small thing (its place).
inline bool GrabStretch(Item item, const Pose& pose, float from[3], float to[3]) {
    if (item != Item::Kunai) {
        return false;
    }
    for (int i = 0; i < 3; ++i) {
        from[i] = pose.at[i] - 4.0f * pose.z[i];  // the top of the handles
        to[i] = pose.at[i] + 15.0f * pose.z[i];   // near the points
    }
    return true;
}

// How far `p` is from the segment `a` to `b`.
inline float DistanceToSegment(const float p[3], const float a[3], const float b[3]) {
    const float ab[3] = {b[0] - a[0], b[1] - a[1], b[2] - a[2]};
    const float ap[3] = {p[0] - a[0], p[1] - a[1], p[2] - a[2]};
    const float len2 = ab[0] * ab[0] + ab[1] * ab[1] + ab[2] * ab[2];
    float t = len2 > 1.0e-6f ? (ap[0] * ab[0] + ap[1] * ab[1] + ap[2] * ab[2]) / len2 : 0.0f;
    t = t < 0.0f ? 0.0f : (t > 1.0f ? 1.0f : t);
    const float d[3] = {ap[0] - ab[0] * t, ap[1] - ab[1] * t, ap[2] - ab[2] * t};
    return Length(d);
}

// Where a worn thing hangs from, above its place (cm along its anchor's up): it pivots there.
inline float HangAbove(Item item) {
    switch (item) {
        case Item::Gourd: return 8.0f;  // its cord at the belt
        case Item::Kunai: return 5.0f;  // the handles' ends, in the strap
        default: return 3.5f;           // the pouch's mouth
    }
}

// A worn thing gives a little to a hand that comes to it (the owner: "just slightly pivot to
// touch to a safe amount to reduce clipping"): it turns about where it hangs toward the hand,
// at most kPivotMost, never in toward his body, and eases there and back.
inline constexpr float kPivotReach = 14.0f;  // cm from its place: it starts to give
inline constexpr float kPivotMost = 0.24f;   // rad (14 degrees), with the hand on it
inline constexpr float kPivotSeconds = 0.12f;

class Pivot {
public:
    // `hands`: the grips (model space), `valid` which; `place` the thing's place. Returns the
    // turn now: about `axis` (unit) by the returned angle (rad), 0 for none.
    float Update(const Frame& f, const float place[3], const float hands[2][3],
                 const bool valid[2], float dt, float axis[3]) {
        // The nearest free hand, and how near.
        float want = 0.0f, toward[3] = {0.0f, 0.0f, 0.0f};
        float best = kPivotReach;
        for (int s = 0; s < 2; ++s) {
            if (!valid[s]) {
                continue;
            }
            const float d[3] = {hands[s][0] - place[0], hands[s][1] - place[1],
                                hands[s][2] - place[2]};
            const float dist = Length(d);
            if (!(dist < best)) {
                continue;
            }
            // Level, in its frame: along its up it does not swing; never in toward him.
            float t[3];
            const float up = d[0] * f.up[0] + d[1] * f.up[1] + d[2] * f.up[2];
            for (int i = 0; i < 3; ++i) {
                t[i] = d[i] - f.up[i] * up;
            }
            const float in = t[0] * f.forward[0] + t[1] * f.forward[1] + t[2] * f.forward[2];
            if (in < 0.0f) {
                for (int i = 0; i < 3; ++i) {
                    t[i] -= f.forward[i] * in;
                }
            }
            if (!Unit(t)) {
                continue;
            }
            best = dist;
            const float share = (kPivotReach - dist) / (kPivotReach - 3.0f);
            want = kPivotMost * (share < 0.0f ? 0.0f : (share > 1.0f ? 1.0f : share));
            for (int i = 0; i < 3; ++i) {
                toward[i] = t[i];
            }
        }
        const float ease = dt > 0.0f && dt < 0.5f ? 1.0f - std::exp(-dt / kPivotSeconds) : 1.0f;
        angle_ += (want - angle_) * ease;
        if (want > 0.0f) {
            for (int i = 0; i < 3; ++i) {
                way_[i] += (toward[i] - way_[i]) * ease;
            }
        }
        // Its bottom toward the hand: about down x toward.
        const float down[3] = {-f.up[0], -f.up[1], -f.up[2]};
        float w[3] = {way_[0], way_[1], way_[2]};
        if (!Unit(w)) {
            return 0.0f;
        }
        Cross(down, w, axis);
        if (!Unit(axis) || !(angle_ > 1.0e-3f)) {
            return 0.0f;
        }
        return angle_;
    }
    float angle() const { return angle_; }

private:
    float angle_ = 0.0f;
    float way_[3] = {1.0f, 0.0f, 0.0f};
};

// Turns `v` about `axis` (unit) by `angle` (rad).
inline void Turn(const float v[3], const float axis[3], float angle, float out[3]) {
    const float c = std::cos(angle), s = std::sin(angle);
    float k[3];
    Cross(axis, v, k);
    const float d = axis[0] * v[0] + axis[1] * v[1] + axis[2] * v[2];
    for (int i = 0; i < 3; ++i) {
        out[i] = v[i] * c + k[i] * s + axis[i] * d * (1.0f - c);
    }
}

// The pose turned about the point it hangs from.
inline void PivotPose(const Frame& f, Item item, const float axis[3], float angle, Pose* pose) {
    if (!(angle > 0.0f)) {
        return;
    }
    float hang[3], rel[3], turned[3];
    for (int i = 0; i < 3; ++i) {
        hang[i] = pose->at[i] + f.up[i] * HangAbove(item);
        rel[i] = pose->at[i] - hang[i];
    }
    Turn(rel, axis, angle, turned);
    for (int i = 0; i < 3; ++i) {
        pose->at[i] = hang[i] + turned[i];
    }
    float x[3], y[3], z[3];
    Turn(pose->x, axis, angle, x);
    Turn(pose->y, axis, angle, y);
    Turn(pose->z, axis, angle, z);
    for (int i = 0; i < 3; ++i) {
        pose->x[i] = x[i];
        pose->y[i] = y[i];
        pose->z[i] = z[i];
    }
}

// What the pose thread measured, read by the input thread.
struct Reaches {
    bool known = false;
    float distance[2][kItems] = {};  // cm from each hand's grip to each place, -1 not known
    bool busy[2] = {};               // the hand is in the sword's reach: the grip is its own
    // The sword goes first (SwordFirst): the hilt for the right hand, the scabbard for the
    // left, when the hand is within its grab reach or nearer it than any gadget.
    bool swordFirst[2] = {};
    // The hand has stayed within a gadget's reach long enough to take it (Settle), not just
    // passed by on its way to the hilt. True when not measured.
    bool settled[2] = {true, true};
};

// Bout 71: the right hand going for the hilt took the sticky and smoke bombs on its way.
// The sword's grab wins when the hand is within its reach (`swordReach`, cm) or nearer it
// than the nearest gadget. `swordCm` -1: the sword cannot be taken by that hand now.
// Bout 103: from the chest strap the hilt was always within its reach, so the kunai could
// never be taken: now the nearest wins when the gadget is within its own reach (the owner's
// "nearest wins"); a hand only passing by on its way to the hilt still takes nothing (Settle).
inline bool SwordFirst(float swordCm, float swordReach, float gadgetCm, float gadgetReach) {
    if (!(swordCm >= 0.0f)) {
        return false;
    }
    if (!(gadgetCm >= 0.0f)) {
        return true;
    }
    if (gadgetCm <= gadgetReach && gadgetCm < swordCm) {
        return false;  // the gadget is in reach and nearer
    }
    return swordCm <= swordReach || swordCm <= gadgetCm;
}

// How long a hand has been within a gadget's reach without a break: a take needs `ms` of
// it, so a hand passing by on its way elsewhere takes nothing.
class Settle {
public:
    bool Update(bool in, uint64_t now, uint64_t ms) {
        if (!in) {
            since_ = 0;
            return false;
        }
        if (since_ == 0) {
            since_ = now == 0 ? 1 : now;
        }
        return now >= since_ && now - since_ >= ms;
    }
    uint64_t For(uint64_t now) const { return since_ && now >= since_ ? now - since_ : 0; }

private:
    uint64_t since_ = 0;
};

inline void Unknown(Reaches* reach) {
    for (int side = 0; side < 2; ++side) {
        for (int i = 0; i < kItems; ++i) {
            reach->distance[side][i] = -1.0f;
        }
    }
}

// ---------------------------------------------------------------------------------------
// The settings.

enum class HealButton { Up = 0, Down = 1, Left = 2, Right = 3 };

inline const char* HealButtonName(HealButton button) {
    switch (button) {
        case HealButton::Up: return "D-pad up";
        case HealButton::Down: return "D-pad down";
        case HealButton::Left: return "D-pad left";
        case HealButton::Right: return "D-pad right";
    }
    return "?";
}

struct Config {
    bool on = false;
    float reach = 12.0f;        // cm from the hand's grip to a place (15 in bout 71 took
                                // the bombs from a hand on its way to the hilt)
    float throwSpeed = 1.2f;    // m/s the hand must move at to throw (at 1.8 nothing was
                                // thrown on 2026-12-02: the fastest let-go was 1.8)
    HealButton heal = HealButton::Down;  // the game's heal (bout 96: the pad's D-pad down
                                         // healed 70 twice; D-pad up from the gourd, nothing)
    float mouthRadius = 14.0f;  // cm from the mouth
    uint64_t pressMs = 90;      // how long RB is pressed for a throw
    uint64_t healMs = 150;      // how long the heal button is pressed
    uint64_t healGapMs = 1000;  // at least this between two heals (an RT press sooner heals
                                // nothing), so one press is one heal
    bool aim = true;            // the throw's launch along the hand (false: the game's aim)
    float keepDegrees = 12.0f;  // the game's own line is kept when the hand's is this close
    uint64_t selectMs = 150;    // RB waits at most this for the game to take the tool
    float leastSpeed = 1400.0f; // cm/s a thrown tool leaves at, at least (the game's own, or
                                // its throw's, when that is more)
    uint64_t settleMs = 120;    // ms a hand stays within reach before its grip takes one
    bool direct = true;         // a throw is made at the hand when the grip opens (false: the
                                // quick-fire tool, then RB and the game's throw animation)
};

inline float ItemReach(const Config& config, Item item) {
    return PlaceReach(config.reach, item);
}

// The belt's places claim their own room even when hidden (none on him, OnHim): a hand nearer a
// hidden bomb's place, within its reach, than to the place it would take, takes nothing there,
// so a reach for the empty smoke bomb's place never takes the gourd beside it. `distance` the
// hand's to each place shown (-1 none), `hidden` to each hidden one (-1 none); the shown places
// so claimed get -1. Returns how many were claimed.
inline int ClaimBelt(const Config& config, float distance[kItems], const float hidden[kItems]) {
    int claimed = 0;
    for (int i = 0; i < kItems; ++i) {
        if (!OnBelt(kPlaces[i].item) || !(distance[i] >= 0.0f)) continue;
        for (int j = 0; j < kItems; ++j) {
            if (j == i || !OnBelt(kPlaces[j].item) || !kPlaces[j].built || !(hidden[j] >= 0.0f)) continue;
            if (hidden[j] < distance[i] && hidden[j] <= ItemReach(config, kPlaces[j].item)) {
                distance[i] = -1.0f;
                ++claimed;
                break;
            }
        }
    }
    return claimed;
}

// torso_gadgets.txt, off when it is not there: "<reach cm> <throw m/s> <unused> <heal 0 up
// / 1 down / 2 left / 3 right> <mouth cm> <aim 0 the game's / 1 along the hand> <keep
// degrees> <least throw m/s> <settle ms> <direct 1 made at the hand / 0 the game's RB throw>",
// all optional. Out-of-range numbers keep the
// default. The 3rd number was the drink's seconds at the mouth (the heal by holding the
// gourd there, replaced by RT on 2026-12-03): it is read and ignored, so the numbers after
// it keep their places.
inline Config Parse(bool exists, const float* numbers, int count) {
    Config config;
    config.on = exists;
    if (count > 0 && numbers[0] >= 4.0f && numbers[0] <= 40.0f) {
        config.reach = numbers[0];
    }
    if (count > 1 && numbers[1] >= 0.5f && numbers[1] <= 8.0f) {
        config.throwSpeed = numbers[1];
    }
    if (count > 3 && numbers[3] >= 0.0f && numbers[3] <= 3.0f) {
        config.heal = static_cast<HealButton>(static_cast<int>(numbers[3]));
    }
    if (count > 4 && numbers[4] >= 5.0f && numbers[4] <= 40.0f) {
        config.mouthRadius = numbers[4];
    }
    if (count > 5 && (numbers[5] == 0.0f || numbers[5] == 1.0f)) {
        config.aim = numbers[5] == 1.0f;
    }
    if (count > 6 && numbers[6] >= 0.0f && numbers[6] <= 45.0f) {
        config.keepDegrees = numbers[6];
    }
    if (count > 7 && numbers[7] >= 3.0f && numbers[7] <= 40.0f) {
        config.leastSpeed = numbers[7] * 100.0f;
    }
    if (count > 8 && numbers[8] >= 0.0f && numbers[8] <= 600.0f) {
        config.settleMs = static_cast<uint64_t>(numbers[8]);
    }
    if (count > 9 && (numbers[9] == 0.0f || numbers[9] == 1.0f)) {
        config.direct = numbers[9] == 1.0f;
    }
    return config;
}

// ---------------------------------------------------------------------------------------
// The room: the mouth, from the head.

// `v` turned by the unit quaternion `q` (x, y, z, w).
inline void Rotate(const float q[4], const float v[3], float out[3]) {
    const float x = q[0], y = q[1], z = q[2], w = q[3];
    const float t[3] = {2.0f * (y * v[2] - z * v[1]), 2.0f * (z * v[0] - x * v[2]),
                        2.0f * (x * v[1] - y * v[0])};
    out[0] = v[0] + w * t[0] + (y * t[2] - z * t[1]);
    out[1] = v[1] + w * t[1] + (z * t[0] - x * t[2]);
    out[2] = v[2] + w * t[2] + (x * t[1] - y * t[0]);
}

// The mouth from the head's pose (between the eyes, OpenXR: -Z forward, +Y up): 9 cm down
// and 7 cm forward, where a hand holding a gourd to the lips is.
inline constexpr float kMouth[3] = {0.0f, -0.09f, -0.07f};

inline void MouthPoint(const float head[3], const float q[4], float out[3]) {
    float turned[3];
    Rotate(q, kMouth, turned);
    for (int i = 0; i < 3; ++i) {
        out[i] = head[i] + turned[i];
    }
}

// The gourd stays at the mouth until this much past the mouth's radius (cm), so a hand
// held at its edge does not come and go.
inline constexpr float kMouthLeave = 3.0f;

// The player's RT (0 to 1) for the heal: a press from kRtPress, let go below kRtLetGo, so a
// trigger wavering at one point is one press. RT that was held back from the game at the
// mouth stays held back until it is below kRtFree (fully let go), so taking the gourd away
// with the trigger still down sends the game no press.
inline constexpr float kRtPress = 0.6f;
inline constexpr float kRtLetGo = 0.3f;
inline constexpr float kRtFree = 0.05f;

// How a throw's line lies against where the head looks: degrees to the right of it
// (level), and up.
inline void ThrowAngles(const float dir[3], const float viewForward[3], float* right,
                        float* up) {
    const float level = std::sqrt(dir[0] * dir[0] + dir[2] * dir[2]);
    *up = std::atan2(dir[1], level) * 57.2957795f;
    const float throwYaw = std::atan2(dir[0], -dir[2]);
    const float viewYaw = std::atan2(viewForward[0], -viewForward[2]);
    float d = (throwYaw - viewYaw) * 57.2957795f;
    while (d > 180.0f) d -= 360.0f;
    while (d < -180.0f) d += 360.0f;
    *right = d;
}

// The hand's speed: the fastest in the last 0.12 s, from samples 40 ms or more apart, as
// a throw is often slowing at the moment of letting go.
class Motion {
public:
    static constexpr int kSamples = 24;
    static constexpr uint64_t kSpan = 40;    // ms over which a speed is measured
    static constexpr uint64_t kWindow = 200; // ms in which the fastest counts (the let-go
                                             // often comes well after the fastest part)

    void Reset() { count_ = 0; }

    void Add(const float position[3], uint64_t now) {
        const int at = (start_ + count_) % kSamples;
        if (count_ == kSamples) {
            start_ = (start_ + 1) % kSamples;
        } else {
            ++count_;
        }
        for (int i = 0; i < 3; ++i) {
            p_[at][i] = position[i];
            v_[at][i] = 0.0f;
        }
        t_[at] = now;
        speed_[at] = 0.0f;
        // The speed now: from the newest sample at least kSpan old (none if the hand was
        // lost for a while: that is not a throw).
        for (int k = count_ - 2; k >= 0; --k) {
            const int j = (start_ + k) % kSamples;
            const uint64_t dt = now - t_[j];
            if (dt >= kSpan) {
                if (dt <= 4 * kSpan) {
                    for (int i = 0; i < 3; ++i) {
                        v_[at][i] = (position[i] - p_[j][i]) * 1000.0f / static_cast<float>(dt);
                    }
                    speed_[at] = Length(v_[at]);
                }
                break;
            }
        }
    }

    // The fastest in the window before `now` (`window` ms, kWindow by default), and its
    // direction; 0 if none.
    float Peak(uint64_t now, float dir[3], uint64_t window = kWindow) const {
        float best = 0.0f;
        dir[0] = dir[1] = dir[2] = 0.0f;
        for (int k = 0; k < count_; ++k) {
            const int j = (start_ + k) % kSamples;
            if (now >= t_[j] && now - t_[j] <= window && speed_[j] > best) {
                best = speed_[j];
                for (int i = 0; i < 3; ++i) {
                    dir[i] = v_[j][i] / best;
                }
            }
        }
        return best;
    }

private:
    float p_[kSamples][3] = {};
    float v_[kSamples][3] = {};
    float speed_[kSamples] = {};
    uint64_t t_[kSamples] = {};
    int start_ = 0;
    int count_ = 0;
};

// ---------------------------------------------------------------------------------------
// The aim: the launch of the thrown thing, in game space (cm/s, Z up).

enum class Aim {
    Hand,      // turned along the hand, at the throw's speed (ThrowSpeed)
    Kept,      // the hand's line is within `keepDegrees` of the game's (its target): kept
    Unusable,  // no game speed, or no hand line: left alone
};

inline const char* AimName(Aim aim) {
    switch (aim) {
        case Aim::Hand: return "turned along the hand";
        case Aim::Kept: return "the game's kept (the hand's line is close to it)";
        case Aim::Unusable: return "left alone (no usable line)";
    }
    return "?";
}

// The degrees between two lines (0 if either is nothing).
inline float DegreesBetween(const float a[3], const float b[3]) {
    const float la = Length(a), lb = Length(b);
    if (!(la > 1e-6f) || !(lb > 1e-6f)) {
        return 0.0f;
    }
    float c = (a[0] * b[0] + a[1] * b[1] + a[2] * b[2]) / (la * lb);
    c = c > 1.0f ? 1.0f : (c < -1.0f ? -1.0f : c);
    return std::acos(c) * 57.2957795f;
}

// `game` is the launch velocity the game chose, `hand` the hand's line (game space, any
// length). `out` is what to launch with: the game's speed along the hand, or the game's own.
// The speed (cm/s) a thrown tool leaves at: the game's own launch, its throw's speed (the
// ammo's +0x780) or `least`, whichever is most. Bout 68: the sticky bomb went off at the
// game's 980 cm/s untargeted and was seen to float.
inline float ThrowSpeed(float game, float throwSpeed, float least) {
    float speed = std::isfinite(least) && least > 0.0f ? least : 1400.0f;
    if (std::isfinite(game) && game > speed && game < 1.0e5f) {
        speed = game;
    }
    if (std::isfinite(throwSpeed) && throwSpeed > speed && throwSpeed < 1.0e5f) {
        speed = throwSpeed;
    }
    return speed;
}

// The launch velocity of a thrown tool: along the hand's line at `speed`, or along the
// game's own (its target) when the hand's is within `keepDegrees` of it. Without a line from
// the game (none, or straight down: untargeted), the hand's. Nothing usable: the game's.
inline Aim AimThrow(const float game[3], const float hand[3], float keepDegrees, float speed,
                    float out[3], float* apart = nullptr) {
    for (int i = 0; i < 3; ++i) {
        out[i] = game[i];
    }
    const float gameSpeed = Length(game);
    const float size = Length(hand);
    if (apart) {
        *apart = DegreesBetween(game, hand);
    }
    if (!(size > 1e-6f) || !std::isfinite(size) || !(speed > 1.0f) || !(speed < 1.0e5f)) {
        return Aim::Unusable;
    }
    const bool gameLine = gameSpeed > 1.0f && gameSpeed < 1.0e6f;
    if (gameLine && DegreesBetween(game, hand) <= keepDegrees) {
        for (int i = 0; i < 3; ++i) {
            out[i] = game[i] / gameSpeed * speed;
        }
        return Aim::Kept;
    }
    for (int i = 0; i < 3; ++i) {
        out[i] = hand[i] / size * speed;
    }
    return Aim::Hand;
}

// A line of the player's room (OpenXR stage: +X right, +Y up, -Z forward) in the game's
// world, `turn` radians about +Z (the stage's heading there, as the arms use it).
inline void RoomToGame(const float room[3], float turn, float out[3]) {
    const float x = -room[2], y = -room[0], z = room[1];
    const float c = std::cos(turn), s = std::sin(turn);
    out[0] = c * x - s * y;
    out[1] = s * x + c * y;
    out[2] = z;
}

// Where a thrown thing first comes down to the height `groundZ` (game space, cm, Z up): from
// `start` (cm) at `velocity` (cm/s), pulled down by `gravityZ` (cm/s per second, below 0),
// with no drag and no bounce. A bomb that sets off at its first touch sets off there, and
// the game puts its trigger effect (the smoke bomb's smoke) where the bomb is when it sets
// off (RE-NOTES.md "Where a bomb sets off"). False when it does not come down to that height
// within `most` seconds: no pull down, thrown from below it and never reaching it, or not
// finite. `seconds` (may be null) is when.
inline bool LandingPoint(const float start[3], const float velocity[3], float gravityZ,
                         float groundZ, float most, float out[3], float* seconds = nullptr) {
    for (int i = 0; i < 3; ++i) {
        if (!std::isfinite(start[i]) || !std::isfinite(velocity[i])) {
            return false;
        }
    }
    if (!std::isfinite(gravityZ) || !(gravityZ < -1.0f) || !std::isfinite(groundZ) ||
        !(most > 0.0f)) {
        return false;
    }
    // z(t) = start.z + vz t + g t^2 / 2 = groundZ: the later root is the way down.
    const double g = gravityZ;
    const double vz = velocity[2];
    const double above = static_cast<double>(start[2]) - groundZ;
    const double disc = vz * vz - 2.0 * g * above;
    if (disc < 0.0) {
        return false;
    }
    const double t = (-vz - std::sqrt(disc)) / g;
    if (!(t >= 0.0) || t > most) {
        return false;
    }
    out[0] = static_cast<float>(start[0] + velocity[0] * t);
    out[1] = static_cast<float>(start[1] + velocity[1] * t);
    out[2] = groundZ;
    if (seconds) {
        *seconds = static_cast<float>(t);
    }
    return true;
}

// The game's saved quick-fire choice around the mod's throws. A throw writes the thrown
// tool there before RB (the game throws what it holds), and it stayed after the throw. The
// right grip that takes nothing is plain RB for the game, so each such press threw that
// tool again: in bout 103 the smoke bomb, left as the choice, fell at Jin's feet nine times
// in 30 s, straight down where the game drops it, and that was the smoke seen at Jin. Now
// the player's own choice (as it was before the mod's first write) is put back once the
// throw's launch has been found and has had `kAfterLaunchMs` to finish, or `kAfterMs` after
// the last write when no launch is found. If the choice has changed in the meantime (the
// player picked another tool on the game's wheel), it is left as it is. Pure logic:
// PlayGadgets reads and writes the game.
class ChoiceKeeper {
public:
    static constexpr uint64_t kAfterLaunchMs = 300;
    static constexpr uint64_t kAfterMs = 2500;

    enum class Step {
        None,     // nothing to do now
        PutBack,  // write `putBack` as the game's choice
        Theirs,   // the choice changed since the mod's write: left alone, nothing to put back
    };

    // The mod is about to write `want` (0 to 30) over the game's choice `was` (-2 not known).
    // The first write after a put back (or ever) remembers the player's own.
    void Asked(int was, int want, uint64_t now) {
        if (want < 0 || want > 30) {
            return;
        }
        if (!active_) {
            own_ = was;
            active_ = was >= 0 && was <= 30;  // nothing to put back when it is not known
        }
        mine_ = want;
        since_ = now;
        launchedAt_ = 0;
    }

    // RB went down for the throw (a write came first): the wait starts again.
    void Pressed(uint64_t now) {
        since_ = now;
        launchedAt_ = 0;
    }

    // The launch of the throw last pressed for was found (in the game's launch hook).
    void Launched(uint64_t now) {
        if (active_ && launchedAt_ == 0) {
            launchedAt_ = now;
        }
    }

    // Each update. `busy`: a throw is queued, waits for its tool, or RB is down. `choice`: the
    // game's choice now (-2 not known).
    Step Update(bool busy, int choice, uint64_t now, int* putBack) {
        *putBack = -1;
        if (!active_ || busy) {
            return Step::None;
        }
        if (choice == -2) {
            return Step::None;  // not readable now (a loading screen): try again later
        }
        const bool launched = launchedAt_ != 0 && now >= launchedAt_ + kAfterLaunchMs;
        const bool late = now >= since_ + kAfterMs;
        if (!launched && !late) {
            return Step::None;
        }
        active_ = false;
        if (choice != mine_) {
            return Step::Theirs;
        }
        if (own_ == mine_) {
            return Step::None;  // the player's own was this tool: nothing to change
        }
        *putBack = own_;
        return Step::PutBack;
    }

    bool active() const { return active_; }
    int own() const { return own_; }
    int mine() const { return mine_; }

private:
    bool active_ = false;
    int own_ = -1;
    int mine_ = -1;
    uint64_t since_ = 0;
    uint64_t launchedAt_ = 0;
};

// ---------------------------------------------------------------------------------------
// The hands.

enum class Event {
    None,
    Near,       // the hand came within reach of a place (grip not held)
    Took,       // the grip took the thing
    Dry,        // the grip at a place whose thing cannot be paid for (Input::unpaid): nothing is
                // taken. A place with none left is not there at all (OnHim, 2026-12-05)
    AtMouth,    // the gourd came to the mouth
    LeftMouth,  // and went away
    Drank,      // RT pressed with the gourd at the mouth: the heal (or too soon after the last)
    Thrown,     // let go fast: made at the hand (HandOutput::direct), or its tool selected and
                // RB pressed for the game's throw
    PutBack,    // let go slowly, or a gourd already drunk (never a kunai: it drops)
    Dropped,    // a kunai let go slowly (KunaiArc.h Decide): it falls to the ground below the
                // hand, to be picked up again (the owner, 2026-12-15)
    Missed,     // the grip pressed near a place (within twice the reach) took nothing
};

// Why a press near a place took nothing (with Event::Missed).
enum class Miss {
    None,
    Far,        // out of reach (HandOutput::distance says how far)
    Sword,      // the hand holds the scabbard or the handle, or is in the sword's reach
    Bow,        // the bow is held: both grips are its own
    BowPlace,   // the hand is in reach of the bow on his back (left) or the quiver (right)
    Holding,    // the hand already holds something, or its grip took one
    SwordFirst, // the hilt (right) or the scabbard (left) is within reach or nearer
    Passing,    // the hand was not within reach long enough (Config::settleMs)
    OtherHand,  // the place in reach is the other hand's (HandTakes: the gourd is LG's); the
                // grip is held back from the game until let go, as for a take
};

inline const char* MissName(Miss miss) {
    switch (miss) {
        case Miss::None: return "none";
        case Miss::Far: return "out of reach";
        case Miss::Sword: return "the sword has that hand";
        case Miss::Bow: return "the bow is held";
        case Miss::BowPlace: return "the hand is at the bow or the quiver, which come first";
        case Miss::Holding: return "the hand already holds one";
        case Miss::SwordFirst: return "the sword goes first (the hilt or the scabbard is in reach or nearer)";
        case Miss::Passing: return "the hand only passed by (not long enough in reach)";
        case Miss::OtherHand: return "it is taken with the other hand";
    }
    return "?";
}

inline const char* EventName(Event event) {
    switch (event) {
        case Event::None: return "none";
        case Event::Near: return "near";
        case Event::Took: return "took";
        case Event::Dry: return "dry";
        case Event::AtMouth: return "at the mouth";
        case Event::LeftMouth: return "left the mouth";
        case Event::Drank: return "drank";
        case Event::Thrown: return "thrown";
        case Event::PutBack: return "put back";
        case Event::Dropped: return "dropped";
        case Event::Missed: return "missed";
    }
    return "?";
}

struct HandInput {
    bool grip = false;        // the player's own grip
    bool tracked = false;
    float position[3] = {};   // metres, the room
};

struct Input {
    HandInput hand[2];
    Reaches reach;            // fresh, or `known` false
    bool bowHeld = false;     // the bow is in the left hand: both grips are its own
    bool bowPlace[2] = {};    // the hand is in reach of the bow (left) or the quiver (right)
    bool mouthKnown = false;
    float mouth[3] = {};      // metres, the room
    float trigger[2] = {};    // the player's own triggers, 0 to 1: LT (0) and RT (1)
    bool bowTrigger[2] = {};  // the bow has that trigger now (LT: the bow is held; RT: held,
                              // drawn or up with LT): it comes first, and the gourd neither
                              // heals with it nor holds it back
    float viewForward[3] = {0.0f, 0.0f, -1.0f};
    int count[kItems] = {-1, -1, -1, -1, -1, -1, -1};  // how many he has, -1 not known
    bool unpaid[kItems] = {};  // too little Ki for one (GadgetKi.h): there, but not taken. Not
                               // the gourd: it is refused at the mouth
    int quickFire = -2;       // the game's selected tool now (QuickFireAmmo), -2 not known
    bool direct = false;      // the direct throw can be made now (SmokeAtPointGame ThrowReady)
    uint64_t now = 0;         // ms
};

struct HandOutput {
    Event event = Event::None;
    Item item = Item::None;   // what the event is about
    Item held = Item::None;   // what the hand holds after this update
    bool take = false;        // the grip does not reach the game
    float distance = -1.0f;   // with Near, Took, Dry: cm to the place
    float speed = 0.0f;       // with Thrown, PutBack, Dropped: m/s (the fastest just before)
    bool tracked = true;      // with Thrown, Dropped: the hand was tracked as it let go (else
                              // its speed and line are the last tracked ones)
    float right = 0.0f;       // with Thrown: degrees right of the view, and up
    float up = 0.0f;
    float dir[3] = {};        // with Thrown: the hand's line in the room (a unit vector)
    bool direct = false;      // with Thrown: made at the hand on the game's next frame, no RB
    float mouth = -1.0f;      // cm from the mouth, while the gourd is held
    bool pressed = false;     // with Drank: the heal was pressed (false: too soon)
    uint64_t sinceHeal = 0;   // with Drank: ms since the last heal press
    Miss miss = Miss::None;   // with Missed: why
};

// The marker to show (MarkerFor): a built place a free hand is near, or what a hand holds.
struct Marker {
    Item item = Item::None;   // None: nothing to show
    int side = -1;            // the hand it is for
    bool held = false;        // in that hand (show it at the hand), not at its place
    float strength = 0.0f;    // 1 in reach, less on the way to it
};

// A free hand within `show` cm of a built place shows that place (the nearest of all):
// strong in reach, faint on the way. A hand that holds a thing shows it in that hand,
// which comes first.
inline Marker MarkerFor(const Reaches& reach, const Item held[2], float reachCm, float show) {
    Marker marker;
    for (int side = 0; side < 2; ++side) {
        if (held[side] != Item::None) {
            marker.item = held[side];
            marker.side = side;
            marker.held = true;
            marker.strength = 0.8f;
            return marker;
        }
    }
    if (!reach.known) {
        return marker;
    }
    float best = -1.0f;
    for (int side = 0; side < 2; ++side) {
        if (reach.busy[side] || reach.swordFirst[side]) {
            continue;
        }
        for (int i = 0; i < kItems; ++i) {
            const float d = reach.distance[side][i];
            if (kPlaces[i].built && HandTakes(kPlaces[i].item, side) && d >= 0.0f &&
                d <= show && (best < 0.0f || d < best)) {
                best = d;
                marker.item = kPlaces[i].item;
                marker.side = side;
            }
        }
    }
    if (marker.item != Item::None) {
        marker.strength = best <= reachCm ? 1.0f : 0.35f;
    }
    return marker;
}

// How a throw's RB came to be pressed, in the update it went down.
enum class Press {
    None,
    AtOnce,    // nothing to select (the game's tool not known, or not a quick-fire tool)
    Selected,  // the game took the tool
    TimedOut,  // it did not within Config::selectMs: pressed anyway
};

inline const char* PressName(Press press) {
    switch (press) {
        case Press::None: return "none";
        case Press::AtOnce: return "at once";
        case Press::Selected: return "the game took the tool";
        case Press::TimedOut: return "the game did NOT take the tool in time";
    }
    return "?";
}

struct Output {
    HandOutput hand[2];
    bool rb = false;          // the game's RB, for a throw
    bool heal = false;        // the heal button (Config::heal)
    bool keepTrigger[2] = {};  // that trigger (LT, RT) does not reach the game: its hand's
                               // gourd is at the mouth, or it was held back there and is not
                               // let go yet
    bool triggerHeldBack[2] = {};  // with keepTrigger: it is down, and kept from the game
    int select = -1;          // the tool the game should take now (QuickFireAmmo), -1 none
    Press press = Press::None;  // RB went down in this update
    int pressAmmo = -1;       // with `press`: its tool
    uint64_t waited = 0;      // with `press`: ms it waited for the tool
};

class Gadgets {
public:
    Output Update(const Config& config, const Input& in) {
        Output out;
        // A short tracking loss keeps the hand's history (a fast throw often loses it right at
        // the let-go: the kunai then went back on the forearm unthrown, a dud); a long one
        // forgets it.
        for (int side = 0; side < 2; ++side) {
            if (in.hand[side].tracked) {
                motion_[side].Add(in.hand[side].position, in.now);
                lastTracked_[side] = in.now;
            } else if (in.now - lastTracked_[side] > kKeepUntrackedMs) {
                motion_[side].Reset();
            }
        }
        // Each hand's trigger (LT, RT): one press, one edge.
        for (int side = 0; side < 2; ++side) {
            const bool was = trigDown_[side];
            trigDown_[side] = in.trigger[side] >= (was ? kRtLetGo : kRtPress);
            trigPressed_[side] = trigDown_[side] && !was;
        }
        for (int side = 0; side < 2; ++side) {
            UpdateHand(config, in, side, &out.hand[side]);
        }
        // A hand's trigger is its gourd's while the gourd is at the mouth: kept from the game
        // there (no attack, aim or draw), and once kept while touched it stays kept until
        // fully let go. The bow, when it has that trigger, comes first.
        for (int side = 0; side < 2; ++side) {
            if (in.bowTrigger[side] || !(in.trigger[side] > kRtFree)) {
                kept_[side] = false;
            } else if (atMouth_[side]) {
                kept_[side] = true;
            }
            out.keepTrigger[side] = !in.bowTrigger[side] && (atMouth_[side] || kept_[side]);
            out.triggerHeldBack[side] = out.keepTrigger[side] && trigDown_[side];
        }
        // RB for the throws: one at a time, the next after a gap. Each first waits for the
        // game to take its tool (in.quickFire), when that is known.
        if (!waiting_ && in.now >= rbUntil_ + kGap && queued_ > 0) {
            waiting_ = true;
            waitAmmo_ = queue_[0];
            waitSince_ = in.now;
            for (int i = 1; i < queued_; ++i) {
                queue_[i - 1] = queue_[i];
            }
            --queued_;
        }
        if (waiting_) {
            Press press = Press::None;
            if (waitAmmo_ < 0 || in.quickFire == -2) {
                press = Press::AtOnce;
            } else if (in.quickFire == waitAmmo_) {
                press = Press::Selected;
            } else if (in.now - waitSince_ >= config.selectMs) {
                press = Press::TimedOut;
            } else {
                out.select = waitAmmo_;
            }
            if (press != Press::None) {
                waiting_ = false;
                rbUntil_ = in.now + config.pressMs;
                out.press = press;
                out.pressAmmo = waitAmmo_;
                out.waited = in.now - waitSince_;
            }
        }
        out.rb = in.now < rbUntil_;
        out.heal = in.now < healUntil_;
        return out;
    }

    Item held(int side) const { return held_[side]; }
    bool taken(int side) const { return taken_[side]; }  // the grip took one (or found it dry)

    // A direct throw the game made nothing for (its template not loaded, a fault): thrown the
    // old way after all, its tool and then RB, so the let-go still throws.
    void Fallback(int ammo) { RequestRB(ammo); }

    // A kunai's throw counts the hand's fastest over this long before the let-go (the grip often
    // opens well after the fastest part of a throw: at kWindow's 200 ms such a throw was put
    // back, a dud).
    static constexpr uint64_t kKunaiWindow = 350;
    // How long a lost hand keeps its history (Update).
    static constexpr uint64_t kKeepUntrackedMs = 300;

private:
    static constexpr uint64_t kGap = 60;  // ms between two presses of RB

    // The nearest built place in reach of a hand that it takes (HandTakes; with `anyHand`,
    // also the other hand's), or None. A thing he has none of is not there (OnHim).
    static Item Nearest(const Config& config, const Input& in, int side, float* cm,
                        bool anyHand = false) {
        const Reaches& reach = in.reach;
        Item best = Item::None;
        *cm = -1.0f;
        if (!reach.known) {
            return best;
        }
        for (int i = 0; i < kItems; ++i) {
            const float d = reach.distance[side][i];
            if (kPlaces[i].built && OnHim(in.count[i]) &&
                (anyHand || HandTakes(kPlaces[i].item, side)) &&
                d >= 0.0f && d <= ItemReach(config, kPlaces[i].item) && (*cm < 0.0f || d < *cm)) {
                best = kPlaces[i].item;
                *cm = d;
            }
        }
        return best;
    }

    // A throw of `ammo` (QuickFireAmmo, -1 none): its tool, then RB (in Update).
    void RequestRB(int ammo) {
        if (queued_ < kQueue) {
            queue_[queued_++] = ammo;
        }
    }

    void UpdateHand(const Config& config, const Input& in, int side, HandOutput* out) {
        const bool grip = in.hand[side].grip;
        const bool pressed = grip && !was_[side];
        const bool released = !grip && was_[side];
        was_[side] = grip;
        // Bout 122 (the owner, of the smoke bomb over his shoulder: "make it easier"): pressed
        // 2 and 3 cm from it, a hand that came fast was taken for one passing by. That close
        // (kSureCm), a press is meant for it, settled or not.
        float sureCm = -1.0f;
        const bool sure = Nearest(config, in, side, &sureCm) != Item::None &&
                          sureCm >= 0.0f && sureCm <= kSureCm;
        const bool settled = in.reach.settled[side] || sure;
        const bool busy = in.bowHeld || in.reach.busy[side] || in.bowPlace[side] ||
                          in.reach.swordFirst[side] || !settled;

        if (pressed) {
            // A press near a place (twice the reach) that takes nothing: why, for the log.
            float nearCm = -1.0f;
            Config wide = config;
            wide.reach = 2.0f * config.reach;
            Item nearItem = Nearest(wide, in, side, &nearCm);
            float cm = -1.0f;
            const Item inReach = Nearest(config, in, side, &cm);
            // Nothing of this hand's in reach, but the other hand's is (RG at the gourd).
            float otherCm = -1.0f;
            const Item other = inReach == Item::None
                                   ? Nearest(config, in, side, &otherCm, true)
                                   : Item::None;
            Miss miss = Miss::None;
            if (held_[side] != Item::None || taken_[side]) {
                miss = Miss::Holding;
            } else if (in.bowHeld) {
                miss = Miss::Bow;
            } else if (in.reach.busy[side]) {
                miss = Miss::Sword;
            } else if (in.reach.swordFirst[side]) {
                miss = Miss::SwordFirst;
            } else if (in.bowPlace[side]) {
                miss = Miss::BowPlace;
            } else if (inReach == Item::None && other == Item::None) {
                miss = Miss::Far;
            } else if (!settled) {
                miss = Miss::Passing;
            } else if (inReach == Item::None) {
                miss = Miss::OtherHand;
            }
            if (other != Item::None && (nearItem == Item::None || miss == Miss::OtherHand)) {
                nearItem = other;
                nearCm = otherCm;
            }
            if (nearItem != Item::None && miss != Miss::None) {
                out->event = Event::Missed;
                out->item = nearItem;
                out->distance = nearCm;
                out->miss = miss;
                // Bout 112 (the owner): a grip near a gadget that took nothing went to the game
                // as RB, its quick-fire, and it threw the selected kunai: "a different capsule
                // that makes me throw kunai ... we need the physical one, not that action
                // collider". Meant for the gadget, it never reaches the game (the sword's and
                // the bow's grips still do).
                swallow_[side] = miss == Miss::Far || miss == Miss::Passing ||
                                 miss == Miss::OtherHand || miss == Miss::Holding;
            }
        }
        if (pressed && held_[side] == Item::None && !taken_[side] && !busy) {
            float cm = -1.0f;
            const Item item = Nearest(config, in, side, &cm);
            if (item != Item::None) {
                taken_[side] = true;
                out->distance = cm;
                out->item = item;
                atMouth_[side] = false;
                if (in.unpaid[static_cast<int>(item)]) {
                    out->event = Event::Dry;  // the hand stays empty; the grip is still not the game's
                } else {
                    held_[side] = item;
                    out->event = Event::Took;
                }
            } else if (Nearest(config, in, side, &cm, true) != Item::None) {
                // The other hand's place (RG at the gourd): nothing is taken, but the press is
                // held back from the game until let go, as a take's would be (Miss::OtherHand
                // above), so reaching for the gourd with the wrong hand sends no RB.
                taken_[side] = true;
            }
        }

        if (released && taken_[side]) {
            taken_[side] = false;
            const Item item = held_[side];
            held_[side] = Item::None;
            atMouth_[side] = false;
            near_[side] = Item::None;  // a new tick when it comes back
            if (item != Item::None) {
                float dir[3];
                const bool kunai = item == Item::Kunai;
                const float speed =
                    motion_[side].Peak(in.now, dir, kunai ? kKunaiWindow : Motion::kWindow);
                out->item = item;
                out->speed = speed;
                out->tracked = in.hand[side].tracked;
                // A kunai is always released (the owner, 2026-12-15: "no dud throws"): thrown
                // fast enough, tracked now or only just before, else dropped to the ground.
                const bool fast = speed >= config.throwSpeed &&
                                  (in.hand[side].tracked || (kunai && Length(dir) > 0.5f));
                if (Throwable(item) && fast) {
                    out->event = Event::Thrown;
                    ThrowAngles(dir, in.viewForward, &out->right, &out->up);
                    for (int i = 0; i < 3; ++i) {
                        out->dir[i] = dir[i];
                    }
                    // The owner, 2026-12-06: "release/trigger when you let go of the grip
                    // button". Made at the hand now: nothing to select, no RB to wait for.
                    out->direct = config.direct && in.direct && QuickFireAmmo(item) >= 0;
                    if (!out->direct) {
                        RequestRB(QuickFireAmmo(item));
                    }
                } else if (kunai) {
                    out->event = Event::Dropped;
                    for (int i = 0; i < 3; ++i) {
                        out->dir[i] = dir[i];
                    }
                } else {
                    out->event = Event::PutBack;
                }
            }
        }

        // The gourd at the mouth: RT there is the heal (Update keeps RT from the game). Held
        // there alone, it heals nothing.
        if (held_[side] == Item::Gourd && out->event == Event::None) {
            if (in.mouthKnown && in.hand[side].tracked) {
                out->mouth = 100.0f * Distance(in.hand[side].position, in.mouth);
            }
            const bool at =
                out->mouth >= 0.0f &&
                out->mouth <= config.mouthRadius + (atMouth_[side] ? kMouthLeave : 0.0f);
            if (at != atMouth_[side]) {
                atMouth_[side] = at;
                out->event = at ? Event::AtMouth : Event::LeftMouth;
                out->item = Item::Gourd;
            }
            // The holding hand's trigger pressed there: the game's heal, once per press and at
            // most one per healGapMs; not while the bow has that trigger. Over AtMouth in the
            // rare update both come.
            if (atMouth_[side] && trigPressed_[side] && !in.bowTrigger[side]) {
                out->event = Event::Drank;
                out->item = Item::Gourd;
                out->sinceHeal = lastHeal_ ? in.now - lastHeal_ : 0;
                out->pressed = !lastHeal_ || in.now - lastHeal_ >= config.healGapMs;
                if (out->pressed) {
                    lastHeal_ = in.now;
                    healUntil_ = in.now + config.healMs;
                }
            }
        }

        // A light tick on coming within reach, with the hand empty and its grip open.
        if (!grip && held_[side] == Item::None && !busy) {
            float cm = -1.0f;
            const Item item = Nearest(config, in, side, &cm);
            if (item != near_[side]) {
                near_[side] = item;
                if (item != Item::None && out->event == Event::None) {
                    out->event = Event::Near;
                    out->item = item;
                    out->distance = cm;
                }
            }
        } else if (held_[side] == Item::None && !grip) {
            near_[side] = Item::None;
        }

        swallow_[side] = swallow_[side] && grip;
        out->held = held_[side];
        out->take = taken_[side] || swallow_[side];
    }

    Motion motion_[2];
    uint64_t lastTracked_[2] = {};
    bool was_[2] = {};
    bool taken_[2] = {};
    bool swallow_[2] = {};  // a press near a gadget that took nothing: not the game's either
    Item held_[2] = {Item::None, Item::None};
    Item near_[2] = {Item::None, Item::None};
    bool atMouth_[2] = {};
    bool trigDown_[2] = {};     // the player's LT / RT is pressed (kRtPress, kRtLetGo)
    bool trigPressed_[2] = {};  // it went down in this update
    bool kept_[2] = {};         // held back at the mouth and not let go yet
    uint64_t lastHeal_ = 0;
    uint64_t healUntil_ = 0;
    uint64_t rbUntil_ = 0;
    static constexpr int kQueue = 3;
    int queue_[kQueue] = {};
    int queued_ = 0;
    bool waiting_ = false;
    int waitAmmo_ = -1;
    uint64_t waitSince_ = 0;
};

}  // namespace tsv::torsogadgets
