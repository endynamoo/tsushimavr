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
//
// 2026-12-10 17:16, live: "I can't perfect parry anything right now." The mod judged perfects,
// the game gave none (its guard started 263 ms before the hit, or the mod met the hit itself).
// The owner: "I think 100 cm/s is a lot already, so let's start there." So:
//   - `perfect_speed <cm/s>` (default 100; 0: each file's own) is the swing a perfect parry needs
//     for the katana, the tanto and enemy weapons in the hand, a pole's flick and the arm guards;
//     parry_window then scales only the game's window and the angles and turns;
//   - a perfect the mod judged for an attack becomes the game's: when the game grades that
//     attacker's weapon on Jin (+0x86F2DA) within kIntentMs, the guard's start is put inside the
//     perfect window (ForcedStart), so the game's own PerfectReversed follows (its slow motion
//     and counter window), whenever its guard is up then.

#include <atomic>
#include <cmath>
#include <cstdint>

#include "game/PoleParry.h"

namespace tsv::parrywindow {

inline constexpr float kLeast = 0.5f, kMost = 3.0f, kDefault = 1.2f;

inline float Clamp(float x) {
    if (!std::isfinite(x)) return kDefault;
    return std::fmin(std::fmax(x, kLeast), kMost);
}

inline constexpr float kPerfectSpeed = 100.0f;  // cm/s, the owner's
inline constexpr uint64_t kIntentMs = 1500;      // a judged perfect stands this long for its attack
inline constexpr int kNone = -14400;              // the game's "no time"

// perfect_speed now (cm/s; 0: each file's own). Any thread.
inline std::atomic<float>& PerfectSpeedNow() {
    static std::atomic<float> v{kPerfectSpeed};
    return v;
}
// The perfect parry's speed: perfect_speed when set, else `own` (the file's) eased by x.
inline float PerfectSpeedOr(float own, float x, float floor = 0.0f);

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

inline float PerfectSpeedOr(float own, float x, float floor) {
    const float set = PerfectSpeedNow().load(std::memory_order_relaxed);
    if (std::isfinite(set) && set > 0.0f) return set;
    return Speed(own, x, floor);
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
    p.perfectSwing = PerfectSpeedOr(p.perfectSwing, x);
    p.perfectTurn = Turn(p.perfectTurn, x);
    p.perfectOff = Angle(p.perfectOff, x, p.blockOff);
    return p;
}

// The guard's start the game grades with, for an attack the mod judged perfect: inside the
// perfect window [win1, win4] (kept if it is already, else win1). Unchanged without the intent
// or without a perfect window (no PerfectReversal permission, -14400).
inline int ForcedStart(int start, const int win[5], bool intent) {
    if (!intent || win[1] == kNone || win[4] == kNone || win[1] > win[4]) return start;
    if (start != kNone && start >= win[1] && start <= win[4]) return start;
    return win[1];
}

// The attacks the mod judged perfect just now (their weapons), for the game's grade: a few slots,
// lock-free (BlockHit writes on its thread, the grade reads on the game's).
class Intents {
public:
    void Note(uintptr_t weapon, uint64_t tick) {
        if (!weapon) return;
        for (Slot& s : slots_) {
            if (s.weapon.load(std::memory_order_relaxed) == weapon) {
                s.tick.store(tick, std::memory_order_relaxed);
                return;
            }
        }
        Slot& s = slots_[next_.fetch_add(1, std::memory_order_relaxed) % kSlots];
        s.tick.store(tick, std::memory_order_relaxed);
        s.weapon.store(weapon, std::memory_order_relaxed);
    }
    // Fresh: noted within `ms` before `now`. Taken once: a second grade of the same attack is the
    // game's own.
    bool Take(uintptr_t weapon, uint64_t now, uint64_t ms = kIntentMs) {
        if (!weapon) return false;
        for (Slot& s : slots_) {
            if (s.weapon.load(std::memory_order_relaxed) != weapon) continue;
            const uint64_t t = s.tick.load(std::memory_order_relaxed);
            if (t && now >= t && now - t <= ms) {
                s.tick.store(0, std::memory_order_relaxed);
                return true;
            }
        }
        return false;
    }

private:
    static constexpr int kSlots = 8;
    struct Slot {
        std::atomic<uintptr_t> weapon{0};
        std::atomic<uint64_t> tick{0};
    };
    Slot slots_[kSlots];
    std::atomic<unsigned> next_{0};
};

inline Intents& PerfectIntents() {
    static Intents i;
    return i;
}

}  // namespace tsv::parrywindow
