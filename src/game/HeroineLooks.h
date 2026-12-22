#pragma once

// Her looks: the samurai creator's options when the body is the Legends heroine's model
// (docs/FEMALE-SAMURAI.md section 2 and stage 4; the owner, 2026-12-18: "Approved let's get it
// done"). Pure data and the plan of her groups, no game, Windows or OpenXR code; tested by
// heroine_data_selftest. Wired (2026-12-18, docs/FEMALE-SAMURAI.md 7.5): SamuraiCreator.h reads
// her lists and her plan whenever the look's body is hers (Look::body "heroine"), and
// SamuraiCreatorGame.cpp moves the look to the worn model's body (ChangeBody below).
//
// Her model (heroine.xpps) has 190 group rows against his 958; she shares only 24 with him (the
// masks). So when the body is hers the creator's rows swap their option lists for these:
//   Hair    her 10 hairs, numbered (Hair 1..10)
//   Brows   (the Beard row's place: she has no beard) her 6 brow sets, numbered (Brows 1..6): the
//           groups are named after face-scan actors, real people, so no player text uses them
//   Look    her Legends outfits: Hunter (and its moss and raid themes), Samurai (and Ash, Blood,
//           Ink), Guardian; the crossover costume (another franchise's) never offered
//   Mask    the 24 shared masks, 3 of her own (25 options: her own Clan 3 and Elite replace his)
//   Helmet  her 3 helmets, the Ronin's hat, the Hunter's hats, headbands, a blindfold
//   Sounds  as his (HeroineVoice.h: the Hunter's voice by default)
// The face is one (jpf_01_head): no row.
//
// Option 0 of every row is the game's own (nothing of the mod's), as in SamuraiCreator.h; the
// keys are hers (a save's pick is read by key against the list of the body it was saved with).
//
// What is data and what is a guess: every group name, its part count and its hash are read from
// the player's own heroine.xpps (tools/heroine_rig_report.py prints every count and hash): 95
// named groups (97 rows: two shoulder pieces have two rows each) and 93 rows with no name found
// (kUnnamed). Which groups make each look, and which arms and hands go under it, is a GUESS from
// the names until the swap's group log shows what the game puts on her (stage 2); creator.txt
// `set <row> <key> <groups>` tries other sets without a build, and a word `#<16 hex digits>`
// there (or in a look below) names a group by its hash.

#include <cstdint>
#include <string>
#include <string_view>
#include <vector>

#include "game/HeroineView.h"
#include "game/HeroineVoice.h"
#include "game/SamuraiCreator.h"

