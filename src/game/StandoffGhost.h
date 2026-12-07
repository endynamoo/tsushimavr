#pragma once

#include <cstdint>

#include "game/Mushin.h"
#include "game/StandoffInput.h"

// The ghost standoff (docs/STANDOFF-STATUS.md, the owner after bout 156): the pure part, tested
// in tests/standoff_input_selftest.cpp. Standoff.cpp ties it to the game.
//
// > "Even with archers, I want the standoff to trigger. I want Jin to feel like a legendary
// > samurai who dash-strikes enemies. He died and came back as the Ghost of Tsushima."
//
// The game refuses some standoffs: with archers, and with groups that are alerted (bout 156,
// 17:15:44: two archers and a brute, D-pad up, and the phase never left -1). Then the mod runs
// its own, the GHOST standoff:
//   - it begins when the thumb's start sent D-pad up and the game's standoff has not begun
//     kGhostAfterMs later, or at once when the game would refuse: the enemies in front do not
//     allow a standoff (no AllowStandOff in their AI flags: archers, the alerted), or one of
//     them already attacks Jin (a fight);
//   - the kick (L3, the scabbard held, the sword in it) is the focus: the world slows (`slow`
//     of standoffs.txt, the standoff's own slot), free of Resolve as the game's standoff is;
//   - the draw-cut (the drawn blade, the right hand fast, as Mushin's) is the first dash strike
//     to the nearest enemy in front, and each hard swing after it the next (StandoffDash.h,
//     up to `chain N`); archers too; it always lands, at Mushin's damage, through his guard;
//   - a draw-cut before the kick strikes too (it is the same strike, the time slowed from
//     then): the kick is the focus, not a gate;
//   - it never begins when the opponent the start picked is farther than `ghost range`
//     (standoffs.txt, 10 m by default) or there is none: a distinct "refused" buzz and a log
//     instead (bout 229, 17:31:05: a ghost standoff began on an enemy 21.2 m away, who walked
//     up and hit Jin while the LB for the game was banned);
//   - until the kick or the draw-cut, the game's own block and LB stay Jin's (struck() is
//     false: the standoff's own rules hold only from the kick on, OwnRulesHold);
//   - it ends when the chain is over, kGhostWaitMs after it began with no kick and no
//     draw-cut, when the opponent's attack begins before the kick or the draw-cut (unless it
//     began for a fight, where attacks were already coming), `cut wait` after the kick with no draw-cut, when the game's own standoff
//     begins after all, or on Jin's death, a menu or a cutscene.
// "noghost" in standoffs.txt turns it off (then the game's refusal is only logged, as before).
namespace tsv::standoff {

inline constexpr uint64_t kGhostAfterMs = 1000;   // D-pad up without a standoff this long
inline constexpr uint64_t kGhostWaitMs = 8000;    // no kick or draw-cut this long: over
inline constexpr float kGhostCutHand = mushin::kStrikeHand;  // cm/s: the draw-cut's wrist

enum class GhostWhy : uint8_t { None, NoStart, NotAllowed, Fight };

inline const char* GhostWhyName(GhostWhy w) {
    switch (w) {
        case GhostWhy::None: return "none";
        case GhostWhy::NoStart: return "no standoff began after D-pad up";
        case GhostWhy::NotAllowed:
            return "the enemies in front do not allow one (no AllowStandOff: archers or the alerted)";
        case GhostWhy::Fight: return "a fight: an enemy near already attacks Jin";
    }
    return "?";
}

// At the thumb's start: whether the game would refuse, so the ghost begins at once (no D-pad
// up). `why` and `ahead` are the Starter's; `ghost`: not "noghost".
inline GhostWhy RefusedAtStart(bool ghost, StartWhy why, const Ahead& ahead) {
    if (!ghost) {
        return GhostWhy::None;
    }
    if (why == StartWhy::Fight) {
        return GhostWhy::Fight;
    }
    if (why == StartWhy::NoFoe && ahead.refused > 0) {
        return GhostWhy::NotAllowed;
    }
    return GhostWhy::None;
}

// Why the ghost did not begin when it would have.
enum class GhostRefuse : uint8_t { None, NoOpponent, TooFar };

inline const char* GhostRefuseName(GhostRefuse r) {
    switch (r) {
        case GhostRefuse::None: return "none";
        case GhostRefuse::NoOpponent: return "no opponent found in front";
        case GhostRefuse::TooFar: return "the opponent is beyond the ghost range";
    }
    return "?";
}

enum class GhostStep : uint8_t { Off, Wait, Slow, Chain };

inline const char* GhostStepName(GhostStep s) {
    switch (s) {
        case GhostStep::Off: return "off";
        case GhostStep::Wait: return "waiting for the kick";
        case GhostStep::Slow: return "slowed, waiting for the draw-cut";
        case GhostStep::Chain: return "dash striking";
    }
    return "?";
}

enum class GhostEnd : uint8_t { None, NoKick, NoCut, ChainOver, GameStandoff, Aborted, Off, Attacked };

inline const char* GhostEndName(GhostEnd e) {
    switch (e) {
        case GhostEnd::None: return "none";
        case GhostEnd::NoKick: return "no kick and no draw-cut in 8 s";
        case GhostEnd::NoCut: return "no draw-cut in the cut wait after the kick";
        case GhostEnd::ChainOver: return "the dash chain is over";
        case GhostEnd::GameStandoff: return "the game's own standoff began after all";
        case GhostEnd::Aborted: return "Jin died, a menu or a cutscene";
        case GhostEnd::Off: return "standoffs.txt removed or noghost";
        case GhostEnd::Attacked:
            return "the opponent attacked before the kick or the draw-cut (the game's block is Jin's)";
    }
    return "?";
}

enum class GhostEvent : uint8_t { None, Began, Kicked, DrawCut, Ended, Refused };

struct GhostInput {
    uint64_t now = 0;
    GhostWhy begin = GhostWhy::None;  // begin now, for this reason
    bool on = true;            // standoffs.txt on and not "noghost"
    bool stored = false;       // the sword in the scabbard
    bool scabbard = false;     // the left grip holds it
    bool held = false;         // the sword drawn, in the right hand
    float handSpeed = 0.0f;    // the right wrist, cm/s (huge when not tracked)
    bool click = false;        // L3 down
    bool abort = false;        // Jin died, a menu, a cutscene
    bool gameStandoff = false; // the game's own standoff runs
    bool chainActive = false;  // the dash chain lives (after the draw-cut)
    float slow = 0.2f;         // standoffs.txt "slow"
    uint64_t cutWaitMs = 3000; // standoffs.txt "cut wait"
    float opponentCm = -1.0f;  // with begin: the opponent's distance on the flat (<0: none)
    float rangeCm = kGhostRangeDefault;  // standoffs.txt "ghost range"
    bool opponentAttacks = false;  // the opponent's attack begins on this image
};

struct GhostOutput {
    GhostEvent event = GhostEvent::None;
    GhostEnd end = GhostEnd::None;
    GhostWhy why = GhostWhy::None;  // with Began
    GhostRefuse refused = GhostRefuse::None;  // with Refused
    bool kickPush = false;   // the hilt comes up (NativeDraw's koiguchi)
    bool strike = false;     // the draw-cut: open the dash chain and strike now
    bool kickByDrawCut = false;  // the draw-cut came before any kick
    float scale = 1.0f;      // the time wanted now (1: not slowed by the ghost)
};

class Ghost {
public:
    GhostOutput Update(const GhostInput& in) {
        GhostOutput out;
        const mushin::Kicked kick = edge_.Update(in.click, 0.0f);  // the click only (bout 155)
        if (step_ == GhostStep::Off) {
            if (in.begin != GhostWhy::None && in.on && !in.abort && !in.gameStandoff) {
                const GhostRefuse no = in.opponentCm < 0.0f     ? GhostRefuse::NoOpponent
                                       : in.opponentCm > in.rangeCm ? GhostRefuse::TooFar
                                                                    : GhostRefuse::None;
                if (no != GhostRefuse::None) {
                    out.event = GhostEvent::Refused;
                    out.refused = no;
                    out.why = in.begin;
                    out.scale = 1.0f;
                    return out;
                }
                step_ = GhostStep::Wait;
                why_ = in.begin;
                beganAt_ = in.now;
                slowAt_ = 0;
                chainSeen_ = false;
                out.event = GhostEvent::Began;
                out.why = in.begin;
            }
            out.scale = 1.0f;
            return out;
        }
        GhostEnd end = GhostEnd::None;
        if (!in.on) end = GhostEnd::Off;
        else if (in.abort) end = GhostEnd::Aborted;
        else if (in.gameStandoff && step_ != GhostStep::Chain) end = GhostEnd::GameStandoff;
        if (end == GhostEnd::None) {
            const bool drawCut = in.held && in.handSpeed >= kGhostCutHand && in.handSpeed < 1.0e8f;
            switch (step_) {
                case GhostStep::Wait:
                    if (drawCut) {
                        Strike(&out, in.now);
                        out.kickByDrawCut = true;
                    } else if (kick.kicked && in.scabbard && in.stored) {
                        step_ = GhostStep::Slow;
                        slowAt_ = in.now;
                        out.event = GhostEvent::Kicked;
                        out.kickPush = true;
                    } else if (in.opponentAttacks && why_ != GhostWhy::Fight) {
                        end = GhostEnd::Attacked;
                    } else if (in.now - beganAt_ >= kGhostWaitMs) {
                        end = GhostEnd::NoKick;
                    }
                    break;
                case GhostStep::Slow:
                    if (drawCut) {
                        Strike(&out, in.now);
                    } else if (in.now - slowAt_ >= in.cutWaitMs) {
                        end = GhostEnd::NoCut;
                    }
                    break;
                case GhostStep::Chain:
                    chainSeen_ = chainSeen_ || in.chainActive;
                    // The chain opens on the draw-cut's image; give it a moment to be seen.
                    if (!in.chainActive && (chainSeen_ || in.now - cutAt_ >= kChainGraceMs)) {
                        end = GhostEnd::ChainOver;
                    }
                    break;
                case GhostStep::Off:
                    break;
            }
        }
        if (end != GhostEnd::None) {
            step_ = GhostStep::Off;
            out.event = GhostEvent::Ended;
            out.end = end;
            out.scale = 1.0f;
            return out;
        }
        // Slowed from the kick on; in the chain the chain keeps it (StandoffDash.h).
        out.scale = step_ == GhostStep::Slow || step_ == GhostStep::Chain ? in.slow : 1.0f;
        return out;
    }

    GhostStep step() const { return step_; }
    bool active() const { return step_ != GhostStep::Off; }
    // L3 is the ghost's kick now (not the test marker, not Mushin's).
    bool kickArmed() const { return step_ == GhostStep::Wait; }
    // The kick or the draw-cut came: the standoff's own rules (no LB for the game) hold now.
    // Before it the game's own block and LB stay Jin's.
    bool struck() const { return step_ == GhostStep::Slow || step_ == GhostStep::Chain; }
    uint64_t beganAt() const { return beganAt_; }

private:
    static constexpr uint64_t kChainGraceMs = 200;

    void Strike(GhostOutput* out, uint64_t now) {
        step_ = GhostStep::Chain;
        cutAt_ = now;
        out->event = GhostEvent::DrawCut;
        out->strike = true;
    }

    mushin::KickEdge edge_;
    GhostStep step_ = GhostStep::Off;
    GhostWhy why_ = GhostWhy::None;
    uint64_t beganAt_ = 0;
    uint64_t slowAt_ = 0;
    uint64_t cutAt_ = 0;
    bool chainSeen_ = false;
};

}  // namespace tsv::standoff
