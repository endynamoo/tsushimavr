#pragma once

// The slow motion after a perfect parry or a perfect dodge (dodge_counter.txt `perfect_slow`,
// 2026-12-17). No game code here, so it is tested on its own (parry_counter_selftest).
//
// The owner (bout 370): "We need to bring the games perfect parry and perfect dodge back where it
// does slow down and allows you to attack." Over bouts 368 to 370 the sparks showered 23 times and
// the game slowed the world for none of them: it grades an attack while it winds up, and a real
// blade is known to meet it only at the strike (docs/DODGE-WINDOW.md, "Live 2026-12-17").
//
// Now every perfect parry that is SEEN (blockhit::Show's shower of sparks: the blades met) gives it:
//   - the game's own when it comes (its time scale under kDeep): joined, never doubled;
//   - else the mod's, the same depth and length, in the focus slot of the game's clock
//     (clockslot::WantPerfect). At once when the mod met the hit itself (the game never saw it);
//     kGameWaitMs after LB or B when the game's guard took it and its own did not come.
// The same for a dodge the game graded perfect whose slow motion did not come.
// You keep your real speed in either (the focus slot's way, as in Mushin's focus). The clock takes
// the LEAST of its slots under 1, so two slow motions at once are never slower than the slower one.
//
// The game's shallow slowdowns (0.5 to 0.85 for a third of a second, at a kill) are not a perfect's:
// bout 370, 10:12:01 and .02, two of them just after B passed for perfect dodges.

#include <cmath>
#include <cstdint>
#include <cstdio>

namespace tsv::perfectslow {

inline constexpr char kName[] = "perfect slow";

inline constexpr float kDeep = 0.35f;          // the game's own perfect: a time scale under this
inline constexpr float kSlowed = 0.95f;        // slowed at all
inline constexpr uint64_t kAfterPressMs = 600;  // from LB or B to the game's own, at most
// From LB or B to the game's own, before the mod opens its own (SlowMotion.h: 90 to 300 ms;
// bout 369, 08:39:34, a dodge's 246 ms after it). The sparks come up to 180 ms after LB.
inline constexpr uint64_t kGameWaitMs = 350;
inline constexpr uint64_t kGameWaitLeastMs = 60;
// The game's own came first, then the blades met: the same parry.
inline constexpr uint64_t kGameFirstMs = 600;
inline constexpr uint64_t kSameMs = 400;        // one parry shown twice (its guard, then its block)
inline constexpr uint64_t kGameMostMs = 2500;   // the game's own followed for this long at most
// The parry's own motion is no counter: not a swing begun within this of the sparks.
inline constexpr uint64_t kFollowThroughMs = 150;

struct Settings {
    bool on = true;
    float depth = 0.1f;        // the world's time scale (the game's own: 0.1)
    uint32_t holdMs = 1000;    // how long (the game's: about 1 s)
    uint32_t returnMs = 450;   // then back to 1 over this (the game's: about 0.45 s)
    bool operator==(const Settings& o) const {
        return on == o.on && depth == o.depth && holdMs == o.holdMs && returnMs == o.returnMs;
    }
};

// The world's scale `ms` after a slow motion began: `depth` for `holdMs`, then evenly back to 1.
// Any slow motion of this shape may use it (the result goes to a clockslot::Want...).
inline float Scale(uint64_t ms, float depth, uint32_t holdMs, uint32_t returnMs) {
    if (!(depth < 1.0f)) return 1.0f;
    if (ms < holdMs) return depth;
    const uint64_t back = ms - holdMs;
    if (back >= returnMs) return 1.0f;
    return depth + (1.0f - depth) * static_cast<float>(back) / static_cast<float>(returnMs);
}

enum class Kind : uint8_t { Parry, Dodge };
inline const char* KindName(Kind k) { return k == Kind::Dodge ? "perfect dodge" : "perfect parry"; }

// Who slows the world.
enum class By : uint8_t { None, Mod, Game };

// What an Update did, for the log.
enum class Event : uint8_t {
    None,
    OpenedByMod,   // the mod's, at once (the game never saw the hit)
    OpenedLate,    // the mod's: the game's own did not come in time (kGameWaitMs)
    Granted,       // the game's own
    Joined,        // the game's own came while the mod's was on: one slow motion
    Blocked,       // not opened, or ended early: something else has the world's time
    Ended,
};

// How long to wait for the game's own, `sincePress` ms after LB or B.
inline uint64_t GameWait(uint64_t sincePress) {
    return sincePress + kGameWaitLeastMs >= kGameWaitMs ? kGameWaitLeastMs : kGameWaitMs - sincePress;
}

class Slow {
public:
    // A perfect seen at `now`. `waitMs`: how long the game's own may still come (its guard took
    // the attack, or it graded the dodge: GameWait); 0: the game never saw it. False when it is
    // the same one shown again.
    bool Judge(uint64_t now, Kind kind, uintptr_t attacker, uint64_t waitMs) {
        if (by_ == By::Game && kind == kind_ && !attacker_ && now - openedAt_ < kGameFirstMs) {
            attacker_ = attacker;  // the game's own came before the blades met
            judgedAt_ = now;
            return false;
        }
        if (judgedAt_ && kind == kind_ && attacker == attacker_ && now - judgedAt_ < kSameMs &&
            (pending_ || on())) {
            return false;
        }
        kind_ = kind;
        attacker_ = attacker;
        judgedAt_ = now;
        pending_ = true;
        waitMs_ = waitMs;
        used_ = false;
        ++number_;
        return true;
    }

