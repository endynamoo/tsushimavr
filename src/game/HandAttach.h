#pragma once

// Something held in a hand at a relative grip point: the shared core of the weapon system
// (Weapon.h) and of anything else a hand holds (the reins, later). No game code here, so it can
// be tested on its own (weapon_selftest).
//
// Frames are the mod's: 16 floats, rows X, Y, Z and the place (cm), a point p in a frame's own
// space is at p * frame (NativeDraw.h ToModel), and Compose(a, b) is a, then b.
//
//   - The hand's calibration: each hand's joint turned into its GRIP FRAME (the palm's frame
//     a held thing is authored in): grip = calibration(side) * joint. The left and the right
//     hand differ only here, never in the rules that use the grip frame.
//   - The relative offset: where the held thing sits in the grip frame. Attach() puts it there
//     (thing = offset * grip); OffsetOf() measures it from where the thing and the hand are
//     (offset = thing * inverse(grip)), and HandFor() is the inverse (the hand on the thing).
//   - The snap: of two authored offsets (the way along a handle: +1 or -1), which one a hand
//     that lies along the thing takes (SnapAlong): clearly one way or the other, or else the
//     fallback the caller gives (the thing's last way: there is no hand in the rule).
//   - The blend: from where a thing is shown to where the hand holds it, over a short time
//     (Blend: eased, or a Hermite curve that starts at the thing's own speed, so a caught
//     thing never stops in mid-air).

#include <cmath>
#include <cstring>

#include "game/NativeDraw.h"
#include "game/NativeSword.h"

namespace tsv::attach {

inline constexpr float kIdentity[16] = {1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1};

// A translation along a frame's own Z.
inline void AlongZ(float z, float out[16]) {
    std::memcpy(out, kIdentity, sizeof(kIdentity));
    out[14] = z;
}

// The grip frame of a hand from its joint and its calibration.
inline bool GripFrame(const float calibration[16], const float joint[16], float out[16]) {
    if (!nativesword::Rigid(calibration) || !nativesword::Rigid(joint)) {
        return false;
    }
    nativedraw::Compose(calibration, joint, out);
    return nativesword::Rigid(out);
}

// The thing at `offset` in the grip frame `grip`.
inline bool Attach(const float offset[16], const float grip[16], float out[16]) {
    if (!nativesword::Rigid(offset) || !nativesword::Rigid(grip)) {
        return false;
    }
    nativedraw::Compose(offset, grip, out);
    return nativesword::Rigid(out);
}

// The offset of a thing at `thing` held by the grip frame `grip` (thing * inverse(grip)).
inline bool OffsetOf(const float thing[16], const float grip[16], float out[16]) {
    return nativesword::Carry(thing, grip, kIdentity, out);
}

// The grip frame that holds a thing at `thing` with `offset` (inverse(offset) * thing).
inline bool GripFor(const float offset[16], const float thing[16], float out[16]) {
    return nativesword::Carry(kIdentity, offset, thing, out);
}

// The hand's joint that holds a thing at `thing` with `offset`, through its calibration.
inline bool HandFor(const float calibration[16], const float offset[16], const float thing[16],
                    float out[16]) {
    float both[16];
    if (!nativesword::Rigid(offset) || !nativesword::Rigid(calibration)) {
        return false;
    }
    nativedraw::Compose(offset, calibration, both);
    return nativesword::Carry(kIdentity, both, thing, out);
}

// The snap. `along` is how the grip frame's Z lies along the thing's axis (their dot, -1 to
// 1; NAN unknown). At least `snapCos`: way +1; at most -`snapCos`: way -1; between, or not
// known: `fallback`. The reason, for the log.
enum class Snap { Plus, Minus, Across, Unknown };
inline int SnapAlong(float along, float snapCos, int fallback, Snap* why = nullptr) {
    Snap w = Snap::Unknown;
    int way = fallback;
    if (std::isfinite(along) && std::isfinite(snapCos)) {
        if (along >= snapCos) {
            w = Snap::Plus;
            way = 1;
        } else if (along <= -snapCos) {
            w = Snap::Minus;
            way = -1;
        } else {
            w = Snap::Across;
        }
    }
    if (why) {
        *why = w;
    }
    return way;
}

// The blend into the hand: from `from` (as it was shown), over `seconds`. Without a speed it
// eases in and out; with the thing's own speed (cm/s, `velocity`) it leaves along a Hermite
// curve with that speed and arrives with the hand's (zero relative speed at the end), so it
// never stops in mid-air. The turn is eased either way.
class Blend {
public:
    bool active() const { return active_; }
    float seconds() const { return seconds_; }

    bool Start(const float from[16], float seconds, const float velocity[3] = nullptr) {
        if (!nativesword::Rigid(from) || !(seconds > 0.0f) || !std::isfinite(seconds)) {
            active_ = false;
            return false;
        }
        std::memcpy(from_, from, sizeof(from_));
        seconds_ = seconds;
        time_ = 0.0f;
        hermite_ = velocity && std::isfinite(velocity[0]) && std::isfinite(velocity[1]) &&
                   std::isfinite(velocity[2]);
        for (int k = 0; k < 3; ++k) {
            velocity_[k] = hermite_ ? velocity[k] : 0.0f;
        }
        active_ = true;
        return true;
    }
    void Stop() { active_ = false; }

    // Where it is now on its way to `target` (which may move), after `dt`. False, and `out`
    // untouched, once it is there (or not active).
    bool Update(float dt, const float target[16], float out[16]) {
        if (!active_) {
            return false;
        }
        time_ += dt > 0.0f && std::isfinite(dt) ? dt : 0.0f;
        if (time_ >= seconds_ || !nativesword::Rigid(target)) {
            active_ = false;
            return false;
        }
        const float u = time_ / seconds_;
        float mixed[16];
        if (!nativedraw::Blend(from_, target, nativedraw::SmoothStep(0.0f, 1.0f, u), mixed)) {
            active_ = false;
            return false;
        }
        if (hermite_) {
            // h00 p0 + h10 T v0 + h01 p1 (+ h11 T v1, with v1 the hand's: taken as 0 relative).
            const float u2 = u * u, u3 = u2 * u;
            const float h00 = 2 * u3 - 3 * u2 + 1, h10 = u3 - 2 * u2 + u, h01 = -2 * u3 + 3 * u2;
            for (int k = 0; k < 3; ++k) {
                mixed[12 + k] = h00 * from_[12 + k] + h10 * seconds_ * velocity_[k] + h01 * target[12 + k];
            }
        }
        std::memcpy(out, mixed, sizeof(mixed));
        return true;
    }

private:
    bool active_ = false;
    bool hermite_ = false;
    float from_[16] = {};
    float velocity_[3] = {};
    float seconds_ = 0.1f;
    float time_ = 0.0f;
};

// How long a caught thing glides into the hand: as long as its own speed (at least kGlideSlow)
// needs for the distance, from kGlideLeast to kGlideMost.
inline constexpr float kGlideSlow = 300.0f;   // cm/s
inline constexpr float kGlideLeast = 0.04f;   // s
inline constexpr float kGlideMost = 0.08f;    // s (ForcePull.h kSnapMost: the snap, 2026-12-07)
inline float GlideSeconds(float distance, float speed) {
    const float d = std::isfinite(distance) && distance > 0.0f ? distance : 0.0f;
    const float v = std::isfinite(speed) ? std::fmax(speed, kGlideSlow) : kGlideSlow;
    return std::fmax(kGlideLeast, std::fmin(kGlideMost, d / v));
}

}  // namespace tsv::attach
