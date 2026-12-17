#pragma once

// Either blade in either hand, held either way (docs/DUAL-WIELD.md). No game code here, so it
// can be tested on its own (dual_wield_selftest).
//
// The owner, 2026-12-06: "Make sure both weapons can be held both ways, so reverse grip and
// forward grip. That way, if you want to dual wield them in any kind of way, you can. And you
// should be able to block and attack with either one."
//
// And later the same evening, in the headset (2026-12-06): "Katana reverse grip should be good
// at defense but it's currently not. Rolling it over isn't the way I want to handle the grip
// flipping, let's just do the classic: the way you grabbed it is the way it comes out. Left
// hand pulls it out in reverse grip by default, then you can toss it to your other hand, and
// vice versa with the tanto."
//
// What is here, as numbers:
//   - dual_wield.txt (Config, Parse).
//   - Which way a blade is held (Grip): FORWARD, its blade out of the thumb's side of the fist
//     (the katana's grip in the right hand), or REVERSE, out of the little finger's side (the
//     tanto's grip, bout 155, and the katana's in the left hand). Decided ONLY as it is taken
//     (a draw, a pass, a catch, a pick-up), by how the hand lies along its handle (ChooseGrip:
//     the thumb toward its guard is forward, toward its pommel reverse), else that hand's own
//     way for that blade (heldblade::OwnGrip). Never turned over while it is held (the wrist
//     roll flip of the first build is gone).
//   - The left hand on the katana's hilt in its scabbard, told from the same hand on the
//     scabbard's mouth (LeftFistOnHilt): its fist lies along the hilt, below the guard.
//   - The toss (IsToss, Catches): a blade let go flies with the drop's physics, and a free hand
//     whose grip is down catches it when its handle comes within `catch` cm.
//   - The katana's grip frame from EITHER hand's joint (GripFrame): the right hand's is the
//     game's own (hilt::SwordFromHand); the left hand's is the game's own two-hand grip of the
//     left hand (hilt::kLeftWrist and its fingers and thumb, 208 samples on 2026-12-01), slid up
//     the hilt to where the right hand holds it alone. Every blade's frame is made from it
//     (HeldBlade.h FromHand), so a blade in the left hand turns with the left hand.
//   - Which blade is the one the full real-hit path follows (FirstBlade), and who may take
//     what (Holds, MayTake): each thing in one hand at most, each hand one thing.

#include <atomic>
#include <cctype>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>

#include "game/HiltAnchor.h"
#include "game/NativeArms.h"
#include "game/NativeDraw.h"
#include "game/NativeSword.h"

