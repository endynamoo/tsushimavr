#pragma once

#include <cmath>
#include <cstdint>

// Draws the horse backing up. The game cannot: it turns the horse around and walks it
// away. So the drawn horse keeps facing the way it did, and its legs swing the other way.
// The game's own horse is not changed. Pure math, tested offline in
// tests/native_horse_selftest.cpp. Joints are row-vector matrices in centimetres, in the
// horse's root frame: +X forward, +Y left, +Z up. Its root never tilted in the recording.
//
// Mapped on 2026-11-29 from 560 recorded riding poses of one horse (122 joints), by which
// joints keep a fixed place in each other's frames.
namespace tsv::nativehorse {

inline constexpr uint32_t kJoints = 122;
inline constexpr uint32_t kSaddle = 6;  // (-37, 0, 148). Jin's root is at about -36 to -28

struct Leg {
    uint32_t top, last;  // shoulder blade or hip, down to the hoof
    uint32_t hoof;       // from this joint down, it moves in one piece and never turns
    uint32_t extra;      // four extra joints: three at the hoof, then one above it
    float rest;          // how far ahead of the top the hoof is on average, cm
};
// The rests are means from 72 samples at 60 to 250 cm/s, averaged left and right.
inline constexpr Leg kLegs[4] = {{64, 70, 69, 104, 16.0f},   // front left
                                 {71, 77, 76, 113, 16.0f},   // front right
                                 {86, 91, 90, 109, 8.0f},    // hind left
                                 {92, 97, 96, 118, 8.0f}};   // hind right
inline constexpr float kMostStretch = 0.10f;  // of a leg. Past it, the step gets shorter

// The neck. Each joint turns with everything below it, up to kNeckLast.
inline constexpr uint32_t kNeck[4] = {21, 22, 23, 24};
inline constexpr uint32_t kNeckLast = 61;
inline constexpr uint32_t kHead = 26;

// These sit on the root and stay there.
inline bool OnRoot(uint32_t joint) {
    return joint <= 1 || (joint >= 98 && joint <= 103) || joint == 108 || joint == 117;
}

inline constexpr float kRaised = 60.0f;  // a hoof this close under its top is not a step
inline constexpr float kFade = 50.0f;
inline constexpr float kMostBend = 1.74532925f;  // 100 degrees
inline constexpr float kSway = 0.17453293f;      // 10 degrees: left alone
inline constexpr float kPastSway = 0.10f;        // how much of the rest is kept

inline float Wrap(float angle) { return std::remainder(angle, 6.28318531f); }

// Rotates a row of x and z about the Y axis: a positive angle moves -Z toward +X, so a
// hanging leg swings forward.
inline void SwingXZ(float* v, float c, float s) {
    const float x = v[0], z = v[2];
    v[0] = c * x - s * z;
    v[2] = s * x + c * z;
}

// Moves one hoof by `shift` along X. The hoof moves in one piece and does not turn, so it
// stays flat at the height it had. The leg above it swings, and stretches a little, to
// meet it exactly. (Turning the hoof back level around its lowest joint, as the first
// version did, pulled it away from the joint above.)
inline void ShiftHoof(float* joints, const Leg& leg, float shift) {
    const float* topAt = joints + leg.top * 16 + 12;
    const float* hoofAt = joints + leg.hoof * 16 + 12;
    const float top[3] = {topAt[0], topAt[1], topAt[2]};
    const float x = hoofAt[0] - top[0], z = hoofAt[2] - top[2];
    const float before = std::hypot(x, z);
    if (!std::isfinite(shift) || !(z < -kRaised) || !(before < 250.0f)) {
        return;  // not a standing leg: rearing, jumping or a bad pose
    }
    // Fades out as the leg is raised further, so that limit has no edge.
    const float low = std::fmin((-z - kRaised) / kFade, 1.0f);
    shift *= low * low * (3.0f - 2.0f * low);
    // The step gets shorter before the leg gets too long. There is no limit the other
    // way: the leg is shortest straight under its top, so one would jump from one side
    // of that to the other. The fade above keeps it small.
    const float longest = before * (1.0f + kMostStretch);
    const float furthest = std::sqrt(std::fmax(0.0f, longest * longest - z * z));
    shift = std::fmax(-furthest, std::fmin(furthest, x + shift)) - x;
    const float stretch = std::hypot(x + shift, z) / before;
    const float angle = std::atan2(x + shift, -z) - std::atan2(x, -z);
    const float c = std::cos(angle), s = std::sin(angle);
    const auto swing = [&](uint32_t joint) {
        float* m = joints + joint * 16;
        for (int row = 0; row < 3; ++row) {
            SwingXZ(m + row * 4, c, s);
        }
        float from[3] = {m[12] - top[0], m[13] - top[1], m[14] - top[2]};
        SwingXZ(from, c, s);
        m[12] = top[0] + from[0] * stretch;
        m[14] = top[2] + from[2] * stretch;
    };
    for (uint32_t joint = leg.top + 1; joint < leg.hoof; ++joint) {
        swing(joint);
    }
    swing(leg.extra + 3);
    for (uint32_t joint = leg.hoof; joint <= leg.last; ++joint) {
        joints[joint * 16 + 12] += shift;
    }
    for (uint32_t joint = leg.extra; joint < leg.extra + 3; ++joint) {
        joints[joint * 16 + 12] += shift;
    }
}

// Takes out the neck's bend to the side, by `amount` (0 to 1). The game bends it hard
// into its turn (seen in a recording on 2026-11-29), so the drawn horse looked as if it
// was turning. The bend is shared between four joints, and only turns about Z, so the
// neck still nods.
inline void StraightenNeck(float* joints, float amount) {
    if (!(amount > 0.001f)) {
        return;
    }
    const float u = std::fmin(amount, 1.0f);
    const float* base = joints + kNeck[0] * 16 + 12;
    const float* head = joints + kHead * 16 + 12;
    const auto side = [&] { return std::atan2(head[1] - base[1], head[0] - base[0]); };
    const float start = side();
    if (!std::isfinite(start) || std::fabs(start) > kMostBend ||
        std::hypot(head[0] - base[0], head[1] - base[1]) < 10.0f) {
        return;  // pointing up, down or back: there is no side bend to measure
    }
    // Its natural sway stays. Taking all of the bend out looked stiff in the headset.
    const float size = std::fabs(start);
    const float kept = size <= kSway ? size : kSway + (size - kSway) * kPastSway;
    const float goal = start + (std::copysign(kept, start) - start) * u;
    // Joints further up move the head less than their own turn, so repeat with what is
    // left.
    for (int pass = 0; pass < 4; ++pass) {
        const float part = (goal - side()) / 4.0f;
        if (std::fabs(part) < 1.0e-4f) {
            break;
        }
        const float c = std::cos(part), s = std::sin(part);
        for (const uint32_t joint : kNeck) {
            const float pivot[2] = {joints[joint * 16 + 12], joints[joint * 16 + 13]};
            for (uint32_t j = joint; j <= kNeckLast; ++j) {
                float* m = joints + j * 16;
                for (int row = 0; row < 3; ++row) {
                    const float x = m[row * 4], y = m[row * 4 + 1];
                    m[row * 4] = c * x - s * y;
                    m[row * 4 + 1] = s * x + c * y;
                }
                const float x = m[12] - pivot[0], y = m[13] - pivot[1];
                m[12] = pivot[0] + c * x - s * y;
                m[13] = pivot[1] + s * x + c * y;
            }
        }
    }
}

// Turns the drawn horse by `angle` around the saddle, so the rider stays over the same
// spot. The game's steps are along +X. Each hoof keeps its step along that line, which
// the turn would reverse: at 180 degrees the swing is mirrored, and in between it is
// scaled by the cosine. `neck` (0 to 1) takes the side bend out of the neck. Returns
// false, changing nothing, when it cannot be used.
inline bool TurnHorse(float* joints, uint32_t count, float angle, float neck = 0.0f) {
    if (count != kJoints || !std::isfinite(angle) || !std::isfinite(neck)) {
        return false;
    }
    if (std::fabs(angle) < 1.0e-4f && !(neck > 0.001f)) {
        return true;
    }
    for (uint32_t i = 0; i < kJoints; ++i) {
        for (int k = 12; k < 15; ++k) {
            if (!std::isfinite(joints[i * 16 + k])) {
                return false;
            }
        }
    }
    StraightenNeck(joints, neck);
    if (std::fabs(angle) < 1.0e-4f) {
        return true;
    }
    const float c = std::cos(angle), s = std::sin(angle);
    for (const Leg& leg : kLegs) {
        const float now = joints[leg.last * 16 + 12] - joints[leg.top * 16 + 12];
        ShiftHoof(joints, leg, (now - leg.rest) * (c - 1.0f));
    }
    const float pivot[2] = {joints[kSaddle * 16 + 12], joints[kSaddle * 16 + 13]};
    for (uint32_t joint = 0; joint < kJoints; ++joint) {
        if (OnRoot(joint)) {
            continue;
        }
        float* m = joints + joint * 16;
        for (int row = 0; row < 3; ++row) {
            const float x = m[row * 4], y = m[row * 4 + 1];
            m[row * 4] = c * x - s * y;
            m[row * 4 + 1] = s * x + c * y;
        }
        const float x = m[12] - pivot[0], y = m[13] - pivot[1];
        m[12] = pivot[0] + c * x - s * y;
        m[13] = pivot[1] + s * x + c * y;
    }
    return true;
}

// Moves the whole drawn horse sideways (x and y in its root frame, cm). Its rider and
// the camera are expected to come along, as they do when it turns.
inline bool MoveHorse(float* joints, uint32_t count, float x, float y) {
    if (count != kJoints || !std::isfinite(x) || !std::isfinite(y)) {
        return false;
    }
    for (uint32_t joint = 0; joint < kJoints; ++joint) {
        if (!OnRoot(joint)) {
            joints[joint * 16 + 12] += x;
            joints[joint * 16 + 13] += y;
        }
    }
    return true;
}

// Keeps the drawn horse on a straight line while the game's horse curves around. Backing
// up only goes straight back, and riding off only goes forward, until the two face the
// same way. It always covers at least kPace of the distance the game's horse does:
// waiting while that turned looked like a pause of a second or more. The difference is
// kept as an offset from the game's horse, at most kMost.
// In ordinary riding it closes slowly, and only while the horse moves, so the view never
// slides at rest.
class HorsePath {
public:
    enum class Mode { Game, Back, Off };
    static constexpr float kMost = 200.0f;  // cm
    static constexpr float kPace = 0.6f;

