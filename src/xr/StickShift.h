#pragma once

#include <cmath>
#include <cstdint>

// The right stick click does three jobs. Pure logic, tested offline in
// tests/stick_shift_selftest.cpp.
//
//   tap                          R3 (sent on release)
//   hold 0.8 s                   recenter
//   hold, then push left stick   D-pad, for as long as the stick is pushed
//
// Touch controllers have no D-pad, and the game needs one.
namespace tsv::xr {

enum class Dpad { None, Up, Down, Left, Right };

// What a right stick click turned out to be, said once as it is let go (the intent layer's log,
// xr/Intents.h: every click is accounted for, 2026-12-15).
enum class ClickEnd { None, Tap, Recenter, Dpad };

inline const char* ClickEndName(ClickEnd e) {
    switch (e) {
        case ClickEnd::Tap: return "a tap";
        case ClickEnd::Recenter: return "a hold: the recenter";
        case ClickEnd::Dpad: return "a hold with the left stick: the D-pad";
        case ClickEnd::None: return "nothing";
    }
    return "?";
}

class StickShift {
public:
    struct Output {
        bool r3 = false;
        bool recenter = false;   // true for one update
        bool blockMove = false;  // the left stick must not move Jin
        Dpad dpad = Dpad::None;
        ClickEnd ended = ClickEnd::None;  // the click let go this update: what it was
        uint64_t heldMs = 0;              // with `ended`: how long it was held
    };

    Output Update(bool click, float x, float y, uint64_t nowMs) {
        Output out;
        const float size = std::hypot(x, y);
        const bool centred = !(size > kCentre);
        if (click && !clicked_) {
            start_ = nowMs;
            armed_ = false;
            shifted_ = false;
            recentered_ = false;
        }
        if (click) {
            // Only a push that starts after the click counts, so a tap while
            // walking cannot become a D-pad press.
            armed_ = armed_ || centred;
            if (direction_ != Dpad::None && size < kRelease) {
                direction_ = Dpad::None;
            }
            if (armed_ && !recentered_ && direction_ == Dpad::None && size > kPress) {
                direction_ = std::fabs(x) > std::fabs(y) ? (x > 0.0f ? Dpad::Right : Dpad::Left)
                                                         : (y > 0.0f ? Dpad::Up : Dpad::Down);
                shifted_ = true;
            }
            if (!shifted_ && !recentered_ && nowMs - start_ >= kHoldMs) {
                recentered_ = true;
                out.recenter = true;
            }
            block_ = (armed_ && !recentered_ && !centred) || (block_ && !centred);
        } else {
            if (clicked_ && !shifted_ && !recentered_) {
                r3Until_ = nowMs + kTapMs;
            }
            if (clicked_) {
                out.ended = shifted_ ? ClickEnd::Dpad : recentered_ ? ClickEnd::Recenter : ClickEnd::Tap;
                out.heldMs = nowMs - start_;
            }
            direction_ = Dpad::None;
            block_ = block_ && !centred;  // no step after letting go
        }
        clicked_ = click;
        out.r3 = nowMs < r3Until_;
        out.dpad = direction_;
        out.blockMove = block_;
        return out;
    }

    // Never a snap turn while a D-pad is held (never stuck, the owner 2026-12-04): the right
    // stick then is the game's, for its sheathe gesture (D-pad right held, the right stick
    // pushed right: input::SheatheGesture). Snap turn used to eat it.
    static bool StickToGame(const Output& out) { return out.dpad != Dpad::None; }

private:
    static constexpr float kCentre = 0.25f;
    static constexpr float kPress = 0.6f;
    static constexpr float kRelease = 0.4f;
    static constexpr uint64_t kHoldMs = 800;
    static constexpr uint64_t kTapMs = 100;  // long enough for the game to see it

    bool clicked_ = false;
    bool armed_ = false;
    bool shifted_ = false;
    bool recentered_ = false;
    bool block_ = false;
    Dpad direction_ = Dpad::None;
    uint64_t start_ = 0;
    uint64_t r3Until_ = 0;
};

}  // namespace tsv::xr