namespace tsv::dualwield {

// --- dual_wield.txt -----------------------------------------------------------------------
// No file: ON with these defaults. Words on any line, a number after those that take one:
//   off               none of it: the katana forward in the right hand, the tanto reverse in
//                     the right hand, as before
//   nogripchoice      each blade is taken in that hand's own grip (the katana forward in the
//                     right hand and reverse in the left, the tanto reverse)
//   noleft            no blade in the left hand (the left keeps the scabbard and the sheath)
//   notoss            a blade let go is never caught: it falls (a pick-up still takes it)
//   grip_axis <cos>   how clearly along the handle the hand must lie for its way to choose the
//                     grip at the take (0 to 1; 0.5, 60 degrees); less: that hand's own grip
//   pass <cm>         the other hand's grip this near a held blade's handle takes it over
//                     (4 to 30; 12)
//   catch <cm>        a free hand whose grip is down catches a blade in the air whose handle
//                     comes this near its wrist (10 to 40; 25)
//   catch_time <s>    for this long after it was let go (0.3 to 3; 1.5)
//   flip_spin <rad/s> a blade tossed with at least this much spin is caught in the OTHER grip
//                     from the one it left the hand in (0 to 50; 4; 0 never). The owner, bout 230:
//                     "When people throw it up and they twist their hands and they try to grab
//                     it, just automatically assume they're just trying to reverse their grip."
//   nopinch           no second blade pinched in a hand that holds one (Pinch below); one
//                     press still takes one blade
//   left_roll <deg>   turns a blade in the LEFT hand about its own handle (-180 to 180; -90).
//                     The left hand's frame is the game's two-hand left grip, which sits about a
//                     quarter turn from the right hand's solo grip (owner, bout 230, 2026-12-08:
//                     "the left hand needs to have the same katana angle orientation as the
//                     right hand ... about 90 degrees apart"). The default is -90: the owner, bout
//                     232, set -90 live (90 needed another 180 degrees); 0 is the old frame.
// The words of the wrist-roll flip (noflip, flip_angle, flip_time, flip_still, flip_rest) are
// read and do nothing: there is no flip any more (the owner, 2026-12-06).
struct Config {
    bool exists = false;
    bool on = true;
    bool gripChoice = true;
    bool left = true;
    bool toss = true;
    float gripAxis = 0.5f;     // cos
    float pass = 12.0f;        // cm
    float catchReach = 25.0f;  // cm
    float catchTime = 1.5f;    // s
    float leftRoll = -90.0f;   // degrees, about the handle (GripFrame's +Z)
    float flipSpin = 1.76f;    // rad/s: a toss spun this hard is caught in the other grip (owner 2026-12-17: 20% easier than 2.2; 3.3 before that; plain tosses 0.5-3.0)
    bool pinch = true;         // a second blade pinched in the hand that holds the first
};


// left_roll as read last (dual_wield.txt), for GripFrame and HandOnFrame. Set by the reader.
inline std::atomic<float> g_leftRoll{-90.0f};

// Turns `m`'s X and Y rows about its own Z row (the handle) by `degrees`; Z and the place stay.
inline void RollAboutZ(float m[16], float degrees) {
    if (!std::isfinite(degrees) || degrees == 0.0f) {
        return;
    }
    const float r = degrees * 0.017453292f;
    const float c = std::cos(r), s = std::sin(r);
    for (int i = 0; i < 3; ++i) {
        const float x = m[i], y = m[4 + i];
        m[i] = c * x + s * y;
        m[4 + i] = -s * x + c * y;
    }
}

inline Config Parse(bool exists, const std::string& text) {
    Config c;
    c.exists = exists;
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
        if (w == "off") {
            c.on = false;
        } else if (w == "on") {
            c.on = true;
        } else if (w == "nogripchoice") {
            c.gripChoice = false;
        } else if (w == "noleft") {
            c.left = false;
        } else if (w == "notoss") {
            c.toss = false;
        } else if (w == "nopinch") {
            c.pinch = false;
        } else if (w == "grip_axis") {
            number(i + 1, 0.0f, 1.0f, &c.gripAxis);
        } else if (w == "pass") {
            number(i + 1, 4.0f, 30.0f, &c.pass);
        } else if (w == "catch") {
            number(i + 1, 10.0f, 40.0f, &c.catchReach);
        } else if (w == "catch_time") {
            number(i + 1, 0.3f, 3.0f, &c.catchTime);
        } else if (w == "flip_spin") {
            number(i + 1, 0.0f, 50.0f, &c.flipSpin);
        } else if (w == "left_roll") {
            number(i + 1, -180.0f, 180.0f, &c.leftRoll);
        }
    }
    return c;
}

// For the log: "ON (the grip by the hand's way at the take; ...)".
inline void Describe(const Config& c, char* out, size_t size) {
    if (!c.on) {
        std::snprintf(out, size, "off%s", c.exists ? " (dual_wield.txt says off)" : "");
        return;
    }
    char toss[96];
    if (c.toss) {
        std::snprintf(toss, sizeof(toss), "a blade let go caught by a free gripping hand within %.0f cm for %.1f s",
                      c.catchReach, c.catchTime);
    } else {
        std::snprintf(toss, sizeof(toss), "no toss");
    }
    std::snprintf(out, size, "ON (%s; %s; %s; the left hand's blade turned %.0f deg; no flip while held; %s)%s",
                  c.gripChoice ? "the grip by the hand's way at the take" : "each hand's own grip",
                  c.left ? "blades in the left hand too" : "no blade in the left hand", toss, c.leftRoll,
                  c.pinch ? "the trigger pinches the tanto beside a held katana" : "no pinch",
                  c.exists ? "" : " (no dual_wield.txt: the defaults)");
}

// --- The grip ------------------------------------------------------------------------------
enum class Grip : uint8_t { Forward, Reverse };

// The grip a tossed blade is caught in: the other one from its grip at the release when the
// toss spun at least `flipSpin` rad/s (flipSpin > 0), else what the hand's way chose (`chosen`).
inline Grip CatchGrip(Grip chosen, Grip atRelease, float spin, float flipSpin) {
    if (flipSpin > 0.0f && std::isfinite(spin) && spin >= flipSpin) {
        return atRelease == Grip::Forward ? Grip::Reverse : Grip::Forward;
    }
    return chosen;
}

inline const char* GripName(Grip g) { return g == Grip::Reverse ? "REVERSE" : "FORWARD"; }
inline Grip Flipped(Grip g) { return g == Grip::Reverse ? Grip::Forward : Grip::Reverse; }

