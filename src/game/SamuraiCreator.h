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
// Player-facing text is gender-neutral ("you", "your samurai"). `body` is in the save: "hero", or
// "heroine" for a look made while the Legends heroine's model was worn (creator.txt `body heroine`;
// the body section below); version 1 either way.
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
//   set <row> <key> <mesh>... the meshes an option shows instead of its own (row: hair, beard,
//                             look, mask, helmet, band, brow, her_hair; an option that shows
//                             meshes), for trying the sets in the headset without a build; her
//                             options' keys too (HeroineLooks.h HerSets: row hair, brows or
//                             beard, look, mask, helmet; `#` and 16 hex digits names one of her
//                             groups by its hash), used while her model is worn
//   body hero|heroine         the player's model (default hero): `heroine` is the Legends
//                             heroine's, from the next load, and only while the VR body can run
//                             on her rig (RigMap.h; SamuraiCreatorGame.cpp refuses it otherwise);
//                             the page's Body row (Man / Woman, kept per save slot) wins
//                             over it once clicked
//   masako_probe              log only (HeroineVoice.h): whether the speaker `masako` has each of
//                             the hero's effort lines; nothing played or changed
//   body_live                 the body bridge (BodyBridge.h): a Body row choice comes in play, not
//                             at the next load: the page closes by itself and, once the samurai is
//                             calm (no fight, not riding, not down), the game's own respawn (its
//                             autosave, then its load of auto.sav: a moment of dark) gives the body
//                             chosen; the samurai is put back where it stood and the page opens
//                             again. ON by default (the
//                             owner, 2026-12-18: a player who picks the Woman must not need to know
//                             a word; a first spawn as the Man is swapped too); `body_live off`
//                             leaves the choice for the next load
//
// The page's first view: Body (Man / Woman), Head (a link to the Head view: hair, beard, band; on the
// heroine's model her hair and brows), Look, Mask, Helmet, Sounds, Reset.
//
// The body (2026-12-18, the heroine wiring, docs/FEMALE-SAMURAI.md 7.4): `Look::body` is the model
// the look was made on. With the heroine's ("heroine") every row reads her lists
// (HeroineLooks.h OptionsFor: Hair her 10, the Beard row her Brows, Look, Mask, Helmet hers), the
// plan is hers (HerPlan). Each body keeps its own look, voice included (`Saved::other`, 2026-12-22):
// a change of body puts the other one's back (HeroineLooks.h MoveToBody); the first time a body is
// worn its look comes from the one before, each row by its key (ChangeBody). With the hero's,
// everything is as before.
// '#' starts a comment.
//
// tsushimavr_look.json (in the game folder, beside tsushimavr_gear.json): the look now
// ("current"), and the look each save slot had when the game saved it ("slots", by the slot's
// name); loading a slot with a record brings its look back. A look's "other" is the other body's.
// The game's own save is never written.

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
#include "game/Classes.h"
#include "game/HeroGrunts.h"
#include "game/HeroVoice.h"
#include "game/HeroineView.h"
#include "game/HeroineVoice.h"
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
    // The Adachi costume's body pieces: their meshes are `hero_adachi_costume_*`, their groups drop
    // the `hero_` (`adachi_costume_boots_grp` .. in hero.xpps' group index, research 10.2), as the
    // Oni masks' do; the base mesh `hero_adachi_costume` has no group under either name (left out).
    // Its helmet and mask keep the `hero_` (they are groups under those names).
    "adachi_costume_boots", "adachi_costume_bottle", "adachi_costume_chest", "adachi_costume_hands",
    "hero_adachi_costume_helmet", "hero_adachi_costume_mask", "adachi_costume_pants",
    "adachi_costume_skirtarmor", "adachi_costume_thightcovers", "hero_archer_armor_hat_rank2_3",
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
    "hero_offbattle_legends_blood", "hero_offbattle_legends_ink",
    // The Legends Oni masks (the gear HeadOniMask01..06): their meshes are `hero_oni_mask_01..05`,
    // but their groups drop the `hero_`: `oni_mask_01_grp` .. `_05_grp` are in hero.xpps' group
    // index (958 entries, the live count), `hero_oni_mask_0N_grp` are not (research section 9).
    "oni_mask_01", "oni_mask_02", "oni_mask_03", "oni_mask_04", "oni_mask_05",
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

// --- The Legends heroine's head (heroine.xpps; research 10.1) --------------------------------------
// The only Legends face is on her own model (the second player model, `body heroine` in creator.txt):
// one face, six eyebrow sets and ten hairs, each a group `<mesh>_grp` of her model (190 groups) and
// of no other. On the hero's model none of them is a group, so their rows are shown only while her
// model is worn. Names only.
inline constexpr const char* kHeroineFace = "jpf_01_head";
inline constexpr const char* kHeroineMeshes[] = {
    "jpf_01_head",
    "jpf_eyebrow_chenlynn", "jpf_eyebrow_chungcharlet", "jpf_eyebrow_kawamurachihiro",
    "jpf_eyebrow_linchristine", "jpf_eyebrow_misawayoko", "jpf_eyebrow_takahashialpha",
    "jpf_01_hair", "jpf_01_hair_02", "jpf_01_hair_03", "jpf_01_hair_04", "jpf_01_hair_05", "jpf_02_hair",
    "jpf_hair_tomoe", "jpf_ikeda_hair", "jpf_hunter_hair", "samurai_guardian_kaede_hair",
};
inline constexpr int kHeroineMeshCount = static_cast<int>(sizeof(kHeroineMeshes) / sizeof(kHeroineMeshes[0]));

// What a mesh is to the creator. Body (the skin, the face, the underwear) and props are never
// touched; hair, the beard, masks, head pieces (helmets, hats, headbands, crests) and the outfit
// (everything else worn) are the rows'.
enum class Part : uint8_t { Body, Hair, Beard, Mask, Head, Outfit, Prop, Brow };

inline const char* PartName(Part p) {
    switch (p) {
        case Part::Body: return "body";
        case Part::Hair: return "hair";
        case Part::Beard: return "beard";
        case Part::Mask: return "mask";
        case Part::Head: return "head piece";
        case Part::Outfit: return "outfit";
        case Part::Prop: return "prop";
        case Part::Brow: return "brow";
    }
    return "?";
}

