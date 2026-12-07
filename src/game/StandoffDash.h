#pragma once

#include <cmath>
#include <cstdint>

#include "game/OwnDash.h"
#include "game/StandoffChain.h"

// Standoffs in VR, the dash chain (docs/STANDOFF-STATUS.md, the owner after bout 153): the pure
// part, tested in tests/standoff_input_selftest.cpp. Standoff.cpp and RealHit.cpp tie it to the
// game.
//
// > "Make all of them come at the same time. Don't have them wait one after the other. Since we
// > have the slowdown, it should be fine." "Make it so we cut through all of them, like the
// > Legends samurai ultimate that crosses through enemies 3, 4, up to 5 times." "A hard swing
// > and you swan-dive, a really cool dash strike that feels really powerful and kills enemies
// > like butter." "Give it a chance to dismember, so sometimes an arm flies off."
//
// After the first standoff kill (a perfect kick's draw-cut), the game's own one-by-one chain (Y
// taps, StandoffChain.h Chain) is no longer asked for. Instead, in the slowed time, each hard
// swing of the right hand (SwingWatch: 500 cm/s, a cut) is a dash strike to the NEXT nearest
// living enemy within reach in front (+-90 degrees of the head's heading), never one already
// struck: Jin is pulled to him fast (DashPull, real time) and the mod's own hit is made as he
// arrives, at Mushin's damage, through his guard: it always lands. No X: the game's attack plays
// 5 times slower in the slowed time (Mushin's lands about 2 s real), which is not snappy; the
// player's own swing is the swing. Up to `chain N` strikes; the chain closes 3 s after its last
// strike (or its opening) with no new one, and keeps the time slowed while it lives.
namespace tsv::standoff {

inline constexpr float kDashReach = 800.0f;     // cm (Mushin's reach)
inline constexpr float kDashConeCos = 0.0f;     // +-90 degrees of the heading
// After the first strike's release: no strike before this, and not while the game's strike
// has Jin's body (Hold's gameBody).
inline constexpr uint64_t kDashGapMs = 400;
// A strike: Jin pulled to him, the hit made on arrival (or at kDashHitMs at the latest), over at
// kDashStrikeMs. The next swing may already strike from kDashNextMs (a quick chain).
// The dash and its hit are the mod's own, Mushin's (OwnDash.h): one path for both.
inline constexpr uint64_t kDashHitMs = owndash::kHitMs;
inline constexpr uint64_t kDashNextMs = 400;
inline constexpr uint64_t kDashStrikeMs = owndash::kMissMs;
inline constexpr uint64_t kDashIdleMs = 3000;   // no strike for this long: the chain closes
inline constexpr uint64_t kDashCapMs = 20000;   // never longer, whatever happens
inline constexpr int kDashMostStruck = 8;

// --- The pull: Jin to him, fast, in real time --------------------------------------------
// The finishers' pull (CombatPace.h) goes at most 6 m/s, so an 8 m dash took 1.3 s. The dash's
// closes most of the gap in about 0.35 s: 7 m at kDashFastest, then the last of it eased.
inline constexpr float kDashContact = 110.0f;   // cm between them: he arrived (CombatPace's)
inline constexpr float kDashArrive = owndash::kArrive;  // cm: near enough for the hit
inline constexpr float kDashPullTime = 0.05f;   // s
inline constexpr float kDashFastest = 2200.0f;  // cm/s

// How far Jin moves this frame toward `foe` (X and Y, cm); he alone moves.
inline void DashPull(const float jin[2], const float foe[2], float dt, float out[2]) {
    out[0] = out[1] = 0.0f;
    const float dx = foe[0] - jin[0];
    const float dy = foe[1] - jin[1];
    const float apart = std::sqrt(dx * dx + dy * dy);
    if (!(dt > 0.0f) || dt > 0.25f || !std::isfinite(apart) || apart <= kDashContact) {
        return;
    }
    const float gap = apart - kDashContact;
    float move = gap * (1.0f - std::exp(-dt / kDashPullTime));
    if (move > kDashFastest * dt) {
        move = kDashFastest * dt;
    }
    out[0] = dx / apart * move;
    out[1] = dy / apart * move;
}

// --- The next enemy ------------------------------------------------------------------------

struct DashFoe {
    uintptr_t who = 0;
    float dx = 0.0f, dy = 0.0f;  // from Jin, cm
};

inline bool StruckAlready(uintptr_t who, const uintptr_t* struck, int n) {
    for (int i = 0; i < n; ++i) {
        if (struck[i] == who) {
            return true;
        }
    }
    return false;
}

// The nearest of `foes` within `reach` and in front (+-90 degrees of `heading`, radians), not
// in `struck`, or -1. With no heading known, the nearest within reach.
inline int PickNext(const DashFoe* foes, int n, bool headingKnown, float heading, float reach,
                    const uintptr_t* struck, int nStruck, float* apart = nullptr) {
    const float fx = std::cos(heading), fy = std::sin(heading);
    int best = -1;
    float bestCm = reach;
    for (int i = 0; i < n; ++i) {
        if (!foes[i].who || StruckAlready(foes[i].who, struck, nStruck)) {
            continue;
        }
        const float cm = std::sqrt(foes[i].dx * foes[i].dx + foes[i].dy * foes[i].dy);
        if (!std::isfinite(cm) || cm > bestCm) {
            continue;
        }
        if (headingKnown && cm > 1.0f && (foes[i].dx * fx + foes[i].dy * fy) / cm < kDashConeCos) {
            continue;
        }
        best = i;
        bestCm = cm;
    }
    if (apart && best >= 0) {
        *apart = bestCm;
    }
    return best;
}

// --- The chain's life ----------------------------------------------------------------------
//   Off     until a perfect kick's draw-cut lets Y go (`released`);
//   Armed   kDashGapMs, and until the game's strike gives Jin's body back;
//   Open    a hard swing (a cut) with an enemy to go to is a Strike; with none, NoTarget;
//   Strike  kDashStrikeMs; from kDashNextMs a swing may already strike the next one;
// It closes (back to Off) kDashIdleMs after the last strike (or the opening) with no new one,
// once `most` were struck (after the last strike's time), on `abort` (Jin died, a menu, a
// cutscene, standoffs.txt removed), or at kDashCapMs. The game's standoff ending does not end
// it: the chain takes over from the game's own. While it lives, the time stays slowed.

enum class DashStep : uint8_t { Off, Armed, Open, Strike };

inline const char* DashStepName(DashStep s) {
    switch (s) {
        case DashStep::Off: return "off";
        case DashStep::Armed: return "armed";
        case DashStep::Open: return "open";
        case DashStep::Strike: return "striking";
    }
    return "?";
}

enum class DashEvent : uint8_t { None, Armed, Opened, Strike, NoTarget, Thrust, Closed };

enum class DashEnd : uint8_t { None, Idle, AllStruck, Aborted, Cap };

inline const char* DashEndName(DashEnd e) {
    switch (e) {
        case DashEnd::None: return "none";
        case DashEnd::Idle: return "no strike for 3 s";
        case DashEnd::AllStruck: return "all of the chain was struck";
        case DashEnd::Aborted: return "Jin died, a menu, a cutscene or standoffs.txt removed";
        case DashEnd::Cap: return "the cap";
    }
    return "?";
}

struct DashInput {
    uint64_t now = 0;
    bool released = false;   // the perfect kick's draw-cut let Y go this image
    bool gameBody = false;   // the game's first strike still has Jin's body
    bool abort = false;
    int most = 5;            // standoffs.txt "chain N"
    SwingSeen swing;
    uintptr_t target = 0;    // the next enemy (PickNext), when WantsTarget said so; 0: none
    float apart = 0.0f;      // cm to him
    // The ghost standoff (StandoffGhost.h): its draw-cut opens the chain at once, with no
    // gap and no game's strike before it (`open`), and is itself the first strike (`force`: a
    // strike now, with no swing of the chain's needed).
    bool open = false;
    bool force = false;
};

struct DashOutput {
    DashEvent event = DashEvent::None;
    DashEnd end = DashEnd::None;
    int count = 0;           // strikes so far
    uintptr_t target = 0;    // with Strike: dash to him now
    float apart = 0.0f;
    bool slow = false;       // the chain wants the time slowed
};

class DashChain {
public:
    // Whether this image's swing may strike: the caller then picks the target (PickNext).
    bool WantsTarget(uint64_t now, const SwingSeen& swing, int most) const {
        if (!swing.swing || !swing.cut || count_ >= most) {
            return false;
        }
        return step_ == DashStep::Open || (step_ == DashStep::Strike && now - strikeAt_ >= kDashNextMs);
    }

