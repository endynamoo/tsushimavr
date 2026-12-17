#pragma once

// The tanto: Jin's short blade at his waist, taken by hand like the katana, and the start of
// the game's own assassination with it (tanto.txt, docs/TANTO.md). No game or Windows code
// here, so it can be tested on its own (tanto_selftest).
//
// The owner (2026-12-04): "Get the tanto 100% parity with the katana: grab the smaller white
// sword like the katana. It should be really hard for it to interfere with the katana: the
// preference should be the katana, unless you're crouched, then the preference is the
// tanto." And: "Use the tanto to initiate assassinations: come up to an enemy and put it next
// to his neck, and play the assassination animation." Later the same day: it does damage in
// regular combat, less than the katana (`damage`, half by default), and gets NO finishers.
//
// Seen in bout 152 (tanto_probe.txt, 2026-12-04): the carried thing of type 6 is on joint
// 594 at his front right, its box Z -9.4 to 36.1 and Y -3.4 to 3.4 (a short blade: the katana's
// is -23.7 to 85.6), its place that joint's own (0 to 3 cm, one image late). A thing of type
// 42 hangs on 594 too, as type 41 does on the katana's 592: their sheaths, probably. So moving
// 594 would take the sheath along: the tanto is put on joint 637 while it is out
// (kAttachDefault), as the game does with the drawn katana, and that joint is moved. Things
// that are on no joint (inventory) read joint -1 and the identity.
// Still a GUESS until a headset bout confirms it (docs/TANTO.md):
//   - that type 6 is the tanto (its box fits; RE-NOTES.md: "6 is probably the tanto");
//   - like the katana, the blade runs along the thing's +Z, the handle toward -Z, and the
//     guard near its 0 (its box, read live, gives the ends; kHandleEnd and kTipEnd if not);
//   - that the game shows it on 637 once its +0xF0 says so (it does for the katana);
//   - the game's assassination is Y (Triangle on a PlayStation pad) near an unaware enemy;
//   - an enemy is unaware when no list of the mod has him in a fight with Jin;
//   - his neck is kNeckAbove over his feet.

#include <cctype>
#include <cmath>
#include <cstdint>
#include <cstdlib>
#include <string>

#include "game/Backstab.h"
#include "game/StabAnim.h"
#include "game/DrawSheathe.h"
#include "game/ForcePull.h"
#include "game/WeaponObjects.h"
#include "game/AirAssassin.h"
#include "game/GrabChoice.h"
#include "game/SheatheGuard.h"