    float x() const { return offset_[0]; }  // world, cm
    float y() const { return offset_[1]; }

    // `at` is the game's saddle in the world, and `heading` the way the drawn horse
    // faces. Back is from the start of a backup until riding off, which is Off.
    void Update(Mode mode, bool riding, const float at[2], float heading, float dt) {
        if (!riding || !std::isfinite(at[0]) || !std::isfinite(at[1]) ||
            !std::isfinite(heading) || !(dt >= 0.0f) || dt > 0.5f) {
            valid_ = false;
            offset_[0] = offset_[1] = 0.0f;
            return;
        }
        const float d[2] = {at[0] - last_[0], at[1] - last_[1]};
        const bool first = !valid_;
        last_[0] = at[0];
        last_[1] = at[1];
        valid_ = true;
        const float moved = std::hypot(d[0], d[1]);
        if (first || moved > kTeleport) {
            offset_[0] = offset_[1] = 0.0f;
            return;
        }
        if (mode == Mode::Game) {
            const float size = std::hypot(offset_[0], offset_[1]);
            const float close = std::fmin(size, moved * kClose);
            if (size > 0.0f) {
                offset_[0] -= offset_[0] / size * close;
                offset_[1] -= offset_[1] / size * close;
            }
            return;
        }
        const float ahead[2] = {std::cos(heading), std::sin(heading)};
        float along = d[0] * ahead[0] + d[1] * ahead[1];
        along = mode == Mode::Back ? std::fmin(along, -kPace * moved)
                                   : std::fmax(along, kPace * moved);
        offset_[0] += ahead[0] * along - d[0];
        offset_[1] += ahead[1] * along - d[1];
        // At the limit it is pulled along by the game's horse.
        const float size = std::hypot(offset_[0], offset_[1]);
        if (size > kMost) {
            offset_[0] *= kMost / size;
            offset_[1] *= kMost / size;
        }
    }

private:
    static constexpr float kTeleport = 150.0f;  // in one image
    static constexpr float kClose = 0.15f;      // of the distance the horse moves
    bool valid_ = false;
    float last_[2] = {};
    float offset_[2] = {};
};

// The speed of the game's own horse (cm/s), smoothed. Jin's speed cannot be used: he
// moves with the drawn horse, so he looked stopped while that was held back. The stick
// push then rose to over 0.55 (about 0.39 is enough), and the horse rushed.
class HorseSpeed {
public:
    float speed() const { return std::hypot(velocity_[0], velocity_[1]); }

