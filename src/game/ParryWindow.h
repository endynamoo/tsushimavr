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
//   - 20:15 live, still none: Jin has no Perfect Parry technique, so the game gives no perfect
//     window at all; one is granted for those attacks (ForceGrade, below).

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

// 2026-12-10 20:15, live: "Why am I not getting perfect parries right now?" The mod judged
// perfects, every grade said "perfect from -1.000": win[1] is -14400 for Jin in every log of the
// day. +0xB119E0 writes -14400 into win[1] for one reason only (+0xB11DF0): Jin has not the
// permission 0x2A PerfectReversal (+0x8E87A0, the player's bytes at person +0x4288; the
// technique "Perfect Parry", not learned on this save), and 0x2A is read nowhere else in the exe.
// With no win[1] the grade's test (+0x86F2E7) goes straight to the plain parry, or (the guard
// held for 30 s, its start long before win[0]) to the block. So for an attack the mod judged
// perfect the grade's frame gets a perfect window too: GRANTED, the mod's own judgment standing
// in for the technique (its slow motion, stagger and counter are the game's). Only for those
// attacks: the game's own LB grades are left as they are.

inline constexpr int kTicksPerSecond = 1440;  // the game's clock
// A granted perfect window: the last 0.05 s before the strike (the game's own shortest, rows 2
// and 3 of its table), never before the parry window's start.
inline constexpr int kGrantTicks = 72;
// The same attack: a later grade's strike within this of the first one's (its timing settles).
inline constexpr int kSameAttackTicks = 360;   // 0.25 s
// A judged perfect still stands this long after the strike it was bound to.
inline constexpr int kAfterStrikeTicks = 360;  // 0.25 s

// What the grade's window test got for one attack.
enum class Force : uint8_t {
    NoIntent,  // the mod judged no perfect for it: the game's own grade
    NoWindow,  // no parry window (no strike time, or it is past): left alone
    Kept,      // the guard's start already inside the perfect window
    Moved,     // the guard's start put inside it
};
struct Forced {
    int start = kNone;        // the guard's start to grade with
    int perfectFrom = kNone;  // win[1] to grade with
    Force how = Force::NoIntent;
    bool granted = false;     // win[1] was -14400 (no PerfectReversal): the mod's
};

// The guard's start and win[1] the game grades with, for an attack the mod judged perfect: the
// start inside the perfect window [win1, win4] (kept if it is already, else win1); with no
// win[1] of the game's (-14400), one granted: max(win0, win4 - kGrantTicks).
inline Forced ForceGrade(int start, const int win[5], bool intent) {
    Forced f;
    f.start = start;
    f.perfectFrom = win[1];
    if (!intent) return f;
    if (win[4] == kNone || win[0] == kNone || win[0] > win[4]) {
        f.how = Force::NoWindow;
        return f;
    }
    if (win[1] == kNone || win[1] < win[0] || win[1] > win[4]) {
        f.granted = win[1] == kNone;
        if (!f.granted) {  // not the game's shape: left alone
            f.how = Force::NoWindow;
            return f;
        }
        f.perfectFrom = win[4] - kGrantTicks > win[0] ? win[4] - kGrantTicks : win[0];
    }
    if (start != kNone && start >= f.perfectFrom && start <= win[4]) {
        f.how = Force::Kept;
        return f;
    }
    f.start = f.perfectFrom;
    f.how = Force::Moved;
    return f;
}

// The old name, for the start alone.
inline int ForcedStart(int start, const int win[5], bool intent) { return ForceGrade(start, win, intent).start; }

// One attack the mod judged perfect, from the judgment to the game's answer, for the log line
// "parry: perfect (mod) -> the game's perfect: yes/no (why)".
enum class Outcome : uint8_t {
    Waiting,     // nothing yet
    Graded,      // the game graded the attack on Jin, his guard not up
    GuardUp,     // his guard up (its tag), but the attack unblockable (+0x87AA70 -1)
    Blockable,   // his guard up and the attack blockable, the judgment not claimed (another strike)
    NoWindow,    // his guard up, but +0xB119E0 gave no window (no strike time)
    Forced,      // the window test ran with the forced start: perfect follows
    Perfect,     // the game's perfect branch (+0x86F308)
    Plain,       // the game's plain parry branch (+0x86F316) after all
};

