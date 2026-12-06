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
    // With the smooth ease (the game's moves play freely) the player keeps none of it:
    // its animation looked better each time it had more of him (bouts 67 to 69).
    float turn() const { return smooth_ ? control_ : control_ + (1.0f - control_) * kKeepTurn; }

    // `scripted` is the game's sign that a finisher runs. A gap (menu, load) or riding ends
    // it at once; so does kLongest, as a safety net.
    void Update(bool scripted, bool riding, float dt) {
        if (riding || !(dt > 0.0f) || dt > 0.5f) {
            if (riding || dt > 0.5f) {
                finishing_ = false;
                time_ = 0.0f;
                control_ = 1.0f;
                share_ = 0.0f;
                holdLeft_ = 0.0f;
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
                holdLeft_ = time_ > kLongest ? 0.0f : hold_;
            }
        } else if (!scripted) {
            time_ = 0.0f;  // the next one may start; one that ran too long may not again
        }
        if (smooth_) {
            // An ease both ways (smoothstep): no jump as it starts, none as it arrives. After a
            // move with a hold (SetEase: Mushin's strikes), the game keeps all it had a while.
            const float letGo = letGo_ > 0.0f ? letGo_ : quick_ ? kPairLetGoTime : kLetGoTime;
            const float back = quickBack_ ? kBreakOutTakeBackTime
                               : back_ > 0.0f ? back_
                                              : kTakeBackTime;
            if (!finishing_ && holdLeft_ > 0.0f && !quickBack_) {
                holdLeft_ = std::fmax(0.0f, holdLeft_ - dt);
            } else {
                holdLeft_ = finishing_ ? holdLeft_ : 0.0f;
                share_ = finishing_ ? std::fmin(1.0f, share_ + dt / letGo)
                                    : std::fmax(0.0f, share_ - dt / back);
            }
            control_ = 1.0f - share_ * share_ * (3.0f - 2.0f * share_);
            return;
        }
        control_ += ((finishing_ ? 0.0f : 1.0f) - control_) *
                    (1.0f - std::exp(-dt / (finishing_ ? kLetGo : kTakeBack)));
        if (finishing_ && control_ < 0.005f) {
            control_ = 0.0f;
        } else if (!finishing_ && control_ > 0.995f) {
            control_ = 1.0f;
        }
    }

    // finishers.txt without finisher_old_feel.txt: the smooth ease (kLetGoTime, kTakeBackTime).
    void SetSmooth(bool on) { smooth_ = on; }
    // A paired reaction of ours has his body (CombatArbiter.h Owner::Pair): its pull is short
    // (at most 0.8 s), so with the smooth ease the game gets his body in kPairLetGoTime, faster
    // than for a finisher (the owner, bout 92: "at least the same rate as finishers if not
    // more"). The take-back is the same.
    void SetQuickLetGo(bool on) { quick_ = on; }
    // The player broke out of a pair of ours with a new swing (CombatArbiter.h): his arms come
    // back in kBreakOutTakeBackTime, so that swing is his, not eaten by a 0.9 s glide.
    void SetQuickTakeBack(bool on) { quickBack_ = on; }
    // The ease for the move that has him now (with the smooth ease): taken in `letGo` s, kept
    // `hold` s after it ends, given back over `back` s. 0 for any of them: the usual
    // (kLetGoTime or kPairLetGoTime, none, kTakeBackTime). Mushin's strikes (Mushin.h Arms).
    void SetEase(float letGo, float hold, float back) {
        letGo_ = std::isfinite(letGo) && letGo > 0.0f ? letGo : 0.0f;
        hold_ = std::isfinite(hold) && hold > 0.0f ? hold : 0.0f;
        back_ = std::isfinite(back) && back > 0.0f ? back : 0.0f;
    }
    float share() const { return share_; }      // the game's, before the smoothstep
    bool holding() const { return holdLeft_ > 0.0f; }

    static constexpr float kLongest = 8.0f;   // seconds
    // Eased both ways, as an execution: into the game's move quickly but not at once, and back
    // to the player's hands more slowly, so they glide there.
    static constexpr float kLetGo = 0.15f;
    static constexpr float kTakeBack = 0.35f;
    static constexpr float kKeepTurn = 0.1f;  // the game's move, nearly all of it (was 0.5, then 0.3)
    // The smooth ease (bout 65, 2026-12-03: "give the animation more control so more
    // animations play more smoothly"): all of his body is the game's by the time its move
    // lands (250 ms after X), and the player's hands come back over a longer glide.
    static constexpr float kLetGoTime = 0.25f;
    // Bouts 67 to 69: back later and more gently (was 0.6 s).
    static constexpr float kTakeBackTime = 1.3f;  // bout 215: "give animation more control" (was 0.9)
    // A pair of ours (SetQuickLetGo), and the player's break-out of one (SetQuickTakeBack).
    static constexpr float kPairLetGoTime = 0.1f;  // bout 215: the strike is the game's sooner (was 0.15)
    static constexpr float kBreakOutTakeBackTime = 0.2f;

private:
    bool finishing_ = false;
    float time_ = 0.0f;
    float control_ = 1.0f;
    float share_ = 0.0f;  // the game's share before the ease, with smooth_
    bool smooth_ = false;
    bool quick_ = false;
    bool quickBack_ = false;
    float letGo_ = 0.0f;
    float hold_ = 0.0f;
    float back_ = 0.0f;
    float holdLeft_ = 0.0f;
};

}  // namespace tsv::nativefinisher