    // False when there is no speed yet, after a gap, a teleport or a bad reading.
    bool Update(const float root[2], float dt) {
        const bool good = std::isfinite(root[0]) && std::isfinite(root[1]) && dt > 0.0f &&
                          dt <= 0.5f;
        const float d[2] = {root[0] - last_[0], root[1] - last_[1]};
        const bool usable = good && valid_ && std::hypot(d[0], d[1]) < 150.0f;
        valid_ = std::isfinite(root[0]) && std::isfinite(root[1]);
        for (int i = 0; i < 2; ++i) {
            last_[i] = valid_ ? root[i] : 0.0f;
            velocity_[i] = usable ? velocity_[i] + (d[i] / dt - velocity_[i]) *
                                                       (1.0f - std::exp(-dt / 0.08f))
                                  : 0.0f;
        }
        return usable;
    }

private:
    bool valid_ = false;
    float last_[2] = {};
    float velocity_[2] = {};
};

// Which way the drawn horse faces, as a world heading. It holds still from the start of
// a backup, and after it too: the game's horse faces the other way by then, so going
// back to it at once would spin the drawn one. When the player rides off, the game's
// horse usually turns back toward the drawn one, so that waits for it. They start about
// 180 degrees apart, where the short way round is not clear, and chasing it can go the
// long way. The drawn one moves only when they are close, or when the game's horse
// stops getting closer.
// Riding off to a side is different: the game's horse goes to where the stick points and
// never to the drawn one. Waiting for it to stop turning left the drawn horse facing
// the old way while the game's one was at 450 cm/s, so it was dragged sideways and then
// swung round (logged on 2026-11-29). So it turns to where the stick points at once.
class HorseHeading {
public:
    // How much of the neck's side bend to take out, 0 to 1. Full while the drawn horse
    // holds its direction, and it goes as the two join, when the bend is real again.
    float neck() const { return neck_; }

