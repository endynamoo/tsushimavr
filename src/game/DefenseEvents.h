#pragma once

// Defense events: one bus for every parry, block and dodge, whatever the weapon (2026-12-08).
// No game code here, so it is tested on its own (defense_events_selftest). The research and
// the map of every detector and consumer: docs/DEFENSE-EVENTS.md.
//
// The owner, bout 237: "the perfect parry and the perfect dodge for the tanto might be struggling
// to execute ... If we aren't decoupling parries, we need to start doing that. Same with dodges.
// Everything needs to be decoupled so it can be modular and fed to the next one if the next one
// needs it."
//
// Before this, each consumer read the detectors by itself: the katana's counter, the dodge
// counter, the tanto impale and Iai read blockhit::CounterWindow / CounterIsDodge (the game's
// slow motion), the parry kick read blockhit::LastArmPerfect, and the mod's own grade of a
// parry (BladeBlock.h, PoleParry.h) reached nobody but the LB press. Now:
//   - DETECTORS publish one Event each (BlockHit.cpp: the mod's grade at LB, the mod meeting an
//     attack, an arm guard; the game's slow motion opening after LB or B; a plain B press);
//   - CONSUMERS subscribe (a Cursor with a mask of kinds) and read what they need;
//   - each weapon has ONE row of Rules (RulesFor): how its parries are graded (the tanto's blade
//     is 26 cm, the katana's 80: looser speeds, angles and distance), what its counter asks, and
//     what it falls back to when the game refuses (AfterRefusal).
// The katana's row is the values it always had, so the katana behaves as before.

#include <cmath>
#include <cstdint>
#include <cstdio>
#include <mutex>

namespace tsv::defense {

inline constexpr char kName[] = "defense";

// --- The event -----------------------------------------------------------------------------

enum class Kind : uint8_t { PerfectParry, Parry, Block, PerfectDodge, Dodge };
inline constexpr int kKinds = 5;

inline const char* KindName(Kind k) {
    switch (k) {
        case Kind::PerfectParry: return "perfect parry";
        case Kind::Parry: return "parry";
        case Kind::Block: return "block";
        case Kind::PerfectDodge: return "perfect dodge";
        case Kind::Dodge: return "dodge";
    }
    return "?";
}

// A mask of kinds, for a subscription.
inline constexpr uint32_t Bit(Kind k) { return 1u << static_cast<uint32_t>(k); }
inline constexpr uint32_t kAllKinds = (1u << kKinds) - 1u;
inline constexpr uint32_t kPerfects = Bit(Kind::PerfectParry) | Bit(Kind::PerfectDodge);

// Who decided it: the mod's own grade (the blade's angle, swing and turn; the arm's swing), or
// the game (its slow motion after LB or B: the only perfect parry or dodge the game honours).
enum class Source : uint8_t { Mod, Game };

inline const char* SourceName(Source s) { return s == Source::Game ? "the game's" : "the mod's"; }

// The weapon that made it. One row of Rules each.
enum class Weapon : uint8_t { Katana, Tanto, Hands, Foreign };
inline constexpr int kWeapons = 4;

inline const char* WeaponName(Weapon w) {
    switch (w) {
        case Weapon::Katana: return "katana";
        case Weapon::Tanto: return "tanto";
        case Weapon::Hands: return "hands";
        case Weapon::Foreign: return "an enemy's weapon";
    }
    return "?";
}

struct Event {
    Kind kind = Kind::Block;
    Source source = Source::Mod;
    Weapon weapon = Weapon::Katana;
    uint64_t time = 0;        // GetTickCount64 of the detection
    uintptr_t attacker = 0;   // whose attack, 0 if not known (a dodge, the game's slow motion)
    int hand = 0;             // 0 the main (right) hand, 1 the other (second blade, left arm)
    float quality = 0.0f;     // 0 (a bare block) to 1 (a perfect parry or dodge)
    float apart = -1.0f;      // cm between the blades where they met, below 0 if not known
    float off = -1.0f;        // degrees from a right angle to the attack, below 0 if not known
    float swing = -1.0f;      // cm/s of the blade's (or arm's) swing into it, below 0 if not known
    bool gameWindow = false;  // the game's counter window (its slow motion) is open now
    float timeScale = 1.0f;   // the game's time scale at the detection (NAN if not read)
    uint32_t id = 0;          // set by the bus: 1, 2, 3 ...
};

// How good a guard is, for Event::quality.
inline float QualityOf(Kind k) {
    switch (k) {
        case Kind::PerfectParry:
        case Kind::PerfectDodge: return 1.0f;
        case Kind::Parry: return 0.66f;
        case Kind::Dodge: return 0.5f;
        case Kind::Block: return 0.33f;
    }
    return 0.0f;
}

// --- The bus -------------------------------------------------------------------------------

// A subscription: the kinds it wants, and the next event id it has not read.
struct Cursor {
    uint32_t mask = kAllKinds;
    uint32_t next = 1;
    uint32_t missed = 0;  // events that fell out of the ring before it read them
};

// A ring of the newest kSize events. Not thread-safe by itself: SharedBus is.
class Bus {
public:
    static constexpr uint32_t kSize = 64;

