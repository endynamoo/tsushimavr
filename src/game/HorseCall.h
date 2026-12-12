#pragma once

// The horse call: a thumb on either controller's thumb rest (on a controller without one: the
// thumb resting on the stick, ThumbSense.h), with that hand close to the mouth, as a whistle
// (the owner, 2026-12-02). No game or XR code here, so it is tested on its own (tests/horse_call_selftest.cpp); HeadTracking.cpp feeds it and presses the button.
//
// horse_call.txt (optional): "<mouth cm> <button 0 D-pad up / 1 down / 2 left / 3 right>".
// On without the file; a mouth distance of 0 turns it off. Which D-pad button the game uses
// for its call: D-pad left (bout 27, the owner). Only at the mouth, and never while a grip
// is held (the owner, after bout 32: calls at the 15 cm edge came in fights, sword in hand;
// the meant ones were 8 to 9 cm).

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

struct Config {
    bool on = true;
    float mouth = 10.0f;  // cm from the mouth to the hand (the controller), at most
    Button button = Button::Left;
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
};

class Caller {
public:
    // True on the update a call starts: a thumb on the rest with that hand at the mouth,
    // newly so (the thumb put down there, or the hand brought there with it down).
    bool Update(const Config& config, const Hand hands[2], uint64_t now) {
        bool start = false;
        const bool gripped = hands[0].grip || hands[1].grip;
        for (int side = 0; side < 2; ++side) {
            const bool whistle = config.on && !gripped && hands[side].rest && hands[side].mouth >= 0.0f &&
                                 hands[side].mouth <= config.mouth;
            if (whistle && !was_[side] && (last_ == 0 || now - last_ >= kAgainMs)) {
                start = true;
                side_ = side;
            }
            was_[side] = whistle;
        }
        if (start) {
            last_ = now;
        }
        return start;
    }
    // Whether the button is down now.
    bool Pressed(uint64_t now) const { return last_ != 0 && now - last_ < kPressMs; }
    int side() const { return side_; }

private:
    bool was_[2] = {};
    uint64_t last_ = 0;
    int side_ = 0;
};

}  // namespace tsv::horsecall
