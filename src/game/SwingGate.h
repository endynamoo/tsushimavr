#pragma once

// Why the drawn blade does not reach real hits, as numbers, for the log. No game code here,
// so it can be tested on its own (held_blade_selftest).
//
// Bout 163 ("running, if I'm not two-handing the sword, I can't do damage"): every L3 miss
// mark of the first fight had 0 blade images, while blocks with the same blade (BlockHit.cpp,
// fed in the same realhit::Update) landed 7 times, one-handed and on the move. So the blade
// was known: the swing path was shut by something else. Two earlier sessions of that day show
// the same, and one of them says why: "ground: not cast on thread 37180: the game has not
// cast a ray on it", 96 s after the katana was drawn, and its first swing ray 35 s later.
// The mod casts only on a thread where the game has cast a ray (GroundRay.h: the function
// uses its thread's own temporary memory), and the camera update's thread can go minutes
// without one. Until it has one, no swing is seen at all, with one hand or two; the first
// cuts after it all worked (with both hands, in bout 163: so it looked like a two-hand rule).
// These lines make that visible: ShowBlade says when it drops the blade and why, and
// realhit::Update says when it has the blade but shuts the swing path, and why.

#include <cmath>

namespace tsv::swinggate {

// Why ShowBlade gives real hits no blade this image.
enum class Drop {
    None,       // it gave the blade
    NotHeld,    // no katana in the hand (sheathed, dropped, the bow out, the game has it)
    NoRoot,     // Jin's root matrix could not be read
    NotRigid,   // joint 637 is scaled, sheared or not a number
};

inline const char* Name(Drop d) {
    switch (d) {
        case Drop::None: return "given";
        case Drop::NotHeld: return "not in his hand";
        case Drop::NoRoot: return "his root matrix not read";
        case Drop::NotRigid: return "joint 637 not rigid (scaled or sheared)";
    }
    return "?";
}

inline Drop WhyDropped(bool sword, bool rootRead, bool rigid) {
    return !sword ? Drop::NotHeld : !rootRead ? Drop::NoRoot : !rigid ? Drop::NotRigid : Drop::None;
}

// How far `m`'s first three rows are from right angles and unit length: the largest error of
// their dot products (NativeSword.h Rigid allows under 0.02). NAN stays NAN.
inline float RigidError(const float* m) {
    float most = 0.0f;
    for (int i = 0; i < 3; ++i) {
        for (int j = i; j < 3; ++j) {
            float dot = 0.0f;
            for (int k = 0; k < 3; ++k) {
                dot += m[i * 4 + k] * m[j * 4 + k];
            }
            const float error = std::fabs(dot - (i == j ? 1.0f : 0.0f));
            if (std::isnan(error)) {
                return error;
            }
            most = std::fmax(most, error);
        }
    }
    return most;
}

// Why realhit::Update shuts the swing path (no swing images, no rays, no hits).
enum class Shut {
    Open,
    Dead,      // Jin is dead
    Off,       // real_hits.txt is off
    NotReady,  // its hook is not in
    Failed,    // a read failed once: off for the session
    NoJin,     // Jin (or what leaves him out of rays) not read
    NoBlade,   // ShowBlade (or PoseTanto) gave no blade in the last 100 ms
    NoRays,    // the game has not cast a ray on this thread yet (GroundRay.h CanCast)
};

inline const char* Name(Shut s) {
    switch (s) {
        case Shut::Open: return "open";
        case Shut::Dead: return "Jin is dead";
        case Shut::Off: return "real_hits.txt is off";
        case Shut::NotReady: return "its hook is not in";
        case Shut::Failed: return "a read failed: off for the session";
        case Shut::NoJin: return "Jin not read";
        case Shut::NoBlade: return "no blade from ShowBlade in the last 100 ms";
        case Shut::NoRays:
            return "the game has not cast a ray on this thread yet, so the mod may not "
                   "(GroundRay.h), and the hook that casts on the game's threads is not in "
                   "(RayBatch.h); blocks still work";
    }
    return "?";
}

// In the order realhit::Update checks them.
inline Shut WhyShut(bool dead, bool on, bool ready, bool failed, bool jin, bool blade,
                    bool canCast) {
    return dead     ? Shut::Dead
           : !on    ? Shut::Off
           : !ready ? Shut::NotReady
           : failed ? Shut::Failed
           : !jin   ? Shut::NoJin
           : !blade ? Shut::NoBlade
           : !canCast ? Shut::NoRays
                      : Shut::Open;
}

// The blade's tick is fresh at `now`: set within `most` ms, and never after `now` (another
// thread may set it between the caller's clock read and its own; unsigned `now - tick` would
// then wrap to a huge age and call a fresh blade stale).
inline bool Fresh(unsigned long long tick, unsigned long long now, unsigned long long most) {
    return tick != 0 && (tick >= now || now - tick <= most);
}

}  // namespace tsv::swinggate