    // Publishes `e` once; returns its id.
    uint32_t Publish(Event e) {
        e.id = ++last_;
        ring_[e.id % kSize] = e;
        ++count_[static_cast<int>(e.kind) % kKinds];
        return e.id;
    }
    // A cursor that reads only what is published from now on.
    Cursor Subscribe(uint32_t mask) const {
        Cursor c;
        c.mask = mask;
        c.next = last_ + 1;
        return c;
    }
    // The next event for `c` (in order), or false when it has read them all.
    bool Next(Cursor& c, Event* out) {
        const uint32_t oldest = last_ >= kSize ? last_ - kSize + 1 : 1;
        if (c.next < oldest) {
            c.missed += oldest - c.next;
            c.next = oldest;
        }
        while (c.next <= last_) {
            const Event& e = ring_[c.next % kSize];
            ++c.next;
            if (c.mask & Bit(e.kind)) {
                if (out) *out = e;
                return true;
            }
        }
        return false;
    }
    // The newest event of the kinds in `mask`, if any is still in the ring.
    bool Latest(uint32_t mask, Event* out) const {
        const uint32_t oldest = last_ >= kSize ? last_ - kSize + 1 : 1;
        for (uint32_t id = last_; id >= oldest && id > 0; --id) {
            const Event& e = ring_[id % kSize];
            if (mask & Bit(e.kind)) {
                if (out) *out = e;
                return true;
            }
        }
        return false;
    }
    uint32_t last() const { return last_; }
    uint32_t count(Kind k) const { return count_[static_cast<int>(k) % kKinds]; }

private:
    Event ring_[kSize] = {};
    uint32_t last_ = 0;
    uint32_t count_[kKinds] = {};
};

// The bus with a lock: detectors and consumers run on different threads.
class SharedBus {
public:
    uint32_t Publish(const Event& e) {
        std::lock_guard lock(lock_);
        return bus_.Publish(e);
    }
    Cursor Subscribe(uint32_t mask) {
        std::lock_guard lock(lock_);
        return bus_.Subscribe(mask);
    }
    bool Next(Cursor& c, Event* out) {
        std::lock_guard lock(lock_);
        return bus_.Next(c, out);
    }
    bool Latest(uint32_t mask, Event* out) {
        std::lock_guard lock(lock_);
        return bus_.Latest(mask, out);
    }
    uint32_t Count(Kind k) {
        std::lock_guard lock(lock_);
        return bus_.count(k);
    }

private:
    std::mutex lock_;
    Bus bus_;
};

// The one bus of the mod (every detector publishes here).
inline SharedBus& Global() {
    static SharedBus bus;
    return bus;
}

// --- The per-weapon rules: ONE table -------------------------------------------------------

// What a counter does when the game refuses it (its dive or counter never started).
enum class Fallback : uint8_t {
    X,    // the game's X (the katana's: Mushin's dive and the dodge counter press X)
    Own,  // X while the game's slow motion lasts, else the mod's own counter strike (always lands)
    None,
};

inline const char* FallbackName(Fallback f) {
    switch (f) {
        case Fallback::X: return "X";
        case Fallback::Own: return "own";
        case Fallback::None: return "none";
    }
    return "?";
}

struct Rules {
    // Grading a parry (BlockHit.cpp): the measured value is divided by the scale before the
    // katana's thresholds (BladeBlock.h, PoleParry.h) judge it, so 1 is the katana's own and
    // 0.5 halves what this weapon needs. `swingScale` for the swing (cm/s), `angleScale` for
    // the degrees from a right angle (above 1: looser), `turnScale` for the turn, `nearScale`
    // for how far apart (cm) the blades may be and still meet.
    float swingScale = 1.0f;
    float angleScale = 1.0f;
    float turnScale = 1.0f;
    float nearScale = 1.0f;
    // The counter after the game's perfect parry or dodge: a swing of `counterSpeed` cm/s or
    // more asks it at the nearest enemy within `counterReach` cm and `counterCone` degrees of
    // the view; `graceMs` after the window closes it still may.
    float counterSpeed = 600.0f;
    float counterReach = 500.0f;
    float counterCone = 70.0f;
    float graceMs = 0.0f;
    bool takesDodge = false;  // its counter takes a perfect DODGE's window too (not only a parry's)
    // When the game refuses: AfterRefusal.
    Fallback fallback = Fallback::X;
    float fallbackReach = 0.0f;   // cm: the mod's own strike reaches this far (0: never)
    float fallbackDamage = 0.0f;  // times the weapon's hit
    // The mod's own perfect parry with no slow motion of the game's after it (the game did not
    // honour it): after `modWaitMs` (the game's own starts 90 to 300 ms after LB: SlowMotion.h),
    // for `modWindowMs` a swing strikes as the counter, by the mod (0: no such window).
    uint32_t modWaitMs = 400;
    uint32_t modWindowMs = 0;
};

// The katana: exactly what it had before the bus (BladeBlock.h, dodge_counter.txt's defaults,
// Mushin's dive falling back to X). No own window: the game's perfect parry alone counters.
inline constexpr Rules kKatana{1.0f, 1.0f, 1.0f, 1.0f, 600.0f, 500.0f, 70.0f, 0.0f, false,
                               Fallback::X, 0.0f, 0.0f, 400, 0};

// The tanto: a 26 cm blade (Tanto.h kTipEnd) against the katana's 80, so its tip moves about a
// third as fast for the same wrist: it needs 45% of the katana's swing, 80% of its turn, angles
// 25% wider and 30% more distance between the blades. Its counter is the tanto impale's
// (tanto_impale.txt's defaults: 500 cm/s, 5 m, 45 degrees, 300 ms of grace), and it takes a
// perfect dodge's window too (bout 237: the dodge's went to the katana's dash, and the game
// took the tanto from the hand). Refused, it falls back to X in the slow motion, then to the
// mod's own counter strike within 2.5 m at 2x the weapon's hit; and a perfect parry of the
// mod's that the game did not honour opens the mod's own 1.2 s window.
inline constexpr Rules kTanto{0.45f, 1.25f, 0.8f, 1.3f, 500.0f, 500.0f, 45.0f, 300.0f, true,
                              Fallback::Own, 250.0f, 2.0f, 400, 1200};

// The bare hands: graded by their own surfaces (HandWeapon.h) and countered by the parry kick
// (ParryKick.h); the row is the katana's numbers, unused for grading.
inline constexpr Rules kHands{1.0f, 1.0f, 1.0f, 1.0f, 600.0f, 500.0f, 70.0f, 0.0f, false,
                              Fallback::None, 0.0f, 0.0f, 400, 0};

// An enemy's weapon in the hand: the katana's grading, no counter of its own.
inline constexpr Rules kForeign{1.0f, 1.0f, 1.0f, 1.0f, 600.0f, 500.0f, 70.0f, 0.0f, false,
                                Fallback::None, 0.0f, 0.0f, 400, 0};

inline const Rules& RulesFor(Weapon w) {
    switch (w) {
        case Weapon::Katana: return kKatana;
        case Weapon::Tanto: return kTanto;
        case Weapon::Hands: return kHands;
        case Weapon::Foreign: return kForeign;
    }
    return kKatana;
}

// The measured values as the katana's thresholds should see them (Rules above).
inline float GradeSwing(const Rules& r, float swing) {
    return r.swingScale > 0.0f && std::isfinite(swing) ? swing / r.swingScale : swing;
}
inline float GradeAngle(const Rules& r, float off) {
    return r.angleScale > 0.0f && std::isfinite(off) ? off / r.angleScale : off;
}
inline float GradeTurn(const Rules& r, float turned) {
    return r.turnScale > 0.0f && std::isfinite(turned) ? turned / r.turnScale : turned;
}
inline float GradeReach(const Rules& r, float reach) {
    return r.nearScale > 0.0f && std::isfinite(reach) ? reach * r.nearScale : reach;
}

// --- The fallback decision -----------------------------------------------------------------

enum class After : uint8_t { PressX, OwnStrike, Nothing };

inline const char* AfterName(After a) {
    switch (a) {
        case After::PressX: return "X (the game's own counter)";
        case After::OwnStrike: return "the mod's own counter strike";
        case After::Nothing: return "nothing";
    }
    return "?";
}

// What follows a counter the game refused (its dive or counter started nothing). `slowMotion`:
// the game's slow motion still on; `apart`: cm to the enemy (below 0: not known).
//   X:    X, always (the katana: Mushin's dive and the dodge counter, as before).
//   Own:  X while the slow motion lasts (the game honours X there: bout 237, 16:40:17, its dash
//         strike started 24 ms after X when 72 asks of the dive had been refused), with the
//         mod's own strike as X's own fallback hit; after it, the mod's own strike if he is
//         within `fallbackReach`; else nothing.
//   None: nothing.
inline After AfterRefusal(const Rules& r, bool slowMotion, float apart) {
    switch (r.fallback) {
        case Fallback::X: return After::PressX;
        case Fallback::Own:
            if (slowMotion) return After::PressX;
            return apart >= 0.0f && apart <= r.fallbackReach ? After::OwnStrike : After::Nothing;
        case Fallback::None: return After::Nothing;
    }
    return After::Nothing;
}

// --- The mod's own counter window (the fallback for a perfect parry the game did not honour) --

// Fed with the weapon's events: a perfect parry of the MOD's arms it; the game's own perfect
// parry or dodge (its slow motion) cancels it, since the game's counter is the real one. It is
// live from `modWaitMs` after the parry for `modWindowMs`, for one strike, and never for the
// swing that made the parry (`swingAtParry`).
class ModWindow {
public:
    enum class Change : uint8_t { None, Armed, Superseded };