    // Each image. `game`: the game's own time scale (what the mod holds left out), 1 when not
    // known; `fromPress`: a press of LB or B is at most kAfterPressMs old, `dodge` the newest is
    // B; `pressedAt` when. `blocked`: Mushin, Kage-Kubi or a challenge has the world's time, or
    // you are down.
    Event Update(uint64_t now, const Settings& s, float game, bool fromPress, bool dodge,
                 uint64_t pressedAt, bool blocked) {
        const bool known = std::isfinite(game);
        if (known && game <= 0.0f) return Event::None;  // a pause: nothing changes
        const bool deep = known && game < kDeep;
        const bool began = deep && !deep_;
        deep_ = deep;
        gameScale_ = known ? game : 1.0f;
        if (!s.on || blocked) {
            const bool had = pending_ || on();
            pending_ = false;
            by_ = By::None;
            return had ? Event::Blocked : Event::None;
        }
        if (began && pending_) {
            Open(now, By::Game);
            return Event::Granted;
        }
        if (began && by_ == By::Mod) {
            joined_ = true;
            return Event::Joined;
        }
        if (began && by_ == By::None && fromPress) {
            // The game's own perfect with none of the mod's judging: your own B, or a guard the
            // mod called soft.
            kind_ = dodge ? Kind::Dodge : Kind::Parry;
            attacker_ = 0;
            judgedAt_ = pressedAt ? pressedAt : now;
            used_ = false;
            ++number_;
            Open(now, By::Game);
            return Event::Granted;
        }
        if (pending_ && now - judgedAt_ >= waitMs_) {
            const bool late = waitMs_ > 0;
            joined_ = deep;
            Open(now, By::Mod);
            return late ? Event::OpenedLate : Event::OpenedByMod;
        }
        if (on() && !(ScaleNow(now, s) < kSlowed)) {
            endedAt_ = now;
            by_ = By::None;
            joined_ = false;
            return Event::Ended;
        }
        return Event::None;
    }

    // The world's scale to hold now: the mod's own curve, the game's own while that one is the
    // slow motion (so that you keep your real speed in it too). 1: none.
    float ScaleNow(uint64_t now, const Settings& s) const {
        if (by_ == By::None) return 1.0f;
        const uint64_t ms = now > openedAt_ ? now - openedAt_ : 0;
        const float game = ms <= kGameMostMs ? gameScale_ : 1.0f;
        if (by_ == By::Game) return game < 1.0f ? game : 1.0f;
        const float own = Scale(ms, s.depth, s.holdMs, s.returnMs);
        return joined_ && game < own ? game : own;
    }

