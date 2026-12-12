#pragma once

#include <cmath>
#include <cstddef>
#include <string>

#include "game/CameraMath.h"

// The calibration prompt (docs/AUTO-CALIBRATION.md, "The first start"): on the first start of
// the game (until a calibration has succeeded once: calibration.ini), once the headset shows
// the game in play, a panel in front of the player says "Stand up straight, hold your arms out
// in a T", with a small T-pose figure. While the T is held it shows the hold's progress, and
// "Done" when the long buzz comes. It goes away after kTimeoutS without a T, or when B is
// pressed (skip); the last calibration (or the defaults) stays then. Later starts use the saved
// calibration and show nothing; the VR main menu's Recalibrate, and calibrate_now.txt (the
// launcher's "Calibrate my body"), show it again. no_calibration_prompt.txt keeps it from the
// first start too.
//
// Pure: the prompt's states, where the panel goes, and its corners in an eye's clip space. The
// runtime (AutoCalibration.cpp) runs the states; xr/HeadTracking.cpp and
// render/CalibrationPanel.cpp draw it. Tested in tests/calibration_prompt_selftest.cpp.
namespace tsv::prompt {

// 2026-12-12 (the owner: "less sensitive and rigid"): it waits longer in play before it shows
// (was 2 s: it came up in the load's fade) and stays longer (was 20 s).
inline constexpr float kSettleS = 5.0f;    // in play this long before it shows
inline constexpr float kTimeoutS = 30.0f;  // shown this long (in play) without a T: skipped
inline constexpr float kDoneS = 2.0f;      // "Done" stays this long
inline constexpr float kFadeS = 0.3f;      // in and out

enum class Phase {
    Off,      // nothing asked
    Waiting,  // asked: waits for the game in play
    Shown,    // "Stand up straight, hold your arms out in a T", and the hold's progress
    Done,     // "Done"
};

enum class Event {
    None,
    Show,      // it appears now: place the panel in front of the head
    Finished,  // the calibration ended: "Done"
    Skipped,   // B
    TimedOut,  // 20 s without a T
    Gone,      // "Done" went away
};

inline const char* EventName(Event e) {
    switch (e) {
        case Event::Show: return "shown";
        case Event::Finished: return "done";
        case Event::Skipped: return "skipped (B)";
        case Event::TimedOut: return "skipped (no T-pose in time)";
        case Event::Gone: return "gone";
        default: return "";
    }
}

struct Input {
    float dt = 0.0f;
    bool inPlay = false;     // the headset shows the game from Jin's eyes (not a menu or a load)
    bool skip = false;       // B was pressed since the last update
    bool holding = false;    // the T-pose is being held (the calibration's Session)
    float progress = 0.0f;   // of that hold, 0 to 1
    bool finished = false;   // the calibration finished in this update
};

// What the headset draws.
struct View {
    bool visible = false;
    bool done = false;       // "Done" instead of the instructions
    float progress = 0.0f;   // the bar, 0 to 1
    float alpha = 0.0f;      // fades in and out
};

class Prompt {
public:
    // Asks for it (at the start, or calibrate_now.txt). Nothing if it is already up.
    void Request() {
        if (phase_ == Phase::Off) {
            phase_ = Phase::Waiting;
            settled_ = 0.0f;
        }
    }
    // Whether the calibration should take the T now as asked (2 s hold).
    bool Active() const { return phase_ == Phase::Shown; }
    Phase phase() const { return phase_; }
    const View& view() const { return view_; }

