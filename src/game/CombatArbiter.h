#pragma once

#include <cmath>
#include <cstddef>
#include <cstdint>
#include <cstdio>

namespace tsv::feature {
class Feature;
}  // namespace tsv::feature

// The combat arbiter. Bouts 91-92 (2026-12-03): several systems acted on the same VR swing
// on their own, and "stepped all over each other": a foe's paired block held Jin's body for
// 1.0 to 2.3 s, each swing in it started the pair again, and the bow came out while a pair
// held him. The owner chose "short pull, then me": the game plays the hit and the bounce,
// then the player's arms come straight back. One place now decides, for each VR swing:
//   1. What is in the hands gates combat (MayFightWithSword): the katana drawn and held in
//      the right hand, no bow out or held, no gadget in the right hand, and Jin alive. Only
//      then does a swing make enemies react (the captured and solo reactions, the warning,
//      the evade, the browse, the aim, the fake attack and its events and pair). Real hits
//      keep their own rules.
//   2. When enemies are told of a swing (bout 93): once, when its tip comes toward a foe in
//      reach (ApproachSpeed), not at its start (a wind-up crossed the start speed too), and
//      not within kAnnounceGapMs of the last swing told unless that one met somebody. Telling
//      is only the warning (the fake attack's ring entries, the evade): no outcome and no
//      pair then. The paired deflect starts only at contact, when the blade meets a foe whose
//      guard window is open (fakeattack::DeflectAtContact), and that contact is then his
//      block (no damage, sparks and recoil), so the animation and the result agree.
//   3. Who drives Jin's body (Owner): the player; the game's own move (a finisher, an
//      execution, an X move: realhit::Finishing, as before); or a pair of ours whose
//      outcome is 9 Blocked or 10 Reversed, for at most kPairHoldMs from its start. The
//      pair is ended then (SetPairState -1) even if the game's would go on; the player's own
//      new swing ends it at once (the break-out); and no pair may start for
//      kPairCooldownMs after one ended, so swings into a guard cannot chain holds.
//   4. One line for each swing, when it is over: "combat: swing N: ...".
// The decisions are here, with no game code, and tested in tests/combat_arbiter_selftest.cpp.
// CombatArbiter.cpp ties them to the game (RealHit.cpp, FakeAttack.cpp, CameraProbe.cpp).
namespace tsv::arbiter {

// --- The rules' numbers -------------------------------------------------------------------
// A pair of ours has Jin's body for at most this long from its start ("short pull").
inline constexpr uint64_t kPairHoldMs = 800;
// After a pair of ours stops holding Jin (for any reason), no new one starts for this long.
inline constexpr uint64_t kPairCooldownMs = 1000;
// The break-out is the player's own new swing, seen on the right controller in the room:
// during a hold the blade is the game's (its hit and bounce move it, and would look like a
// swing to RealHit), so the swing rule of Swing.h is applied to the player's real hand
// instead: a stroke starts at kHandStart and ends below kHandEnd or when it turns more than
// 90 degrees. The hand moves about half as fast as the tip (300 cm/s starts a blade swing).
inline constexpr float kHandStart = 200.0f;  // cm/s
inline constexpr float kHandEnd = 100.0f;    // cm/s
inline constexpr float kHandStill = 0.05f;   // s with no new sample: it does not move
inline constexpr float kHandGap = 0.25f;     // s between updates: start again
inline constexpr float kHandFastest = 2500.0f;  // cm/s: more is a jump of the tracking
inline constexpr float kHandFarthest = 40.0f;   // cm from one sample to the next: also a jump
// A stroke that starts this soon after the pair began is still the swing that met his guard.
inline constexpr uint64_t kBreakOutGraceMs = 250;
// After a break-out the arms come back quickly (NativeFinisher.h kBreakOutTakeBackTime), so the
// swing that broke out is the player's; for this long after it, unless a new hold begins.
inline constexpr uint64_t kQuickBackMs = 1000;
// The 'body:' trace: 10 times a second while the game has Jin's body, and for kTraceAfterMs
// after; kTraceBudget lines a run unless combat_trace.txt is there (then no limit).
inline constexpr uint64_t kTraceEveryMs = 100;
inline constexpr uint64_t kTraceAfterMs = 500;
inline constexpr int kTraceBudget = 150;
// A swing's line waits for a pair's hold to end (at most kPairHoldMs), but never longer.
inline constexpr uint64_t kSummaryWaitMs = 3000;
// Telling enemies of a swing (bout 93: the fake attack went out at the swing's start, the
// wind-up crossing Swing.h's start speed; 10 of 37 were under 0.5 s apart, some 0.05 s, the
// wind-up and the cut counted twice). A swing is told once, when its tip comes toward a foe in
// the cone and in reach at kApproachSpeed or more (toward his chest, kChestHeight above his
// feet), and not within kAnnounceGapMs of the last one told unless that one met somebody.
inline constexpr float kApproachSpeed = 150.0f;  // cm/s
inline constexpr float kChestHeight = 110.0f;    // cm
inline constexpr uint64_t kAnnounceGapMs = 400;
// The fake attack's predicted impact, from the approach: the blade meets him about
// kBodyRadius from his chest; never sooner than kImpactSoonest nor later than kImpactLatest
// (the old fixed 0.4 s from the swing's start).
inline constexpr float kBodyRadius = 40.0f;      // cm
inline constexpr float kImpactSoonest = 0.15f;   // s
inline constexpr float kImpactLatest = 0.4f;     // s

inline constexpr int kBlocked = 9;
inline constexpr int kReversed = 10;

// The game's outcomes of an attack (FakeAttack.cpp kOutcome), by number.
inline const char* OutcomeName(int outcome) {
    static const char* const kNames[] = {"Damage", "Break", "Kill", "Stun", "NoReaction",
                                         "Deflected", "Bound", "Miss", "PerfectMiss", "Blocked",
                                         "Reversed", "PerfectReversed", "Punished"};
    return outcome >= 0 && outcome <= 12 ? kNames[outcome] : "none";
}

// --- 1. What is in the hands --------------------------------------------------------------
struct Hands {
    bool sword = false;   // the katana drawn and held in the right hand (its blade is shown)
    bool bow = false;     // the bow out (joint 639) or held (the left trigger or grip)
    bool gadget = false;  // the right hand holds a torso gadget (TorsoGadgets.h)
    bool dead = false;    // Jin has no health left
};

enum class Gate {
    Sword,     // the swing fights
    NoSword,   // the katana is not drawn and held in the right hand
    Bow,
    Gadget,
    Dead,
    BodyHeld,  // all in hand, but the game has Jin's body (its move, or a pair of ours)
};

// What the hands allow: the first reason against, or Sword.
inline Gate HandsGate(const Hands& hands) {
    if (hands.dead) {
        return Gate::Dead;
    }
    if (hands.bow) {
        return Gate::Bow;
    }
    if (hands.gadget) {
        return Gate::Gadget;
    }
    return hands.sword ? Gate::Sword : Gate::NoSword;
}

inline const char* GateName(Gate gate) {
    switch (gate) {
        case Gate::Sword: return "sword";
        case Gate::NoSword: return "shut (no sword in the right hand)";
        case Gate::Bow: return "shut (the bow is out)";
        case Gate::Gadget: return "shut (a gadget in the right hand)";
        case Gate::Dead: return "shut (Jin is dead)";
        case Gate::BodyHeld: return "shut (the game has his body)";
    }
    return "?";
}

// How fast the blade's tip comes toward `target` (cm/s; less than 0 going away). `tip` and
// `target` in the world (cm), `velocity` the tip's (cm/s).
inline float ApproachSpeed(const float tip[3], const float velocity[3], const float target[3]) {
    const float d[3] = {target[0] - tip[0], target[1] - tip[1], target[2] - tip[2]};
    const float distance = std::sqrt(d[0] * d[0] + d[1] * d[1] + d[2] * d[2]);
    if (!(distance >= 1.0f) || !std::isfinite(distance)) {
        return 0.0f;  // at him, or not known
    }
    const float along = (velocity[0] * d[0] + velocity[1] * d[1] + velocity[2] * d[2]) / distance;
    return std::isfinite(along) ? along : 0.0f;
}

// When the blade should meet him (s from now): `distance` from the tip to his chest (cm),
// `approach` its speed toward it (cm/s).
inline float ImpactSeconds(float distance, float approach) {
    if (!(approach > 0.0f) || !std::isfinite(distance)) {
        return kImpactLatest;
    }
    const float seconds = (distance - kBodyRadius) / approach;
    return seconds < kImpactSoonest   ? kImpactSoonest
           : seconds > kImpactLatest ? kImpactLatest
                                     : seconds;
}

// When a swing starts and ends, as the telling and its line see it. A swing is its NUMBER
// (Swing.h): a stroke that turns back while still fast ends and a new one starts in the same
// image, so `active` alone never falls between the two. Before, only `active` was watched, and a
// flurry was one "swing" here: in the five fights of 2026-12-18, 52 of 173 contacts came on a
// number that was never opened (bout 405: 142 told at 18:15:11.933, the cuts that met him were 145
// and 147, never told, and 142's attack stayed on him). Enemies answered the wave of the blade and
// not the cut (docs/COMBAT-STATES.md).
struct SwingEdge {
    bool active = false;
    uint32_t number = 0;
    struct Step {
        bool ended = false;
        bool started = false;
    };
    // One image: whether the open swing ended, and whether a new one started (both, on a turn).
    Step Update(bool now, uint32_t n) {
        Step step;
        step.ended = active && (!now || n != number);
        step.started = now && (!active || n != number);
        active = now;
        number = now ? n : 0;
        return step;
    }
    // The blade is out of the hand: true if a swing was open.
    bool Close() { return Update(false, 0).ended; }
};

// One telling a swing; none within kAnnounceGapMs of the last, unless that swing met somebody.
class AnnounceGate {
public:
    bool May(uint64_t now) const { return !any_ || contact_ || now - lastMs_ >= kAnnounceGapMs; }
    void Announced(uint64_t now, uint32_t swing) {
        any_ = true;
        lastMs_ = now;
        swing_ = swing;
        contact_ = false;
    }
    // The blade of swing `swing` met somebody (a hit, or a guard).
    void Contact(uint32_t swing) {
        if (any_ && swing == swing_) {
            contact_ = true;
        }
    }

private:
    bool any_ = false;
    bool contact_ = false;
    uint64_t lastMs_ = 0;
    uint32_t swing_ = 0;
};

// --- 2. Who drives Jin's body -------------------------------------------------------------
enum class Owner { Player, GameMove, Pair };

inline const char* OwnerName(Owner owner) {
    return owner == Owner::Pair ? "pair" : owner == Owner::GameMove ? "move" : "player";
}

// A swing fights only with the katana in hand and the body the player's: in the game's move or
// a pair's hold, the blade moves with the game's animation, and its "swings" are not his.
inline Gate SwingGate(const Hands& hands, Owner owner) {
    const Gate gate = HandsGate(hands);
    return gate == Gate::Sword && owner != Owner::Player ? Gate::BodyHeld : gate;
}

// A pair of ours that holds Jin now (FakeAttack.cpp HeldPair): the foe's pair state is not
// -1 and his partner is Jin.
struct HeldPair {
    bool holds = false;
    int outcome = -1;      // 9 Blocked, 10 Reversed, ...
    uint64_t startMs = 0;  // when it started (GetTickCount64), never 0 when it holds
};

// Only a block or a parry gives the game his body; any other pair of ours still ends by the
// same rules, but the player keeps his body in it.
inline bool GivesBody(int outcome) { return outcome == kBlocked || outcome == kReversed; }

// What put Jin in the game's own pair (an enemy's attack that the game made his block or parry),
// for its log line. Bout 220 (2026-12-06, 20:57:32 to :34): four such pairs in 2 s ("finisher:
// START, the game has his body", 266 to 421 ms each), every one a dual swordsman's attack met
// while the mod held LB for the game: game_parry.txt's block of an earlier attack holds LB 1.6 s
// (BlockHit.cpp kHoldMs), so each attack of his combo in it was the game's block, and its
// paired reaction took Jin's body. Not our real hits, and no pair of ours. The owner then:
// "it kept trying to lock me in this blocking animation". Logged with its cause to decide what
// comes next outside Mushin (in Mushin's focus LB is no longer pressed for the game).
enum class GamePairCause {
    ModLb,     // the mod's held LB (game_parry.txt: the blade's block or parry; an arrow deflect)
    PlayerLb,  // LB down, not the mod's hold: the player's own
    NoLb,      // LB up: the game guarded him by itself
};

inline GamePairCause CauseOfGamePair(bool lbDown, uint64_t modHoldLeftMs) {
    if (modHoldLeftMs > 0) {
        return GamePairCause::ModLb;
    }
    return lbDown ? GamePairCause::PlayerLb : GamePairCause::NoLb;
}

inline const char* GamePairCauseName(GamePairCause cause) {
    switch (cause) {
        case GamePairCause::ModLb:
            return "LB down for the game from the mod's held LB (game_parry.txt: the real blade's "
                   "block holds it 1.6 s, a parry 0.15 s; or an arrow deflect)";
        case GamePairCause::PlayerLb: return "LB down from the player";
        case GamePairCause::NoLb: return "LB up: the game guarded him by itself";
    }
    return "?";
}

enum class PairEnd {
    None,
    Limit,      // kPairHoldMs from its start: ended by us
    BreakOut,   // the player's new swing: ended by us
    GameEnded,  // the game ended it first
};

inline const char* PairEndName(PairEnd end) {
    switch (end) {
        case PairEnd::None: return "still held";
        case PairEnd::Limit: return "limit";
        case PairEnd::BreakOut: return "broken out";
        case PairEnd::GameEnded: return "the game ended it";
    }
    return "?";
}

// Whether a pair of ours may start now (FakeAttack.cpp asks before SetPairState).
enum class PairVerdict { Allowed, GateShut, BodyBusy, Cooldown };

// The player's right hand, in the room: Swing.h's start and end, on the hand. `position` is in
// metres (the OpenXR stage), `dt` the seconds since the last call.
class HandSwing {
public:
    float speed() const { return speed_; }      // cm/s
    bool active() const { return active_; }
    uint32_t starts() const { return starts_; }  // strokes begun so far

