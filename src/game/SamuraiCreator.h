#pragma once

// "Samurai", the samurai creator v1 (docs/SAMURAI-CREATOR-RESEARCH.md section 6; the
// owner, 2026-12-14: "make a samurai character creator ... in the VR menu, where we would render
// the model there ... a lot of different options, and even maybe choosing the Legends attack
// sounds"). Pure: no game, Windows or OpenXR code, tested by samurai_creator_selftest; the game's
// side is SamuraiCreatorGame.cpp.
//
// A page of the in-game VR menu ("Samurai") with six rows: hair (20 choices), beard,
// class look (the Legends classes' armour on the hero's own model, or your own armour), mask,
// helmet, and the voice (Sounds). The look is the hero model's own mesh groups (`<mesh>_grp`, the
// game's AddGroup +0x587700 / RemoveGroup +0x58F150 by name hash), put back whenever the game's
// own gear refresh (+0x8DC9D0) changes them; the voice is a Legends class's own (HeroVoice.h: each
// line the game asks for in the hero's voice is asked again in the class's, or silenced), so the
// game's hero never speaks (2026-12-18, research section 7). While the page is open the view
// steps out of the body to look at it (Preview below), and goes back when the page closes. The
// VR menu's pause would stop the
// game's camera (2026-12-15 logs: "floating ui: play -> menu, map or loading (camera not posed
// for a while)" half a second after every opening, and no "creator: preview ON" ever), so the
// page asks the menu for a near stop instead (preview_time).
//
// Player-facing text is gender-neutral ("you", "your samurai"). The body is the hero's model for
// now; `body` is in the save (always "hero") so a body choice (the Legends heroine, the woman
// option) can be added next to it later without a new save version.
//
// creator.txt (the same as `on` with no file; the mod ships it with `on`):
//   off                       nothing of it: no page, no look, no sounds
//   preview on|off            the out-of-body view while the page is open (default on)
//   preview_distance <cm>     how far in front of the body the view stands (120..400, 220)
//   preview_side <deg>        where the body is seen, left of where you look (-80..80, 40;
//                             negative: right), so the menu's panel never covers it
//   preview_orbit <deg>       where the view stands round the body, from its front (-180..180,
//                             35: a 3/4 view from its left; 0 straight in front); a sideways
//                             push of a stick walks it round by kOrbitStepDeg with the quick fade
//   preview_time <scale>      the game's time while the page is shown (0.001..0.25, 0.01): the VR
//                             menu's pause is this near stop, not 0, so the game keeps posing its
//                             camera (at 0 it stops, and the headset shows the floating screen)
//   sounds on|off|test        the Sounds row (the voice): `on` (the default) live; `off` no row
//                             (no class voice); `test` live, and the old try of 2026-12-16 with it
//                             (the hero_outfit switch and the hero_legends_archetype RTPC, which
//                             changed nothing heard in bout 354: research 6.4 and 7)
//   voice on|barks|off        the game's hero voice: `on` (the default) every line in it goes to
//                             the Sounds row's class voice, or silence with none; `barks` only his
//                             98 barks (his mission and tale dialogue stays); `off` the game's own
//   set <row> <key> <mesh>... the meshes an option shows instead of its own (row: hair, look,
//                             mask), for trying the sets in the headset without a build
// '#' starts a comment.
//
// tsushimavr_look.json (in the game folder, beside tsushimavr_gear.json): the look now
// ("current"), and the look each save slot had when the game saved it ("slots", by the slot's
// name); loading a slot with a record brings its look back. The game's own save is never written.

#include <cctype>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <string>
#include <string_view>
#include <vector>

#include "game/Appearance.h"
#include "game/CameraMath.h"
#include "game/HeroVoice.h"
#include "game/InGameMenu.h"
#include "launcher/Json.h"