    HorsePath::Mode path() const {
        return mode_ == Mode::Hold   ? HorsePath::Mode::Back
               : mode_ == Mode::Join ? HorsePath::Mode::Off
                                     : HorsePath::Mode::Game;
    }

    // Returns the turn to add to the game's heading, in radians. `backing` is the slow
    // walk, and `pulling` includes the stop before it. `pushing` is any stick input, and
    // `goal` is the world heading it points to, or NAN when that is not known.
    float Update(float root, bool riding, bool backing, bool pulling, bool pushing,
                 float dt, float goal = NAN) {
        if (!riding || !std::isfinite(root) || !(dt >= 0.0f) || dt > 0.5f) {
            mode_ = Mode::Game;
            valid_ = false;
            pushed_ = 0.0f;
            neck_ = 0.0f;
            return 0.0f;
        }
        if (backing) {
            // From the image before this one: the game may have started to turn already.
            if (mode_ == Mode::Game && !valid_) {
                heading_ = root;
            }
            mode_ = Mode::Hold;
        }
        // `pushing` stays true for 0.1 s after the player lets go. Taking that as riding
        // off spun the horse round after every backup, so a push has to last.
        pushed_ = pushing && !pulling ? pushed_ + dt : 0.0f;
        if (mode_ == Mode::Hold && pushed_ >= kRideOff) {
            mode_ = Mode::Join;
            closest_ = 10.0f;  // more than any angle
            stuck_ = 0.0f;
            joining_ = false;
            aimed_ = 0.0f;
            aimSpeed_ = 0.0f;
            aiming_ = std::isfinite(goal) && std::fabs(Wrap(goal - heading_)) > kSide;
        }
        if (mode_ == Mode::Join) {
            if (aiming_ && !joining_) {
                aimed_ += dt;
                const float left = std::isfinite(goal) ? Wrap(goal - heading_) : 0.0f;
                if (!pushing || pulling || !std::isfinite(goal) || aimed_ > kAimTime ||
                    std::fabs(left) < kAimDone) {
                    aiming_ = false;  // from here it joins as it does going straight
                    closest_ = 10.0f;
                    stuck_ = 0.0f;
                } else {
                    // Eases in, and out again over the last few degrees.
                    aimSpeed_ = std::fmin(aimSpeed_ + kAimEase * dt,
                                          std::fmin(kAimSpeed, std::fabs(left) * 6.0f));
                    const float turn = std::fmin(aimSpeed_ * dt, std::fabs(left));
                    heading_ = Wrap(heading_ + std::copysign(turn, left));
                }
            }
            const float off = Wrap(root - heading_);
            const float size = std::fabs(off);
            if (aiming_) {
                // Its own turn changes the gap, so that says nothing about the game's.
                stuck_ = 0.0f;
            } else if (size < closest_ - kCloser) {
                closest_ = size;
                stuck_ = 0.0f;
            } else {
                stuck_ += dt;
            }
            // After aiming, both turns together must stay within the limit.
            const float step = std::fmax(0.0f, kJoinSpeed - (aiming_ ? aimSpeed_ : 0.0f)) * dt;
            if (size <= step) {
                mode_ = Mode::Game;
            } else if (joining_ || size < kNear || stuck_ > kStuck) {
                joining_ = true;  // its own movement must not look like the game's
                aiming_ = false;
                heading_ = Wrap(heading_ + (off > 0.0f ? step : -step));
            }
        }
        valid_ = true;
        neck_ += ((mode_ == Mode::Hold ? 1.0f : 0.0f) - neck_) *
                 (1.0f - std::exp(-dt / (mode_ == Mode::Hold ? kNeckIn : kNeckOut)));
        if (neck_ < 0.001f) {
            neck_ = 0.0f;
        }
        if (mode_ == Mode::Game) {
            heading_ = root;
            return 0.0f;
        }
        return Wrap(heading_ - root);
    }

private:
    enum class Mode { Game, Hold, Join };
    static constexpr float kJoinSpeed = 3.49065850f;  // 200 degrees per second
    static constexpr float kNear = 0.13962634f;       // 8 degrees: 30 swung and came back
    static constexpr float kCloser = 0.005f;          // radians: more than noise
    static constexpr float kStuck = 0.25f;            // seconds
    static constexpr float kRideOff = 0.25f;
    static constexpr float kSide = 0.61086524f;      // 35 degrees: closer is straight on
    static constexpr float kAimSpeed = 2.26892803f;  // 130 degrees per second
    static constexpr float kAimEase = 10.4719755f;   // 600 degrees per second, each second
    static constexpr float kAimDone = 0.05235988f;   // 3 degrees
    static constexpr float kAimTime = 1.5f;          // seconds, if the stick keeps moving
    static constexpr float kNeckIn = 0.12f;
    static constexpr float kNeckOut = 0.30f;
    Mode mode_ = Mode::Game;
    bool valid_ = false;
    float heading_ = 0.0f;  // of the drawn horse
    float closest_ = 0.0f;
    float stuck_ = 0.0f;
    float neck_ = 0.0f;
    float pushed_ = 0.0f;  // seconds, not pulling back
    bool joining_ = false;  // the drawn horse is turning to the game's
    bool aiming_ = false;   // the drawn horse is turning to where the stick points
    float aimed_ = 0.0f;    // seconds
    float aimSpeed_ = 0.0f;
};

}  // namespace tsv::nativehorse