namespace tsv::tanto {

inline constexpr int32_t kType = 6;        // GUESS: the carried thing's type (RE-NOTES.md)
inline constexpr uint32_t kJoint = 594;    // the joint it hangs on (bout 152), with its sheath
inline constexpr uint32_t kNoJoint = 0xFFFFFFFFu;  // a carried thing on no joint
// While out, on the katana's drawn joint (nativesword::kProps[0]). It is free then: the right
// hand that would hold the katana holds the tanto.
inline constexpr uint32_t kAttachDefault = 637;
// While the katana is on 637 (whenever the game has it drawn: drawn, dropped where it fell,
// and NativeDraw.h's Sheathed too), the tanto out of its sheath, or lying where it fell, hangs
// on this one instead (tanto.txt `spare`), chosen as it is taken (AttachLatch).
inline constexpr uint32_t kSpareDefault = 639;
inline constexpr float kHandleEnd = -10.0f;  // GUESS: cm on its Z, if its box cannot be read
inline constexpr float kTipEnd = 26.0f;
inline constexpr float kNeckAbove = 150.0f;  // cm over an enemy's feet (Damage.h: 148 to 153)

// --- tanto.txt ----------------------------------------------------------------------------
// On while the file is there (the launcher makes it, on by default). Words, in any order and
// on any line; an empty file is the default. A number out of its range keeps the default.
//   reach <cm>    how far from its handle the right hand takes it (4 to 40; 12)
//   neck <cm>     how near its tip must be to an unaware enemy's neck (5 to 60; 20)
//   damage <x>    its real hits' damage, of the katana's (0 to 2; 0.5). 0: no hits at all
//   stab <x>      a thrust's damage instead, of the katana's (0 to 2; 1.0): a stab is what a
//                 tanto is for (bout 237: stabs did 1 to 3 of an Oni brute's 200 health)
//   crouch <cm>   how far the player's head is down for "crouched" (5 to 80; 20)
//   grip <cm>     moves the hand along its handle, toward the guard (-20 to 20; 2.5; below 0
//                 toward the pommel). Bout 156 (the owner): "a little closer up against the
//                 guard", 2 to 3 cm from the handle's middle
//   weight <x>    its weight, of the katana's (0 to 2; 0.35): how far it trails (NativeWeight.h)
//   nodrop        let go away from its sheath, it goes back by itself instead of falling
//   button y|x|rt the game's assassination button (y)
//   attach <joint> the joint it hangs on while out of its sheath (0 to 1023; 637, the
//                 katana's drawn one). 0: its own joint is moved, only if nothing else is on it
//   spare <joint> the joint it hangs on instead while the katana is out of its scabbard (drawn,
//                 or dropped: the katana is on 637 then); 1 to 1023, 639 (the left hand's: the
//                 bow's when it is out; a GUESS that nothing else is on it otherwise)
//   noassassinate no assassinations, only the blade (the neck touch; the backstab has its own)
//   backstab on|off, backstab cone <deg>, backstab reach <cm>, backstab cut <cm/s>,
//   backstab heavy <x>: a stab at the neck from behind, aware or not (Backstab.h)
//   assassinate trigger|always|off, lethal head|neck|both, lethal_damage <x>: the lethal tanto
//                 (Backstab.h: a head or neck stab is lethal; the trigger held asks the game's
//                 assassination for it, or for a back stab), body_assassinate on|off (a thrust
//                 from the neck down asks the game's assassination without the trigger)
//   anim on|off, anim lethal on|off, anim suffering on|off, anim <kind> <hex> ...: the stab's
//                 own animation (StabAnim.h: a kill-eligible stab asks the game's move for it)
// The force pull and its sheath (the owner, 2026-12-06: "Tanto needs force pull and tanto
// scabbard should also be grippable and droppable"; ChoosePull, Scabbard.h SheathHold):
//   pull <x>      how fast it (and its sheath) comes to the hand, of the katana's force pull's
//                 speed (force_pull_speed.txt): 0.5 to 3; 1.5, a lighter thing comes faster
//   nopull        no force pull: taken from the ground within 45 cm only (as since bout 163)
//   aim <deg>     beyond 45 cm the hand points within this of it (10 to 90; 45)
//   saddle on|off in the saddle it is taken, held and put back by hand as on foot, and stays in
//                 the hand through the leap off (on; the owner, bout 369: "I can't grab my tanto
//                 on the horse"); off: riding puts it back in its sheath at once, as before. Let
//                 go away from its sheath in the saddle, it goes back by itself either way
//   air on|off, air stab|land on|off, air pull|reach|above|early|drop|accel <n>, air keys <hex>
//                 ...: the air assassination (AirAssassin.h)
//   air dash on|off, air dash reach|speed|slow|time|stand|stand_tanto|over|gaze|wait <n>: the dash
//                 to an enemy from the air with the right trigger held, either blade (AirDash.h)
//   sheathdrop <cm> its sheath let go further than this from its place on the belt falls (0 to
//                 100; 35, the katana's scabbard's). 0: never, held within 45 cm (bout 169)
enum class Button { Y, X, RightTrigger };

inline constexpr float kReachDefault = 12.0f;
inline constexpr float kNeckDefault = 20.0f;
inline constexpr float kDamageDefault = 0.5f;
inline constexpr float kStabDefault = 1.0f;  // a thrust: a katana cut's share (bout 237)
inline constexpr float kCrouchDefault = 20.0f;
inline constexpr float kGripDefault = 2.5f;    // cm toward the guard (bout 156)
inline constexpr float kWeightDefault = 0.35f;  // of the katana's: a short, light blade
inline constexpr float kPullDefault = 1.5f;     // of the katana's force pull's speed
inline constexpr float kAimDefault = 45.0f;     // degrees: the katana's (ForcePull.h; bout 232)
inline constexpr float kSheathDropDefault = 35.0f;  // cm: NativeDraw.h kHip

struct Config {
    bool on = false;
    float reach = kReachDefault;
    float neck = kNeckDefault;
    float damage = kDamageDefault;
    float stab = kStabDefault;
    float crouch = kCrouchDefault;
    float grip = kGripDefault;
    float weight = kWeightDefault;
    bool drop = true;
    Button button = Button::Y;
    uint32_t attach = kAttachDefault;
    uint32_t spare = kSpareDefault;
    bool assassinate = true;
    bool pull = true;
    float pullSpeed = kPullDefault;
    float aim = kAimDefault;
    float sheathDrop = kSheathDropDefault;
    backstab::Config backstab;
    // `anim ...` (StabAnim.h): the stab's own animation, the game's move for a kill-eligible stab.
    stabanim::Config anim;
    // `saddle on|off`: taken and held in the saddle too (RidingPutsBack).
    bool saddle = true;
    // `air ...` (AirAssassin.h): the air assassination.
    airassassin::Settings air;
    // Its sheathe's catch (DrawSheathe.h TuneSheathe, 2026-12-10): NAN keeps TantoSheathe's.
    float sheatheMouth = NAN;  // `sheathe_mouth <cm>`
    float sheatheAlign = NAN;  // `sheathe_align <deg>`
    float sheathePull = NAN;   // `sheathe_pull <cm/s>`
    // `spot`: the record-the-spot probe (SpotProbe.h): a chord logs the hands in the sheath's
    // and the tanto's frames, for exact grab anchors.
    bool spot = false;
    // `sheath_grip <cm>`: the fingers' middle below the sheath's mouth (ScabbardDef.h
    // TantoSheathDef); NAN: kTantoSheathGripAt.
    float sheathGrip = NAN;
};

inline const char* ButtonName(Button b) {
    return b == Button::X ? "X" : b == Button::RightTrigger ? "RT" : "Y";
}

inline Config Parse(bool exists, const std::string& text) {
    Config c;
    c.on = exists;
    std::string words[64];
    int count = 0;
    std::string word;
    for (size_t i = 0; i <= text.size() && count < 64; ++i) {
        const char ch = i < text.size() ? text[i] : ' ';
        if (std::isspace(static_cast<unsigned char>(ch)) || ch == ',') {
            if (!word.empty()) {
                words[count++] = word;
                word.clear();
            }
        } else {
            word += static_cast<char>(std::tolower(static_cast<unsigned char>(ch)));
        }
    }
    const auto number = [&](int at, float low, float high, float* out) {
        if (at >= count) {
            return;
        }
        char* end = nullptr;
        const float v = std::strtof(words[at].c_str(), &end);
        if (end && *end == '\0' && std::isfinite(v) && v >= low && v <= high) {
            *out = v;
        }
    };
    for (int i = 0; i < count; ++i) {
        const std::string& w = words[i];
        if (w == "reach") {
            number(i + 1, 4.0f, 40.0f, &c.reach);
        } else if (w == "neck") {
            number(i + 1, 5.0f, 60.0f, &c.neck);
        } else if (w == "damage") {
            number(i + 1, 0.0f, 2.0f, &c.damage);
        } else if (w == "stab") {
            number(i + 1, 0.0f, 2.0f, &c.stab);
        } else if (w == "crouch") {
            number(i + 1, 5.0f, 80.0f, &c.crouch);
        } else if (w == "grip") {
            number(i + 1, -20.0f, 20.0f, &c.grip);
        } else if (w == "weight") {
            number(i + 1, 0.0f, 2.0f, &c.weight);
        } else if (w == "nodrop") {
            c.drop = false;
        } else if (w == "attach") {
            float joint = static_cast<float>(c.attach);
            number(i + 1, 0.0f, 1023.0f, &joint);
            c.attach = static_cast<uint32_t>(joint);
        } else if (w == "spare") {
            float joint = static_cast<float>(c.spare);
            number(i + 1, 1.0f, 1023.0f, &joint);
            c.spare = static_cast<uint32_t>(joint);
        } else if (w == "button" && i + 1 < count) {
            const std::string& b = words[i + 1];
            c.button = b == "x" ? Button::X : b == "rt" ? Button::RightTrigger
                                            : b == "y" ? Button::Y
                                                       : c.button;
        } else if (w == "noassassinate") {
            c.assassinate = false;
        } else if (w == "assassinate" && i + 1 < count) {
            // The lethal tanto (Backstab.h): the game's assassination with the trigger held.
            const std::string& t = words[i + 1];
            c.backstab.trigger = t == "trigger"  ? backstab::Trigger::Held
                                 : t == "always" ? backstab::Trigger::Always
                                 : t == "off"    ? backstab::Trigger::Off
                                                 : c.backstab.trigger;
        } else if (w == "lethal" && i + 1 < count) {
            const std::string& l = words[i + 1];
            c.backstab.lethal = l == "head"   ? backstab::Lethal::Head
                                : l == "neck" ? backstab::Lethal::Neck
                                : l == "both" ? backstab::Lethal::Both
                                              : c.backstab.lethal;
        } else if (w == "body_assassinate" && i + 1 < count) {
            const std::string& o = words[i + 1];
            c.backstab.bodyAssassinate = o == "on" ? true : o == "off" ? false : c.backstab.bodyAssassinate;
        } else if (w == "lethal_damage") {
            number(i + 1, 0.05f, 1.0f, &c.backstab.lethalDamage);
        } else if (w == "backstab" && i + 1 < count) {
            const std::string& b = words[i + 1];
            if (b == "on") {
                c.backstab.on = true;
            } else if (b == "off") {
                c.backstab.on = false;
            } else if (b == "cone") {
                number(i + 2, 10.0f, 180.0f, &c.backstab.cone);
            } else if (b == "reach") {
                number(i + 2, 5.0f, 60.0f, &c.backstab.reach);
            } else if (b == "cut") {
                number(i + 2, 150.0f, 3000.0f, &c.backstab.cut);
            } else if (b == "heavy") {
                number(i + 2, 0.05f, 1.0f, &c.backstab.heavy);
            }
        } else if (w == "anim") {
            i += stabanim::ParseWords(words, count, i, &c.anim);
        } else if (w == "air") {
            i += airassassin::ParseWords(words, count, i, &c.air);
        } else if (w == "saddle" && i + 1 < count) {
            const std::string& v = words[i + 1];
            c.saddle = v == "on" ? true : v == "off" ? false : c.saddle;
        } else if (w == "nopull") {
            c.pull = false;
        } else if (w == "pull") {
            number(i + 1, 0.5f, 3.0f, &c.pullSpeed);
        } else if (w == "aim") {
            number(i + 1, 10.0f, 90.0f, &c.aim);
        } else if (w == "sheathdrop") {
            number(i + 1, 0.0f, 100.0f, &c.sheathDrop);
        } else if (w == "sheathe_mouth") {
            number(i + 1, 2.0f, 20.0f, &c.sheatheMouth);
        } else if (w == "sheathe_align") {
            number(i + 1, 5.0f, 85.0f, &c.sheatheAlign);
        } else if (w == "sheathe_pull") {
            number(i + 1, 0.0f, 200.0f, &c.sheathePull);
        } else if (w == "spot") {
            c.spot = true;
        } else if (w == "sheath_grip") {
            number(i + 1, 1.0f, 15.0f, &c.sheathGrip);
        }
    }
    return c;
}

// The joint it hangs on while out of its sheath: `attach`, or `spare` while the katana is on
// 637 too. 0: its own joint.
inline uint32_t AttachJoint(const Config& c, bool katanaOut) {
    return c.attach && katanaOut ? c.spare : c.attach;
}

// The katana's drawn joint (nativesword::kProps[0]), where its thing hangs whenever the GAME
// has it drawn: its own +0xF0 says 637 (SwordDrawn() 1). That includes NativeDraw.h's
// Sheathed, "drawn in the game, but shown in the scabbard": bouts 163 and 164 put the tanto on
// 637 then, PoseTanto moved 637 to the right hand after PlaceSword had moved it to the
// scabbard, and the katana showed in the hand with the tanto and vanished from its scabbard
// (the owner: "it becomes a katana and then my actual katana disappears").
inline constexpr uint32_t kKatanaJoint = 637;

// Whether the katana's thing is on 637 now: by its own +0xF0 (`gameDrawn`: 1 on 637, 0 not,
// -1 not read), or out of its scabbard by the mod's draw (drawn, sliding, dropped).
inline bool KatanaOnItsJoint(int gameDrawn, bool outOfScabbard) {
    return gameDrawn == 1 || outOfScabbard;
}

// --- Which blade a right grip takes -------------------------------------------------------
// Bout 155 (the owner): by the palm's way first (GrabChoice.h): the palm DOWN over the hilt is
// the katana, the palm UP toward the waist the tanto (its reverse grip); crouching only breaks
// a tie toward the tanto. The nearest gadget at his right hip is a candidate too, with no way
// of its own. Without the palm's way (the hand not tracked), the order of 2026-12-04: the
// katana first, unless crouched; standing, the tanto only with the katana out of its reach by
// kStandMargin more ("really hard for it to interfere with the katana").
inline constexpr float kStandMargin = 10.0f;

enum class Pick { None, Katana, Tanto, Gadget };

inline const char* PickName(Pick p) {
    return p == Pick::Katana ? "the katana" : p == Pick::Tanto ? "the tanto"
                                          : p == Pick::Gadget ? "a gadget"
                                                              : "nothing";
}

struct Reach {
    float katana = -1.0f;  // cm from the right hand to where the katana is taken, -1 none
    float katanaLimit = 0.0f;
    bool katanaFree = false;  // on his body to take (stored, or shown in the scabbard)
    float tanto = -1.0f;      // cm from the right hand to the tanto's handle, -1 none
    float tantoLimit = kReachDefault;
    bool tantoFree = false;   // in its sheath, the right hand empty
    bool crouched = false;
    // The palm's way (Jin's model space, +Z up), when the hand is tracked.
    bool palmKnown = false;
    float palm[3] = {};
    float gadget = -1.0f;      // cm to the nearest gadget the right hand may take, -1 none
    float gadgetReach = 0.0f;
    grab::Weights weights;
};

// The old order (no palm's way).
inline Pick ChooseByOrder(const Reach& r) {
    const bool katanaIn = r.katanaFree && r.katana >= 0.0f && r.katana <= r.katanaLimit;
    const bool tantoIn = r.tantoFree && r.tanto >= 0.0f && r.tanto <= r.tantoLimit;
    if (!tantoIn) {
        return katanaIn ? Pick::Katana : Pick::None;
    }
    if (r.crouched) {
        return Pick::Tanto;
    }
    if (katanaIn) {
        return Pick::Katana;
    }
    // Standing: a hand on its way to the katana's hilt passes the tanto. Only clearly away
    // from the hilt (or with no katana to take) is it the tanto's.
    const bool katanaNear =
        r.katanaFree && r.katana >= 0.0f && r.katana <= r.katanaLimit + kStandMargin;
    return katanaNear ? Pick::None : Pick::Tanto;
}

inline constexpr int kKatanaId = 1, kTantoId = 2, kGadgetId = 3;

inline Pick FromId(int id) {
    return id == kKatanaId ? Pick::Katana : id == kTantoId ? Pick::Tanto
                                        : id == kGadgetId ? Pick::Gadget
                                                          : Pick::None;
}

// By the palm's way and nearness (GrabChoice.h). `out`, if not null, gets the scores. A gadget
// that wins is the gadgets' own (TorsoGadgets.h takes it); without the palm's way, the old
// order between the blades (ChooseByOrder), and the gadgets keep their own rule.
inline Pick Choose(const Reach& r, grab::Result* out = nullptr) {
    if (!r.palmKnown || !(r.weights.palm > 0.0f)) {
        if (out) {
            *out = grab::Result{};
        }
        return ChooseByOrder(r);
    }
    grab::Candidate c[3];
    c[0].id = kKatanaId;
    c[0].available = r.katanaFree;
    c[0].distance = r.katana;
    c[0].reach = r.katanaLimit;
    c[0].around = r.katanaLimit + kStandMargin;
    c[0].hasPalm = true;
    for (int i = 0; i < 3; ++i) {
        c[0].palm[i] = grab::kPalmDown[i];
        c[1].palm[i] = grab::kPalmUp[i];
    }
    c[0].priority = 1.0f;
    c[1].id = kTantoId;
    c[1].available = r.tantoFree;
    c[1].distance = r.tanto;
    c[1].reach = r.tantoLimit;
    c[1].around = r.tantoLimit;
    c[1].hasPalm = true;
    c[1].crouchBonus = true;
    c[2].id = kGadgetId;
    c[2].available = r.gadget >= 0.0f;
    c[2].distance = r.gadget;
    c[2].reach = r.gadgetReach;
    c[2].around = r.gadgetReach;
    c[2].priority = 0.5f;
    grab::Hand hand;
    hand.palmKnown = true;
    hand.crouched = r.crouched;
    for (int i = 0; i < 3; ++i) {
        hand.palm[i] = r.palm[i];
    }
    const grab::Result result = grab::Choose(c, 3, hand, r.weights);
    if (out) {
        *out = result;
    }
    return FromId(result.id);
}

// --- The reverse grip ------------------------------------------------------------------------
// Bout 155 (the owner): the tanto is taken and held in a reverse grip, its blade down out of
// the little finger's side, as in all of the game's assassinations. It is the katana's grip of
// the right hand (hilt::Grip, HiltAnchor.h) turned half way round, with the middle of what the
// fingers hold (hilt::Middle(0), 1.75 cm on the katana's Z) at HandOn on the tanto's Z. Turned
// about the grip's Y: the edge stays on the same side of the hand.
inline constexpr float kGripMiddle = 0.5f * (-1.8f + 5.3f);  // hilt::Middle(0)
inline constexpr float kGuardZ = 0.0f;   // GUESS: its guard, on its Z (Tanto.h's header)
inline constexpr float kHandSpan = 0.5f * (5.3f + 1.8f);  // the fingers, each way of the middle

// Where the middle of the hand is on its Z: the handle's middle, `grip` cm toward the guard
// (bout 156: "a little closer up against the guard"), never past the guard and never off the
// handle's end (twice its middle).
inline float HandOn(float handle, float grip) {
    const float g = std::isfinite(grip) ? grip : kGripDefault;
    const float low = std::fmin(2.0f * handle + 1.0f, kGuardZ - 1.0f);
    return std::fmax(low, std::fmin(kGuardZ, handle + g));
}

// The tanto in the space of the katana's grip (rows X, Y, Z, place): a point `z` on its blade
// is at `kGripMiddle + HandOn(handle, grip) - z` on the katana's Z. So the blade runs the other
// way from the katana's, out of the little finger's side, and its handle is in the fist.
inline void ReverseInGrip(float handle, float grip, float out[16]) {
    const float m[16] = {-1, 0, 0, 0, 0, 1, 0, 0, 0, 0, -1, 0,
                         0, 0, kGripMiddle + HandOn(handle, grip), 1};
    for (int i = 0; i < 16; ++i) {
        out[i] = m[i];
    }
}

// Crouched: the player's head is that much lower than standing (the legs' drop, cm).
inline bool Crouched(float drop, float limit, bool riding) {
    return !riding && std::isfinite(drop) && drop >= limit;
}

// The middle of its handle, on its Z: half way from the guard (0) to the handle's end.
// `boxLow` is the low Z of its box; NAN (or a box that makes no sense) uses kHandleEnd.
inline float HandleMiddle(float boxLow) {
    const float end = std::isfinite(boxLow) && boxLow < -2.0f && boxLow > -40.0f ? boxLow
                                                                               : kHandleEnd;
    return 0.5f * end;
}
inline float TipOf(float boxHigh) {
    return std::isfinite(boxHigh) && boxHigh > 8.0f && boxHigh < 60.0f ? boxHigh : kTipEnd;
}

// --- Drawing it, holding it and putting it back --------------------------------------------
// As the katana (NativeDraw.h): grip the handle, pull it out along its sheath, free after 60%
// of its blade, turned into the hand; put it back by bringing the tip to the mouth in line,
// sliding it in, and letting go with most of it inside. Let go anywhere else, it falls where it
// is, as the katana does (NativeDrop.h; the owner after bout 156: "the drop/stick-in-ground
// behaviour if it's lost"), and a right grip near its handle takes it again; with `nodrop` it
// goes back to its sheath by itself instead. Riding, it goes back; on Jin's death it falls.
enum class State { Stored, Sliding, Held, Inserting, Returning, Dropped };
enum class Event { None, Took, Freed, Inserting, Sheathed, PutBack, Home, ByGame, Dropped, PickedUp,
                   Snatched };

// Riding puts it back in its sheath: without `saddle`, always (the rule until 2026-12-17: each
// take in the saddle, 08:50:04, :09 and :10 in bout 369, went back 31 to 55 ms later); with it, only
// one that lies where it fell (the horse leaves it behind). `riding`: 1 in the saddle, 0 on foot,
// -1 not known (nothing is put back for an image that could not be read).
inline bool RidingPutsBack(bool saddle, int riding, State state) {
    if (riding == 0) return false;
    if (!saddle) return true;
    return riding == 1 && state == State::Dropped;
}
// Let go away from its sheath it falls (`drop`), but not from the saddle: back to its sheath.
inline bool FallsWhenLetGo(bool drop, int riding) { return drop && riding != 1; }

// The joint the tanto hangs on, chosen once: in its sheath it has none, and the image it
// leaves (TAKEN) it gets `attach`, or `spare` if the katana is on that joint then. It keeps
// it while it slides, is held, goes in, goes back or lies where it fell (bout 163 switched it
// under a dropped tanto when the katana's state flipped), until it is in its sheath again.
class AttachLatch {
public:
    uint32_t Update(const Config& c, State tanto, bool katanaOnItsJoint) {
        if (tanto == State::Stored) {
            joint_ = kNoJoint;
            return AttachJoint(c, katanaOnItsJoint);
        }
        if (joint_ == kNoJoint) {
            joint_ = c.attach && c.attach == kKatanaJoint ? AttachJoint(c, katanaOnItsJoint)
                                                           : c.attach;
        }
        return joint_;
    }
    uint32_t joint() const { return joint_; }
    // The katana came onto its joint in a block or a parry (SheatheGuard.h): out of its
    // sheath, it moves to the spare joint rather than go back. False when it is not on the
    // katana's joint, or there is no spare.
    bool ToSpare(const Config& c) {
        if (joint_ != kKatanaJoint || c.spare == kNoJoint || c.spare == kKatanaJoint || c.spare == 0) {
            return false;
        }
        joint_ = c.spare;
        return true;
    }

private:
    uint32_t joint_ = kNoJoint;
};

// The two blades never share a joint while both are out: when the katana comes onto the
// tanto's joint anyway (a game move drew it, or it was drawn while the tanto lay where it
// fell on 637), the tanto goes back to its sheath rather than change joints out there.
inline bool SharesWithKatana(State tanto, uint32_t joint, bool katanaOnItsJoint) {
    return tanto != State::Stored && joint == kKatanaJoint && katanaOnItsJoint;
}

// The hands are exclusive (bout 164): the right hand that holds one blade cannot take the
// other. The tanto only when the katana is not in that hand (drawn, or the hand on its hilt);
// the katana only when the tanto is in its sheath or lying where it fell.
inline bool TantoMayBeTaken(bool katanaHeld, bool rightHandOnKatana) {
    return !katanaHeld && !rightHandOnKatana;
}
inline bool KatanaMayBeTaken(State tanto) {
    return tanto == State::Stored || tanto == State::Dropped;
}

// --- The force pull (the owner, 2026-12-06: "Tanto needs force pull") -----------------------
// The katana's gesture: a grip, with the thing up to 2 m away (nativedrop::kPullReach), and it
// comes to the hand. The tanto had it until bout 163 took it out ("a re-grip after sheathing
// force-pulled the dropped tanto from 1.3 m", commit 3cc8617). So, for the tanto and its sheath:
//   - within kPullNear (nativedrop::kReach, 45 cm) a grip takes it, as it always did;
//   - beyond, only a hand whose fingers POINT at it (within tanto.txt's `aim`), and not as a
//     re-grip at his body (ForcePull.h AtBodyRegrip: the hand within 12 cm of what it could
//     take there, the katana's hilt, the tanto's handle, its sheath, a gadget, and not
//     pointing within 20 degrees of the loose thing; bout 229 had 30 cm, which refused a tanto
//     stuck at his feet: aiming down at it puts the hand by the hip);
//   - each hand's press goes to one loose thing: within kPullNear the nearest, beyond it the
//     one the fingers point at most nearly. The katana's own two (the katana, for the right
//     hand; its scabbard, for the left) need no aim, as before, so a lone katana pulls exactly
//     as it did; they lose only to a tanto thing pointed at more nearly ("never fights the
//     katana's pull: if both are loose, the one the hand points at"). A tie is the katana's.
//   - realistic_grab.txt: within kPullNear only, the nearest.
enum class Loose { None = -1, Katana = 0, Scabbard = 1, Tanto = 2, Sheath = 3 };
inline constexpr int kLooseKinds = 4;
inline constexpr float kPullNear = 45.0f;   // cm: nativedrop::kReach
inline constexpr float kPullFar = 250.0f;   // cm: nativedrop::kPullReach
inline constexpr float kAimTie = 0.02f;     // of the cosine: a tie

// Its name is its entry's in the weapon system's table (WeaponObjects.h).
inline const char* LooseName(Loose l) {
    const weapon::ObjectDef* d = weapon::Objects().At(static_cast<int>(l));
    return d ? d->name : "nothing";
}

struct LooseThing {
    bool available = false;  // on the ground (or falling), and this hand may take it
    float distance = 1.0e9f;  // cm from the wrist to the part that is held
    float aim = -2.0f;        // cosine from the fingers' way to it; below -1: not known
    bool needsAim = false;    // the tanto's and its sheath's: beyond kPullNear, pointed at
};

struct PullRules {
    bool realistic = false;   // realistic_grab.txt
    bool pull = true;         // tanto.txt: `nopull` keeps the tanto's things within kPullNear
    float aimCos = 0.766f;    // cos of `aim` (40 degrees)
    float bodyDistance = -1.0f;  // cm to the nearest handle on his body, below 0 none
};

inline float AimCos(float degrees) {
    const float d = std::isfinite(degrees) ? std::fmax(1.0f, std::fmin(179.0f, degrees)) : kAimDefault;
    return std::cos(d * 3.14159265f / 180.0f);
}

// Whether one thing could be pulled by this hand now, alone; `why` gets why not (a literal).
inline bool Pullable(const LooseThing& t, const PullRules& r, const char** why = nullptr) {
    const char* no = nullptr;
    if (!t.available || !std::isfinite(t.distance)) {
        no = "not there";
    } else if (t.distance <= kPullNear) {
        no = nullptr;
    } else if (r.realistic) {
        no = "realistic grab: within 45 cm only";
    } else if (t.distance > kPullFar) {
        no = "further than 2 m";
    } else if (t.needsAim && !r.pull) {
        no = "nopull";
    } else if (t.needsAim &&
               weapon::AtBodyRegrip(r.bodyDistance, weapon::OffDegrees(t.aim))) {
        no = "the hand is at his body";
    } else if (t.needsAim && !(t.aim >= r.aimCos)) {
        no = "the hand does not point at it";
    }
    if (why) {
        *why = no ? no : "";
    }
    return no == nullptr;
}

// Which of the loose things (indexed by Loose) a grip of this hand takes now.
inline Loose ChoosePull(const LooseThing (&things)[kLooseKinds], const PullRules& r) {
    int best = -1;
    bool bestNear = false;
    for (int i = 0; i < kLooseKinds; ++i) {
        const LooseThing& t = things[i];
        if (!Pullable(t, r)) {
            continue;
        }
        const bool atHand = t.distance <= kPullNear;
        if (best < 0) {
            best = i;
            bestNear = atHand;
            continue;
        }
        const LooseThing& b = things[best];
        bool better = false;
        if (atHand != bestNear) {
            better = atHand;  // at hand beats any pull
        } else if (atHand) {
            better = t.distance < b.distance;
        } else {
            // The one pointed at most nearly; a thing whose aim is not known counts as not
            // pointed at. Within kAimTie: the katana's first (the lower index), then nearer.
            const float ta = t.aim >= -1.0f ? t.aim : -1.0f;
            const float ba = b.aim >= -1.0f ? b.aim : -1.0f;
            better = ta > ba + kAimTie || (std::fabs(ta - ba) <= kAimTie && i >= 2 && best >= 2 &&
                                          t.distance < b.distance);
        }
        if (better) {
            best = i;
            bestNear = atHand;
        }
    }
    return static_cast<Loose>(best);
}

// How long it takes to come to the hand: within kPullNear a snap (ForcePull.h SnapSeconds, 50
// to 80 ms); beyond, the katana's ForcePull law (NativeDrop.h: as long from 68 cm as from
// nearer, from 170 as from further), at the katana's speed times `pull`.
inline float PullSeconds(float distance, float katanaSpeed, float pull) {
    if (std::isfinite(distance) && distance <= kPullNear) {
        return weapon::SnapSeconds(distance);
    }
    const float speed = (std::isfinite(katanaSpeed) && katanaSpeed >= 20.0f ? katanaSpeed : 290.0f) *
                        (std::isfinite(pull) && pull > 0.0f ? pull : kPullDefault);
    const float d = std::isfinite(distance) ? std::fmax(68.0f, std::fmin(170.0f, distance)) : 68.0f;
    return d / speed;
}

// The "shown ... from where the mod put it" line (CameraProbe.cpp PoseTanto): on a change of
// state, when it is shown `gap` cm or more off (at most once a second), or every 30 s.
inline constexpr float kShownGapSaid = 1.0f;  // cm
inline bool ShownLineDue(bool stateChanged, float gap, uint64_t sinceMs) {
    return stateChanged || (std::isfinite(gap) && gap >= kShownGapSaid && sinceMs >= 1000) ||
           sinceMs >= 30000;
}

inline const char* StateName(State s) {
    switch (s) {
        case State::Stored: return "in its sheath";
        case State::Sliding: return "sliding out";
        case State::Held: return "IN THE HAND";
        case State::Inserting: return "going in";
        case State::Returning: return "going back";
        case State::Dropped: return "DROPPED";
    }
    return "?";
}

// The numbers are the weapon system's (DrawSheathe.h TantoSheathe: the katana's shares and
// times, a short blade's mouth); the names stay for the tanto's readers.
inline constexpr weapon::SheatheDef kSheathe = weapon::TantoSheathe();
inline constexpr float kFree = kSheathe.freeShare;      // of the blade, pulled out: it comes free
inline constexpr float kDeep = kSheathe.deepShare;      // at most this much out, let go: it is put away
inline constexpr float kMouth = kSheathe.mouth;         // cm from the mouth's line for the tip to go in
inline constexpr float kNearMouth = kSheathe.nearMouth; // cm: the sheath lights up
inline constexpr float kAlign = kSheathe.align;         // cos 35 degrees: in line enough to go in
inline constexpr float kTurnTime = kSheathe.turnTime;   // s from the sheath's line into the hand
inline constexpr float kBackSpeed = kSheathe.backSpeed; // cm/s back into the sheath by itself
inline constexpr float kOutPast = kSheathe.outPast;     // cm past the tip: pulled back out of the mouth
// Never stuck (the owner, 2026-12-04; NativeDraw.h kEscapeMs): its tip held within this of
// the mouth, at any angle, the grip down, for kEscapeTime: it goes back into its sheath.
inline constexpr float kEscapeReach = kSheathe.escapeReach;  // cm
inline constexpr float kEscapeTime = kSheathe.escapeTime;    // s
// With its sheath held in the left hand (Scabbard.h SheathHold, bout 169), it goes in as the
// katana does into a held scabbard with the wider acceptance of bouts 160 to 168 (NativeDraw.h
// Enters: up to 110 degrees turned; the insertion lines it up), the mouth wider and deeper.
// Tonight's rule for a held scabbard (NativeDraw.h, 2026-12-06: "if you hold the katana by the
// holster with the scabbard empty, it will instantly sheath"): only a tip that points into the
// mouth goes in, turned less than 90 degrees (the katana's kPointsIn), and only once it has been
// away from the mouth (kArmAway) or kArmTime in the hand since it was drawn or the sheath was
// taken: holding the sheath never sheathes it by itself. On the belt nothing changes.
inline constexpr float kAlignHeld = kSheathe.alignHeld;  // cos 90 degrees (bout 169 took 110)
inline constexpr float kArmAway = kSheathe.armAway;   // cm from the mouth
inline constexpr float kArmTime = kSheathe.armTime;   // s: NativeDraw.h kArmMs
inline constexpr float kMouthHeld = kSheathe.mouthHeld;   // cm from the mouth's line
inline constexpr float kMouthHeldDepth = kSheathe.mouthHeldDepth;  // cm before or inside the mouth

// How far a hand has drawn it out (cm), from its wrist's move `d` since the take (the sheath's
// frame: out of the mouth is -Z). The right hand's draw counts only what runs along the
// sheath's line, as always. A LOOSE draw (the left hand, across the body: bout 230, 11:58, it
// was taken twice and let go 0.4 and 0.7 s later, never out) counts the wrist's whole move,
// as long as it goes out of the mouth within kLooseCone of the sheath's line: a left hand at
// the front right pulls out and away to its own side, never straight along the sheath.
inline constexpr float kLooseCos = 0.34f;  // cos 70 degrees
inline float DrawTravel(const float d[3], bool loose) {
    if (!std::isfinite(d[0]) || !std::isfinite(d[1]) || !std::isfinite(d[2])) {
        return 0.0f;
    }
    const float along = -d[2];
    if (!(along > 0.0f)) {
        return 0.0f;
    }
    const float all = std::sqrt(d[0] * d[0] + d[1] * d[1] + d[2] * d[2]);
    return loose && along >= kLooseCos * all ? all : along;
}

class Draw {
public:
    // Its numbers (DrawSheathe.h): the tanto's by default; any weapon with a scabbard runs the
    // same machine on its own SheatheDef.
    explicit Draw(const weapon::SheatheDef& def = kSheathe) : def_(def) {}
    const weapon::SheatheDef& def() const { return def_; }
    // New numbers (tanto.txt's sheathe words, read live), whatever it is doing.
    void SetDef(const weapon::SheatheDef& def) { def_ = def; }