inline Part PartOf(std::string_view mesh) {
    const auto has = [&](const char* s) { return mesh.find(s) != std::string_view::npos; };
    if (mesh == "hero_hair_beard") return Part::Beard;
    if (mesh.rfind("hero_body_", 0) == 0 || mesh == "hero_head" || mesh.rfind("hero_underwear", 0) == 0 ||
        mesh == kHeroineFace) {
        return Part::Body;
    }
    if (has("eyebrow")) return Part::Brow;  // the heroine's brows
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

// The first six in their old order (the page's and the save's); the head's rows after them (the
// owner, 2026-12-18: "I just looked at samurai and expected a head menu"): Band (his headbands,
// worn with any hair and helmet), and the heroine's Brow and hair (HerHair, titled "Hair"), shown
// only while her model is worn. Hair, Beard, Band, Brow and HerHair are on the Head view.
enum class Row : uint8_t { Hair, Beard, Look, Mask, Helmet, Sounds, Band, Brow, HerHair, Count };
inline constexpr int kRows = static_cast<int>(Row::Count);

inline const char* RowKey(Row r) {
    switch (r) {
        case Row::Hair: return "hair";
        case Row::Beard: return "beard";
        case Row::Look: return "look";
        case Row::Mask: return "mask";
        case Row::Helmet: return "helmet";
        case Row::Sounds: return "sounds";
        case Row::Band: return "band";
        case Row::Brow: return "brow";
        case Row::HerHair: return "her_hair";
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
        case Row::Band: return "Band";
        case Row::Brow: return "Brow";
        case Row::HerHair: return "Hair";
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
    {"sakai", "Clan", "hero_hair_sakai_rank1"},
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

// The Beard row (the owner, 2026-12-18: "Beards in samurai maker don't do anything from what I
// can see"). The hero's model has ONE beard (`hero_hair_beard`), shown by the game (the appearance
// probe: `hero_hair_beard_grp: shown`), so the old "game's / shown / hidden" were two looks under
// three names. Now: On (the game's own: the beard as the game shows it), Off (hidden), and the
// beard-like pieces the hero's model carries: three half masks with a beard or a moustache on
// them (research 8.3). Those are masks, so they hide every other mask (as a Mask row choice does)
// and the beard under them; with a mask chosen in the Mask row, that mask wins and they are not
// shown (two masks on one face). The head is hidden in the player's own view, so the page says to
// look in the preview or a mirror. Keys "game" and "hidden" are the save's old ones.
inline constexpr Option kBeards[] = {
    {"game", "On", ""},
    {"hidden", "Off", ""},
    {"menpo", "Menpo", "hero_mask_half_menpo_beard"},
    {"moustache", "Moustache", "hero_mask_half_menpo_mustache"},
    {"handlebar", "Handlebar", "hero_mask_half_big_mustache"},
};
inline constexpr int kBeardOff = 1;   // the beard hidden
inline constexpr int kBeardMasks = 2; // from here: a half mask with a beard

// The Look row: every outfit the hero's own model carries, by set and rank (docs/SAMURAI-CREATOR-
// RESEARCH.md section 8, the audit of 2026-12-18). A look hides every outfit piece of the model
// and shows its set, so nothing of the worn armour is left under it (no double sleeves). Which
// meshes make each rank is read from the meshes' names (`_rank1_2` is shared by ranks 1 and 2,
// `_shared_all` by all): a guess until seen in the headset, tried without a build with creator.txt
// `set look <key> <meshes>`. The game's own sets are logged once a model (`creator: the outfit the
// game shows now`), so wearing each armour once in the game's menu checks them.
// Option 0 (the default) is the armour the player wears now, with its dye, as the game shows it:
// the plan hides no outfit piece then (the owner, 2026-12-16: "It doesn't show the current armor
// the player has": the looks are overrides, chosen on purpose).
// The Legends Samurai pieces (`hero_samurai_armor_legends_ash`, 2 to 4 sub-meshes each, bout of
// 2026-12-18 09:30: "10 part(s)", "5 part(s)", "20 part(s)") are add-ons, not a whole armour: shown
// alone with the boots they left the body bare and full of holes. They now sit on the Samurai
// armour's rank 3, as the Legends Samurai class is the Samurai armour with a theme.
// Bare-skinned looks name the body's groups they need (the worn armour had them removed).
#define TSV_GHOST3 "hero_ghost_armor_rank3 hero_ghost_armor_shared_all hero_ghost_armor_shared_rank2_3 "
#define TSV_SAKAI_SHARED3 "hero_sakai_armor_shared_all hero_sakai_armor_shared_rank2_rank3 "
#define TSV_SAMURAI3                                                                                       \
    "hero_samurai_armor_base_rank_1_2_3 hero_samurai_armor_footwear_all_ranks hero_samurai_armor_rank_2_3_ropes " \
    "hero_samurai_armor_rank_2_3_wrist_ropes hero_samurai_armor_shirt_rank_2_3 "                          \
    "hero_samurai_armor_shoulder_rank_2_3 hero_samurai_armor_elite_rank_3 hero_samurai_thigh_armor_rank_2_3 "
#define TSV_RONIN3 "hero_ronin_armor_rank_3 hero_ronin_armor_rope_rank_2_3 hero_ronin_armor_shared "
#define TSV_WANDERER3                                                                                      \
    "hero_wandering_armor_rank3 hero_wandering_armor_rank2_3 hero_wandering_armor_shared hero_wandering_armor_bottle "
#define TSV_KIMONO_UNDER "hero_off_battle_hakama hero_off_battle_slipper"
inline constexpr Option kLooks[] = {
    {"own", "Current armour", ""},
    // The Legends classes (the old keys kept for the save).
    {"samurai_ash", "Samurai, Ash", TSV_SAMURAI3 "hero_samurai_armor_legends_ash"},
    {"samurai_blood", "Samurai, Blood", TSV_SAMURAI3 "hero_samurai_armor_legends_blood"},
    {"samurai_ink", "Samurai, Ink", TSV_SAMURAI3 "hero_samurai_armor_legends_ink"},
    {"samurai_fire", "Samurai, Fire", TSV_SAMURAI3 "hero_samurai_armor_legends_volcanic"},
    {"hunter", "Hunter 3", "hero_archer_armor_rank3 hero_archer_armor_rank2_3 hero_archer_armor_shared"},
    {"ronin", "Ronin 3", TSV_RONIN3 "hero_ronin_armor_straw_cape"},
    {"assassin", "Assassin", TSV_GHOST3 "hero_ghost_armor_legend_raid"},
    {"assassin_fire", "Assassin, Fire", TSV_GHOST3 "hero_ghost_armor_legend_volcanic"},
    // The Ghost armour.
    {"ghost_1", "Ghost 1", "hero_ghost_armor_rank1 hero_ghost_armor_shared_all hero_ghost_armor_shared_rank1_2"},
    {"ghost_2", "Ghost 2",
     "hero_ghost_armor_rank2 hero_ghost_armor_shared_all hero_ghost_armor_shared_rank1_2 "
     "hero_ghost_armor_shared_rank2_3 hero_ghost_cloak_rank2_withsword"},
    {"ghost_3", "Ghost 3", TSV_GHOST3 "hero_ghost_cloak_rank3_withsword"},
    {"ghost_moss", "Ghost, Moss", TSV_GHOST3 "hero_ghost_armor_overgrowth_barnacles"},
    {"ghost_colossus", "Ghost, Colossus", TSV_GHOST3 "hero_ghost_alrmor_sotc_hangingbits"},
    // The Sakai armour.
    {"sakai_1", "Clan 1", "hero_sakai_armor_rank1 hero_sakai_armor_shared_all hero_sakai_armor_shared_rank1_rank2"},
    {"sakai_2", "Clan 2",
     "hero_sakai_armor_rank2 hero_sakai_armor_shared_all hero_sakai_armor_shared_rank1_rank2 "
     "hero_sakai_armor_shared_rank2_rank3"},
    {"sakai_3", "Clan 3",
     TSV_SAKAI_SHARED3 "hero_sakai_armor_rank3 hero_sakai_armor_rank3_shoulder_armor_r hero_sakai_armor_rank3_thightcovers"},
    {"sakai_sparta", "Clan, Sparta",
     TSV_SAKAI_SHARED3 "hero_sakai_armor_god_of_war hero_sakai_armor_god_of_war_thigh_covers"},
    {"sakai_moss", "Clan, Moss", TSV_SAKAI_SHARED3 "hero_sakai_armor_warrior_overgrowth"},
    {"sakai_raid", "Clan, Raid", TSV_SAKAI_SHARED3 "hero_sakai_armor_raid_guts"},
    // The Samurai armour.
    {"samurai_1", "Samurai 1",
     "hero_samurai_armor_base_rank_1_2_3 hero_samurai_armor_footwear_all_ranks hero_samurai_armor_rank_1_ropes"},
    {"samurai_2", "Samurai 2",
     "hero_samurai_armor_base_rank_1_2_3 hero_samurai_armor_footwear_all_ranks hero_samurai_armor_rank_2_3_ropes "
     "hero_samurai_armor_rank_2_3_wrist_ropes hero_samurai_armor_rank_2_tassles hero_samurai_armor_shirt_rank_2_3 "
     "hero_samurai_armor_shoulder_rank_2_3 hero_samurai_armor_sleeves_rank2 hero_samurai_thigh_armor_rank_2_3"},
    {"samurai_3", "Samurai 3", TSV_SAMURAI3},
    {"broken", "Broken",
     "hero_samurai_armor_broken hero_samurai_armor_broken_rank_1_shirt hero_samurai_armor_broken_shoulder "
     "hero_samurai_armor_broken_arrows hero_samurai_armor_footwear_all_ranks"},
    // The Hunter's (archer) armour.
    {"hunter_1", "Hunter 1", "hero_archer_armor_rank1 hero_archer_armor_rank1_2 hero_archer_armor_shared"},
    {"hunter_2", "Hunter 2",
     "hero_archer_armor_rank2 hero_archer_armor_rank1_2 hero_archer_armor_rank2_3 hero_archer_armor_shared"},
    {"hunter_seeker", "Hunter, Seeker",
     "hero_archer_horizon_armor_rank3 hero_archer_horizon_armor_shared hero_archer_horizon_armor_extra "
     "hero_archer_horizon_fur"},
    // The Ronin armour (the files' `ronin_armor`).
    {"ronin_1", "Ronin 1", "hero_ronin_armor_rank_1 hero_ronin_armor_rank_1_2_hakama hero_ronin_armor_shared"},
    {"ronin_2", "Ronin 2",
     "hero_ronin_armor_rank_2 hero_ronin_armor_rank_1_2_hakama hero_ronin_armor_rope_rank_2_3 hero_ronin_armor_shared"},
    {"ronin_crow", "Ronin, Crow", TSV_RONIN3 "hero_ronin_armor_bloodborne_chain hero_ronin_armor_bloodborne_feathers"},
    {"ronin_moss", "Ronin, Moss", TSV_RONIN3 "hero_ronin_armor_overgrowth hero_ronin_armor_overgrowth_moss"},
    {"ronin_raid", "Ronin, Raid",
     "hero_ronin_raid_parts_jacket hero_ronin_raid_parts_hakama hero_ronin_raid_parts_fur hero_ronin_armor_shared"},
    // The traveller's clothes (the files' `wandering_armor`) and their Legends themes.
    {"wanderer_1", "Wanderer 1",
     "hero_wandering_armor_rank1 hero_wandering_armor_rank1_2 hero_wandering_armor_shared hero_wandering_armor_bottle"},
    {"wanderer_2", "Wanderer 2",
     "hero_wandering_armor_rank2 hero_wandering_armor_rank1_2 hero_wandering_armor_rank2_3 hero_wandering_armor_shared "
     "hero_wandering_armor_bottle"},
    {"wanderer_3", "Wanderer 3", TSV_WANDERER3},
    {"wanderer_ash", "Wanderer, Ash", TSV_WANDERER3 "hero_wandering_armor_legends_ash"},
    {"wanderer_blood", "Wanderer, Blood", TSV_WANDERER3 "hero_wandering_armor_legends_blood"},
    {"wanderer_ink", "Wanderer, Ink", TSV_WANDERER3 "hero_wandering_armor_legends_ink"},
    // The Kamakura armour.
    {"kamakura_1", "Kamakura 1",
     "hero_kamakura_armor_all_ranks hero_kamakura_armor_jacket_rank1 hero_kamakura_armor_shin_wrap_rank1_2"},
    {"kamakura_2", "Kamakura 2",
     "hero_kamakura_armor_all_ranks hero_kamakura_armor_jacket_rank2 hero_kamakura_armor_rank2_3 "
     "hero_kamakura_armor_shin_wrap_rank1_2"},
    {"kamakura_3", "Kamakura 3",
     "hero_kamakura_armor_all_ranks hero_kamakura_armor_rank2_3 hero_kamakura_armor_rank3"},
    // The Sarugami armour (the files' `monkey_armor`).
    {"sarugami_1", "Sarugami 1",
     "hero_monkey_armor_all_ranks hero_monkey_armor_belt_rank_1_2 hero_monkey_armor_chest_rank_1 "
     "hero_monkey_armor_footwear_rank_1 hero_monkey_armor_thighs_rank_1"},
    {"sarugami_2", "Sarugami 2",
     "hero_monkey_armor_all_ranks hero_monkey_armor_belt_rank_1_2 hero_monkey_armor_cape_rank_2 "
     "hero_monkey_armor_cape_rank_2_3 hero_monkey_armor_chest_rank_2 hero_monkey_armor_chest_rank_2_3 "
     "hero_monkey_armor_footwear_rank_2_3 hero_monkey_armor_thigh_rank_2_3"},
    {"sarugami_3", "Sarugami 3",
     "hero_monkey_armor_all_ranks hero_monkey_armor_belt_rank_3 hero_monkey_armor_cape_rank_3 "
     "hero_monkey_armor_cape_rank_2_3 hero_monkey_armor_chest_rank_3 hero_monkey_armor_chest_rank_2_3 "
     "hero_monkey_armor_footwear_rank_2_3 hero_monkey_armor_footwear_rank_3 hero_monkey_armor_thigh_rank_2_3 "
     "hero_monkey_armor_rank_3_fur"},
    // Whole outfits of one set each.
    {"mongol", "Mongol",
     "hero_mongol_armor_chest hero_mongol_armor_armguard hero_mongol_armor_belt hero_mongol_armor_fur "
     "hero_mongol_armor_pant hero_mongol_armor_shoe hero_mongol_armor_shoulderpad hero_mongol_armor_skirt "
     "hero_mongol_armor_skirt_armor"},
    // By its groups' names (research 10.2: 7 of the 8 meshes asked for are groups without `hero_`).
    {"adachi", "Adachi",
     "adachi_costume_chest adachi_costume_pants adachi_costume_boots adachi_costume_bottle adachi_costume_hands "
     "adachi_costume_skirtarmor adachi_costume_thightcovers"},
    {"ishikawa", "Ishikawa",
     "hero_ishikawa_costume_shirt hero_ishikawa_costume_pants hero_ishikawa_costume_belt "
     "hero_ishikawa_costume_gauntlet hero_ishikawa_costume_ropes hero_ishikawa_costume_slipper"},
    {"ryuzo", "Ryuzo", "hero_ryuzo_costume hero_ryuzo_cape"},
    {"pirate", "Pirate",
     "hero_pirate_costume_upper hero_pirate_costume_pant hero_pirate_costume_arm hero_pirate_costume_accessories "
     "hero_pirate_costume_chainmail_card hero_pirate_costume_rag hero_pirate_costume_rings hero_pirate_costume_ropes "
     "hero_pirate_costume_thread"},
    {"kimono", "Kimono", "hero_off_battle_kimono " TSV_KIMONO_UNDER},
    {"kimono_ash", "Kimono, Ash", "hero_offbattle_legends_ash " TSV_KIMONO_UNDER},
    {"kimono_blood", "Kimono, Blood", "hero_offbattle_legends_blood " TSV_KIMONO_UNDER},
    {"kimono_ink", "Kimono, Ink", "hero_offbattle_legends_ink " TSV_KIMONO_UNDER},
    {"injured", "Injured",
     "hero_injured_upper_body hero_injured_pants hero_injured_footwear hero_injured_bandages"},
    {"prisoner", "Prisoner", "hero_cangue_shirt_upper hero_cangue_pants hero_cangue_pants_shirtpiece"},
    {"cangue", "Cangue",
     "hero_cangue_armor_shirt_upper hero_cangue_armor_pants hero_cangue_armor_pants_shirtpiece "
     "hero_cangue_armor_cangue_belt"},
    {"fundoshi", "Fundoshi",
     "hero_underwear hero_underwear_belt hero_body_torso hero_body_chest hero_body_shoulders hero_body_lowerbody "
     "hero_body_legs hero_body_feet hero_body_l_upper_arm hero_body_r_upper_arm hero_body_l_fore_arm "
     "hero_body_r_fore_arm hero_body_l_lower_arm hero_body_r_lower_arm"},
};
#undef TSV_GHOST3
#undef TSV_SAKAI_SHARED3
#undef TSV_SAMURAI3
#undef TSV_RONIN3
#undef TSV_WANDERER3
#undef TSV_KIMONO_UNDER

// The Mask row: every mask the hero's model carries. Option 1 "none" hides every mask. The five
// Legends Oni masks were dropped on 2026-12-16 (bout 354 "shown ones missing: hero_oni_mask_01")
// because they were asked for under their meshes' names; their groups are `oni_mask_01..05_grp`
// (hero.xpps' group index, research section 9), so they are back at the end (the owner,
// 2026-12-18: "pull legends heads and add that to the samurai creator"). Appended, so the saves'
// keys and the other options' places stay.
inline constexpr Option kMasks[] = {
    {"game", "game's", ""},
    {"none", "none", ""},
    {"kitsune", "Kitsune", "hero_mask_kitsune"},
    {"tengu", "Tengu", "hero_tengu_mask"},
    {"crow", "Crow", "hero_mask_tengu_crow"},
    {"hashihime", "Hashihime", "hero_hashihime_mask"},
    {"kiba_fudo", "Kiba Fudo", "hero_mask_kibafudo"},
    {"tsurimanako", "Tsurimanako", "hero_mask_full_tsurimanako"},
    {"fox", "Fox", "hero_mask_full_fox"},
    {"fox_half", "Fox half", "hero_mask_half_fox"},
    {"cat", "Cat", "hero_mask_cat"},
    {"kappa", "Kappa", "hero_mask_kappa"},
    {"kappa_bowl", "Kappa bowl", "hero_mask_kappa hero_mask_kappa_bowl"},
    {"hannya", "Hannya", "hero_mask_hennya_red hero_mask_hennya_horns_small"},
    {"hannya_raid", "Hannya raid", "hero_mask_hennya_red hero_mask_hennya_horns_raid"},
    {"many_faced", "Many-faced", "hero_many_faced_mask"},
    {"long_horns", "Long horns", "hero_many_faced_mask hero_many_faced_mask_long_horns"},
    {"short_horns", "Short horns", "hero_many_faced_mask hero_many_faced_mask_short_horns"},
    {"colossus", "Colossus", "hero_mask_sotc"},
    {"deluxe", "Deluxe", "hero_digital_deluxe_mask"},
    {"menpo", "Menpo", "hero_mask_half_menpo"},
    {"wolf", "Wolf", "hero_mask_half_wolf"},
    {"skull", "Skull", "hero_mask_half_skull"},
    {"monkey", "Monkey", "hero_mask_half_monkey"},
    {"long_nose", "Long nose", "hero_mask_half_nosy"},
    {"old_man", "Old man", "hero_mask_half_oldman"},
    {"broken", "Broken", "hero_mask_half_broken"},
    {"cloth", "Cloth", "hero_mask_half_cloth"},
    {"rope", "Rope", "hero_mask_half_twistedrope"},
    {"ghost", "Ghost", "hero_ghost_armor_rank3_mask"},
    {"ghost_moss", "Ghost moss", "hero_ghost_armor_overgrowth_mask"},
    {"sakai_2", "Clan 2", "hero_sakai_armor_rank2_mask"},
    {"sakai_3", "Clan 3", "hero_sakai_armor_rank3_mask"},
    {"elite", "Elite", "hero_samurai_elite_mask"},
    {"kamakura", "Kamakura", "hero_kamakura_armor_mask"},
    {"sarugami", "Sarugami", "hero_monkey_armor_mask_rank_2_3"},
    {"mongol", "Mongol", "hero_mongol_armor_mask"},
    {"adachi", "Adachi", "hero_adachi_costume_mask"},
    // The Legends Oni masks (Legends gear, slot ArmorMaskFull; docs/armour-catalogue.csv).
    {"oni_1", "Oni 1", "oni_mask_01"},
    {"oni_2", "Oni 2", "oni_mask_02"},
    {"oni_3", "Oni 3", "oni_mask_03"},
    {"oni_4", "Oni 4", "oni_mask_04"},
    {"oni_5", "Oni 5", "oni_mask_05"},
};

// The Helmet row: every helmet, hat and headband on the hero's model, with its crest or ropes
// where the names pair them (a guess until seen). Option 1 "hidden" hides every head piece.
inline constexpr Option kHelmets[] = {
    {"game", "game's", ""},
    {"hidden", "hidden", ""},
    {"sakai_1", "Clan 1", "hero_sakai_armor_rank1_helmet"},
    {"sakai_2", "Clan 2", "hero_sakai_armor_rank2_helmet hero_sakai_armor_rank2_rank3_helmet"},
    {"sakai_3", "Clan 3",
     "hero_sakai_armor_rank3_helmet hero_sakai_armor_rank2_rank3_helmet hero_sakai_armor_rank3_helmet_antlers"},
    {"sakai_crest", "Clan crest",
     "hero_sakai_armor_rank3_helmet hero_sakai_armor_rank2_rank3_helmet hero_sakai_armor_rank3_helmet_legend_crest"},
    {"sparta", "Sparta", "hero_sakai_armor_helmet_god_of_war"},
    {"sakai_moss", "Clan moss", "hero_sakai_armor_helmet_warrior_overgrowth"},
    {"elite", "Elite",
     "hero_samurai_elite_helmet hero_samurai_elite_helmet_crest_base hero_samurai_elite_helmet_big_crest"},
    {"elite_legend", "Elite legend", "hero_samurai_elite_helmet hero_samurai_elite_helmet_legend"},
    {"legends", "Legends",
     "hero_samurai_helmet_rank_5_legends hero_samurai_helmet_rank_5_legends_crest "
     "hero_samurai_helmet_rank_5_legends_logo"},
    {"kamakura", "Kamakura",
     "hero_kamakura_armor_helmet hero_kamakura_helmet_crest_base hero_kamakura_helmet_crest_shared"},
    {"kamakura_2", "Kamakura 2",
     "hero_kamakura_armor_helmet hero_kamakura_helmet_crest_base hero_kamakura_helmet_crest_legend"},
    {"kamakura_hat", "Kamakura hat", "hero_kamakura_armor_rank2_hat"},
    {"sarugami_1", "Sarugami 1", "hero_monkey_armor_helmet_rank_1"},
    {"sarugami_2", "Sarugami 2", "hero_monkey_armor_helmet_rank_2 hero_monkey_armor_helmet_rank_2_3"},
    {"sarugami_3", "Sarugami 3", "hero_monkey_armor_helmet_rank_3 hero_monkey_armor_helmet_rank_2_3"},
    {"ronin_hat_1", "Ronin hat 1", "hero_ronin_armor_rank1_hat"},
    {"ronin_hat_2", "Ronin hat 2", "hero_ronin_armor_rank2_hat"},
    {"ronin_hat_3", "Ronin hat 3", "hero_ronin_armor_rank3_hat"},
    {"ronin_raid", "Ronin raid", "hero_ronin_raid_parts_hat"},
    {"hunter_hat_2", "Hunter hat 2", "hero_archer_armor_hat_rank2_3 hero_archer_armor_hat_rank2_straps"},
    {"hunter_hat_3", "Hunter hat 3",
     "hero_archer_armor_hat_rank2_3 hero_archer_armor_hat_rank3 hero_archer_armor_hat_rank3_straps"},
    {"straw_1", "Straw 1", "hero_samurai_ronin_straw_hat1"},
    {"straw_1_legends", "Straw legend", "hero_samurai_ronin_straw_hat1_legends"},
    {"straw_2", "Straw 2", "hero_samurai_ronin_straw_hat2"},
    {"straw_3", "Straw 3", "hero_samurai_ronin_straw_hat3"},
    {"straw_4", "Straw 4", "hero_samurai_ronin_straw_hat4"},
    {"straw_4_flowers", "Straw 4 bloom", "hero_samurai_ronin_straw_hat4 hero_samurai_ronin_straw_hat4_flowers"},
    {"straw_5", "Straw 5", "hero_samurai_ronin_straw_hat5"},
    {"straw_5_moss", "Straw 5 moss", "hero_samurai_ronin_straw_hat5 hero_samurai_ronin_straw_hat5_moss"},
    {"straw_6", "Straw 6", "hero_samurai_ronin_straw_hat6"},
    {"straw_6_plume", "Straw 6 plume",
     "hero_samurai_ronin_straw_hat6 hero_samurai_ronin_straw_hat6_bloodborne_feathers"},
    {"straw_6_moss", "Straw 6 moss", "hero_samurai_ronin_straw_hat6 hero_samurai_ronin_straw_hat6_overgrowth_moss"},
    {"straw_6_fungi", "Straw 6 fungi",
     "hero_samurai_ronin_straw_hat6 hero_samurai_ronin_straw_hat6_overgrowth_mushrooms"},
    {"tengai", "Tengai", "hero_straw_hat_tengai"},
    {"curved", "Curved hat", "hero_strawhat_curvedtop"},
    {"damaged_ash", "Damaged Ash", "hero_strategist_damaged_hat_ash"},
    {"damaged_blood", "Damaged Blood", "hero_strategist_damaged_hat_blood"},
    {"damaged_ink", "Damaged Ink", "hero_strategist_damaged_hat_ink"},
    {"iki_hat_1", "Iki hat 1", "hero_iki_hat_01"},
    {"iki_hat_2", "Iki hat 2", "hero_iki_hat_02"},
    {"weaponsmaster", "Weaponsmaster", "hero_weaponsmaster_helmet"},
    {"eagle", "Eagle", "hero_eagle_helmet"},
    {"mongol", "Mongol", "hero_mongol_armor_helmet"},
    {"mongol_2", "Mongol 2", "hero_mongol_antimelee_helmet"},
    {"adachi", "Adachi", "hero_adachi_costume_helmet"},
    {"ryuzo", "Ryuzo", "hero_ryuzo_hat"},
};

// The Band row (the Head view): the hero's headbands, moved from the Helmet row on 2026-12-18 so a
// band is worn with any hair, and with a helmet or hat (the old saves' helmet keys of these come
// back as this row's, with the helmet hidden, as they were: detail::LookOf). Option 1 "none" hides
// every band; the Helmet row's "hidden" hides them too unless a band is chosen here.
inline constexpr Option kBands[] = {
    {"game", "game's", ""},
    {"none", "none", ""},
    {"ghost_band", "Ghost", "hero_ghost_armor_rank3_headband"},
    {"band_1", "Reward 1", "hero_headband_reward_01"},
    {"band_2", "Reward 2", "hero_headband_reward_02"},
    {"band_3", "Reward 3", "hero_headband_reward_03"},
    {"band_4", "Reward 4", "hero_headband_reward_04"},
    {"band_5", "Reward 5", "hero_headband_reward_05"},
    {"rope_band", "Rope", "hero_headband_rope"},
    {"seeker_band", "Seeker", "hero_horizon_headband"},
    {"iki_band_1", "Iki 1", "hero_iki_headband_01"},
    {"iki_band_2", "Iki 2", "hero_iki_headband_02"},
};

// The heroine's rows (her model only, research 10.1). Her brow sets' mesh names carry people's
// names: the page numbers them. Her hairs by their meshes' own words.
// RETIRED from the page on 2026-12-18 (the heroine wiring): on her body the Hair and Beard rows read
// her own lists (HeroineLooks.h: Hair 1..10, Brows 1..6), so these two rows are never shown. They
// stay so a save written with them still reads; a pick of them is carried to her Hair and Beard
// rows when the body becomes hers (HeroineLooks.h ChangeBody).
inline constexpr Option kBrows[] = {
    {"game", "game's", ""},
    {"brow_1", "1", "jpf_eyebrow_chenlynn"},
    {"brow_2", "2", "jpf_eyebrow_chungcharlet"},
    {"brow_3", "3", "jpf_eyebrow_kawamurachihiro"},
    {"brow_4", "4", "jpf_eyebrow_linchristine"},
    {"brow_5", "5", "jpf_eyebrow_misawayoko"},
    {"brow_6", "6", "jpf_eyebrow_takahashialpha"},
};
inline constexpr Option kHerHairs[] = {
    {"game", "game's", ""},
    {"style_1", "Style 1", "jpf_01_hair"},
    {"style_2", "Style 2", "jpf_01_hair_02"},
    {"style_3", "Style 3", "jpf_01_hair_03"},
    {"style_4", "Style 4", "jpf_01_hair_04"},
    {"style_5", "Style 5", "jpf_01_hair_05"},
    {"style_6", "Style 6", "jpf_02_hair"},
    {"tomoe", "Tomoe", "jpf_hair_tomoe"},
    {"ikeda", "Ikeda", "jpf_ikeda_hair"},
    {"hunter", "Hunter", "jpf_hunter_hair"},
    {"kaede", "Kaede", "samurai_guardian_kaede_hair"},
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
        case Row::Band: return {kBands, static_cast<int>(sizeof(kBands) / sizeof(kBands[0]))};
        case Row::Brow: return {kBrows, static_cast<int>(sizeof(kBrows) / sizeof(kBrows[0]))};
        case Row::HerHair: return {kHerHairs, static_cast<int>(sizeof(kHerHairs) / sizeof(kHerHairs[0]))};
        default: return {nullptr, 0};
    }
}

}  // namespace tsv::creator

// The heroine's lists and plan (HeroineLooks.h, included at the end of this file: it needs the
// types above and below). Declared here so the rows below read the lists of the look's body.
namespace tsv::heroine {
inline creator::Options OptionsFor(Body body, creator::Row r);
inline const char* HerRowTitle(creator::Row r);
inline const char* HerRowKey(creator::Row r);
}  // namespace tsv::heroine

namespace tsv::creator {

// The look's body (Look::body below; anything but "heroine" is the hero's).
inline bool HerBody(const std::string& body) { return heroine::BodyOf(body) == heroine::Body::Heroine; }
// A row's options for a body: his lists, or hers on the heroine's body (some of his rows none).
inline Options OptionsForBody(const std::string& body, Row r) { return heroine::OptionsFor(heroine::BodyOf(body), r); }
inline const char* RowTitleFor(const std::string& body, Row r) { return HerBody(body) ? heroine::HerRowTitle(r) : RowTitle(r); }
inline const char* RowKeyFor(const std::string& body, Row r) { return HerBody(body) ? heroine::HerRowKey(r) : RowKey(r); }

// --- The look ------------------------------------------------------------------------------------

struct Look {
    int pick[kRows] = {};  // an option of each row; 0 the game's own
    std::string body = "hero";              // the model the look is on: "hero" or "heroine" (its lists)
    // The Body row's choice (the Head view, 2026-12-18): the model the game is to give at its next
    // pick (a load: a death, a loaded save), "hero" or "heroine"; empty: none chosen, creator.txt's
    // `body` decides. Kept per save slot with the rest of the look.
    std::string want;
    // The class (Classes.h, docs/CLASSES.md): a path's id ("yaiba"), "" none. Kept per save slot with the
    // look; Reset (the looks') and a body change keep it.
    std::string cls;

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
        return body == o.body && want == o.want && cls == o.cls;
    }
    bool operator!=(const Look& o) const { return !(*this == o); }
};

// A row of the look's body with no list (on hers: Band and the retired Brow and HerHair): the game's.
inline constexpr Option kNotOffered = {"game", "game's", ""};

inline const Option& PickedOption(const Look& l, Row r) {
    const Options o = OptionsForBody(l.body, r);
    if (o.count <= 0) return kNotOffered;
    const int i = l.at(r);
    return o.list[i >= 0 && i < o.count ? i : 0];
}

// The look in one line, for the log (on her body the rows she has, by her rows' names).
inline std::string Describe(const Look& l) {
    std::string out;
    const bool her = HerBody(l.body);
    for (int i = 0; i < kRows; ++i) {
        const Row r = static_cast<Row>(i);
        if (her && OptionsForBody(l.body, r).count <= 0) continue;
        out += std::string(out.empty() ? "" : ", ") + RowKeyFor(l.body, r) + " " + PickedOption(l, r).key;
    }
    if (!l.cls.empty()) out += ", class " + l.cls;
    return out + " (body " + l.body + ")";
}

// --- creator.txt ---------------------------------------------------------------------------------

struct MeshSet {
    Row row = Row::Look;
    std::string key;     // the option's
    std::string meshes;  // space-separated
    bool her = false;    // an option of the heroine's lists (HeroineLooks.h HerSets), else his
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
    herogrunts::Mode grunts = herogrunts::Mode::Off;  // `grunts`: the game hero's efforts and breaths (HeroGrunts.h)
    int classSounds = 0;  // `classsounds`: 0 off, 1 on (our own bank), 2 pack (ClassSounds.h Mode; development, shipped off)
    std::vector<MeshSet> sets;
    // `body heroine`: the Legends heroine's model for the player (stage 3 of research 10.5), from the
    // next load; refused (the hero's stays) unless the VR body can run on her rig. Not by default.
    bool heroine = false;
    bool masakoProbe = false;  // `masako_probe` (HeroineVoice.h): log only
    // `body_live` (BodyBridge.h): a Body row choice is given in play, through the game's own respawn
    // (its autosave, then its load of auto.sav), once the samurai is calm. On by default (the owner,
    // 2026-12-18, after bout 403's first swap worked): `body_live off` turns it off.
    bool bodyLive = true;
    int unknown = 0;  // lines not understood
};

}  // namespace tsv::creator