// Why the game's perfect did not come, for the log (Outcome at the end; whether the mod met the hit
// itself, dropping it before the game saw it; whether a hit of that weapon reached Jin after the
// judgment; whether the judgment came inside the attack's hit window, after its last grade).
// Live 2026-12-10 20:39: the game grades an attack (+0x86F0F0) while it winds up (states 0 and 1)
// and when Jin's guard starts, never at the hit: a judgment inside the hit window is too late, and
// most "never graded" ones were judged against an enemy that was not attacking at all.
inline const char* WhyNot(Outcome o, bool byMod, bool hit = false, bool late = false) {
    switch (o) {
        case Outcome::Waiting:
            if (byMod) return "the mod met the hit itself, with no guard of the game's up at the strike: the game never graded it";
            if (late) return "judged inside the attack's hit window, after the game's last grade of it: too late for the game's perfect";
            if (hit) return "its hit reached Jin, but the game graded none of it after the judgment";
            return "no attack of that enemy came at Jin then (he was not attacking, or it missed): nothing to grade";
        case Outcome::Graded:
            return "every grade of the attack found Jin's guard down (the game's guard came too late, or was let go before the strike)";
        case Outcome::GuardUp:
            return "the attack is unblockable (his guard was up, the game lets no guard stop it): a dodge only";
        case Outcome::Blockable:
            return "the game graded it with his guard up, but for another strike of that weapon than the one judged";
        case Outcome::NoWindow:
            return "his guard was up, but the attack had no parry window then (+0xB119E0 said no)";
        case Outcome::Plain:
            return "the game's grade went to the plain parry after the forced start";
        case Outcome::Forced:
            return "the window test was forced, but the game's perfect branch (+0x86F308) was not seen";
        case Outcome::Perfect:
            return "";
    }
    return "";
}

