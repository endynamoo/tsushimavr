#pragma once

#include <cmath>
#include <cstdint>

// Jin's skeleton when it is not the grown man's (docs/FLASHBACK.md). Pure logic, tested in
// tests/hero_rig_selftest.cpp.
//
// The first mission's flashback (young Jin sparring with Lord Shimura under the maple, bout
// 174) plays young Jin with the hero's own pawn class and palette, but his pose job does not
// have the grown Jin's 655 joints. Every edit of the mod's (the head hidden, the arms, the
// legs, the sword) is made for those 655 and was left out, and with it the head the camera
// hangs on: the view fell back to the game's chase camera, and the cutscene POV said "Jin's
// skeleton is not posed".
//
// The view only needs his head. If the other rig keeps the grown one's body chain at its
// start (the hips at 3, the neck at 12, the skull at 17, the head at 18: the face's joints,
// the arms and the rest come after), joint 18 is the head; it is taken only if it looks like
// one: the top of the chain, at a person's height above his root, over his hips. Otherwise the
// view stays the game's, as before. Nothing of the rig is edited.
namespace tsv::herorig {

inline constexpr uint32_t kGrownJoints = 655;  // the grown Jin (CameraProbe.cpp kHeroJoints)
inline constexpr uint32_t kHips = 3;
inline constexpr uint32_t kHead = 18;
inline constexpr uint32_t kChain = kHead + 1;  // joints 0 to 18 are read
inline constexpr float kLowestHeadCm = 70.0f;   // a crouching child's head, at least
inline constexpr float kHighestHeadCm = 210.0f;
inline constexpr float kOverHipsCm = 60.0f;     // the head from the hips, across
inline constexpr float kBelowTopCm = 20.0f;     // the head under the chain's highest joint
// No hidden head on this rig: the eye goes this far in front of his face (along where the
// view faces), out of his skull and hair.
inline constexpr float kEyeForwardCm = 12.0f;

enum class Verdict : uint8_t {
    Grown,     // the grown Jin's 655: the mod's whole body path
    Head,      // another rig whose joint 18 is a head: the view only
    TooFew,    // fewer joints than the chain
    Unread,    // a joint could not be read, or is not a number
    NotAHead,  // joint 18 is not where a head is
};

inline const char* VerdictName(Verdict verdict) {
    switch (verdict) {
    case Verdict::Grown: return "the grown Jin's";
    case Verdict::Head: return "another rig: joint 18 is his head, the view only";
    case Verdict::TooFew: return "too few joints for a head";
    case Verdict::Unread: return "the chain could not be read";
    case Verdict::NotAHead: return "joint 18 is not a head: the view stays the game's";
    }
    return "?";
}

// `count`: the job's joints. `chain`: joints 0 to 18 in his model space (x forward, y left,
// z up, cm, from his root), or null when they could not be read.
inline Verdict Check(uint32_t count, const float (*chain)[3]) {
    if (count == kGrownJoints) {
        return Verdict::Grown;
    }
    if (count < kChain || count > 4096) {
        return Verdict::TooFew;
    }
    if (!chain) {
        return Verdict::Unread;
    }
    float top = -1.0e9f;
    for (uint32_t joint = 0; joint < kChain; ++joint) {
        for (int i = 0; i < 3; ++i) {
            if (!std::isfinite(chain[joint][i]) || std::fabs(chain[joint][i]) > 1000.0f) {
                return Verdict::Unread;
            }
        }
        top = std::fmax(top, chain[joint][2]);
    }
    const float* head = chain[kHead];
    const float* hips = chain[kHips];
    const bool high = head[2] >= kLowestHeadCm && head[2] <= kHighestHeadCm;
    const bool atTop = head[2] >= top - kBelowTopCm && head[2] > hips[2];
    const bool over = std::hypot(head[0] - hips[0], head[1] - hips[1]) <= kOverHipsCm;
    return high && atTop && over ? Verdict::Head : Verdict::NotAHead;
}

}  // namespace tsv::herorig
