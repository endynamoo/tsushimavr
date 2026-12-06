#pragma once

// VR archery with the game's own bow (vr_bow.txt). No game or OpenXR code here, so it is
// tested on its own (tests/vr_bow_selftest.cpp).
//
// The left hand holds the bow, the right hand draws. By default the grips take the bow from
// Jin's back and the arrows from his quiver (BowGrips.h). With vr_bow.txt's 6th number at
// 0, the triggers do it, as in the first builds: the player raises the bow with the left
// trigger, which is the game's LT (aim) as before. Then:
//
//   nock   press the right trigger with the right hand near the left one (20 cm)
//   draw   pull back: past 20 cm the mod holds RT, which is the game's draw
//   full   at 36 cm, a click in both hands (28 and 52 until bout 197; both are
//          bow_nock.txt's "start" and "full")
//   loose  let go of the right trigger: the mod lets go of RT, and the game shoots. RT is
//          held for at least 0.18 s, so a quick shot still reaches the game as a draw
//
// A press of the right trigger far from the bow does nothing until it is let go, so a stray
// press cannot shoot.
//
// Aiming is the way VR mods aim weapons in flat games (UEVR's "Two Handed" aim method, and
// the Cyberpunk 2077 VR port's muzzle ray): the line from the drawing hand through the bow
// hand is the arrow, whatever the head does. The Cyberpunk port finds the one place where the
// game makes a shot's ray from its camera and gives it the muzzle's instead. Here that place
// is the arrow's launch (+0x8734E0, found on 2026-12-02 from the arrow's class): for the
// player it reads the main view's final pose (+0x140 forward, +0x170 place) to turn the new
// arrow, then asks the aim for its velocity. The mod gives it the bow's line in both places
// and keeps the game's speed (LaunchVelocity), so the arrow leaves along the hands and drops
// as the game's arrows do. Bouts 17 and 19 showed that the arrows follow the middle of the
// view, which is the head, and that turning the view between images cannot work: the image
// is shown on another thread than the one that poses the camera.
//
// Game space: centimetres, Z up, headings counter-clockwise about +Z from +X (CameraMath.h).

#include <cmath>
#include <cstdint>

#include "game/CameraMath.h"

namespace tsv::vrbow {

inline constexpr float kDegree = 0.0174532925f;

// How the aim reaches the game (vr_bow.txt's first number).
//   0  none: only the draw and the logs
//   1  the arrow is launched along the hands (the default)
//   2  that, and the right stick turns the game's camera onto the line too, which turns
//      Jin's upper body (the first build's aim; in bout 19 it made the view shake)
//   3  only the stick
struct Config {
    bool on = false;
    int mode = 1;
    bool launch = true;           // launch the arrows along the hands (modes 1 and 2)
    bool steer = false;           // turn the game camera to the bow's line (modes 2 and 3)
    float aimDistance = 2000.0f;  // cm ahead of the bow that the aim looks through
    float fullStick = 12.0f;      // degrees off for a full push of the stick
    bool invertPitch = false;     // the game's "invert Y"
    bool bowInHand = true;        // the bow (joint 639) stays in the left hand (5th number)
    // The hands (6th number): true takes the bow and the arrows with the grips (BowGrips.h,
    // the default), false raises it with the left trigger and draws with the right one.
    bool grips = true;
    // The arrow's line (7th number): 0 from the right controller through the left one (the
    // first builds), 1 from the right index knuckle (the nock) through the left one (the
    // arrow rest) of Jin's drawn hands, 2 that, and the arrow starts at the left knuckle
    // (after bout 21). 3, the default (after bout 103): the arrow locks in at the nock and
    // rests between the left index and middle fingers, pivots there at most bow_grips.txt's
    // 9th number of degrees off the bow's line, is laid on that line, and the bow bends as far
    // as the hand pulls the string; the aim and the launch are that line (ArrowNock.h).
    int line = 3;
    // The game's aiming reticle while the bow is out (8th number): 0 shown, 1 the bow's
    // ("ReticleBow") hidden, 2 that and the general one ("Reticle") hidden (the default).
    int reticle = 2;
    // Metres between the hands.
    float nockRadius = 0.20f;
    // Where RT starts and the full draw: bow_nock.txt's "start" and "full" (BowNock.h), set
    // with this file's. 0.28 and 0.52 until bout 197 (the owner: "30% less range to be fully
    // drawn"); the full draw was 0.60 until bout 108 ("the bowstring less resistance ...
    // easier to pull").
    float drawStart = 0.20f;
    float fullDraw = 0.36f;
    uint32_t minHoldMs = 180;
};

// vr_bow.txt: "<mode 0-3> <aim distance m> <full stick degrees> <invert pitch 0/1>
// <bow in hand 0/1> <grips 1 / triggers 0> <line 0-3> <reticle 0-2>", all optional.
// Out-of-range numbers keep the default.
inline Config Parse(bool exists, const float* numbers, int count) {
    Config config;
    config.on = exists;
    if (count > 0 && numbers[0] >= 0.0f && numbers[0] <= 3.0f) {
        config.mode = static_cast<int>(numbers[0]);
    }
    config.launch = config.mode == 1 || config.mode == 2;
    config.steer = config.mode == 2 || config.mode == 3;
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
        config.bowInHand = numbers[4] != 0.0f;
    }
    if (count > 5) {
        config.grips = numbers[5] != 0.0f;
    }
    if (count > 6 && numbers[6] >= 0.0f && numbers[6] <= 3.0f) {
        config.line = static_cast<int>(numbers[6]);
    }
    if (count > 7 && numbers[7] >= 0.0f && numbers[7] <= 2.0f) {
        config.reticle = static_cast<int>(numbers[7]);
    }
    return config;
}