    Event Update(const Input& in) {
        float dt = in.dt;
        if (!(dt > 0.0f) || dt > 0.5f) {
            dt = 0.0f;  // a pause (a menu, a load) does not count
        }
        Event event = Event::None;
        switch (phase_) {
            case Phase::Off:
                break;
            case Phase::Waiting:
                settled_ = in.inPlay ? settled_ + dt : 0.0f;
                if (in.inPlay && settled_ >= kSettleS) {
                    phase_ = Phase::Shown;
                    shown_ = 0.0f;
                    fade_ = 0.0f;
                    event = Event::Show;
                }
                break;
            case Phase::Shown:
                if (in.finished) {
                    phase_ = Phase::Done;
                    done_ = 0.0f;
                    event = Event::Finished;
                    break;
                }
                if (in.skip) {
                    phase_ = Phase::Off;
                    event = Event::Skipped;
                    break;
                }
                if (in.inPlay) {
                    shown_ += dt;
                }
                if (!in.holding && shown_ >= kTimeoutS) {
                    phase_ = Phase::Off;
                    event = Event::TimedOut;
                }
                break;
            case Phase::Done:
                done_ += dt;
                if (done_ >= kDoneS) {
                    phase_ = Phase::Off;
                    event = Event::Gone;
                }
                break;
        }
        const bool up = (phase_ == Phase::Shown || phase_ == Phase::Done) && in.inPlay;
        fade_ = up ? std::fmin(1.0f, fade_ + dt / kFadeS) : 0.0f;
        view_.visible = up;
        view_.done = phase_ == Phase::Done;
        view_.progress = phase_ == Phase::Done
                             ? 1.0f
                             : (in.holding ? std::fmin(1.0f, std::fmax(0.0f, in.progress)) : 0.0f);
        // "Done" fades out over its last kFadeS.
        const float out = phase_ == Phase::Done ? std::fmin(1.0f, (kDoneS - done_) / kFadeS) : 1.0f;
        view_.alpha = up ? std::fmax(0.0f, std::fmin(fade_, out)) : 0.0f;
        return event;
    }

private:
    Phase phase_ = Phase::Off;
    float settled_ = 0.0f;
    float shown_ = 0.0f;
    float done_ = 0.0f;
    float fade_ = 0.0f;
    View view_;
};

// --- Where the panel is ---------------------------------------------------------------------

// The panel in the LOCAL space (OpenXR: metres, +Y up, -Z forward): its centre, and its right
// and up half-extents. Upright, facing the head, kDistance ahead along the head's level
// forward and kBelow under the eyes, kWidth x kHeight (the image is 2:1; 0.8 m at 1.6 m is
// about 28 degrees, well inside any headset's view, owner bout 137).
inline constexpr float kDistance = 1.6f;
inline constexpr float kBelow = 0.10f;
inline constexpr float kWidth = 0.8f;
inline constexpr float kHeight = 0.4f;

struct Panel {
    float centre[3] = {};
    float right[3] = {kWidth * 0.5f, 0.0f, 0.0f};  // half the width
    float up[3] = {0.0f, kHeight * 0.5f, 0.0f};    // half the height
};

inline Panel Place(const float head[3], const float headQ[4]) {
    static constexpr float kForward[3] = {0.0f, 0.0f, -1.0f};
    float f[3];
    cameramath::Rotate(headQ, kForward, f);
    float length = std::sqrt(f[0] * f[0] + f[2] * f[2]);
    if (!(length > 1.0e-3f)) {  // looking straight up or down: ahead is -Z
        f[0] = 0.0f;
        f[2] = -1.0f;
        length = 1.0f;
    }
    f[0] /= length;
    f[2] /= length;
    Panel p;
    p.centre[0] = head[0] + f[0] * kDistance;
    p.centre[1] = head[1] - kBelow;
    p.centre[2] = head[2] + f[2] * kDistance;
    // Right of a forward (x, 0, z) is (-z, 0, x).
    p.right[0] = -f[2] * kWidth * 0.5f;
    p.right[1] = 0.0f;
    p.right[2] = f[0] * kWidth * 0.5f;
    p.up[0] = 0.0f;
    p.up[1] = kHeight * 0.5f;
    p.up[2] = 0.0f;
    return p;
}

// --- The panel in one eye ------------------------------------------------------------------

// An eye's pose (LOCAL) and its field of view as tangents (left and down negative).
struct Eye {
    float position[3] = {};
    float orientation[4] = {0.0f, 0.0f, 0.0f, 1.0f};
    float tanLeft = -1.0f, tanRight = 1.0f, tanDown = -1.0f, tanUp = 1.0f;
};

// The four corners' clip-space positions (x, y, z, w), in the order top left, top right,
// bottom left, bottom right (the shader's triangle strip; uv (0,0), (1,0), (0,1), (1,1)). z is
// half of w: no depth, and a corner behind the eye (w < 0) is clipped by the GPU, not mirrored.
inline void Corners(const Panel& panel, const Eye& eye, float out[4][4]) {
    // The inverse of the eye's rotation: its conjugate.
    const float inverse[4] = {-eye.orientation[0], -eye.orientation[1], -eye.orientation[2],
                              eye.orientation[3]};
    const float sx[4] = {-1.0f, 1.0f, -1.0f, 1.0f};
    const float sy[4] = {1.0f, 1.0f, -1.0f, -1.0f};
    const float width = eye.tanRight - eye.tanLeft;
    const float height = eye.tanUp - eye.tanDown;
    for (int c = 0; c < 4; ++c) {
        float world[3], local[3];
        for (int i = 0; i < 3; ++i) {
            world[i] = panel.centre[i] + sx[c] * panel.right[i] + sy[c] * panel.up[i] -
                       eye.position[i];
        }
        cameramath::Rotate(inverse, world, local);
        const float w = -local[2];
        out[c][0] = (2.0f * local[0] - (eye.tanRight + eye.tanLeft) * w) / width;
        out[c][1] = (2.0f * local[1] - (eye.tanUp + eye.tanDown) * w) / height;
        out[c][2] = 0.5f * w;
        out[c][3] = w;
    }
}

// --- Before the game: the launcher's step -----------------------------------------------------

// The owner (bout 131): the prompt should come BEFORE the game's splash and hold until it is
// done or skipped. So when Play is pressed, the launcher opens an OpenXR session of its own,
// shows the same panel as a quad layer, takes the T-pose with the same math and writes the
// same files (launcher/PreGameCalibration.cpp); then it ends its session and starts the game.
// It leaves this marker when it got an answer (done or skipped), so the mod does not ask again
// in the game. A stale one (the game did not start after it) is not believed.
inline constexpr const wchar_t* kMarkerFile = L"calibrated_this_start.txt";
inline constexpr float kMarkerFreshS = 600.0f;

// --- Once only ---------------------------------------------------------------------------------

// The owner, 2026-12-12: "set auto calibrate to only work one time and then be an option on the
// VR main menu after so people don't think they have to do it each time". A calibration that
// succeeds writes its record, calibration.ini (AutoCalibrate.h kRecordFile, CalibrationWrite.h),
// in the game folder; while that record is there, no start asks again. Removing it asks again
// on the next start. A skip or a timeout writes nothing, so the next start asks once more.
inline constexpr const wchar_t* kDoneFile = L"calibration.ini";

// Whether the record's text is a calibration's: it has its time= line.
inline bool CalibratedBefore(const std::string& record) {
    size_t at = 0;
    while (at < record.size()) {
        size_t end = record.find('\n', at);
        if (end == std::string::npos) {
            end = record.size();
        }
        if (record.compare(at, 5, "time=") == 0 && end > at + 5) {
            return true;
        }
        at = end + 1;
    }
    return false;
}

enum class Start {
    Prompt,          // the prompt in the game
    DoneBeforeGame,  // the launcher did it: no prompt
    Off,             // no_calibration_prompt.txt
    DoneOnce,        // calibrated on an earlier start (calibration.ini): no prompt
};

inline const char* StartName(Start s) {
    switch (s) {
        case Start::Prompt: return "the prompt (first start)";
        case Start::DoneBeforeGame: return "done before the game (the launcher)";
        case Start::Off: return "off (no_calibration_prompt.txt)";
        case Start::DoneOnce: return "calibrated before (calibration.ini): no prompt";
        default: return "";
    }
}

// What the mod does at its start. `markerAgeS` is the marker's age (seconds), if it is there;
// `calibrated`: CalibratedBefore (an earlier start's calibration succeeded).
inline Start InGameStart(bool promptOff, bool marker, float markerAgeS, bool calibrated = false) {
    if (promptOff) {
        return Start::Off;
    }
    if (marker && markerAgeS >= 0.0f && markerAgeS <= kMarkerFreshS) {
        return Start::DoneBeforeGame;
    }
    if (calibrated) {
        return Start::DoneOnce;
    }
    return Start::Prompt;
}

// Whether the launcher takes the T-pose before starting the game: in VR, not in safe mode (the
// least that can go wrong), and either asked for (calibrate_now.txt: "Calibrate my body") or
// the first start (the prompt on, and never calibrated).
inline bool BeforeGame(bool flat, bool safeMode, bool promptOff, bool calibrated = false,
                       bool asked = false) {
    return !flat && !safeMode && (asked || (!promptOff && !calibrated));
}

// How the launcher's step ends.
enum class StepEnd {
    Running,
    Answered,  // done or skipped: start the game, with the marker
    GaveUp,    // no answer (no headset focus, too long): start the game, no marker
};

inline constexpr float kShowWithinS = 40.0f;  // the panel shown by then, or give up
inline constexpr float kLongestS = 120.0f;    // the whole step at most

// The launcher's step over time. `event` is the prompt's of this update.
class BeforeGameStep {
public:
    StepEnd Update(float dt, Phase phase, Event event) {
        if (dt > 0.0f && dt < 1.0f) {
            time_ += dt;
        }
        shown_ = shown_ || event == Event::Show;
        if (event == Event::Skipped || event == Event::TimedOut || event == Event::Gone) {
            return StepEnd::Answered;
        }
        if (phase == Phase::Off && shown_) {
            return StepEnd::Answered;
        }
        if ((!shown_ && time_ >= kShowWithinS) || time_ >= kLongestS) {
            return StepEnd::GaveUp;
        }
        return StepEnd::Running;
    }
    float Time() const { return time_; }

private:
    float time_ = 0.0f;
    bool shown_ = false;
};

// The quad layer's turn about +Y: a quad faces its +Z, so it faces the player who stood
// where Place() was asked from.
inline float QuadYaw(const Panel& panel) {
    return std::atan2(-panel.right[2], panel.right[0]);
}

// The panel's pixels on the CPU, as shaders/calibration_panel.hlsl draws them in the game:
// `mask` is CalibrationPromptImage.h's coverage, kImageWidth x 2 kImageHalf (the two halves),
// `out` kImageWidth x kImageHalf RGBA (or BGRA), one pixel per mask texel (sharp: nothing is
// resampled), premultiplied by alpha, sRGB-encoded bytes (the colours are display colours).
inline constexpr int kImageWidth = 1024;
inline constexpr int kImageHalf = 512;
inline void ShadePanel(const unsigned char* mask, bool done, float progress, float alpha,
                       bool bgra, unsigned char* out) {
    const int half = done ? kImageHalf : 0;
    const float fill = 0.06f + 0.88f * std::fmin(1.0f, std::fmax(0.0f, progress));
    alpha = std::fmin(1.0f, std::fmax(0.0f, alpha));
    for (int y = 0; y < kImageHalf; ++y) {
        const float v = (static_cast<float>(y) + 0.5f) / kImageHalf;
        for (int x = 0; x < kImageWidth; ++x) {
            const float u = (static_cast<float>(x) + 0.5f) / kImageWidth;
            const float text = static_cast<float>(mask[(y + half) * kImageWidth + x]) / 255.0f;
            const float edge = std::fmin(std::fmin(u, 1.0f - u), std::fmin(v, 1.0f - v) * 2.0f);
            const float t = std::fmin(1.0f, std::fmax(0.0f, edge / 0.012f));
            const float panel = t * t * (3.0f - 2.0f * t);
            const bool inBar = u >= 0.06f && u <= 0.94f && v >= 214.0f / 256.0f &&
                               v <= 228.0f / 256.0f;
            const bool filled = inBar && u <= fill;
            float c[3] = {0.06f, 0.07f, 0.09f};
            if (inBar) {
                c[0] = 0.22f, c[1] = 0.24f, c[2] = 0.27f;
            }
            if (filled) {
                c[0] = 0.30f, c[1] = 0.82f, c[2] = 0.42f;
            }
            for (float& k : c) {
                k = k + (1.0f - k) * text;
            }
            const float a = (0.86f + 0.14f * std::fmax(text, inBar ? 1.0f : 0.0f)) * panel * alpha;
            unsigned char* p = out + (static_cast<size_t>(y) * kImageWidth + x) * 4;
            const auto byte = [](float value) {
                return static_cast<unsigned char>(std::fmin(255.0f, std::fmax(0.0f, value * 255.0f + 0.5f)));
            };
            p[bgra ? 2 : 0] = byte(c[0] * a);
            p[1] = byte(c[1] * a);
            p[bgra ? 0 : 2] = byte(c[2] * a);
            p[3] = byte(a);
        }
    }
}

// --- Handing the headset to the game ------------------------------------------------------

// The owner (bout 132): after Done (or a skip), black, held while the game starts, and let go
// when the game takes the headset, "so it looks seamless". The launcher's session goes on
// showing black (a head-locked opaque quad, the background of its whole step) after the
// answer, while Steam starts the game. The mod says when it is about to make its own OpenXR
// session, and when it has given the headset its first image, through these two named events
// (xr/HeadTracking.cpp). The launcher makes them, so without it they are not there and the
// mod says nothing.
inline constexpr const wchar_t* kXrStartingEvent = L"Local\\TsushimaVR_XrStarting";
inline constexpr const wchar_t* kXrReadyEvent = L"Local\\TsushimaVR_XrReady";

inline constexpr float kHandOverMostS = 90.0f;        // the game never took the headset
inline constexpr float kReadyAfterStartingS = 30.0f;  // its session started, no image yet

enum class Hand {
    Keep,           // keep the black
    GameShown,      // the game's first image reached the headset
    LostFocus,      // after the game began its session, ours lost focus to it
    OneAppRuntime,  // a runtime that runs one app at a time: let go before the game's session
    NotReady,       // the game began its session 30 s ago, and showed nothing
    SessionEnded,   // the runtime stopped ours (for the game's, on SteamVR)
    Timeout,        // 90 s and the game did not take the headset
    NoGame,         // Steam could not be asked to start the game
};

inline const char* HandName(Hand h) {
    switch (h) {
        case Hand::Keep: return "kept";
        case Hand::GameShown: return "the game showed its first image";
        case Hand::LostFocus: return "the game took the focus";
        case Hand::OneAppRuntime: return "the game is about to make its session (one app at a time)";
        case Hand::NotReady: return "the game's session showed nothing in 30 s";
        case Hand::SessionEnded: return "the runtime stopped the launcher's session";
        case Hand::Timeout: return "the game did not take the headset in 90 s";
        case Hand::NoGame: return "the game was not started";
        default: return "";
    }
}

struct HandInput {
    float dt = 0.0f;
    bool gameStarted = true;   // Steam was asked
    bool starting = false;     // the mod is making its session (kXrStartingEvent)
    bool ready = false;        // the mod showed its first image (kXrReadyEvent)
    bool focused = true;       // the launcher's session still has the focus
    bool sessionOver = false;  // the launcher's session stopped or was lost
    bool oneApp = false;       // OneAppRuntime
};

class HandOver {
public:
    Hand Update(const HandInput& in) {
        if (in.dt > 0.0f && in.dt < 1.0f) {
            time_ += in.dt;
            if (startingSeen_) {
                sinceStarting_ += in.dt;
            }
        }
        startingSeen_ = startingSeen_ || in.starting;
        if (!in.gameStarted) return Hand::NoGame;
        if (in.sessionOver) return Hand::SessionEnded;
        if (in.ready) return Hand::GameShown;
        if (startingSeen_ && in.oneApp) return Hand::OneAppRuntime;
        if (startingSeen_ && !in.focused) return Hand::LostFocus;
        if (startingSeen_ && sinceStarting_ >= kReadyAfterStartingS) return Hand::NotReady;
        if (time_ >= kHandOverMostS) return Hand::Timeout;
        return Hand::Keep;
    }
    float Time() const { return time_; }

private:
    float time_ = 0.0f;
    float sinceStarting_ = 0.0f;
    bool startingSeen_ = false;
};

// Runtimes that run one OpenXR app at a time, where the launcher has to let go before the
// game makes its session. None known: Virtual Desktop's VDXR runs both (bout 137,
// 2026-12-04: the black held into the game's first image, "really smooth"). handover_early.txt
// makes any runtime one of them.
inline bool OneAppRuntime(const std::wstring& runtimeJson, bool forced) {
    (void)runtimeJson;
    return forced;
}

}  // namespace tsv::prompt