// Which way a hand takes a blade: by how the fist lies along its handle. `handWay` is where a
// blade held FORWARD in that hand would point (GripFrame's +Z), `bladeWay` the blade's own +Z
// (its handle to its tip), both unit, in one space. Their dot at least `axis`: forward (the
// thumb toward its guard); at most -`axis`: reverse (the thumb toward its pommel); between,
// the hand lies across it and says nothing: `own`, that hand's own grip for that blade
// (heldblade::OwnGrip: the katana forward in the right hand and reverse in the left, the tanto
// reverse). `dot` gets the dot (NAN when unknown). The classic rule (the owner, 2026-12-06):
// "the way you grabbed it is the way it comes out"; it is only asked at a take.
inline Grip OwnGripOf(bool tanto, int side) {
    return tanto || side == 0 ? Grip::Reverse : Grip::Forward;
}
inline Grip ChooseGrip(const float* handWay, const float* bladeWay, Grip own, float axis,
                       float* dot = nullptr) {
    float d = NAN;
    if (handWay && bladeWay) {
        d = nativearms::Dot(handWay, bladeWay);
    }
    if (dot) {
        *dot = d;
    }
    if (!std::isfinite(d) || !std::isfinite(axis)) {
        return own;
    }
    return d >= axis ? Grip::Forward : d <= -axis ? Grip::Reverse : own;
}

// --- Either hand's joint and the katana's grip frame from it ---------------------------------
// A hand's joint from a hand target (NativeArms.h): the right one as hilt::HandJoint (X back
// along the fingers, Z the thumb), the left one as joint 513 (X along the fingers, Z away from
// the thumb), as PoseJinArms builds it.
inline bool HandJoint(int side, const nativearms::HandTarget& hand, float out[16]) {
    if (side != 0) {
        return hilt::HandJoint(hand, out);
    }
    float x[3] = {hand.fingers[0], hand.fingers[1], hand.fingers[2]};
    float z[3], y[3];
    const float along = nativearms::Dot(hand.thumb, x);
    for (int k = 0; k < 3; ++k) {
        z[k] = -(hand.thumb[k] - x[k] * along);
    }
    if (!nativearms::Normalize(x) || !nativearms::Normalize(z)) {
        return false;
    }
    nativearms::Cross(z, x, y);
    for (int k = 0; k < 3; ++k) {
        out[k] = x[k];
        out[4 + k] = y[k];
        out[8 + k] = z[k];
        out[12 + k] = hand.wrist[k];
    }
    out[3] = out[7] = out[11] = 0.0f;
    out[15] = 1.0f;
    return nativesword::Rigid(out);
}

// How far up the hilt the left hand's two-hand grip slides to hold it alone, where the right
// hand would (the middle of its fingers at hilt::Middle(slide)): the left grip's fingers hold
// from Z -15.1 to -9.2.
inline constexpr float kLeftMiddle = 0.5f * (-15.1f + -9.2f);
inline float LeftAloneSlide(float slide) { return hilt::Middle(slide) - kLeftMiddle; }

// The katana held FORWARD `slide` along its hilt by a hand whose joint is `hand` (side 1 the
// right, 0 the left), in the same space as `hand`. The right is the game's own grip; the left
// is the game's two-hand grip of the left hand, alone where the right would hold.
// HandGripFrame is that grip as the hand closes it, before dual_wield.txt's left_roll (a turn of
// a BLADE round its own axis, for its edge): what a round thing held like the hilt uses (the
// tanto's sheath, Weapon.h ScabbardInHand).
inline bool HandGripFrame(int side, const float hand[16], float slide, float out[16]) {
    if (side != 0) {
        return hilt::SwordFromHand(hand, slide, out);
    }
    constexpr float kIdentity[16] = {1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1};
    if (!std::isfinite(slide)) {
        return false;
    }
    const float s = std::fmax(hilt::kLowest, std::fmin(0.0f, slide));
    nativearms::HandTarget grip{};
    float joint[16];
    return hilt::LeftGrip(kIdentity, LeftAloneSlide(s), 0.0f, &grip) &&
           HandJoint(0, grip, joint) && nativesword::Carry(kIdentity, joint, hand, out);
}

inline bool GripFrame(int side, const float hand[16], float slide, float out[16]) {
    if (!HandGripFrame(side, hand, slide, out)) {
        return false;
    }
    if (side == 0) {
        RollAboutZ(out, g_leftRoll.load(std::memory_order_relaxed));
    }
    return true;
}