namespace tsv::creator {

inline constexpr const wchar_t* kSwitchFile = L"creator.txt";
inline constexpr const char* kSaveName = "tsushimavr_look.json";
inline constexpr const char* kPageName = ingamemenu::kPageSamurai;  // "Samurai" (one word a button)
inline constexpr int kVersion = 1;
inline constexpr size_t kMostSlots = 64;  // slot records kept (the oldest goes first)

// --- The hero model's meshes (hero.xpps; docs/SAMURAI-CREATOR-RESEARCH.md section 2) ----------
// Each is a group of the model, GameHash("<mesh>_grp"). Names only: the hero package's mesh
// names, read from the player's own unpacked packages on 2026-12-14.
inline constexpr const char* kHeroMeshes[] = {
    "hero_adachi_costume", "hero_adachi_costume_boots", "hero_adachi_costume_bottle",
    "hero_adachi_costume_chest", "hero_adachi_costume_hands", "hero_adachi_costume_helmet",
    "hero_adachi_costume_mask", "hero_adachi_costume_pants", "hero_adachi_costume_skirtarmor",
    "hero_adachi_costume_thightcovers", "hero_archer_armor_hat_rank2_3",
    "hero_archer_armor_hat_rank2_straps", "hero_archer_armor_hat_rank3",
    "hero_archer_armor_hat_rank3_straps", "hero_archer_armor_rank1", "hero_archer_armor_rank1_2",
    "hero_archer_armor_rank2", "hero_archer_armor_rank2_3", "hero_archer_armor_rank3",
    "hero_archer_armor_shared", "hero_archer_horizon_armor_extra",
    "hero_archer_horizon_armor_rank3", "hero_archer_horizon_armor_shared",
    "hero_archer_horizon_fur", "hero_body_chest", "hero_body_feet", "hero_body_fingers_1_l",
    "hero_body_fingers_1_r", "hero_body_fingers_2_l", "hero_body_fingers_2_r", "hero_body_hands",
    "hero_body_l_fore_arm", "hero_body_l_lower_arm", "hero_body_l_upper_arm", "hero_body_legs",
    "hero_body_lowerbody", "hero_body_r_fore_arm", "hero_body_r_lower_arm", "hero_body_r_upper_arm",
    "hero_body_shoulders", "hero_body_torso", "hero_cangue_armor_cangue_belt",
    "hero_cangue_armor_pants", "hero_cangue_armor_pants_shirtpiece",
    "hero_cangue_armor_shirt_upper", "hero_cangue_pants", "hero_cangue_pants_shirtpiece",
    "hero_cangue_shirt_upper", "hero_digital_deluxe_mask", "hero_eagle_helmet",
    "hero_ghost_alrmor_sotc_hangingbits", "hero_ghost_armor_legend_raid",
    "hero_ghost_armor_legend_volcanic", "hero_ghost_armor_overgrowth_barnacles",
    "hero_ghost_armor_overgrowth_mask", "hero_ghost_armor_rank1", "hero_ghost_armor_rank2",
    "hero_ghost_armor_rank3", "hero_ghost_armor_rank3_headband", "hero_ghost_armor_rank3_mask",
    "hero_ghost_armor_shared_all", "hero_ghost_armor_shared_rank1_2",
    "hero_ghost_armor_shared_rank2_3", "hero_ghost_cloak_rank2", "hero_ghost_cloak_rank2_withsword",
    "hero_ghost_cloak_rank3", "hero_ghost_cloak_rank3_withsword", "hero_ghost_mask_prop",
    "hero_ghost_overgrowth_mask_hair", "hero_ghost_throwing_dagger", "hero_hair_archer_rank2",
    "hero_hair_archer_rank2_bun", "hero_hair_archer_rank3", "hero_hair_beard", "hero_hair_cat_mask",
    "hero_hair_hashihime_mask", "hero_hair_horizon_headband", "hero_hair_iki_headband_01",
    "hero_hair_iki_headband_02", "hero_hair_monkey_armor_rank1_bun", "hero_hair_ronin",
    "hero_hair_sakai_rank1", "hero_hair_tsurimanako_mask", "hero_hashihime_mask", "hero_head",
    "hero_headband_reward_01", "hero_headband_reward_02", "hero_headband_reward_03",
    "hero_headband_reward_04", "hero_headband_reward_05", "hero_headband_rope",
    "hero_horizon_headband", "hero_iki_hat_01", "hero_iki_hat_02", "hero_iki_headband_01",
    "hero_iki_headband_02", "hero_injured_bandages", "hero_injured_footwear", "hero_injured_pants",
    "hero_injured_upper_body", "hero_ishikawa_costume_belt", "hero_ishikawa_costume_gauntlet",
    "hero_ishikawa_costume_pants", "hero_ishikawa_costume_ropes", "hero_ishikawa_costume_shirt",
    "hero_ishikawa_costume_slipper", "hero_kamakura_armor_all_ranks", "hero_kamakura_armor_helmet",
    "hero_kamakura_armor_jacket_rank1", "hero_kamakura_armor_jacket_rank2",
    "hero_kamakura_armor_mask", "hero_kamakura_armor_rank2_3", "hero_kamakura_armor_rank2_hat",
    "hero_kamakura_armor_rank3", "hero_kamakura_armor_shin_wrap_rank1_2",
    "hero_kamakura_hair_rank3", "hero_kamakura_helmet_crest_base",
    "hero_kamakura_helmet_crest_legend", "hero_kamakura_helmet_crest_shared",
    "hero_many_faced_mask", "hero_many_faced_mask_long_horns", "hero_many_faced_mask_short_horns",
    "hero_mask_cat", "hero_mask_full_fox", "hero_mask_full_tsurimanako",
    "hero_mask_half_big_mustache", "hero_mask_half_broken", "hero_mask_half_cloth",
    "hero_mask_half_fox", "hero_mask_half_menpo", "hero_mask_half_menpo_beard",
    "hero_mask_half_menpo_mustache", "hero_mask_half_monkey", "hero_mask_half_nosy",
    "hero_mask_half_oldman", "hero_mask_half_skull", "hero_mask_half_twistedrope",
    "hero_mask_half_wolf", "hero_mask_hennya_horns_raid", "hero_mask_hennya_horns_small",
    "hero_mask_hennya_red", "hero_mask_kappa", "hero_mask_kappa_bowl", "hero_mask_kibafudo",
    "hero_mask_kibafudo_hair", "hero_mask_kitsune", "hero_mask_kitsune_hair", "hero_mask_sotc",
    "hero_mask_tengu_crow", "hero_mongol_antimelee_helmet", "hero_mongol_armor_armguard",
    "hero_mongol_armor_belt", "hero_mongol_armor_chest", "hero_mongol_armor_fur",
    "hero_mongol_armor_helmet", "hero_mongol_armor_mask", "hero_mongol_armor_pant",
    "hero_mongol_armor_shoe", "hero_mongol_armor_shoulderpad", "hero_mongol_armor_skirt",
    "hero_mongol_armor_skirt_armor", "hero_monkey_armor_all_ranks",
    "hero_monkey_armor_belt_rank_1_2", "hero_monkey_armor_belt_rank_3",
    "hero_monkey_armor_cape_rank_2", "hero_monkey_armor_cape_rank_2_3",
    "hero_monkey_armor_cape_rank_3", "hero_monkey_armor_chest_rank_1",
    "hero_monkey_armor_chest_rank_2", "hero_monkey_armor_chest_rank_2_3",
    "hero_monkey_armor_chest_rank_3", "hero_monkey_armor_footwear_rank_1",
    "hero_monkey_armor_footwear_rank_2_3", "hero_monkey_armor_footwear_rank_3",
    "hero_monkey_armor_helmet_rank_1", "hero_monkey_armor_helmet_rank_2",
    "hero_monkey_armor_helmet_rank_2_3", "hero_monkey_armor_helmet_rank_3",
    "hero_monkey_armor_mask_rank_2_3", "hero_monkey_armor_rank_3_fur",
    "hero_monkey_armor_thigh_rank_2_3", "hero_monkey_armor_thighs_rank_1", "hero_off_battle_hakama",
    "hero_off_battle_kimono", "hero_off_battle_slipper", "hero_offbattle_legends_ash",
    "hero_offbattle_legends_blood", "hero_offbattle_legends_ink", "hero_oni_mask_01",
    "hero_oni_mask_02", "hero_oni_mask_03", "hero_oni_mask_04", "hero_oni_mask_05",
    "hero_pirate_costume_accessories", "hero_pirate_costume_arm",
    "hero_pirate_costume_chainmail_card", "hero_pirate_costume_pant", "hero_pirate_costume_rag",
    "hero_pirate_costume_rings", "hero_pirate_costume_ropes", "hero_pirate_costume_thread",
    "hero_pirate_costume_upper", "hero_proto", "hero_ronin_armor_bloodborne_chain",
    "hero_ronin_armor_bloodborne_feathers", "hero_ronin_armor_overgrowth",
    "hero_ronin_armor_overgrowth_moss", "hero_ronin_armor_rank1_hat", "hero_ronin_armor_rank2_hat",
    "hero_ronin_armor_rank3_hat", "hero_ronin_armor_rank_1", "hero_ronin_armor_rank_1_2_hakama",
    "hero_ronin_armor_rank_2", "hero_ronin_armor_rank_3", "hero_ronin_armor_rope_rank_2_3",
    "hero_ronin_armor_shared", "hero_ronin_armor_straw_cape", "hero_ronin_raid_parts_fur",
    "hero_ronin_raid_parts_hakama", "hero_ronin_raid_parts_hat", "hero_ronin_raid_parts_jacket",
    "hero_ryuzo_cape", "hero_ryuzo_costume", "hero_ryuzo_hat", "hero_sakai_armor_god_of_war",
    "hero_sakai_armor_god_of_war_thigh_covers", "hero_sakai_armor_helmet_god_of_war",
    "hero_sakai_armor_helmet_warrior_overgrowth", "hero_sakai_armor_raid_guts",
    "hero_sakai_armor_rank1", "hero_sakai_armor_rank1_helmet", "hero_sakai_armor_rank2",
    "hero_sakai_armor_rank2_helmet", "hero_sakai_armor_rank2_mask",
    "hero_sakai_armor_rank2_rank3_helmet", "hero_sakai_armor_rank3",
    "hero_sakai_armor_rank3_helmet", "hero_sakai_armor_rank3_helmet_antlers",
    "hero_sakai_armor_rank3_helmet_legend_crest", "hero_sakai_armor_rank3_mask",
    "hero_sakai_armor_rank3_shoulder_armor_r", "hero_sakai_armor_rank3_thightcovers",
    "hero_sakai_armor_shared_all", "hero_sakai_armor_shared_rank1_rank2",
    "hero_sakai_armor_shared_rank2_rank3", "hero_sakai_armor_warrior_overgrowth",
    "hero_samurai_armor_base_rank_1_2_3", "hero_samurai_armor_broken",
    "hero_samurai_armor_broken_arrows", "hero_samurai_armor_broken_rank_1_shirt",
    "hero_samurai_armor_broken_shoulder", "hero_samurai_armor_broken_shoulder_anim",
    "hero_samurai_armor_elite_rank_3", "hero_samurai_armor_footwear_all_ranks",
    "hero_samurai_armor_legends_ash", "hero_samurai_armor_legends_blood",
    "hero_samurai_armor_legends_ink", "hero_samurai_armor_legends_volcanic",
    "hero_samurai_armor_rank_1_ropes", "hero_samurai_armor_rank_2_3_ropes",
    "hero_samurai_armor_rank_2_3_wrist_ropes", "hero_samurai_armor_rank_2_tassles",
    "hero_samurai_armor_shirt_rank_2_3", "hero_samurai_armor_shoulder_rank_2_3",
    "hero_samurai_armor_sleeves_rank2", "hero_samurai_elite_helmet",
    "hero_samurai_elite_helmet_big_crest", "hero_samurai_elite_helmet_crest_base",
    "hero_samurai_elite_helmet_legend", "hero_samurai_elite_mask",
    "hero_samurai_helmet_rank_5_legends", "hero_samurai_helmet_rank_5_legends_crest",
    "hero_samurai_helmet_rank_5_legends_logo", "hero_samurai_rank2_helmet_rope",
    "hero_samurai_rank3_helmet_rope", "hero_samurai_ronin_straw_hat1",
    "hero_samurai_ronin_straw_hat1_legends", "hero_samurai_ronin_straw_hat2",
    "hero_samurai_ronin_straw_hat3", "hero_samurai_ronin_straw_hat4",
    "hero_samurai_ronin_straw_hat4_flowers", "hero_samurai_ronin_straw_hat5",
    "hero_samurai_ronin_straw_hat5_moss", "hero_samurai_ronin_straw_hat6",
    "hero_samurai_ronin_straw_hat6_bloodborne_feathers",
    "hero_samurai_ronin_straw_hat6_overgrowth_moss",
    "hero_samurai_ronin_straw_hat6_overgrowth_mushrooms", "hero_samurai_thigh_armor_rank_2_3",
    "hero_shimura_rank2_hair", "hero_shimura_rank2_hair_ponytail",
    "hero_strategist_damaged_hat_ash", "hero_strategist_damaged_hat_blood",
    "hero_strategist_damaged_hat_ink", "hero_straw_hat_tengai", "hero_strawhat_curvedtop",
    "hero_tengu_mask", "hero_tengu_mask_hair", "hero_underwear", "hero_underwear_belt",
    "hero_wandering_armor_bottle", "hero_wandering_armor_legends_ash",
    "hero_wandering_armor_legends_blood", "hero_wandering_armor_legends_ink",
    "hero_wandering_armor_rank1", "hero_wandering_armor_rank1_2", "hero_wandering_armor_rank2",
    "hero_wandering_armor_rank2_3", "hero_wandering_armor_rank3", "hero_wandering_armor_shared",
    "hero_weaponsmaster_helmet", "hero_youngjin_costume",
};
inline constexpr int kHeroMeshCount = static_cast<int>(sizeof(kHeroMeshes) / sizeof(kHeroMeshes[0]));

// What a mesh is to the creator. Body (the skin, the face, the underwear) and props are never
// touched; hair, the beard, masks, head pieces (helmets, hats, headbands, crests) and the outfit
// (everything else worn) are the rows'.
enum class Part : uint8_t { Body, Hair, Beard, Mask, Head, Outfit, Prop };

inline const char* PartName(Part p) {
    switch (p) {
        case Part::Body: return "body";
        case Part::Hair: return "hair";
        case Part::Beard: return "beard";
        case Part::Mask: return "mask";
        case Part::Head: return "head piece";
        case Part::Outfit: return "outfit";
        case Part::Prop: return "prop";
    }
    return "?";
}

inline Part PartOf(std::string_view mesh) {
    const auto has = [&](const char* s) { return mesh.find(s) != std::string_view::npos; };
    if (mesh == "hero_hair_beard") return Part::Beard;
    if (mesh.rfind("hero_body_", 0) == 0 || mesh == "hero_head" || mesh.rfind("hero_underwear", 0) == 0) {
        return Part::Body;
    }
    if (mesh == "hero_ghost_mask_prop" || mesh == "hero_ghost_throwing_dagger" || mesh == "hero_proto" ||
        mesh == "hero_youngjin_costume") {
        return Part::Prop;  // a held prop, a test mesh, the flashback's costume
    }
    if (has("hair")) return Part::Hair;
    if (has("mask")) return Part::Mask;
    if (has("helmet") || has("hat") || has("headband") || has("crest")) return Part::Head;
    return Part::Outfit;
}

// --- The rows and their options -----------------------------------------------------------------

enum class Row : uint8_t { Hair, Beard, Look, Mask, Helmet, Sounds, Count };
inline constexpr int kRows = static_cast<int>(Row::Count);

inline const char* RowKey(Row r) {
    switch (r) {
        case Row::Hair: return "hair";
        case Row::Beard: return "beard";
        case Row::Look: return "look";
        case Row::Mask: return "mask";
        case Row::Helmet: return "helmet";
        case Row::Sounds: return "sounds";
        default: return "?";
    }
}
inline const char* RowTitle(Row r) {
    switch (r) {
        case Row::Hair: return "Hair";
        case Row::Beard: return "Beard";
        case Row::Look: return "Look";
        case Row::Mask: return "Mask";
        case Row::Helmet: return "Helmet";
        case Row::Sounds: return "Sounds";
        default: return "?";
    }
}

struct Option {
    const char* key;     // in tsushimavr_look.json
    const char* label;   // the page's (short: a row holds about 21 letters)
    const char* meshes;  // the model's meshes it shows, space-separated; "" none
};

// Option 0 of every row is the game's own: nothing of the mod's.
inline constexpr Option kHairs[] = {
    {"game", "game's", ""},
    {"ronin", "Ronin", "hero_hair_ronin"},
    {"sakai", "Sakai", "hero_hair_sakai_rank1"},
    {"shimura", "Shimura", "hero_shimura_rank2_hair"},
    {"shimura_tail", "Shimura tail", "hero_shimura_rank2_hair_ponytail"},
    {"kamakura", "Kamakura", "hero_kamakura_hair_rank3"},
    {"hunter", "Hunter", "hero_hair_archer_rank2"},
    {"hunter_bun", "Hunter bun", "hero_hair_archer_rank2_bun"},
    {"hunter_long", "Hunter long", "hero_hair_archer_rank3"},
    {"topknot", "Topknot bun", "hero_hair_monkey_armor_rank1_bun"},
    {"horizon", "Horizon band", "hero_hair_horizon_headband"},
    {"iki_band_1", "Iki band 1", "hero_hair_iki_headband_01"},
    {"iki_band_2", "Iki band 2", "hero_hair_iki_headband_02"},
    {"cat_mask", "Cat mask", "hero_hair_cat_mask"},
    {"hashihime", "Hashihime", "hero_hair_hashihime_mask"},
    {"tsurimanako", "Tsurimanako", "hero_hair_tsurimanako_mask"},
    {"kiba_fudo", "Kiba Fudo", "hero_mask_kibafudo_hair"},
    {"kitsune", "Kitsune", "hero_mask_kitsune_hair"},
    {"tengu", "Tengu", "hero_tengu_mask_hair"},
    {"overgrowth", "Overgrowth", "hero_ghost_overgrowth_mask_hair"},
};

inline constexpr Option kBeards[] = {
    {"game", "game's", ""},
    {"shown", "shown", "hero_hair_beard"},
    {"hidden", "hidden", ""},
};

// The Legends classes' looks on the hero's own model (docs/SAMURAI-CREATOR-RESEARCH.md 2). Which
// meshes make a whole set is a guess from their names until seen in the headset (`set look`).
// Option 0 (the default) is the armour the player wears now, with its dye, as the game shows it:
// the plan hides no outfit piece then (only a class look does), so hair, beard, mask and helmet
// choices sit on the current armour. The owner (2026-12-16): "It doesn't show the current armor
// the player has": the class looks are overrides, chosen on purpose.
inline constexpr Option kLooks[] = {
    {"own", "Current armour", ""},
    {"samurai_ash", "Samurai, Ash", "hero_samurai_armor_legends_ash hero_samurai_armor_footwear_all_ranks"},
    {"samurai_blood", "Samurai, Blood", "hero_samurai_armor_legends_blood hero_samurai_armor_footwear_all_ranks"},
    {"samurai_ink", "Samurai, Ink", "hero_samurai_armor_legends_ink hero_samurai_armor_footwear_all_ranks"},
    {"hunter", "Hunter", "hero_archer_armor_rank3 hero_archer_armor_rank2_3 hero_archer_armor_shared"},
    {"ronin", "Ronin",
     "hero_ronin_armor_rank_3 hero_ronin_armor_rope_rank_2_3 hero_ronin_armor_shared hero_ronin_armor_straw_cape"},
    {"assassin", "Assassin",
     "hero_ghost_armor_legend_raid hero_ghost_armor_rank3 hero_ghost_armor_shared_all hero_ghost_armor_shared_rank2_3"},
};

inline constexpr Option kMasks[] = {
    {"game", "game's", ""},
    {"none", "none", ""},
    {"oni_1", "Oni 1", "hero_oni_mask_01"},
    {"oni_2", "Oni 2", "hero_oni_mask_02"},
    {"oni_3", "Oni 3", "hero_oni_mask_03"},
    {"oni_4", "Oni 4", "hero_oni_mask_04"},
    {"oni_5", "Oni 5", "hero_oni_mask_05"},
    {"kitsune", "Kitsune", "hero_mask_kitsune"},
    {"tengu", "Tengu", "hero_tengu_mask"},
    {"hashihime", "Hashihime", "hero_hashihime_mask"},
    {"kiba_fudo", "Kiba Fudo", "hero_mask_kibafudo"},
    {"menpo", "Menpo", "hero_mask_half_menpo"},
    {"wolf", "Wolf", "hero_mask_half_wolf"},
    {"skull", "Skull", "hero_mask_half_skull"},
    {"fox", "Fox", "hero_mask_full_fox"},
    {"cat", "Cat", "hero_mask_cat"},
    {"kappa", "Kappa", "hero_mask_kappa"},
    {"many_faced", "Many-faced", "hero_many_faced_mask"},
};

inline constexpr Option kHelmets[] = {
    {"game", "game's", ""},
    {"hidden", "hidden", ""},
};

// The Sounds row: a Legends class's voice for the onryō (HeroVoice.h kClassSpeakers, in this
// order). Option 0 (key "game" in the save): no class voice, so the game's hero lines are silent
// (or the game's own hero voice with creator.txt `voice off`).
// Under `sounds test` also the value of the game's Wwise switch `hero_outfit` (FNV-1 of the name),
// as a Legends session sets it for its class (+0x9075F0 from the table +0x1215418): the armour
// foley switch, nothing heard in bout 354.
inline constexpr Option kSounds[] = {
    {"game", "none", ""},
    {"samurai", "Samurai", ""},
    {"hunter", "Hunter", ""},
    {"ronin", "Ronin", ""},
    {"assassin", "Assassin", ""},
};
inline constexpr uint32_t kHeroOutfit = 0x0A5E1FF5u;  // hero_outfit
inline constexpr uint32_t kSoundValues[] = {0u, 0x12664DD9u /* samurai */, 0x89194218u /* archer */,
                                            0x710291EFu /* ronin */, 0x3834C20Fu /* ninja */};
// The RTPC a Legends session sends with the class (research 3.2: the archetype 0..3 of +0x8EED60,
// in the table's order samurai, archer, ronin, ninja), set with the switch under `sounds test`.
inline constexpr uint32_t kLegendsArchetype = 0xC06D339Eu;  // hero_legends_archetype

// Why the row was greyed "soon" from 2026-12-16 to 12-18 (research 7), bout 354: with
// SetSwitch reaching Wwise (no "did NOT take it"), `hero_outfit` held Hunter's `archer` on the
// hero's sound object for 2 min 9 s, the game's own sets forced as well, and the owner heard "no
// change" swinging, hitting and walking. The game's own value for the worn armour was already
// `samurai`. `hero_outfit` is the armour-foley switch in story (its values are armours: naked,
// traveler, sakai, kamakura, ...); the Legends class attack and effort sounds are not on it, and
// the Legends banks are not known to be loaded in story (no bank name in the exe: banks are hashed
// in the audio archives; no LoadBank path of the Legends mode found yet).
// What the row is now (the log's).
inline constexpr const char* kSoundsWhy =
    "the class's own voice: each line in the game's hero voice asked again in the class's (shimura, yuna, "
    "ishikawa, ryuzo), silent where it has none; the hero_outfit switch (the armour foley) is not used";

struct Options {
    const Option* list;
    int count;
};
inline Options OptionsOf(Row r) {
    switch (r) {
        case Row::Hair: return {kHairs, static_cast<int>(sizeof(kHairs) / sizeof(kHairs[0]))};
        case Row::Beard: return {kBeards, static_cast<int>(sizeof(kBeards) / sizeof(kBeards[0]))};
        case Row::Look: return {kLooks, static_cast<int>(sizeof(kLooks) / sizeof(kLooks[0]))};
        case Row::Mask: return {kMasks, static_cast<int>(sizeof(kMasks) / sizeof(kMasks[0]))};
        case Row::Helmet: return {kHelmets, static_cast<int>(sizeof(kHelmets) / sizeof(kHelmets[0]))};
        case Row::Sounds: return {kSounds, static_cast<int>(sizeof(kSounds) / sizeof(kSounds[0]))};
        default: return {nullptr, 0};
    }
}

// --- The look ------------------------------------------------------------------------------------

struct Look {
    int pick[kRows] = {0, 0, 0, 0, 0, 0};  // an option of each row; 0 the game's own
    std::string body = "hero";              // the model (only the hero's for now)

