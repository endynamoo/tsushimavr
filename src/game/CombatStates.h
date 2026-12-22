#pragma once

// Who is guarding, since when, and why (docs/COMBAT-STATES.md). The known issue of v0.4.0: "Combat
// states can get confused, and an enemy sometimes blocks by itself." The logs of 2026-12-18 said
// what the mod started, and when the blade met a guard, but never when an enemy's guard went up
// with no swing at all, or how near a swing came to the one who guarded against it. This follows both:
//   - GuardWatch: each enemy's guard as an episode (his guard window, the game's own guard pose,
//     or a Blocked or Reversed reaction the mod started), with what came before it, how near the
//     blade's tip came, and whether anything met him: answered, no blade came, or by itself;
//   - SamuraiGuard: the samurai's own guard (LB down for the game, or the guard asked by key), with
//     who asked for it and how long it lasted.
// It only watches: nothing here changes a guard.
//
// No game or Windows code (tests/combat_states_selftest.cpp); CombatStatesGame.cpp feeds and logs it.

#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstring>

namespace tsv::combatstates {

inline constexpr uint64_t kEveryMs = 50;       // how often each enemy near is looked at
inline constexpr uint64_t kReactionMs = 900;   // a reaction of the mod's counts as his guard this long
                                               // (EnemyAIReact.h kShownMs)
inline constexpr uint64_t kGapMs = 400;        // down this long: his guard is over (EnemyGuard.h kAiHoldMs)
inline constexpr uint64_t kCauseMs = 900;      // a swing told this long before his guard may be its cause
inline constexpr uint64_t kMetMs = 300;        // a contact this long before it is what he guards after
inline constexpr uint64_t kGoneMs = 2000;      // not looked at for this long: dead, gone or far
inline constexpr uint64_t kLongMs = 15000;     // still up after this: said once
inline constexpr float kNoTip = 1e9f;

enum class Verdict : uint8_t {
    Answered,  // the blade met him while his guard was up, or just before
    NoBlade,   // a swing was told him, or the mod started his guard, and no blade ever met him
    ByItself,  // neither: the game raised it with no swing of the player's
    OverHurt,  // raised within kMetMs of a hit that landed, and nothing met him after: it covers his hurt
};
inline constexpr int kVerdicts = 4;

inline const char* VerdictName(Verdict v) {
    switch (v) {
        case Verdict::Answered: return "ANSWERED a blade that met him";
        case Verdict::NoBlade: return "NO BLADE CAME";
        case Verdict::ByItself: return "BY ITSELF, no swing";
        case Verdict::OverHurt: return "OVER HIS HURT, no blade after it";
    }
    return "?";
}

struct Episode {
    uintptr_t person = 0;
    Verdict verdict = Verdict::ByItself;
    uint64_t lastedMs = 0;
    bool window = false;      // his guard window was open in it
    bool reaction = false;    // the mod started his guard
    char what[48] = "";       // which part of the mod did
    // Before his guard went up, ms (~0: never). The end of a swing (event 0x99) puts him in his
    // react mode, in which the game guards him against the next one.
    uint64_t toldAgo = ~0ull, metAgo = ~0ull, hurtAgo = ~0ull, endedAgo = ~0ull;
    uint32_t swing = 0;       // the last swing told him
    int told = 0;             // swings told him while it was up
    int met = 0;              // contacts while it was up
    float nearestCm = kNoTip;  // the blade's tip from his chest, at its nearest
};

class GuardWatch {
public:
    static constexpr int kMost = 24;

    void Told(uintptr_t person, uint32_t swing, uint64_t now) {
        if (Foe* f = Of(person, now)) {
            f->toldAt = now;
            f->swing = swing;
            if (f->up) ++f->now.told;
        }
    }
    void Met(uintptr_t person, uint64_t now) {
        if (Foe* f = Of(person, now)) {
            f->metAt = now;
            if (f->up) ++f->now.met;
        }
    }
    // A blow landed on him (hurt, staggered, broken or cut through; Met comes with it).
    void Hurt(uintptr_t person, uint64_t now) {
        if (Foe* f = Of(person, now)) f->hurtAt = now;
    }
    // Event 0x99: he was told that the samurai's attack on him ended.
    void AttackEnded(uintptr_t person, uint64_t now) {
        if (Foe* f = Of(person, now)) f->endedAt = now;
    }
    // The mod started his Blocked (9) or Reversed (10); any other reaction is no guard.
    void Reaction(uintptr_t person, int code, const char* what, uint64_t now) {
        if (code != 9 && code != 10) return;
        Foe* f = Of(person, now);
        if (!f) return;
        f->reactionAt = now;
        Raise(f, now);
        if (!f->now.reaction) {
            f->now.reaction = true;
            std::snprintf(f->now.what, sizeof(f->now.what), "%s", what ? what : "?");
        }
    }

    // One look at him: his guard window now, and the blade's tip from his chest (kNoTip: no blade).
    // True if a guard of his is over: `out` tells it. `longSaid`: true once when one lasts kLongMs.
    bool Look(uintptr_t person, uint64_t now, bool window, float tipCm, Episode* out, bool* longSaid = nullptr) {
        if (longSaid) *longSaid = false;
        Foe* f = Of(person, now);
        if (!f) return false;
        f->looked = now;
        const bool up = window || (f->reactionAt && now - f->reactionAt < kReactionMs);
        if (up) {
            Raise(f, now);
            f->lastUp = now;
            f->now.window = f->now.window || window;
        }
        if (!f->up) return false;
        if (std::isfinite(tipCm) && tipCm < f->now.nearestCm) f->now.nearestCm = tipCm;
        if (up) {
            if (!f->longSaid && now - f->since >= kLongMs) {
                f->longSaid = true;
                if (longSaid) *longSaid = true;
            }
            return false;
        }
        if (now - f->lastUp < kGapMs) return false;
        *out = f->now;
        out->person = person;
        out->lastedMs = f->lastUp - f->since;
        out->swing = f->swing;
        out->verdict = Judge(*out);
        f->up = false;
        return true;
    }

