#pragma once

// The horse call: a thumb on either controller's thumb rest (on a controller without one: the
// thumb resting on the stick, ThumbSense.h), with that hand close to the mouth, as a whistle
// (the owner, 2026-12-02). No game or XR code here, so it is tested on its own (tests/horse_call_selftest.cpp); HeadTracking.cpp feeds it and presses the button.
//
// horse_call.txt (optional): "<mouth cm> <button 0 D-pad up / 1 down / 2 left / 3 right>".
// On without the file; a mouth distance of 0 turns it off. Which D-pad button the game uses
// for its call: D-pad left (bout 27, the owner). Only at the mouth, and never while a grip
// is held (the owner, after bout 32: calls at the 15 cm edge came in fights, sword in hand;
// the meant ones were 8 to 9 cm). Since 2026-12-18 (docs/GESTURES.md) the whistle is held kDwellMs,
// never with that hand closed into a fist, and never while the gesture guard (GestureGuard.h)
// holds it off: the jutsu clap's tipped hands at the mouth called the horse (bouts 380, 382).

#include <cmath>
#include <cstdint>

namespace tsv::horsecall {

enum class Button : uint8_t { Up, Down, Left, Right };

inline const char* ButtonName(Button b) {
    switch (b) {
        case Button::Up: return "D-pad up";
        case Button::Down: return "D-pad down";
        case Button::Left: return "D-pad left";
        case Button::Right: return "D-pad right";
    }
    return "?";
}

// The whistle held this long before the call (2026-12-18, docs/GESTURES.md): a hand that only
// passes the mouth, or a jutsu clap tipped up toward it, is not a call. The gesture guard
// (GestureGuard.h) has that time to see a stance begin.
inline constexpr uint64_t kDwellMs = 100;

struct Config {
    bool on = true;
    float mouth = 10.0f;  // cm from the mouth to the hand (the controller), at most
    Button button = Button::Left;
    uint64_t dwellMs = kDwellMs;  // the whistle held this long first (0: at once, as before 12-18)
};

inline Config Parse(const float* numbers, int count) {
    Config c;
    if (count > 0 && std::isfinite(numbers[0])) {
        if (numbers[0] <= 0.0f) {
            c.on = false;
        } else if (numbers[0] >= 5.0f && numbers[0] <= 40.0f) {
            c.mouth = numbers[0];
        }
    }
    if (count > 1 && numbers[1] >= 0.0f && numbers[1] <= 3.0f) {
        c.button = static_cast<Button>(static_cast<int>(numbers[1]));
    }
    return c;
}

inline constexpr uint64_t kPressMs = 150;   // the button held this long
inline constexpr uint64_t kAgainMs = 1500;  // no new call sooner

struct Hand {
    bool rest = false;     // the thumb down: on its thumb rest, or on the stick where there is
                           // none (ThumbSense.h)
    float mouth = -1.0f;   // cm from the mouth, -1 not known
    bool grip = false;     // its grip is held
    bool fist = false;     // its grip AND trigger closed on the controller (the player's own, before
                           // the fist gate and the seals keep them from the game): a seal's fist or
                           // a chamber, never a whistle (2026-12-18)
};

class Caller {
public:
    // True on the update a call starts: a thumb on the rest with that hand at the mouth (and no
    // grip held, the hand no fist), held there `dwellMs`. Once per pose: the thumb lifted or the
    // hand taken away before the next. `heldOff`: the gesture guard holds the call off now (a
    // jutsu stance; GestureGuard.h): a whistle counting or made while it does is dropped until its
    // pose ends, so the call never comes late when the stance ends.
    bool Update(const Config& config, const Hand hands[2], uint64_t now, bool heldOff = false) {
        bool start = false;
        const bool gripped = hands[0].grip || hands[1].grip;
        whistling_ = 0;
        refused_ = false;
        for (int side = 0; side < 2; ++side) {
            const Hand& h = hands[side];
            const bool whistle = config.on && !gripped && !h.fist && h.rest && h.mouth >= 0.0f &&
                                 h.mouth <= config.mouth;
            if (!whistle) {
                counting_[side] = spent_[side] = blocked_[side] = false;
                continue;
            }
            if (spent_[side]) {
                whistling_ |= static_cast<uint8_t>(1u << side);  // called, still held there
                continue;
            }
            if (blocked_[side]) continue;
            if (heldOff) {
                blocked_[side] = true;
                counting_[side] = false;
                refused_ = true;
                continue;
            }
            if (!counting_[side]) {
                counting_[side] = true;
                since_[side] = now;
            }
            whistling_ |= static_cast<uint8_t>(1u << side);
            if (now >= since_[side] && now - since_[side] < config.dwellMs) continue;
            spent_[side] = true;  // this pose is done: a call now, or none (too soon after the last)
            if (last_ == 0 || now - last_ >= kAgainMs) {
                start = true;
                side_ = side;
            }
        }
        if (start) {
            last_ = now;
        }
        return start;
    }
    // Whether the button is down now.
    bool Pressed(uint64_t now) const { return last_ != 0 && now - last_ < kPressMs; }
    int side() const { return side_; }
    // The hands whose whistle counts, or was called and is still held (bit 0 left, bit 1 right).
    uint8_t whistling() const { return whistling_; }
    // A whistle was dropped by `heldOff` on this update.
    bool refused() const { return refused_; }

private:
    bool counting_[2] = {};
    bool spent_[2] = {};
    bool blocked_[2] = {};
    uint64_t since_[2] = {};
    uint8_t whistling_ = 0;
    bool refused_ = false;
    uint64_t last_ = 0;
    int side_ = 0;
};

}  // namespace tsv::horsecall