    int at(Row r) const { return pick[static_cast<int>(r)]; }
    bool Game() const {
        for (int p : pick) {
            if (p != 0) return false;
        }
        return true;
    }
    bool operator==(const Look& o) const {
        for (int i = 0; i < kRows; ++i) {
            if (pick[i] != o.pick[i]) return false;
        }
        return body == o.body;
    }
    bool operator!=(const Look& o) const { return !(*this == o); }
};

inline const Option& PickedOption(const Look& l, Row r) {
    const Options o = OptionsOf(r);
    const int i = l.at(r);
    return o.list[i >= 0 && i < o.count ? i : 0];
}

// The look in one line, for the log.
inline std::string Describe(const Look& l) {
    std::string out;
    for (int i = 0; i < kRows; ++i) {
        const Row r = static_cast<Row>(i);
        out += std::string(i ? ", " : "") + RowKey(r) + " " + PickedOption(l, r).key;
    }
    return out + " (body " + l.body + ")";
}

// --- creator.txt ---------------------------------------------------------------------------------

struct MeshSet {
    Row row = Row::Look;
    std::string key;     // the option's
    std::string meshes;  // space-separated
};

struct Config {
    bool on = true;
    bool preview = true;
    float distanceCm = 220.0f;
    float sideDeg = 40.0f;
    float orbitDeg = 35.0f;    // preview_orbit: the 3/4 view, round the body from its front
    float timeScale = 0.01f;   // preview_time: the VR menu's pause while the page is shown
    bool sounds = true;       // the row is there, live
    bool soundsTest = false;  // `sounds test`: also the hero_outfit switch and the RTPC forced
    herovoice::Scope voice = herovoice::Scope::All;  // `voice`: which hero lines the mod takes
    std::vector<MeshSet> sets;
    int unknown = 0;  // lines not understood
};

inline constexpr float kLeastDistanceCm = 120.0f, kMostDistanceCm = 400.0f;
inline constexpr float kMostSideDeg = 80.0f;
inline constexpr float kMostOrbitDeg = 180.0f;
// preview_time: the game's camera stops posing at 0; Mushin's 0.1 is known to keep it posing
// (every Mushin of 12-15), so 0.1 is the step up when the near stop does not (PreviewTime).
inline constexpr float kLeastTimeScale = 0.001f, kMostTimeScale = 0.25f, kKnownPosingScale = 0.1f;

namespace detail {
inline std::string Lower(std::string s) {
    for (char& c : s) c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
    return s;
}
inline std::vector<std::string> Words(const std::string& line) {
    std::vector<std::string> out;
    std::string w;
    for (const char c : line) {
        if (c == ' ' || c == '\t' || c == '\r') {
            if (!w.empty()) out.push_back(w);
            w.clear();
        } else {
            w += c;
        }
    }
    if (!w.empty()) out.push_back(w);
    return out;
}
inline bool Number(const std::string& s, float* out) {
    if (s.empty()) return false;
    char* end = nullptr;
    const float v = std::strtof(s.c_str(), &end);
    if (!end || *end != '\0' || !std::isfinite(v)) return false;
    *out = v;
    return true;
}
inline bool OnOff(const std::string& s, bool* out) {
    if (s == "on") {
        *out = true;
        return true;
    }
    if (s == "off") {
        *out = false;
        return true;
    }
    return false;
}
}  // namespace detail

inline bool RowOfKey(const std::string& key, Row* out) {
    for (int i = 0; i < kRows; ++i) {
        if (key == RowKey(static_cast<Row>(i))) {
            *out = static_cast<Row>(i);
            return true;
        }
    }
    return false;
}

inline int OptionIndex(Row r, const std::string& key) {
    const Options o = OptionsOf(r);
    for (int i = 0; i < o.count; ++i) {
        if (key == o.list[i].key) return i;
    }
    return -1;
}

// `present`: the file is there. No file: on, with the defaults.
inline Config ParseConfig(const std::string& text, bool present) {
    Config c;
    if (!present) return c;
    size_t from = 0;
    while (from <= text.size()) {
        size_t to = text.find('\n', from);
        if (to == std::string::npos) to = text.size();
        std::string line = text.substr(from, to - from);
        from = to + 1;
        const size_t hash = line.find('#');
        if (hash != std::string::npos) line.resize(hash);
        std::vector<std::string> w = detail::Words(line);
        if (w.empty()) continue;
        for (size_t i = 0; i < w.size() && i < 3; ++i) w[i] = detail::Lower(w[i]);
        bool ok = false;
        float v = 0.0f;
        if (w.size() == 1 && (w[0] == "on" || w[0] == "off")) {
            ok = detail::OnOff(w[0], &c.on);
        } else if (w.size() == 2 && w[0] == "preview") {
            ok = detail::OnOff(w[1], &c.preview);
        } else if (w.size() == 2 && w[0] == "sounds" && w[1] == "test") {
            c.sounds = true;
            c.soundsTest = true;
            ok = true;
        } else if (w.size() == 2 && w[0] == "sounds") {
            ok = detail::OnOff(w[1], &c.sounds);
            c.soundsTest = false;
        } else if (w.size() == 2 && w[0] == "voice") {
            ok = true;
            if (w[1] == "on" || w[1] == "all") {
                c.voice = herovoice::Scope::All;
            } else if (w[1] == "barks") {
                c.voice = herovoice::Scope::Barks;
            } else if (w[1] == "off") {
                c.voice = herovoice::Scope::Off;
            } else {
                ok = false;
            }
        } else if (w.size() == 2 && w[0] == "preview_distance" && detail::Number(w[1], &v)) {
            c.distanceCm = v < kLeastDistanceCm ? kLeastDistanceCm : v > kMostDistanceCm ? kMostDistanceCm : v;
            ok = true;
        } else if (w.size() == 2 && w[0] == "preview_side" && detail::Number(w[1], &v)) {
            c.sideDeg = v < -kMostSideDeg ? -kMostSideDeg : v > kMostSideDeg ? kMostSideDeg : v;
            ok = true;
        } else if (w.size() == 2 && w[0] == "preview_orbit" && detail::Number(w[1], &v)) {
            c.orbitDeg = v < -kMostOrbitDeg ? -kMostOrbitDeg : v > kMostOrbitDeg ? kMostOrbitDeg : v;
            ok = true;
        } else if (w.size() == 2 && w[0] == "preview_time" && detail::Number(w[1], &v)) {
            c.timeScale = v < kLeastTimeScale ? kLeastTimeScale : v > kMostTimeScale ? kMostTimeScale : v;
            ok = true;
        } else if (w.size() >= 4 && w[0] == "set") {
            MeshSet s;
            if (RowOfKey(w[1], &s.row) && (s.row == Row::Hair || s.row == Row::Look || s.row == Row::Mask) &&
                OptionIndex(s.row, w[2]) > 0) {
                s.key = w[2];
                for (size_t i = 3; i < w.size(); ++i) s.meshes += (i > 3 ? " " : "") + detail::Lower(w[i]);
                c.sets.push_back(s);
                ok = true;
            }
        }
        if (!ok) ++c.unknown;
    }
    return c;
}

// The meshes option `index` of row `r` shows: creator.txt's `set` for it (the last wins), or its own.
inline std::string MeshesOf(Row r, int index, const Config& c) {
    const Options o = OptionsOf(r);
    if (index < 0 || index >= o.count) return std::string();
    std::string out = o.list[index].meshes;
    for (const MeshSet& s : c.sets) {
        if (s.row == r && s.key == o.list[index].key) out = s.meshes;
    }
    return out;
}

// --- What the model's groups should be (the plan) -------------------------------------------------

enum class Want : uint8_t { Show, Hide };

struct GroupWant {
    std::string mesh;
    uint64_t hash = 0;  // GameHash("<mesh>_grp")
    Want want = Want::Hide;
    Row row = Row::Hair;
};

inline uint64_t GroupHash(const std::string& mesh) { return appearance::NameHash((mesh + "_grp").c_str()); }

namespace detail {
inline void Put(std::vector<GroupWant>* plan, const std::string& mesh, Want want, Row row) {
    if (mesh.empty()) return;
    const uint64_t h = GroupHash(mesh);
    for (GroupWant& g : *plan) {
        if (g.hash == h) {
            g.want = want;  // the later word wins: a set's shown mesh over the hidden ones
            g.row = row;
            return;
        }
    }
    plan->push_back({mesh, h, want, row});
}
inline void PutAll(std::vector<GroupWant>* plan, const std::string& meshes, Want want, Row row) {
    for (const std::string& m : Words(meshes)) Put(plan, m, want, row);
}
inline void PutPart(std::vector<GroupWant>* plan, Part part, Want want, Row row) {
    for (int i = 0; i < kHeroMeshCount; ++i) {
        if (PartOf(kHeroMeshes[i]) == part) Put(plan, kHeroMeshes[i], want, row);
    }
}
}  // namespace detail

// Every group the look shows or hides, each once (a group one row shows wins over one another
// row hides: the chosen look's own pieces stay). Empty for the game's own look.
inline std::vector<GroupWant> Plan(const Look& l, const Config& c) {
    std::vector<GroupWant> plan;
    if (!c.on) return plan;
    // The hides first, then the shows over them.
    if (l.at(Row::Look) > 0) detail::PutPart(&plan, Part::Outfit, Want::Hide, Row::Look);
    if (l.at(Row::Hair) > 0) {
        detail::PutPart(&plan, Part::Hair, Want::Hide, Row::Hair);
        const Options o = OptionsOf(Row::Hair);
        for (int i = 1; i < o.count; ++i) detail::PutAll(&plan, MeshesOf(Row::Hair, i, c), Want::Hide, Row::Hair);
    }
    if (l.at(Row::Mask) > 0) {
        detail::PutPart(&plan, Part::Mask, Want::Hide, Row::Mask);
        const Options o = OptionsOf(Row::Mask);
        for (int i = 2; i < o.count; ++i) detail::PutAll(&plan, MeshesOf(Row::Mask, i, c), Want::Hide, Row::Mask);
    }
    if (l.at(Row::Helmet) == 1) detail::PutPart(&plan, Part::Head, Want::Hide, Row::Helmet);
    if (l.at(Row::Beard) == 2) detail::Put(&plan, "hero_hair_beard", Want::Hide, Row::Beard);
    if (l.at(Row::Look) > 0) detail::PutAll(&plan, MeshesOf(Row::Look, l.at(Row::Look), c), Want::Show, Row::Look);
    if (l.at(Row::Hair) > 0) detail::PutAll(&plan, MeshesOf(Row::Hair, l.at(Row::Hair), c), Want::Show, Row::Hair);
    if (l.at(Row::Mask) > 1) detail::PutAll(&plan, MeshesOf(Row::Mask, l.at(Row::Mask), c), Want::Show, Row::Mask);
    if (l.at(Row::Beard) == 1) detail::Put(&plan, "hero_hair_beard", Want::Show, Row::Beard);
    return plan;
}

// The value forced on the game's `hero_outfit` switch (0: the game's own).
inline uint32_t SoundValue(const Look& l, const Config& c) {
    const int i = l.at(Row::Sounds);
    constexpr int n = static_cast<int>(sizeof(kSoundValues) / sizeof(kSoundValues[0]));
    if (!c.on || !c.sounds || !c.soundsTest || i <= 0 || i >= n) return 0;
    return kSoundValues[i];
}

// The hero_legends_archetype value with it (0..3), or -1: none (the game's own).
inline int ArchetypeValue(const Look& l, const Config& c) {
    return SoundValue(l, c) ? l.at(Row::Sounds) - 1 : -1;
}

// The voice: the class voice's option (0 none, 1..4 HeroVoice.h kClassSpeakers) and which hero
// lines are taken (Off: none, the game's own hero voice).
inline int VoiceOption(const Look& l, const Config& c) {
    const int i = l.at(Row::Sounds);
    return c.on && c.sounds && i > 0 && i < herovoice::kClassCount ? i : 0;
}
inline herovoice::Scope VoiceScope(const Config& c) { return c.on ? c.voice : herovoice::Scope::Off; }

// The page's line for the voice (gender-neutral, no name of the game's hero).
inline std::string VoiceLine(const Look& l, const Config& c) {
    const int i = VoiceOption(l, c);
    if (VoiceScope(c) == herovoice::Scope::Off) {
        return i ? std::string("Voice: the game's own (voice off)") : std::string("Voice: the game's own");
    }
    const char* scope = VoiceScope(c) == herovoice::Scope::Barks ? " (barks)" : "";
    if (!i) return std::string("Voice: none, silent") + scope;
    return std::string("Voice: the ") + PickedOption(l, Row::Sounds).label + "'s own" + scope;
}

// --- The page --------------------------------------------------------------------------------------

inline constexpr const char* kResetRow = "reset";
inline constexpr const char* kNextPrefix = "next:";

// What the game's side knows, for the page's lines.
struct PageState {
    bool previewOn = false;  // the out-of-body view is on now
    int shown = 0, hidden = 0, missing = 0;  // the plan's groups; missing: not on the model
    bool soundSeen = false;  // the game has set hero_outfit on the hero's sound object since the start
    bool faulted = false;    // a game call faulted: the look is no longer applied
};

inline std::string RowLabel(const Look& l, Row r) {
    return std::string(RowTitle(r)) + ": " + PickedOption(l, r).label;
}

// The page: lines on the left (what is worn, how it is kept), a row per choice on the right
// (each click the next option), and the way back to the game's own look.
inline ingamemenu::PageContent Page(const Look& l, const Config& c, const PageState& s) {
    ingamemenu::PageContent p;
    p.title = kPageName;
    p.side = true;
    if (s.previewOn) {
        p.lines.push_back("Your samurai, seen from outside while this");
        p.lines.push_back("page is open. Click a row to change it.");
        p.lines.push_back("Push a stick sideways to walk round.");
    } else {
        p.lines.push_back("Your samurai: click a row on the right to");
        p.lines.push_back("change it.");
    }
    if (s.faulted) {
        p.lines.push_back("The game refused a change: the look is paused.");
    } else if (l.Game()) {
        p.lines.push_back("All the game's own look now.");
    } else {
        char line[96];
        if (s.missing) {
            std::snprintf(line, sizeof(line), "Pieces: %d shown, %d hidden (%d not found)", s.shown, s.hidden,
                          s.missing);
        } else {
            std::snprintf(line, sizeof(line), "Pieces: %d shown, %d hidden.", s.shown, s.hidden);
        }
        p.lines.push_back(line);
    }
    p.lines.push_back(std::string("Look: ") + (l.at(Row::Look) ? PickedOption(l, Row::Look).label : "the armour you wear") +
                      (l.at(Row::Look) ? " (a Legends class)" : ""));
    p.lines.push_back(std::string("Hair: ") + (l.at(Row::Hair) ? PickedOption(l, Row::Hair).label : "as the armour has it"));
    if (c.sounds) {
        p.lines.push_back(VoiceLine(l, c));
        if (c.soundsTest && l.at(Row::Sounds) && !s.soundSeen) {
            p.lines.push_back("  outfit test: from the next armour change");
        }
    }
    p.lines.push_back("Kept with each save slot. The game's own save");
    p.lines.push_back("is never changed.");
    for (int i = 0; i < kRows; ++i) {
        const Row r = static_cast<Row>(i);
        if (r == Row::Sounds && !c.sounds) continue;
        ingamemenu::PageRow row;
        row.id = std::string(kNextPrefix) + RowKey(r);
        row.label = RowLabel(l, r);
        p.rows.push_back(row);
    }
    ingamemenu::PageRow reset;
    reset.id = kResetRow;
    reset.label = "Reset";  // every row back to the game's own look
    reset.enabled = !l.Game();
    p.rows.push_back(reset);
    return p;
}

// The options of a row that are not on the hero's model (none of their meshes is a group of it):
// bit i for option i, the game's side (SamuraiCreatorGame.cpp) reads them once a model. The bout of
// 2026-12-16 10:23: the five Oni masks ("shown ones missing: hero_oni_mask_01" ...) each showed
// nothing, five clicks for no change.
struct Missing {
    uint64_t bits[kRows] = {};
    bool Has(Row r, int i) const { return i > 0 && i < 64 && ((bits[static_cast<int>(r)] >> i) & 1ull) != 0; }
};

// A row clicked: the next option of that row (round), or every row back to the game's own.
// False: not one of the page's rows (or nothing changed). `missing`: options skipped (not on the
// model); option 0, the game's own, never is.
inline bool Click(const std::string& id, Look* l, std::string* status, const Missing* missing = nullptr) {
    if (id == kResetRow) {
        if (l->Game()) return false;
        const std::string body = l->body;
        *l = Look{};
        l->body = body;
        if (status) *status = "The game's own look again.";
        return true;
    }
    if (id.rfind(kNextPrefix, 0) != 0) return false;
    Row r;
    if (!RowOfKey(id.substr(std::string(kNextPrefix).size()), &r)) return false;
    const Options o = OptionsOf(r);
    int& p = l->pick[static_cast<int>(r)];
    const int was = p;
    for (int step = 0; step < o.count; ++step) {
        p = (p + 1) % o.count;
        if (!missing || !missing->Has(r, p)) break;
    }
    if (p == was) return false;
    if (status) *status = RowLabel(*l, r);
    return true;
}

// --- tsushimavr_look.json ------------------------------------------------------------------------

struct SlotLook {
    std::string slot;  // the game's slot name (auto.sav, manual_0001.sav ...)
    Look look;
};

struct Saved {
    Look current;
    std::vector<SlotLook> slots;  // the oldest first
};

namespace detail {
inline std::string Escape(const std::string& s) {
    std::string out;
    for (const char c : s) {
        if (static_cast<unsigned char>(c) < 0x20) continue;
        if (c == '"' || c == '\\') out += '\\';
        out += c;
    }
    return out;
}
inline std::string LookJson(const Look& l) {
    std::string out = "{ \"body\": \"" + Escape(l.body) + "\"";
    for (int i = 0; i < kRows; ++i) {
        const Row r = static_cast<Row>(i);
        out += std::string(", \"") + RowKey(r) + "\": \"" + PickedOption(l, r).key + "\"";
    }
    return out + " }";
}
// A look from its object; an unknown option is the game's own (counted in `skipped`).
inline Look LookOf(const json::Value& v, int* skipped) {
    Look l;
    if (!v.IsObject()) {
        ++*skipped;
        return l;
    }
    for (int i = 0; i < kRows; ++i) {
        const Row r = static_cast<Row>(i);
        const json::Value& x = v[RowKey(r)];
        if (!x.IsString()) continue;
        const int at = OptionIndex(r, x.text);
        if (at < 0) {
            ++*skipped;
            continue;
        }
        l.pick[i] = at;
    }
    return l;
}
}  // namespace detail

inline std::string ToJson(const Saved& s) {
    std::string out = "{ \"version\": " + std::to_string(kVersion) + ",\n  \"current\": " +
                      detail::LookJson(s.current) + ",\n  \"slots\": {";
    for (size_t i = 0; i < s.slots.size(); ++i) {
        out += std::string(i ? ",\n" : "\n") + "    \"" + detail::Escape(s.slots[i].slot) + "\": " +
               detail::LookJson(s.slots[i].look);
    }
    out += s.slots.empty() ? "}\n}\n" : "\n  }\n}\n";
    return out;
}

// False (with `error`) for a file that is not the look's at all; an option not known in it is
// the game's own (`skipped`).
inline bool FromJson(const std::string& text, Saved* s, std::string* error, int* skipped = nullptr) {
    *s = Saved{};
    int bad = 0;
    json::Value root;
    std::string why;
    if (!json::Parse(text, &root, &why)) {
        if (error) *error = "not JSON (" + why + ")";
        return false;
    }
    if (!root.IsObject() || root["version"].Integer() != kVersion) {
        if (error) *error = "not version 1";
        return false;
    }
    s->current = detail::LookOf(root["current"], &bad);
    for (const auto& [slot, v] : root["slots"].members) {
        if (slot.empty() || s->slots.size() >= kMostSlots) continue;
        s->slots.push_back({slot, detail::LookOf(v, &bad)});
    }
    if (skipped) *skipped = bad;
    return true;
}

// The game saved `slot`: it keeps the look now. True when the file must be written again.
inline bool SlotWritten(Saved* s, const std::string& slot) {
    if (slot.empty()) return false;
    for (size_t i = 0; i < s->slots.size(); ++i) {
        if (s->slots[i].slot != slot) continue;
        if (s->slots[i].look == s->current && i + 1 == s->slots.size()) return false;
        s->slots.erase(s->slots.begin() + static_cast<std::ptrdiff_t>(i));  // to the back: the newest
        break;
    }
    s->slots.push_back({slot, s->current});
    while (s->slots.size() > kMostSlots) s->slots.erase(s->slots.begin());
    return true;
}

// The game read `slot`: its look, when it has a record, is the look now. True when it changed.
inline bool SlotRead(Saved* s, const std::string& slot, bool* found = nullptr) {
    if (found) *found = false;
    for (const SlotLook& sl : s->slots) {
        if (sl.slot != slot) continue;
        if (found) *found = true;
        if (sl.look == s->current) return false;
        s->current = sl.look;
        return true;
    }
    return false;
}

// --- The preview: the view out of the body while the page is open --------------------------------
// The view (rows forward, left, up, position in cm; game space: x forward, y left, z up at yaw 0)
// is moved as one rigid piece: every pose V becomes to + Yaw(turn) (V - pivot). At the latch the
// view stands `distance` from the body's root, `orbit` round from its front (counter-clockwise
// seen from above: toward its left), at the eye's own height (the ground stays where the
// player's feet are), and the way the player looks then (toward the menu's panel) is turned so
// that the body is seen `side` to the left of it. The player's own head still moves the view
// (world-locked: it looks round the body from there); the mod adds no motion. A walk round (the
// stick's sideways push) is a new latch with the quick fade, never a glide.

struct Preview {
    float pivot[3] = {};
    float to[3] = {};
    float turn = 0.0f;  // radians about +z
};

inline constexpr float kPi = 3.14159265358979f;

// `view`: the composed view at the latch; `root`: the body's root (cm); `front`: the way the body
// faces (radians). False when something is not a number.
inline bool Latch(const float view[16], const float root[3], float front, float distanceCm, float sideDeg,
                  float orbitDeg, Preview* out) {
    if (!std::isfinite(front) || !std::isfinite(distanceCm) || !std::isfinite(sideDeg) ||
        !std::isfinite(orbitDeg)) {
        return false;
    }
    for (int i = 0; i < 3; ++i) {
        if (!std::isfinite(view[12 + i]) || !std::isfinite(root[i])) return false;
    }
    const float gaze = cameramath::Heading(view, view + 8);
    const float side = sideDeg * kPi / 180.0f;
    const float at = front + orbitDeg * kPi / 180.0f;  // the heading from the body to the view
    Preview p;
    for (int i = 0; i < 3; ++i) p.pivot[i] = view[12 + i];
    p.to[0] = root[0] + std::cos(at) * distanceCm;
    p.to[1] = root[1] + std::sin(at) * distanceCm;
    p.to[2] = view[14];
    // From `to` the body is at the heading at + pi; the turned gaze is gaze + turn, and the body
    // should be `side` left of it: at + pi = gaze + turn + side.
    p.turn = static_cast<float>(std::remainder(at + kPi - side - gaze, 2.0f * kPi));
    *out = p;
    return true;
}

// The walk round: a sideways push of a stick (past kFlickOn, more sideways than up or down) is
// one step, the next only after the stick came back under kFlickOff. +1 a push right: the view
// walks to its own right round the body, -1 left, 0 none.
inline constexpr float kOrbitStepDeg = 45.0f;
inline constexpr float kFlickOn = 0.7f, kFlickOff = 0.3f;

class Flick {
public:
    int Update(float x, float y) {
        if (!std::isfinite(x) || !std::isfinite(y)) x = y = 0.0f;
        const float ax = std::fabs(x);
        if (!armed_) {
            if (ax < kFlickOff) armed_ = true;
            return 0;
        }
        if (ax >= kFlickOn && ax > std::fabs(y)) {
            armed_ = false;
            return x > 0.0f ? 1 : -1;
        }
        return 0;
    }
    // A page opened with the stick already pushed: wait for it to come back first.
    void Reset() { armed_ = false; }

private:
    bool armed_ = false;
};

// The orbit after `steps`, kept in -180..180. Facing the body, the view's right is the way the
// orbit grows (counter-clockwise seen from above), so a push right adds.
inline float OrbitAfter(float orbitDeg, int steps) {
    float o = orbitDeg + static_cast<float>(steps) * kOrbitStepDeg;
    o = static_cast<float>(std::remainder(o, 360.0f));
    return o <= -180.0f ? o + 360.0f : o;
}

// The VR menu's pause while the page is shown (preview_time), and its one step up: when the game
// has not posed its camera for kNoCameraMs since the page came up at the near stop, its camera
// waits for more than a near stop, so Mushin's 0.1 (known to keep it posing) is used from then on
// this start. `stepped`: that happened already.
inline constexpr uint64_t kNoCameraMs = 800;
inline float PreviewTime(const Config& c, bool stepped) {
    if (!c.on || !c.preview) return 0.0f;
    const float t = c.timeScale < kLeastTimeScale ? kLeastTimeScale : c.timeScale > kMostTimeScale ? kMostTimeScale : c.timeScale;
    return stepped && t < kKnownPosingScale ? kKnownPosingScale : t;
}
inline bool StepUp(const Config& c, bool stepped, uint64_t shownForMs, uint64_t sincePreviewMs) {
    return c.on && c.preview && !stepped && c.timeScale < kKnownPosingScale && shownForMs >= kNoCameraMs &&
           sincePreviewMs >= kNoCameraMs;
}

// --- The VR body with every look ----------------------------------------------------------------
// The looks only show or hide groups of the hero's own model: its skeleton is the same (the VR
// body's joint numbers, HeroRig.h's 655, and Appearance.h MapRoles stay Jin's), so the IK, the
// legs and the head hide work as before. What the head hide needs: every hair, beard, mask and
// head piece the creator can show must be one of HeadwearKeys.h's parts, whose keys come from
// tools/headwear_keys.py `part_of` by the mesh's name. This is that rule, for the self-test.
enum class HideAs : uint8_t { None, Face, Hair, Mask, Helmet };
inline HideAs HeadHideOf(std::string_view name) {
    std::vector<std::string_view> words;
    for (size_t from = 0; from <= name.size();) {
        size_t to = name.find('_', from);
        if (to == std::string_view::npos) to = name.size();
        words.push_back(name.substr(from, to - from));
        from = to + 1;
    }
    const auto word = [&](std::string_view w) {
        for (std::string_view x : words) {
            if (x == w) return true;
        }
        return false;
    };
    const auto has = [&](std::string_view s) { return name.find(s) != std::string_view::npos; };
    if (name == "hero_head") return HideAs::Face;
    if (word("prop") || has("dagger")) return HideAs::None;
    if (has("mask") && word("hair") && name.rfind("hero_hair_", 0) != 0) return HideAs::Mask;
    if (word("hair")) return HideAs::Hair;
    if (has("mask")) return HideAs::Mask;
    bool hat = false;
    for (std::string_view x : words) {
        if (x == "hat") hat = true;
        if (x.size() > 3 && x.substr(0, 3) == "hat") {
            bool digits = true;
            for (char ch : x.substr(3)) digits = digits && ch >= '0' && ch <= '9';
            hat = hat || digits;
        }
    }
    if (has("helmet") || has("headband") || word("crest") || word("strawhat") || hat) return HideAs::Helmet;
    return HideAs::None;
}

// The rig the look is on, for the log (the joint count of its model data).
inline const char* RigVerdict(int joints) {
    if (joints == static_cast<int>(appearance::kJinJoints)) return "Jin's own: the VR body's joints as they are";
    if (joints <= 0) return "not read";
    return "NOT Jin's 655: the VR body waits for its own rig check (HeroRig.h)";
}

inline void ApplyPreview(const Preview& p, float m[16]) {
    const float c = std::cos(p.turn), s = std::sin(p.turn);
    for (int row = 0; row < 3; ++row) {
        float* v = m + row * 4;
        const float x = v[0], y = v[1];
        v[0] = c * x - s * y;
        v[1] = s * x + c * y;
    }
    const float d[3] = {m[12] - p.pivot[0], m[13] - p.pivot[1], m[14] - p.pivot[2]};
    m[12] = p.to[0] + c * d[0] - s * d[1];
    m[13] = p.to[1] + s * d[0] + c * d[1];
    m[14] = p.to[2] + d[2];
}

}  // namespace tsv::creator
