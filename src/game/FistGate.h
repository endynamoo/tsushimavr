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
//   - A FREE FIST is an empty hand (no katana, tanto, scabbard, sheath, bow, taken gadget, rein
//     or pulled weapon) that is a fist. It punches; nothing else does. The owner, 2026-12-08:
//     "When you have one weapon in your hand, left or right, you can still punch with the free
//     hand." So the gate is per hand: the other hand may hold the katana. An open hand, or a
//     hand that holds something, never hits anyone.
//   - A free fist's grip takes nothing (the katana, the tanto, the scabbard, the bow, the quiver,
//     gadgets, a force pull, an enemy's weapon, the reins, interacts), and its trigger stays off
//     the game's pad (LT would bring the bow out): one check, SuppressGrab, at the one place the
//     grips are read (the XR thread's pad, HeadTracking.cpp), so every grab downstream sees no
//     grip. The other hand, with its weapon, works as ever. The fists read the real grips.
//   - The full hand-to-hand STANCE is both hands free fists (logged; FistStance.stance for
//     anything that needs both). In it neither hand grabs, as each is a free fist.
//   - "form" (default on): an EMPTY hand whose trigger is already squeezed is closing into a
//     fist, so its grip takes nothing either (squeezing into a fist at the hip never draws the
//     katana). A grip squeezed before the trigger still takes what is in reach: that hand then
//     holds something and is no fist.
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
    bool stance = false;          // both hands free fists
    bool fist[2] = {};            // each hand a fist (grip and trigger, with the slip)
    bool punch[2] = {};           // a free fist: it may punch
    bool suppress[2] = {};        // that hand's grip takes nothing now
    bool stripTrigger[2] = {};    // that hand's trigger stays off the game's pad
    Event event = Event::None;    // the stance
    Event handEvent[2] = {};      // each hand's free fist
    Why why = Why::None;
};

// Whether a hand's grip may take anything (the shared check). `free` this hand holds nothing;
// `fist` it is a fist; `trigger` its trigger's squeeze.
inline bool SuppressGrab(const Settings& s, bool free, bool fist, float trigger) {
    if (!s.on || !free) {
        return false;
    }
    return fist || (s.form && trigger >= s.enter);
}

// A punch from this hand may land: with the gate, only a free fist. Without it, as before: any
// closed fist (`fist`, the caller's own).
inline bool MayPunch(const Settings& s, bool free, bool fist) {
    return s.on ? free && fist : fist;
}

class Gate {
public:
    // `known`: the hands' contents are fresh; `empty` each hand holds nothing.
    Output Update(const float grip[2], const float trigger[2], const bool empty[2], bool known,
                  uint64_t now, const Settings& s) {
        Output out;
        for (int side = 0; side < 2; ++side) {
            out.fist[side] = fists_[side].Update(grip[side], trigger[side], now, s);
            const bool free = s.on && known && empty[side];
            out.punch[side] = free && out.fist[side];
            out.suppress[side] = SuppressGrab(s, free, out.fist[side], trigger[side]);
            out.stripTrigger[side] = out.punch[side];
            out.handEvent[side] = out.punch[side] && !punch_[side]   ? Event::Entered
                                  : !out.punch[side] && punch_[side] ? Event::Left
                                                                     : Event::None;
            punch_[side] = out.punch[side];
        }
        const bool was = stance_;
        stance_ = out.punch[0] && out.punch[1];
        out.stance = stance_;
        out.event = stance_ && !was ? Event::Entered : !stance_ && was ? Event::Left : Event::None;
        if (out.event == Event::Left) {
            out.why = !s.on || !known                   ? Why::Off
                      : !(known && empty[0] && empty[1]) ? Why::Holds
                                                         : Why::Opened;
        }
        return out;
    }
    bool stance() const { return stance_; }

private:
    Fist fists_[2];
    bool punch_[2] = {};
    bool stance_ = false;
};

}  // namespace tsv::handtohand
