#pragma once

// The practice yard (docs/VR-MAIN-MENU.md 4.2 and 4.4, the smallest slice, 2026-12-09). The
// owner: a yard with training dummies, so players can practise before going out.
//
// The game has no dummy actor (only a Mongol camp prop, VR-MAIN-MENU.md 4.2), so the dummies are
// real enemies held passive: the mod's real hits, blocks, sparks and dismemberment all work on
// them. The menu's realm is the mod's own drawing, not a level, so the yard is the world of the
// newest save:
//   1. The menu's "Practice yard" (main_menu.txt `yard on`) loads the newest save as Continue
//      does, and arms the yard.
//   2. Once Jin has been in the world for kSettleMs, three posts are set 5 m ahead of him (4 to
//      6 m, Posts), and one dummy is made for each through the spawn system (caller Yard, faction
//      Mongol): a copy of the roster entry of a living melee enemy of the game's near Jin
//      (enemies::MakeCopyNear, DummyArchetype), in that enemy's roster. Its person appears where
//      the game spawns that entry and is led to its post (roommove::Lead, as Ghost Host's clones).
//   3. Held passive: the enemy directors' waves tell each member what to do with SetInstruction
//      (+0xA84280; docs/RE-NOTES.md "Attackers at once"): 3 attack now, 2 close in, 1 hold back, 0
//      not an attacker. The brain itself only starts an attack (4) after a 3. The yard's hook at
//      that function's start gives a dummy 1 (hold back) instead of 3 or 2 (Held), so the waves
//      never send a dummy in. A dummy is known by its brain: the holder's +0x28 is the brain,
//      which is the person's +0xA58 (+0x699BD0 returns it; +0xA85A90, +0xA85B60 read it so).
//   4. A dummy that falls comes back after kRespawnMs (a new member, the same post).
//   5. It ends when Jin leaves the yard (kLeaveCm: a load, a fast travel), when the yard is
//      switched off, or when the armed load never comes (kArmMs). Nothing of the yard is saved:
//      the dummies are roster members in memory only, and the yard writes no save.
//
// Not known [guess]: whether an enemy's own reactions (a counter after his block, a kick) start
// an attack without a 3; the game side logs it ("attacked anyway") when a dummy's instruction is
// 4. With no living melee enemy of the game's within kHostNearCm of Jin (a quiet save spot), no
// dummy can be made (the spawn system makes members only in a roster the game started): the yard
// waits and says so in the log.
//
// The training yard (docs/TRAINING-YARD-RESEARCH.md, the beta gate, 2026-12-14) builds on it:
//   - the yard comes to you: the in-game VR menu's "Training yard" page starts it where you stand
//     (StartHere: no load, a short settle), Leave ends it (Stop), Reset dummies makes them again;
//   - a fourth, far post 15 m straight ahead for the bow lesson (made only while it is wanted);
//   - the sparring partner: the middle post's dummy is not held while sparring is on;
//   - while it runs EVERY melee attacker is held (HoldThis), not only the dummies, so the real
//     enemies that wander in stand and guard. The hook is InstructionHook.h's (one owner).
//
// The pure part (practice_yard_selftest): the posts, the hold, who may be a dummy, the yard's
// state machine. The game side is PracticeYardGame.cpp.

#include <cmath>
#include <cstdint>

#include "game/AnimalKind.h"

