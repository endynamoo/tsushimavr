#pragma once

// Mushin and the hand on the hilt (the owner, 2026-12-07; docs/MUSHIN.md "Footing and the
// hilt"). No game or Windows code here, so it can be tested on its own
// (tests/mushin_hilt_selftest.cpp).
//
// "If I put my hand on the sword while I'm running, because I don't want to release and trigger
// the dive attack, it auto unsheaths the katana, which it shouldn't do. It should let me hold it
// for as long as I want." Two causes (build/housekeeping/captures/MUSHIN-GRIP-RESEARCH-2026-12-07.md):
// NativeDraw.h's one-second escape drew a sword both hands only rested on (now opt-in:
// mushin.txt "hilt escape"), and the draw-cut read the wrist's speed in the world, where Jin's
// running counts (594 cm/s at 12:13:26 in bout 226, the hand still). The draw-cut now reads the
// hand's speed against his body (BodyHandSpeed), and a hand resting on the hilt is only logged
// (HiltRest).

#include <cmath>
#include <cstdint>

namespace tsv::mushinhilt {

// The draw-cut's speed (Mushin.h kStrikeHand): the wrist's against Jin's root, both in the world
// and filtered alike (NativeDrop.h HandSpeed: 0.04 s), so his travel, a dash or a pull cancel
// out. Both forget together on a gap (an untracked hand, a pause).
inline constexpr float kSpeedWindow = 0.04f;  // s

class BodyHandSpeed {
public:
    void Add(const float hand[3], const float body[3], float dt) {
        bool ok = dt > 0.0f && dt <= 0.1f;
        for (int i = 0; i < 3 && ok; ++i) {
            ok = std::isfinite(hand[i]) && std::isfinite(body[i]);
        }
        if (!ok) {
            *this = BodyHandSpeed();
            return;
        }
        float rel[3];
        for (int i = 0; i < 3; ++i) rel[i] = hand[i] - body[i];
        if (!known_) {
            for (int i = 0; i < 3; ++i) last_[i] = rel[i];
            known_ = true;
            return;
        }
        const float share = 1.0f - std::exp(-dt / kSpeedWindow);
        for (int i = 0; i < 3; ++i) {
            velocity_[i] += ((rel[i] - last_[i]) / dt - velocity_[i]) * share;
            last_[i] = rel[i];
        }
    }
    bool known() const { return known_; }
    float speed() const {
        return std::sqrt(velocity_[0] * velocity_[0] + velocity_[1] * velocity_[1] +
                         velocity_[2] * velocity_[2]);
    }

private:
    bool known_ = false;
    float last_[3] = {};
    float velocity_[3] = {};
};

// --- A hand resting on the hilt -----------------------------------------------------------------

inline constexpr uint64_t kRestFromMs = 1000;    // held this long: the old escape drew here
inline constexpr uint64_t kRestEveryMs = 5000;  // while held, said again this often

struct RestSaid {
    bool say = false;
    bool letGo = false;     // the hand let go (else still held)
    uint64_t heldMs = 0;
    float most = 0.0f;      // the hand's fastest against his body meanwhile, cm/s
};

// The right hand on the hilt of a sword in its scabbard: said once it has been there
// kRestFromMs, every kRestEveryMs after, and as it lets go; never when it became a draw.
class HiltRest {
public:
    // `onHilt`: the right hand holds the hilt and the sword is in the scabbard; `drawing`: a draw
    // has begun (that ends the rest without a word: the draw says itself); `speed` against his
    // body (cm/s; not finite or over 1e8: not known).
    RestSaid Update(bool onHilt, bool drawing, float speed, uint64_t now) {
        RestSaid r;
        if (onHilt && !drawing) {
            if (!holding_) {
                holding_ = true;
                since_ = now;
                said_ = 0;
                most_ = 0.0f;
            }
            if (std::isfinite(speed) && speed < 1.0e8f && speed > most_) most_ = speed;
            const uint64_t held = now - since_;
            if (held >= kRestFromMs && (said_ == 0 || now - said_ >= kRestEveryMs)) {
                said_ = now;
                r.say = true;
                r.heldMs = held;
                r.most = most_;
            }
            return r;
        }
        if (holding_ && !drawing && now - since_ >= kRestFromMs) {
            r.say = true;
            r.letGo = true;
            r.heldMs = now - since_;
            r.most = most_;
        }
        holding_ = false;
        return r;
    }

private:
    bool holding_ = false;
    uint64_t since_ = 0;
    uint64_t said_ = 0;
    float most_ = 0.0f;
};

}  // namespace tsv::mushinhilt
