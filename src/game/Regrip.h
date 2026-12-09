#pragma once

// The main hand changes on a weapon held in two hands: it must not move. No game code here, so
// it can be tested on its own (regrip_selftest).
//
// The owner, bout 243 (09:38:42): "Two-handing is almost done. There are weird instances where
// I grip the bottom of the hilt and then the top, and it glitched my orientation, and it would
// snap my hands up."
//
// Why (tsushimavr.log 09:38:35-09:38:40): each time the main hand changed with the other hand
// still on the handle (the PASS: the right let go with the left on its hilt; the HAND-OVER: the
// left let go with the right on it), the katana was TAKEN again in the new main hand's standard
// grip: its place along the hilt reset (the hand-over put the right back at slide 0, wherever it
// held), its turn round the handle that hand's solo grip (the left's is its two-hand grip turned
// by left_roll, -90 degrees, from the one it was posed in as the second hand), its way decided
// again by the hand's lie (across the handle: the LAST grip, which may be the other way round),
// and the blade went at once from where it was to where that grip puts it. The new main hand,
// posed on the handle until then, went at once to where the player's hand is.
//
// Now, at a pass or a hand-over (never at a fresh take from a free hand, which still snaps):
//   - the place along the handle is where the new main hand already is (KatanaSlideAt);
//   - the way is the one that keeps the blade pointing where it points (KeepWay);
//   - the blade is turned round its own handle (Spec::roll, for as long as it is held this way)
//     so that it lies round it as it does now (KeepRoll; Keep does all three);
//   - whatever is left (the player's hand tilted off the handle, a place the grip cannot reach)
//     is eased out over kEase: the blade stays with the new main hand as it was at the change,
//     and the hand glides from there to the player's (Glide).

#include <cmath>
#include <cstdint>

#include "game/DualWield.h"
#include "game/HeldBlade.h"
#include "game/HiltAnchor.h"
#include "game/NativeDraw.h"
#include "game/NativeSword.h"

