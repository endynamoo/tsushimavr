#pragma once

#include <cmath>
#include <cstdint>

#include "game/Sneak.h"

// The crouch, rebuilt (docs/SNEAK.md "The crouch, one decision"). The owner, 2026-12-14: "We need
// to rebuild sneaking and fix the crouch. Crouch first."
//
// Until now four things pressed the game's crouch toggle, each on its own reading of a crouch
// the mod cannot see (the game's crouch is a toggle on B, and its flag is not found yet, so it
// is guessed from his hips): the right stick click's tap, the keeper's "the player crouches",
// "the player stands up" and "put back", and the run's stop-and-retry. The logs of 2026-12-14:
//   - the hips read "the game's crouch ON" at a walk with the katana out (hips 76 to 84 at 57 to
//     262 cm/s, 14:19:13 to 14:21:11: the crouch-walk band, 75 to 86 cm at 40 to 280 cm/s, is
//     also a standing walk in the katana's stance), and "off" again a moment later;
//   - so the keeper "put back" a crouch that never was, in a fight with the fight flag clear
//     (14:22:50.482, an enemy attacking, the katana in hand): it let go of the move stick for
//     344 ms and pressed B, which the game took as a dodge;
//   - the keeper's three B presses for the player's own crouch at 13:50:57 to 58 each became the
//     katana's dodge asks (reason 117), never a crouch, then it gave up.
//
// Now ONE decision (Decision) says whether Jin should be crouched, from:
//   - the player's own crouch (Body): the head over the floor against the player's standing
//     height (learnt as the highest the head has been lately, so it does not drift down while
//     crouched or after a recenter), with a gap between down and up and a short hold each way;
//   - the tap (the right stick click, or Kage-Kubi's tap with no enemy): it flips what is
//     wanted now; a tap that stands Jin up while the player is down holds until they stand;
//   - the player's own B (the game's toggle) and the game's own stand-ups (a button, a sprint,
//     a jump): the game's choice is respected, never fought;
// and presses the game's toggle only when what is wanted and what the game has differ. What the
// game has is a belief: each press flips it, a plain hips reading (still, or at a run) corrects
// it; it is never flipped by an unexplained reading alone. Never in a fight, with the katana
// drawn (the toggle is the dodge then), riding or in a scene: there the tap is refused, said
// in the log, and the toggle forgotten (the game stands Jin up itself).
//
// The sneaking rebuild reads State (wanted, believed, why) for its detection and quiet moves.
//
// Header only, no game or Windows code: tests/crouch_selftest.cpp.
namespace tsv::crouch {

// --- The player's own crouch ----------------------------------------------------------------

inline constexpr float kEyeLeast = 100.0f;  // cm over the floor: a headset under this is no player
inline constexpr float kEyeMost = 230.0f;
inline constexpr float kRise = 0.5f;        // s: the standing height follows a higher head this fast
inline constexpr float kLowFor = 20.0f;     // s under the standing height before it follows down
inline constexpr float kFall = 10.0f;       // s: then it follows down this slowly
inline constexpr float kUpShare = 0.6f;     // up again once the drop is under this share of down
inline constexpr float kDownHold = 0.25f;   // s down before it counts (a nod is not a crouch)
inline constexpr float kUpHold = 0.35f;     // s up before it counts

class Body {
public:
    // `eyeCm`: the head over the floor (NAN not known: no floor from the runtime). `legsDrop`: the
    // legs' drop (cm, NativeLegs.h), used only without a floor. `downCm(standing)`: how far the
    // head must be down (sneak::BodyDropFor). Returns whether the player is crouched.
    bool Update(float eyeCm, float legsDrop, const sneak::Settings& s, float dt) {
        dt = std::isfinite(dt) && dt > 0.0f ? dt : 0.0f;
        float drop = NAN;
        if (std::isfinite(eyeCm) && eyeCm >= kEyeLeast && eyeCm <= kEyeMost) {
            if (!known_ || eyeCm >= standing_) {
                standing_ = known_ ? standing_ + (eyeCm - standing_) * Share(dt, kRise) : eyeCm;
                known_ = true;
                lowFor_ = 0.0f;
            } else {
                lowFor_ += dt;
                if (lowFor_ >= kLowFor) standing_ += (eyeCm - standing_) * Share(dt, kFall);
            }
            downCm_ = sneak::BodyDropFor(s, standing_);
            drop = standing_ - eyeCm;
            byFloor_ = true;
        } else {
            downCm_ = s.bodyDrop;
            drop = std::isfinite(legsDrop) ? legsDrop : NAN;
            byFloor_ = false;
        }
        drop_ = drop;
        const bool down = std::isfinite(drop) && drop >= downCm_;
        const bool up = !(std::isfinite(drop) && drop >= downCm_ * kUpShare);
        downFor_ = down ? downFor_ + dt : 0.0f;
        upFor_ = up ? upFor_ + dt : 0.0f;
        if (!crouched_ && downFor_ >= kDownHold) crouched_ = true;
        if (crouched_ && upFor_ >= kUpHold) crouched_ = false;
        return crouched_;
    }
    bool crouched() const { return crouched_; }
    float standing() const { return known_ ? standing_ : NAN; }
    float drop() const { return drop_; }      // cm down now
    float downCm() const { return downCm_; }  // cm down for "crouched"
    bool byFloor() const { return byFloor_; }

private:
    static float Share(float dt, float time) { return dt / (dt + time); }
    bool known_ = false;
    bool crouched_ = false;
    bool byFloor_ = false;
    float standing_ = NAN;
    float lowFor_ = 0.0f;
    float downFor_ = 0.0f;
    float upFor_ = 0.0f;
    float drop_ = NAN;
    float downCm_ = 25.0f;
};

// --- The one decision -----------------------------------------------------------------------

// Why the crouch cannot be pressed now.
enum class Block : uint8_t {
    None,
    Busy,    // in a game move, a finisher or the air: held as it is, pressed after
    Fight,   // the game's fight, or an enemy attacked lately (B is the dodge)
    Katana,  // the katana drawn in the game (B is the dodge)
    Riding,  // on the horse (B dismounts)
    Scene,   // a scripted shot, or 2 s after one
};

inline const char* BlockName(Block b) {
    switch (b) {
        case Block::None: return "nothing";
        case Block::Busy: return "a game move or the air";
        case Block::Fight: return "a fight (the game's button is the dodge)";
        case Block::Katana: return "the katana is drawn (the game's button is the dodge)";
        case Block::Riding: return "riding";
        case Block::Scene: return "a scene";
    }
    return "?";
}

// Blocks that forget the toggle: the game stands Jin up itself there.
inline bool Forgets(Block b) { return b != Block::None && b != Block::Busy; }

enum class Act : uint8_t { None, Crouch, Stand };

inline const char* ActName(Act a) {
    return a == Act::Crouch ? "crouch" : a == Act::Stand ? "stand up" : "nothing";
}

struct In {
    float dt = 0.0f;
    bool body = false;         // Body::crouched (sneak.txt `body` applied by the caller)
    int taps = 0;              // the crouch's taps since the last update
    int read = -1;             // the game's crouch from his hips: 1, 0, -1 not plain
    Block block = Block::None;
    bool button = false;       // a button that may stand him up went down (not the mod's crouch)
    bool crouchButton = false; // the player's B went down for the game (its crouch toggle)
    bool keep = true;          // sneak.txt `keep`: a crouch the game ended with no button is put back
};

// What changed this update, for the log (one line each).
enum class Note : uint8_t {
    None,
    TapCrouch,     // a tap: crouch
    TapStand,      // a tap: stand up (and the body's crouch held off until the player stands)
    TapRefused,    // a tap while blocked (BlockName says why)
    BodyDown,      // the player crouched
    BodyUp,        // the player stood up
    Forgot,        // a block began: the toggle forgotten
    Held,          // a press was seen to take
    NotTaken,      // a press was not seen to take: pressed again
    GaveUp,        // kMostTries presses did not take
    ButtonStood,   // a button stood him up: the player's choice
    GameStood,     // the game stood him up with no button
    OwnB,          // the player's own B crouched him
    Unexplained,   // the hips read a crouch nobody pressed (a landing, a slope): not acted on
};

inline const char* NoteText(Note n) {
    switch (n) {
        case Note::TapCrouch: return "the tap: crouch";
        case Note::TapStand: return "the tap: stand up (the body's crouch waits until the player stands)";
        case Note::TapRefused: return "the tap is refused";
        case Note::BodyDown: return "the player crouches";
        case Note::BodyUp: return "the player stands up";
        case Note::Forgot: return "the toggle is forgotten";
        case Note::Held: return "the press took";
        case Note::NotTaken: return "the press did not take: once more";
        case Note::GaveUp: return "presses did not take: it waits for a new ask";
        case Note::ButtonStood: return "a button stood Jin up: the player's choice";
        case Note::GameStood: return "the game stood Jin up with no button";
        case Note::OwnB: return "the player's own B crouched Jin";
        case Note::Unexplained: return "the hips read a crouch nobody pressed: left as it is";
        case Note::None: return "nothing";
    }
    return "?";
}

struct Out {
    Act act = Act::None;
    Note note = Note::None;  // the most telling change this update
    bool changed = false;    // wanted or believed changed
};

inline constexpr float kCooldown = 0.35f;    // s between presses (the game holds one 4 frames)
inline constexpr float kVerify = 2.0f;       // s a press is given to show (a stop at a run, the
                                             // read's own 0.45 s)
inline constexpr float kButtonWindow = 1.0f; // s: a stand-up this soon after a button is its
inline constexpr int kMostTries = 3;

class Decision {
public:
    Out Update(const In& in) {
        Out out;
        const float dt = std::isfinite(in.dt) && in.dt > 0.0f ? in.dt : 0.0f;
        cooldown_ = cooldown_ > dt ? cooldown_ - dt : 0.0f;
        const bool verifying = verify_ > 0.0f;
        verify_ = verify_ > dt ? verify_ - dt : 0.0f;
        sinceButton_ = in.button ? 0.0f : sinceButton_ + dt;
        sinceB_ = in.crouchButton ? 0.0f : sinceB_ + dt;
        const bool wasWant = want_;
        const int wasBelief = belief_;
        const auto note = [&](Note n) {
            if (out.note == Note::None || n == Note::TapRefused) out.note = n;
        };

        // The player's own crouch, its edges.
        if (in.body != body_) {
            body_ = in.body;
            note(body_ ? Note::BodyDown : Note::BodyUp);
            if (!body_) veto_ = false;  // stood up: the body may crouch Jin again
        }
        block_ = in.block;

        // Blocked: nothing pressed. A fight, the katana, the horse or a scene forget the toggle
        // and the taps (the game stands him up itself); a move holds everything for after.
        if (Forgets(in.block)) {
            if (in.taps > 0) note(Note::TapRefused);
            if (toggled_) note(Note::Forgot);
            toggled_ = false;
            veto_ = body_;  // a crouch for after must be a new one
            verify_ = 0.0f;
            tries_ = 0;
            unexplained_ = false;
            if (in.block == Block::Riding) belief_ = 0;
            else if (in.read >= 0) belief_ = in.read;
            want_ = false;
            out.changed = want_ != wasWant || belief_ != wasBelief;
            return out;
        }

        for (int i = 0; i < in.taps; ++i) {
            if (Want()) {
                toggled_ = false;
                if (body_) veto_ = true;
                note(Note::TapStand);
            } else {
                toggled_ = true;
                veto_ = false;
                note(Note::TapCrouch);
            }
        }

        // The game's own reading, when it is plain and not in a move.
        if (in.block == Block::None && verifying && in.read >= 0 && in.read == pressedTo_) {
            belief_ = in.read;  // the press took
            verify_ = 0.0f;
            tries_ = 0;
            note(Note::Held);
        } else if (in.block == Block::None && !verifying && in.read >= 0 && in.read != belief_) {
            // (While a press is verified, an opposite reading is too soon to say: kVerify.)
            if (belief_ == 1 && in.read == 0) {
                belief_ = 0;
                if (unexplained_) {
                    unexplained_ = false;  // the crouch nobody pressed is gone
                } else if (sinceButton_ <= kButtonWindow) {
                    toggled_ = false;
                    if (body_) veto_ = true;
                    note(Note::ButtonStood);
                } else {
                    note(Note::GameStood);
                    if (!in.keep) {
                        toggled_ = false;
                        if (body_) veto_ = true;
                    }
                }
            } else if (in.read == 1) {
                belief_ = 1;
                if (sinceB_ <= kButtonWindow) {
                    if (!Want()) toggled_ = true;  // the player's own toggle: kept as theirs
                    veto_ = false;
                    note(Note::OwnB);
                } else if (!Want()) {
                    unexplained_ = true;
                    note(Note::Unexplained);
                }
            } else {
                belief_ = in.read;  // from not known
            }
        }
        // A press whose time ran out: what the hips said plainly at the end is the truth.
        if (verifying && verify_ <= 0.0f && in.block == Block::None && in.read >= 0 &&
            in.read != belief_) {
            belief_ = in.read;
            note(tries_ >= kMostTries ? Note::GaveUp : Note::NotTaken);
        }

        want_ = Want();
        if (want_ != wasWant) {
            tries_ = 0;
            edge_ = true;
            unexplained_ = false;
        }

        // Press when wanted and believed differ. Not known counts as standing. An unexplained
        // crouch is not stood up (it was never ours).
        const bool believedCrouched = belief_ == 1;
        const bool differ = want_ != believedCrouched && !(believedCrouched && unexplained_);
        if (in.block == Block::None && differ && cooldown_ <= 0.0f && (edge_ || verify_ <= 0.0f) &&
            tries_ < kMostTries) {
            out.act = want_ ? Act::Crouch : Act::Stand;
            belief_ = want_ ? 1 : 0;
            pressedTo_ = belief_;
            verify_ = kVerify;
            cooldown_ = kCooldown;
            ++tries_;
            edge_ = false;
            ++presses_;
        }
        out.changed = want_ != wasWant || belief_ != wasBelief;
        return out;
    }