    void Update(const float position[3], bool valid, float dt) {
        const bool finite = valid && position && std::isfinite(position[0]) &&
                            std::isfinite(position[1]) && std::isfinite(position[2]);
        if (!finite || !(dt > 0.0f) || dt > kHandGap) {
            Stop();
            if (finite) {
                Keep(position);
            }
            return;
        }
        since_ += dt;
        if (!known_) {
            Keep(position);
            return;
        }
        float way[3];
        float moved = 0.0f;
        for (int k = 0; k < 3; ++k) {
            way[k] = (position[k] - last_[k]) * 100.0f;  // cm
            moved += way[k] * way[k];
        }
        moved = std::sqrt(moved);
        if (moved < 0.01f) {  // the same sample again (the camera runs faster than the poses)
            if (since_ > kHandStill) {
                speed_ = 0.0f;
                active_ = false;
                way_[0] = way_[1] = way_[2] = 0.0f;
            }
            return;
        }
        const float speed = moved / std::fmin(since_, kHandStill);
        if (speed > kHandFastest || moved > kHandFarthest) {
            Stop();
            Keep(position);
            return;
        }
        const float same = way[0] * way_[0] + way[1] * way_[1] + way[2] * way_[2];
        for (int k = 0; k < 3; ++k) {
            way_[k] = way[k];
        }
        Keep(position);
        speed_ = speed;
        if (active_ && (speed < kHandEnd || same < 0.0f)) {
            active_ = false;
        }
        if (!active_ && speed >= kHandStart) {
            active_ = true;
            ++starts_;
        }
    }

