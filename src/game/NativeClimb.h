#pragma once

#include <cmath>

// Decides when Jin is climbing, so that the game can have his whole body. Pure logic,
// tested in tests/native_climb_selftest.cpp.
//
// Nothing found in Jin's data says "climbing". But he reaches up for a hold, and does
// not when he jumps. Measured on 2026-11-29 in the game's own pose, over 11 stretches
// off the ground: in the 4 that rose to a hold, a hand came 27 to 34 cm above his head.
// In the other 7, it stayed at least 4 cm below.
namespace tsv::nativeclimb {

inline constexpr float kReach = 12.0f;  // hand above head, cm: between -4 and 27

class ClimbGate {
public:
    bool climbing() const { return climbing_; }
    // How much of his body the player has: 1 normally, 0 while climbing.
    float control() const { return control_; }

    // `reach` is the higher hand's height above the head in the game's own pose.
    // `airborne` is off the ground. Anything that cannot be read is not climbing.
    void Update(bool airborne, float reach, bool riding, float dt) {
        if (riding || !(dt > 0.0f) || dt > 0.5f) {
            if (riding || dt > 0.5f) {  // after a gap (menu, load) it starts again
                climbing_ = false;
                grounded_ = 0.0f;
                control_ = 1.0f;
            }
            return;
        }
        if (airborne && reach > kReach) {
            climbing_ = true;
        }
        // He pulls himself up with his hands below his head, and can touch the ground
        // for a moment between holds. So only time on the ground ends it.
        grounded_ = airborne ? 0.0f : grounded_ + dt;
        if (grounded_ >= kLanded) {
            climbing_ = false;
        }
        control_ += ((climbing_ ? 0.0f : 1.0f) - control_) *
                    (1.0f - std::exp(-dt / (climbing_ ? kLetGo : kTakeBack)));
        if (climbing_ && control_ < 0.005f) {
            control_ = 0.0f;
        } else if (!climbing_ && control_ > 0.995f) {
            control_ = 1.0f;
        }
    }

private:
    static constexpr float kLanded = 0.4f;     // seconds
    static constexpr float kLetGo = 0.06f;     // quick: the hand is at the hold already
    static constexpr float kTakeBack = 0.15f;

    bool climbing_ = false;
    float grounded_ = 0.0f;
    float control_ = 1.0f;
};

// Decides when Jin is rolling, so that the game can animate his arms. A roll needs a
// recent dodge press, speed and low hips together. Crouching and hard landings lack at
// least one. Recorded on 2026-11-29: hips 24 to 34 cm up at about 700 cm/s in rolls,
// and about 70 cm or more crouched on foot.
class RollGate {
public:
    bool rolling() const { return rolling_; }
    float control() const { return control_; }  // as for ClimbGate

    // Riding and gaps reset it at once. A climb must not: it has only begun to take the
    // arms, so they would snap to the player for a moment. Use the lower control.
    void Update(bool dodged, float hips, float speed, bool riding, float dt) {
        if (riding || !(dt > 0.0f) || dt > 0.5f) {
            if (riding || dt > 0.5f) {
                rolling_ = false;
                time_ = 0.0f;
                control_ = 1.0f;
            }
            return;
        }
        if (!rolling_ && dodged && hips < kLow && speed > kFast) {
            rolling_ = true;
            time_ = 0.0f;
        }
        if (rolling_) {
            time_ += dt;
            // Written so that a bad reading ends it. The time limit is a safety net.
            if (!(hips < kUp) || time_ > kLongest) {
                rolling_ = false;
            }
        }
        control_ += ((rolling_ ? 0.0f : 1.0f) - control_) *
                    (1.0f - std::exp(-dt / (rolling_ ? 0.05f : 0.12f)));
        if (rolling_ && control_ < 0.005f) {
            control_ = 0.0f;
        } else if (!rolling_ && control_ > 0.995f) {
            control_ = 1.0f;
        }
    }

private:
    static constexpr float kLow = 60.0f;   // cm
    static constexpr float kUp = 70.0f;
    static constexpr float kFast = 200.0f;  // cm per second
    static constexpr float kLongest = 1.5f;

    bool rolling_ = false;
    float time_ = 0.0f;
    float control_ = 1.0f;
};

}  // namespace tsv::nativeclimb
