#pragma once

#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>

#include "game/NativePosture.h"

// The eye anchor (docs/EYE-ANCHOR.md). The owner, 2026-12-04: "make the camera a child of a
// sphere that sits inside [Jin's head], and call out everything we want from it."
//
// The view used to be placed by pieces that each moved it on their own: the head's smoothing
// (CameraMath.h HeadAnchor), the game's moves (MoveView.h), the horse's height (RideHeight),
// the game's crouch (NativePosture.h StandingHead), and they fought (the crouch button turned
// the auto-centre off, then held the view up when it should follow). Now:
//
//   - One anchor: a small sphere (kRadius) in Jin's head, at his head joint plus the calibrated
//     eye offset (eye_offset.txt). The headset's pose is applied relative to it, as before
//     (CameraMath.h ComposeView), so the player's own head (room scale, a real crouch) adds on
//     top of wherever the anchor is.
//   - Every mode only PROPOSES where the anchor goes: an offset from Jin's newest root, a
//     weight (0 to 1), a priority and its time constants. On foot, the game's crouch, riding,
//     climbing, the game's moves, a standoff, a room-scale step and a cutscene.
//   - ONE Resolver blends them (the highest priority first; what its weight leaves goes to the
//     next), smooths the result with a critically damped spring (no overshoot) at the blended
//     time constants, and decides whether the auto-centre (CameraProbe.cpp CentreJin) runs.
//     Once a second it logs which modes proposed and which won.
//
// camera_legacy.txt routes the camera back to the old pieces, untouched (Route). Pure logic,
// tested in tests/eye_anchor_selftest.cpp.
namespace tsv::eyeanchor {

// --- The modes ------------------------------------------------------------------------------

enum class Mode : uint8_t {
    OnFoot,
    RoomStep,  // room scale moved Jin under the player this image
    Crouch,    // the game's crouch (its button), and a moment after it to rise
    Riding,
    Climbing,
    Standoff,
    Move,      // one of the game's moves (finishers, counters: GameMove.h)
    Cutscene,  // a cutscene seen from his eyes: CutscenePov.h places that view
    Count
};
inline constexpr int kModes = static_cast<int>(Mode::Count);

inline const char* ModeName(Mode mode) {
    switch (mode) {
        case Mode::OnFoot: return "foot";
        case Mode::RoomStep: return "room";
        case Mode::Crouch: return "crouch";
        case Mode::Riding: return "ride";
        case Mode::Climbing: return "climb";
        case Mode::Standoff: return "standoff";
        case Mode::Move: return "move";
        case Mode::Cutscene: return "cutscene";
        default: return "?";
    }
}

// What each mode asks for, unless a proposal says otherwise.
struct ModeDefaults {
    int priority;
    float horizontal;  // s: the spring's time (its lag for a steady move, like a first-order lag)
    float vertical;
};

// The times keep what the old pieces did: 0.25 s on the head's offset (HeadAnchor), nearly
// none in the game's moves (MoveView.h: on his head), and in the crouch kCrouchTime up and
// down. The ride's height is smoothed again against the horse (CameraMath.h RideHeight).
inline constexpr float kFootTime = 0.25f;
inline constexpr float kMoveTime = 0.02f;
inline constexpr float kCrouchTime = 0.12f;  // s: eased over about 0.25 s (95 % in 0.28 s)

inline ModeDefaults Defaults(Mode mode) {
    switch (mode) {
        case Mode::OnFoot: return {10, kFootTime, kFootTime};
        case Mode::RoomStep: return {20, kFootTime, kFootTime};
        case Mode::Crouch: return {40, kFootTime, kCrouchTime};
        case Mode::Riding: return {50, kFootTime, kFootTime};
        case Mode::Climbing: return {60, kFootTime, kFootTime};
        case Mode::Standoff: return {70, kFootTime, kFootTime};
        case Mode::Move: return {90, kMoveTime, kMoveTime};
        case Mode::Cutscene: return {100, 0.0f, 0.0f};
        default: return {0, kFootTime, kFootTime};
    }
}

// The auto-centre (CentreJin: his drawn head is moved under the view) runs while these win.
// Not in a climb, nor in the game's moves (the game has his body: bout 65), nor in a cutscene.
// The game's crouch never turns it off (the owner, 2026-12-04: "our auto-centering seems
// overridden by something else").
inline bool CentreAllowed(Mode winner) {
    switch (winner) {
        case Mode::OnFoot:
        case Mode::RoomStep:
        case Mode::Crouch:
        case Mode::Riding:
        case Mode::Standoff:
            return true;
        default:
            return false;
    }
}

// On foot, the auto-centre also needs him upright: hips over the game's crouch, level, not in
// a roll (NativePosture.h UprightAllowed). The crouch is above kHipsCrouched.
inline bool CentreGate(float hips, float upZ, bool rolling) {
    return nativeposture::UprightAllowed(hips, upZ, rolling);
}

struct Proposal {
    Mode mode = Mode::OnFoot;
    float offset[3] = {0.0f, 0.0f, 0.0f};  // the anchor from Jin's newest root (world axes, cm)
    float weight = 1.0f;                   // 0 to 1
    int priority = 0;
    float horizontal = kFootTime;  // s; 0 is on it at once
    float vertical = kFootTime;
    float horse = NAN;  // riding: the horse root's height (cm), for RideHeight