    // Places are in the sheath's frame (where the tanto rests, its +Z to the tip).
    struct Input {
        float dt = 0.0f;
        bool known = false;     // the tanto and its sheath can be read
        bool grip = false;      // the right grip (the tanto's press: see Choose)
        bool take = false;      // that grip went down with the tanto picked
        bool handValid = false;
        float hand[3] = {};     // the player's wrist (of the hand that takes it)
        bool loose = false;     // the left hand draws it: DrawTravel's loose draw
        // Snatched out of its sheath into a hand that holds the katana (DualWield.h, the pinch):
        // no slide (that hand cannot ride its handle out), it turns into the hand from its line.
        bool snatch = false;
        bool bladeKnown = false;
        float tip[3] = {};      // the tanto in the hand: its tip
        float along[3] = {};    // and its +Z, a unit vector
        float length = kTipEnd; // cm from the guard to the tip
        bool gameMove = false;  // the game has Jin's body: it is the game's at once
        bool away = false;      // riding: back into the sheath
        bool dead = false;      // Jin died: it falls (or with `nodrop` goes back)
        bool drop = true;       // tanto.txt: let go away from the sheath, it falls
        bool pickUp = false;    // dropped: a right grip went down near its handle
        float pickTime = 0.0f;  // s for it to come from the ground to the hand
        bool giveBack = false;  // dropped: back in its sheath (a death, a load, fast travel)
        bool sheathHeld = false;  // its sheath is in a hand: wider to go in, but armed
        bool sheathTaken = false;  // and it was taken in this image: not armed again yet
        // In a block or a parry, or just after (SheatheGuard.h): its tip at the mouth neither
        // starts it in nor escapes it in. The gesture works again once that time is over.
        bool guard = false;
        // The other hand pinches it to wipe it (BladeWipe.h): never in by the mouth or the
        // escape, as the katana (NativeDraw.h SwordDraw::Input::wiping).
        bool wiping = false;
    };
    struct Output {
        State state = State::Stored;
        Event event = Event::None;
        float travel = 0.0f;  // cm out of the sheath, along it
        float turn = 0.0f;    // 0 on the sheath's line, 1 in the hand
        bool hold = false;    // the right hand closes on it
        bool nearMouth = false;  // in the hand with its tip near the mouth: light it up
        bool fromGround = false;  // turning into the hand from where it fell, not its sheath
        bool escaped = false;     // put away by the escape (kEscapeTime at the mouth)
        // What `guard` refused in this image (SheatheGuard.h: Insert or Escape), or None.
        weapon::Sheathe refused = weapon::Sheathe::None;
    };