// ---------------------------------------------------------------------------------------
// The draw.

// A full draw eased off by this share of it draws again (and clicks again at the full draw):
// 5 cm of the 52 until bout 197, so it scales with the draw.
inline constexpr float kFullEase = 0.1f;
inline float FullEased(const Config& config) { return config.fullDraw * (1.0f - kFullEase); }

enum class Stage { Idle, Ready, Nocked, Drawing, Full };
// GameShot: the game shot the drawn arrow by itself (its hold limit, bowgrips::kGameHoldMs):
// the draw ends, RT up, and the trigger must be let go and pressed at the bow again.
enum class Event { None, Raised, Lowered, Nocked, Missed, Unnocked, Drawing, Full, Loose, GameShot };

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
    bool gameShot = false;  // the game launched one of Jin's arrows since the last update
};

struct DrawOutput {
    Stage stage = Stage::Idle;
    Event event = Event::None;
    bool holdRT = false;    // what the game's RT is
    float apart = 0.0f;     // metres between the hands
    float tension = 0.0f;   // 0 at the start of the draw, 1 at full draw
    float loosed = 0.0f;    // with Event::Loose: the most tension of that draw
    uint64_t heldMs = 0;    // with Event::Loose: how long RT was held
    // With the grips (BowGrips.h): the left hand has the bow, the right one an arrow. With
    // the triggers, `arrow` is true while the bow is up (the game gives it one).
    bool grips = false;
    bool bow = false;
    bool arrow = false;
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
            if (in.gameShot && rtDown_) {
                // The game shot it by itself (bout 193, with the grips): the draw ends, and a
                // trigger still held does not nock the next one (a new press does).
                stage_ = Stage::Ready;
                out.event = Event::GameShot;
                out.loosed = most_;
                out.heldMs = in.now - rtSince_;
                rtDown_ = false;
                missed_ = pinch_;
            } else if (!pinch_) {
                stage_ = Stage::Ready;
                out.event = Event::Loose;
                out.loosed = most_;
                out.heldMs = in.now - rtSince_;
                releaseAt_ = rtSince_ + config.minHoldMs;  // RT goes up then, not sooner
            } else if (stage_ == Stage::Drawing && apart_ >= config.fullDraw) {
                stage_ = Stage::Full;
                out.event = Event::Full;
            } else if (stage_ == Stage::Full && apart_ < FullEased(config)) {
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

// The arrow's velocity at its launch: the game's speed (cm/s), along `dir`. The game's own
// velocity aims at its crosshair, with a lift for the drop at that range; the bow's line
// has none, so the arrow drops as a real one would. False (and `out` untouched) for a
// velocity or a line that means nothing.
inline bool LaunchVelocity(const float game[3], const float dir[3], float out[3]) {
    const float speed = std::sqrt(game[0] * game[0] + game[1] * game[1] + game[2] * game[2]);
    float line[3] = {dir[0], dir[1], dir[2]};
    if (!(speed > 1.0f) || !(speed < 1.0e6f) || !Normalize(line)) {
        return false;
    }
    for (int i = 0; i < 3; ++i) {
        out[i] = line[i] * speed;
    }
    return true;
}

// How far `point` is from the line through `origin` along `dir` (a unit vector), and how
// far along it, in `along` (may be null).
inline float FromLine(const float point[3], const float origin[3], const float dir[3],
                      float* along) {
    const float v[3] = {point[0] - origin[0], point[1] - origin[1], point[2] - origin[2]};
    const float t = v[0] * dir[0] + v[1] * dir[1] + v[2] * dir[2];
    if (along) {
        *along = t;
    }
    const float off[3] = {v[0] - dir[0] * t, v[1] - dir[1] * t, v[2] - dir[2] * t};
    return std::sqrt(off[0] * off[0] + off[1] * off[1] + off[2] * off[2]);
}

// The angle between two directions, radians (0 if either is nothing).
inline float AngleBetween(const float a[3], const float b[3]) {
    float u[3] = {a[0], a[1], a[2]}, v[3] = {b[0], b[1], b[2]};
    if (!Normalize(u) || !Normalize(v)) {
        return 0.0f;
    }
    const float dot = u[0] * v[0] + u[1] * v[1] + u[2] * v[2];
    return std::acos(dot > 1.0f ? 1.0f : (dot < -1.0f ? -1.0f : dot));
}

// Whether a launch now still belongs to the draw that was published at `aimTick` (ms): the
// game launches the arrow a few images after RT is let go, when the stage is no longer
// "drawn", so the last drawn aim is kept for `kLaunchWindowMs`.
inline constexpr uint64_t kLaunchWindowMs = 400;
inline bool LaunchFresh(uint64_t aimTick, uint64_t now) {
    return aimTick != 0 && now >= aimTick && now - aimTick <= kLaunchWindowMs;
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