namespace tsv::heroine {
inline std::vector<creator::MeshSet> HerSets(std::string_view text);
}  // namespace tsv::heroine

namespace tsv::creator {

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
        const std::string raw = line;  // her `set` lines keep their `#<hash>` words (HerSets)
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
        } else if (w.size() == 1 && w[0] == heroine::kProbeWord) {
            c.masakoProbe = true;
            ok = true;
        } else if (w.size() == 1 && w[0] == "body_live") {
            c.bodyLive = true;
            ok = true;
        } else if (w.size() == 2 && w[0] == "body_live") {
            ok = detail::OnOff(w[1], &c.bodyLive);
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
        } else if (w.size() == 2 && w[0] == "grunts") {
            ok = true;
            if (w[1] == "off") {
                c.grunts = herogrunts::Mode::Off;
            } else if (w[1] == "breaths") {
                c.grunts = herogrunts::Mode::Breaths;
            } else if (w[1] == "on") {
                c.grunts = herogrunts::Mode::On;
            } else {
                ok = false;
            }
        } else if (w.size() == 2 && w[0] == "classsounds") {
            ok = true;
            if (w[1] == "on" || w[1] == "bank") {
                c.classSounds = 1;
            } else if (w[1] == "pack") {
                c.classSounds = 2;
            } else if (w[1] == "off") {
                c.classSounds = 0;
            } else {
                ok = false;
            }
        } else if (w.size() == 2 && w[0] == "body" && (w[1] == "hero" || w[1] == "heroine")) {
            c.heroine = w[1] == "heroine";
            ok = true;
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
            // Any option that shows meshes of its own (not the game's, "none" or "hidden").
            const int at = RowOfKey(w[1], &s.row) && s.row != Row::Sounds ? OptionIndex(s.row, w[2]) : -1;
            if (at > 0 && OptionsOf(s.row).list[at].meshes[0] != '\0') {
                s.key = w[2];
                for (size_t i = 3; i < w.size(); ++i) s.meshes += (i > 3 ? " " : "") + detail::Lower(w[i]);
                c.sets.push_back(s);
                ok = true;
            }
        }
        if (w[0] == "set") {
            // Her options' keys (HeroineLooks.h): read from the line as written, `#<hash>` words kept.
            for (MeshSet& s : heroine::HerSets(raw)) {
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
        if (!s.her && s.row == r && s.key == o.list[index].key) out = s.meshes;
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

}  // namespace tsv::creator

namespace tsv::heroine {
inline std::vector<creator::GroupWant> HerPlan(const creator::Look& l, const creator::Config& c);
}  // namespace tsv::heroine

namespace tsv::creator {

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
    // On the heroine's body: her groups, her rows (HeroineLooks.h).
    if (HerBody(l.body)) return heroine::HerPlan(l, c);
    std::vector<GroupWant> plan;
    if (!c.on) return plan;
    // The hides first, then the shows over them.
    if (l.at(Row::Look) > 0) detail::PutPart(&plan, Part::Outfit, Want::Hide, Row::Look);
    if (l.at(Row::Hair) > 0) {
        detail::PutPart(&plan, Part::Hair, Want::Hide, Row::Hair);
        const Options o = OptionsOf(Row::Hair);
        for (int i = 1; i < o.count; ++i) detail::PutAll(&plan, MeshesOf(Row::Hair, i, c), Want::Hide, Row::Hair);
    }
    // A beard mask (a half mask with a beard) is a mask: it hides the others as a Mask row choice
    // does, unless the Mask row chose one of its own (that one wins: two masks on one face).
    const bool beardMask = l.at(Row::Beard) >= kBeardMasks && l.at(Row::Mask) <= 1;
    if (l.at(Row::Mask) > 0 || beardMask) {
        const Row by = l.at(Row::Mask) > 0 ? Row::Mask : Row::Beard;
        detail::PutPart(&plan, Part::Mask, Want::Hide, by);
        for (const Row r : {Row::Mask, Row::Beard}) {
            const Options o = OptionsOf(r);
            for (int i = 1; i < o.count; ++i) detail::PutAll(&plan, MeshesOf(r, i, c), Want::Hide, by);
        }
    }
    if (l.at(Row::Helmet) > 0) {
        detail::PutPart(&plan, Part::Head, Want::Hide, Row::Helmet);
        const Options o = OptionsOf(Row::Helmet);
        for (int i = 2; i < o.count; ++i) detail::PutAll(&plan, MeshesOf(Row::Helmet, i, c), Want::Hide, Row::Helmet);
    }
    // The head's own rows: each hides every option of its row, then shows its choice (below).
    for (const Row r : {Row::Band, Row::Brow, Row::HerHair}) {
        if (l.at(r) <= 0) continue;
        const Options o = OptionsOf(r);
        for (int i = 1; i < o.count; ++i) detail::PutAll(&plan, MeshesOf(r, i, c), Want::Hide, r);
    }
    // Off, or a beard mask over it: the beard hidden.
    if (l.at(Row::Beard) == kBeardOff || beardMask) detail::Put(&plan, "hero_hair_beard", Want::Hide, Row::Beard);
    if (l.at(Row::Look) > 0) detail::PutAll(&plan, MeshesOf(Row::Look, l.at(Row::Look), c), Want::Show, Row::Look);
    if (l.at(Row::Hair) > 0) detail::PutAll(&plan, MeshesOf(Row::Hair, l.at(Row::Hair), c), Want::Show, Row::Hair);
    if (l.at(Row::Helmet) > 1) {
        detail::PutAll(&plan, MeshesOf(Row::Helmet, l.at(Row::Helmet), c), Want::Show, Row::Helmet);
    }
    if (l.at(Row::Mask) > 1) detail::PutAll(&plan, MeshesOf(Row::Mask, l.at(Row::Mask), c), Want::Show, Row::Mask);
    if (beardMask) detail::PutAll(&plan, MeshesOf(Row::Beard, l.at(Row::Beard), c), Want::Show, Row::Beard);
    // A band over the Helmet row's hides (its "hidden" hides every head piece, bands among them).
    if (l.at(Row::Band) > 1) detail::PutAll(&plan, MeshesOf(Row::Band, l.at(Row::Band), c), Want::Show, Row::Band);
    for (const Row r : {Row::Brow, Row::HerHair}) {
        if (l.at(r) > 0) detail::PutAll(&plan, MeshesOf(r, l.at(r), c), Want::Show, r);
    }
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
// The game hero's efforts and breaths (HeroGrunts.h): creator.txt's `grunts`; the creator off: the game's own.
inline herogrunts::Mode GruntsMode(const Config& c) { return c.on ? c.grunts : herogrunts::Mode::On; }
// The class's own efforts (ClassSounds.h): `classsounds on` with the creator and its Sounds row on, and
// the hero's effort dropped (with `grunts on` the game's own effort plays and nothing replaces it).
inline bool ClassSoundsOn(const Config& c) {
    return c.on && c.sounds && c.classSounds != 0 && c.grunts != herogrunts::Mode::On;
}
// Its source (ClassSounds.h Mode as an int): 0 off, 1 our own bank, 2 the pack request.
inline int ClassSoundsMode(const Config& c) { return ClassSoundsOn(c) ? c.classSounds : 0; }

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
    bool headHidden = false; // the head is left out of the player's own view (head_view.txt)
    bool headView = false;   // the Head view (its row on the page's first view opens it)
    bool heroine = false;    // the heroine's model is worn now (her face is a group of the model)
    std::string bodyLine;    // the body change under way, in plain words (BodyBridge.h StatusLine)
    bool classes = false;    // classes.txt is on: the Class row (Classes.h)
    classes::Settings classSettings;  // classes.txt's, for the row's lines
    bool classFocus = false;          // the Class row was the last clicked: the left side is the class's
    classes::GiftNow classGift;       // the skill tree on the class's starting jutsu (SkillTreeGame.h)
};

// The page's two views: the first (Body, Head, Look, Mask, Helmet, Sounds, Reset) and the Head view
// (Hair, Beard, Band; on the heroine's model her Hair and Brow; Back).
inline constexpr const char* kHeadView = "view:head";
inline constexpr const char* kFirstView = "view:main";

// A view's row clicked: `*headView` the view it leads to. False: not a view's row.
inline bool ViewClick(const std::string& id, bool* headView) {
    if (id == kHeadView) {
        *headView = true;
        return true;
    }
    if (id == kFirstView) {
        *headView = false;
        return true;
    }
    return false;
}

// The Body row (first on both views; the owner 2026-12-18: "toggling it in the head option for
// female and then that switches the vrik body and all the options to female options"; on the first
// view too since 2026-12-22, so the choice is not a page deeper): Man or Woman, the model the game
// gives at its next pick (+0x79C140 at a load: a death, a loaded save; the game picks the hero's
// model nowhere else, research 13). Its options follow the model worn (Look::body), so they become
// hers once she is worn.
inline constexpr const char* kBodyRow = "body:next";
// The body chosen: the Body row's, else creator.txt's `body`.
inline bool WantsHer(const Look& l, bool configHeroine) {
    return l.want.empty() ? configHeroine : HerBody(l.want);
}
inline const char* BodyLabel(bool her) { return her ? "Woman" : "Man"; }
inline std::string BodyRowLabel(const Look& l, bool configHeroine) {
    return std::string("Body: ") + BodyLabel(WantsHer(l, configHeroine));
}
// The Body row clicked: the other body chosen. False: not the Body row.
inline bool BodyClick(const std::string& id, Look* l, bool configHeroine, std::string* status) {
    if (id != kBodyRow) return false;
    l->want = WantsHer(*l, configHeroine) ? "hero" : "heroine";
    if (status) *status = BodyRowLabel(*l, configHeroine);
    return true;
}
// The page's line while the body chosen is not the one worn and the bridge has said nothing yet (the
// moment after a click; BodyBridge.h StatusLine after that), or with creator.txt `body_live off`.
inline std::string BodyWaitLine(bool her, bool live = false) {
    if (live) return std::string(her ? "Woman" : "Man") + ": a moment of dark, then back here.";
    return std::string(her ? "Woman" : "Man") + ": from the next load or death.";
}

// The rows of the Head view, in order, for the look's body: on the heroine's her Hair and her
// Brows (the Beard row's place; her headbands are Helmet row options: no Band row on her).
inline std::vector<Row> HeadRows(bool heroine) {
    if (heroine) return {Row::Hair, Row::Beard};
    return {Row::Hair, Row::Beard, Row::Band};
}

// The Beard row's help line, when the head is hidden in the player's own view (on the heroine's
// body the row is her Brows).
inline constexpr const char* kBeardHelp = "Beard: see it in the preview or a mirror.";
inline constexpr const char* kBrowsHelp = "Brows: see them in the preview or a mirror.";

inline std::string RowLabel(const Look& l, Row r) {
    return std::string(RowTitleFor(l.body, r)) + ": " + PickedOption(l, r).label;
}

// --- The class (Classes.h, docs/CLASSES.md) --------------------------------------------------------
// The first view's Class row (one word a button: "Class: Yaiba"): each click the next path (none,
// Yaiba, Raika, Kannagi, Kagerō, none). Its id is a `next:` row's, so the menu art's rules know it;
// its icon is the class's school's.
inline constexpr const char* kClassRow = "next:class";

// The look's class (None for "" or an id this build does not know).
inline classes::Class ClassOf(const Look& l) {
    classes::Class c = classes::Class::None;
    return classes::OfId(l.cls, &c) ? c : classes::Class::None;
}

// The option of `r` with `key` on the look's body, or -1.
inline int ClassOption(const Look& l, Row r, const char* key) {
    if (!key || !*key) return -1;
    const Options o = OptionsForBody(l.body, r);
    for (int i = 0; i < o.count; ++i) {
        if (std::string_view(key) == o.list[i].key) return i;
    }
    return -1;
}

// Class `c` picked: the look's class, and with `look` (classes.txt `look on`) its Legends look on the
// look's body (the Look row) and its voice (the Sounds row). True when the look changed.
inline bool PickClass(Look* l, classes::Class c, bool look) {
    const Look before = *l;
    l->cls = c == classes::Class::None ? std::string() : std::string(classes::IdOf(c));
    if (look && c != classes::Class::None) {
        const classes::ClassInfo& info = classes::InfoOf(c);
        const int at = ClassOption(*l, Row::Look, HerBody(l->body) ? info.lookHer : info.lookHero);
        if (at > 0) l->pick[static_cast<int>(Row::Look)] = at;
        // On the heroine's body the voice stays hers (the Hunter's, HeroineVoice.h): the other three
        // class voices are men's, so a class clicked there used to leave her with one (bout 407,
        // 18:33:18: "CLASS: Yaiba (the look Samurai Blood, the voice Samurai", body heroine). The
        // Sounds row still offers every voice.
        const int voice = HerBody(l->body) ? heroine::kSoundsHunter : ClassOption(*l, Row::Sounds, info.voice);
        if (voice > 0) l->pick[static_cast<int>(Row::Sounds)] = voice;
    }
    return *l != before;
}

// After a body change (HeroineLooks.h ChangeBody: each row by its key): a Look that was the class's
// own set on the old body becomes its own set on the new one (Kagerō's Assassin on his model, its
// Samurai, Ink on hers). True when it moved.
inline bool KeepClassLook(const Look& before, Look* after, bool look) {
    const classes::Class c = ClassOf(*after);
    if (!look || c == classes::Class::None) return false;
    const classes::ClassInfo& info = classes::InfoOf(c);
    const int was = ClassOption(before, Row::Look, HerBody(before.body) ? info.lookHer : info.lookHero);
    if (was <= 0 || before.at(Row::Look) != was) return false;
    const int at = ClassOption(*after, Row::Look, HerBody(after->body) ? info.lookHer : info.lookHero);
    if (at <= 0 || after->at(Row::Look) == at) return false;
    after->pick[static_cast<int>(Row::Look)] = at;
    return true;
}

// The Class row clicked: the next class. False: not the Class row.
inline bool ClassClick(const std::string& id, Look* l, bool look, const classes::Settings& s, std::string* status) {
    if (id != kClassRow) return false;
    const classes::Class next = classes::Next(ClassOf(*l));
    PickClass(l, next, look);
    if (status) *status = classes::StatusLine(next, s);
    return true;
}

inline std::string ClassRowLabel(const Look& l) {
    return std::string("Class: ") + classes::NameOf(ClassOf(l));
}

// The Body row, for either view.
inline ingamemenu::PageRow BodyRowOf(const Look& l, const Config& c) {
    ingamemenu::PageRow row;
    row.id = kBodyRow;
    row.label = BodyRowLabel(l, c.heroine);
    row.icon = "samurai";
    return row;
}
// The body change's line (first on either view), or "": the body chosen is worn.
inline std::string BodyLine(const Look& l, const Config& c, const PageState& s) {
    if (!s.bodyLine.empty()) return s.bodyLine;
    const bool wants = WantsHer(l, c.heroine);
    return wants != s.heroine ? BodyWaitLine(wants, c.bodyLive) : std::string();
}
inline void PutBodyLine(ingamemenu::PageContent* p, const std::string& line) {
    if (line.empty()) return;
    p->lines.insert(p->lines.begin(), line);
    if (p->lines.size() > static_cast<size_t>(ingamemenu::kMaxLines)) p->lines.resize(ingamemenu::kMaxLines);
}

// The page: lines on the left (what is worn, how it is kept), a row per choice on the right
// (each click the next option), and the way back to the game's own look.
inline ingamemenu::PageContent Page(const Look& l, const Config& c, const PageState& s) {
    ingamemenu::PageContent p;
    p.title = kPageName;
    p.side = true;
    p.art = s.headView ? "head" : "samurai";  // its picture under the lines (game/MenuArt.h)
    p.artCaption = "\xE4\xBE\x8D";              // 侍
    if (s.headView) {
        p.lines.push_back("Your samurai's head: click a row on the");
        p.lines.push_back("right to change it.");
        if (s.heroine) {
            p.lines.push_back("Face: the Legends face (one on this body),");
            p.lines.push_back("with six brow sets.");
        } else {
            p.lines.push_back("Face: one on this body (no other face or");
            p.lines.push_back("scar is part of its model).");
        }
        const bool her = HerBody(l.body);
        p.lines.push_back(her ? "Bands and hats: the Helmet row." : "Band: worn with any hair, helmet or hat.");
        if (s.headHidden) p.lines.push_back(her ? kBrowsHelp : kBeardHelp);
        p.lines.push_back("Kept per save slot; never in the game's save.");
        PutBodyLine(&p, BodyLine(l, c, s));
        p.rows.push_back(BodyRowOf(l, c));
        for (const Row r : HeadRows(her)) {
            ingamemenu::PageRow row;
            row.id = std::string(kNextPrefix) + RowKey(r);
            row.label = RowLabel(l, r);
            p.rows.push_back(row);
        }
        ingamemenu::PageRow back;
        back.id = kFirstView;
        back.label = "Back";
        p.rows.push_back(back);
        return p;
    }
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
    if (s.classes) p.lines.push_back(classes::PageLine(ClassOf(l)));
    p.lines.push_back(std::string("Look: ") + (l.at(Row::Look) ? PickedOption(l, Row::Look).label : "the armour you wear"));
    // Hair: the look's body's own list (hers on the heroine's body).
    const Row hair = Row::Hair;
    p.lines.push_back(std::string("Hair: ") + (l.at(hair) ? PickedOption(l, hair).label : "as the armour has it"));
    // The head (beard, hair, mask, helmet) is left out of the player's own view: where to see it.
    if (s.headHidden) p.lines.push_back(HerBody(l.body) ? kBrowsHelp : kBeardHelp);
    if (c.sounds) {
        p.lines.push_back(VoiceLine(l, c));
        if (c.soundsTest && l.at(Row::Sounds) && !s.soundSeen) {
            p.lines.push_back("  outfit test: from the next armour change");
        }
    }
    p.lines.push_back("Kept per save slot; never in the game's save.");
    if (s.classes && s.classFocus) {
        // The Class row just clicked: the class, its school, its passive and its starting jutsu in place
        // of the look's lines (Classes.h ClassLines; the owner 2026-12-18: "I dont see what the difference
        // is besides the looks, are the starting jutsus different?").
        p.lines = classes::ClassLines(ClassOf(l), s.classSettings, s.classGift);
    }
    PutBodyLine(&p, BodyLine(l, c, s));
    p.rows.push_back(BodyRowOf(l, c));  // the one choice that decides every other row: first
    ingamemenu::PageRow head;
    head.id = kHeadView;
    head.label = "Head";  // the Head view: hair, beard, band (one word: a page's link)
    p.rows.push_back(head);
    if (s.classes) {
        ingamemenu::PageRow cls;
        cls.id = kClassRow;
        cls.label = ClassRowLabel(l);  // the button's word: Class
        cls.icon = classes::InfoOf(ClassOf(l)).icon;
        p.rows.push_back(cls);
    }
    for (const Row r : {Row::Look, Row::Mask, Row::Helmet, Row::Sounds}) {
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
// nothing, five clicks for no change (asked under their meshes' names, not their groups': fixed
// 2026-12-18, research section 9).
struct Missing {
    uint64_t bits[kRows] = {};
    bool Has(Row r, int i) const { return i > 0 && i < 64 && ((bits[static_cast<int>(r)] >> i) & 1ull) != 0; }
};

// --- The log's lists ----------------------------------------------------------------------------
// The log names every group a look shows, hides and misses (the owner, 2026-12-18: "look at the
// looks and wire the missing looks"); a log line holds 2048 characters, so long lists are cut
// into pieces.

// A mesh's name without "hero_".
inline std::string ShortName(const std::string& mesh) {
    return mesh.rfind("hero_", 0) == 0 ? mesh.substr(5) : mesh;
}

// The names joined with ", ", in pieces of at most `most` characters (a name longer than that is
// a piece of its own). None: no piece.
inline std::vector<std::string> JoinChunks(const std::vector<std::string>& names, size_t most) {
    std::vector<std::string> out;
    std::string piece;
    for (const std::string& n : names) {
        if (!piece.empty() && piece.size() + 2 + n.size() > most) {
            out.push_back(piece);
            piece.clear();
        }
        piece += (piece.empty() ? "" : ", ") + n;
    }
    if (!piece.empty()) out.push_back(piece);
    return out;
}

// How much of an option is on the model: its meshes, and those not on it (`onModel` says).
struct Coverage {
    int meshes = 0;
    std::vector<std::string> missing;
    bool None() const { return meshes > 0 && static_cast<int>(missing.size()) == meshes; }
    bool Partly() const { return !missing.empty() && static_cast<int>(missing.size()) < meshes; }
};
template <typename OnModel>
Coverage CoverageOf(const std::string& meshes, OnModel onModel) {
    Coverage c;
    for (const std::string& m : detail::Words(meshes)) {
        ++c.meshes;
        if (!onModel(m)) c.missing.push_back(m);
    }
    return c;
}

// The rows whose options show meshes (the voice's has none).
inline constexpr Row kMeshRows[] = {Row::Hair, Row::Beard, Row::Look, Row::Mask, Row::Helmet,
                                   Row::Band, Row::Brow, Row::HerHair};
// The rows of the heroine's model only (hidden on the hero's page; their options are not his groups).
inline bool HeroineRow(Row r) { return r == Row::Brow || r == Row::HerHair; }

// A row clicked: the next option of that row (round), or every row back to the game's own.
// False: not one of the page's rows (or nothing changed). `missing`: options skipped (not on the
// model); option 0, the game's own, never is.
inline bool Click(const std::string& id, Look* l, std::string* status, const Missing* missing = nullptr) {
    if (id == kResetRow) {
        if (l->Game()) return false;
        const std::string body = l->body, want = l->want, cls = l->cls;
        *l = Look{};
        l->body = body;
        l->want = want;  // Reset is the looks', not the body's
        l->cls = cls;    // nor the class's
        if (status) *status = "The game's own look again.";
        return true;
    }
    if (id.rfind(kNextPrefix, 0) != 0) return false;
    Row r;
    if (!RowOfKey(id.substr(std::string(kNextPrefix).size()), &r)) return false;
    const Options o = OptionsForBody(l->body, r);
    if (o.count <= 0) return false;  // a row this body does not have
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

// The other body's look, kept while this one is worn (2026-12-22). Before it, a change of body kept
// only what both bodies share: every start passes through the hero's model once, so each start lost
// the heroine's hair and brows (bout 408, 19:10:15: "hair hair_7, brows brows_6" became "hair game,
// beard game"), and choosing her lost the Man's hair, beard and armour (bout 403, 17:55:25: "hair
// kitsune, beard hidden, look assassin_fire" became "hair game, ... look own").
struct SlotLook {
    std::string slot;  // the game's slot name (auto.sav, manual_0001.sav ...)
    Look look;
    Look other = {};        // with `hasOther`
    bool hasOther = false;  // the other body has been worn with this save
};

struct Saved {
    Look current;
    Look other = {};
    bool hasOther = false;
    std::vector<SlotLook> slots;  // the oldest first
};

// The slot's record is what is worn now, both bodies'.
inline bool SameAs(const Saved& s, const SlotLook& sl) {
    return sl.look == s.current && sl.hasOther == s.hasOther && (!s.hasOther || sl.other == s.other);
}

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
inline std::string LookJson(const Look& l, const Look* other = nullptr) {
    std::string out = "{ \"body\": \"" + Escape(l.body) + "\"";
    if (!l.want.empty()) out += ", \"want\": \"" + Escape(l.want) + "\"";
    if (!l.cls.empty()) out += ", \"class\": \"" + Escape(l.cls) + "\"";
    for (int i = 0; i < kRows; ++i) {
        const Row r = static_cast<Row>(i);
        out += std::string(", \"") + RowKey(r) + "\": \"" + PickedOption(l, r).key + "\"";
    }
    if (other) out += ", \"other\": " + LookJson(*other);
    return out + " }";
}
// The option of `r` with `key` in the lists of `body`, or -1.
inline int OptionIndexFor(const std::string& body, Row r, const std::string& key) {
    const Options o = OptionsForBody(body, r);
    for (int i = 0; i < o.count; ++i) {
        if (key == o.list[i].key) return i;
    }
    return -1;
}
// A look from its object; an unknown option is the game's own (counted in `skipped`). Its keys
// are read against the lists of its own body ("body"; the hero's when it has none).
inline Look LookOf(const json::Value& v, int* skipped) {
    Look l;
    if (!v.IsObject()) {
        ++*skipped;
        return l;
    }
    const json::Value& body = v["body"];
    if (body.IsString()) l.body = heroine::BodyKey(heroine::BodyOf(body.text));
    const json::Value& want = v["want"];
    if (want.IsString() && (want.text == "hero" || want.text == "heroine")) l.want = want.text;
    // The class (Classes.h): an id this build does not know is left out (counted in `skipped`).
    const json::Value& cls = v["class"];
    if (cls.IsString()) {
        classes::Class c = classes::Class::None;
        if (classes::OfId(cls.text, &c)) {
            l.cls = c == classes::Class::None ? std::string() : cls.text;
        } else {
            ++*skipped;
        }
    }
    const bool her = HerBody(l.body);
    for (int i = 0; i < kRows; ++i) {
        const Row r = static_cast<Row>(i);
        const json::Value& x = v[RowKey(r)];
        if (!x.IsString()) continue;
        int at = OptionIndexFor(l.body, r, x.text);
        // v0.4.0's Ronin look on her was a hat alone and is no look now (HeroineLooks.h): the Kannagi, whose
        // look it was, wears its class's own; any other keeps the armour worn.
        if (her && at < 0 && r == Row::Look && x.text == "ronin" && l.cls == classes::IdOf(classes::Class::Kannagi)) {
            at = OptionIndexFor(l.body, r, classes::InfoOf(classes::Class::Kannagi).lookHer);
        }
        if (her && at < 0 && x.text == "game") at = 0;  // a row she has no list for, written as the game's
        // A band chosen in the Helmet row before 2026-12-18: now the Band row's, with the helmet
        // hidden (as that choice hid every other head piece), unless the save has a band of its own.
        if (!her && at < 0 && r == Row::Helmet && OptionIndex(Row::Band, x.text) > 1) {
            if (!v[RowKey(Row::Band)].IsString()) l.pick[static_cast<int>(Row::Band)] = OptionIndex(Row::Band, x.text);
            at = OptionIndex(Row::Helmet, "hidden");
        }
        if (at < 0) {
            ++*skipped;
            continue;
        }
        l.pick[i] = at;
    }
    return l;
}
// A look's "other", the other body's; one of the same body (a file edited by hand) is left out.
inline bool OtherOf(const json::Value& v, const Look& look, Look* other, int* skipped) {
    if (!v.IsObject() || !v["other"].IsObject()) return false;
    const Look l = LookOf(v["other"], skipped);
    if (HerBody(l.body) == HerBody(look.body)) {
        ++*skipped;
        return false;
    }
    *other = l;
    return true;
}
}  // namespace detail

inline std::string ToJson(const Saved& s) {
    std::string out = "{ \"version\": " + std::to_string(kVersion) + ",\n  \"current\": " +
                      detail::LookJson(s.current, s.hasOther ? &s.other : nullptr) + ",\n  \"slots\": {";
    for (size_t i = 0; i < s.slots.size(); ++i) {
        out += std::string(i ? ",\n" : "\n") + "    \"" + detail::Escape(s.slots[i].slot) + "\": " +
               detail::LookJson(s.slots[i].look, s.slots[i].hasOther ? &s.slots[i].other : nullptr);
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
    s->hasOther = detail::OtherOf(root["current"], s->current, &s->other, &bad);
    for (const auto& [slot, v] : root["slots"].members) {
        if (slot.empty() || s->slots.size() >= kMostSlots) continue;
        SlotLook sl;
        sl.slot = slot;
        sl.look = detail::LookOf(v, &bad);
        sl.hasOther = detail::OtherOf(v, sl.look, &sl.other, &bad);
        s->slots.push_back(sl);
    }
    if (skipped) *skipped = bad;
    return true;
}

// The game saved `slot`: it keeps the look now. True when the file must be written again.
inline bool SlotWritten(Saved* s, const std::string& slot) {
    if (slot.empty()) return false;
    for (size_t i = 0; i < s->slots.size(); ++i) {
        if (s->slots[i].slot != slot) continue;
        if (SameAs(*s, s->slots[i]) && i + 1 == s->slots.size()) return false;
        s->slots.erase(s->slots.begin() + static_cast<std::ptrdiff_t>(i));  // to the back: the newest
        break;
    }
    s->slots.push_back({slot, s->current, s->other, s->hasOther});
    while (s->slots.size() > kMostSlots) s->slots.erase(s->slots.begin());
    return true;
}

// The body was just chosen: the running game's own record (auto.sav, what a death loads) chooses it too.
// Without this a death between the click and the next autosave brought the old choice back with the
// old record, and the click was silently undone. The other slots keep their own choice.
inline void KeepChoice(Saved* s) {
    for (SlotLook& sl : s->slots) {
        if (sl.slot == "auto.sav") sl.look.want = s->current.want;
    }
}

// The game read `slot`: its look, when it has a record, is the look now. True when it changed.
inline bool SlotRead(Saved* s, const std::string& slot, bool* found = nullptr) {
    if (found) *found = false;
    for (const SlotLook& sl : s->slots) {
        if (sl.slot != slot) continue;
        if (found) *found = true;
        if (SameAs(*s, sl)) return false;
        s->current = sl.look;
        s->other = sl.other;
        s->hasOther = sl.hasOther;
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
    if (name == "hero_head" || name == kHeroineFace || has("eyebrow")) return HideAs::Face;  // the heroine's too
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
    return "NOT Jin's 655: the VR body runs on it only through the role map (the rigmap lines)";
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

// Her lists, her plan and the body change (declared above; they need this file's types).
#include "game/HeroineLooks.h"
