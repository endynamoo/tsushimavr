#pragma once

// VR archery with the game's own bow (vr_bow.txt). No game or OpenXR code here, so it is
// tested on its own (tests/vr_bow_selftest.cpp).
//
// The left hand holds the bow, the right hand draws. The player raises the bow with the
// left trigger, which is the game's LT (aim) as before. Then:
//
//   nock   press the right trigger with the right hand near the left one (20 cm)
//   draw   pull back: past 28 cm the mod holds RT, which is the game's draw
//   full   at 60 cm, a click in both hands
//   loose  let go of the right trigger: the mod lets go of RT, and the game shoots. RT is
//          held for at least 0.18 s, so a quick shot still reaches the game as a draw
//
// A press of the right trigger far from the bow does nothing until it is let go, so a stray
// press cannot shoot.
//
// Aiming is the way VR mods aim weapons in flat games (UEVR's "Two Handed" aim method, and
// the Cyberpunk 2077 VR port's muzzle ray): the line from the drawing hand through the bow
// hand is the arrow, whatever the head does. The aim looks through a point on that line,
// `aimDistance` ahead of the bow (UEVR re-aims its controller ray from the camera the same
// way). Bout 17 (2026-12-02) showed two things: the game's arrows go to its crosshair, the
// middle of the view the mod gives it, and its camera (turned with the right stick, in a
// closed loop) turns Jin's upper body but not the arrows. So the view's pose is turned onto
// the line between images, where only the game's update sees it (see Config's modes). The
// VR view does not follow the game camera unless the player turns with the stick
// (ViewHeading), so neither moves anything that the player sees.
//
// Game space: centimetres, Z up, headings counter-clockwise about +Z from +X (CameraMath.h).

#include <cmath>
#include <cstdint>

#include "game/CameraMath.h"