namespace tsv::practiceyard {

inline constexpr const char* kName = "training yard";

inline constexpr int kDummies = 3;                // the near posts
inline constexpr int kFarPost = 3;                // the bow lesson's post, straight ahead
inline constexpr int kPosts = 4;                  // the near ones and the far one
inline constexpr int kSparPost = 1;               // the middle near post: the sparring partner
inline constexpr float kFarCm = 1500.0f;          // the far post's distance
inline constexpr float kAheadCm = 500.0f;         // the posts' distance from Jin at the start
inline constexpr float kNearestCm = 400.0f;       // the band the posts must keep (4 to 6 m)
inline constexpr float kFarthestCm = 600.0f;
inline constexpr float kSpreadRad = 0.6109f;      // 35 degrees between posts (2.9 m apart at 5 m)
inline constexpr float kLeaveCm = 10000.0f;       // Jin 100 m from the yard: he left it
inline constexpr float kHostNearCm = 30000.0f;    // a donor enemy within 300 m of Jin
inline constexpr uint64_t kSettleMs = 4000;       // Jin in the world this long before the posts
inline constexpr uint64_t kHereSettleMs = 1000;   // started from the in-game menu: already there
inline constexpr uint64_t kRespawnMs = 4000;      // a fallen dummy comes back after this
inline constexpr uint64_t kRetryMs = 2000;        // a refused or vanished dummy is asked again
inline constexpr uint64_t kArmMs = 300000;        // the armed load must come within 5 minutes

// --- The posts --------------------------------------------------------------------------------

// The three posts (world X, Y in cm) ahead of Jin at `jin` facing `yaw` (radians, 0 is +X): the
// middle one straight ahead, the others kSpreadRad to each side, all kAheadCm away. False if
// the inputs are not numbers.
inline bool Posts(const float jin[2], float yaw, float out[kDummies][2]) {
    if (!std::isfinite(jin[0]) || !std::isfinite(jin[1]) || !std::isfinite(yaw)) return false;
    for (int i = 0; i < kDummies; ++i) {
        const float a = yaw + static_cast<float>(i - 1) * kSpreadRad;
        out[i][0] = jin[0] + std::cos(a) * kAheadCm;
        out[i][1] = jin[1] + std::sin(a) * kAheadCm;
    }
    return true;
}

// The far post (the bow lesson's): kFarCm straight ahead.
inline bool FarPost(const float jin[2], float yaw, float out[2]) {
    if (!std::isfinite(jin[0]) || !std::isfinite(jin[1]) || !std::isfinite(yaw)) return false;
    out[0] = jin[0] + std::cos(yaw) * kFarCm;
    out[1] = jin[1] + std::sin(yaw) * kFarCm;
    return true;
}

inline float FlatCm(const float a[2], const float b[2]) {
    return std::hypot(a[0] - b[0], a[1] - b[1]);
}

// --- The hold ---------------------------------------------------------------------------------

// The waves' instructions (docs/RE-NOTES.md "Attackers at once").
inline constexpr int32_t kNotAttacker = 0, kHoldBack = 1, kCloseIn = 2, kAttackNow = 3,
                         kAttacking = 4;

// What a dummy is told instead of `told`: hold back for attack now and close in; anything else
// (0, 1, the game's "none" -1, and 4 to 6, which the waves never give) as it is.
inline int32_t Held(int32_t told) {
    return told == kAttackNow || told == kCloseIn ? kHoldBack : told;
}

// Whether an attack or close-in order for a brain is turned to hold back: while the yard runs,
// every melee attacker's is (the dummies and the real enemies near), except the sparring
// partner's while sparring is on. Not running: nobody's.
inline bool HoldThis(bool running, bool sparPartner, bool sparring) {
    return running && !(sparPartner && sparring);
}

// --- Who may be a dummy -----------------------------------------------------------------------

// The game's archetype flags (AnimalKind.h's table): 0x20 a melee kind (the melee chooser's,
// RE-NOTES "Archers with melee"), 0x40 a ranged one, 0x20000 a villager, 0x01000000 the named
// ones (the Khan, Samurai, the weapon master, a warlord).
inline constexpr uint32_t kMeleeFlag = 0x20, kRangedFlag = 0x40, kVillagerFlag = 0x20000,
                          kNamedFlag = 0x01000000;

// A person of a melee kind, not ranged, not a villager, not a named one, not an animal.
inline bool DummyArchetype(int32_t archetype) {
    if (!animal::Known(archetype)) return false;
    const uint32_t f = animal::Flags(archetype);
    return (f & animal::kPersonFlag) && !(f & animal::kAnimalFlag) && (f & kMeleeFlag) &&
           !(f & (kRangedFlag | kVillagerFlag | kNamedFlag));
}

// --- The yard's state machine -----------------------------------------------------------------

enum class Phase : uint8_t { Off, Armed, Running };

inline const char* PhaseName(Phase p) {
    switch (p) {
        case Phase::Off: return "off";
        case Phase::Armed: return "armed (waiting for the load)";
        case Phase::Running: return "running";
    }
    return "?";
}

enum class Life : uint8_t { Empty, Waiting, Alive, Down };

struct Slot {
    uintptr_t member = 0;  // the spawn system's member (0: none)
    uintptr_t person = 0;  // once it appeared
    Life life = Life::Empty;
    uint64_t since = 0;    // when it went into this life
    uint64_t nextTry = 0;  // Empty: not asked before this
    uint32_t made = 0;     // members made for this post, ever (the first and the comebacks)
};

// What the game side reads each tick.
struct In {
    uint64_t now = 0;
    bool on = true;         // main_menu.txt `yard on`
    bool playing = false;   // Jin is in the world and playing (no cutscene, no load)
    bool menuUp = false;    // the VR main menu's realm is up
    bool farWanted = false; // the far post's dummy is wanted (the bow lesson)
    uintptr_t jin = 0;
    float jinAt[2] = {};
    bool jinAtKnown = false;
    float yaw = 0.0f;       // the head's yaw (radians, 0 is +X)
};

enum class Event : uint8_t { None, Started, Ended, Count };

struct Out {
    Event event = Event::None;
    const char* why = "";
    int spawn = -1;          // a post whose dummy is to be made now (one a tick)
    bool release = false;    // Ended: let the living dummies go (the world is still there)
};

class Yard {
public:
    // The VR main menu's Training yard: the next time Jin settles in the world, the yard starts.
    void Arm(uint64_t now) {
        *this = Yard();
        phase_ = Phase::Armed;
        armedAt_ = now ? now : 1;
    }