    Output Update(const Input& in) {
        Output out;
        const float dt = in.dt >= 0.0f && in.dt <= 0.5f ? in.dt : 0.0f;
        const float length = in.length > 1.0f ? in.length : kTipEnd;
        // A game move leaves a dropped one where it lies.
        if (!in.known || (in.gameMove && state_ != State::Dropped)) {
            const bool was = state_ != State::Stored;
            Reset();
            out.event = was ? (in.gameMove ? Event::ByGame : Event::Home) : Event::None;
            return out;
        }
        if (in.dead && in.drop && state_ == State::Held) {
            Drop(&out);  // as the katana: it leaves his hand where he falls
        } else if ((in.away || in.dead) && (state_ == State::Sliding || state_ == State::Held ||
                                            state_ == State::Inserting)) {
            Back(&out);
        }
        switch (state_) {
            case State::Stored:
                if (in.snatch && in.grip) {
                    state_ = State::Held;
                    travel_ = length + def_.outPast;
                    turn_ = 0.0f;
                    turnTime_ = def_.turnTime;
                    armed_ = false;
                    heldFor_ = 0.0f;
                    out.event = Event::Snatched;
                    break;
                }
                if (in.take && in.grip && in.handValid) {
                    state_ = State::Sliding;
                    start_ = in.hand[2];
                    for (int k = 0; k < 3; ++k) {
                        startAt_[k] = in.hand[k];
                    }
                    travel_ = 0.0f;
                    out.event = Event::Took;
                }
                break;
            case State::Sliding:
                if (!in.grip) {
                    Back(&out);
                } else if (in.handValid) {
                    const float moved[3] = {in.hand[0] - startAt_[0], in.hand[1] - startAt_[1],
                                            in.hand[2] - startAt_[2]};
                    travel_ = DrawTravel(moved, in.loose);
                    if (weapon::Freed(def_, travel_, length)) {
                        state_ = State::Held;
                        turn_ = 0.0f;
                        armed_ = false;
                        heldFor_ = 0.0f;
                        out.event = Event::Freed;
                    }
                }
                break;
            case State::Held: {
                turn_ = weapon::TurnIn(turn_, dt, turnTime_);
                fromGround_ = fromGround_ && turn_ < 1.0f;
                travel_ = length + def_.outPast;
                if (in.sheathTaken) {
                    armed_ = false;
                    heldFor_ = 0.0f;
                }
                if (turn_ >= 1.0f) {
                    heldFor_ += dt;
                    armed_ = weapon::Armed(def_, armed_, heldFor_, in.bladeKnown,
                                           std::hypot(in.tip[0], in.tip[1], in.tip[2]));
                }
                const bool mayEnter = !in.sheathHeld || armed_;
                const bool pointsIn = in.bladeKnown && in.along[2] > def_.alignHeld;
                const float radial = in.bladeKnown ? std::hypot(in.tip[0], in.tip[1]) : 1.0e9f;
                const bool lined =
                    in.bladeKnown && in.along[2] >= (in.sheathHeld ? def_.alignHeld : def_.align);
                const float mouth = in.sheathHeld ? def_.mouthHeld : def_.mouth;
                const float depth = in.sheathHeld ? def_.mouthHeldDepth : 3.0f;
                const bool atMouth =
                    radial <= mouth && in.tip[2] >= -depth && in.tip[2] <= depth;
                out.nearMouth = in.grip && in.bladeKnown && radial <= def_.nearMouth &&
                                in.tip[2] >= -def_.nearMouth && in.tip[2] <= 4.0f;
                // The escape: whatever its angle on the belt; with the sheath held, only a tip
                // that points in (a tanto held beside the held sheath stays in the hand).
                const bool tipAtMouth = in.grip && in.bladeKnown && turn_ >= 1.0f &&
                                        std::hypot(in.tip[0], in.tip[1], in.tip[2]) <=
                                            def_.escapeReach &&
                                        (!in.sheathHeld || (pointsIn && armed_));
                escape_ = tipAtMouth && !in.wiping ? escape_ + dt : 0.0f;
                if (in.guard && weapon::EscapeDue(def_, escape_)) {
                    out.refused = weapon::Sheathe::Escape;
                    escape_ = 0.0f;  // held there again after the guard: a full second
                }
                const bool enters = atMouth && lined && mayEnter && turn_ >= 1.0f && in.handValid;
                if (in.guard && enters && in.grip && out.refused == weapon::Sheathe::None) {
                    out.refused = weapon::Sheathe::Insert;
                }
                if (weapon::EscapeDue(def_, escape_)) {
                    Back(&out);  // the escape: whatever its angle
                    out.event = Event::Sheathed;
                    out.escaped = true;
                    escape_ = 0.0f;
                } else if (!in.grip && in.drop && turn_ >= 1.0f) {
                    Drop(&out);  // let go away from its sheath: it falls where it is
                } else if (!in.grip) {
                    Back(&out);
                } else if (enters && !in.guard && !in.wiping) {
                    state_ = State::Inserting;
                    escape_ = 0.0f;
                    start_ = in.hand[2];
                    travel_ = length;
                    magnet_ = 0.0f;
                    out.event = Event::Inserting;
                    // What caught it (2026-12-10): how far off the mouth's line and its angle.
                    caughtMouth_ = radial;
                    caughtAlign_ = std::acos(std::fmax(-1.0f, std::fmin(1.0f, in.along[2]))) * 57.29578f;
                }
                break;
            }
            case State::Inserting:
                out.nearMouth = true;
                // The magnet (DrawSheathe.h pullIn): drawn on in while the hand holds it.
                if (in.grip) {
                    magnet_ += def_.pullIn * dt;
                }
                if (in.handValid) {
                    travel_ = std::fmax(0.0f, length - (in.hand[2] - start_) - magnet_);
                } else {
                    travel_ = std::fmax(0.0f, travel_ - def_.pullIn * dt);
                }
                if (travel_ > length + def_.outPast) {
                    state_ = State::Held;  // pulled back out
                    turn_ = 1.0f;
                    armed_ = false;  // away from the mouth again first (or kArmTime)
                    heldFor_ = 0.0f;
                } else if (travel_ <= 0.5f) {
                    Reset();
                    out.event = Event::Sheathed;
                    out.state = State::Stored;
                    return out;
                } else if (!in.grip) {
                    const bool deep = weapon::PutAwayOnRelease(def_, travel_, length);
                    state_ = State::Returning;
                    turn_ = 0.0f;
                    out.event = deep ? Event::Sheathed : Event::PutBack;
                }
                break;
            case State::Dropped:
                if (in.giveBack || in.away) {
                    Reset();
                    out.event = Event::Home;
                    return out;
                }
                if (in.pickUp && in.grip) {
                    state_ = State::Held;
                    turn_ = 0.0f;
                    armed_ = false;
                    heldFor_ = 0.0f;
                    // A snap or a catch's glide as short as it is (ForcePull.h kSnapLeast).
                    turnTime_ = std::fmax(weapon::kSnapLeast, std::fmin(2.0f, in.pickTime));
                    fromGround_ = true;
                    out.event = Event::PickedUp;
                }
                break;
            case State::Returning:
                if (turn_ > 0.0f) {
                    turn_ = weapon::TurnOut(turn_, dt, def_.turnTime);
                } else {
                    travel_ = std::fmax(0.0f, travel_ - def_.backSpeed * dt);
                    if (travel_ <= 0.0f) {
                        Reset();
                        out.event = out.event == Event::None ? Event::Home : out.event;
                        return out;
                    }
                }
                break;
        }
        out.state = state_;
        out.travel = travel_;
        out.turn = turn_;
        out.fromGround = fromGround_;
        out.hold = in.grip && (state_ == State::Sliding || state_ == State::Held ||
                               state_ == State::Inserting);
        return out;
    }

