#pragma once

// blade_wipe.txt: wiping the blood off the drawn katana with the left hand (the owner,
// 2026-12-04). No game code here, so it can be tested on its own (blade_wipe_selftest).
// docs/BLADE-WIPE.md has what the game does, what is built and the probe bout.
//
// With the katana drawn in the right hand, the left grip closing with the palm on the blade
// (a few cm off its line, past the guard: not the hilt) pinches it there: the left hand snaps
// to the blade's back, on the side it came from, lying along the blade toward the tip, and
// rides on it wherever the blade goes. Sliding it toward the tip is the wipe, done as every
// other animation of the game is in this mod: the game plays its own move, and the player's
// hand pushes through it. Once the hand has slid kStart of the stroke, the game's move is
// started (Config::trigger) and Jin's arms (both, or only the sword arm: Config::right and
// left; never his legs, so the player still walks) are blended toward the game's animation as
// far as the hand has pushed: the animation leads. A hand that stops (kStall) or lets go ends
// it gracefully: the arms glide back to the player's in kHandBack.
//
// The sword's own space (joint 637): +Z goes from the hilt to the tip, its 0 is not the guard
// (HiltAnchor.h). The blade runs from Z 9 (the guard) to 85.6 (the tip: SwordBody.h).

#include <cmath>
#include <cstdint>
#include <cstdlib>
#include <cstring>
#include <string>

#include "game/NativeArms.h"
#include "game/NativeDraw.h"
#include "game/NativeSword.h"