// The attacks the mod judged perfect just now (their weapons), for the game's grade: a few slots,
// lock-free (BlockHit writes on its thread, the grade reads on the game's). A judgment stands for
// that ONE attack: the first grade that has a strike time binds it, later grades of the same
// strike (the game grades an attack several times) are forced too, another strike is not.
class Intents {
public:
    void Note(uintptr_t weapon, uint64_t tick, bool byMod = false, bool late = false) {
        if (!weapon) return;
        Slot* s = nullptr;
        for (Slot& t : slots_) {
            if (t.weapon.load(std::memory_order_relaxed) == weapon) {
                s = &t;
                break;
            }
        }
        if (!s) s = &slots_[next_.fetch_add(1, std::memory_order_relaxed) % kSlots];
        s->tick.store(0, std::memory_order_relaxed);
        s->weapon.store(weapon, std::memory_order_relaxed);
        s->impact.store(kNone, std::memory_order_relaxed);
        s->outcome.store(static_cast<uint8_t>(Outcome::Waiting), std::memory_order_relaxed);
        s->byMod.store(byMod, std::memory_order_relaxed);
        s->late.store(late, std::memory_order_relaxed);
        s->hit.store(false, std::memory_order_relaxed);
        s->granted.store(false, std::memory_order_relaxed);
        s->logged.store(false, std::memory_order_relaxed);
        s->tick.store(tick, std::memory_order_relaxed);
    }
    // A judgment again for a weapon whose judgment still stands, not answered yet (the press, then
    // the mod at the hit, or a press again): the game's grades so far are kept (the log's answer
    // and the hit's hand-off read them), and the strike is bound anew by the next grade. Else a
    // new judgment (Note).
    void NoteAgain(uintptr_t weapon, uint64_t tick, bool byMod = false, bool late = false, uint64_t ms = kIntentMs) {
        Slot* s = Find(weapon, tick, ms);
        if (!s || s->logged.load(std::memory_order_relaxed)) {
            Note(weapon, tick, byMod, late);
            return;
        }
        if (byMod) s->byMod.store(true, std::memory_order_relaxed);
        s->impact.store(kNone, std::memory_order_relaxed);
    }
    // A hit of `weapon` reached Jin (BlockHit's request hook) while its judgment stands.
    void NoteHit(uintptr_t weapon, uint64_t now, uint64_t ms = kIntentMs) {
        if (Slot* s = Find(weapon, now, ms)) s->hit.store(true, std::memory_order_relaxed);
    }
    // The furthest the game's grades of a judged attack got so far (Waiting: none, or no judgment).
    Outcome Seen(uintptr_t weapon, uint64_t now, uint64_t ms = kIntentMs) {
        Slot* s = Find(weapon, now, ms);
        return s ? static_cast<Outcome>(s->outcome.load(std::memory_order_relaxed)) : Outcome::Waiting;
    }
    // Does a judged perfect stand for this grade of `weapon`'s attack? `now` in ms, `impact` the
    // grade's strike time (kNone: not known), `gameNow` the game's clock (1/1440 s).
    bool Claim(uintptr_t weapon, uint64_t now, int impact, int gameNow, uint64_t ms = kIntentMs) {
        Slot* s = Find(weapon, now, ms);
        if (!s) return false;
        const int bound = s->impact.load(std::memory_order_relaxed);
        if (bound != kNone) {
            if (gameNow != kNone && gameNow > bound + kAfterStrikeTicks) return false;  // past it
            if (impact != kNone && (impact < bound - kSameAttackTicks || impact > bound + kSameAttackTicks)) {
                return false;  // another strike
            }
            return true;
        }
        if (impact != kNone) s->impact.store(impact, std::memory_order_relaxed);
        return true;
    }
    // The old way: a claim with no strike time.
    bool Take(uintptr_t weapon, uint64_t now, uint64_t ms = kIntentMs) {
        return Claim(weapon, now, kNone, kNone, ms);
    }
    // What the game did with a judged attack: kept as the furthest step (Perfect and Plain end it).
    void Mark(uintptr_t weapon, uint64_t now, Outcome o, bool granted = false, uint64_t ms = kIntentMs) {
        Slot* s = Find(weapon, now, ms);
        if (!s) return;
        const uint8_t was = s->outcome.load(std::memory_order_relaxed);
        if (was == static_cast<uint8_t>(Outcome::Perfect) || was == static_cast<uint8_t>(Outcome::Plain)) return;
        if (static_cast<uint8_t>(o) > was) s->outcome.store(static_cast<uint8_t>(o), std::memory_order_relaxed);
        if (granted) s->granted.store(true, std::memory_order_relaxed);
    }
    // A judged attack whose grade the game is forcing toward its perfect (the window test ran
    // with the forced start), not yet answered: its slow motion may follow, so the mod's own
    // counter waits (ParryCounter.h). Only for `holdMs` after the judgment.
    bool ForcedPending(uint64_t now, uint64_t holdMs) const {
        for (const Slot& s : slots_) {
            const uint64_t t = s.tick.load(std::memory_order_relaxed);
            if (!t || s.logged.load(std::memory_order_relaxed) || now < t || now - t > holdMs) continue;
            if (s.outcome.load(std::memory_order_relaxed) == static_cast<uint8_t>(Outcome::Forced)) return true;
        }
        return false;
    }
    // One answer per judged attack, once: `yes` the game's perfect came; else when the judgment
    // ran out (`now` past it) with what stopped it. False: nothing to say (yet).
    struct Answer {
        uintptr_t weapon = 0;
        bool yes = false;
        bool granted = false;
        bool byMod = false;
        bool hit = false;
        bool late = false;
        Outcome outcome = Outcome::Waiting;
    };
    bool NextAnswer(uint64_t now, Answer* out, uint64_t ms = kIntentMs) {
        for (Slot& s : slots_) {
            const uint64_t t = s.tick.load(std::memory_order_relaxed);
            if (!t || s.logged.load(std::memory_order_relaxed)) continue;
            const auto o = static_cast<Outcome>(s.outcome.load(std::memory_order_relaxed));
            const bool done = o == Outcome::Perfect || o == Outcome::Plain || (now >= t && now - t > ms);
            if (!done) continue;
            if (s.logged.exchange(true, std::memory_order_relaxed)) continue;
            out->weapon = s.weapon.load(std::memory_order_relaxed);
            out->outcome = o;
            out->yes = o == Outcome::Perfect;
            out->granted = s.granted.load(std::memory_order_relaxed);
            out->byMod = s.byMod.load(std::memory_order_relaxed);
            out->hit = s.hit.load(std::memory_order_relaxed);
            out->late = s.late.load(std::memory_order_relaxed);
            return true;
        }
        return false;
    }

private:
    static constexpr int kSlots = 8;
    struct Slot {
        std::atomic<uintptr_t> weapon{0};
        std::atomic<uint64_t> tick{0};
        std::atomic<int> impact{kNone};
        std::atomic<uint8_t> outcome{0};
        std::atomic<bool> byMod{false};
        std::atomic<bool> late{false};
        std::atomic<bool> hit{false};
        std::atomic<bool> granted{false};
        std::atomic<bool> logged{true};
    };
    Slot* Find(uintptr_t weapon, uint64_t now, uint64_t ms) {
        if (!weapon) return nullptr;
        for (Slot& s : slots_) {
            if (s.weapon.load(std::memory_order_relaxed) != weapon) continue;
            const uint64_t t = s.tick.load(std::memory_order_relaxed);
            if (t && now >= t && now - t <= ms) return &s;
        }
        return nullptr;
    }
    Slot slots_[kSlots];
    std::atomic<unsigned> next_{0};
};