    // Not tracked, or a gap: the count goes on.
    void Stop() {
        known_ = false;
        active_ = false;
        speed_ = 0.0f;
        since_ = 0.0f;
        way_[0] = way_[1] = way_[2] = 0.0f;
    }

private:
    void Keep(const float position[3]) {
        for (int k = 0; k < 3; ++k) {
            last_[k] = position[k];
        }
        known_ = true;
        since_ = 0.0f;
    }

    bool known_ = false;
    bool active_ = false;
    uint32_t starts_ = 0;
    float speed_ = 0.0f;
    float since_ = 0.0f;
    float last_[3] = {};
    float way_[3] = {};
};

// Who has Jin's body, step by step (the game thread, each camera update).
class Body {
public:
    struct Step {
        Owner owner = Owner::Player;
        bool endPair = false;           // end our pair now: SetPairState(his comp, -1)
        PairEnd ended = PairEnd::None;  // a hold of ours ended in this step, and why
        bool gave = false;              // that hold had Jin's body (9 or 10)
        uint64_t heldMs = 0;            // and how long it held him
        int outcome = -1;               // its outcome
    };

    Owner owner() const { return owner_; }
    bool holding() const { return holding_; }
    bool holdGivesBody() const { return holding_ && gives_; }
    uint64_t holdStart() const { return holdStart_; }
    uint64_t cooldownUntil() const { return cooldownUntil_; }