namespace tsv::bladewipe {

inline constexpr float kGuard = 9.0f;            // the guard, along the sword's Z
inline constexpr float kTip = 85.0f;             // the tip
inline constexpr float kFirst = kGuard + 4.0f;   // the palm must be past this: not the hilt
inline constexpr float kLast = kTip - 6.0f;      // the grip stops short of the tip
inline constexpr float kMinStroke = 12.0f;       // room left toward the tip, to take hold
inline constexpr float kStroke = 30.0f;          // a whole wipe, or to kLast if that is nearer
inline constexpr float kReach = 9.0f;            // cm, the palm from the blade's line: takes it
inline constexpr float kLetGo = 16.0f;           // from its place on the blade: lets go
inline constexpr float kLetGoWiping = 45.0f;     // the same while the game's move has the arms
inline constexpr float kPalmAlong = 7.0f;        // the palm's middle from the wrist (SwordBody.h)
inline constexpr float kBack = 1.5f;             // the blade's back from its line (a guess)
inline constexpr float kPalmThick = 2.5f;        // and the palm's middle from that
inline constexpr float kStart = 0.12f;           // of the stroke: the game's move starts
inline constexpr float kLead = 0.35f;            // of the stroke: the game has all it may
inline constexpr float kStall = 0.8f;            // s with no push: it ends
inline constexpr float kStallStep = 0.02f;       // of the stroke: a push
inline constexpr float kTake = 0.12f;            // s for the hand to glide onto the blade
inline constexpr float kLeave = 0.25f;           // and off it
inline constexpr float kShareUp = 0.2f;          // s for the game's share to come in
inline constexpr float kHandBack = 0.5f;         // and for the arms to come back

// How the game's move is started.
enum class Trigger {
    None,  // no move: the anchor and the stroke only (for testing the hand)
    Stow,  // D-pad right, the game's own put-away: after a fight it starts with the flick
};

struct Config {
    bool on = false;
    Trigger trigger = Trigger::Stow;
    uint32_t followMs = 1200;  // the arms follow the game's move for at most this long
    float right = 0.85f;       // the most of the sword arm that the game's move gets
    float left = 0.0f;         // and of the left arm (0: it stays on the blade)
    bool probe = false;        // logs Jin's action and the sword 10 times a second
};

inline float Clamp01(float v) { return v > 0.0f ? (v < 1.0f ? v : 1.0f) : 0.0f; }  // NAN: 0

// blade_wipe.txt: words on any line, each optional: "none" or "stow" (the trigger),
// "follow <ms>", "right <0-1>", "left <0-1>", "probe". An empty file is the defaults.
inline Config Parse(bool exists, const std::string& text) {
    Config c;
    c.on = exists;
    size_t at = 0;
    const auto word = [&text, &at](std::string* out) {
        while (at < text.size() && std::strchr(" \t\r\n,;", text[at])) {
            ++at;
        }
        const size_t from = at;
        while (at < text.size() && !std::strchr(" \t\r\n,;", text[at])) {
            ++at;
        }
        *out = text.substr(from, at - from);
        return !out->empty();
    };
    const auto number = [&word](float* out) {
        std::string w;
        if (!word(&w)) {
            return false;
        }
        char* end = nullptr;
        const float v = std::strtof(w.c_str(), &end);
        if (end == w.c_str() || !std::isfinite(v)) {
            return false;
        }
        *out = v;
        return true;
    };
    std::string w;
    while (word(&w)) {
        float v = 0.0f;
        if (w == "none") {
            c.trigger = Trigger::None;
        } else if (w == "stow") {
            c.trigger = Trigger::Stow;
        } else if (w == "probe") {
            c.probe = true;
        } else if (w == "follow" && number(&v)) {
            c.followMs = static_cast<uint32_t>(std::fmax(200.0f, std::fmin(5000.0f, v)));
        } else if (w == "right" && number(&v)) {
            c.right = Clamp01(v);
        } else if (w == "left" && number(&v)) {
            c.left = Clamp01(v);
        }
    }
    return c;
}

inline const char* TriggerName(Trigger t) {
    return t == Trigger::Stow ? "the game's put-away (D-pad right)" : "none";
}

// The middle of a palm, from its hand (model space): kPalmAlong along the fingers.
inline void PalmOf(const nativearms::HandTarget& hand, float out[3]) {
    for (int k = 0; k < 3; ++k) {
        out[k] = hand.wrist[k] + hand.fingers[k] * kPalmAlong;
    }
}

// Where the palm's middle sits on the blade, in the sword's space: on its back, on `side`
// (+1 the sword's +Y, -1 its -Y), `slide` along it.
inline void PalmPlace(float slide, float side, float out[3]) {
    out[0] = 0.0f;
    out[1] = (side < 0.0f ? -1.0f : 1.0f) * (kBack + kPalmThick);
    out[2] = slide;
}

// The left hand pinching the blade, in the same space as `sword`: its palm on the blade's
// back (on `side`), its fingers along the blade toward the tip and curled a little over it,
// the thumb on the far flat. False for a sword that is not rigid.
inline bool Grip(const float sword[16], float slide, float side, nativearms::HandTarget* out) {
    if (!nativesword::Rigid(sword) || !std::isfinite(slide) || !std::isfinite(side)) {
        return false;
    }
    const float s = side < 0.0f ? -1.0f : 1.0f;
    float fingers[3] = {0.0f, -s * 0.3f, 0.954f};
    float palm[3] = {0.0f, -s, 0.0f};  // the way the palm faces: onto the back
    if (!nativearms::Normalize(fingers)) {
        return false;
    }
    const float along = nativearms::Dot(palm, fingers);
    for (int k = 0; k < 3; ++k) {
        palm[k] -= fingers[k] * along;
    }
    if (!nativearms::Normalize(palm)) {
        return false;
    }
    // The left hand's joint: X the fingers, Y the palm, and its thumb is -Z (BONE-MAP.md).
    float z[3], thumb[3];
    nativearms::Cross(fingers, palm, z);
    for (int k = 0; k < 3; ++k) {
        thumb[k] = -z[k];
    }
    float place[3], wrist[3];
    PalmPlace(slide, s, place);
    for (int k = 0; k < 3; ++k) {
        wrist[k] = place[k] - fingers[k] * kPalmAlong;
    }
    nativedraw::ToModel(wrist, sword, out->wrist);
    for (int k = 0; k < 3; ++k) {
        out->fingers[k] = fingers[0] * sword[k] + fingers[1] * sword[4 + k] +
                          fingers[2] * sword[8 + k];
        out->thumb[k] = thumb[0] * sword[k] + thumb[1] * sword[4 + k] + thumb[2] * sword[8 + k];
    }
    return nativearms::Normalize(out->fingers) && nativearms::Normalize(out->thumb);
}

// How much of an arm the player keeps: `control` (the climbs', rolls' and finishers') less
// the wipe's share of it.
inline float ArmControl(float control, float share) {
    return std::fmax(0.0f, std::fmin(1.0f, control)) * (1.0f - Clamp01(share));
}

enum class State { Idle, Pinched, Wiping, Done };
enum class Event { None, Took, Started, Finished, Cancelled };

inline const char* StateName(State s) {
    switch (s) {
        case State::Idle: return "idle";
        case State::Pinched: return "pinched";
        case State::Wiping: return "wiping";
        case State::Done: return "done";
    }
    return "?";
}

struct Input {
    bool allowed = false;  // drawn in the right hand, the left hand free, no game move, no standoff
    bool grip = false;     // the left grip
    float palm[3] = {NAN, NAN, NAN};  // the player's left palm, in the sword's space
    float dt = 0.0f;
};

class Wiper {
public:
    Event Update(const Input& in, const Config& config) {
        const bool pressed = in.grip && !was_;
        was_ = in.grip;
        const bool known =
            std::isfinite(in.palm[0]) && std::isfinite(in.palm[1]) && std::isfinite(in.palm[2]);
        const float dt = in.dt > 0.0f && in.dt < 0.5f ? in.dt : 0.0f;  // not NAN
        Event event = Event::None;
        why_ = nullptr;
        if (!in.allowed || !config.on) {
            if (state_ == State::Pinched || state_ == State::Wiping) {
                event = Event::Cancelled;
                why_ = !config.on ? "switched off" : "no longer allowed";
            }
            state_ = State::Idle;
        } else if (state_ == State::Idle) {
            const float line = known ? std::hypot(in.palm[0], in.palm[1]) : 1.0e9f;
            if (pressed && line <= kReach && in.palm[2] >= kFirst &&
                in.palm[2] <= kLast - kMinStroke) {
                state_ = State::Pinched;
                side_ = in.palm[1] < 0.0f ? -1.0f : 1.0f;
                start_ = slide_ = in.palm[2];
                best_ = progress_ = 0.0f;
                mark_ = 0.0f;
                still_ = 0.0f;
                elapsed_ = 0.0f;
                event = Event::Took;
            }
        } else {
            const float limit = state_ == State::Wiping ? kLetGoWiping : kLetGo;
            away_ = known ? Away(in.palm) : 1.0e9f;
            if (!in.grip || away_ > limit) {
                if (state_ != State::Done) {
                    event = Event::Cancelled;
                    why_ = !in.grip ? "let go" : "the hand left the blade";
                }
                state_ = State::Idle;
            } else if (state_ == State::Pinched) {
                slide_ = std::fmax(kFirst, std::fmin(kLast, in.palm[2]));
                start_ = std::fmin(start_, slide_);  // pulled back first: the stroke starts there
                progress_ = Progress();
                if (progress_ >= kStart) {
                    state_ = State::Wiping;
                    best_ = mark_ = progress_;
                    elapsed_ = 0.0f;
                    still_ = 0.0f;
                    event = Event::Started;
                }
            } else if (state_ == State::Wiping) {
                // Toward the tip only: the push goes through, a hand that goes back waits.
                slide_ = std::fmax(slide_, std::fmin(kLast, in.palm[2]));
                progress_ = Progress();
                best_ = std::fmax(best_, progress_);
                elapsed_ += dt;
                if (best_ - mark_ >= kStallStep) {
                    mark_ = best_;
                    still_ = 0.0f;
                } else {
                    still_ += dt;
                }
                if (best_ >= 1.0f || elapsed_ * 1000.0f >= static_cast<float>(config.followMs)) {
                    state_ = State::Done;
                    event = Event::Finished;
                    why_ = best_ >= 1.0f ? "the stroke reached its end" : "the game's move is over";
                } else if (still_ >= kStall) {
                    state_ = State::Idle;
                    event = Event::Cancelled;
                    why_ = "the hand stopped";
                }
            }
            // Done: the hand stays on the blade until it lets go, and takes nothing again
            // before that.
        }
        const bool on = state_ != State::Idle;
        weight_ = on ? std::fmin(1.0f, weight_ + dt / kTake) : std::fmax(0.0f, weight_ - dt / kLeave);
        if (in.dt > 0.5f) {
            weight_ = on ? 1.0f : 0.0f;  // a gap (menu, load): nothing glides
        }
        const float goal =
            state_ == State::Wiping ? nativedraw::SmoothStep(0.0f, kLead, best_) : 0.0f;
        share_ = goal > share_ ? std::fmin(goal, share_ + dt / kShareUp)
                               : std::fmax(goal, share_ - dt / kHandBack);
        if (in.dt > 0.5f) {
            share_ = goal;
        }
        return event;
    }

