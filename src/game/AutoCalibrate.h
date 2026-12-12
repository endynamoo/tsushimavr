#pragma once

#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <string>
#include <vector>

#include "game/CameraMath.h"

// Auto calibration (docs/AUTO-CALIBRATION.md): the player stands up straight, arms out in a
// T, looks ahead and holds still for a moment. From that one pose the mod measures the
// player's arm span, how far their shoulders are below and behind their eyes, their eye
// height (when the runtime knows where the floor is) and the headset's eye distance, and
// derives the reach scale that puts Jin's hands where the player's hands are on the
// player's own body. While the player holds the pose it also measures where the game's
// chase camera is from Jin's head: the head anchor fallback (camera_boom / camera_eye /
// camera_up.txt).
//
// Pure: no game, D3D or OpenXR code, so it runs in tests/auto_calibrate_selftest.cpp. The
// runtime (AutoCalibration.cpp) feeds it samples and writes what it derives.
//
// Units: XR samples are in metres in the LOCAL reference space (+X right, +Y up, -Z
// forward, gravity aligned); everything measured and derived is in centimetres.
namespace tsv::autocal {

// --- The tuning, all in one place ------------------------------------------------------------

// 2026-12-12, the owner: "make it less sensitive and rigid" (a PSVR2 tester's prompt came up and
// would not take the pose). Every number the pose and the hold are judged by is here, with what
// it was before. Looser pose limits, a longer but forgiving hold: a brief wobble (a hand drifts,
// a grip is touched, tracking blinks) pauses the count instead of starting it again.
inline constexpr float kSpanLeastM = 0.9f;    // was 1.0: a child's span is about 1.1 m
inline constexpr float kSpanMostM = 2.5f;     // was 2.4
inline constexpr float kLevelM = 0.20f;       // was 0.12: one hand above the other
inline constexpr float kDropLeastM = -0.12f;  // was -0.05: hands at most this far above the eyes
inline constexpr float kDropMostM = 0.55f;    // was 0.45: and at most this far below them
inline constexpr float kSidewaysCos = 0.5f;   // was 0.4: the arms' line against the head's forward
inline constexpr float kPitchSin = 0.5f;      // was 0.42 (25 degrees): 30 degrees up or down
// A grip squeezed at least this far counts as held (it would take the sword or a gadget); a
// finger resting on it does not. Before, any grip the game's pad saw (over 0.5) counted.
inline constexpr float kGripFirm = 0.85f;
inline constexpr float kHoldAskedS = 3.0f;    // was 2.0: the prompt's hold (calibrate_now.txt, the menu)
inline constexpr float kHoldGestureS = 4.0f;  // was 3.0: the T-pose gesture alone (auto_calibrate.txt)
inline constexpr float kStillHeadM = 0.10f;   // was 0.05 for head and hands: drift from where the hold began
inline constexpr float kStillHandM = 0.15f;   // was 0.05
// A wobble (out of the pose, or past the drift above) pauses the count; only one longer than
// this ends the hold. Before, any wobble started it again from zero at once.
inline constexpr float kWobbleS = 1.0f;
inline constexpr float kCooldownS = 30.0f;    // was 10: after one, before the gesture counts again

// --- Jin's body -----------------------------------------------------------------------------

// Jin standing at rest in his model space (+X forward, +Y left, +Z up, cm from his root).
// The view's anchor (head joint plus eye_offset.txt) is 15 cm forward and 169 cm up
// (TorsoGadgets.h kRestEye, logged live in bouts 98 to 100). His shoulders (the upper arm
// joints 499 and 546) are about 147 cm up (docs/IK-BODY-DESIGN.md 1.3); the arm, shoulder
// joint to wrist, is 29.18 + 24.08 cm (NativeArms.h). How far apart the shoulder joints are
// is not in the notes: 17 cm each side of the middle is an estimate (the clavicle is 13.43
// cm, from the neck's base), and the runtime measures it live from his posed arms when it
// can (JinFromShoulders).
inline constexpr float kJinEyeForwardCm = 15.0f;
inline constexpr float kJinEyeUpCm = 169.0f;
inline constexpr float kJinShoulderUpCm = 147.0f;
inline constexpr float kJinShoulderForwardCm = 3.0f;
inline constexpr float kJinShoulderHalfCm = 17.0f;
inline constexpr float kJinUpperArmCm = 29.18f;
inline constexpr float kJinForearmCm = 24.08f;

// Jin in the T-pose, as the player's T-pose is measured: from the view's anchor (his eyes)
// to the middle of his shoulders (drop: down, back: behind), and from that middle along one
// arm to the grip of the hand (the controller's grip pose sits `palmCm` beyond the wrist,
// hand_offset.txt's first number).
struct JinBody {
    float shoulderHalfCm = kJinShoulderHalfCm;
    float armCm = kJinUpperArmCm + kJinForearmCm + 2.0f;  // shoulder joint to grip
    float dropCm = kJinEyeUpCm - kJinShoulderUpCm;            // 22
    float backCm = kJinEyeForwardCm - kJinShoulderForwardCm;  // 12
    bool live = false;  // measured from his posed arms (else the estimate above)
};

inline JinBody DefaultJin(float palmCm = 2.0f) {
    JinBody jin;
    jin.armCm = kJinUpperArmCm + kJinForearmCm + palmCm;
    return jin;
}

// From his posed shoulder joints in his model space (cm). Implausible ones (a torn read,
// a pose of the game's) leave the estimate.
inline JinBody JinFromShoulders(const float left[3], const float right[3], float palmCm) {
    JinBody jin = DefaultJin(palmCm);
    for (int i = 0; i < 3; ++i) {
        if (!std::isfinite(left[i]) || !std::isfinite(right[i])) {
            return jin;
        }
    }
    const float half = 0.5f * std::fabs(left[1] - right[1]);
    const float up = 0.5f * (left[2] + right[2]);
    const float forward = 0.5f * (left[0] + right[0]);
    const float drop = kJinEyeUpCm - up;
    const float back = kJinEyeForwardCm - forward;
    if (half < 8.0f || half > 30.0f || drop < 5.0f || drop > 45.0f || back < -10.0f ||
        back > 30.0f) {
        return jin;
    }
    jin.shoulderHalfCm = half;
    jin.dropCm = drop;
    jin.backCm = back;
    jin.live = true;
    return jin;
}

// --- One sample from the headset ---------------------------------------------------------

struct Sample {
    bool headValid = false;
    float head[3] = {};                        // m, the point between the eyes
    float headQ[4] = {0.0f, 0.0f, 0.0f, 1.0f};  // x, y, z, w
    bool handValid[2] = {false, false};       // 0 left, 1 right
    float hand[2][3] = {};                    // m, the controllers' grip poses, unscaled
    bool gripHeld[2] = {false, false};
    float grip[2] = {-1.0f, -1.0f};  // how far each grip is squeezed (0 to 1), -1 if not known
    float halfIpdM = 0.0f;  // half the distance between the two views, 0 if not known
    float floorM = NAN;     // the LOCAL origin's height above the floor (STAGE), NaN unknown
};

// The head's horizontal forward, unit, and the sine of its pitch.
inline void HeadForward(const float q[4], float flat[3], float* pitchSin) {
    static constexpr float kForward[3] = {0.0f, 0.0f, -1.0f};
    float f[3];
    cameramath::Rotate(q, kForward, f);
    *pitchSin = f[1];
    const float length = std::sqrt(f[0] * f[0] + f[2] * f[2]);
    if (length < 1.0e-4f) {
        flat[0] = 0.0f;
        flat[1] = 0.0f;
        flat[2] = -1.0f;
        return;
    }
    flat[0] = f[0] / length;
    flat[1] = 0.0f;
    flat[2] = f[2] / length;
}

// --- The pose ------------------------------------------------------------------------------

enum class Why {
    Ok,
    NoTracking,       // the head or a controller is not tracked
    GripHeld,         // a grip is squeezed (it would take the sword or a gadget)
    ArmsNotOut,       // the hands are not about an arm span apart
    ArmsNotLevel,     // one hand is higher than the other
    NotAtShoulders,   // the hands are not a little below the eyes
    NotToTheSides,    // the arms point forward, not out to the sides
    NotLookingAhead,  // the head is tilted up or down
    Moving,           // in the pose, but drifted from where the hold began (Session only)
};

inline const char* WhyName(Why why) {
    switch (why) {
        case Why::Ok: return "T-pose";
        case Why::NoTracking: return "not tracked";
        case Why::GripHeld: return "a grip is held";
        case Why::ArmsNotOut: return "arms not out";
        case Why::ArmsNotLevel: return "arms not level";
        case Why::NotAtShoulders: return "hands not at shoulder height";
        case Why::NotToTheSides: return "arms not out to the sides";
        case Why::NotLookingAhead: return "not looking ahead";
        case Why::Moving: return "moving";
        default: return "";
    }
}

// Whether a grip is squeezed: by its value when the runtime gives one (kGripFirm), else by
// whether it is held.
inline bool Squeezed(const Sample& s, int hand) {
    return s.grip[hand] >= 0.0f ? s.grip[hand] >= kGripFirm : s.gripHeld[hand];
}

inline Why CheckTPose(const Sample& s) {
    if (!s.headValid || !s.handValid[0] || !s.handValid[1]) {
        return Why::NoTracking;
    }
    if (Squeezed(s, 0) || Squeezed(s, 1)) {
        return Why::GripHeld;
    }
    float d[3];
    for (int i = 0; i < 3; ++i) {
        d[i] = s.hand[1][i] - s.hand[0][i];  // left hand to right hand
    }
    const float span = std::sqrt(d[0] * d[0] + d[1] * d[1] + d[2] * d[2]);
    if (!(span >= kSpanLeastM && span <= kSpanMostM)) {
        return Why::ArmsNotOut;
    }
    if (!(std::fabs(d[1]) <= kLevelM)) {
        return Why::ArmsNotLevel;
    }
    const float drop = s.head[1] - 0.5f * (s.hand[0][1] + s.hand[1][1]);
    if (!(drop >= kDropLeastM && drop <= kDropMostM)) {
        return Why::NotAtShoulders;
    }
    float flat[3], pitch;
    HeadForward(s.headQ, flat, &pitch);
    const float horizontal = std::sqrt(d[0] * d[0] + d[2] * d[2]);
    // The right hand is to the right: right = (-forward.z, 0, forward.x).
    const float along = (d[0] * flat[0] + d[2] * flat[2]) / horizontal;
    const float right = (d[0] * -flat[2] + d[2] * flat[0]) / horizontal;
    if (!(std::fabs(along) <= kSidewaysCos) || !(right > 0.0f)) {
        return Why::NotToTheSides;
    }
    if (!(std::fabs(pitch) <= kPitchSin)) {
        return Why::NotLookingAhead;
    }
    return Why::Ok;
}

// --- What one held pose measures -----------------------------------------------------------

struct Body {
    float spanCm = 0.0f;      // grip to grip
    float halfSpanCm = 0.0f;  // the middle of the shoulders (between the hands) to a grip
    float dropCm = 0.0f;      // the eyes above that middle
    float backCm = 0.0f;      // that middle behind the eyes, along the head's forward
    float eyeHeightCm = NAN;  // above the floor, if the runtime has a floor
    float heightCm = 0.0f;    // estimated from the span (a span is about one's height)
    float ipdMm = 0.0f;       // the headset's eye distance, 0 if not known
};

// A grip pose sits in the palm: the fingertips are about 10 cm further out.
inline constexpr float kGripToFingertipCm = 10.0f;
// The eyes are about 11 cm below the top of the head.
inline constexpr float kEyeBelowTopCm = 11.0f;

inline Body Measure(const Sample& s) {
    Body b;
    float d[3], mid[3];
    for (int i = 0; i < 3; ++i) {
        d[i] = s.hand[1][i] - s.hand[0][i];
        mid[i] = 0.5f * (s.hand[0][i] + s.hand[1][i]);
    }
    b.spanCm = 100.0f * std::sqrt(d[0] * d[0] + d[1] * d[1] + d[2] * d[2]);
    b.halfSpanCm = 0.5f * b.spanCm;
    b.dropCm = 100.0f * (s.head[1] - mid[1]);
    float flat[3], pitch;
    HeadForward(s.headQ, flat, &pitch);
    b.backCm = 100.0f * ((s.head[0] - mid[0]) * flat[0] + (s.head[2] - mid[2]) * flat[2]);
    if (std::isfinite(s.floorM)) {
        b.eyeHeightCm = 100.0f * (s.floorM + s.head[1]);
    }
    b.heightCm = b.spanCm + 2.0f * kGripToFingertipCm;
    b.ipdMm = s.halfIpdM > 0.0f ? 2000.0f * s.halfIpdM : 0.0f;
    return b;
}

// --- The reach scale ---------------------------------------------------------------------

// Every controller is moved toward or away from the head by this much (reach.txt):
// hand' = head + scale * (hand - head). The scale that best maps the player's T-pose
// grips, seen from the eyes, onto Jin's (least squares over the three directions: out
// along the arm, down to the shoulders, back to the shoulders). Arms out dominate it.
inline constexpr float kReachLeast = 0.75f;
inline constexpr float kReachMost = 1.30f;
inline constexpr float kReachSnap = 0.01f;  // this near 1 is 1: no file is needed

inline float ReachScale(const Body& body, const JinBody& jin) {
    const float p[3] = {body.halfSpanCm, body.dropCm, body.backCm};
    const float j[3] = {jin.shoulderHalfCm + jin.armCm, jin.dropCm, jin.backCm};
    const float pp = p[0] * p[0] + p[1] * p[1] + p[2] * p[2];
    if (!(pp > 1.0f)) {
        return 1.0f;
    }
    float scale = (p[0] * j[0] + p[1] * j[1] + p[2] * j[2]) / pp;
    if (!std::isfinite(scale)) {
        return 1.0f;
    }
    scale = std::fmin(kReachMost, std::fmax(kReachLeast, scale));
    scale = std::round(scale * 100.0f) / 100.0f;
    return std::fabs(scale - 1.0f) < kReachSnap ? 1.0f : scale;
}

// reach.txt: one number. Missing, unreadable or out of range is 1 (the controllers as they
// are), as before calibration.
inline float ParseReach(const std::string& text) {
    const char* begin = text.c_str();
    char* end = nullptr;
    const float value = std::strtof(begin, &end);
    if (end == begin || !std::isfinite(value) || value < kReachLeast || value > kReachMost) {
        return 1.0f;
    }
    return value;
}

// One hand (m, LOCAL) scaled about the head.
inline void ApplyReach(const float head[3], const float hand[3], float scale, float out[3]) {
    for (int i = 0; i < 3; ++i) {
        out[i] = head[i] + scale * (hand[i] - head[i]);
    }
}

// --- The game's chase camera from Jin's head ---------------------------------------------

// The head anchor's fallback (CameraProbe OnSetPose): when Jin cannot be read, the eye is
// put at the game camera's position plus camera_boom.txt along its forward, camera_eye.txt
// along its LEFT and camera_up.txt along its up (rows 0, 1 and 2 of View::SetPose's pose,
// CameraMath.h). The offset that puts it on his head, from one image.
struct Chase {
    float forward = 0.0f, left = 0.0f, up = 0.0f;  // cm, in the camera's own axes
};

inline Chase ChaseOffset(const float camera[16], const float head[3]) {
    const float d[3] = {head[0] - camera[12], head[1] - camera[13], head[2] - camera[14]};
    Chase c;
    c.forward = d[0] * camera[0] + d[1] * camera[1] + d[2] * camera[2];
    c.left = d[0] * camera[4] + d[1] * camera[5] + d[2] * camera[6];
    c.up = d[0] * camera[8] + d[1] * camera[9] + d[2] * camera[10];
    return c;
}

inline bool ChasePlausible(const Chase& c) {
    return std::isfinite(c.forward) && std::isfinite(c.left) && std::isfinite(c.up) &&
           c.forward >= 50.0f && c.forward <= 800.0f && std::fabs(c.left) <= 300.0f &&
           std::fabs(c.up) <= 300.0f;
}

// --- Holding the pose ------------------------------------------------------------------------

// The hold's times and limits are in the tuning block at the top.

enum class Event {
    None,
    Started,    // the pose is held: the count starts (a short buzz)
    Second,     // each whole second of it (a tick)
    Paused,     // a wobble: the count waits (LastWhy says why), up to kWobbleS
    Resumed,    // back in the pose: the count goes on from where it was
    Broken,     // let go before the end (a wobble longer than kWobbleS, or no longer asked)
    Finished,   // done: Result() has the average
};

inline const char* EventName(Event e) {
    switch (e) {
        case Event::Started: return "started";
        case Event::Second: return "a second";
        case Event::Paused: return "paused";
        case Event::Resumed: return "resumed";
        case Event::Broken: return "broken";
        case Event::Finished: return "finished";
        default: return "none";
    }
}

struct Average {
    int count = 0;
    Sample sum;  // positions summed; flags of the last
    float chase[3] = {};
    int chaseCount = 0;
};

class Session {
public:
    // Each sample. `asked`: calibrate_now.txt is there; `gesture`: auto_calibrate.txt is on.
    // `chase`, if not null, is the chase camera's offset from Jin's head for this sample.
    Event Update(const Sample& s, float dt, bool asked, bool gesture, const Chase* chase) {
        if (!(dt > 0.0f) || dt > 0.5f) {
            dt = 0.0f;  // a pause (a menu, a load) does not count
        }
        cooldown_ = std::fmax(0.0f, cooldown_ - dt);
        const bool wanted = cooldown_ <= 0.0f && (asked || (gesture && released_));
        const Why why = CheckTPose(s);
        lastWhy_ = why;
        if (why != Why::Ok) {
            released_ = true;
        }
        if (!wanted) {
            const bool was = holding_;
            holding_ = false;
            paused_ = false;
            return was ? Event::Broken : Event::None;
        }
        if (holding_) {
            const bool moved = why == Why::Ok && Moved(s);
            if (moved) {
                lastWhy_ = Why::Moving;
            }
            if (why != Why::Ok || moved) {
                // A wobble: the count waits, and only a long one ends the hold.
                wobble_ += dt;
                if (wobble_ > kWobbleS) {
                    holding_ = false;
                    paused_ = false;
                    return Event::Broken;
                }
                if (!paused_) {
                    paused_ = true;
                    return Event::Paused;
                }
                return Event::None;
            }
            wobble_ = 0.0f;
            const bool resumed = paused_;
            paused_ = false;
            const int before = static_cast<int>(held_);
            held_ += dt;
            Add(s, chase);
            if (held_ >= (asked ? kHoldAskedS : kHoldGestureS)) {
                holding_ = false;
                released_ = false;
                cooldown_ = kCooldownS;
                result_ = Mean();
                return Event::Finished;
            }
            if (resumed) {
                return Event::Resumed;
            }
            return static_cast<int>(held_) > before ? Event::Second : Event::None;
        }
        if (why != Why::Ok) {
            return Event::None;
        }
        holding_ = true;
        paused_ = false;
        held_ = 0.0f;
        wobble_ = 0.0f;
        average_ = Average();
        floorCount_ = 0;
        for (int i = 0; i < 3; ++i) {
            start_[0][i] = s.head[i];
            start_[1][i] = s.hand[0][i];
            start_[2][i] = s.hand[1][i];
        }
        Add(s, chase);
        return Event::Started;
    }