    static Proposal Make(Mode mode, const float offset[3], float weight = 1.0f) {
        Proposal p;
        p.mode = mode;
        for (int i = 0; i < 3; ++i) {
            p.offset[i] = offset[i];
        }
        p.weight = weight;
        const ModeDefaults d = Defaults(mode);
        p.priority = d.priority;
        p.horizontal = d.horizontal;
        p.vertical = d.vertical;
        return p;
    }
};

// --- The spring -----------------------------------------------------------------------------

// Critically damped: follows a change within about 2 * `time`, and never past a target that
// moves one way (its step response rises without overshoot). The spring of CameraMath.h
// RideHeight (Game Programming Gems 4, 1.10), but solved exactly for the step: that one's
// polynomial for the exponential overshot a target by a few hundredths of a millimetre.
struct Spring {
    float value = 0.0f;
    float speed = 0.0f;

    void Step(float target, float dt, float time) {
        if (!(time > 0.0f)) {
            value = target;
            speed = 0.0f;
            return;
        }
        const float omega = 2.0f / time;
        const float change = value - target;
        // Coming in faster than this spring would (the time just grew: the crouch's rise
        // handed back to on foot's), it would cross the target. Then it eases in on the
        // spring's own curve from where it is: the place is kept, only the speed is less.
        float lead = speed + omega * change;
        if (change * lead < 0.0f) {
            lead = 0.0f;
            speed = -omega * change;
        }
        const float decay = std::exp(-omega * dt);
        value = target + (change + lead * dt) * decay;
        speed = (speed - omega * lead * dt) * decay;
    }
};

// --- The game's crouch ----------------------------------------------------------------------

// The game's crouch (its button) on foot: his hips between kHipsCrouched and kHipsTall over
// his root (NativePosture.h). Lower is a roll or a hard landing.
inline bool GameCrouch(float hips, bool onFoot) {
    return onFoot && std::isfinite(hips) && hips > nativeposture::kHipsCrouched &&
           hips <= nativeposture::kHipsTall;
}

// The game's crouch, latched (the owner, 2026-12-06: "Mushin still has too much jank, check
// log. For all jank."). Running, his hips sit at 81 to 82 cm, right on the kHipsTall line, so
// GameCrouch alone read a crouch starting and ending several times a second while he ran or
// stood with the sword: 205 "the game's crouch STARTS (hips 81|82 cm up)" in bouts 218 to 223,
// 9 of them in three seconds of Mushin's run (bout 223 21:26:58 to 21:27:00), each one the
// anchor's crouch proposal winning (its 0.12 s height spring, not the on foot 0.25 s, held
// 0.6 s more by CrouchGate). The crouch holds his hips at 67 to 71 (bout 174): the latch
// starts at or under kCrouchEnter and ends over kHipsTall (or in a roll, or off his feet).
inline constexpr float kCrouchEnter = 76.0f;  // cm over his root

class CrouchLatch {
public:
    bool Update(float hips, bool onFoot) {
        if (!GameCrouch(hips, onFoot)) {
            on_ = false;
        } else if (hips <= kCrouchEnter) {
            on_ = true;
        }
        return on_;
    }
    bool on() const { return on_; }

private:
    bool on_ = false;
};

// The height (over his root, cm) the anchor follows in the game's crouch: his head's, but not
// more than `maxDrop` under his learnt standing head (`standing`, `known`: StandingHead).
// Commit 8cdded3 held it at the standing height (a drop of 0) and the owner found "the camera
// stays up when it should follow"; the anchor follows him down.
inline float CrouchHeight(float head, float hips, float standing, bool known, bool onFoot,
                          float maxDrop) {
    if (!std::isfinite(head) || !known || !std::isfinite(standing) || !GameCrouch(hips, onFoot)) {
        return head;
    }
    return std::fmax(head, standing - std::fmax(0.0f, maxDrop));
}

// The crouch's proposal stays a moment after the button is let go, so that he rises at the
// crouch's pace too, not the slower on-foot one.
class CrouchGate {
public:
    static constexpr float kRise = 0.6f;  // s after the crouch