    // `now` in ms; `gameMove` the game's own move (realhit::Finishing); `pair` what of ours
    // holds Jin; `handStarts` HandSwing::starts() of the player's right hand.
    Step Update(uint64_t now, bool gameMove, const HeldPair& pair, uint32_t handStarts) {
        Step step;
        // The game ended the hold we follow (or another pair of ours took its place).
        if (holding_ && (!pair.holds || pair.startMs != holdStart_)) {
            Finish(now, PairEnd::GameEnded, &step);
        }
        // A new hold. One we ended is never followed again, even if ending it failed.
        if (!holding_ && pair.holds && pair.startMs != 0 && pair.startMs != endedStart_) {
            holding_ = true;
            holdStart_ = pair.startMs;
            gives_ = GivesBody(pair.outcome);
            outcome_ = pair.outcome;
            handStarts_ = handStarts;
        }
        if (holding_) {
            const uint64_t held = now >= holdStart_ ? now - holdStart_ : 0;
            if (handStarts != handStarts_) {
                if (held < kBreakOutGraceMs) {
                    handStarts_ = handStarts;  // still the swing that met his guard
                } else {
                    step.endPair = true;
                    Finish(now, PairEnd::BreakOut, &step);
                }
            }
            if (holding_ && held >= kPairHoldMs) {
                step.endPair = true;
                Finish(now, PairEnd::Limit, &step);
            }
        }
        gameMove_ = gameMove;
        owner_ = gameMove ? Owner::GameMove : holding_ && gives_ ? Owner::Pair : Owner::Player;
        step.owner = owner_;
        return step;
    }

