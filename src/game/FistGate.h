#pragma once

// The fist gate (hand-to-hand, the owner 2026-12-08): "When you're doing hand-to-hand combat,
// you shouldn't be able to grab your bow or any other weapons like that. The way you can tell
// you're in hand-to-hand combat is that you'll have the grips and the triggers squeezed together
// on both hands. That'll be our gate that lets a punch even punch in the first place. Imagine if
// you just swing your hands fast, you'll be hitting NPCs without meaning to."
//
// Decided:
//   - A hand is a FIST while its grip and its trigger are both squeezed: past `enter` (0.6) to
//     close, and it stays closed while both stay past `stay` (0.35); a slip below that drops it
//     only after `slip` ms (150), so a brief loosening mid-punch keeps it.
//   - The hand-to-hand STANCE needs BOTH hands empty (no katana, tanto, scabbard, sheath, bow,
//     gadget, reins or pulled weapon) and BOTH fists to enter. It lasts while both stay fists
//     (with the slip above) and both stay empty.
//   - A punch lands only in the stance, and only from a hand that is a fist then (per hand:
//     the punching hand must be the fist; the stance needs both). An open hand, or a fist out of
//     the stance, hits nobody.
//   - In the stance no grip takes anything (the katana, the tanto, the scabbard, the bow, the
//     quiver, gadgets, a force pull, an enemy's weapon, the reins, interacts): one check,
//     SuppressGrab, at the one place the grips are read (the XR thread's pad, HeadTracking.cpp),
//     so every grab downstream sees no grip. The triggers stay off the game's pad too (LT would
//     bring the bow out). The fists themselves read the real grips.
//   - "form" (default on): an EMPTY hand whose trigger is already squeezed is closing into a
//     fist, so its grip takes nothing either, in or out of the stance (squeezing into a fist at
//     the hip never draws the katana). A grip squeezed before the trigger still takes what is in
//     reach: that hand then holds something and is no fist.
//
// hand_to_hand.txt (Unarmed.h Parse): `fist_gate on|off` (on), `fist_form on|off` (on).
// No game or Windows code here (fist_gate_selftest).

#include <cstdint>

namespace tsv::handtohand {

inline constexpr float kEnter = 0.6f;     // grip and trigger past this close a fist
inline constexpr float kStay = 0.35f;     // and past this keep it closed
inline constexpr uint64_t kSlipMs = 150;  // below `stay` this long opens it

struct Settings {
    bool on = true;    // fist_gate: the stance gates punches and grabs
    bool form = true;  // fist_form: an empty hand's squeezed trigger keeps its grip from grabs
    float enter = kEnter;
    float stay = kStay;
    uint64_t slipMs = kSlipMs;
};

// One hand's fist, with the hysteresis.
class Fist {
public:
    bool Update(float grip, float trigger, uint64_t now, const Settings& s) {
        if (!closed_) {
            closed_ = grip >= s.enter && trigger >= s.enter;
            lostAt_ = 0;
            return closed_;
        }
        if (grip >= s.stay && trigger >= s.stay) {
            lostAt_ = 0;
        } else if (lostAt_ == 0) {
            lostAt_ = now == 0 ? 1 : now;
        } else if (now - lostAt_ >= s.slipMs) {
            closed_ = false;
            lostAt_ = 0;
        }
        return closed_;
    }
    void Reset() {
        closed_ = false;
        lostAt_ = 0;
    }
    bool closed() const { return closed_; }

private:
    bool closed_ = false;
    uint64_t lostAt_ = 0;
};

enum class Event { None, Entered, Left };

// Why the stance ended (for the log).
enum class Why { None, Off, Opened, Holds };
inline const char* WhyName(Why w) {
    switch (w) {
        case Why::Off: return "the gate is off or the hands are not known";
        case Why::Opened: return "a hand opened";
        case Why::Holds: return "a hand holds something";
        default: return "";
    }
}

struct Output {
    bool stance = false;
    bool fist[2] = {};
    bool suppress[2] = {};  // that hand's grip takes nothing now
    bool stripTriggers = false;  // the triggers stay off the game's pad
    Event event = Event::None;
    Why why = Why::None;
};

// Whether a hand's grip may take anything (the shared check). `stance` the hand-to-hand stance;
// `empty` this hand holds nothing; `trigger` its trigger's squeeze.
inline bool SuppressGrab(const Settings& s, bool stance, bool empty, float trigger) {
    if (!s.on) {
        return false;
    }
    return stance || (s.form && empty && trigger >= s.enter);
}

// A punch from this hand may land: with the gate, only a fist in the stance. Without it, as
// before: any closed fist (`fist`, the caller's own).
inline bool MayPunch(const Settings& s, bool stance, bool fist) {
    return s.on ? stance && fist : fist;
}

class Gate {
public:
    // `known`: the hands' contents are fresh; `empty` each hand holds nothing.
    Output Update(const float grip[2], const float trigger[2], const bool empty[2], bool known,
                  uint64_t now, const Settings& s) {
        Output out;
        for (int side = 0; side < 2; ++side) {
            out.fist[side] = fists_[side].Update(grip[side], trigger[side], now, s);
        }
        const bool bothEmpty = known && empty[0] && empty[1];
        const bool bothFists = out.fist[0] && out.fist[1];
        const bool was = stance_;
        if (!s.on || !known) {
            stance_ = false;
            out.why = Why::Off;
        } else if (!stance_) {
            stance_ = bothEmpty && bothFists;
        } else if (!bothEmpty) {
            stance_ = false;
            out.why = Why::Holds;
        } else if (!bothFists) {
            stance_ = false;
            out.why = Why::Opened;
        }
        if (stance_) {
            out.why = Why::None;
        }
        out.stance = stance_;
        out.event = stance_ && !was ? Event::Entered : !stance_ && was ? Event::Left : Event::None;
        if (out.event != Event::Left) {
            out.why = out.event == Event::None ? Why::None : out.why;
        }
        for (int side = 0; side < 2; ++side) {
            out.suppress[side] =
                SuppressGrab(s, stance_, known && empty[side], trigger[side]);
        }
        out.stripTriggers = s.on && stance_;
        return out;
    }
    bool stance() const { return stance_; }

private:
    Fist fists_[2];
    bool stance_ = false;
};

}  // namespace tsv::handtohand