    State state() const { return state_; }
    // The last catch at the mouth (Event::Inserting): cm off the mouth's line, degrees off it.
    float caughtMouth() const { return caughtMouth_; }
    float caughtAlign() const { return caughtAlign_; }

    // equipment.txt (docs/EQUIPMENT-PERSISTENCE.md): a tanto that lay in the world when the game
    // saved, put back there after the load: from its sheath straight to Dropped, as if it had
    // fallen (its Fallen is set where it lay by the caller). Only from Stored; false otherwise.
    bool PlaceDropped() {
        if (state_ != State::Stored) return false;
        state_ = State::Dropped;
        turn_ = 0.0f;
        turnTime_ = def_.turnTime;
        fromGround_ = false;
        return true;
    }

private:
    // Back to its sheath's rest, with its numbers kept.
    void Reset() { *this = Draw{def_}; }

    void Drop(Output* out) {
        state_ = State::Dropped;
        turn_ = 0.0f;
        turnTime_ = def_.turnTime;
        fromGround_ = false;
        out->event = Event::Dropped;
    }

    void Back(Output* out) {
        if (state_ == State::Held) {
            out->event = Event::PutBack;  // turns back out of the hand first
        } else if (state_ == State::Sliding) {
            out->event = Event::PutBack;
            turn_ = 0.0f;
        }
        state_ = State::Returning;
    }