    bool Update(bool crouching, float dt) {
        if (crouching) {
            since_ = 0.0f;
            return active_ = true;
        }
        if (active_) {
            since_ += dt > 0.0f && dt < 1.0f ? dt : kRise;
            active_ = since_ < kRise;
        }
        return active_;
    }
    bool active() const { return active_; }

private:
    bool active_ = false;
    float since_ = 0.0f;
};

// --- The resolver ---------------------------------------------------------------------------

struct Result {
    Mode winner = Mode::OnFoot;
    uint32_t proposing = 0;  // a bit for each mode that proposed (weight over 0)
    float share[kModes] = {};
    float target[3] = {0.0f, 0.0f, 0.0f};  // blended, before the spring (world cm)
    bool centre = false;    // CentreAllowed(winner)
    bool snapped = false;   // started again (first image, or after a gap)
    bool valid = false;     // something proposed
};

// Blends by priority: the highest one first, its proposals sharing by weight; what their
// weights leave (1 minus their sum) goes to the next priority down, and so on. If even the
// lowest leaves some, the shares are scaled up to 1.
inline bool Blend(const Proposal* list, int count, float share[kModes], int* winner) {
    for (int m = 0; m < kModes; ++m) {
        share[m] = 0.0f;
    }
    *winner = -1;
    float remaining = 1.0f;
    int lastPriority = 0x7FFFFFFF;
    while (remaining > 1.0e-6f) {
        // The next priority down.
        int level = -0x7FFFFFFF;
        bool found = false;
        for (int i = 0; i < count; ++i) {
            const float w = list[i].weight;
            if (w > 0.0f && list[i].priority < lastPriority && list[i].priority > level &&
                static_cast<int>(list[i].mode) < kModes) {
                level = list[i].priority;
                found = true;
            }
        }
        if (!found) {
            break;
        }
        lastPriority = level;
        float sum = 0.0f;
        for (int i = 0; i < count; ++i) {
            if (list[i].priority == level && list[i].weight > 0.0f &&
                static_cast<int>(list[i].mode) < kModes) {
                sum += std::fmin(1.0f, list[i].weight);
            }
        }
        const float take = std::fmin(sum, remaining);
        for (int i = 0; i < count; ++i) {
            if (list[i].priority == level && list[i].weight > 0.0f &&
                static_cast<int>(list[i].mode) < kModes) {
                share[static_cast<int>(list[i].mode)] +=
                    take * std::fmin(1.0f, list[i].weight) / sum;
            }
        }
        remaining -= take;
    }
    const float used = 1.0f - remaining;
    if (!(used > 1.0e-6f)) {
        return false;
    }
    // The largest share wins; a tie goes to the later mode (the modes are in the order of
    // their usual priority).
    float best = -1.0f;
    for (int m = 0; m < kModes; ++m) {
        share[m] /= used;
        if (share[m] > 0.0f && share[m] >= best - 1.0e-6f) {
            best = share[m];
            *winner = m;
        }
    }
    return true;
}

class Resolver {
public:
    static constexpr float kGap = 0.5f;  // s: a longer gap (menu, load) starts again

    void Reset() {
        valid_ = false;
        ride_.Reset();
    }