    bool Holding() const { return holding_; }
    bool Paused() const { return holding_ && paused_; }
    float Held() const { return held_; }
    Why LastWhy() const { return lastWhy_; }
    // After Finished: the average sample, and the chase camera's average offset.
    const Sample& Result() const { return result_; }
    bool ChaseKnown() const { return chaseCount_ > 0; }
    Chase ChaseResult() const { return chaseResult_; }

private:
    bool Moved(const Sample& s) const {
        const float* now[3] = {s.head, s.hand[0], s.hand[1]};
        for (int k = 0; k < 3; ++k) {
            float d = 0.0f;
            for (int i = 0; i < 3; ++i) {
                d += (now[k][i] - start_[k][i]) * (now[k][i] - start_[k][i]);
            }
            const float limit = k == 0 ? kStillHeadM : kStillHandM;
            if (d > limit * limit) {
                return true;
            }
        }
        return false;
    }

    void Add(const Sample& s, const Chase* chase) {
        Sample& sum = average_.sum;
        for (int i = 0; i < 3; ++i) {
            sum.head[i] += s.head[i];
            sum.hand[0][i] += s.hand[0][i];
            sum.hand[1][i] += s.hand[1][i];
        }
        for (int i = 0; i < 4; ++i) {
            sum.headQ[i] = s.headQ[i];  // the last: the head is held still
        }
        sum.halfIpdM += s.halfIpdM;
        if (std::isfinite(s.floorM)) {
            sum.floorM = std::isfinite(sum.floorM) ? sum.floorM + s.floorM : s.floorM;
            ++floorCount_;
        }
        ++average_.count;
        if (chase && ChasePlausible(*chase)) {
            average_.chase[0] += chase->forward;
            average_.chase[1] += chase->left;
            average_.chase[2] += chase->up;
            ++average_.chaseCount;
        }
    }