    weapon::SheatheDef def_;
    State state_ = State::Stored;
    float start_ = 0.0f;
    float startAt_[3] = {};  // the wrist at the take (DrawTravel)
    float travel_ = 0.0f;
    float turn_ = 0.0f;
    float turnTime_ = def_.turnTime;  // s into the hand: longer from the ground (its pull)
    bool fromGround_ = false;
    float escape_ = 0.0f;  // s its tip has been held at the mouth
    bool armed_ = false;   // away from the mouth (or kArmTime) since drawn or the sheath taken
    float heldFor_ = 0.0f;  // s all the way in the hand since then
    float magnet_ = 0.0f;   // cm drawn in by itself since it went in at the mouth
    float caughtMouth_ = 0.0f, caughtAlign_ = 0.0f;
};

// How much the drawn right hand is kept on its handle (0 to 1): from the take until it is
// free and turned into the hand, and on its way in, as the katana's anchor does (the owner,
// bout 152: "my hand slid right through it"). Eased in over kAnchorIn, out as it turns.
// The weapon system's one rule (DrawSheathe.h KeptOnHandle), on the tanto's numbers.
inline constexpr float kAnchorIn = kSheathe.anchorIn;  // s
inline weapon::DrawPhase PhaseOf(State s) {
    switch (s) {
        case State::Sliding: return weapon::DrawPhase::Sliding;
        case State::Held: return weapon::DrawPhase::Held;
        case State::Inserting: return weapon::DrawPhase::Inserting;
        case State::Returning: return weapon::DrawPhase::Returning;
        case State::Dropped: return weapon::DrawPhase::Dropped;
        case State::Stored: return weapon::DrawPhase::Stored;
    }
    return weapon::DrawPhase::Stored;
}
inline float AnchorWeight(State state, float turn, float was, float dt) {
    return weapon::KeptOnHandle(PhaseOf(state), turn, was, dt, kAnchorIn);
}

// --- Real hits -----------------------------------------------------------------------------
// The owner: it does damage, less than the katana, and has no finishers (the game's own
// moves: finisher, counter, execution). `scale` is tanto.txt's `damage`.
inline float HitAmount(float amount, float scale) {
    if (!std::isfinite(amount) || !std::isfinite(scale) || scale <= 0.0f) {
        return 0.0f;
    }
    return amount * std::fmin(scale, 2.0f);
}
// A thrust does `stab` of the katana's hit, a cut `damage` (tanto.txt). Bout 237: every stab
// was halved like a cut, then a third for the story battle and 1/2.5 for an Oni, so a solid
// stab took 1 to 3 of a brute's 200 health.
inline float HitAmount(float amount, float damage, float stab, bool thrust) {
    return HitAmount(amount, thrust ? stab : damage);
}
inline bool AllowsGameMove(bool tantoInHand) { return !tantoInHand; }

// --- The game's own assassinations: the tanto's alone (the owner, bout 219, 2026-12-06) ------
// "Mushin is being blocked by the assassination action. We have to make sure that
// assassinations can only happen with the Tanto in your hand. That way we can completely avoid
// this issue. When you're rushing through and you swing, all the momentum dies because you end
// up doing an assassination instead of slashing through the enemy."
// What made them [logs of bouts 213 to 219; static, build v1053.9.1110.1020]: every one of the
// 30 assassinations in the game folder's logs began 5 to 15 ms after the mod pressed X for
// Mushin's strike at an unaware enemy (the dive refused, X instead). The game's input
// dispatcher (+0xB22530) asks each of Jin's carried things in turn (sorted by their type,
// +0xB15280) to plan the pressed button through the evaluator (+0xB0EDD0). Near an unaware
// enemy the thing of type 5 (on no joint: the game's hidden tanto, whose moves are also the
// end-suffering 7C81438F87D68CB5) says yes with 0F2E52D49C0F3A98 or 0F2E52D4830016D5, the
// stealth kills, and takes the press before the katana (type 7) is asked. Refused, the
// dispatcher frees the plan, says "request failed" (+0xB15480) and goes on to the next thing
// with the press unused (it is used only on a yes, +0x5356B0): the katana's own X.
// So the mod's evaluate hook (FakeAttack.cpp) refuses every plan whose ability is of the
// stealth kills' family (the key's upper half, as 74BF0879 is the light combo's and C35806AF
// the counters') unless the tanto is in the player's hand, the mod starts an assassination
// itself (the tanto's neck touch, Kage-Kubi's `pair assassinate`), or no VR pose feeds the
// hands (flat play: the game's own rules).
inline constexpr uint32_t kAssassinationFamily = 0x0F2E52D4u;
inline constexpr int32_t kAssassinationThing = 5;  // the carried thing they start on (bout 219)
inline constexpr uint64_t kEndSufferingAbility = 0x7C81438F87D68CB5ull;  // on it too, never refused
inline bool IsGameAssassination(uint64_t ability) {
    return ability != 0 && static_cast<uint32_t>(ability >> 32) == kAssassinationFamily;
}

enum class AssassinVerdict : uint8_t {
    NotOne,       // not an assassination: the game decides
    TantoInHand,  // the game's assassination goes
    ModsOwn,      // the mod pressed for it (Kind::Assassination)
    NoHands,      // no VR pose feeds the hands: flat play keeps the game's rules
    Refused,      // the katana or an empty hand: the press goes on to the katana's X
};
inline AssassinVerdict JudgeGameAssassination(uint64_t ability, bool tantoInHand, bool modsOwn,
                                              bool handsPosed) {
    if (!IsGameAssassination(ability)) return AssassinVerdict::NotOne;
    if (tantoInHand) return AssassinVerdict::TantoInHand;
    if (modsOwn) return AssassinVerdict::ModsOwn;
    if (!handsPosed) return AssassinVerdict::NoHands;
    return AssassinVerdict::Refused;
}
inline const char* AssassinVerdictText(AssassinVerdict v) {
    switch (v) {
        case AssassinVerdict::NotOne: return "not an assassination";
        case AssassinVerdict::TantoInHand: return "allowed: the tanto is in the hand";
        case AssassinVerdict::ModsOwn: return "allowed: the mod's own (the tanto's neck touch or "
                                              "Kage-Kubi)";
        case AssassinVerdict::NoHands: return "allowed: no VR pose feeds the hands (flat play)";
        case AssassinVerdict::Refused: return "refused";
    }
    return "?";
}

// --- The assassination ----------------------------------------------------------------------
// Crouched, the tanto in the hand, its tip within `neck` cm of an unaware enemy's neck: the
// game's assassination button, once. Once for each approach: not again until the tip has been
// away from every neck (by kRearmExtra more) for kRearmMs, and never sooner than kCooldownMs
// after the last. Never on an enemy who is aware of Jin.
inline constexpr float kRearmExtra = 15.0f;
inline constexpr uint64_t kRearmMs = 500;
inline constexpr uint64_t kCooldownMs = 2500;

struct Foe {
    uint64_t id = 0;
    float neck = 1.0e9f;  // cm from the tanto's tip to his neck
    bool aware = true;    // unknown is aware
    bool alive = false;
    float extra = 0.0f;   // cm more reach for him (from behind: Sneak.h BehindExtra)
};

class AssassinGate {
public:
    // Returns the enemy to assassinate now, or 0. `armed`: crouched with the tanto in the
    // hand and assassinations on. `why`, if not null, gets why not (a literal).
    uint64_t Update(uint64_t now, bool armed, const Foe* foes, int count, float neck,
                    const char** why = nullptr) {
        const char* reason = "";
        float nearest = 1.0e9f;
        uint64_t best = 0;
        bool awareNear = false;
        for (int i = 0; i < count; ++i) {
            const Foe& f = foes[i];
            if (!f.alive || !std::isfinite(f.neck)) {
                continue;
            }
            const float reach = neck + (std::isfinite(f.extra) && f.extra > 0.0f ? f.extra : 0.0f);
            nearest = std::fmin(nearest, f.neck);
            if (f.neck <= reach && f.aware) {
                awareNear = true;
            }
            if (f.neck <= reach && !f.aware && (best == 0 || f.neck < bestNeck_)) {
                best = f.id;
                bestNeck_ = f.neck;
            }
        }
        if (nearest <= neck + kRearmExtra) {
            near_ = now;
        } else if (latched_ && (near_ == 0 || now - near_ >= kRearmMs)) {
            latched_ = false;  // the approach is over
        }
        uint64_t fire = 0;
        if (!armed) {
            reason = "not armed";
        } else if (latched_) {
            reason = "once an approach";
        } else if (last_ != 0 && now - last_ < kCooldownMs) {
            reason = "too soon";
        } else if (best == 0) {
            reason = awareNear ? "he is aware" : "no neck near";
        } else {
            fire = best;
            latched_ = true;
            last_ = now;
            near_ = now;
        }
        if (why) {
            *why = reason;
        }
        return fire;
    }

    bool latched() const { return latched_; }

private:
    bool latched_ = false;
    uint64_t near_ = 0;
    uint64_t last_ = 0;
    float bestNeck_ = 0.0f;
};

}  // namespace tsv::tanto
