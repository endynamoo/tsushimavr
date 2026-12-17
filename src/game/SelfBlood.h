#pragma once

// The player's own blood (blood.txt, 2026-12-17). The owner, bout 369: "I can notice the blood
// pattern seams on jins arm we need to blend the edges in a bit better." No game or Windows code
// here, so it is tested on its own (tests/blood_selftest.cpp); BloodGame.cpp caps the requests,
// GashGame.cpp (SelfStep) sends the seams' spots.
//
// How the game shows blood on a body [static, build v1053.9.1110.1020: the exe, the shaders in
// its packages and the body's meshes, read offline on 2026-12-17]
//   - The mask is a 3D volume around the body in its rest pose (a compute shader, dispatched from
//     +0x7791F0: the volume's size at [record +0x718], its extents at [[definition +0xD0] +0x30]),
//     so the amount itself has NO seam. For each waiting spot, in order, at a texel of value m:
//       f = 1 - min(1, distance^2 / radius^2);  w = f * amount (and the angles);
//       limit = (limit1 - limit2) * f + limit2;
//       w >= 0: m = max(m, min(max(sqrt(9 m^2 + w) / 3, m + floor), limit));
//       w <  0: m = m + min(w * m, floor).
//     So a spot's limits are the most the mask may reach, and a negative amount takes a SHARE of
//     what is there, fading to nothing at its radius. (With a floor below 0 it takes that much
//     off the whole body: the drying. The seams' spots have a floor of 0.)
//   - Each vertex reads the volume; the pixel shader then compares it with a splatter texture P
//     laid out by the mesh's UVs: blood's opacity = clamp(5 m - 4.4 (1 - P)). So blood is where
//     P > 1 - m / 0.88: at m 0.45 about half of the pattern, from 1.08 all of it, whatever P is
//     (the glossy dark red all over).
//   - THE SEAM is that pattern's UVs: the hands' mesh (hero_body_hands: the hand and the
//     forearm's lower 10 cm) has 0.038 UV units a cm where it ends, the forearm's mesh 0.020. The
//     splatter is twice as big on one side, and cut straight round the arm, 9.7 cm from the wrist
//     on both arms. (The same factor of two as in bout 363's recording, on both arms.)
//   A texture's UVs cannot be changed from here, so the blood is faded out where the two meet:
//   after blood lands on the player, one spot of a negative amount at that place on each forearm.

#include <cmath>
#include <cstdint>

