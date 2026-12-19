#pragma once

// Her own view: what the headset needs when the body is the Legends heroine's model
// (docs/FEMALE-SAMURAI.md section 1.3 and stage 3; the owner, 2026-12-18: "Approved let's get it
// done"). Pure data and arithmetic, no game, Windows or OpenXR code; tested by
// heroine_data_selftest. Wired 2026-12-18 (docs/FEMALE-SAMURAI.md 7.5): CameraProbe.cpp's eye offset
// and calibration eye height on her mapped rig, SamuraiCreatorGame.cpp's head hide on her model.
// HeadJointOf and HeadOf(body).block* are NOT used inside the pose hook: the VR body runs there on a
// copy in HIS order (RigMap.h), where his 18 and 17..493 are her head and face.
//
// Two things live here:
//   1. The per-body head: the camera's head joint, the skull, the eyes and the head's joint block,
//      with the rest-pose numbers they come from, and the eye offset rule: eye_offset.txt is
//      calibrated against HIS head joint, so on her the view moves by the difference of her eyes
//      from her head joint against his (about 1 cm back, 2 cm down from the joint; 1.1 cm back,
//      1.5 cm down in the world, her head joint sits 0.6 cm higher).
//   2. Her head-hide list: every group of her model that is her face, brows, hair, a helmet, a
//      hat, a headband or a mask, as the view-only head hide needs them (SamuraiCreatorGame.cpp
//      PublishHeadKeys reads the draw keys of HIS head pieces by name; on her only the 24 shared
//      masks would be found, and her face, brows and hair would stay in her own view).
//
// Numbers: tools/heroine_rig_report.py on the player's own hero.xpps / heroine.xpps (build
// v1053.9.1110.1020), rest pose, cm, model space (+x forward, +y left, +z up, from the root).
// Names only: no game data. Player text never names the model; the log may say "heroine".

#include <cstdint>
#include <string_view>