namespace tsv::vrbow {

inline constexpr float kDegree = 0.0174532925f;

// How the aim reaches the game (vr_bow.txt's first number).
//   0  none: only the draw and the logs
//   1  the right stick turns the game's camera (the first build; bout 17 showed that the
//      game's arrows do not follow it, but Jin's upper body does)
//   2  both: the stick for his body, and the view's pose for the arrow (the default)
//   3  only the view's pose
// "The view's pose": the arrows follow the game's crosshair, the middle of the view that
// the mod gives the game (bout 17). So between images, after the image is shown and before
// the game's next update, the view is turned onto the arrow's line; the next View::SetPose
// puts the head's pose back before anything is drawn (AimView in CameraProbe.cpp).
struct Config {
    bool on = false;
    int mode = 2;
    bool steer = true;            // turn the game camera to the bow's line (modes 1 and 2)
    bool aimView = true;          // turn the view between images (modes 2 and 3)
    float aimDistance = 2000.0f;  // cm ahead of the bow that the aim looks through
    float fullStick = 12.0f;      // degrees off for a full push of the stick
    bool invertPitch = false;     // the game's "invert Y"
    bool bowFollow = false;       // probe: move the bow's object to joint 639 (5th number)
    // Metres between the hands.
    float nockRadius = 0.20f;
    float drawStart = 0.28f;
    float fullDraw = 0.60f;
    uint32_t minHoldMs = 180;
};

// vr_bow.txt: "<mode 0-3> <aim distance m> <full stick degrees> <invert pitch 0/1>
// <bow follow 0/1>", all optional. Out-of-range numbers keep the default.
inline Config Parse(bool exists, const float* numbers, int count) {
    Config config;
    config.on = exists;
    if (count > 0 && numbers[0] >= 0.0f && numbers[0] <= 3.0f) {
        config.mode = static_cast<int>(numbers[0]);
    }
    config.steer = config.mode == 1 || config.mode == 2;
    config.aimView = config.mode >= 2;
    if (count > 1 && numbers[1] >= 2.0f && numbers[1] <= 200.0f) {
        config.aimDistance = numbers[1] * 100.0f;
    }
    if (count > 2 && numbers[2] >= 2.0f && numbers[2] <= 90.0f) {
        config.fullStick = numbers[2];
    }
    if (count > 3) {
        config.invertPitch = numbers[3] != 0.0f;
    }
    if (count > 4) {
        config.bowFollow = numbers[4] != 0.0f;
    }
    return config;
}

// ---------------------------------------------------------------------------------------
// The draw.

enum class Stage { Idle, Ready, Nocked, Drawing, Full };
enum class Event { None, Raised, Lowered, Nocked, Missed, Unnocked, Drawing, Full, Loose };

inline const char* StageName(Stage stage) {
    switch (stage) {
        case Stage::Idle: return "idle";
        case Stage::Ready: return "ready";
        case Stage::Nocked: return "nocked";
        case Stage::Drawing: return "drawing";
        case Stage::Full: return "full";
    }
    return "?";
}

struct DrawInput {
    bool bowUp = false;    // the left trigger: the game's bow is raised
    bool tracked = false;  // both hands are tracked
    float bowHand[3] = {};  // metres, any space
    float drawHand[3] = {};
    float trigger = 0.0f;  // the right trigger, 0 to 1
    uint64_t now = 0;      // ms
};

struct DrawOutput {
    Stage stage = Stage::Idle;
    Event event = Event::None;
    bool holdRT = false;    // what the game's RT is
    float apart = 0.0f;     // metres between the hands
    float tension = 0.0f;   // 0 at the start of the draw, 1 at full draw
    float loosed = 0.0f;    // with Event::Loose: the most tension of that draw
    uint64_t heldMs = 0;    // with Event::Loose: how long RT was held
};

class Draw {
public:
    DrawOutput Update(const Config& config, const DrawInput& in) {
        DrawOutput out;
        if (in.tracked) {
            const float d[3] = {in.drawHand[0] - in.bowHand[0], in.drawHand[1] - in.bowHand[1],
                                in.drawHand[2] - in.bowHand[2]};
            apart_ = std::sqrt(d[0] * d[0] + d[1] * d[1] + d[2] * d[2]);
        }
        // The trigger, with a gap so that a shaky finger does not let go.
        const bool was = pinch_;
        pinch_ = pinch_ ? in.trigger > 0.35f : in.trigger > 0.55f;
        const bool pressed = pinch_ && !was;
        if (!pinch_) {
            missed_ = false;
        }

        if (!in.bowUp) {
            if (stage_ != Stage::Idle) {
                out.event = Event::Lowered;
            }
            stage_ = Stage::Idle;
            rtDown_ = false;  // the game cancels a shot when the bow is lowered
            missed_ = false;
        } else if (stage_ == Stage::Idle) {
            stage_ = Stage::Ready;
            out.event = Event::Raised;
            missed_ = pinch_;  // a trigger already held does not nock
        } else if (stage_ == Stage::Ready) {
            if (pressed && !missed_) {
                if (in.tracked && apart_ <= config.nockRadius) {
                    stage_ = Stage::Nocked;
                    out.event = Event::Nocked;
                } else {
                    missed_ = true;
                    out.event = Event::Missed;
                }
            }
        } else if (stage_ == Stage::Nocked) {
            if (!pinch_) {
                stage_ = Stage::Ready;
                out.event = Event::Unnocked;
            } else if (apart_ >= config.drawStart) {
                stage_ = Stage::Drawing;
                out.event = Event::Drawing;
                rtDown_ = true;
                rtSince_ = in.now;
                most_ = 0.0f;
            }
        } else {  // Drawing or Full
            if (!pinch_) {
                stage_ = Stage::Ready;
                out.event = Event::Loose;
                out.loosed = most_;
                out.heldMs = in.now - rtSince_;
                releaseAt_ = rtSince_ + config.minHoldMs;  // RT goes up then, not sooner
            } else if (stage_ == Stage::Drawing && apart_ >= config.fullDraw) {
                stage_ = Stage::Full;
                out.event = Event::Full;
            } else if (stage_ == Stage::Full && apart_ < config.fullDraw - 0.05f) {
                stage_ = Stage::Drawing;  // eased off: the next full draw clicks again
            }
        }
        if (rtDown_ && (stage_ == Stage::Ready || stage_ == Stage::Nocked) &&
            in.now >= releaseAt_) {
            rtDown_ = false;
        }

        const float span = config.fullDraw - config.drawStart;
        if (stage_ == Stage::Drawing || stage_ == Stage::Full) {
            const float t = span > 0.0f ? (apart_ - config.drawStart) / span : 1.0f;
            out.tension = t < 0.0f ? 0.0f : (t > 1.0f ? 1.0f : t);
            most_ = std::fmax(most_, out.tension);
        }
        out.stage = stage_;
        out.holdRT = rtDown_;
        out.apart = apart_;
        return out;
    }