// The game's grades of an attack: it is coming at Jin (graded at all), and the game saw his guard
// (it would block it at least, so its hit may go to the game: below GuardUp the game's own
// outcome, fixed before the hit, is a hit on Jin).
inline bool AttackComing(Outcome o) { return o >= Outcome::Graded; }
inline bool GuardSeen(Outcome o) { return o >= Outcome::Blockable; }

// A perfect's guard held until its strike (live 2026-12-10 20:39:28: LB 176 ms before the
// predicted meeting, held 326 ms, and the hit window opened 669 ms after LB: every grade found the
// guard down). While the game grades that attack on Jin and its window has not opened, the guard
// is kept up (at most kPerfectWaitMost after the press), then kPerfectAfterOpen past the window's
// opening (the grade before the strike), then let go for the counter. The judgment's thresholds
// are not touched: only how long the guard it asked for stays up.
inline constexpr double kPerfectWaitMost = 1.0;    // s after the press
inline constexpr double kPerfectAfterOpen = 0.15;  // s past the window's opening
inline constexpr unsigned kPerfectKeepMs = 80;     // the hold kept this far ahead
// How long from now the guard should still be held (ms), 0: no more than its own hold.
// `sinceOpen` < 0: its hit window has not opened since the press.
inline unsigned PerfectGuardMoreMs(double sincePress, double sinceOpen, bool coming) {
    if (!(sincePress >= 0.0)) return 0;
    if (sinceOpen >= 0.0) {
        return sinceOpen < kPerfectAfterOpen ? static_cast<unsigned>((kPerfectAfterOpen - sinceOpen) * 1000.0) + 1 : 0;
    }
    if (!coming || sincePress >= kPerfectWaitMost) return 0;
    return kPerfectKeepMs;
}

// A parry pressed for the game earlier whose guard was let go before its attack's hit window
// opened (the strike came later than the blades' predicted meeting; 20:39:40.227: a soft parry's
// guard 812 ms before the strike, then the mod met it as a perfect): the guard may be asked again
// before the strike, for a perfect only, at least kPressAgainAfter after the first press. Blocks
// and soft parries as before.
inline constexpr double kPressAgainAfter = 0.3;  // s
inline bool MayPressAgainForPerfect(bool pressed, bool pressedBlock, bool guardUp, bool windowOpen,
                                    double sincePress) {
    return pressed && !pressedBlock && !guardUp && !windowOpen && sincePress >= kPressAgainAfter;
}

inline Intents& PerfectIntents() {
    static Intents i;
    return i;
}

}  // namespace tsv::parrywindow