namespace tsv::heroine {

// --- The body --------------------------------------------------------------------------------

// The creator's Look::body ("hero" today, kept in tsushimavr_look.json): the model the onryō
// wears. Anything but "heroine" is the hero's model.
enum class Body : uint8_t { Hero, Heroine };

inline constexpr const char* kHeroKey = "hero";
inline constexpr const char* kHeroineKey = "heroine";

inline Body BodyOf(std::string_view key) { return key == kHeroineKey ? Body::Heroine : Body::Hero; }
inline const char* BodyKey(Body b) { return b == Body::Heroine ? kHeroineKey : kHeroKey; }

// The joint counts of the two rigs (Appearance.h kJinJoints / kHeroineJoints).
inline constexpr int kHeroJoints = 655;
inline constexpr int kHeroineJoints = 658;

// --- The head, per body ---------------------------------------------------------------------

struct HeadRig {
    int skull;      // c_head
    int head;       // the camera's head joint (HeroRig.h kHead 18 on him)
    int eyeL, eyeR; // l_eye, r_eye
    int blockFirst; // the head's joint block (EyeAnchor.h kHeadFirst..kHeadLast on him: the
    int blockLast;  //   skull's subtree, the collapse fallback and the near cull's head)
    // Rest pose, cm: the head joint's and the eyes' middle (forward, up).
    float headForward, headUp;
    float eyeForward, eyeUp;
};

// His: skull 17 (3.34, 164.83), head 18 (7.20, 165.87), eyes 492/493 middle (11.20, 169.57).
inline constexpr HeadRig kHeroHead = {17, 18, 492, 493, 17, 493, 7.20f, 165.87f, 11.20f, 169.57f};
// Hers: skull 15 (the same place), head 16 (7.16, 166.50), eyes 529/530 middle (10.12, 168.06);
// her face is 516 joints (15..530) to his 477.
inline constexpr HeadRig kHeroineHead = {15, 16, 529, 530, 15, 530, 7.16f, 166.50f, 10.12f, 168.06f};

inline constexpr const HeadRig& HeadOf(Body b) { return b == Body::Heroine ? kHeroineHead : kHeroHead; }

// The eyes from the head joint (what eye_offset.txt holds when it is right for the model):
// his (4.00, 3.70), hers (2.96, 1.56).
inline constexpr float EyeFromHeadForward(const HeadRig& h) { return h.eyeForward - h.headForward; }
inline constexpr float EyeFromHeadUp(const HeadRig& h) { return h.eyeUp - h.headUp; }

// Her eye offset against his, from the head joint: about -1.04 forward, -2.14 up (cm).
inline constexpr float kEyeDeltaForwardCm = EyeFromHeadForward(kHeroineHead) - EyeFromHeadForward(kHeroHead);
inline constexpr float kEyeDeltaUpCm = EyeFromHeadUp(kHeroineHead) - EyeFromHeadUp(kHeroHead);
// Her head joint against his (the camera's joint itself): -0.04 forward, +0.63 up.
inline constexpr float kHeadJointDeltaForwardCm = kHeroineHead.headForward - kHeroHead.headForward;
inline constexpr float kHeadJointDeltaUpCm = kHeroineHead.headUp - kHeroHead.headUp;
// Her eyes in the world against his (what the player sees change): -1.08 forward, -1.51 up.
inline constexpr float kEyeWorldDeltaForwardCm = kHeroineHead.eyeForward - kHeroHead.eyeForward;
inline constexpr float kEyeWorldDeltaUpCm = kHeroineHead.eyeUp - kHeroHead.eyeUp;

struct EyeOffset {
    float forwardCm = 0.0f;
    float upCm = 8.0f;  // CameraProbe.cpp's default with no eye_offset.txt
};

// The eye offset to use on `body`, from the player's eye_offset.txt (calibrated on his head):
// his unchanged; hers moved by the difference above, so the view keeps the same place against
// her eyes as the player tuned against his. The offset is taken in the head joint's frame (as
// eye_offset.txt is); the rest pose's head is upright on both rigs, so the delta is the same
// there [the rig data; check in the headset: her face must never be in view, the view not
// inside her teeth].
inline EyeOffset EyeOffsetFor(Body body, EyeOffset calibrated) {
    if (body != Body::Heroine) return calibrated;
    return {calibrated.forwardCm + kEyeDeltaForwardCm, calibrated.upCm + kEyeDeltaUpCm};
}

// The model's eye height for the auto calibration (AutoCalibrate.h kJinEyeUpCm, 169 on him):
// on her 1.5 cm lower (167.5). Her shoulders, arms and legs are his to the millimetre.
inline float EyeUpCmFor(Body body, float heroEyeUpCm) {
    return body == Body::Heroine ? heroEyeUpCm + kEyeWorldDeltaUpCm : heroEyeUpCm;
}

// The camera's head joint on a rig of `joints` joints (-1: not a rig this knows).
inline int HeadJointOf(int joints) {
    if (joints == kHeroJoints) return kHeroHead.head;
    if (joints == kHeroineJoints) return kHeroineHead.head;
    return -1;
}

// --- Her head-hide list ---------------------------------------------------------------------

// What a head piece is to the view-only head hide (HeadwearKeys.h headwear::Part, the same names
// without None): the face (her face and brows), hair (hairs, the hairband, the hair under a
// hat), a mask, a helmet (helmets, hats, headbands, blindfolds).
enum class HidePart : uint8_t { Face, Hair, Mask, Helmet };

inline const char* HidePartName(HidePart p) {
    switch (p) {
        case HidePart::Face: return "face";
        case HidePart::Hair: return "hair";
        case HidePart::Mask: return "mask";
        case HidePart::Helmet: return "helmet";
    }
    return "?";
}

struct HeadPiece {
    const char* group;  // the group's name: the group is GroupHash(group) = NameHash("<group>_grp")
    HidePart part;
};

// Every head piece of her model (heroine.xpps group index, 190 rows), shown or not: the draw
// keys do not change with the look, so PublishHeadKeys reads them all once a model. 68 groups:
// 7 face, 12 hair, 27 masks, 22 helmets, hats, headbands and blindfolds (the two crossover
// blindfolds included: never offered, but hidden in her view if the game ever shows them).
inline constexpr HeadPiece kHeadPieces[] = {
    // Face (1) and brows (6): the brows by their group names, which name face-scan actors: never
    // player text (the creator labels them Brows 1..6).
    {"jpf_01_head", HidePart::Face},
    {"jpf_eyebrow_chenlynn", HidePart::Face},
    {"jpf_eyebrow_chungcharlet", HidePart::Face},
    {"jpf_eyebrow_kawamurachihiro", HidePart::Face},
    {"jpf_eyebrow_linchristine", HidePart::Face},
    {"jpf_eyebrow_misawayoko", HidePart::Face},
    {"jpf_eyebrow_takahashialpha", HidePart::Face},
    // Hair (10), the hairband, the hair under the Hunter's hat.
    {"jpf_01_hair", HidePart::Hair},
    {"jpf_01_hair_02", HidePart::Hair},
    {"jpf_01_hair_03", HidePart::Hair},
    {"jpf_01_hair_04", HidePart::Hair},
    {"jpf_01_hair_05", HidePart::Hair},
    {"jpf_02_hair", HidePart::Hair},
    {"jpf_hair_tomoe", HidePart::Hair},
    {"jpf_ikeda_hair", HidePart::Hair},
    {"jpf_hunter_hair", HidePart::Hair},
    {"samurai_guardian_kaede_hair", HidePart::Hair},
    {"samurai_guardian_kaede_hairband", HidePart::Hair},
    {"heroine_archer_hat_hair", HidePart::Hair},
    // Masks: the 24 she shares with him (19 hero_ masks and the 5 Oni masks) and 3 of her own.
    {"hero_digital_deluxe_mask", HidePart::Mask},
    {"hero_ghost_armor_rank3_mask", HidePart::Mask},
    {"hero_kamakura_armor_mask", HidePart::Mask},
    {"hero_mask_half_big_mustache", HidePart::Mask},
    {"hero_mask_half_broken", HidePart::Mask},
    {"hero_mask_half_cloth", HidePart::Mask},
    {"hero_mask_half_fox", HidePart::Mask},
    {"hero_mask_half_menpo", HidePart::Mask},
    {"hero_mask_half_menpo_beard", HidePart::Mask},
    {"hero_mask_half_menpo_mustache", HidePart::Mask},
    {"hero_mask_half_monkey", HidePart::Mask},
    {"hero_mask_half_nosy", HidePart::Mask},
    {"hero_mask_half_oldman", HidePart::Mask},
    {"hero_mask_half_skull", HidePart::Mask},
    {"hero_mask_half_twistedrope", HidePart::Mask},
    {"hero_mask_half_wolf", HidePart::Mask},
    {"hero_mask_tengu_crow", HidePart::Mask},
    {"hero_sakai_armor_rank3_mask", HidePart::Mask},
    {"hero_samurai_elite_mask", HidePart::Mask},
    {"oni_mask_01", HidePart::Mask},
    {"oni_mask_02", HidePart::Mask},
    {"oni_mask_03", HidePart::Mask},
    {"oni_mask_04", HidePart::Mask},
    {"oni_mask_05", HidePart::Mask},
    {"hero_mask_half_white_mustache", HidePart::Mask},  // hers only (not on his model)
    {"heroine_sakai_armor_rank3_mask", HidePart::Mask},
    {"heroine_samurai_elite_mask", HidePart::Mask},
    // Helmets (3, two with their simulated parts), the Ronin's hat, the Hunter's hats and straps,
    // headbands, blindfolds.
    {"heroine_sakai_rank1_helmet", HidePart::Helmet},
    {"heroine_sakai_rank1_helmet_dynamics", HidePart::Helmet},
    {"heroine_shimura_rank3_helmet", HidePart::Helmet},
    {"heroine_shimura_rank3_helmet_dynamics", HidePart::Helmet},
    {"heroine_samurai_helmet_rank_5_legends", HidePart::Helmet},
    {"heroine_ronin_armor_rank_2", HidePart::Helmet},  // the Ronin's hat and hood (HeroineLooks.h)
    {"heroine_archer_hat_rank2_3", HidePart::Helmet},
    {"heroine_archer_hat_rank2_straps", HidePart::Helmet},
    {"heroine_archer_hat_rank2_strap_end", HidePart::Helmet},
    {"heroine_archer_hat_rank3", HidePart::Helmet},
    {"heroine_archer_hat_rank3_straps", HidePart::Helmet},
    {"heroine_archer_hat_rank3_strap_06", HidePart::Helmet},
    {"heroine_ghost_headband", HidePart::Helmet},
    {"heroine_ghost_headband_dynamics", HidePart::Helmet},
    {"jpf_hunter_headband_01", HidePart::Helmet},
    {"jpf_hunter_headband_02", HidePart::Helmet},
    {"jpf_hunter_headband_03", HidePart::Helmet},
    {"jpf_hunter_headband_04", HidePart::Helmet},
    {"jpf_hunter_blindfold", HidePart::Helmet},
    {"reiko_hunter_overgrowth_headband", HidePart::Helmet},
    {"jpf_hunter_aloy_blindfold", HidePart::Helmet},      // crossover: never offered
    {"jpf_hunter_aloy_blindfold_ear", HidePart::Helmet},  // crossover: never offered
};
inline constexpr int kHeadPieceCount = static_cast<int>(sizeof(kHeadPieces) / sizeof(kHeadPieces[0]));

// The game's name hash (Appearance.h NameHash: lower case, h = h * 101 + c) of "<group>_grp",
// the key of a model's group index and of FindGroup +0x58D4E0.
inline constexpr uint64_t GroupHash(const char* group) {
    uint64_t h = 0;
    for (const char* s = group; *s; ++s) {
        const char c = *s >= 'A' && *s <= 'Z' ? static_cast<char>(*s - 'A' + 'a') : *s;
        h = h * 101 + static_cast<uint8_t>(c);
    }
    for (const char* s = "_grp"; *s; ++s) h = h * 101 + static_cast<uint8_t>(*s);
    return h;
}

// The head piece a group hash is, or nullptr (for the stage-2 log of her shown groups).
inline const HeadPiece* HeadPieceOf(uint64_t groupHash) {
    for (const HeadPiece& p : kHeadPieces) {
        if (GroupHash(p.group) == groupHash) return &p;
    }
    return nullptr;
}

}  // namespace tsv::heroine