    Stage stage() const { return stage_; }

private:
    Stage stage_ = Stage::Idle;
    bool pinch_ = false;
    bool missed_ = false;
    bool rtDown_ = false;
    uint64_t rtSince_ = 0;
    uint64_t releaseAt_ = 0;
    float apart_ = 0.0f;
    float most_ = 0.0f;
};

// ---------------------------------------------------------------------------------------
// The aim.

// A point of the XR stage (metres) in the game's world (cm), as the camera hook places the
// view and the arms place the hands: `eye` is where the recentred head is, `turn` the stage's
// heading in the world.
inline void StageToWorld(const float stage[3], const float recenter[3], float turn,
                         const float eye[3], float out[3]) {
    const float local[3] = {stage[0] - recenter[0], stage[1] - recenter[1],
                            stage[2] - recenter[2]};
    float game[3], turned[3];
    cameramath::StageToGame(local, game);
    cameramath::Yaw(turn, game, turned);
    for (int i = 0; i < 3; ++i) {
        out[i] = eye[i] + turned[i] * 100.0f;
    }
}

inline bool Normalize(float v[3]) {
    const float size = std::sqrt(v[0] * v[0] + v[1] * v[1] + v[2] * v[2]);
    if (!(size > 1e-6f)) {
        return false;
    }
    for (int i = 0; i < 3; ++i) {
        v[i] /= size;
    }
    return true;
}

// The arrow: from the drawing hand through the bow hand. False when the hands are closer
// than 5 cm, where the line means nothing.
inline bool ArrowLine(const float bowHand[3], const float drawHand[3], float dir[3]) {
    for (int i = 0; i < 3; ++i) {
        dir[i] = bowHand[i] - drawHand[i];
    }
    const float size = std::sqrt(dir[0] * dir[0] + dir[1] * dir[1] + dir[2] * dir[2]);
    return size >= 5.0f && Normalize(dir);
}

// Where the camera has to look so that its middle is on the arrow's line, `distance` ahead
// of the bow (UEVR's re-aim from the camera). From a camera behind and beside Jin, looking
// along the arrow itself would miss by that offset at every distance.
inline bool AimFrom(const float camera[3], const float bowHand[3], const float dir[3],
                    float distance, float out[3]) {
    for (int i = 0; i < 3; ++i) {
        out[i] = bowHand[i] + dir[i] * distance - camera[i];
    }
    return Normalize(out);
}

// Heading (counter-clockwise about +Z from +X) and pitch (up is positive), radians.
inline void Angles(const float dir[3], float* heading, float* pitch) {
    *heading = std::atan2(dir[1], dir[0]);
    *pitch = std::atan2(dir[2], std::sqrt(dir[0] * dir[0] + dir[1] * dir[1]));
}

// A view's rows (forward, left, up; row-vector, Z up) that look along `forward`, level
// (no roll). The place, row 3, is kept from `view`. False for a forward straight up or down.
inline bool LookAlong(const float view[16], const float forward[3], float out[16]) {
    float f[3] = {forward[0], forward[1], forward[2]};
    if (!Normalize(f)) {
        return false;
    }
    float left[3] = {-f[1], f[0], 0.0f};  // up x forward
    if (!Normalize(left)) {
        return false;
    }
    const float up[3] = {f[1] * left[2] - f[2] * left[1], f[2] * left[0] - f[0] * left[2],
                         f[0] * left[1] - f[1] * left[0]};  // forward x left
    for (int i = 0; i < 16; ++i) {
        out[i] = view[i];
    }
    for (int k = 0; k < 3; ++k) {
        out[k] = f[k];
        out[4 + k] = left[k];
        out[8 + k] = up[k];
    }
    return true;
}

// Turns `m` by the turn that takes the axes of `from` to those of `to`, in the world:
// each of its three axis rows is moved as `from`'s are, and its place (row 3) stays. For
// the other copies of the view's pose, which may not equal `from` exactly.
inline void TurnRows(const float m[16], const float from[16], const float to[16],
                     float out[16]) {
    float result[16];
    for (int i = 0; i < 16; ++i) {
        result[i] = m[i];
    }
    for (int row = 0; row < 3; ++row) {
        float local[3];
        for (int axis = 0; axis < 3; ++axis) {
            local[axis] = m[row * 4] * from[axis * 4] + m[row * 4 + 1] * from[axis * 4 + 1] +
                          m[row * 4 + 2] * from[axis * 4 + 2];
        }
        for (int k = 0; k < 3; ++k) {
            result[row * 4 + k] =
                local[0] * to[k] + local[1] * to[4 + k] + local[2] * to[8 + k];
        }
    }
    for (int i = 0; i < 16; ++i) {
        out[i] = result[i];
    }
}

// Takes the tremble out of the aim, and little else: each update moves `1 - e^(-dt*speed)`
// of the way (UEVR's aim interpolation, at its default speed of 15 a second: 63% in 67 ms).
class AimSmooth {
public:
    void Reset() { valid_ = false; }