    bool want() const { return want_; }
    int belief() const { return belief_; }  // the game's crouch as believed: 1, 0, -1 not known
    bool toggled() const { return toggled_; }
    bool body() const { return body_; }
    bool veto() const { return veto_; }
    Block block() const { return block_; }
    int tries() const { return tries_; }
    int presses() const { return presses_; }
    bool verifying() const { return verify_ > 0.0f; }

private:
    bool Want() const { return toggled_ || (body_ && !veto_); }

    bool want_ = false;
    bool toggled_ = false;
    bool body_ = false;
    bool veto_ = false;
    bool edge_ = false;
    bool unexplained_ = false;
    int belief_ = -1;
    int pressedTo_ = -1;
    int tries_ = 0;
    int presses_ = 0;
    float cooldown_ = 0.0f;
    float verify_ = 0.0f;
    float sinceButton_ = 1e9f;
    float sinceB_ = 1e9f;
    Block block_ = Block::None;
};

// --- The press, on the input thread ----------------------------------------------------------

// Bout 230 and 2026-12-11: at a run the game makes the crouch press a quick dip and runs on. A
// crouch press at a run first lets go of the move stick (only the mod's copy for the game) until
// he slows to a walk (at least kStopLeast, at most kStopMost), then presses. A stand-up asked
// while it waits cancels both (nothing pressed: he never crouched).
inline constexpr float kWalkSpeed = 150.0f;  // cm/s: the run has ended at or under this
inline constexpr float kStopLeast = 0.20f;
inline constexpr float kStopMost = 0.70f;

enum class Press : uint8_t { None, Now, Stopping, AfterStop, Cancelled };

inline const char* PressName(Press p) {
    switch (p) {
        case Press::Now: return "pressed at once";
        case Press::Stopping: return "at a run: the move stick let go to end the run first";
        case Press::AfterStop: return "the run ended: pressed";
        case Press::Cancelled: return "a stand-up while it waited: nothing pressed";
        case Press::None: return "nothing";
    }
    return "?";
}

class Presser {
public:
    // `speed` his own (cm/s, < 0 or NAN not known); `runStop` sneak.txt `run_crouch`.
    Press Ask(Act a, float speed, bool runStop) {
        if (a == Act::None) return Press::None;
        if (stopping_) {
            if (a == Act::Stand) {
                stopping_ = false;
                return Press::Cancelled;
            }
            return Press::None;  // a crouch already on its way
        }
        const bool fast = std::isfinite(speed) && speed >= sneak::kRunSpeed;
        if (a == Act::Crouch && fast && runStop) {
            stopping_ = true;
            time_ = 0.0f;
            return Press::Stopping;
        }
        return Press::Now;
    }
    // Each input update. `blockMove`: send the move stick as zero now.
    Press Update(float dt, float speed, bool* blockMove) {
        if (blockMove) *blockMove = false;
        if (!stopping_) return Press::None;
        time_ += std::isfinite(dt) && dt > 0.0f ? dt : 0.0f;
        const bool slow = std::isfinite(speed) && speed >= 0.0f && speed <= kWalkSpeed;
        if ((time_ >= kStopLeast && slow) || time_ >= kStopMost) {
            stopping_ = false;
            stopped_ = time_;
            return Press::AfterStop;
        }
        if (blockMove) *blockMove = true;
        return Press::None;
    }
    bool stopping() const { return stopping_; }
    float stopped() const { return stopped_; }

private:
    bool stopping_ = false;
    float time_ = 0.0f;
    float stopped_ = 0.0f;
};

}  // namespace tsv::crouch
