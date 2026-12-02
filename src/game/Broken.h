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
// seconds recorded. Real swings do no block damage (their second amount is 0), so only
// the game's own attacks break a guard for now. A dead person also reads 0, and people who
// do not fight have no block points at all: neither is broken.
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

}  // namespace tsv::broken
