#pragma once

// The draw hand with an arrow (the owner after bout 200: "The hand pose for the grabbed arrow
// could be much better"). No game code here, so it is tested on its own
// (tests/arrow_hand_selftest.cpp).
//
// Until now the right hand kept the game's own fingers while the bow was out, and the arrow
// (joint 637) the game's own place in that hand. Seen up close in bouts 199 and 200: the index
// straight along the shaft, the other fingers half open, the arrow through the glove, and
// nothing hooked on the string while drawing. Now, while the right hand has an arrow:
//
//   free     from the quiver to the nock: the shaft pinched near its nock between the thumb
//            and the side of the index finger, the other fingers loosely curled (FingerPose.h's
//            kRightArrow). The arrow is moved, its line kept, so that its nock is kPinchBack
//            behind the pinch (PinchPoint, Seat)
//   hooked   nocked, drawing and full: the index and middle fingers hooked on the string round
//            the nock, the ring and little fingers curled, the thumb relaxed (kRightDraw). The
//            nock is where those two fingers hook (HookPoint): the solve's nock point
//            (ArrowNock.h's Pivot and SolveArrow) and the aim's, so the arrow's nock sits in
//            the hook. The player's share of the right hand is turned to point along the arrow,
//            toward the rest (Straighten), so the wrist is straight and the knuckles lie along
//            the arrow; the game's share of the arms (bow_nock.txt's anim, BowAnim.h) is still
//            the game's
//   the blend  each change of pose, and the arrow's way into the hand and out of it, takes
//            kBlendTime (0.1 s), eased at both ends (Blend). The fingers are all ours: the
//            poses replace the game's bends, whatever share of the arms the game has
//
// Space: Jin's model space, cm; joint matrices are row vectors with the place at 12 to 14.

#include <cmath>
#include <cstring>

#include "game/BowAnim.h"
#include "game/FingerPose.h"
#include "game/NativeArms.h"
#include "game/NativeSword.h"

namespace tsv::arrowhand {

inline constexpr float kBlendTime = 0.1f;      // s from one pose to the next
inline constexpr float kPinchBack = 2.0f;      // cm: the nock behind the pinch
inline constexpr float kRestFromWrist = 9.0f;  // cm along the bow hand: about its knuckles
inline constexpr float kShortLine = 8.0f;      // cm: a rest nearer the wrist gives no line

enum class Pose { None, Free, Hooked };

inline const char* PoseName(Pose pose) {
    switch (pose) {
        case Pose::None: return "none";
        case Pose::Free: return "free";
        case Pose::Hooked: return "hooked";
    }
    return "?";
}

// What the right hand should do: `arrow` whether it has an arrow, `onString` whether that
// arrow is nocked, drawn or full.
inline Pose PoseFor(bool arrow, bool onString) {
    return !arrow ? Pose::None : onString ? Pose::Hooked : Pose::Free;
}

inline float Smooth(float t) {
    const float u = std::fmax(0.0f, std::fmin(1.0f, t));
    return u * u * (3.0f - 2.0f * u);
}

// How far each pose is in. Two eases of kBlendTime: one for the arrow hand against the game's
// own fingers, one between the free hold and the hook. So a change of pose is a cross-fade
// whose shares always add up to how far the arrow hand is in: the game's fingers never show
// through it. An arrow taken while the hand has none comes straight into its pose. A `dt`
// that is not 0 to 0.5 s changes nothing.
class Blend {
public:
    void Update(Pose goal, float dt) {
        if (!(dt >= 0.0f && dt <= 0.5f)) {
            return;
        }
        const float step = dt / kBlendTime;
        in_ = goal != Pose::None ? std::fmin(1.0f, in_ + step) : std::fmax(0.0f, in_ - step);
        if (goal != Pose::None) {
            const float want = goal == Pose::Hooked ? 1.0f : 0.0f;
            if (wasOut_) {
                hook_ = want;  // nothing to blend from
            } else {
                hook_ = hook_ < want ? std::fmin(want, hook_ + step)
                                     : std::fmax(want, hook_ - step);
            }
        }
        wasOut_ = in_ <= 0.0f;
    }