    void Update(float heading, float pitch, float dt, float speed = 15.0f) {
        if (!valid_ || !(dt >= 0.0f) || dt > 0.25f) {
            heading_ = heading;
            pitch_ = pitch;
            valid_ = true;
            return;
        }
        const float share = 1.0f - std::exp(-dt * speed);
        heading_ = cameramath::WrapRadians(
            heading_ + cameramath::WrapRadians(heading - heading_) * share);
        pitch_ += (pitch - pitch_) * share;
    }

    float heading() const { return heading_; }
    float pitch() const { return pitch_; }

private:
    bool valid_ = false;
    float heading_ = 0.0f;
    float pitch_ = 0.0f;
};

// The right stick that turns the game camera toward the aim. The push grows with how far
// off the camera is, from `kLeast` (past the game's dead zone) to full at `fullStick`
// degrees, and stops within `kNear` degrees until it is `kFar` degrees off again.
//
// It also watches what the camera does. A camera that turns the other way (the game's
// invert setting, or a wrong sign here) would spin away: after 3 degrees of that the axis
// stops for the rest of the draw and says so. The turn speed it measures (degrees a second
// for a full push) is logged, for tuning `fullStick`.
class Steer {
public:
    static constexpr float kLeast = 0.22f;
    static constexpr float kNear = 0.4f;   // degrees
    static constexpr float kFar = 1.0f;    // degrees
    static constexpr float kWrong = 3.0f;  // degrees the wrong way before an axis stops

    struct Output {
        float x = 0.0f;  // right is positive
        float y = 0.0f;  // up is positive (before invertPitch)
        bool stopped[2] = {};  // yaw, pitch: it turned the wrong way
        bool stoppedNow[2] = {};
    };

    void Reset() {
        for (Axis& axis : axes_) {
            axis = Axis();
        }
        valid_ = false;
    }

    // Errors are aim minus camera, radians: a positive heading error is to the left.
    Output Update(const Config& config, float errorHeading, float errorPitch,
                  float cameraHeading, float cameraPitch, float dt) {
        Output out;
        // What the last push did.
        if (valid_ && dt > 0.0f && dt < 0.25f) {
            // Right and up, as the errors and pushes below (before invertPitch).
            const float moved[2] = {
                -cameramath::WrapRadians(cameraHeading - lastHeading_) / kDegree,
                (cameraPitch - lastPitch_) / kDegree};
            for (int i = 0; i < 2; ++i) {
                Axis& axis = axes_[i];
                if (axis.push != 0.0f) {
                    const float along = moved[i] * (axis.push > 0.0f ? 1.0f : -1.0f);
                    axis.wrong = along < 0.0f ? axis.wrong - along : 0.0f;
                    axis.turned += along;
                    axis.pushed += std::fabs(axis.push) * dt;
                    if (axis.wrong > kWrong && !axis.stopped) {
                        axis.stopped = true;
                        out.stoppedNow[i] = true;
                    }
                }
            }
        }
        lastHeading_ = cameraHeading;
        lastPitch_ = cameraPitch;
        valid_ = true;

        const float error[2] = {-errorHeading / kDegree, errorPitch / kDegree};  // right, up
        for (int i = 0; i < 2; ++i) {
            Axis& axis = axes_[i];
            const float size = std::fabs(error[i]);
            axis.settled = axis.settled ? size < kFar : size < kNear;
            float push = 0.0f;
            if (config.steer && !axis.stopped && !axis.settled) {
                const float t = size / config.fullStick;
                push = kLeast + (1.0f - kLeast) * (t > 1.0f ? 1.0f : t);
                push = error[i] > 0.0f ? push : -push;
            }
            axis.push = push;
            out.stopped[i] = axis.stopped;
        }
        out.x = axes_[0].push;
        out.y = axes_[1].push * (config.invertPitch ? -1.0f : 1.0f);
        return out;
    }

    // Degrees a second that a full push turned the camera, from all pushes so far; 0 if none.
    float Rate(int axis) const {
        const Axis& a = axes_[axis];
        return a.pushed > 0.05f ? a.turned / a.pushed : 0.0f;
    }

private:
    struct Axis {
        float push = 0.0f;
        float wrong = 0.0f;   // degrees turned the wrong way in a row
        float turned = 0.0f;  // degrees the right way, all together
        float pushed = 0.0f;  // stick times seconds
        bool settled = false;
        bool stopped = false;
    };
    Axis axes_[2];
    bool valid_ = false;
    float lastHeading_ = 0.0f;
    float lastPitch_ = 0.0f;
};

}  // namespace tsv::vrbow
