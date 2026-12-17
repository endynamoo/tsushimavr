#pragma once

// The perfect dodge's window, widened (dodge_counter.txt `dodge_window <x>`, default 1.15;
// docs/DODGE-WINDOW.md). The owner, 2026-12-10: "Can you make dodges 15% easier to be able to do
// more perfect dodges?". No game code here, so it is tested on its own (dodge_window_selftest).
//
// [static, build v1053.9.1110.1020] The game grades a dodge in +0xB20F30: perfect (5) if Jin's
// dodge time is at or after win[3], the start of the attack's perfect-dodge window, which
// +0xB119E0 sets to the impact minus 0.183 / 0.083 / 0.050 / 0.050 s (by difficulty) minus Jin's
// stat 0x8D PerfectDodgeWindowMod. The mod multiplies that length by `x` where it is computed
// (DodgeWindowGame.cpp), before the game clamps it to "now". Game time counts 1/1440 s.

#include <cmath>
#include <cstdint>
#include <cstdio>

namespace tsv::dodgewindow {

inline constexpr int kTicksPerSecond = 1440;
inline constexpr int kNone = -14400;  // the game's "no time"
inline constexpr float kLeast = 0.5f, kMost = 3.0f, kDefault = 1.15f;

inline float Clamp(float x) {
    if (!std::isfinite(x)) return kDefault;
    return std::fmin(std::fmax(x, kLeast), kMost);
}

// The window's start with its length (impact - start) times `x`. Unchanged when either time is
// none, the length is not positive, or x is 1.
inline int Widen(int start, int impact, float x) {
    if (start == kNone || impact == kNone || !std::isfinite(x) || x == 1.0f) return start;
    const long long length = static_cast<long long>(impact) - start;
    if (length <= 0 || length > 60LL * kTicksPerSecond) return start;
    const double widened = std::round(static_cast<double>(length) * Clamp(x));
    const long long out = static_cast<long long>(impact) - static_cast<long long>(widened);
    if (out < -2147483647LL) return start;
    return static_cast<int>(out);
}

inline float Seconds(long long ticks) { return static_cast<float>(ticks) / kTicksPerSecond; }

// Widen, then at least `least` seconds before the impact (dodge_least; 0: no least).
inline int WidenAtLeast(int start, int impact, float x, float least) {
    const int from = Widen(start, impact, x);
    if (start == kNone || impact == kNone || !std::isfinite(least) || !(least > 0.0f)) return from;
    const long long floor = static_cast<long long>(impact) -
                            static_cast<long long>(std::round(std::fmin(least, 0.5f) * kTicksPerSecond));
    return floor < from ? static_cast<int>(floor) : from;
}

// One grade of the game's, for the log.
struct Grade {
    bool perfect = false;     // the game answered 5
    int time = kNone;         // Jin's dodge (the event's time)
    int start = kNone;        // win[3] as the game used it (widened, clamped to now)
    int impact = kNone;       // win[4]
    int gameStart = kNone;    // win[3] as the game alone would have computed it, or none
    int widenedStart = kNone; // win[3] after the widening, before the clamp, or none
    float x = 1.0f;
};

// Whether the game's own window would have said no and the widened one said yes (not a perfect
// the game gave for another reason, an attack's or Jin's tag, before even the widened start).
inline bool ByWidening(const Grade& g) {
    if (!g.perfect || g.gameStart == kNone || g.time == kNone) return false;
    if (g.widenedStart != kNone && g.time < g.widenedStart) return false;
    return g.time < g.gameStart;
}

// "perfect (0.090 s before the strike; window x1.15: 0.096 s, the game's 0.083; by the widening)";
// for a dodge, the dodge's time; for a parry, the guard's start.
inline int Describe(const Grade& g, char* out, size_t size) {
    const bool known = g.impact != kNone && g.time != kNone;
    const float before = known ? Seconds(static_cast<long long>(g.impact) - g.time) : 0.0f;
    const int from = g.widenedStart != kNone ? g.widenedStart : g.start;
    const float window = g.impact != kNone && from != kNone
                             ? Seconds(static_cast<long long>(g.impact) - from)
                             : 0.0f;
    const float game = g.impact != kNone && g.gameStart != kNone
                           ? Seconds(static_cast<long long>(g.impact) - g.gameStart)
                           : window;
    if (!known) {
        return std::snprintf(out, size, "%s (the strike's time not known; window x%.2f)",
                             g.perfect ? "perfect" : "not perfect", g.x);
    }
    return std::snprintf(out, size, "%s (%.3f s before the strike; window x%.2f: %.3f s, the game's %.3f%s)",
                         g.perfect ? "perfect" : "not perfect", before, g.x, window, game,
                         ByWidening(g) ? "; by the widening" : "");
}

// The game asks the same question many times (its "was it perfect" check, each attacker): one
// line per attacker, event time and caller.
class Seen {
public:
    bool First(uintptr_t attacker, int time, uintptr_t caller) {
        for (const Key& k : keys_) {
            if (k.attacker == attacker && k.time == time && k.caller == caller) return false;
        }
        keys_[next_] = Key{attacker, time, caller};
        next_ = (next_ + 1) % kKeys;
        return true;
    }

private:
    struct Key {
        uintptr_t attacker = 0;
        int time = kNone;
        uintptr_t caller = 0;
    };
    static constexpr int kKeys = 32;
    Key keys_[kKeys];
    int next_ = 0;
};

}  // namespace tsv::dodgewindow