    // Goes on from this anchor (world cm, with his newest root), as if it had always been
    // there: switching from camera_legacy.txt does not jump.
    void Seed(const float anchor[3], const float liveRoot[3]) {
        for (int i = 0; i < 3; ++i) {
            axis_[i].value = anchor[i] - liveRoot[i];
            axis_[i].speed = 0.0f;
        }
        valid_ = true;
    }
    bool seeded() const { return valid_; }

    // Each image. `out` is the anchor in the world (cm): his newest root plus the smoothed
    // offset; the eye offset and the player's head pose are added after. `rideTime` is
    // ride_camera.txt's (0: the horse's height is left alone).
    Result Update(const Proposal* list, int count, const float liveRoot[3], float dt,
                  float out[3], float rideTime = cameramath_RideTime()) {
        Result result;
        for (int i = 0; i < count; ++i) {
            if (list[i].weight > 0.0f && static_cast<int>(list[i].mode) < kModes) {
                result.proposing |= 1u << static_cast<int>(list[i].mode);
            }
        }
        int winner = -1;
        if (!Blend(list, count, result.share, &winner)) {
            for (int i = 0; i < 3; ++i) {
                out[i] = liveRoot[i] + (valid_ ? axis_[i].value : 0.0f);
            }
            return result;
        }
        result.valid = true;
        result.winner = static_cast<Mode>(winner);
        result.centre = CentreAllowed(result.winner);
        float target[3] = {0.0f, 0.0f, 0.0f};
        float horizontal = 0.0f, vertical = 0.0f, horse = NAN;
        for (int i = 0; i < count; ++i) {
            const int m = static_cast<int>(list[i].mode);
            if (m >= kModes || !(list[i].weight > 0.0f) || !(result.share[m] > 0.0f)) {
                continue;
            }
            // Several proposals of one mode: each its part of the mode's share.
            float sameMode = 0.0f;
            for (int k = 0; k < count; ++k) {
                if (list[k].mode == list[i].mode && list[k].weight > 0.0f &&
                    list[k].priority == list[i].priority) {
                    sameMode += std::fmin(1.0f, list[k].weight);
                }
            }
            const float s = result.share[m] * std::fmin(1.0f, list[i].weight) / sameMode;
            for (int a = 0; a < 3; ++a) {
                target[a] += list[i].offset[a] * s;
            }
            horizontal += std::fmax(0.0f, list[i].horizontal) * s;
            vertical += std::fmax(0.0f, list[i].vertical) * s;
            if (m == winner) {
                horse = list[i].horse;
            }
        }
        const bool step = valid_ && dt > 0.0f && dt <= kGap;
        result.snapped = !valid_ || !(dt <= kGap);
        for (int a = 0; a < 3; ++a) {
            result.target[a] = liveRoot[a] + target[a];
            if (!std::isfinite(target[a])) {
                return result;  // keeps the last anchor
            }
            if (step) {
                axis_[a].Step(target[a], dt, a < 2 ? horizontal : vertical);
            } else if (result.snapped) {
                axis_[a].value = target[a];
                axis_[a].speed = 0.0f;
            }
            out[a] = liveRoot[a] + axis_[a].value;
        }
        valid_ = true;
        // On the horse its root carries the slopes at once, and the gait's bounce is smoothed
        // again against it (CameraMath.h RideHeight, as before).
        if (result.winner == Mode::Riding && std::isfinite(horse) && rideTime > 0.0f) {
            out[2] = ride_.Update(out[2], horse, dt, rideTime);
        } else {
            ride_.Reset();
        }
        return result;
    }

private:
    static constexpr float cameramath_RideTime() { return 0.2f; }  // CameraMath.h RideHeight::kTime

    // The ride's own height spring (the same as CameraMath.h RideHeight).
    class RideHeight {
    public:
        void Reset() { valid_ = false; }
        float Update(float eye, float horse, float dt, float time) {
            const float offset = eye - horse;
            if (!valid_ || !(dt > 0.0f) || dt > 0.25f || !(time > 0.0f)) {
                valid_ = true;
                spring_.value = offset;
                spring_.speed = 0.0f;
                return eye;
            }
            spring_.Step(offset, dt, time);
            return horse + spring_.value;
        }