    Sample Mean() {
        Sample m = average_.sum;
        const float n = static_cast<float>(average_.count);
        for (int i = 0; i < 3; ++i) {
            m.head[i] /= n;
            m.hand[0][i] /= n;
            m.hand[1][i] /= n;
        }
        m.halfIpdM /= n;
        m.floorM = floorCount_ > 0 ? m.floorM / static_cast<float>(floorCount_) : NAN;
        m.headValid = m.handValid[0] = m.handValid[1] = true;
        m.gripHeld[0] = m.gripHeld[1] = false;
        chaseCount_ = average_.chaseCount;
        if (chaseCount_ > 0) {
            const float c = static_cast<float>(chaseCount_);
            chaseResult_ = {average_.chase[0] / c, average_.chase[1] / c, average_.chase[2] / c};
        }
        floorCount_ = 0;
        return m;
    }

    bool holding_ = false;
    bool paused_ = false;   // in a wobble: the count waits
    float wobble_ = 0.0f;   // how long the wobble has lasted
    bool released_ = true;  // the pose was let go since the last calibration
    float held_ = 0.0f;
    float cooldown_ = 0.0f;
    float start_[3][3] = {};
    int floorCount_ = 0;
    int chaseCount_ = 0;
    Chase chaseResult_;
    Average average_;
    Sample result_;
    Why lastWhy_ = Why::NoTracking;
};

// --- Files -------------------------------------------------------------------------------

// The numbers in a file's text, in order (up to 8).
inline std::vector<float> Numbers(const std::string& text) {
    std::vector<float> out;
    const char* p = text.c_str();
    while (*p && out.size() < 8) {
        char* end = nullptr;
        const float value = std::strtof(p, &end);
        if (end == p) {
            ++p;
            continue;
        }
        out.push_back(value);
        p = end;
    }
    return out;
}

inline bool SameNumbers(const std::string& a, const std::string& b) {
    const std::vector<float> x = Numbers(a), y = Numbers(b);
    if (x.size() != y.size()) {
        return false;
    }
    for (size_t i = 0; i < x.size(); ++i) {
        if (!(std::fabs(x[i] - y[i]) <= 1.0e-3f * std::fmax(1.0f, std::fabs(x[i])))) {
            return false;
        }
    }
    return true;
}

// Whether a file must be copied aside (<file>.before_calibration) before calibration writes
// it: it is there, and it does not hold what the last calibration wrote in it (so the player,
// the launcher or a release set it). `lastWritten` is empty if calibration never wrote it.
inline bool NeedsBackup(bool exists, const std::string& current, const std::string& lastWritten) {
    if (!exists) {
        return false;
    }
    if (lastWritten.empty()) {
        return true;
    }
    return !SameNumbers(current, lastWritten);
}

inline constexpr const wchar_t* kBackupSuffix = L".before_calibration";
inline constexpr const wchar_t* kRecordFile = L"calibration.ini";

// What calibration writes, file by file.
struct Write {
    const wchar_t* file;
    std::string text;
};

inline std::string Number(float value, int decimals) {
    char text[32];
    std::snprintf(text, sizeof(text), "%.*f\n", decimals, value);
    return text;
}

// The files from one calibration. reach.txt always (1 removes the scale: written as 1, so
// that the record says so); the head anchor's three only with a chase camera measured.
inline std::vector<Write> Plan(float reach, bool chaseKnown, const Chase& chase) {
    std::vector<Write> out;
    out.push_back({L"reach.txt", Number(reach, 2)});
    if (chaseKnown && ChasePlausible(chase)) {
        out.push_back({L"camera_boom.txt", Number(chase.forward, 0)});
        out.push_back({L"camera_eye.txt", Number(chase.left, 0)});
        out.push_back({L"camera_up.txt", Number(chase.up, 0)});
    }
    return out;
}

inline std::string Narrow(const wchar_t* text) {
    std::string out;
    for (; *text; ++text) {
        out += static_cast<char>(*text);  // the names are ASCII
    }
    return out;
}

// calibration.ini: what was measured, and what was written ("written <file>=<text>"), so the
// next calibration knows which files it wrote itself.
inline std::string RecordText(const Body& body, const JinBody& jin, float reach, bool chaseKnown,
                              const Chase& chase, const std::vector<Write>& writes,
                              const char* when) {
    std::string out =
        "# TsushimaVR auto calibration (docs/AUTO-CALIBRATION.md). Written by the mod; the\n"
        "# files it changed were copied to <file>.before_calibration first.\n";
    char line[256];
    std::snprintf(line, sizeof(line), "time=%s\n", when);
    out += line;
    std::snprintf(line, sizeof(line), "arm_span_cm=%.1f\nshoulder_drop_cm=%.1f\nshoulder_back_cm=%.1f\n",
                  body.spanCm, body.dropCm, body.backCm);
    out += line;
    if (std::isfinite(body.eyeHeightCm)) {
        std::snprintf(line, sizeof(line), "eye_height_cm=%.1f\n", body.eyeHeightCm);
    } else {
        std::snprintf(line, sizeof(line), "eye_height_cm=unknown (no floor from the runtime)\n");
    }
    out += line;
    std::snprintf(line, sizeof(line), "height_from_span_cm=%.0f\nipd_mm=%.1f\n", body.heightCm,
                  body.ipdMm);
    out += line;
    std::snprintf(line, sizeof(line),
                  "jin_shoulder_half_cm=%.1f (%s)\njin_arm_cm=%.1f\njin_drop_cm=%.1f\njin_back_cm=%.1f\n",
                  jin.shoulderHalfCm, jin.live ? "live" : "estimate", jin.armCm, jin.dropCm,
                  jin.backCm);
    out += line;
    std::snprintf(line, sizeof(line), "reach_scale=%.2f\n", reach);
    out += line;
    if (chaseKnown) {
        std::snprintf(line, sizeof(line), "chase_camera_cm=%.1f %.1f %.1f\n", chase.forward,
                      chase.left, chase.up);
    } else {
        std::snprintf(line, sizeof(line), "chase_camera_cm=unknown (Jin was not read)\n");
    }
    out += line;
    for (const Write& w : writes) {
        std::string text = w.text;
        while (!text.empty() && (text.back() == '\n' || text.back() == '\r')) {
            text.pop_back();
        }
        out += "written " + Narrow(w.file) + "=" + text + "\n";
    }
    return out;
}

// From a record: the text the last calibration wrote in `file`, or empty.
inline std::string LastWritten(const std::string& record, const wchar_t* file) {
    const std::string key = "written " + Narrow(file) + "=";
    size_t at = 0;
    while (at < record.size()) {
        size_t end = record.find('\n', at);
        if (end == std::string::npos) {
            end = record.size();
        }
        const std::string line = record.substr(at, end - at);
        if (line.compare(0, key.size(), key) == 0) {
            std::string value = line.substr(key.size());
            while (!value.empty() && value.back() == '\r') {
                value.pop_back();
            }
            return value + "\n";
        }
        at = end + 1;
    }
    return {};
}

// --- One calibration, whole --------------------------------------------------------------

// What one held T-pose gives: the measurements, the reach scale, the chase camera (if Jin was
// read) and the files to write. The mod (in the game) and the launcher (before it) both make
// it from the hold's average sample with this, and write it with CalibrationWrite.h.
struct Outcome {
    Body body;
    float reach = 1.0f;
    bool chaseKnown = false;
    Chase chase;
    std::vector<Write> plan;
};

inline Outcome Derive(const Sample& mean, const JinBody& jin, bool chaseKnown, const Chase& chase) {
    Outcome o;
    o.body = Measure(mean);
    o.reach = ReachScale(o.body, jin);
    o.chaseKnown = chaseKnown && ChasePlausible(chase);
    o.chase = chase;
    o.plan = Plan(o.reach, o.chaseKnown, chase);
    return o;
}

}  // namespace tsv::autocal