    // Whether the caller must pick a target this image: a swing may strike (WantsTarget), or
    // the ghost's draw-cut forces one.
    bool WantsTarget(uint64_t now, const SwingSeen& swing, int most, bool force) const {
        if (force && most > 0 &&
            (step_ == DashStep::Off || (step_ != DashStep::Armed && count_ < most))) {
            return true;  // Off: Update opens it first (`open`), with a fresh count
        }
        return WantsTarget(now, swing, most);
    }

    DashOutput Update(const DashInput& in) {
        DashOutput out;
        bool opened = false;
        if (step_ == DashStep::Off && in.open && in.most > 0 && !in.abort) {
            step_ = DashStep::Open;
            startAt_ = lastAt_ = in.now;
            count_ = 0;
            opened = true;
        }
        if (step_ == DashStep::Off) {
            if (in.released && in.most > 0 && !in.abort) {
                step_ = DashStep::Armed;
                startAt_ = lastAt_ = in.now;
                count_ = 0;
                out.event = DashEvent::Armed;
            }
        } else if (in.abort) {
            Close(&out, DashEnd::Aborted);
        } else if (in.now - startAt_ >= kDashCapMs) {
            Close(&out, DashEnd::Cap);
        } else if (step_ == DashStep::Armed) {
            if (in.now - startAt_ >= kDashGapMs && !in.gameBody) {
                step_ = DashStep::Open;
                lastAt_ = in.now;
                out.event = DashEvent::Opened;
            }
        } else {
            const bool striking = step_ == DashStep::Strike;
            const bool mayStrike =
                (in.force && count_ < in.most) || WantsTarget(in.now, in.swing, in.most);
            if (mayStrike && in.target) {
                ++count_;
                if (count_ <= kDashMostStruck) {
                    struck_[count_ - 1] = in.target;
                }
                step_ = DashStep::Strike;
                strikeAt_ = lastAt_ = in.now;
                out.event = DashEvent::Strike;
                out.target = in.target;
                out.apart = in.apart;
            } else if (mayStrike) {
                out.event = DashEvent::NoTarget;
            } else if (in.swing.swing && !in.swing.cut && !striking) {
                out.event = DashEvent::Thrust;
            } else if (striking && in.now - strikeAt_ >= kDashStrikeMs) {
                if (count_ >= in.most) {
                    Close(&out, DashEnd::AllStruck);
                } else {
                    step_ = DashStep::Open;
                }
            } else if (!striking && in.now - lastAt_ >= kDashIdleMs) {
                Close(&out, DashEnd::Idle);
            }
        }
        if (opened && out.event == DashEvent::None) {
            out.event = DashEvent::Opened;
        }
        out.count = count_;
        out.slow = step_ != DashStep::Off;
        return out;
    }

