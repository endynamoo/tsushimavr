#pragma once

// More enemies in the open world (more_enemies.txt). The game's systemic manager
// (CSystemicManager) spawns the wandering groups and ambushes from pools. After a pool
// spawns, it waits a random cooldown before it may spawn again, and nothing new spawns
// while the world has as many pawns as a threshold. Both come from the game's data. This
// shortens the cooldowns and raises the thresholds, in registers, as the game uses them:
// it writes no memory. See "Open-world spawns" in docs/RE-NOTES.md. No game or Windows
// code here, so the logic can be tested on its own (more_attackers_selftest).

#include <cmath>
#include <cstdint>
#include <cstdlib>

namespace tsv::enemies {

// The game's clock (+0x1489DF4) counts 1440 a second.
inline constexpr int64_t kTicksPerSecond = 1440;

// Mid hook on `mov [rsi+0x10C0], eax` at +0x9FD021: eax is the clock time at which the pool
// (rsi) may spawn again, and ebx the clock when it was worked out (+0x9FCFCC).
inline constexpr uintptr_t kCooldownAt = 0x9FD021;
// Mid hooks on `cmp [pawn count], eax`: eax is SUPPRESS_NEW_SYSTEMICS_NPC_THRESHOLD
// (manager +0x1D0) at +0x9FA14F, and UNSPAWN_SYSTEMICS_NPC_THRESHOLD (+0x1D4) at +0x9FEEE1.
inline constexpr uintptr_t kSuppressAt = 0x9FA14F;
inline constexpr uintptr_t kUnspawnAt = 0x9FEEE1;
inline constexpr uintptr_t kPawnCount = 0x33B4948;  // int: every spawned pawn (inferred)
inline constexpr uintptr_t kClock = 0x1489DF4;

// "<how often> <how many>", both optional.
inline constexpr float kDefaultOften = 4.0f;  // cooldowns are a quarter as long
inline constexpr float kDefaultMany = 2.0f;   // twice the pawns before spawning stops
inline constexpr float kMostOften = 20.0f;
inline constexpr float kMostMany = 10.0f;

struct Settings {
    float often = kDefaultOften;
    float many = kDefaultMany;
};

// 1 is the game's own; less than 1 is 1, more than the most is the most.
inline float Valid(float value, float fallback, float most) {
    if (!std::isfinite(value)) {
        return fallback;
    }
    return value < 1.0f ? 1.0f : (value > most ? most : value);
}

inline Settings Parse(const char* text) {
    Settings s;
    if (!text) {
        return s;
    }
    const char* at = text;
    float read[2] = {};
    int n = 0;
    while (n < 2 && *at) {
        char* end = nullptr;
        const float value = std::strtof(at, &end);
        if (end == at) {
            ++at;
            continue;
        }
        read[n++] = value;
        at = end;
    }
    if (n > 0) s.often = Valid(read[0], kDefaultOften, kMostOften);
    if (n > 1) s.many = Valid(read[1], kDefaultMany, kMostMany);
    return s;
}

// When the pool may spawn again: `until` is the game's, `now` the clock it started from.
// The wait is divided by `often`, but is never less than a second (or the game's own, if
// that is less).
inline int32_t Cooldown(int32_t until, int32_t now, float often) {
    const int64_t wait = static_cast<int64_t>(until) - now;
    if (wait <= 0 || !(often > 1.0f)) {
        return until;
    }
    int64_t shorter = static_cast<int64_t>(static_cast<double>(wait) / often + 0.5);
    const int64_t least = wait < kTicksPerSecond ? wait : kTicksPerSecond;
    if (shorter < least) {
        shorter = least;
    }
    const int64_t result = static_cast<int64_t>(now) + shorter;
    return result > INT32_MAX ? INT32_MAX : (result < INT32_MIN ? INT32_MIN : static_cast<int32_t>(result));
}

// A pawn threshold, multiplied. The game's "no limit" (INT32_MAX) and nonsense stay as they
// are.
inline int32_t Threshold(int32_t game, float many) {
    if (game <= 0 || game == INT32_MAX || !(many > 1.0f)) {
        return game;
    }
    const double raised = std::ceil(static_cast<double>(game) * many);
    return raised >= static_cast<double>(INT32_MAX) ? INT32_MAX : static_cast<int32_t>(raised);
}

// In the mod (MoreEnemies.cpp). base: the game's image. Each hook is made only if the
// game's code there is as expected.
void Install(uintptr_t base);
void Remove();
// From the control thread: whether more_enemies.txt is there, and what it asks for.
void Set(bool on, const Settings& settings);

}  // namespace tsv::enemies
