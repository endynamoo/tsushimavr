#pragma once

// One joint path for every weapon (the owner, 2026-12-18, playing as the woman: "The woman body has
// VRIK bugs when trying to use the tanto and the katana. On a roof ridge they disappear as well. It
// seems like the weapon code is wired different and it should mirror the katana class").
//
// The weapon code speaks the hero's joint numbers: the katana's scabbard 592 and its drawn joint 637
// (c_prop_1), the tanto's sheath 594 and its spare 639 (c_prop_2, also the bow out), the bow and the
// quiver on the back 5, his hands 513 and 561. Inside the pose hook that is right on any rig: the
// VR body runs on a copy in his order (RigMap.h Gather/Scatter). OUTSIDE it, a carried thing's joint
// (its +0xF0) and the worn model's palette ([pawn+0x278]) are in the WORN rig's own numbers. On the
// Legends heroine's rig (658 joints) his 592 is her right middle finger, his 637 a joint of her
// right leg, his 5 her spine2: so the katana was never found in its scabbard, the ridge hold and the
// koiguchi put it on her leg (it vanished), and the tanto was moved by a leg joint (the arms' IK
// chasing it). Her own names for them: 606, 608, 639, 641, 4, 543, 582 (docs/FEMALE-SAMURAI.md 1.3).
//
// So every weapon goes through the same two words at the game's edge: Joint(his) for a number
// WRITTEN into a thing (or compared with one read raw, or read from the worn palette outside the
// hook), HisJoint(worn) for a number READ from a thing; the rest of the weapon code keeps his. On his
// own rig both are the number itself. Pure (WornFor/HisFor, tested in hero_rig_selftest); the two
// game words are in RigMapGame.cpp (the map armed now).
#include <cstdint>

#include "game/RigMap.h"

namespace tsv::weapons {

// The hero's joints the weapon code hangs things on or reads (logged with their numbers on the rig
// once it is mapped; every one must be found by name).
struct Named {
    const char* what;
    uint32_t his;
};
inline constexpr Named kJoints[] = {
    {"the bow and quiver put away (his back)", 5},
    {"the left hand", 513},
    {"the right hand", 561},
    {"the katana's scabbard", 592},
    {"the tanto's sheath", 594},
    {"prop 1 (the katana drawn, the tanto out, the arrow)", 637},
    {"prop 2 (the bow out, the tanto's spare)", 639},
};
inline constexpr int kJointCount = static_cast<int>(sizeof(kJoints) / sizeof(kJoints[0]));

// His joint `his` on the rig of `m` (null: his own rig, the number itself). `missing` (if given):
// true when that rig has no joint for it (no name of his and nothing standing in): `his` is given
// back unchanged then (the caller logs it).
inline uint32_t WornFor(const rigmap::Map* m, uint32_t his, bool* missing = nullptr) {
    if (missing) *missing = false;
    if (!m) return his;
    const int asked = static_cast<int>(his);
    const int worn = rigmap::WornOf(*m, asked);
    if (worn < 0 && asked >= 0) {
        if (missing) *missing = true;
        return his;
    }
    return static_cast<uint32_t>(worn);
}

// A joint number read from a thing on the rig of `m` (null: his own) in his numbers; one of that
// rig's own joints as rigmap::kOwnBase + it (matches none of his; WornFor gives it back).
inline uint32_t HisFor(const rigmap::Map* m, uint32_t worn) {
    if (!m) return worn;
    return static_cast<uint32_t>(rigmap::HisOf(*m, static_cast<int>(worn)));
}

// The game's side (RigMapGame.cpp), any thread: the same on the rig worn now (the map the pose hook
// runs on; none armed: his own rig). Joint logs a joint the rig lacks once.
uint32_t Joint(uint32_t his);
uint32_t HisJoint(uint32_t worn);

}  // namespace tsv::weapons