    float in() const { return Smooth(in_); }
    float free() const { return in() * (1.0f - Smooth(hook_)); }
    float hooked() const { return in() * Smooth(hook_); }

private:
    float in_ = 0.0f;    // 0 the game's fingers, 1 ours
    float hook_ = 0.0f;  // 0 the free hold, 1 the hook
    bool wasOut_ = true;
};

// ---------------------------------------------------------------------------------------
// Where the arrow is held, from the posed fingers (FingerPose.h's Finger).

// The pinch: halfway between the thumb's tip and the middle of the index finger's middle bone
// (between its second and third joints), where its side meets the thumb.
inline bool PinchPoint(const fingers::Finger& index, const fingers::Finger& thumb, float out[3]) {
    float p[3];
    for (int k = 0; k < 3; ++k) {
        const float side = 0.5f * (index.joint[2][k] + index.joint[3][k]);
        p[k] = 0.5f * (side + thumb.tip[k]);
    }
    if (!std::isfinite(p[0]) || !std::isfinite(p[1]) || !std::isfinite(p[2])) {
        return false;
    }
    std::memcpy(out, p, sizeof(p));
    return true;
}

// The hook: halfway between the index's and the middle finger's last joints, where the string
// lies in the hooked fingers and the arrow between them. `index` and `middle` are those joints.
inline bool HookPoint(const float index[3], const float middle[3], float out[3]) {
    float p[3], apart[3];
    for (int k = 0; k < 3; ++k) {
        p[k] = 0.5f * (index[k] + middle[k]);
        apart[k] = middle[k] - index[k];
    }
    const float gap = std::sqrt(nativearms::Dot(apart, apart));
    if (!(gap <= 6.0f) || !std::isfinite(p[0]) || !std::isfinite(p[1]) || !std::isfinite(p[2])) {
        return false;  // not two fingers of one hand
    }
    std::memcpy(out, p, sizeof(p));
    return true;
}

// The nock that the solve and the aim use: the right index knuckle (as before) with the game's
// fingers, the hook as far as the hook is in. `hook` null: the knuckle.
inline void NockAt(const float knuckle[3], const float* hook, float hooked, float out[3]) {
    const float u = hook && hooked > 0.0f ? std::fmin(1.0f, hooked) : 0.0f;  // not NAN
    for (int k = 0; k < 3; ++k) {
        out[k] = knuckle[k] + (u > 0.0f ? (hook[k] - knuckle[k]) * u : 0.0f);
    }
}

// How far the arrow must move, its line kept, for its nock to be `back` cm behind `at` along
// it. `held` is the arrow's joint (rigid), `axis` its length in its own frame (toward the
// tip), `along` where its nock is along that from the joint (cm). False, `move` 0, for a joint
// that is not rigid or an axis that is not one.
inline bool Seat(const float held[16], const float axis[3], float along, const float at[3],
                 float back, float move[3]) {
    move[0] = move[1] = move[2] = 0.0f;
    float a[3];
    for (int k = 0; k < 3; ++k) {
        a[k] = axis[0] * held[k] + axis[1] * held[4 + k] + axis[2] * held[8 + k];
    }
    if (!nativesword::Rigid(held) || !nativearms::Normalize(a) || !std::isfinite(along) ||
        !std::isfinite(back) || !std::isfinite(at[0]) || !std::isfinite(at[1]) ||
        !std::isfinite(at[2])) {
        return false;
    }
    for (int k = 0; k < 3; ++k) {
        const float nock = held[12 + k] + a[k] * along;
        move[k] = at[k] - a[k] * back - nock;
    }
    return true;
}

// ---------------------------------------------------------------------------------------
// The wrist.

// About where the arrow rests on the bow hand (`bow`, a hand target): kRestFromWrist along
// its fingers from its wrist.
inline void RestGuess(const nativearms::HandTarget& bow, float out[3]) {
    for (int k = 0; k < 3; ++k) {
        out[k] = bow.wrist[k] + bow.fingers[k] * kRestFromWrist;
    }
}

// The draw hand (`hand`) turned `share` (0 to 1) of the way, the short way about its wrist,
// so that its fingers point at `toward` (the rest): the wrist straight, the knuckles along
// the arrow. Its roll about that line is the hand's own. `hand` itself for a share of 0, a
// rest within kShortLine of the wrist, or a turn that has no one short way (the hand pointing
// straight away from the bow).
inline nativearms::HandTarget Straighten(const nativearms::HandTarget& hand,
                                         const float toward[3], float share) {
    if (!(share > 0.0f)) {
        return hand;
    }
    float line[3] = {toward[0] - hand.wrist[0], toward[1] - hand.wrist[1],
                     toward[2] - hand.wrist[2]};
    const float length = std::sqrt(nativearms::Dot(line, line));
    if (!(length >= kShortLine) || !std::isfinite(length)) {
        return hand;
    }
    for (float& v : line) {
        v /= length;
    }
    float fingers[3] = {hand.fingers[0], hand.fingers[1], hand.fingers[2]};
    bowanim::Turn turn;
    if (!nativearms::Normalize(fingers) || !bowanim::ShortTurn(fingers, line, &turn)) {
        return hand;
    }
    nativearms::HandTarget straight = hand;
    bowanim::Apply(turn, fingers, straight.fingers);
    bowanim::Apply(turn, hand.thumb, straight.thumb);
    return bowanim::Mix(hand, straight, std::fmin(1.0f, share));
}

}  // namespace tsv::arrowhand