namespace tsv::heroine {

// --- Her model's groups ---------------------------------------------------------------------

// What a group of her model is to the creator. Face, brows and hair, masks and head pieces are
// her head (HeroineView.h kHeadPieces); Outfit the looks'; Arms her arm and hand pieces (each
// costume has its own: a look shows its own and hides the others); Prop her carried gear (the
// creator never touches it); Crossover another franchise's costume pieces (never offered, hidden
// under a chosen look or helmet).
enum class Kind : uint8_t { Face, Brow, Hair, Mask, Head, Outfit, Arms, Prop, Crossover };

inline const char* KindName(Kind k) {
    switch (k) {
        case Kind::Face: return "face";
        case Kind::Brow: return "brows";
        case Kind::Hair: return "hair";
        case Kind::Mask: return "mask";
        case Kind::Head: return "head piece";
        case Kind::Outfit: return "outfit";
        case Kind::Arms: return "arms";
        case Kind::Prop: return "prop";
        case Kind::Crossover: return "crossover";
    }
    return "?";
}

struct Group {
    const char* name;  // the group is "<name>_grp"
    Kind kind;
    uint64_t hash;     // GroupHash(name), as read in the package's index (the selftest checks it)
    uint16_t parts;    // its parts in the package (five levels of detail: mostly by 5 or 6)
    uint8_t rows;      // rows of the index with this name (2: a piece listed twice)
};

// Every named group of her model, in the index's order (by "<name>_grp"). Named from the 2370
// mesh names (85; with `heroine_`, `heroine_hero_`, `hero_` tried off each), the gear catalogue
// (reiko_quiver), and a search of the remaining hashes with the words of the mesh names
// (2026-12-18: masako_costume and its two shoulder pieces, masako_weapons, reiko_body_arms,
// reiko_body_hands, reiko_costume_lower_body, reiko_costume_upper_body, reiko_weapons).
inline constexpr Group kGroups[] = {
    {"hero_digital_deluxe_mask", Kind::Mask, 0x94D657B06CA15B98ULL, 18, 1},
    {"hero_ghost_armor_rank3_mask", Kind::Mask, 0x934464678EBACC83ULL, 12, 1},
    {"hero_kamakura_armor_mask", Kind::Mask, 0xF1D4936D1ED886ADULL, 12, 1},
    {"hero_mask_half_big_mustache", Kind::Mask, 0xA9DCD2CECC145AB9ULL, 18, 1},
    {"hero_mask_half_broken", Kind::Mask, 0x81B70CD9D9BB9917ULL, 12, 1},
    {"hero_mask_half_cloth", Kind::Mask, 0x132B1142DE8372A8ULL, 18, 1},
    {"hero_mask_half_fox", Kind::Mask, 0xD7122F5255BC3FCFULL, 12, 1},
    {"hero_mask_half_menpo_beard", Kind::Mask, 0x624CF39DF6F245FEULL, 18, 1},
    {"hero_mask_half_menpo", Kind::Mask, 0x14A91AEE4BFCE2D1ULL, 12, 1},
    {"hero_mask_half_menpo_mustache", Kind::Mask, 0x9A878926D73C0AB2ULL, 6, 1},
    {"hero_mask_half_monkey", Kind::Mask, 0x28385056BD889B79ULL, 15, 1},
    {"hero_mask_half_nosy", Kind::Mask, 0xDA2FB784FD3BCB23ULL, 12, 1},
    {"hero_mask_half_oldman", Kind::Mask, 0x461C337A4E28CD41ULL, 12, 1},
    {"hero_mask_half_skull", Kind::Mask, 0x15923DDB85484CBDULL, 12, 1},
    {"hero_mask_half_twistedrope", Kind::Mask, 0x6E8BC351BAC5F064ULL, 12, 1},
    {"hero_mask_half_white_mustache", Kind::Mask, 0xA93C4FB67B264A98ULL, 12, 1},  // hers only
    {"hero_mask_half_wolf", Kind::Mask, 0xDA33250AC45CE4E2ULL, 12, 1},
    {"hero_mask_tengu_crow", Kind::Mask, 0xA1E49D87E9F494E1ULL, 12, 1},
    {"hero_sakai_armor_rank3_mask", Kind::Mask, 0xA7280E111B2D545BULL, 6, 1},
    {"hero_samurai_elite_mask", Kind::Mask, 0xA9DEFC13FE3E5998ULL, 6, 1},
    {"heroine_archer_hat_hair", Kind::Hair, 0x92A3F28204CE24B9ULL, 6, 1},  // the hair under a hat
    {"heroine_archer_hat_rank2_3", Kind::Head, 0xDCEB1C51048C04F9ULL, 6, 1},
    {"heroine_archer_hat_rank2_strap_end", Kind::Head, 0x175D1B2DF822C6BEULL, 5, 1},
    {"heroine_archer_hat_rank2_straps", Kind::Head, 0x46DCEC45B6819B57ULL, 6, 1},
    {"heroine_archer_hat_rank3", Kind::Head, 0xDC2F674BD895F734ULL, 6, 1},
    {"heroine_archer_hat_rank3_strap_06", Kind::Head, 0xC26572F2A00F82A6ULL, 6, 1},
    {"heroine_archer_hat_rank3_straps", Kind::Head, 0x14F2E28D0E139954ULL, 6, 1},
    {"heroine_ghost_headband_dynamics", Kind::Head, 0xCEBE7186CB000BFBULL, 6, 1},
    {"heroine_ghost_headband", Kind::Head, 0xDCFF1A6008574884ULL, 17, 1},
    {"heroine_legends_ash", Kind::Outfit, 0x663A114BA3413046ULL, 12, 1},
    {"heroine_legends_blood", Kind::Outfit, 0x7FFF03D988D00D3AULL, 6, 1},
    {"heroine_legends_ink", Kind::Outfit, 0x663A18F8B5DC2BF8ULL, 24, 1},
    // Despite its name a HAT, not an outfit (read from the install, 2026-12-18: its two pieces sit
    // 150..187 cm up, a 58 cm wide straw hat and a hood; nothing of it below her neck). As a Look
    // it dressed her in the hat alone, her body unseen (the owner: "one armor look for the women
    // doesnt work"): it is a Helmet option now.
    {"heroine_ronin_armor_rank_2", Kind::Head, 0xF15FBAA6CBF70063ULL, 12, 1},
    {"heroine_sakai_armor_rank3_mask", Kind::Mask, 0xC70A60F8E7C14B5FULL, 6, 1},
    {"heroine_sakai_rank1_helmet_dynamics", Kind::Head, 0x385EEBB372CC7A4BULL, 6, 1},
    {"heroine_sakai_rank1_helmet", Kind::Head, 0x7C16FC7D67DE0294ULL, 12, 1},
    {"heroine_samurai_elite_mask", Kind::Mask, 0x98CF9673A3D0ACDCULL, 6, 1},
    {"heroine_samurai_helmet_rank_5_legends", Kind::Head, 0xF80A0B076F5DBC11ULL, 24, 1},
    {"heroine_shimura_rank3_helmet_dynamics", Kind::Head, 0xB326ED2D6CBD1771ULL, 18, 1},
    {"heroine_shimura_rank3_helmet", Kind::Head, 0x1E505BACE100B982ULL, 18, 1},
    {"jpf_01_hair_02", Kind::Hair, 0x0E7B2923F6093330ULL, 18, 1},
    {"jpf_01_hair_03", Kind::Hair, 0x0E7B2923FC3D0921ULL, 12, 1},
    {"jpf_01_hair_04", Kind::Hair, 0x0E7B29240270DF12ULL, 12, 1},
    {"jpf_01_hair_05", Kind::Hair, 0x0E7B292408A4B503ULL, 13, 1},
    {"jpf_01_hair", Kind::Hair, 0x4006FC1177CA6913ULL, 18, 1},
    {"jpf_01_head", Kind::Face, 0x4006FFDA2B79B661ULL, 55, 1},
    {"jpf_02_hair", Kind::Hair, 0x4F3489077637DDD8ULL, 25, 1},
    {"jpf_body_arms_l", Kind::Arms, 0xE782A0052D4BA3CEULL, 1, 1},
    {"jpf_body_arms_r", Kind::Arms, 0xE782A0055282A774ULL, 1, 1},
    {"jpf_eyebrow_chenlynn", Kind::Brow, 0x0EF2D5667BC51812ULL, 6, 1},
    {"jpf_eyebrow_chungcharlet", Kind::Brow, 0x79DB04968CA6F5B3ULL, 6, 1},
    {"jpf_eyebrow_kawamurachihiro", Kind::Brow, 0x9B4436C7987D0C56ULL, 6, 1},
    {"jpf_eyebrow_linchristine", Kind::Brow, 0x5176DDBC5F99DA0BULL, 6, 1},
    {"jpf_eyebrow_misawayoko", Kind::Brow, 0x644F64EA8C5FE833ULL, 6, 1},
    {"jpf_eyebrow_takahashialpha", Kind::Brow, 0x901EF9DE1C893BEBULL, 6, 1},
    {"jpf_hair_tomoe", Kind::Hair, 0x9FD2FC884973BEFAULL, 12, 1},
    {"jpf_hunter_aloy_blindfold_ear", Kind::Crossover, 0xFDC19A3A47D0B74DULL, 1, 1},
    {"jpf_hunter_aloy_blindfold", Kind::Crossover, 0xED1A18353D8B35C6ULL, 2, 1},
    {"jpf_hunter_blindfold", Kind::Head, 0x1A1CB86088EC25D6ULL, 6, 1},
    {"jpf_hunter_hair", Kind::Hair, 0xB7800852692FD3C8ULL, 18, 1},
    {"jpf_hunter_headband_01", Kind::Head, 0x1A49D1B83615AC2FULL, 6, 1},
    {"jpf_hunter_headband_02", Kind::Head, 0x1A49D1B83C498220ULL, 6, 1},
    {"jpf_hunter_headband_03", Kind::Head, 0x1A49D1B8427D5811ULL, 6, 1},
    {"jpf_hunter_headband_04", Kind::Head, 0x1A49D1B848B12E02ULL, 8, 1},
    {"jpf_ikeda_hair", Kind::Hair, 0xC8DB53AA2B85E054ULL, 11, 1},
    {"masako_body_arms_elbow", Kind::Arms, 0xB68979D2646794CFULL, 6, 1},
    {"masako_body_hands_gloved", Kind::Arms, 0xD777EB3EC84FA912ULL, 6, 1},
    // The Samurai costume: 85 parts, the two shoulder pieces among them (each also a group of one
    // part, listed twice in the index, the second row with none): very likely what hangs from
    // her chest's two shoulder helpers (566, 657), so the game can hide them on their own.
    // The twin rows (read from the install, 2026-12-18): the costume's parts are 736..820; the
    // left piece is part 736, the right 737 (1294 triangles each, mirrored). The game's FindGroup
    // (+0x58D4E0, a binary search of the sorted index, as GroupOf) lands on the LEFT piece's
    // empty row and on the right piece's full one, so AddGroup / RemoveGroup by the left name do
    // nothing; the left piece shows with the costume (AddGroup shows the record's whole part
    // range). Not a missing piece: "0 part(s)" in the pieces line was that empty row (the line
    // now reads the twin with the parts).
    {"masako_costume", Kind::Outfit, 0xDAEC3700E80B0157ULL, 85, 1},
    {"masako_l_shoulder_armor", Kind::Outfit, 0x6DA61D3F890BEA18ULL, 1, 2},
    {"masako_r_shoulder_armor", Kind::Outfit, 0x74CEE94CD32CB646ULL, 1, 2},
    {"masako_weapons", Kind::Prop, 0x03DAF52DC22032A0ULL, 34, 1},
    {"oni_mask_01", Kind::Mask, 0x41D9DAF7CE71ADF9ULL, 6, 1},
    {"oni_mask_02", Kind::Mask, 0x41D9DAF7D4A583EAULL, 6, 1},
    {"oni_mask_03", Kind::Mask, 0x41D9DAF7DAD959DBULL, 6, 1},
    {"oni_mask_04", Kind::Mask, 0x41D9DAF7E10D2FCCULL, 6, 1},
    {"oni_mask_05", Kind::Mask, 0x41D9DAF7E74105BDULL, 6, 1},
    {"ped_female_body_arms_r", Kind::Arms, 0xEDBA86A68BA1D72AULL, 6, 1},
    {"ped_female_body_hands_l", Kind::Arms, 0xB37DE3BD0CAA1ACBULL, 6, 1},
    {"ped_female_body_hands_r", Kind::Arms, 0xB37DE3BD31E11E71ULL, 6, 1},
    {"reiko_body_arms", Kind::Arms, 0xD3CBE94C836873D9ULL, 6, 1},
    {"reiko_body_hands", Kind::Arms, 0x9079DE024CA92908ULL, 6, 1},
    {"reiko_body_upper_arms", Kind::Arms, 0x535D9203518940F8ULL, 1, 1},
    {"reiko_costume_lower_body", Kind::Outfit, 0x38F423EF65F8D086ULL, 24, 1},
    {"reiko_costume_upper_body", Kind::Outfit, 0x373C3975C9949D89ULL, 64, 1},
    {"reiko_hunter_aloy_costume_lower_body", Kind::Crossover, 0x2369DD96FB56AF9BULL, 5, 1},
    {"reiko_hunter_aloy_extra", Kind::Crossover, 0x5B39B0005E2306EEULL, 6, 1},
    {"reiko_hunter_overgrowth", Kind::Outfit, 0x7179528B912B1E89ULL, 33, 1},
    {"reiko_hunter_overgrowth_headband", Kind::Head, 0xF43D01467CCA30A7ULL, 12, 1},
    {"reiko_quiver", Kind::Prop, 0xCEEAF36E7934E305ULL, 84, 1},
    {"reiko_raid", Kind::Outfit, 0x00AC88CBE3640E41ULL, 12, 1},
    {"reiko_weapons", Kind::Prop, 0x9C76E5E2F492FA82ULL, 18, 1},
    {"reiko_weapons_legends", Kind::Prop, 0x5E260FDC0A4D82A7ULL, 12, 1},
    {"samurai_guardian_costume", Kind::Outfit, 0x6928CEAE7C88513BULL, 132, 1},
    {"samurai_guardian_kaede_hair", Kind::Hair, 0xE0E4A5FE1574F3D4ULL, 29, 1},
    {"samurai_guardian_kaede_hairband", Kind::Hair, 0xFB7CCEC2DBB9E3A1ULL, 6, 1},
};
inline constexpr int kGroupCount = static_cast<int>(sizeof(kGroups) / sizeof(kGroups[0]));

// The group index's size in her package (heroine.xpps +0x146470), and his (hero.xpps +0x13AD0).
inline constexpr int kIndexRows = 190;
inline constexpr int kHeroIndexRows = 958;

// The 93 rows with no name found, by hash, in the index's order. What the rows say about them:
//   - 5 at the start (names before "hero_digital_deluxe_mask_grp"): no parts, one child object
//     each (the record's object range: something attached, not a mesh of hers).
//   - 0xEDE61A457479B209: 12 parts, cloth-simulated, between reiko_costume_lower_body and
//     reiko_costume_upper_body by name: a piece of the Hunter costume (a sash or a skirt?)
//     [guess from its place]; the Hunter looks below show it by hash.
//   - 87 at the end (names after "samurai_guardian_kaede_hairband_grp"): EMPTY, no parts, no
//     objects: AddGroup on one shows nothing. Very likely names the gear data asks for that her
//     model answers with nothing [guess]; the stage-2 log tells if the game turns any on.
// A search of each hash with the mesh names' words, the exe's strings (117 663 identifiers)
// and "<prefix>_<word>_<word>" found none of them (2026-12-18).
struct Unnamed {
    uint64_t hash;
    uint16_t parts;
    uint8_t objects;
};
inline constexpr Unnamed kUnnamed[] = {
    {0x7DEA80AED9BE0A1DULL, 0, 1}, {0x4D978588F7393022ULL, 0, 1}, {0xF4090D3B7A78FE1FULL, 0, 1},
    {0x6EE9561F2EA18106ULL, 0, 1}, {0x7612222C78C24D34ULL, 0, 1}, {0xEDE61A457479B209ULL, 12, 0},
    {0x4F3AE0A77F3CED91ULL, 0, 0}, {0x3FE4FCCD820A4E68ULL, 0, 0}, {0x4227AEF2D12798BAULL, 0, 0},
    {0x000555F56D6335F6ULL, 0, 0}, {0xAB31DAB3895ECC4CULL, 0, 0}, {0xDAA9AC69467BECE1ULL, 0, 0},
    {0xFC6B9964CDC277E4ULL, 0, 0}, {0x0B16C9C29B25860FULL, 0, 0}, {0x9E68A829FB36D06EULL, 0, 0},
    {0x738E428FF9AF7493ULL, 0, 0}, {0x4F2CA778FAF009B6ULL, 0, 0}, {0x7AA4813528CEBF88ULL, 0, 0},
    {0x0ECB19617EECF89EULL, 0, 0}, {0xB913ADBD7FBA430AULL, 0, 0}, {0xD21053A2F7ABDE8DULL, 0, 0},
    {0x6DFE4AA0AAD4D891ULL, 0, 0}, {0xCCC61FD0DD451B83ULL, 0, 0}, {0x2AC3F267785216BEULL, 0, 0},
    {0xC25FF12EA2B2B7A0ULL, 0, 0}, {0x0E64591DD6246391ULL, 0, 0}, {0x137BC01B45E3A7F6ULL, 0, 0},
    {0x6CAC9DE017DE3936ULL, 0, 0}, {0xF7855542D18F99CFULL, 0, 0}, {0x688846889C03878CULL, 0, 0},
    {0x00BE360372675C9DULL, 0, 0}, {0xA62912F381A95357ULL, 0, 0}, {0xB661B168512B9F3DULL, 0, 0},
    {0xA3EFF9735A2E85C0ULL, 0, 0}, {0x6C3CDFBCCA132F2DULL, 0, 0}, {0xEC37937126B06F77ULL, 0, 0},
    {0x044FE939B5A3073BULL, 0, 0}, {0x2920D32078CAC771ULL, 0, 0}, {0x4B0DF6B13F3FB9C8ULL, 0, 0},
    {0x7F2D472C41319DB4ULL, 0, 0}, {0x6E53D3E7748BA950ULL, 0, 0}, {0xD5DD59E971DF9D7DULL, 0, 0},
    {0xAE0609BD796D46E5ULL, 0, 0}, {0x7359E194176EFEAEULL, 0, 0}, {0xD4B990C26F17CF8EULL, 0, 0},
    {0x50A55B636BD03AA3ULL, 0, 0}, {0x827F666AE58EB589ULL, 0, 0}, {0x8BA2073B5E008BFEULL, 0, 0},
    {0x94C4A80BD6726273ULL, 0, 0}, {0x9DE748DC4EE438E8ULL, 0, 0}, {0x11D1FEF5774F0938ULL, 0, 0},
    {0xD009EDD07A72DE3EULL, 0, 0}, {0xE72A5A8B085428D1ULL, 0, 0}, {0xA9601C97A3163F73ULL, 0, 0},
    {0xFD4FA56114DFC058ULL, 0, 0}, {0x568DC118904807C7ULL, 0, 0}, {0x85D75B4502B95810ULL, 0, 0},
    {0x811F4CBEEC945CD8ULL, 0, 0}, {0x6CC66B40CBA92970ULL, 0, 0}, {0x354603CD4EE5CFFBULL, 0, 0},
    {0xD254CAD6C8D4A747ULL, 0, 0}, {0x5BEA5D9833C52A81ULL, 0, 0}, {0x6F8432ED5C8E5DC4ULL, 0, 0},
    {0x78A6D3BDD5003439ULL, 0, 0}, {0x81C9748E4D720AAEULL, 0, 0}, {0x8AEC155EC5E3E123ULL, 0, 0},
    {0xB050CD41FD48423DULL, 0, 0}, {0x75828ADEEB1EE0E4ULL, 0, 0}, {0xB3A2C697106BD473ULL, 0, 0},
    {0x4D4AA3BC6AF7058CULL, 0, 0}, {0xB2BA47DB41B006B9ULL, 0, 0}, {0x7655792C7B2D4636ULL, 0, 0},
    {0x7F7819FCF39F1CABULL, 0, 0}, {0x889ABACD6C10F320ULL, 0, 0}, {0x91BD5B9DE482C995ULL, 0, 0},
    {0x9ADFFC6E5CF4A00AULL, 0, 0}, {0x835C52A30BC42CEBULL, 0, 0}, {0x83AE101F9F522BD0ULL, 0, 0},
    {0xBA7DD50271FD328EULL, 0, 0}, {0xA678A7220F1D0B96ULL, 0, 0}, {0xD29354840704C4C1ULL, 0, 0},
    {0x8165961FEDDBC0B7ULL, 0, 0}, {0x55F1A7EA7BFFA686ULL, 0, 0}, {0x186BE24B71ECE006ULL, 0, 0},
    {0xE1B0D29128322506ULL, 0, 0}, {0x773BE0970896AE1CULL, 0, 0}, {0x2077CA19D58A8872ULL, 0, 0},
    {0xF2944280DBF9FD9EULL, 0, 0}, {0x7EE3DEA26DD03FA3ULL, 0, 0}, {0xD3CAE41259CCC81CULL, 0, 0},
    {0x0F94B76BB3ACD000ULL, 0, 0}, {0x4698A779A49843BDULL, 0, 0}, {0xE5D09D35F496B07EULL, 0, 0},
};
inline constexpr int kUnnamedCount = static_cast<int>(sizeof(kUnnamed) / sizeof(kUnnamed[0]));
inline constexpr uint64_t kHunterPieceHash = 0xEDE61A457479B209ULL;  // the unnamed Hunter piece

// The 24 groups she shares with his model (both indexes), all masks; every other row of the
// creator (his hairs, beard, looks, helmets) names groups she does not have.
inline constexpr const char* kShared[] = {
    "hero_digital_deluxe_mask", "hero_ghost_armor_rank3_mask", "hero_kamakura_armor_mask",
    "hero_mask_half_big_mustache", "hero_mask_half_broken", "hero_mask_half_cloth", "hero_mask_half_fox",
    "hero_mask_half_menpo", "hero_mask_half_menpo_beard", "hero_mask_half_menpo_mustache",
    "hero_mask_half_monkey", "hero_mask_half_nosy", "hero_mask_half_oldman", "hero_mask_half_skull",
    "hero_mask_half_twistedrope", "hero_mask_half_wolf", "hero_mask_tengu_crow", "hero_sakai_armor_rank3_mask",
    "hero_samurai_elite_mask", "oni_mask_01", "oni_mask_02", "oni_mask_03", "oni_mask_04", "oni_mask_05",
};
inline constexpr int kSharedCount = static_cast<int>(sizeof(kShared) / sizeof(kShared[0]));

inline const Group* GroupOf(uint64_t hash) {
    for (const Group& g : kGroups) {
        if (g.hash == hash) return &g;
    }
    return nullptr;
}
inline const Group* GroupNamed(std::string_view name) {
    for (const Group& g : kGroups) {
        if (name == g.name) return &g;
    }
    return nullptr;
}

// --- Her rows' options (creator::Option: key, label, the groups it shows) -----------------------

using creator::Option;
using creator::Options;
using creator::Row;

// Hair: her 10, numbered (the owner's brief: "Hair 1-10"). The guardian's hair comes with its
// band.
inline constexpr Option kHairs[] = {
    {"game", "game's", ""},
    {"hair_1", "Hair 1", "jpf_01_hair"},
    {"hair_2", "Hair 2", "jpf_01_hair_02"},
    {"hair_3", "Hair 3", "jpf_01_hair_03"},
    {"hair_4", "Hair 4", "jpf_01_hair_04"},
    {"hair_5", "Hair 5", "jpf_01_hair_05"},
    {"hair_6", "Hair 6", "jpf_02_hair"},
    {"hair_7", "Hair 7", "jpf_hair_tomoe"},
    {"hair_8", "Hair 8", "jpf_ikeda_hair"},
    {"hair_9", "Hair 9", "jpf_hunter_hair"},
    {"hair_10", "Hair 10", "samurai_guardian_kaede_hair samurai_guardian_kaede_hairband"},
};

// Brows (in the Beard row's place): numbered, never the actors' names.
inline constexpr Option kBrows[] = {
    {"game", "game's", ""},
    {"brows_1", "Brows 1", "jpf_eyebrow_chenlynn"},
    {"brows_2", "Brows 2", "jpf_eyebrow_chungcharlet"},
    {"brows_3", "Brows 3", "jpf_eyebrow_kawamurachihiro"},
    {"brows_4", "Brows 4", "jpf_eyebrow_linchristine"},
    {"brows_5", "Brows 5", "jpf_eyebrow_misawayoko"},
    {"brows_6", "Brows 6", "jpf_eyebrow_takahashialpha"},
};

// Look: her Legends outfits. Each shows its costume and the arm and hand pieces it is made for
// (a look hides every outfit, arm and crossover piece first). ALL GUESSES from the names:
//   - Hunter: reiko_costume_upper_body (64 parts) + _lower_body (24) + the unnamed simulated piece
//     between them by name, with reiko_body_arms, _hands, _upper_arms. The moss and raid themes
//     (33 and 12 parts) on top of it, as his Legends themes are add-ons over a whole set.
//   - Samurai: masako_costume (85 parts, its shoulder pieces inside: named too, so the outfit
//     sweep's hide never leaves them off) with masako_body_arms_elbow and _hands_gloved; Ash,
//     Blood, Ink (12, 6, 24 parts) on top of it.
//   - Guardian (132): no arm pieces of its own name; the plain ones (jpf_body_arms_l/_r,
//     ped_female_body_hands_l/_r).
//   - No Ronin look: her only Ronin piece, heroine_ronin_armor_rank_2, is a hat (the Helmet row's
//     Ronin hat 2). She has no body of her own under a look (no torso or leg group), so a look must
//     show a whole outfit (kWholeOutfits); heroine_data_selftest checks every one does, and its
//     --install check measures each look's pieces on the player's own install.
// Read from the install (heroine_data_selftest --install, 2026-12-18), rest pose, cm up: the
// Samurai costume 1..160, the Hunter costume 1..158, the Guardian costume 1..162; the Ash, Blood
// and Ink pieces 116..170 and 10 to 18 cm off the costume (add-ons over it: pieces on the
// chest, shoulders and back); the raid piece 10..162, mostly within 1 cm of the Hunter costume
// (a layer over it [guess: a weathered skin, drawn over the costume]); the moss 4..157.
#define TSV_HER_HUNTER                                                                               \
    "reiko_costume_upper_body reiko_costume_lower_body #EDE61A457479B209 reiko_body_arms reiko_body_hands " \
    "reiko_body_upper_arms"
#define TSV_HER_SAMURAI \
    "masako_costume masako_l_shoulder_armor masako_r_shoulder_armor masako_body_arms_elbow masako_body_hands_gloved"
#define TSV_HER_PLAIN_ARMS "jpf_body_arms_l jpf_body_arms_r ped_female_body_hands_l ped_female_body_hands_r"
inline constexpr Option kLooks[] = {
    {"own", "game's", ""},
    {"hunter", "Hunter", TSV_HER_HUNTER},
    {"hunter_moss", "Hunter moss", TSV_HER_HUNTER " reiko_hunter_overgrowth"},
    {"hunter_raid", "Hunter raid", TSV_HER_HUNTER " reiko_raid"},
    {"samurai", "Samurai", TSV_HER_SAMURAI},
    {"samurai_ash", "Samurai Ash", TSV_HER_SAMURAI " heroine_legends_ash"},
    {"samurai_blood", "Samurai Blood", TSV_HER_SAMURAI " heroine_legends_blood"},
    {"samurai_ink", "Samurai Ink", TSV_HER_SAMURAI " heroine_legends_ink"},
    {"guardian", "Guardian", "samurai_guardian_costume " TSV_HER_PLAIN_ARMS},
};
#undef TSV_HER_HUNTER
#undef TSV_HER_SAMURAI
#undef TSV_HER_PLAIN_ARMS

// The groups that dress her whole body (feet to shoulders, read from the install as above): every
// look shows at least one of them, as she has no body under them.
inline constexpr const char* kWholeOutfits[] = {"masako_costume", "reiko_costume_upper_body",
                                                "reiko_costume_lower_body", "samurai_guardian_costume"};

// Mask: the creator's keys where his option is on her (a mask kept across a body change), her
// own Clan 3 and Elite in place of his (her face's [guess from the names]), the beard-like half
// masks (on her model too: she has no Beard row, so they are masks here) and her white moustache.
inline constexpr Option kMasks[] = {
    {"game", "game's", ""},
    {"none", "none", ""},
    {"crow", "Crow", "hero_mask_tengu_crow"},
    {"fox_half", "Fox half", "hero_mask_half_fox"},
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
    {"sakai_3", "Clan 3", "heroine_sakai_armor_rank3_mask"},
    {"elite", "Elite", "heroine_samurai_elite_mask"},
    {"kamakura", "Kamakura", "hero_kamakura_armor_mask"},
    {"menpo_beard", "Menpo beard", "hero_mask_half_menpo_beard"},
    {"moustache", "Moustache", "hero_mask_half_menpo_mustache"},
    {"handlebar", "Handlebar", "hero_mask_half_big_mustache"},
    {"white_moustache", "White moustache", "hero_mask_half_white_mustache"},
    {"oni_1", "Oni 1", "oni_mask_01"},
    {"oni_2", "Oni 2", "oni_mask_02"},
    {"oni_3", "Oni 3", "oni_mask_03"},
    {"oni_4", "Oni 4", "oni_mask_04"},
    {"oni_5", "Oni 5", "oni_mask_05"},
};

// Helmet: option 1 hides every head piece. The Sakai clan's helmet is "Clan" as on him. The
// Hunter's hats: rank 2 and 3 share `rank2_3` (a guess from the names, as his ranks) and show the
// hair made for under the hat. The Ronin's hat (rank 2, as his `ronin_hat_2`): the hat and hood once
// offered as a look.
inline constexpr Option kHelmets[] = {
    {"game", "game's", ""},
    {"hidden", "hidden", ""},
    {"clan", "Clan", "heroine_sakai_rank1_helmet heroine_sakai_rank1_helmet_dynamics"},
    {"shimura", "Shimura", "heroine_shimura_rank3_helmet heroine_shimura_rank3_helmet_dynamics"},
    {"legends", "Legends", "heroine_samurai_helmet_rank_5_legends"},
    {"ronin_hat_2", "Ronin hat 2", "heroine_ronin_armor_rank_2"},  // his key: kept across a body change
    {"hat_2", "Hunter hat 2",
     "heroine_archer_hat_rank2_3 heroine_archer_hat_rank2_straps heroine_archer_hat_rank2_strap_end "
     "heroine_archer_hat_hair"},
    {"hat_3", "Hunter hat 3",
     "heroine_archer_hat_rank2_3 heroine_archer_hat_rank3 heroine_archer_hat_rank3_straps "
     "heroine_archer_hat_rank3_strap_06 heroine_archer_hat_hair"},
    {"ghost_band", "Ghost band", "heroine_ghost_headband heroine_ghost_headband_dynamics"},
    {"band_1", "Band 1", "jpf_hunter_headband_01"},
    {"band_2", "Band 2", "jpf_hunter_headband_02"},
    {"band_3", "Band 3", "jpf_hunter_headband_03"},
    {"band_4", "Band 4", "jpf_hunter_headband_04"},
    {"moss_band", "Moss band", "reiko_hunter_overgrowth_headband"},
    {"blindfold", "Blindfold", "jpf_hunter_blindfold"},
};

// Her rows: the Beard row's place is her Brows; Sounds is the creator's own list (the voices do
// not depend on the model's groups; HeroineVoice.h picks its default).
inline Options HerOptions(Row r) {
    switch (r) {
        case Row::Hair: return {kHairs, static_cast<int>(sizeof(kHairs) / sizeof(kHairs[0]))};
        case Row::Beard: return {kBrows, static_cast<int>(sizeof(kBrows) / sizeof(kBrows[0]))};
        case Row::Look: return {kLooks, static_cast<int>(sizeof(kLooks) / sizeof(kLooks[0]))};
        case Row::Mask: return {kMasks, static_cast<int>(sizeof(kMasks) / sizeof(kMasks[0]))};
        case Row::Helmet: return {kHelmets, static_cast<int>(sizeof(kHelmets) / sizeof(kHelmets[0]))};
        case Row::Sounds: return creator::OptionsOf(Row::Sounds);
        default: return {nullptr, 0};
    }
}

// The rows as the page and the save name them with her body (the Beard row is her Brows).
inline const char* HerRowTitle(Row r) { return r == Row::Beard ? "Brows" : creator::RowTitle(r); }
inline const char* HerRowKey(Row r) { return r == Row::Beard ? "brows" : creator::RowKey(r); }

// The rows for a body: his lists or hers.
inline Options OptionsFor(Body body, Row r) {
    return body == Body::Heroine ? HerOptions(r) : creator::OptionsOf(r);
}

// The option of `r` with `key` on her lists, or 0 (the game's own) for a key she has not (a save
// of his body, read on hers).
inline int HerOptionIndex(Row r, std::string_view key) {
    const Options o = HerOptions(r);
    for (int i = 0; i < o.count; ++i) {
        if (key == o.list[i].key) return i;
    }
    return 0;
}

// --- The plan of her groups -----------------------------------------------------------------

namespace detail {
inline std::vector<std::string> Words(std::string_view s) {
    std::vector<std::string> out;
    size_t i = 0;
    while (i < s.size()) {
        while (i < s.size() && (s[i] == ' ' || s[i] == '\t')) ++i;
        size_t j = i;
        while (j < s.size() && s[j] != ' ' && s[j] != '\t') ++j;
        if (j > i) out.emplace_back(s.substr(i, j - i));
        i = j;
    }
    return out;
}

// A word of a look: a group's name, or `#` and 16 hex digits: a group by its hash (a group of
// hers with no name found). 0 for a malformed hash word.
inline uint64_t WordHash(const std::string& w) {
    if (w.empty() || w[0] != '#') return GroupHash(w.c_str());
    if (w.size() != 17) return 0;
    uint64_t h = 0;
    for (size_t i = 1; i < w.size(); ++i) {
        const char c = w[i];
        int v = -1;
        if (c >= '0' && c <= '9') v = c - '0';
        else if (c >= 'a' && c <= 'f') v = c - 'a' + 10;
        else if (c >= 'A' && c <= 'F') v = c - 'A' + 10;
        if (v < 0) return 0;
        h = (h << 4) | static_cast<uint64_t>(v);
    }
    return h;
}

inline void Put(std::vector<creator::GroupWant>* plan, const std::string& word, creator::Want want, Row row) {
    const uint64_t h = WordHash(word);
    if (!h) return;
    for (creator::GroupWant& g : *plan) {
        if (g.hash == h) {
            g.want = want;  // the later word wins: a look's shown group over the hidden ones
            g.row = row;
            return;
        }
    }
    creator::GroupWant g;
    g.mesh = word;
    g.hash = h;
    g.want = want;
    g.row = row;
    plan->push_back(g);
}
inline void PutAll(std::vector<creator::GroupWant>* plan, std::string_view words, creator::Want want, Row row) {
    for (const std::string& w : Words(words)) Put(plan, w, want, row);
}
inline void PutKind(std::vector<creator::GroupWant>* plan, Kind kind, creator::Want want, Row row) {
    for (const Group& g : kGroups) {
        if (g.kind == kind) Put(plan, g.name, want, row);
    }
}
}  // namespace detail

// creator.txt's `set <row> <key> <groups>...` lines for HER options (creator::ParseConfig keeps
// only keys of his lists, so hers are read here and appended to the Config's sets): the row by
// her key (hair, brows, look, mask, helmet; `beard` is taken for brows too), an option of hers
// that shows groups, the words lower-cased as the creator does ('#' and 16 hex digits: a group by
// its hash). '#' with a space after it, or at a line's start, starts a comment.
inline std::vector<creator::MeshSet> HerSets(std::string_view text) {
    std::vector<creator::MeshSet> out;
    size_t at = 0;
    while (at < text.size()) {
        size_t end = text.find('\n', at);
        if (end == std::string_view::npos) end = text.size();
        std::string line(text.substr(at, end - at));
        at = end + 1;
        for (char& ch : line) ch = (ch >= 'A' && ch <= 'Z') ? static_cast<char>(ch - 'A' + 'a') : ch == '\r' ? ' ' : ch;
        for (size_t i = 0; i < line.size(); ++i) {
            // A comment: '#' at the start of a word that is not a hash word.
            if (line[i] == '#' && (i == 0 || line[i - 1] == ' ' || line[i - 1] == '\t') &&
                detail::WordHash(line.substr(i, line.find_first_of(" \t", i) - i)) == 0) {
                line.resize(i);
                break;
            }
        }
        const std::vector<std::string> w = detail::Words(line);
        if (w.size() < 4 || w[0] != "set") continue;
        Row row = Row::Count;
        for (const Row r : {Row::Hair, Row::Beard, Row::Look, Row::Mask, Row::Helmet}) {
            if (w[1] == HerRowKey(r) || w[1] == creator::RowKey(r)) row = r;
        }
        if (row == Row::Count) continue;
        const Options o = HerOptions(row);
        int index = 0;
        for (int i = 1; i < o.count; ++i) {
            if (w[2] == o.list[i].key) index = i;
        }
        if (index <= 0 || o.list[index].meshes[0] == '\0') continue;
        creator::MeshSet s;
        s.row = row;
        s.key = w[2];
        s.her = true;  // her option's key: only her lists read it (his MeshesOf skips it)
        for (size_t i = 3; i < w.size(); ++i) s.meshes += (i > 3 ? " " : "") + w[i];
        out.push_back(s);
    }
    return out;
}

// The groups option `index` of `r` shows on her: creator.txt's `set` for it (the last wins; the
// row and key as on her page, HerSets), or its own.
inline std::string HerMeshesOf(Row r, int index, const creator::Config& c) {
    const Options o = HerOptions(r);
    if (index < 0 || index >= o.count) return std::string();
    std::string out = o.list[index].meshes;
    for (const creator::MeshSet& s : c.sets) {
        if (s.her && s.row == r && s.key == o.list[index].key) out = s.meshes;
    }
    return out;
}

// A word of a look (a group's name, or `#` and 16 hex digits) as its group's hash; 0 malformed.
inline uint64_t WordGroupHash(const std::string& word) { return detail::WordHash(word); }

// Every group of hers the look shows or hides, each once; empty for the game's own look. The
// same rules as creator::Plan: the hides first (a row's whole kind), then the chosen options'
// groups shown over them. The face and her props are never touched.
inline std::vector<creator::GroupWant> HerPlan(const creator::Look& l, const creator::Config& c) {
    using creator::Want;
    std::vector<creator::GroupWant> plan;
    if (!c.on) return plan;
    if (l.at(Row::Look) > 0) {
        detail::PutKind(&plan, Kind::Outfit, Want::Hide, Row::Look);
        detail::PutKind(&plan, Kind::Arms, Want::Hide, Row::Look);
        detail::PutKind(&plan, Kind::Crossover, Want::Hide, Row::Look);
        detail::Put(&plan, "#EDE61A457479B209", Want::Hide, Row::Look);
    }
    if (l.at(Row::Hair) > 0) detail::PutKind(&plan, Kind::Hair, Want::Hide, Row::Hair);
    if (l.at(Row::Beard) > 0) detail::PutKind(&plan, Kind::Brow, Want::Hide, Row::Beard);
    if (l.at(Row::Mask) > 0) detail::PutKind(&plan, Kind::Mask, Want::Hide, Row::Mask);
    if (l.at(Row::Helmet) > 0) {
        detail::PutKind(&plan, Kind::Head, Want::Hide, Row::Helmet);
        detail::Put(&plan, "jpf_hunter_aloy_blindfold", Want::Hide, Row::Helmet);
        detail::Put(&plan, "jpf_hunter_aloy_blindfold_ear", Want::Hide, Row::Helmet);
        detail::Put(&plan, "heroine_archer_hat_hair", Want::Hide, Row::Helmet);
    }
    for (const Row r : {Row::Look, Row::Hair, Row::Beard}) {
        if (l.at(r) > 0) detail::PutAll(&plan, HerMeshesOf(r, l.at(r), c), Want::Show, r);
    }
    if (l.at(Row::Helmet) > 1) detail::PutAll(&plan, HerMeshesOf(Row::Helmet, l.at(Row::Helmet), c), Want::Show, Row::Helmet);
    if (l.at(Row::Mask) > 1) detail::PutAll(&plan, HerMeshesOf(Row::Mask, l.at(Row::Mask), c), Want::Show, Row::Mask);
    return plan;
}

// --- The body change (docs/FEMALE-SAMURAI.md 7.4) ---------------------------------------------

namespace detail {
inline std::string FirstWord(const char* s) {
    std::string w;
    for (; *s == ' '; ++s) {
    }
    for (; *s && *s != ' '; ++s) w += *s;
    return w;
}
// A pick of the head row's retired heroine rows (SamuraiCreator.h Row::HerHair, Row::Brow) carried
// to her own row by the group it shows, when her row has nothing chosen.
inline void CarryRetired(const creator::Look& from, creator::Look* to, Row retired, Row hers) {
    const int p = from.at(retired);
    const Options old = creator::OptionsOf(retired);
    if (p <= 0 || p >= old.count || to->at(hers) != 0) return;
    const std::string group = FirstWord(old.list[p].meshes);
    const Options o = HerOptions(hers);
    for (int i = 1; i < o.count; ++i) {
        if (!group.empty() && FirstWord(o.list[i].meshes) == group) {
            to->pick[static_cast<int>(hers)] = i;
            return;
        }
    }
}
}  // namespace detail

// The look moved to the body `to` (the model worn): each row re-picked by its option's key in the
// other body's list (a key that body has not: the game's own, 0; a mask keeps its key, oni_3 stays
// oni_3), the Sounds row by HeroineVoice.h's rule (becoming hers with none: the Hunter's voice).
// False when the look is already on that body (nothing changed).
inline bool ChangeBody(creator::Look* l, Body to) {
    const Body from = BodyOf(l->body);
    if (from == to) return false;
    creator::Look out = *l;
    for (int i = 0; i < creator::kRows; ++i) {
        const Row r = static_cast<Row>(i);
        if (r == Row::Sounds) continue;
        const Options a = OptionsFor(from, r), b = OptionsFor(to, r);
        const int p = l->pick[i];
        const std::string_view key = a.count > 0 && p >= 0 && p < a.count ? a.list[p].key : "game";
        int at = 0;
        for (int k = 0; k < b.count; ++k) {
            if (key == b.list[k].key) {
                at = k;
                break;
            }
        }
        out.pick[i] = at;
    }
    if (to == Body::Heroine) {
        detail::CarryRetired(*l, &out, Row::HerHair, Row::Hair);
        detail::CarryRetired(*l, &out, Row::Brow, Row::Beard);
    }
    const int sounds = static_cast<int>(Row::Sounds);
    out.pick[sounds] = SoundsAfterBodyChange(from, to, l->pick[sounds]);
    out.body = BodyKey(to);
    *l = out;
    return true;
}

// The worn model became `to`: that body's own look comes back, voice included, and the one before is
// kept (creator::Saved::other). The body chosen and the class are the player's, the same on both.
// Never worn with this save: its look is made from the one before (ChangeBody), and its voice:
//   - hers: the Hunter's whatever the row was on (the owner, 2026-12-18: "if you pick woman body the
//     hunter voice is the default voice so it matches but players can change it if they want"); a pick
//     made on her after that is hers and stays;
//   - his: a save from before each body kept its own look has only hers, with the Hunter's voice it was
//     given: the class's voice, or none (what he starts with), never hers by accident.
// `classLook`: classes.txt lets a class set its look (a class picked on the other body meanwhile puts
// its look and voice on this one, unless the player had chosen another there). `known` (if given): the
// body had a look of its own. False: already that body (nothing changed).
inline bool MoveToBody(creator::Saved* s, Body to, bool classLook, bool* known = nullptr) {
    const Body from = BodyOf(s->current.body);
    if (known) *known = false;
    if (from == to) return false;
    const creator::Look before = s->current;
    creator::Look next = before;
    const int look = static_cast<int>(Row::Look), sounds = static_cast<int>(Row::Sounds);
    const classes::Class cls = creator::ClassOf(before);
    if (s->hasOther && BodyOf(s->other.body) == to) {
        if (known) *known = true;
        next = s->other;
        const classes::Class was = creator::ClassOf(next);
        if (classLook && cls != was && cls != classes::Class::None) {
            // What the class before it had set here (or nothing chosen) follows the class now.
            creator::Look old = next, now = next;
            creator::PickClass(&old, was, true);
            creator::PickClass(&now, cls, true);
            const bool lookFollows = next.pick[look] == 0 || (was != classes::Class::None && next.pick[look] == old.pick[look]);
            const bool voiceFollows =
                next.pick[sounds] == kSoundsNone || (was != classes::Class::None && next.pick[sounds] == old.pick[sounds]);
            if (lookFollows) next.pick[look] = now.pick[look];
            if (voiceFollows) next.pick[sounds] = now.pick[sounds];
        }
    } else {
        ChangeBody(&next, to);
        creator::KeepClassLook(before, &next, classLook);
        if (to == Body::Heroine) {
            next.pick[sounds] = kSoundsHunter;
        } else if (next.pick[sounds] == kSoundsHunter) {
            const int voice = creator::ClassOption(next, Row::Sounds, classes::InfoOf(cls).voice);
            next.pick[sounds] = voice > 0 ? voice : kSoundsNone;
        }
    }
    next.want = before.want;
    next.cls = before.cls;
    s->other = before;
    s->hasOther = true;
    s->current = next;
    return true;
}

}  // namespace tsv::heroine