    bool on() const { return by_ != By::None; }
    bool pending() const { return pending_; }
    By by() const { return by_; }
    Kind kind() const { return kind_; }
    uintptr_t attacker() const { return attacker_; }
    uint32_t number() const { return number_; }
    uint64_t judgedAt() const { return judgedAt_; }
    uint64_t openedAt() const { return openedAt_; }
    // The counter: the first clean hit in it, once.
    bool counter() const { return on() && !used_; }
    void Use() { used_ = true; }
    bool used() const { return used_; }
    // Over now, its counter made: no return, real time at once.
    void End(uint64_t now) {
        if (on()) endedAt_ = now;
        by_ = By::None;
        pending_ = joined_ = false;
        used_ = true;
    }
    bool joined() const { return joined_; }
    // On, or over for less than `ms`: an attack begun before it may still be on its way.
    bool Lately(uint64_t now, uint64_t ms) const {
        return on() || (endedAt_ && now >= endedAt_ && now - endedAt_ <= ms);
    }

private:
    void Open(uint64_t now, By by) {
        by_ = by;
        openedAt_ = now;
        pending_ = false;
        if (by == By::Game) joined_ = false;
    }

    Kind kind_ = Kind::Parry;
    By by_ = By::None;
    uintptr_t attacker_ = 0;
    uint64_t judgedAt_ = 0;
    uint64_t openedAt_ = 0;
    uint64_t endedAt_ = 0;
    uint32_t number_ = 0;
    float gameScale_ = 1.0f;
    bool pending_ = false;
    uint64_t waitMs_ = 0;
    bool joined_ = false;
    bool deep_ = false;
    bool used_ = false;
};

// --- A fresh swing -------------------------------------------------------------------------
//
// The dash-kill's gate (the owner: "Make the magnetic attacking need a higher threshold, when I
// parry with sparks, it triggers a magnetic attack and kills the enemies too easily"; bout 370,
// 10:01:04: the sparks at .683, the dash at .858 by the parry's own follow-through at 1376 cm/s).
// Now the blade must first come to rest after the perfect (under `rest` cm/s), and then swing
// again at `speed` or more, from `waitMs` after it.

class FreshSwing {
public:
    void Arm(uint64_t at) {
        at_ = at ? at : 1;
        rested_ = false;
    }
    // Each image: the tip's speed now (cm/s).
    void Feed(uint64_t now, float tip, float rest) {
        if (at_ && now > at_ && std::isfinite(tip) && tip < rest) rested_ = true;
    }
    bool Ready(uint64_t now, float tip, float speed, uint32_t waitMs) const {
        return at_ && rested_ && now >= at_ && now - at_ >= waitMs && tip >= speed;
    }
    bool rested() const { return rested_; }

private:
    uint64_t at_ = 0;
    bool rested_ = false;
};

// How long a swing that still goes away from him (a wind-up) is waited out.
inline constexpr uint64_t kWindUpMs = 200;

// The swing goes at him, or across him, not away: `move` the tip's motion, `toward` the way from
// you to him, both on the ground. A level cut crosses him at about a right angle.
inline constexpr float kAwayCos = -0.35f;  // about 110 degrees
inline bool NotAway(const float move[2], const float toward[2]) {
    const float a = std::sqrt(move[0] * move[0] + move[1] * move[1]);
    const float b = std::sqrt(toward[0] * toward[0] + toward[1] * toward[1]);
    if (!std::isfinite(a) || !std::isfinite(b)) return false;
    if (!(a > 1.0f) || !(b > 1.0f)) return true;  // straight down, or at his feet
    return (move[0] * toward[0] + move[1] * toward[1]) / (a * b) >= kAwayCos;
}

inline int Describe(const Settings& s, char* out, size_t size) {
    if (!s.on) {
        return std::snprintf(out, size, "OFF: the game's own slow motion alone, and its own counter "
                                        "(perfect_slow game)");
    }
    return std::snprintf(out, size,
                         "ON: every perfect parry (the shower of sparks) and perfect dodge slows the "
                         "world to x%.2f for %.2f s, then back over %.2f s: the game's own when it "
                         "comes, else the mod's; you at real speed; the first clean hit in it is the "
                         "counter",
                         s.depth, s.holdMs / 1000.0f, s.returnMs / 1000.0f);
}

}  // namespace tsv::perfectslow
