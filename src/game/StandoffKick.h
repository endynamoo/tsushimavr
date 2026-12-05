#pragma once

#include <cstdint>

#include "game/Mushin.h"

// The standoff's kick (docs/STANDOFF-STATUS.md, the owner's design of 2026-12-04): pure logic,
// no game code, tested in tests/standoff_input_selftest.cpp. Standoff.cpp ties it to the game.
//
// > "The blade should NOT kick up automatically. You have to kick it up with the left stick,
// > and that slows down time. If you do it perfectly, right when the enemy starts to attack,
// > that's the bonus: time slows down, and then you grip the blade and cut the enemy down."
//
// In a standoff's wait the mod holds Y for the player (the game's standoff needs it held), and
// the hilt stays seated. The kick is the left stick click (L3) or a firm push up on the left
// stick, with the left grip on the scabbard and the sword in it, once per standoff. It pushes
// the hilt up (NativeDraw's thumb push, the koiguchi) and is the timing input:
//   - perfect: within the kick window after the enemy's attack began (the hard pulse: an enemy
//     entered Jin's attack ring). Time slows (the game's clock, a slot of its own), Y stays
//     held, and the player's real draw-cut (Hold's) lets Y go, up to the cut wait. Time comes
//     back when the strike is over, a moment after the cut, or at a cap;
//   - early (no attack yet), feint (an attack was seen, but nobody is in the ring now) or late
//     (past the window): Y goes up at once, and the game judges it, a loss as in the flat game;
//   - no kick: Y stays held, and the game resolves the standoff as it does.
namespace tsv::standoff {

inline constexpr uint64_t kKickWindowDefaultMs = 600;
inline constexpr uint64_t kKickWindowLeastMs = 100;
inline constexpr uint64_t kKickWindowMostMs = 3000;
inline constexpr float kSlowDefault = 0.2f;
inline constexpr float kSlowLeast = 0.05f;
inline constexpr float kSlowMost = 1.0f;
inline constexpr uint64_t kCutWaitDefaultMs = 6000;  // real s of slow time for the draw-cut
inline constexpr uint64_t kCutWaitLeastMs = 500;
inline constexpr uint64_t kCutWaitMostMs = 10000;
// A firm push up on the left stick is a kick; it must come back under kKickRearm first for the
// next one to count (one push is one kick). The edge is Mushin's (Mushin.h KickEdge): the
// standoff's kick and Mushin are one ability, with one kick and one clock slot (the focus slot).
inline constexpr float kKickStick = mushin::kKickStick;
inline constexpr float kKickRearm = mushin::kKickRearm;
// After the draw-cut, the slow motion lasts until the game's strike is over (Hold's StrikeEnd,
// or the standoff ends), and at most this long (real ms): the cut plays slowed, then time is
// the game's again.
inline constexpr uint64_t kSlowAfterCutMs = 1500;
// The slow motion never lasts longer than this (real ms), whatever happens.
inline constexpr uint64_t kSlowCapMs = 8000;

enum class KickGrade : uint8_t { None, Perfect, Early, Feint, Late };

inline const char* KickGradeName(KickGrade g) {
    switch (g) {
        case KickGrade::None: return "none";
        case KickGrade::Perfect: return "perfect";
        case KickGrade::Early: return "early";
        case KickGrade::Feint: return "feint";
        case KickGrade::Late: return "late";
    }
    return "?";
}

enum class KickStep : uint8_t {
    Idle,  // no kick in this standoff yet, or no slow motion now
    Slow,  // a perfect kick: time slowed, waiting for the draw-cut
    Cut,   // the draw-cut let Y go: the game strikes, still slowed
};

enum class Restore : uint8_t { None, StrikeOver, AfterCut, NoCut, Cap, Ended };

inline const char* RestoreName(Restore r) {
    switch (r) {
        case Restore::None: return "none";
        case Restore::StrikeOver: return "the strike is over";
        case Restore::AfterCut: return "the cut's slow motion is over";
        case Restore::NoCut: return "no draw-cut in the cut wait (Y stays held: the game resolves)";
        case Restore::Cap: return "the cap";
        case Restore::Ended: return "the standoff ended";
    }
    return "?";
}

struct KickInput {
    uint64_t now = 0;            // ms
    bool running = false;        // a standoff runs (Watch)
    bool waiting = false;        // its wait, Y held by the mod, before the first strike
    bool scabbard = false;       // the left grip holds the scabbard, the sword in it
    bool click = false;          // the left stick click (L3) is down
    float stickUp = 0.0f;        // the left stick's push up, -1 to 1
    bool attack = false;         // the hard pulse this image: an enemy entered Jin's ring
    int attackers = 0;           // in Jin's ring now
    bool released = false;       // Hold let Y go on a draw-cut this image
    bool strikeOver = false;     // Hold's strike gave his body back this image
    uint64_t windowMs = kKickWindowDefaultMs;
    float slow = kSlowDefault;
    uint64_t cutWaitMs = kCutWaitDefaultMs;
    // `graded` in standoffs.txt: the kick itself is judged against the attack (early, feint,
    // late let Y go). Off by default (bout 150, the owner: "the blade goes up and time slows
    // down, but I remain quick"): every kick slows time and the draw-cut is the timing.
    bool graded = false;
};

struct KickOutput {
    bool kicked = false;         // a kick this image
    bool byStick = false;        // ... by the push up (else L3)
    KickGrade grade = KickGrade::None;
    uint64_t sinceAttack = 0;    // ms from the attack to the kick (0: no attack seen)
    bool letGoY = false;         // early, feint or late: Y up now
    bool slowOn = false;         // the slow motion starts now
    bool cut = false;            // the perfect kick's draw-cut let Y go now
    Restore restored = Restore::None;  // the slow motion ended now, and why
    float scale = 1.0f;          // the clock's slot as wanted now: 1, or the slow scale
};

class Kick {
public:
    KickOutput Update(const KickInput& in) {
        KickOutput out;
        const mushin::Kicked edge = edge_.Update(in.click, mushin::kStickKick ? in.stickUp : 0.0f);
        const bool clicked = edge.kicked && !edge.byStick;
        const bool pushed = edge.byStick;
        if (!in.running) {
            if (step_ != KickStep::Idle) {
                out.restored = Restore::Ended;
            }
            step_ = KickStep::Idle;
            kicked_ = perfect_ = false;
            attackAt_ = 0;
            return out;
        }
        if (in.attack) {
            attackAt_ = in.now;  // the newest attack
        }
        if ((clicked || pushed) && armed(in)) {
            kicked_ = true;
            out.kicked = true;
            out.byStick = pushed && !clicked;
            out.sinceAttack = attackAt_ ? in.now - attackAt_ : 0;
            out.grade = !in.graded                           ? KickGrade::Perfect
                        : attackAt_ == 0                     ? KickGrade::Early
                        : in.attackers <= 0                  ? KickGrade::Feint
                        : in.now - attackAt_ <= in.windowMs ? KickGrade::Perfect
                                                             : KickGrade::Late;
            if (out.grade == KickGrade::Perfect) {
                perfect_ = true;
                step_ = KickStep::Slow;
                slowAt_ = in.now;
                out.slowOn = true;
            } else {
                out.letGoY = true;
            }
        } else if (step_ == KickStep::Slow) {
            if (in.released) {
                step_ = KickStep::Cut;
                cutAt_ = in.now;
                out.cut = true;
            } else if (in.now - slowAt_ >= in.cutWaitMs) {
                out.restored = Restore::NoCut;
            }
        } else if (step_ == KickStep::Cut) {
            if (in.strikeOver) {
                out.restored = Restore::StrikeOver;
            } else if (in.now - cutAt_ >= kSlowAfterCutMs) {
                out.restored = Restore::AfterCut;
            }
        }
        if (step_ != KickStep::Idle && out.restored == Restore::None &&
            in.now - slowAt_ >= kSlowCapMs) {
            out.restored = Restore::Cap;
        }
        if (out.restored != Restore::None) {
            step_ = KickStep::Idle;
        }
        out.scale = step_ != KickStep::Idle ? in.slow : 1.0f;
        return out;
    }

    // A kick would count now (L3 is the kick's, not the test marker's).
    bool armed(const KickInput& in) const { return in.running && in.waiting && in.scabbard && !kicked_; }
    KickStep step() const { return step_; }
    bool slowed() const { return step_ != KickStep::Idle; }
    // This standoff's first strike came from a perfect kick: the chain may follow.
    bool perfect() const { return perfect_; }
    bool kicked() const { return kicked_; }

private:
    KickStep step_ = KickStep::Idle;
    bool kicked_ = false;
    bool perfect_ = false;
    mushin::KickEdge edge_;  // a stick already pushed when it starts is no kick
    uint64_t attackAt_ = 0;
    uint64_t slowAt_ = 0;
    uint64_t cutAt_ = 0;
};

}  // namespace tsv::standoff
