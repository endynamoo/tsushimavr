#pragma once

#include <cmath>

// Decides when Jin is climbing, so that the game can have his whole body. Pure logic,
// tested in tests/native_climb_selftest.cpp.
//
// Nothing found in Jin's data says "climbing" a ledge. But he reaches up for a hold,
// and does not when he jumps. Measured on 2026-11-29 in the game's own pose, over 11 stretches
// off the ground: in the 4 that rose to a hold, a hand came 27 to 34 cm above his head.
// In the other 7, it stayed at least 4 cm below.
//
// Thatched roofs are different: he stays "on the ground" with his hands low, and the
// game keeps him facing the roof. They have a field (pawn+0x6C0). On 2026-11-29 it was
// 1 in all 95 samples on thatch and 0 in all 300 upright ones elsewhere, and 0 in 97
// off-ground samples of jumps and ledge climbs. Other surfaces may set it too.
namespace tsv::nativeclimb {

inline constexpr float kReach = 12.0f;  // hand above head, cm: between -4 and 27

class ClimbGate {
public:
    bool climbing() const { return climbing_ || surface_; }
    // How much of his body the player has: 1 normally, 0 while climbing.
    float control() const { return control_; }

    // `reach` is the higher hand's height above the head in the game's own pose.
    // `airborne` is off the ground, and `surface` is on thatch. Anything that cannot be
    // read is not climbing. Leaving thatch ends it at once, so he is the player's again
    // in a hop off it.
    void Update(bool airborne, float reach, bool surface, bool riding, float dt) {
        if (riding || !(dt > 0.0f) || dt > 0.5f) {
            if (riding || dt > 0.5f) {  // after a gap (menu, load) it starts again
                climbing_ = false;
                surface_ = false;
                grounded_ = 0.0f;
                control_ = 1.0f;
            }
            return;
        }
        surface_ = surface;
        if (surface) {
            climbing_ = false;  // a grab that ended on thatch is over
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
        control_ += ((climbing() ? 0.0f : 1.0f) - control_) *
                    (1.0f - std::exp(-dt / (climbing() ? kLetGo : kTakeBack)));
        if (climbing() && control_ < 0.005f) {
            control_ = 0.0f;
        } else if (!climbing() && control_ > 0.995f) {
            control_ = 1.0f;
        }
    }

private:
    static constexpr float kLanded = 0.4f;     // seconds
    static constexpr float kLetGo = 0.06f;     // quick: the hand is at the hold already
    static constexpr float kTakeBack = 0.15f;

    bool climbing_ = false;
    bool surface_ = false;
    float grounded_ = 0.0f;
    float control_ = 1.0f;
};

// Where he is hidden, and from how far away the view is from the way his body faces (in
// radians). The gap between the limits stops flicker.
struct HideLimits {
    float hide, show;
};
// On thatch he faces the roof, so a player who looks down behind him looks out through
// his body (about 180 degrees away in many of the readings on 2026-11-29). 90 and 75.
inline constexpr HideLimits kThatchLimits = {1.57079633f, 1.30899694f};
// On the horse, the view does not turn with it, so a loop can leave him facing away.
// The player has his hands there, and they go too, so it takes longer: 120 and 105.
inline constexpr HideLimits kSaddleLimits = {2.09439510f, 1.83259571f};

// Decides when to hide Jin's body, because the player would look back through it.
class HideGate {
public:
    // `limits` is null where he is never hidden. `away` is the angle between the view
    // and the way his body faces, in radians.
    bool Update(const HideLimits* limits, float away) {
        const float size = std::fabs(std::remainder(away, 6.28318531f));
        if (limits != last_) {
            hidden_ = false;  // each place starts with him shown
            last_ = limits;
        }
        // Written so that an angle that cannot be read shows him.
        hidden_ = limits && size > (hidden_ ? limits->show : limits->hide);
        return hidden_;
    }

private:
    const HideLimits* last_ = nullptr;
    bool hidden_ = false;
};

// On a roof this low (cm above the last ground), B is tried instead of A: A jumps 50 to
// 100 cm up, as much as the whole drop. What B does on thatch has not been measured.
inline constexpr float kSmallDrop = 150.0f;

// Decides when to press a button for the player, so that Jin hops off thatch instead of
// climbing down it. In the recording, A on thatch hopped him off 3 times out of 3: up
// 50 to 100 cm, and down to 139 to 277 cm below. It only does so near the last ground
// he stood on and at most 3 m above it (see kSmallDrop for the button). That cannot see what is below him: it assumes
// the ground is about as high there as where he got on.
class HopGate {
public:
    // `pushing` is the left stick. `height` is above the last ground he stood on, and
    // `away` is how far that is, sideways (cm). Returns true once for each time on thatch.
    bool Update(bool surface, bool pushing, float fall, float height, float away, float dt) {
        if (!(dt > 0.0f) || dt > 0.5f) {
            if (dt > 0.5f) {  // after a gap (menu, load), not until he gets on again
                used_ = true;
                descending_ = 0.0f;
            }
            return false;
        }
        wait_ = std::fmax(0.0f, wait_ - dt);
        if (!surface) {
            on_ = 0.0f;
            descending_ = 0.0f;
            off_ += dt;
            if (off_ >= kOff) {
                used_ = false;
            }
            return false;
        }
        off_ = 0.0f;
        on_ += dt;
        descending_ = pushing && fall > kFalling ? descending_ + dt : 0.0f;
        // Written so that a height or distance that cannot be read is not safe.
        const bool safe = height >= 0.0f && height <= kSafe && away >= 0.0f && away <= kNear;
        if (used_ || wait_ > 0.0f || on_ < kSettled || descending_ < kSure || !safe) {
            return false;
        }
        used_ = true;
        wait_ = kWait;
        return true;
    }

private:
    static constexpr float kSafe = 300.0f;   // cm
    static constexpr float kNear = 400.0f;
    static constexpr float kFalling = 50.0f;  // cm per second; about 110 in the recording
    static constexpr float kSettled = 0.5f;   // seconds: not while getting on
    static constexpr float kSure = 0.1f;
    static constexpr float kOff = 0.3f;
    static constexpr float kWait = 1.5f;

    bool used_ = false;
    float on_ = 0.0f;
    float off_ = 0.0f;
    float descending_ = 0.0f;
    float wait_ = 0.0f;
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