    private:
        bool valid_ = false;
        Spring spring_;
    };

    bool valid_ = false;
    Spring axis_[3];
    RideHeight ride_;
};

// --- The log --------------------------------------------------------------------------------

// One 'anchor:' line a second: which modes proposed, which won (and how often), how far the
// anchor was from its target at most, and whether the auto-centre ran.
class Summary {
public:
    // A mode that places the view on its own path (a cutscene: CutscenePov.h) in this second.
    void Note(Mode mode) { proposing_ |= 1u << static_cast<int>(mode); }

    void Add(const Result& result, const float anchor[3]) {
        if (!result.valid) {
            ++empty_;
            return;
        }
        proposing_ |= result.proposing;
        ++wins_[static_cast<int>(result.winner)];
        ++images_;
        centre_ += result.centre ? 1 : 0;
        float d = 0.0f;
        for (int a = 0; a < 3; ++a) {
            d += (anchor[a] - result.target[a]) * (anchor[a] - result.target[a]);
        }
        lag_ = std::fmax(lag_, std::sqrt(d));
        last_ = result.winner;
    }

    // Writes the line and starts the next second. Returns false with nothing to say.
    bool Take(char* line, size_t size) {
        if (!images_ && !empty_) {
            return false;
        }
        int used = std::snprintf(line, size, "proposing");
        for (int m = 0; m < kModes && used > 0 && static_cast<size_t>(used) < size; ++m) {
            if (proposing_ & (1u << m)) {
                used += std::snprintf(line + used, size - used, " %s",
                                      ModeName(static_cast<Mode>(m)));
            }
        }
        if (used > 0 && static_cast<size_t>(used) < size) {
            used += std::snprintf(line + used, size - used, "; winner %s (", ModeName(last_));
        }
        bool first = true;
        for (int m = 0; m < kModes && used > 0 && static_cast<size_t>(used) < size; ++m) {
            if (wins_[m]) {
                used += std::snprintf(line + used, size - used, "%s%s %d", first ? "" : ", ",
                                      ModeName(static_cast<Mode>(m)), wins_[m]);
                first = false;
            }
        }
        if (used > 0 && static_cast<size_t>(used) < size) {
            std::snprintf(line + used, size - used,
                          "%s of %d images); up to %.1f cm from its target; auto-centre %d/%d",
                          first ? "none" : "", images_ + empty_, lag_, centre_, images_);
        }
        *this = Summary();
        return true;
    }

private:
    uint32_t proposing_ = 0;
    int wins_[kModes] = {};
    int images_ = 0;
    int empty_ = 0;
    int centre_ = 0;
    float lag_ = 0.0f;
    Mode last_ = Mode::OnFoot;
};

// --- The toggle -----------------------------------------------------------------------------

// camera_legacy.txt (a development switch, and the launcher's Debug page): the camera goes
// back to the old pieces, untouched. The anchor is the default.
enum class Path : uint8_t { Anchor, Legacy };
inline constexpr Path kDefaultPath = Path::Anchor;

inline Path Route(bool legacyFile) { return legacyFile ? Path::Legacy : kDefaultPath; }
inline const char* PathName(Path path) {
    return path == Path::Legacy ? "legacy (camera_legacy.txt)" : "eye anchor";
}

// eye_anchor.txt: "<crouch time s> <crouch drop cm> <sphere radius cm> <margin cm>". A number
// left out or out of range keeps its default.
inline constexpr float kRadius = 8.0f;          // cm: the sphere in his head
inline constexpr float kMargin = 4.0f;          // cm more, for what hangs on a joint
inline constexpr float kCrouchDrop = 60.0f;     // cm: as far under standing as it follows

struct Settings {
    float crouchTime = kCrouchTime;
    float crouchDrop = kCrouchDrop;
    float radius = kRadius;
    float margin = kMargin;
};

inline bool ValidSetting(int index, float value) {
    if (!std::isfinite(value)) {
        return false;
    }
    switch (index) {
        case 0: return value >= 0.0f && value <= 1.0f;
        case 1: return value >= 0.0f && value <= 120.0f;
        case 2: return value >= 0.0f && value <= 30.0f;
        case 3: return value >= 0.0f && value <= 30.0f;
        default: return false;
    }
}

inline Settings ParseSettings(const char* text) {
    Settings s;
    float* field[4] = {&s.crouchTime, &s.crouchDrop, &s.radius, &s.margin};
    const char* p = text ? text : "";
    for (int i = 0; i < 4; ++i) {
        char* end = nullptr;
        const float value = std::strtof(p, &end);
        if (end == p) {
            break;
        }
        if (ValidSetting(i, value)) {
            *field[i] = value;
        }
        p = end;
    }
    return s;
}

// --- Gear near the eyes ---------------------------------------------------------------------

// The head block (the skull, 17, and every joint under it to 493: the face, hair, helmet and
// mask, docs/RE-NOTES.md) went whole (CameraProbe.cpp CollapseHead). With eye_sphere_hide.txt
// only the joints whose part may reach into the sphere are hidden: a joint within the
// sphere's radius, plus a margin, plus `part` (how far its part reaches from it). What is
// further stays drawn: a long helmet brim, the back of the hair. It shows again a little
// further out (kShowMore), so nothing flickers at the edge. The skull itself (17) carries the
// back of the head and the hair: leaving it out of a collapse stretched the face and hair
// (RE-NOTES.md), so it goes with the face whenever any face joint goes.
inline constexpr uint32_t kHeadFirst = 17;
inline constexpr uint32_t kHeadLast = 493;
inline constexpr float kPart = 6.0f;      // cm a part may reach from its joint
inline constexpr float kShowMore = 3.0f;  // cm further before it shows again
inline constexpr float kShrink = 1.0e-4f;

class SphereHide {
public:
    void Clear() {
        for (auto& word : hidden_) {
            word = 0;
        }
        count_ = 0;
    }
    uint32_t count() const { return count_; }
    bool hidden(uint32_t joint) const {
        return joint >= kHeadFirst && joint <= kHeadLast &&
               (hidden_[(joint - kHeadFirst) / 32] >> ((joint - kHeadFirst) % 32)) & 1u;
    }

