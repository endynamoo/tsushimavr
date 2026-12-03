#pragma once

#include <cmath>

// Finishers: the game's own killing moves (after a guard break, a stagger, or in a
// standoff). The game moves Jin's whole body then, so the player's arms let go of it and
// take it back after, as in a climb (NativeClimb.h). The view stays in his head, in 3D.
// Pure logic, tested in tests/native_climb_selftest.cpp.
//
// What says "a finisher" in the game's data is not known yet: record_states.txt records Jin
// and the last enemy he fought 20 times a second (HitLog.h), to find it. Until then nothing
// starts one, and the gate changes nothing.
namespace tsv::nativefinisher {

class FinisherGate {
public:
    bool finishing() const { return finishing_; }
    // How much of his body the player has: 1 normally, 0 in a finisher.
    float control() const { return control_; }
    // How much of the turn of his hands, and so of the blade, the player keeps: in a
    // finisher kKeepTurn of it, blended with the game's move (the player asked for it to
    // feel his, 2026-12-02), and all of it otherwise.
    float turn() const { return control_ + (1.0f - control_) * kKeepTurn; }

    // `scripted` is the game's sign that a finisher runs. A gap (menu, load) or riding ends
    // it at once; so does kLongest, as a safety net.
    void Update(bool scripted, bool riding, float dt) {
        if (riding || !(dt > 0.0f) || dt > 0.5f) {
            if (riding || dt > 0.5f) {
                finishing_ = false;
                time_ = 0.0f;
                control_ = 1.0f;
            }
            return;
        }
        if (scripted && !finishing_ && time_ == 0.0f) {
            finishing_ = true;
        }
        if (finishing_) {
            time_ += dt;
            if (!scripted || time_ > kLongest) {
                finishing_ = false;
            }
        } else if (!scripted) {
            time_ = 0.0f;  // the next one may start; one that ran too long may not again
        }
        control_ += ((finishing_ ? 0.0f : 1.0f) - control_) *
                    (1.0f - std::exp(-dt / (finishing_ ? kLetGo : kTakeBack)));
        if (finishing_ && control_ < 0.005f) {
            control_ = 0.0f;
        } else if (!finishing_ && control_ > 0.995f) {
            control_ = 1.0f;
        }
    }

    static constexpr float kLongest = 8.0f;   // seconds
    // Eased both ways, as an execution: into the game's move quickly but not at once, and back
    // to the player's hands more slowly, so they glide there.
    static constexpr float kLetGo = 0.15f;
    static constexpr float kTakeBack = 0.35f;
    static constexpr float kKeepTurn = 0.1f;  // the game's move, nearly all of it (was 0.5, then 0.3)

private:
    bool finishing_ = false;
    float time_ = 0.0f;
    float control_ = 1.0f;
};

}  // namespace tsv::nativefinisher
