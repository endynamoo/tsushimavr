#pragma once

// How long the virtual pad holds LB for the game's own block and parry (ViGEmGamepad.cpp).
// No pad code here, so it can be tested on its own (block_selftest). Times are
// GetTickCount64 milliseconds.
//
// Before 2026-12-02 a new hold replaced the old one: a parry's 150 ms press for one enemy
// let go of a block held for another, and a block that became a soft parry was let go
// 190 ms later, so an attack that came later than that hit Jin through the "block" (3 of 3
// soft parries made from a held block in bouts 15, 17 and 21 lost health).

#include <cstdint>

namespace tsv::input::hold {

// The end of LB's hold when `ms` more is asked for at `now`: never sooner than it was.
inline uint64_t Extend(uint64_t until, uint64_t now, unsigned ms) {
    const uint64_t asked = now + ms;
    return asked > until ? asked : until;
}

struct Repress {
    uint64_t releaseUntil = 0;  // LB is up until then, whatever the grip does
    uint64_t holdUntil = 0;     // then down until then
};

// Lets go of LB for `gapMs`, so the game sees a new press, then holds it for `ms`. With
// `keep`, a hold that went on longer (a block) still goes on after the new press.
inline Repress ReleaseThenHold(uint64_t until, uint64_t now, unsigned gapMs, unsigned ms,
                               bool keep) {
    Repress out;
    out.releaseUntil = now + gapMs;
    out.holdUntil = now + gapMs + ms;
    if (keep && until > out.holdUntil) {
        out.holdUntil = until;
    }
    return out;
}

// How much longer the mod holds LB at `now` (ms), 0 if it does not.
inline uint64_t Left(uint64_t until, uint64_t releaseUntil, uint64_t now) {
    return now < releaseUntil || now >= until ? 0 : until - now;
}

}  // namespace tsv::input::hold
