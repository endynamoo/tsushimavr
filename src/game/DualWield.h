#pragma once

// Either blade in either hand, held either way (docs/DUAL-WIELD.md). No game code here, so it
// can be tested on its own (dual_wield_selftest).
//
// The owner, 2026-12-06: "Make sure both weapons can be held both ways, so reverse grip and
// forward grip. That way, if you want to dual wield them in any kind of way, you can. And you
// should be able to block and attack with either one."
//
// What is here, as numbers:
//   - dual_wield.txt (Config, Parse).
//   - Which way a blade is held (Grip): FORWARD, its blade out of the thumb's side of the fist
//     (the katana's grip until now), or REVERSE, out of the little finger's side (the tanto's
//     grip until now, bout 155). Chosen as it is TAKEN, by how the hand lies along its handle
//     (ChooseGrip: the thumb toward its guard is forward, toward its pommel reverse), else the
//     blade's own way; turned over while held by a quick roll of the wrist (RollFlip).
//   - The katana's grip frame from EITHER hand's joint (GripFrame): the right hand's is the
//     game's own (hilt::SwordFromHand); the left hand's is the game's own two-hand grip of the
//     left hand (hilt::kLeftWrist and its fingers and thumb, 208 samples on 2026-12-01), slid up
//     the hilt to where the right hand holds it alone. Every blade's frame is made from it
//     (HeldBlade.h FromHand), so a blade in the left hand turns with the left hand.
//   - Which hand's blade is the one the full real-hit path follows (MainSide), and who may take
//     what (Holds, MayTake): each thing in one hand at most, each hand one thing.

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
//   noflip            no wrist-roll flip (the grip is still chosen as each blade is taken)
//   nogripchoice      each blade is taken in its own grip (the katana forward, the tanto
//                     reverse); the flip still turns it over
//   noleft            no blade in the left hand (the left keeps the scabbard and the sheath)
//   flip_angle <deg>  how far the wrist must roll for a flip (90 to 200; 140)
//   flip_time <s>     within how long (0.1 to 1; 0.4)
//   flip_still <cm/s> the hand's own speed over the roll at most (20 to 400; 100): a roll in a
//                     swing is no flip
//   flip_rest <s>     after a flip, the next no sooner (0.2 to 3; 0.8)
//   grip_axis <cos>   how clearly along the handle the hand must lie for its way to choose the
//                     grip at the take (0 to 1; 0.5, 60 degrees); less: the blade's own grip
//   pass <cm>         the other hand's grip this near a held blade's handle takes it over
//                     (4 to 30; 12)
struct Config {
    bool exists = false;
    bool on = true;
    bool flip = true;
    bool gripChoice = true;
    bool left = true;
    float flipAngle = 140.0f;  // degrees
    float flipTime = 0.4f;     // s
    float flipStill = 100.0f;  // cm/s
    float flipRest = 0.8f;     // s
    float gripAxis = 0.5f;     // cos
    float pass = 12.0f;        // cm
};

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
        } else if (w == "noflip") {
            c.flip = false;
        } else if (w == "nogripchoice") {
            c.gripChoice = false;
        } else if (w == "noleft") {
            c.left = false;
        } else if (w == "flip_angle") {
            number(i + 1, 90.0f, 200.0f, &c.flipAngle);
        } else if (w == "flip_time") {
            number(i + 1, 0.1f, 1.0f, &c.flipTime);
        } else if (w == "flip_still") {
            number(i + 1, 20.0f, 400.0f, &c.flipStill);
        } else if (w == "flip_rest") {
            number(i + 1, 0.2f, 3.0f, &c.flipRest);
        } else if (w == "grip_axis") {
            number(i + 1, 0.0f, 1.0f, &c.gripAxis);
        } else if (w == "pass") {
            number(i + 1, 4.0f, 30.0f, &c.pass);
        }
    }
    return c;
}

// For the log: "ON (flip by a wrist roll of 140 deg in 0.40 s under 100 cm/s; ...)".
inline void Describe(const Config& c, char* out, size_t size) {
    if (!c.on) {
        std::snprintf(out, size, "off%s", c.exists ? " (dual_wield.txt says off)" : "");
        return;
    }
    char flip[96];
    if (c.flip) {
        std::snprintf(flip, sizeof(flip), "flip by a wrist roll of %.0f deg in %.2f s under %.0f cm/s",
                      c.flipAngle, c.flipTime, c.flipStill);
    } else {
        std::snprintf(flip, sizeof(flip), "no flip");
    }
    std::snprintf(out, size, "ON (%s; %s; %s)%s", flip,
                  c.gripChoice ? "the grip chosen by the hand's way at the take" : "each blade's own grip",
                  c.left ? "blades in the left hand too" : "no blade in the left hand",
                  c.exists ? "" : " (no dual_wield.txt: the defaults)");
}

// --- The grip ------------------------------------------------------------------------------
enum class Grip : uint8_t { Forward, Reverse };

inline const char* GripName(Grip g) { return g == Grip::Reverse ? "REVERSE" : "FORWARD"; }
inline Grip Flipped(Grip g) { return g == Grip::Reverse ? Grip::Forward : Grip::Reverse; }

