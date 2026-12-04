#pragma once

// Heavy swings: a big, hard VR swing is Jin's heavy attack (Y on the pad), as an ordinary
// one is his light attack (X). The owner, 2026-12-03: "make heavy swings register as Y action
// or heavy attack like our default swing does a light attack". In the game Y breaks guards
// and staggers, and shieldmen and brutes need it. No game code here, so it can be tested on
// its own (heavy_swing_selftest).
//
// What a VR swing is told as, and what it does:
//   - The fake attack (FakeAttack.h) puts Jin's ability key into each foe's ring of incoming
//     attacks: kLightKey for every swing so far, kHeavyKey for a heavy one. A swing that
//     becomes heavy after enemies were told of it, and before its blade met anybody, is told
//     again with kHeavyKey (Retell).
//   - A heavy hit that lands does at least kHealthAtLeast of a firm cut, and wears his guard
//     as the game's heavy hits do (LandedBlock).
//   - A heavy swing that his guard stops wears it by BlockedWear, and breaks a shield's guard
//     at once (BreaksGuard), through the game's own guard break (Broken.h BreakingBlock).
// The switch: no_heavy_swing.txt turns all of it off (every swing is light again).

#include <cmath>
#include <cstddef>
#include <cstdint>
#include <cstdio>

#include "game/Broken.h"

namespace tsv::heavy {

// --- The game's keys -------------------------------------------------------------------------
// Rows of Jin's katana's ability table (def +0x350). The light opener is what X starts (bout
// 55). The heavy one is what Y starts: bout 59, 18:06:33, "input: Y pressed", then "JIN asks
// 522BABA1B8C7943C ... reason 118" and "move: JIN starts move key 522BABA1B8C7943C at enemy",
// his ring entries carrying it; bout 72, 09:04:18, Y again evaluated reason 118 with this key
// and his blocked hit took 41.25 of a 100-point guard.
inline constexpr uint64_t kLightKey = 0x790CCCB07CE20218ull;
inline constexpr uint64_t kHeavyKey = 0x522BABA1B8C7943Cull;
// The game plans Y with this input reason and the heavy key (bouts 59 and 72).
inline constexpr int kHeavyReason = 118;
// Bout 72: Y's first plan, from the drawn combat stance, started this ability; reason 118 with
// the heavy key was then evaluated from it. So a plan of the heavy key may need it current.
inline constexpr uint64_t kHeavyStart = 0xE23BFCF420BD392Full;

inline uint64_t KeyFor(bool heavy) { return heavy ? kHeavyKey : kLightKey; }

// --- What a heavy swing is -------------------------------------------------------------------
// From the cuts that landed in bouts 59 to 99 (382 cuts, 207 of them with the tip): the tip met
// them at 2,418 cm/s in the middle, 3,178 at the 75th percentile and 4,024 at the 90th; they
// had swept 162 cm in the middle (190 at the 75th) and the hand had moved 52 cm (42 at the
// 25th). Both hands held the hilt in 80 of them. A heavy swing is well above the middle:
//   - with both hands on the hilt, the owner's "strong two-hand swing" of bout 34 (the tip at
//     2,500 cm/s, RealHit's kStaggerSpeed), sweeping a whole cut (Swing.h kCut);
//   - with one hand, about the fastest tenth of the cuts, and a long sweep.
// Either way the hand itself must travel kHand: an arm that swings, not a flick of the wrist.
// Checked against those logs: 26 of the 207 tip hits are heavy (13 of them with both hands),
// and 36 to 60 of all 382 cuts (the speed where they met is a floor of the tip's fastest). So
// about one cut in eight is heavy, and the ordinary ones stay light. A thrust is never heavy:
// Y is a cut.
inline constexpr float kTwoHandSpeed = 2500.0f;  // cm/s, the tip's fastest in the stroke
inline constexpr float kTwoHandSweep = 120.0f;   // cm the tip got from where the stroke began
inline constexpr float kOneHandSpeed = 4000.0f;
inline constexpr float kOneHandSweep = 150.0f;
inline constexpr float kHand = 40.0f;            // cm the hand got from where it began

enum class Why : uint8_t {
    Heavy,   // it is one
    Thrust,  // a thrust is never heavy
    Slow,    // the tip was not fast enough
    Short,   // it did not sweep far enough
    Wrist,   // the hand hardly moved: a flick of the wrist
};

inline const char* Name(Why why) {
    switch (why) {
        case Why::Heavy: return "heavy";
        case Why::Thrust: return "a thrust";
        case Why::Slow: return "not fast enough";
        case Why::Short: return "too short";
        case Why::Wrist: return "only the wrist";
    }
    return "?";
}

struct Verdict {
    bool heavy = false;
    Why why = Why::Slow;
    float peak = 0.0f;   // cm/s, the tip's fastest in the stroke so far
    float swept = 0.0f;  // cm
    float hand = 0.0f;   // cm
    bool twoHands = false;
};

// `peak`, `swept` and `hand` as Swing.h keeps them for the stroke so far; `twoHands`: both
// hands held the hilt in it. Not a number is never heavy.
inline Verdict Judge(float peak, float swept, float hand, bool twoHands, bool thrust) {
    Verdict v;
    v.peak = std::isfinite(peak) ? peak : 0.0f;
    v.swept = std::isfinite(swept) ? swept : 0.0f;
    v.hand = std::isfinite(hand) ? hand : 0.0f;
    v.twoHands = twoHands;
    const float speed = twoHands ? kTwoHandSpeed : kOneHandSpeed;
    const float sweep = twoHands ? kTwoHandSweep : kOneHandSweep;
    v.why = thrust               ? Why::Thrust
            : !(v.peak >= speed) ? Why::Slow
            : !(v.swept >= sweep) ? Why::Short
            : !(v.hand >= kHand) ? Why::Wrist
                                 : Why::Heavy;
    v.heavy = v.why == Why::Heavy;
    return v;
}

// "4210 cm/s, 171 cm swept, both hands", for the log lines.
inline int Describe(const Verdict& v, char* out, size_t size) {
    return std::snprintf(out, size, "%.0f cm/s, %.0f cm swept, %s", v.peak, v.swept,
                         v.twoHands ? "both hands" : "one hand");
}

// One stroke's word, kept: a stroke that has been heavy stays heavy (its fastest, its sweep
// and the hand's travel only grow), and both hands count once they held the hilt in it.
class Latch {
public:
    // Each update of the swing (Swing.h): its number, whether it is active, and its stroke so
    // far. True only at the update in which this stroke becomes heavy.
    bool Update(uint32_t number, bool active, float peak, float swept, float hand,
                bool twoHands, bool thrust) {
        if (number != number_) {
            number_ = number;
            heavy_ = false;
            twoHands_ = false;
            verdict_ = Verdict{};
        }
        if (!active) {
            return false;
        }
        twoHands_ = twoHands_ || twoHands;
        const Verdict now = Judge(peak, swept, hand, twoHands_, thrust);
        if (heavy_) {
            return false;  // the verdict that made it heavy is kept
        }
        verdict_ = now;
        if (now.heavy) {
            heavy_ = true;
            return true;
        }
        return false;
    }

