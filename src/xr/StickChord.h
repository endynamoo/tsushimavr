#pragma once

// Both stick clicks together (L3 + R3) show or hide the debug panel (the owner, 2026-12-09:
// "Make it so clicking L3/R3 makes it hide/show"). A press is a chord when the other stick goes
// down within kWindowMs of it; then neither click reaches the game or the mod's own L3 and R3
// (the miss mark, Mushin, the crouch, Kage-Kubi, the recenter), until each is let go, and a
// held chord toggles once. A click alone is held back for up to kWindowMs while the other may
// still come, then goes through as it is; one let go sooner goes through as a short tap
// (kTapMs), so a quick click is never lost.
//
// No Windows or XR code: tested on its own (debug_panel_selftest).

#include <cstdint>

namespace tsv::xr::stickchord {

inline constexpr uint64_t kWindowMs = 50;  // the owner: 0.05 s
inline constexpr uint64_t kTapMs = 60;

struct Output {
    bool l3 = false;      // the left click as the game and the mod see it
    bool r3 = false;
    bool toggle = false;  // a chord began this update
};

class Chord {
public:
    // Each input poll: the sticks' clicks as read, and the time in ms.
    Output Update(bool l3, bool r3, uint64_t nowMs) {
        Output out;
        const bool startL = Step(&s_[0], l3, nowMs);
        const bool startR = Step(&s_[1], r3, nowMs);
        // A new press with the other still waiting (or both new): a chord.
        // (By the presses' own times, however far apart the polls are.)
        const uint64_t apart = s_[0].since > s_[1].since ? s_[0].since - s_[1].since : s_[1].since - s_[0].since;
        if ((startL || startR) && s_[0].state == State::Pending && s_[1].state == State::Pending &&
            apart <= kWindowMs) {
            s_[0].state = s_[1].state = State::Chord;
            out.toggle = true;
        }
        for (Stick* s : {&s_[0], &s_[1]}) {
            if (s->state == State::Pending && nowMs - s->since >= kWindowMs) s->state = State::Passing;
        }
        out.l3 = Shown(s_[0], nowMs);
        out.r3 = Shown(s_[1], nowMs);
        return out;
    }

private:
    enum class State { Idle, Pending, Passing, Chord, Tap };
    struct Stick {
        State state = State::Idle;
        uint64_t since = 0;  // Pending: when it went down; Tap: when it ends
    };

    // Returns whether this stick began a press now.
    static bool Step(Stick* s, bool down, uint64_t now) {
        switch (s->state) {
            case State::Idle:
                if (down) {
                    s->state = State::Pending;
                    s->since = now;
                    return true;
                }
                return false;
            case State::Pending:
                if (!down) {  // let go before the window ended: a quick tap, shown now
                    s->state = State::Tap;
                    s->since = now + kTapMs;
                }
                return false;
            case State::Passing:
            case State::Chord:
                if (!down) s->state = State::Idle;
                return false;
            case State::Tap:
                if (now >= s->since) {
                    s->state = State::Idle;
                    return Step(s, down, now);
                }
                return false;
        }
        return false;
    }

    static bool Shown(const Stick& s, uint64_t now) {
        return s.state == State::Passing || (s.state == State::Tap && now < s.since);
    }

    Stick s_[2];
};

}  // namespace tsv::xr::stickchord