    // The in-game menu's Start: the yard where you stand, no load (a short settle).
    void StartHere(uint64_t now) {
        Arm(now);
        settleMs_ = kHereSettleMs;
        here_ = true;
    }

    // Leave the yard (the in-game menu): ended, the living dummies let go.
    Out Stop(const char* why) {
        Out out;
        if (phase_ == Phase::Off) return out;
        return End(&out, why, true);
    }

    // Reset dummies: every post empty and asked again now (the game side lets the members go
    // first). False when not running.
    bool ClearSlots(uint64_t now) {
        if (phase_ != Phase::Running) return false;
        for (Slot& s : slots_) s = Slot{0, 0, Life::Empty, now, now, s.made};
        ++resets_;
        return true;
    }

    Out Step(const In& in) {
        Out out;
        if (phase_ == Phase::Off) return out;
        if (!in.on) return End(&out, "main_menu.txt has no `yard on` now", phase_ == Phase::Running);
        if (phase_ == Phase::Armed) {
            if (in.now >= armedAt_ && in.now - armedAt_ > kArmMs) {
                return End(&out, "the save's load never came (5 minutes)", false);
            }
            if (!in.playing || !in.jin || in.menuUp || !in.jinAtKnown) {
                settleFrom_ = 0;
                return out;
            }
            if (!settleFrom_) settleFrom_ = in.now ? in.now : 1;
            if (in.now - settleFrom_ < settleMs_) return out;
            if (!Posts(in.jinAt, in.yaw, posts_) || !FarPost(in.jinAt, in.yaw, posts_[kFarPost])) return out;
            centre_[0] = in.jinAt[0];
            centre_[1] = in.jinAt[1];
            jin_ = in.jin;
            phase_ = Phase::Running;
            startedAt_ = in.now;
            for (Slot& s : slots_) s = Slot{};
            out.event = Event::Started;
            out.why = here_ ? "started where you stand (the in-game menu)" : "Jin settled in the world";
            return out;
        }
        // Running.
        if (in.jin && in.jin != jin_) return End(&out, "a new Jin (a load)", false);
        if (in.jinAtKnown && FlatCm(in.jinAt, centre_) > kLeaveCm) {
            return End(&out, "Jin left the yard (100 m away: a load or a fast travel)", true);
        }
        if (!in.playing) return out;  // no spawns in a cutscene or a pause
        for (int i = 0; i < kPosts; ++i) {
            Slot& s = slots_[i];
            if (s.life == Life::Down && in.now - s.since >= kRespawnMs) {
                s = Slot{0, 0, Life::Empty, in.now, in.now, s.made};
            }
        }
        for (int i = 0; i < kPosts; ++i) {
            if (i == kFarPost && !in.farWanted) continue;
            if (slots_[i].life == Life::Empty && in.now >= slots_[i].nextTry) {
                out.spawn = i;
                break;
            }
        }
        return out;
    }