    // The stroke `number` is heavy (false for any other).
    bool HeavyIn(uint32_t number) const { return heavy_ && number == number_; }
    bool heavy() const { return heavy_; }
    uint32_t number() const { return number_; }
    // What made it heavy, or the latest word on it.
    const Verdict& verdict() const { return verdict_; }

    void Reset() { *this = Latch{}; }

private:
    uint32_t number_ = 0;
    bool heavy_ = false;
    bool twoHands_ = false;
    Verdict verdict_;
};

// Whether a fake attack that was told as the light one is told again as Jin's heavy attack:
// the swing became heavy after enemies were told of it, and its blade has met nobody yet
// (after a contact the foe already met it as it was told).
inline bool Retell(bool told, bool toldHeavy, bool heavyNow, bool met) {
    return told && !toldHeavy && heavyNow && !met;
}

// --- What a heavy swing does -----------------------------------------------------------------
// The damage of a heavy hit that lands: at least this much of what a firm cut does where it
// lands (Damage.h kFirm), and never less than it would do as a light one. Not more on top of
// the speed: at 1.5 to 3 times the weapon's damage on every hit, the player found Jin far too
// strong (Damage.h), so a heavy only lifts the slower of its hits.
inline constexpr float kHealthAtLeast = 1.25f;

inline float HealthAmount(float amount, float firm) {
    const float floor = std::isfinite(firm) ? firm * kHealthAtLeast : 0.0f;
    const float out = std::isfinite(amount) ? std::fmax(amount, floor) : floor;
    return out >= 1.0f ? out : 1.0f;
}

// Block damage, a share of the most block points he has (Broken.h): the game's own heavy hits
// that landed took 18.75 of a 75-point guard (RE-NOTES "Broken guards"), and Jin's Y that a
// 100-point guard stopped took 41.25 of it (bout 72). Real light hits take none.
inline constexpr float kLandedBlock = 0.25f;
inline constexpr float kBlockedBlock = 0.42f;

inline float LandedBlock(float most) {
    return std::isfinite(most) && most > 0.0f ? most * kLandedBlock : 0.0f;
}

// What a heavy swing his guard stopped wears: the game's heavy share, or what the light rule
// (Broken.h Wear) gives, whichever is more.
inline float BlockedWear(float most, float lightWear) {
    const float heavy = std::isfinite(most) && most > 0.0f ? most * kBlockedBlock : 0.0f;
    return std::isfinite(lightWear) && lightWear > heavy ? lightWear : heavy;
}

// Whether a heavy swing that his guard stopped breaks it: a shield's guard always (the game's
// Y breaks a shield's guard), any other when the wear leaves too little (Broken.h Breaks). A
// guard that is already broken, or a person with no block points, has nothing to break.
inline bool BreaksGuard(bool shield, const broken::Guard& guard, float wear) {
    if (!(guard.most > 0.0f) || !(guard.left > broken::kEmpty)) {
        return false;
    }
    return shield || broken::Breaks(guard, wear);
}

}  // namespace tsv::heavy
