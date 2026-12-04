#pragma once

#include <cmath>
#include <cstdint>

// An enemy whose guard the game has broken. Each person has block points next to his
// health: the most at +0x197C and what is left at +0x1980 (the game's own debug name for
// it is "dmgstepcurblkp", see "Enemy targeting" in RE-NOTES.md). A hit's second amount
// (hit +0x98) takes them away: the game's heavy attacks do, and a blocked attack does
// (flags 03800041, no health lost). At 0 his guard is broken.
//
// What was recorded (hit_snaps.bin and state_snaps.bin of 2026-12-02, see "Broken guards"
// in RE-NOTES.md): a heavy attack with 62.5 of block damage took a swordsman from 50 to 0
// (07:53:09.75), it stayed 0 for the 1.4 s until the game's finisher killed him; partial
// heavy hits left 56.25, 46.25 and 37.5 of 75 or 100, and nothing refilled them in the
// seconds recorded. Real hits do no block damage (their second amount is 0); swings that
// his guard stops wear it down (Wear, below). A dead person also reads 0, and people who
// do not fight have no block points at all: neither is broken.
//
// When a hit's block damage reaches what is left of them, the game's damage step
// (+0x850CF0, at +0x854E37) takes its own guard-break branch: for people (type 14 to 17)
// who are not dead, it clears hit flag 0x20000000 and adds a tag that it then sends with
// event 0x7B (+0x85AF70) [static]. So a hit made by the mod with enough block damage
// should get the game's own guard break; that the stagger shows is not seen yet.
//
// Pure logic, tested in tests/native_climb_selftest.cpp.
namespace tsv::broken {

inline constexpr uintptr_t kHealth = 0x1974;     // float, as RealHit's
inline constexpr uintptr_t kMostBlock = 0x197C;  // float: his block points when whole
inline constexpr uintptr_t kBlock = 0x1980;      // float: what is left of them
inline constexpr float kEmpty = 0.01f;           // it reads exactly 0 when broken

struct Guard {
    float most = 0.0f;    // +0x197C
    float left = 0.0f;    // +0x1980
    float health = 0.0f;  // +0x1974
};

// The four floats as they lie from +0x1974: health, an unknown one (25 in every enemy
// recorded), the most, what is left.
inline Guard FromBytes(const float fields[4]) {
    return Guard{fields[2], fields[3], fields[0]};
}

inline bool IsBroken(const Guard& guard) {
    return std::isfinite(guard.most) && guard.most > 0.0f && std::isfinite(guard.left) &&
           guard.left <= kEmpty && std::isfinite(guard.health) && guard.health > 0.0f;
}

// guard_break.txt: a swing that his shield or weapon stops wears his block points down,
// by a share of the most he has: guards are 25 to 175 (bout 20, on Hard: 50, 75 and 175),
// and each should break in about three hard cuts. A slow blow takes kWearLeast of them and
// a hard one kWearMost; a stab drives a little more into it, and so do both hands on the
// hilt. A swing that leaves less than kBreakBelow of them breaks it.
//
// A swing that only wears the guard sets his block points through the game's own setter
// (+0x69E000), with no hit: a hit with no health damage still played his hit reaction (bout
// 19), not a block. The swing that breaks it is a hit with block damage enough for the
// game's own guard-break branch (BreakingBlock).
inline constexpr float kWearSlow = 1000.0f;  // cm/s where the blade meets, and slower
inline constexpr float kWearFast = 4000.0f;  // and faster
inline constexpr float kWearLeast = 0.14f;   // of the most
inline constexpr float kWearMost = 0.35f;
inline constexpr float kWearThrust = 1.25f;
inline constexpr float kWearTwoHands = 1.25f;
inline constexpr float kBreakBelow = 0.10f;  // of the most: less than this left breaks it

// Block damage for a swing that a guard of `most` block points stopped, or 0. `meant`: as
// fast as a hit the player meant (Swing.h); a touch wears nothing.
inline float Wear(float most, float speed, bool thrust, bool twoHands, bool meant) {
    if (!meant || !std::isfinite(speed) || !(speed > 0.0f) || !std::isfinite(most) ||
        !(most > 0.0f)) {
        return 0.0f;
    }
    float t = (speed - kWearSlow) / (kWearFast - kWearSlow);
    t = t < 0.0f ? 0.0f : (t > 1.0f ? 1.0f : t);
    float share = kWearLeast + (kWearMost - kWearLeast) * t;
    if (thrust) {
        share *= kWearThrust;
    }
    if (twoHands) {
        share *= kWearTwoHands;
    }
    return most * share;
}

// What the game's damage function leaves (+0x694180: block + damage, kept in 0..most).
inline float Left(const Guard& guard, float wear) {
    if (!std::isfinite(guard.left) || !std::isfinite(wear)) {
        return guard.left;
    }
    const float left = guard.left - (wear > 0.0f ? wear : 0.0f);
    return left > 0.0f ? (left < guard.most ? left : guard.most) : 0.0f;
}

// Whether this wear breaks his guard: it leaves less than kBreakBelow of a guard he has.
inline bool Breaks(const Guard& guard, float wear) {
    return guard.most > 0.0f && guard.left > kEmpty && std::isfinite(wear) && wear > 0.0f &&
           Left(guard, wear) < kBreakBelow * guard.most;
}

// The block damage of the hit that breaks it: at least what is left, as the game's guard
// break wants (+0x854E37), and at least the wear.
inline float BreakingBlock(const Guard& guard, float wear) {
    const float enough = guard.left + kBreakBelow * guard.most;
    return wear > enough ? wear : enough;
}

}  // namespace tsv::broken