// The hand on a blade's grip frame (the inverse of GripFrame): where the hand of `side` goes
// to hold a blade whose grip frame is `frame` (the drawn hand kept on a handle as it slides).
inline bool HandOnFrame(int side, const float frame[16], float slide,
                        nativearms::HandTarget* out) {
    if (side != 0) {
        return hilt::Grip(frame, slide, out);
    }
    const float s = std::fmax(hilt::kLowest, std::fmin(0.0f, std::isfinite(slide) ? slide : 0.0f));
    float unrolled[16];
    for (int i = 0; i < 16; ++i) {
        unrolled[i] = frame[i];
    }
    RollAboutZ(unrolled, -g_leftRoll.load(std::memory_order_relaxed));
    return hilt::LeftGrip(unrolled, LeftAloneSlide(s), 0.0f, out);
}

// --- What each hand holds -------------------------------------------------------------------
enum class Item : uint8_t { None, Katana, Tanto, Scabbard, Sheath, Other };

inline const char* ItemName(Item i) {
    switch (i) {
        case Item::Katana: return "the katana";
        case Item::Tanto: return "the tanto";
        case Item::Scabbard: return "the katana's scabbard";
        case Item::Sheath: return "the tanto's sheath";
        case Item::Other: return "something else";
        default: return "nothing";
    }
}

inline const char* SideName(int side) { return side == 0 ? "left" : "right"; }

struct Holds {
    Item hand[2] = {Item::None, Item::None};  // left, right
};

// A hand may take a thing if it holds nothing and the other hand does not hold that thing.
// The left hand may take a blade only with `left` (dual_wield.txt's noleft keeps it off).
inline bool MayTake(const Holds& h, int side, Item item, bool left = true) {
    if (side < 0 || side > 1 || item == Item::None) {
        return false;
    }
    if (h.hand[side] != Item::None && h.hand[side] != item) {
        return false;
    }
    if (h.hand[1 - side] == item) {
        return false;
    }
    if (side == 0 && !left && (item == Item::Katana || item == Item::Tanto)) {
        return false;
    }
    return true;
}

// The other hand takes a held blade over (the pass): its grip goes down (`pressed`, this
// image) within `reach` cm of the blade's handle (`distance`, from its wrist to the middle of
// the fingers' place on it), and that hand holds nothing.
inline bool PassTo(bool pressed, float distance, float reach, bool otherEmpty) {
    return pressed && otherEmpty && std::isfinite(distance) && distance >= 0.0f &&
           distance <= reach;
}

// --- The left hand drawing the katana from its scabbard ---------------------------------------
// The left hand holds the scabbard by its mouth for the right hand's draw (NativeDraw.h
// kGrab[0], its wrist up to 24 cm from there), and that place is within reach of the hilt too
// (its wrist up to 20 cm), so the wrist alone cannot tell which it takes: the first build left
// the left hand's draw out for that. Its FIST can: on the scabbard's mouth it lies past the
// guard (the mouth is at the guard), on the hilt between the pommel and the guard. `fist` is
// the middle of its fingers (where GripFrame(0, ...) puts hilt::Middle(0)), in the space of
// the katana in its scabbard (joint 637's: the guard at 9, the hilt's end at -20). On the
// hilt: along it from 3 cm past its end up to the guard, and within kFistOff of its line.
// `along` and `off` get the numbers (for the log).
inline constexpr float kHiltGuard = 9.0f;  // BladeTouch.h kAlong[2]
inline constexpr float kFistOff = 10.0f;   // cm: half a fist and the hilt, and the tracking
inline bool LeftFistOnHilt(const float fist[3], float* along = nullptr, float* off = nullptr) {
    const float a = fist[2];
    const float o = std::hypot(fist[0], fist[1]);
    if (along) {
        *along = a;
    }
    if (off) {
        *off = o;
    }
    return std::isfinite(a) && std::isfinite(o) && a >= hilt::kBottom - 3.0f && a < kHiltGuard &&
           o <= kFistOff;
}

// Where along the hilt the left hand holds, alone, from its fist's place along it (as
// GripFrame's `slide`: its fingers' middle at hilt::Middle(slide)).
inline float LeftSlideOnHilt(float along) {
    if (!std::isfinite(along)) {
        return 0.0f;
    }
    return std::fmax(hilt::kLowest, std::fmin(0.0f, along - hilt::Middle(0.0f)));
}

