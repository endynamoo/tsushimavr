#pragma once

// Perfect parries, easier (dodge_counter.txt `parry_window <x>`, default 1.2; docs/DODGE-WINDOW.md
// "Parries"). The owner, 2026-12-10: "Let's also make perfect parries 20% easier." No game code
// here (parry_window_selftest).
//
// Two halves:
//   - the game's own: the perfect-parry window win[1] of +0xB119E0 (the impact minus 0.183 /
//     0.083 / 0.050 / 0.050 s by difficulty, minus Jin's PerfectParryWindowMod 0x87 and a charm's
//     0x1E share) times x, for the player only (DodgeWindowGame.cpp; dodgewindow::Widen);
//   - the mod's own grades of a physical parry: the swing speed and the wrist's turn a perfect
//     parry needs divided by x, the angle it may be off a right angle times x (the katana's
//     BladeBlock.h ClassifySwing, a pole's PoleParry.h, the arm guards' perfect speed, the arrow
//     swat's perfect speed).
// The lead times (LB so many ms before the blades meet) are NOT scaled: the game's perfect parry
// needs the guard to start LATE, inside win[1], so an earlier press would lose perfects. The
// wider game window covers the timing instead.

#include <atomic>
#include <cmath>

#include "game/PoleParry.h"

namespace tsv::parrywindow {

inline constexpr float kLeast = 0.5f, kMost = 3.0f, kDefault = 1.2f;

inline float Clamp(float x) {
    if (!std::isfinite(x)) return kDefault;
    return std::fmin(std::fmax(x, kLeast), kMost);
}

// The factor now (any thread). Set from dodge_counter.txt (RealHit.cpp SetDodgeCounter).
inline std::atomic<float>& Factor() {
    static std::atomic<float> x{kDefault};
    return x;
}
inline float X() { return Factor().load(std::memory_order_relaxed); }

// A perfect parry's speed (cm/s) eased: divided by x, never below `floor` (the soft parry's).
inline float Speed(float perfect, float x, float floor = 0.0f) {
    if (!std::isfinite(perfect)) return perfect;
    const float eased = perfect / Clamp(x);
    return std::fmax(eased, std::isfinite(floor) ? floor : 0.0f);
}

// A turn (degrees) the wrist must make: divided by x.
inline float Turn(float turn, float x) { return std::isfinite(turn) ? turn / Clamp(x) : turn; }

// An angle (degrees) it may be off: times x, never past `most` (the block's).
inline float Angle(float off, float x, float most) {
    if (!std::isfinite(off)) return off;
    const float eased = off * Clamp(x);
    return std::isfinite(most) ? std::fmin(eased, most) : eased;
}

// A pole's parry (pole_parry.txt) eased: its flick's speed and turn divided by x, its angle times x
// (never past the widest guard). Its leads are left (see above).
inline blade::PoleParry Pole(blade::PoleParry p, float x) {
    p.perfectSwing = Speed(p.perfectSwing, x);
    p.perfectTurn = Turn(p.perfectTurn, x);
    p.perfectOff = Angle(p.perfectOff, x, p.blockOff);
    return p;
}

}  // namespace tsv::parrywindow