    // The game side's answers for post `i`.
    void Made(int i, uintptr_t member, uint64_t now) {
        if (!Valid(i) || phase_ != Phase::Running) return;
        slots_[i] = Slot{member, 0, Life::Waiting, now, 0, slots_[i].made + 1};
    }
    void Refused(int i, uint64_t now) {
        if (!Valid(i)) return;
        slots_[i].nextTry = now + kRetryMs;
        ++refusals_;
    }
    // The spawn system's notes for a member; false if it is none of the yard's.
    bool Appeared(uintptr_t member, uintptr_t person, uint64_t now) {
        Slot* s = Find(member);
        if (!s) return false;
        s->person = person;
        s->life = Life::Alive;
        s->since = now;
        return true;
    }
    bool Died(uintptr_t member, uint64_t now) {
        Slot* s = Find(member);
        if (!s) return false;
        s->life = Life::Down;
        s->since = now;
        s->member = 0;
        s->person = 0;
        ++falls_;
        return true;
    }
    // Never appeared, or its roster went: asked again after kRetryMs.
    bool Lost(uintptr_t member, uint64_t now) {
        Slot* s = Find(member);
        if (!s) return false;
        const uint32_t made = s->made;
        *s = Slot{0, 0, Life::Empty, now, now + kRetryMs, made};
        return true;
    }

    Phase phase() const { return phase_; }
    const Slot& slot(int i) const { return slots_[Valid(i) ? i : 0]; }
    const float* post(int i) const { return posts_[Valid(i) ? i : 0]; }
    const float* centre() const { return centre_; }
    uint64_t startedAt() const { return startedAt_; }
    uint32_t falls() const { return falls_; }
    uint32_t refusals() const { return refusals_; }
    uint32_t resets() const { return resets_; }
    bool here() const { return here_; }
    // A member of the yard's (any post), or its person.
    int PostOf(uintptr_t member) const {
        for (int i = 0; member && i < kPosts; ++i) {
            if (slots_[i].member == member) return i;
        }
        return -1;
    }
    int PostOfPerson(uintptr_t person) const {
        for (int i = 0; person && i < kPosts; ++i) {
            if (slots_[i].person == person && slots_[i].life == Life::Alive) return i;
        }
        return -1;
    }

private:
    static bool Valid(int i) { return i >= 0 && i < kPosts; }
    Slot* Find(uintptr_t member) {
        const int i = PostOf(member);
        return i >= 0 ? &slots_[i] : nullptr;
    }
    Out End(Out* out, const char* why, bool release) {
        const bool wasRunning = phase_ == Phase::Running;
        phase_ = Phase::Off;
        out->event = Event::Ended;
        out->why = why;
        out->release = release && wasRunning;
        return *out;
    }

    Phase phase_ = Phase::Off;
    uint64_t armedAt_ = 0, settleFrom_ = 0, startedAt_ = 0;
    uint64_t settleMs_ = kSettleMs;
    bool here_ = false;
    uintptr_t jin_ = 0;
    float centre_[2] = {};
    float posts_[kPosts][2] = {};
    Slot slots_[kPosts];
    uint32_t falls_ = 0, refusals_ = 0, resets_ = 0;
};

}  // namespace tsv::practiceyard