namespace tsv::blood {

inline constexpr float kSelfMost = 0.45f;    // the most of the player's mask and level
inline constexpr float kSeamShare = 0.9f;    // of the blood taken off on the skin at the seam
inline constexpr float kSeamReach = 7.0f;    // cm along the arm, each way, until nothing is taken
inline constexpr float kSeamFromWrist = 9.7f;  // cm (the meshes' border: 9.3 to 10.1 round the arm)
inline constexpr float kSeamSkin = 3.5f;     // cm from the bone to the skin there (3.2 to 3.7)

// The forearm's middle twist joint (ForearmTwist.h kTwist): 12 cm from the wrist, the nearest to
// the seam, and one that skins it. The bone runs along its +X on the left arm, -X on the right.
inline constexpr int32_t kSeamJoint[2] = {509, 557};
inline constexpr int32_t kSeamElbow[2] = {505, 553};
inline constexpr int32_t kSeamHand[2] = {513, 561};
inline constexpr float kSeamJointFromWrist = 12.0f;

// --- The cap ------------------------------------------------------------------------------------

// A request's limits at the amount hook (Blood.h kAmount): `limit1` is final, `limit2` is still to
// be multiplied by (read / 2 + 1 / 2). Neither ends above `most`. True when one was lowered.
inline bool CapLimits(float most, float* limit1, float* limit2, float read) {
    if (!(most >= 0.0f) || most >= 1.0f || !std::isfinite(*limit1) || !std::isfinite(*limit2) ||
        !std::isfinite(read)) {
        return false;
    }
    bool lowered = false;
    if (*limit1 > most) {
        *limit1 = most;
        lowered = true;
    }
    const float scale = 0.5f * read + 0.5f;
    if (scale > 0.0f && *limit2 * scale > most) {
        *limit2 = most / scale;
        lowered = true;
    }
    return lowered;
}

// The level after a request that adds blood, the game's own rule (+0x9D6DBA): for the log's
// "without the cap".
inline float LevelAfter(float level, float amount, float floor, float limit) {
    const float was = std::isfinite(level) && level > 0.0f ? level : 0.0f;
    if (!(amount > 0.0f) || !std::isfinite(amount) || !std::isfinite(limit)) return was;
    const float raised = std::fmax(std::sqrt(9.0f * was * was + amount) / 3.0f, was + floor);
    return std::fmin(1.0f, std::fmax(was, std::fmin(raised, limit)));
}

// SET_BLOOD_LEVEL on the player: never above `most`; a clean (0) as it is.
inline float CapLevel(float level, float most) {
    return most >= 0.0f && level > most ? most : level;
}

// --- The seam -------------------------------------------------------------------------------------

// The shader's own sum for one texel (above), without the angles: what the selftest holds the
// seam's numbers against.
inline float MaskAfter(float m, float distance, float radius, float amount, float floor,
                       float limit) {
    const float f = 1.0f - std::fmin(1.0f, distance * distance / (radius * radius));
    const float w = f * amount;
    const float raised = std::fmax(std::sqrt(std::fmax(0.0f, 9.0f * m * m + w)) / 3.0f, m + floor);
    const float out =
        amount >= 0.0f ? std::fmax(m, std::fmin(raised, limit)) : m + std::fmin(w * m, floor);
    return std::fmax(0.0f, std::fmin(1.0f, out));
}

// The share of the pattern with any blood on it at a mask of `m`, if the splatter texture's values
// were spread evenly (they are not known).
inline float PatternShare(float m) {
    return std::fmax(0.0f, std::fmin(1.0f, m / 0.88f));
}

struct SeamSpot {
    float amount = 0.0f;  // negative; 0: nothing to send
    float radius = 0.0f;
    float alongX = 0.0f;  // cm on the joint's own X
};

// The spot for `side` (0 left, 1 right): `share` (0 to 1) of the blood off on the skin at
// `fromWrist` cm, nothing from `reach` cm along the arm on. The spot sits on the bone, so its
// radius and amount are what give those on the skin, kSeamSkin out.
inline SeamSpot PlanSeam(int side, float share, float reach, float fromWrist) {
    SeamSpot s;
    if (side < 0 || side > 1 || !(share > 0.0f) || !(reach > 0.5f) || !std::isfinite(share) ||
        !std::isfinite(reach) || !std::isfinite(fromWrist)) {
        return s;
    }
    s.radius = std::sqrt(reach * reach + kSeamSkin * kSeamSkin);
    const float onSkin = 1.0f - kSeamSkin * kSeamSkin / (s.radius * s.radius);
    s.amount = -std::fmin(1.0f, share) / onSkin;
    s.alongX = (side == 0 ? 1.0f : -1.0f) * (kSeamJointFromWrist - fromWrist);
    return s;
}

// Whether three joints are a forearm's elbow, middle twist and wrist: the wrist 18 to 36 cm from
// the elbow (24.1, or stretched by the arm's reach) and the middle one half way on that line. Any
// other rig: no spot.
inline bool IsForearm(const float elbow[3], const float middle[3], const float wrist[3]) {
    float length2 = 0.0f, off2 = 0.0f;
    for (int i = 0; i < 3; ++i) {
        const float d = wrist[i] - elbow[i];
        const float o = middle[i] - 0.5f * (elbow[i] + wrist[i]);
        length2 += d * d;
        off2 += o * o;
    }
    return std::isfinite(length2) && std::isfinite(off2) && length2 >= 18.0f * 18.0f &&
           length2 <= 36.0f * 36.0f && off2 <= 4.0f * 4.0f;
}

// When to send a forearm's spot: after blood landed on the player, once the arm is slow (the spot
// is placed on the arm as it is when the renderer takes it) or kMostWaitMs later, and not more
// often than every kAgainMs. `room`: the record takes another spot.
class SeamWait {
public:
    static constexpr float kSlow = 60.0f;  // cm/s
    static constexpr uint64_t kMostWaitMs = 800;
    static constexpr uint64_t kAgainMs = 150;

    void Landed(uint64_t now) {
        if (!due_) {
            due_ = true;
            since_ = now;
        }
    }
    void Clear() { due_ = false; }
    bool due() const { return due_; }
    uint64_t waited(uint64_t now) const { return due_ && now > since_ ? now - since_ : 0; }
    float speed() const { return speed_; }

    // Each camera update while due. True: send it now.
    bool Step(uint64_t now, const float at[3], bool room) {
        if (tick_ == 0 || now < tick_ || now - tick_ > 250) {
            speed_ = kSlow * 10.0f;  // not known: as fast
            Keep(now, at);
        } else if (now - tick_ >= 15) {
            float d2 = 0.0f;
            for (int i = 0; i < 3; ++i) d2 += (at[i] - at_[i]) * (at[i] - at_[i]);
            speed_ = std::sqrt(d2) * 1000.0f / static_cast<float>(now - tick_);
            Keep(now, at);
        }
        if (!due_ || !room || (sent_ != 0 && now - sent_ < kAgainMs)) return false;
        if (!(speed_ <= kSlow) && now - since_ < kMostWaitMs) return false;
        due_ = false;
        sent_ = now;
        return true;
    }

private:
    void Keep(uint64_t now, const float at[3]) {
        tick_ = now;
        for (int i = 0; i < 3; ++i) at_[i] = at[i];
    }
    bool due_ = false;
    uint64_t since_ = 0, sent_ = 0, tick_ = 0;
    float at_[3] = {};
    float speed_ = 0.0f;
};

// When a change of the player's level is worth a line: a rise of 0.02, a fall of 0.1 or to none.
inline bool LevelNews(float said, float now) {
    const float a = std::isfinite(said) && said > 0.0f ? said : 0.0f;
    const float b = std::isfinite(now) && now > 0.0f ? now : 0.0f;
    return b >= a + 0.02f || b <= a - 0.1f || (b == 0.0f && a > 0.0f);
}

}  // namespace tsv::blood