// Which way a hand takes a blade: by how the fist lies along its handle. `handWay` is where a
// blade held FORWARD in that hand would point (GripFrame's +Z), `bladeWay` the blade's own +Z
// (its handle to its tip), both unit, in one space. Their dot at least `axis`: forward (the
// thumb toward its guard); at most -`axis`: reverse (the thumb toward its pommel); between,
// the hand lies across it and says nothing: `own`, the blade's own grip. `dot` gets the dot
// (NAN when unknown).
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
inline bool GripFrame(int side, const float hand[16], float slide, float out[16]) {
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

// The hand on a blade's grip frame (the inverse of GripFrame): where the hand of `side` goes
// to hold a blade whose grip frame is `frame` (the drawn hand kept on a handle as it slides).
inline bool HandOnFrame(int side, const float frame[16], float slide,
                        nativearms::HandTarget* out) {
    if (side != 0) {
        return hilt::Grip(frame, slide, out);
    }
    const float s = std::fmax(hilt::kLowest, std::fmin(0.0f, std::isfinite(slide) ? slide : 0.0f));
    return hilt::LeftGrip(frame, LeftAloneSlide(s), 0.0f, out);
}

// --- The flip: a quick roll of the wrist -----------------------------------------------------
// The wrist rolled (round the forearm: the hand's fingers' way) by `flipAngle` or more within
// `flipTime`, while the hand itself moved slower than `flipStill` on average over that time,
// and not within `flipRest` of the last flip. Either way round. A roll that large is near all a
// wrist can turn (pronation and supination together), so it is not made by accident; a roll
// in a swing moves the hand far faster than `flipStill`.
class RollFlip {
public:
    struct Output {
        bool flip = false;
        float rolled = 0.0f;   // degrees, the most within the time (signed)
        float within = 0.0f;   // s it took
        float speed = 0.0f;    // the hand's average cm/s over it
        bool nearMiss = false; // rolled at least 2/3 of the way, but no flip (for the log)
        const char* why = "";  // why a near miss was no flip
    };

    void Reset() {
        count_ = 0;
        next_ = 0;
        known_ = false;
        rest_ = 0.0f;
    }

    // `thumb` and `fingers`: the hand's (unit, any one space), `wrist` its place (cm), `dt` s.
    Output Update(const Config& c, const float fingers[3], const float thumb[3],
                  const float wrist[3], float dt) {
        Output out;
        if (!(dt > 0.0f) || dt > 0.25f || !Finite(fingers) || !Finite(thumb) || !Finite(wrist)) {
            Reset();
            return out;
        }
        time_ += dt;
        rest_ = std::fmax(0.0f, rest_ - dt);
        float across[3];
        if (!Across(fingers, thumb, across)) {
            known_ = false;
            return out;
        }
        float step = 0.0f;
        if (known_) {
            // The last thumb across the forearm, laid in the plane across the forearm now.
            float last[3];
            if (Across(fingers, was_, last)) {
                float cross[3];
                nativearms::Cross(last, across, cross);
                step = std::atan2(nativearms::Dot(cross, fingers), nativearms::Dot(last, across)) *
                       57.2957795f;
            }
        }
        std::memcpy(was_, across, sizeof(was_));
        known_ = true;
        angle_ += std::isfinite(step) ? step : 0.0f;
        Sample& s = ring_[next_];
        s.time = time_;
        s.angle = angle_;
        std::memcpy(s.at, wrist, sizeof(s.at));
        next_ = (next_ + 1) % kRing;
        count_ = count_ < kRing ? count_ + 1 : kRing;
        // The largest roll from any sample within the time to now, and the hand's path then.
        float best = 0.0f, took = 0.0f, path = 0.0f, bestPath = 0.0f;
        const float window = std::isfinite(c.flipTime) ? c.flipTime : 0.4f;
        for (int i = 1; i < count_; ++i) {
            const Sample& a = ring_[(next_ - 1 - i + 2 * kRing) % kRing];
            const Sample& b = ring_[(next_ - i + 2 * kRing) % kRing];  // the one after a
            if (time_ - a.time > window) {
                break;
            }
            path += std::hypot(b.at[0] - a.at[0], b.at[1] - a.at[1], b.at[2] - a.at[2]);
            const float rolled = angle_ - a.angle;
            if (std::fabs(rolled) > std::fabs(best)) {
                best = rolled;
                took = time_ - a.time;
                bestPath = path;
            }
        }
        out.rolled = best;
        out.within = took;
        out.speed = took > 0.0f ? bestPath / took : 0.0f;
        const bool enough = std::fabs(best) >= c.flipAngle;
        const bool still = out.speed <= c.flipStill;
        if (enough && still && rest_ <= 0.0f) {
            out.flip = true;
            rest_ = c.flipRest;
            // Start again: the same roll is never counted twice.
            count_ = 0;
            next_ = 0;
            return out;
        }
        if (std::fabs(best) >= c.flipAngle * (2.0f / 3.0f) && !out.flip) {
            out.nearMiss = true;
            out.why = !enough ? "not far enough" : !still ? "the hand moved too fast (a swing)"
                                                       : "too soon after the last flip";
        }
        return out;
    }

private:
    static constexpr int kRing = 96;  // 0.4 s at up to 240 images a second
    struct Sample {
        float time = 0.0f;
        float angle = 0.0f;
        float at[3] = {};
    };
    static bool Finite(const float v[3]) { return std::isfinite(v[0] + v[1] + v[2]); }
    // `v` across the forearm `along` (unit), made unit; false along it.
    static bool Across(const float along[3], const float v[3], float out[3]) {
        const float d = nativearms::Dot(v, along);
        for (int k = 0; k < 3; ++k) {
            out[k] = v[k] - along[k] * d;
        }
        return nativearms::Normalize(out);
    }
    Sample ring_[kRing];
    int count_ = 0;
    int next_ = 0;
    float time_ = 0.0f;
    float angle_ = 0.0f;
    float was_[3] = {};
    bool known_ = false;
    float rest_ = 0.0f;
};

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