// --- The toss: a blade let go, caught by the other hand -----------------------------------------
// The owner, 2026-12-06: "then you can toss it to your other hand, and vice versa with the
// tanto". A blade let go flies with the drop's physics (NativeDrop.h Fallen, or whatever
// stands in for it: only its being in the air, its handle's distance and its place are asked).
// A free hand whose grip is down catches it while it is in the air, if its handle comes within
// `reach` cm of that hand's wrist, at most `window` s after it was let go. The grip may have
// gone down before (the owner: "or simply let go while the other hand is within ~25 cm and
// gripping"). The caught blade's grip is decided by how that hand meets its handle
// (ChooseGrip), as at any take. A toss that is missed falls on as any drop.
inline bool Catches(bool flying, float age, float window, bool gripDown, bool free,
                    float distance, float reach) {
    return flying && gripDown && free && std::isfinite(age) && age >= 0.0f && age <= window &&
           std::isfinite(distance) && distance >= 0.0f && distance <= reach;
}

// Whether a blade let go is a TOSS toward the other hand (for the log: a toss nothing caught is
// "missed"; a blade only let go is a drop): it leaves at kTossSpeed or more within 45 degrees
// of the way from its handle to the other hand's wrist, that wrist within kTossFar; or that
// hand already grips within `reach` of its handle. `velocity` cm/s, places in one space (cm).
inline constexpr float kTossSpeed = 40.0f;  // cm/s
inline constexpr float kTossFar = 90.0f;    // cm
inline bool IsToss(const float velocity[3], const float handle[3], const float other[3],
                   bool otherGrips, float reach) {
    const float to[3] = {other[0] - handle[0], other[1] - handle[1], other[2] - handle[2]};
    const float apart = std::hypot(to[0], to[1], to[2]);
    if (!std::isfinite(apart)) {
        return false;
    }
    if (otherGrips && apart <= reach) {
        return true;
    }
    const float speed = std::hypot(velocity[0], velocity[1], velocity[2]);
    if (!(speed >= kTossSpeed) || !(apart <= kTossFar) || !(apart > 1.0e-3f)) {
        return false;
    }
    const float toward = (velocity[0] * to[0] + velocity[1] * to[1] + velocity[2] * to[2]) /
                         (speed * apart);
    return toward >= 0.7071f;
}

// --- Two blades in one hand: the pinch ------------------------------------------------------
// The owner, bout 230 (12:02:01.923: one right press drew the katana from its scabbard AND force
// pulled the tanto, both into the right hand): he likes it, as a feature, made deliberate.
// captures/TWO-BLADES-ONE-HAND-RESEARCH-2026-12-08.md.
//   - One press takes one blade (OnePressOneTake): a press that took the katana into a hand
//     takes nothing else into that hand.
//   - The gesture (PinchTakes): a hand that holds the katana, its grip down, pulls its TRIGGER
//     with the tanto in its reach (its handle on the belt within tanto.txt `reach`; on the
//     ground or in the air within the pull's reach, pointed at beyond 45 cm): the tanto comes
//     into the same fist, pinched beside the katana's handle (HeldBlade.h PinchOffset).
//   - It is held in the OTHER grip from the katana's (PinchGrip): one blade up, one down, so
//     they never cross.
//   - It stays while that hand's grip AND trigger are down (PinchHolds): let the trigger go and
//     it falls (or is thrown); let the grip go and both go. The other hand's grip at its handle
//     takes it over (the pass); the katana is the first blade, the pinched tanto the second.
inline Grip PinchGrip(Grip first) { return Flipped(first); }

inline bool OnePressOneTake(int katanaTakenBy, int tantoTakenBy) {
    return !(katanaTakenBy >= 0 && katanaTakenBy == tantoTakenBy);
}

// `holder` the hand that holds the katana (-1 none), `justTaken` it came into that hand this
// image (the press that took it is not a pinch), `grip` and `triggerPressed` that hand's, `left`
// dual_wield.txt's (no blade in the left hand without it), `inReach` the tanto is in that hand's
// reach to take.
inline bool PinchTakes(bool on, int holder, bool justTaken, bool grip, bool triggerPressed,
                       bool left, bool inReach) {
    return on && (holder == 1 || (holder == 0 && left)) && !justTaken && grip && triggerPressed &&
           inReach;
}

inline bool PinchHolds(bool grip, bool trigger) { return grip && trigger; }

// Which held blade is the first (RealHit.cpp's first track, with the enemies told of its
// swings, the heavy swing and the game's finishers; the one that stops at walls and Jin): the
// katana whenever it is in a hand, whichever (the tanto has no finishers anyway), else the
// tanto. The other has the second track (its own swing and cuts, no telling, no game move).
// The first blade is chosen by what is held, not by the hand, so that a blade turning into one
// hand never takes the first track from the one in the other for a moment.
enum class First : uint8_t { None, Katana, Tanto };
inline First FirstBlade(bool katanaHeld, bool tantoHeld) {
    return katanaHeld ? First::Katana : tantoHeld ? First::Tanto : First::None;
}

}  // namespace tsv::dualwield