    // Whether a part on a joint this far (cm) from the sphere's centre is in it.
    static bool Inside(float distance, float radius, float margin, float part = kPart) {
        return distance < radius + margin + part;
    }

    // `joints`: model-space matrices (16 floats, position in 12-14); `centre`: the sphere in
    // the same space. Shrinks each hidden joint where it is (NearCull.h does the same).
    bool Apply(float* joints, uint32_t count, const float centre[3], float radius, float margin,
               float part = kPart) {
        count_ = 0;
        if (count <= kHeadLast || !std::isfinite(centre[0]) || !std::isfinite(centre[1]) ||
            !std::isfinite(centre[2]) || !(radius > 0.0f)) {
            Clear();
            return false;
        }
        bool face = false;
        for (uint32_t joint = kHeadFirst; joint <= kHeadLast; ++joint) {
            const float* m = joints + joint * 16;
            const float d = std::sqrt((m[12] - centre[0]) * (m[12] - centre[0]) +
                                      (m[13] - centre[1]) * (m[13] - centre[1]) +
                                      (m[14] - centre[2]) * (m[14] - centre[2]));
            const uint32_t bit = 1u << ((joint - kHeadFirst) % 32);
            uint32_t& word = hidden_[(joint - kHeadFirst) / 32];
            if (Inside(d, radius, margin, part)) {
                word |= bit;
            } else if (!Inside(d, radius, margin + kShowMore, part)) {
                word &= ~bit;  // further, or not a number
            }
            face = face || (joint != kHeadFirst && (word & bit));
        }
        if (face) {
            hidden_[0] |= 1u;  // the skull goes with the face
        }
        for (uint32_t joint = kHeadFirst; joint <= kHeadLast; ++joint) {
            if (!hidden(joint)) {
                continue;
            }
            float* m = joints + joint * 16;
            for (int row = 0; row < 3; ++row) {
                for (int i = 0; i < 3; ++i) {
                    m[row * 4 + i] *= kShrink;
                }
            }
            ++count_;
        }
        return true;
    }

private:
    uint32_t hidden_[(kHeadLast - kHeadFirst) / 32 + 1] = {};
    uint32_t count_ = 0;
};

}  // namespace tsv::eyeanchor