    // Whether a pair of ours may start now. `gateOpen`: MayFightWithSword.
    PairVerdict MayStartPair(uint64_t now, bool gateOpen) const {
        if (!gateOpen) {
            return PairVerdict::GateShut;
        }
        if (gameMove_ || holding_) {
            return PairVerdict::BodyBusy;
        }
        return now < cooldownUntil_ ? PairVerdict::Cooldown : PairVerdict::Allowed;
    }

private:
    void Finish(uint64_t now, PairEnd why, Step* step) {
        step->ended = why;
        step->gave = gives_;
        step->outcome = outcome_;
        step->heldMs = now >= holdStart_ ? now - holdStart_ : 0;
        endedStart_ = holdStart_;
        holding_ = false;
        cooldownUntil_ = now + kPairCooldownMs;
    }

    Owner owner_ = Owner::Player;
    bool gameMove_ = false;
    bool holding_ = false;
    bool gives_ = false;
    int outcome_ = -1;
    uint64_t holdStart_ = 0;
    uint64_t endedStart_ = 0;
    uint64_t cooldownUntil_ = 0;
    uint32_t handStarts_ = 0;
};

// --- 3. One line for each swing -----------------------------------------------------------
enum class PairNote { None, Started, Cooldown, NotAllowed, BodyBusy };

inline const char* PairNoteName(PairNote note) {
    switch (note) {
        case PairNote::None: return "none";
        case PairNote::Started: return "started";
        case PairNote::Cooldown: return "blocked by cooldown";
        case PairNote::NotAllowed: return "not allowed";
        case PairNote::BodyBusy: return "not allowed (the game has his body)";
    }
    return "?";
}

inline PairNote NoteOf(PairVerdict verdict) {
    switch (verdict) {
        case PairVerdict::Allowed: return PairNote::None;  // Started once it plays
        case PairVerdict::GateShut: return PairNote::NotAllowed;
        case PairVerdict::BodyBusy: return PairNote::BodyBusy;
        case PairVerdict::Cooldown: return PairNote::Cooldown;
    }
    return PairNote::None;
}

// The more of Jin's body the game had: its move, then a pair, then none.
inline Owner Most(Owner a, Owner b) {
    const auto rank = [](Owner o) { return o == Owner::GameMove ? 2 : o == Owner::Pair ? 1 : 0; };
    return rank(b) > rank(a) ? b : a;
}

struct SwingRecord {
    bool open = false;      // begun, and its line not written yet
    bool over = false;      // the swing itself has ended
    uint32_t number = 0;    // RealHit's swing number
    Gate gate = Gate::NoSword;
    bool told = false;      // enemies were told of it (its tip came toward one)
    uint64_t toldMs = 0;    // when, from its start
    bool debounced = false; // its tip came toward one, too soon after the last swing told
    int foes = 0;           // told: the tip came toward them, in the cone and in reach (at most 4)
    int contact = -1;       // what the blade met first: 0 Damage (a hit), 9 Blocked (a guard)
    PairNote pair = PairNote::None;
    int pairOutcome = -1;
    Owner body = Owner::Player;  // the most the game had of his body while it was open
    bool held = false;            // a pair of ours had his body in it
    uint64_t holdStartMs = 0;     // that hold's start
    uint64_t heldMs = 0;          // and length (so far, while ended is None)
    PairEnd ended = PairEnd::None;
    int hits = 0;           // real hits made (or handed to the game's X)
    uint64_t startMs = 0;
    uint64_t overMs = 0;
    // Jin's heavy attack (HeavySwing.h), and the stroke as it was when it became one.
    bool heavy = false;
    float heavyPeak = 0.0f;   // cm/s, the tip's fastest
    float heavySwept = 0.0f;  // cm
    bool heavyTwoHands = false;
};

// The outcome the line shows: the pair's (the game's own decision) if one started, else what
// the blade met first.
inline int OutcomeOf(const SwingRecord& r) {
    return r.pair == PairNote::Started && r.pairOutcome >= 0 ? r.pairOutcome : r.contact;
}

// The line, after "combat: ". A hold still running (ended None) shows heldMs so far.
inline int Describe(const SwingRecord& r, char* out, size_t size) {
    char body[64];
    if (r.body == Owner::GameMove) {
        std::snprintf(body, sizeof(body), "game move");
    } else if (r.held) {
        std::snprintf(body, sizeof(body), "pair %llu ms (%s)",
                      static_cast<unsigned long long>(r.heldMs), PairEndName(r.ended));
    } else {
        std::snprintf(body, sizeof(body), "player");
    }
    const int outcome = OutcomeOf(r);
    char shown[32];
    if (outcome >= 0) {
        std::snprintf(shown, sizeof(shown), "%d %s", outcome, OutcomeName(outcome));
    } else {
        std::snprintf(shown, sizeof(shown), "none");
    }
    char told[48];
    if (r.told) {
        std::snprintf(told, sizeof(told), "+%llu ms", static_cast<unsigned long long>(r.toldMs));
    } else {
        std::snprintf(told, sizeof(told), "%s",
                      r.gate != Gate::Sword ? "no" : r.debounced ? "no (debounced)" : "no (no approach)");
    }
    // Only a heavy swing says so: the light ones keep the line they always had.
    char heavy[80] = "";
    if (r.heavy) {
        std::snprintf(heavy, sizeof(heavy), ", heavy (%.0f cm/s, %.0f cm swept, %s)", r.heavyPeak,
                      r.heavySwept, r.heavyTwoHands ? "both hands" : "one hand");
    }
    return std::snprintf(out, size,
                         "swing %u: %s, told %s, foes %d, outcome %s, pair %s, body %s, hits %d%s",
                         r.number, GateName(r.gate), told, r.foes, shown, PairNoteName(r.pair),
                         body, r.hits, heavy);
}

// Whether the swing's line can be written: it is over, and no hold of ours still runs in it
// (one ends within kPairHoldMs); never later than kSummaryWaitMs after it ended.
inline bool LineDue(const SwingRecord& r, bool holding, uint64_t now) {
    if (!r.open || !r.over) {
        return false;
    }
    return !holding || now - r.overMs >= kSummaryWaitMs;
}

// --- 4. The 'body:' trace -----------------------------------------------------------------
class TraceClock {
public:
    // Whether a line is due now: every kTraceEveryMs while the game has his body and for
    // kTraceAfterMs after, at most `budget` lines (negative: no limit).
    bool Due(uint64_t now, Owner owner, int budget) {
        if (owner != Owner::Player) {
            heldMs_ = now;
            seen_ = true;
        }
        if (!seen_ || now - heldMs_ > kTraceAfterMs) {
            return false;
        }
        if (wrote_ && now - lastMs_ < kTraceEveryMs) {
            return false;
        }
        if (budget >= 0 && lines_ >= budget) {
            return false;
        }
        wrote_ = true;
        lastMs_ = now;
        ++lines_;
        return true;
    }
    int lines() const { return lines_; }

private:
    bool seen_ = false;
    bool wrote_ = false;
    uint64_t heldMs_ = 0;
    uint64_t lastMs_ = 0;
    int lines_ = 0;
};

// --- The game's side (CombatArbiter.cpp) --------------------------------------------------
// Any thread unless said otherwise.

// What is in the hands allows a sword fight: the katana drawn and held in the right hand, no
// bow out or held, no gadget in the right hand, Jin alive.
bool MayFightWithSword();
// The game has Jin's body: its own move (realhit::Finishing, read now) or a pair of ours.
bool GameHasBody();
Owner CurrentOwner();
// The pair that holds Jin now (CurrentOwner Pair) is one of ours (FakeAttack.cpp); false: the
// game's own on him (an enemy's attack it made his block or parry).
bool PairIsOurs();
// The last pair of ours was ended by the player's break-out, under kQuickBackMs ago (the
// FinisherGate gives his arms back quickly then).
bool BrokeOutLately();
// The pose job: the bow is on joint 639 (out), whatever vr_bow.txt says.
void NoteBowOnHand(bool out);

// The game thread, each camera update, before realhit::Update: the player's hand, the pairs
// that hold Jin, the limit and the break-out (it ends our pair), and the swing lines due.
void Update();

// The swing path (RealHit.cpp Aim and Meet, the game thread). OnSwingStart returns whether this
// swing may make enemies react (SwingGate is Sword). MayAnnounce: whether enemies may be told
// of it now (AnnounceGate), asked once its tip comes toward a foe; NoteAnnounced when they are.
bool OnSwingStart(uint32_t number);
bool MayAnnounce();
void NoteAnnounced(int foes);
void OnSwingEnd();
void NoteContact(int outcome);
void NoteHit();
// The swing became Jin's heavy attack (HeavySwing.h): its tip's fastest (cm/s), its sweep (cm)
// and whether both hands held the hilt, for its line.
void NoteHeavy(float peak, float swept, bool twoHands);
// FakeAttack.cpp, before it plans and starts a pair of ours at contact (the game thread).
PairVerdict AskPairStart();
void NotePairStarted(int outcome);

// combat_trace.txt: the 'body:' trace with no limit (without it, kTraceBudget lines a run).
void SetTrace(bool on);
// The pose job: whether a 'body:' line is due now, and whose the body is.
bool BodyTraceDue(Owner* owner);
// The player's right hand speed in the room (cm/s), for the 'body:' line.
float HandSpeed();
// Strokes of the right hand begun so far (HandSwing::starts). Any thread.
uint32_t HandStrokes();

// The feature table's row (src/feature/Features.cpp, docs/FEATURE-BASE.md P5): Update, at the
// image's body point after the hub's DashGround, before realhit's.
feature::Feature& TableRow();

}  // namespace tsv::arbiter