    // How a finished guard is judged.
    static Verdict Judge(const Episode& e) {
        if (e.met == 0 && e.hurtAgo <= kMetMs) return Verdict::OverHurt;
        if (e.met > 0 || e.metAgo <= kMetMs) return Verdict::Answered;
        if (e.reaction || e.told > 0 || e.toldAgo <= kCauseMs) return Verdict::NoBlade;
        return Verdict::ByItself;
    }

    void Clear() { *this = GuardWatch{}; }

private:
    struct Foe {
        uintptr_t person = 0;
        uint64_t seen = 0;
        uint64_t looked = 0;
        uint64_t toldAt = 0, metAt = 0, hurtAt = 0, endedAt = 0, reactionAt = 0;
        uint32_t swing = 0;
        bool up = false;
        bool longSaid = false;
        uint64_t since = 0, lastUp = 0;
        Episode now;
    };
    Foe foes_[kMost];

    static uint64_t Ago(uint64_t at, uint64_t now) { return at && now >= at ? now - at : ~0ull; }

    static void Raise(Foe* f, uint64_t now) {
        if (f->up) return;
        f->up = true;
        f->longSaid = false;
        f->since = f->lastUp = now;
        f->now = Episode{};
        f->now.toldAgo = Ago(f->toldAt, now);
        f->now.metAgo = Ago(f->metAt, now);
        f->now.hurtAgo = Ago(f->hurtAt, now);
        f->now.endedAgo = Ago(f->endedAt, now);
    }

    Foe* Of(uintptr_t person, uint64_t now) {
        if (!person) return nullptr;
        Foe* slot = &foes_[0];
        for (Foe& f : foes_) {
            if (f.person == person) {
                // Not looked at for long: his old guard is not this one (he left, died, or his
                // place in memory is another's now).
                if (f.looked && now - f.looked > kGoneMs) {
                    f = Foe{};
                    f.person = person;
                }
                f.seen = now;
                return &f;
            }
            if (f.seen < slot->seen) slot = &f;
        }
        *slot = Foe{};
        slot->person = person;
        slot->seen = now;
        return slot;
    }
};

// The 10 s tally: how common each is. A shield bearer holds his guard up nearly all the time, which
// is no block "by itself", so his are counted apart.
struct Tally {
    int of[kVerdicts] = {};
    int shields = 0;
    uint64_t since = 0;
    void Add(const Episode& e, bool shield) {
        if (shield && e.verdict == Verdict::ByItself) {
            ++shields;
        } else {
            ++of[static_cast<int>(e.verdict)];
        }
    }
    int Total() const { return of[0] + of[1] + of[2] + of[3] + shields; }
    // True every 10 s when there is something to say; then it starts again.
    bool Take(uint64_t now, char* out, size_t size) {
        if (since == 0) since = now;
        if (now - since < 10000) return false;
        const bool say = Total() > 0;
        if (say) {
            std::snprintf(out, size,
                          "%d enemy guard(s) over: %d answered a blade, %d with no blade coming, %d over "
                          "his hurt, %d by themselves (and %d of shield bearers, whose guard is up by nature)",
                          Total(), of[static_cast<int>(Verdict::Answered)], of[static_cast<int>(Verdict::NoBlade)],
                          of[static_cast<int>(Verdict::OverHurt)], of[static_cast<int>(Verdict::ByItself)], shields);
        }
        *this = Tally{};
        since = now;
        return say;
    }
};

// The samurai's own guard: up while LB is down for the game or the mod holds a guard asked by key.
struct SamuraiEpisode {
    uint64_t lastedMs = 0;
    bool asked = false;   // a part of the mod asked for it (else the draw's press, or a player's LB)
    char what[64] = "";
};

class SamuraiGuard {
public:
    static constexpr uint64_t kAskMs = 250;    // an ask this long before it is its cause
    static constexpr uint64_t kLongMs = 3000;  // the mod's longest hold is 1.6 s (BlockHit.cpp kHoldMs)

    void Asked(const char* what, uint64_t now) {
        askedAt_ = now;
        std::snprintf(what_, sizeof(what_), "%s", what ? what : "?");
        if (up_ && !episode_.asked) Name();
    }
    bool Look(bool up, uint64_t now, SamuraiEpisode* out, bool* longSaid = nullptr) {
        if (longSaid) *longSaid = false;
        if (up && !up_) {
            up_ = true;
            longSaid_ = false;
            since_ = now;
            episode_ = SamuraiEpisode{};
            if (askedAt_ && now - askedAt_ <= kAskMs) Name();
        } else if (up && !longSaid_ && now - since_ >= kLongMs) {
            longSaid_ = true;
            if (longSaid) *longSaid = true;
        } else if (!up && up_) {
            up_ = false;
            *out = episode_;
            out->lastedMs = now - since_;
            return true;
        }
        return false;
    }

private:
    void Name() {
        episode_.asked = true;
        std::snprintf(episode_.what, sizeof(episode_.what), "%s", what_);
    }
    bool up_ = false;
    bool longSaid_ = false;
    uint64_t since_ = 0, askedAt_ = 0;
    char what_[64] = "";
    SamuraiEpisode episode_;
};

}  // namespace tsv::combatstates