    State state() const { return state_; }
    bool holds() const { return state_ != State::Idle; }
    float slide() const { return slide_; }
    float side() const { return side_; }
    float progress() const { return best_ > progress_ ? best_ : progress_; }
    float elapsed() const { return elapsed_; }
    float away() const { return away_; }
    // How far the left hand is on the blade's grip (0 to 1), eased.
    float weight() const { return nativedraw::SmoothStep(0.0f, 1.0f, weight_); }
    // How much of the arms the game's move has, before Config::right and left (0 to 1).
    float share() const { return nativedraw::SmoothStep(0.0f, 1.0f, share_); }
    // With no game move (Trigger::None) the arms stay the player's.
    float rightShare(const Config& c) const {
        return c.trigger == Trigger::None ? 0.0f : share() * Clamp01(c.right);
    }
    float leftShare(const Config& c) const {
        return c.trigger == Trigger::None ? 0.0f : share() * Clamp01(c.left);
    }
    const char* why() const { return why_ ? why_ : ""; }

private:
    float Progress() const {
        const float stroke = std::fmax(1.0f, std::fmin(kStroke, kLast - start_));
        return Clamp01((slide_ - start_) / stroke);
    }
    float Away(const float palm[3]) const {
        float place[3];
        PalmPlace(slide_, side_, place);
        // Along the blade the hand may run ahead of its place (it is the stroke): only the
        // distance off the blade, and behind the place, counts.
        const float behind = std::fmax(0.0f, place[2] - palm[2]);
        const float ahead = std::fmax(0.0f, palm[2] - kTip);
        return std::hypot(palm[0] - place[0], palm[1] - place[1], behind + ahead);
    }

    State state_ = State::Idle;
    bool was_ = true;  // a grip already held takes nothing
    float side_ = 1.0f;
    float start_ = 0.0f;
    float slide_ = 0.0f;
    float progress_ = 0.0f;
    float best_ = 0.0f;
    float mark_ = 0.0f;
    float still_ = 0.0f;
    float elapsed_ = 0.0f;
    float away_ = 0.0f;
    float weight_ = 0.0f;
    float share_ = 0.0f;
    const char* why_ = nullptr;
};

}  // namespace tsv::bladewipe