namespace tsv::regrip {

inline constexpr float kEase = 0.15f;  // s to ease what is left after a change of main hand

// The katana's slide (hilt::Middle) that puts a hand's fingers' middle at `middle` (cm along its
// Z), as far as a hand alone may hold it (hilt::kLowest to 0). Not a number: 0.
inline float KatanaSlideAt(float middle) {
    if (!std::isfinite(middle)) {
        return 0.0f;
    }
    return std::fmax(hilt::kLowest, std::fmin(0.0f, middle - hilt::Middle(0.0f)));
}

// The way that keeps the blade pointing as it does: `dot` is the new hand's FORWARD grip's Z on
// the blade's Z (DualWield.h ChooseGrip's). Any lean either way counts (no across: the blade
// already points one way); not a number: `fallback`.
inline dualwield::Grip KeepWay(float dot, dualwield::Grip fallback) {
    if (!std::isfinite(dot)) {
        return fallback;
    }
    return dot >= 0.0f ? dualwield::Grip::Forward : dualwield::Grip::Reverse;
}

// Degrees to turn `fromHand` round its own Z (DualWield.h RollAboutZ) so that its X lies as
// `current`'s does, round that Z. 0 when `current`'s X runs along it.
inline float KeepRoll(const float fromHand[16], const float current[16]) {
    const float x = current[0] * fromHand[0] + current[1] * fromHand[1] + current[2] * fromHand[2];
    const float y = current[0] * fromHand[4] + current[1] * fromHand[5] + current[2] * fromHand[6];
    if (!(std::hypot(x, y) > 1.0e-3f)) {
        return 0.0f;
    }
    return std::atan2(y, x) * 57.29578f;
}

// Degrees between two frames' Z, and cm between their points `along` their Z.
inline float AxisAngle(const float a[16], const float b[16]) {
    const float d = a[8] * b[8] + a[9] * b[9] + a[10] * b[10];
    return std::acos(std::fmax(-1.0f, std::fmin(1.0f, d))) * 57.29578f;
}
inline float PointApart(const float a[16], const float b[16], float along) {
    const float z[3] = {0.0f, 0.0f, along};
    float pa[3], pb[3];
    nativedraw::ToModel(z, a, pa);
    nativedraw::ToModel(z, b, pb);
    return std::hypot(pa[0] - pb[0], pa[1] - pb[1], pa[2] - pb[2]);
}
// Degrees between two frames as a whole (the largest of their axes' angles).
inline float FrameAngle(const float a[16], const float b[16]) {
    float most = 0.0f;
    for (int r = 0; r < 3; ++r) {
        const float d = a[r * 4] * b[r * 4] + a[r * 4 + 1] * b[r * 4 + 1] + a[r * 4 + 2] * b[r * 4 + 2];
        most = std::fmax(most, std::acos(std::fmax(-1.0f, std::fmin(1.0f, d))) * 57.29578f);
    }
    return most;
}

struct Kept {
    bool ok = false;
    float roll = 0.0f;    // degrees round the handle (Spec::roll)
    float dot = NAN;      // the forward grip's Z on the blade's
    float angle = 0.0f;   // degrees the blade from the hand is still off the blade as it is
    float apart = 0.0f;   // and cm at the hand's place on it
};

// The grip a new main hand (its joint `hand`, the hand of `spec->side`) keeps the blade
// `current` in: `spec`'s way and roll are set so that FromHand(*spec, hand) lies as `current`
// does round and along its handle; its slide (the katana's) is the caller's (KatanaSlideAt).
inline Kept Keep(heldblade::Spec* spec, const float hand[16], const float current[16]) {
    Kept k;
    if (!spec || !nativesword::Rigid(hand) || !nativesword::Rigid(current)) {
        return k;
    }
    heldblade::Spec forward = *spec;
    forward.way = dualwield::Grip::Forward;
    forward.roll = 0.0f;
    float frame[16];
    if (!heldblade::FromHand(forward, hand, frame)) {
        return k;
    }
    // Forward, the tanto's blade runs along the grip's Z as the katana's does (HeldBlade.h InGrip).
    k.dot = frame[8] * current[8] + frame[9] * current[9] + frame[10] * current[10];
    spec->way = KeepWay(k.dot, spec->way);
    spec->roll = 0.0f;
    if (!heldblade::FromHand(*spec, hand, frame)) {
        return k;
    }
    k.roll = KeepRoll(frame, current);
    spec->roll = k.roll;
    if (!heldblade::FromHand(*spec, hand, frame)) {
        spec->roll = 0.0f;
        return k;
    }
    k.angle = FrameAngle(frame, current);
    k.apart = PointApart(frame, current, spec->hand);
    k.ok = true;
    return k;
}

// What is left after Keep, eased out: from the change on, the blade goes with the new main hand
// as it was then (Start), and the hand glides from where it holds that blade to the player's own
// over kEase (Share: 1 at the change, 0 after kEase, eased).
class Glide {
public:
    // `hand`: the new main hand's joint (its player's hand), `current`: the blade as it is.
    bool Start(int side, const float hand[16], const float current[16]) {
        active_ = nativesword::Rigid(hand) && nativesword::Rigid(current) &&
                  nativesword::Carry(current, hand, kIdentity, rel_);
        side_ = active_ ? side : -1;
        time_ = 0.0f;
        return active_;
    }
    void Stop() {
        active_ = false;
        side_ = -1;
    }
    // On by `dt` (s); off once kEase is over.
    void Advance(float dt) {
        if (active_ && std::isfinite(dt) && dt > 0.0f) {
            time_ += dt;
            if (time_ >= kEase) {
                Stop();
            }
        }
    }
    bool active() const { return active_; }
    int side() const { return side_; }
    float Share() const {
        if (!active_) {
            return 0.0f;
        }
        const float t = std::fmax(0.0f, std::fmin(1.0f, time_ / kEase));
        return 1.0f - t * t * (3.0f - 2.0f * t);
    }
    // The blade as kept with the hand whose joint is `hand` now.
    bool Kept(const float hand[16], float out[16]) const {
        if (!active_ || !nativesword::Rigid(hand)) {
            return false;
        }
        nativedraw::Compose(rel_, hand, out);
        return nativesword::Rigid(out);
    }

private:
    static constexpr float kIdentity[16] = {1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1};
    bool active_ = false;
    int side_ = -1;
    float time_ = 0.0f;
    float rel_[16] = {1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1};
};

}  // namespace tsv::regrip