    DashStep step() const { return step_; }
    bool active() const { return step_ != DashStep::Off; }
    int count() const { return count_; }
    const uintptr_t* struck() const { return struck_; }
    int struckCount() const { return count_ < kDashMostStruck ? count_ : kDashMostStruck; }

private:
    void Close(DashOutput* out, DashEnd why) {
        step_ = DashStep::Off;
        out->event = DashEvent::Closed;
        out->end = why;
    }

    DashStep step_ = DashStep::Off;
    uint64_t startAt_ = 0;
    uint64_t lastAt_ = 0;
    uint64_t strikeAt_ = 0;
    int count_ = 0;
    uintptr_t struck_[kDashMostStruck] = {};
};

// --- Dismemberment: a seeded roll ----------------------------------------------------------
// standoffs.txt "dismember p" (0 to 1; 0.35): the chance a chain kill dismembers. Seeded, so a
// test (and a log) can repeat it: xorshift32.
inline constexpr float kDismemberDefault = 0.35f;

class DismemberRoll {
public:
    explicit DismemberRoll(uint32_t seed = 0x9E3779B9u) : state_(seed ? seed : 0x9E3779B9u) {}
    // A draw in [0, 1), and whether it is under `chance`.
    bool Roll(float chance, float* drawn = nullptr) {
        state_ ^= state_ << 13;
        state_ ^= state_ >> 17;
        state_ ^= state_ << 5;
        const float d = static_cast<float>(state_ >> 8) / 16777216.0f;
        if (drawn) {
            *drawn = d;
        }
        return d < chance;
    }
    void Seed(uint32_t seed) { state_ = seed ? seed : 0x9E3779B9u; }

private:
    uint32_t state_;
};

// --- The mod's own strike: no game animation in the standoff (2026-12-06) ------------------
// > The owner (2026-12-06): "The standoff can be fixed if we follow the same rules as Mushin where
// > we don't use animations, we just dash at and slice, but without Mushin."
// With `strike own` (the default; `strike game` in standoffs.txt brings the game's strike back),
// Mushin's rules hold while a standoff (the game's or the ghost's) or its chain runs, without
// Mushin: the standoff keeps its own slow time (its slot), its kick and its draw-cut wait, but the
// draw-cut no longer lets Y go for the game's strike. It is the first dash strike of the chain
// (OwnDash.h: the mod pulls Jin and makes its own hit as he arrives), and every chained strike
// after it is one too. No game move, finisher, end of a downed enemy's suffering, paired
// reaction or LB press for the game while it runs (OwnRulesHold); the enemies still play their
// own hit and death reactions.

// Whether the standoff's own rules hold now: `strikeOwn` (not `strike game`) and a game's
// standoff, the dash chain or the ghost standoff runs.
inline bool OwnRulesHold(bool strikeOwn, bool running, bool chain, bool ghost) {
    return strikeOwn && (running || chain || ghost);
}

// How many dash strikes the game's standoff's draw-cut opens with `strike own`: itself, and after
// a perfect kick the chain of `chainMost` more (as the game's kill and its chain were before).
inline int OwnStrikesMost(bool perfect, int chainMost) {
    const int most = perfect ? chainMost + 1 : 1;
    return most > kDashMostStruck ? kDashMostStruck : most;
}

// A standoff dash strike's damage: `damage` times the weapon's `plain` (Mushin's PlanStrike),
// raised past his `health` when it kills. `oneHit`: the first strike of a perfect standoff (the
// kick, then the draw-cut; the ghost's too) kills in one hit, whatever his health, as the game's
// standoff kill did.
inline float StandoffHitAmount(float plain, float health, float damage, bool oneHit) {
    const mushin::StrikePlan plan = mushin::PlanStrike(plain, health, damage);
    float amount = std::isfinite(plan.amount) ? plan.amount : 0.0f;
    if ((oneHit || plan.kills) && std::isfinite(health) && !(amount > health)) {
        amount = health + 1.0f;
    }
    return amount;
}

}  // namespace tsv::standoff