    Change Feed(const Event& e, const Rules& r, uint32_t swingNow) {
        if (e.source == Source::Game && (e.kind == Kind::PerfectParry || e.kind == Kind::PerfectDodge)) {
            const bool was = armed_;
            armed_ = false;
            return was ? Change::Superseded : Change::None;
        }
        if (e.source == Source::Mod && e.kind == Kind::PerfectParry && r.modWindowMs > 0) {
            armed_ = true;
            used_ = false;
            at_ = e.time;
            attacker_ = e.attacker;
            swingAtParry_ = swingNow;
            ++count_;
            return Change::Armed;
        }
        return Change::None;
    }
    // A swing may strike now. `gameWindow`: the game's counter window is open (its own wins).
    bool Live(uint64_t now, const Rules& r, bool gameWindow, uint32_t swing) const {
        if (!armed_ || used_ || gameWindow || swing == swingAtParry_ || now < at_) return false;
        const uint64_t since = now - at_;
        return since >= r.modWaitMs && since <= static_cast<uint64_t>(r.modWaitMs) + r.modWindowMs;
    }
    // Over: armed, and past its end.
    bool Expired(uint64_t now, const Rules& r) const {
        return armed_ && !used_ && now >= at_ &&
               now - at_ > static_cast<uint64_t>(r.modWaitMs) + r.modWindowMs;
    }
    void Use() { used_ = true; }
    void Disarm() { armed_ = false; }
    bool armed() const { return armed_; }
    bool used() const { return used_; }
    uint64_t at() const { return at_; }
    uintptr_t attacker() const { return attacker_; }
    uint32_t count() const { return count_; }

private:
    bool armed_ = false;
    bool used_ = false;
    uint64_t at_ = 0;
    uintptr_t attacker_ = 0;
    uint32_t swingAtParry_ = 0;
    uint32_t count_ = 0;
};

// For the log: one line of an event.
inline int Describe(const Event& e, char* out, size_t size) {
    return std::snprintf(out, size, "#%u %s %s by the %s (hand %d), quality %.2f, attacker %llX, "
                         "%.1f cm apart, %.1f deg off, swing %.0f cm/s, the game's window %s, "
                         "time scale %.2f",
                         e.id, SourceName(e.source), KindName(e.kind), WeaponName(e.weapon), e.hand,
                         e.quality, static_cast<unsigned long long>(e.attacker), e.apart, e.off,
                         e.swing, e.gameWindow ? "open" : "shut", e.timeScale);
}

}  // namespace tsv::defense
