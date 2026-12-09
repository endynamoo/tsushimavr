#pragma once

// tutorials.txt (2026-12-09, bout 258; the owner: "ideally can we just turn the tutorial messages
// off? We don't need them; the game's pretty old now"). Pure part: the switch's words, the
// trainers' ids and the pick; tested on its own (tutorials_selftest). The game side is
// TutorialsGame.cpp.
//
// The game's own option has no off: Options > Game > Visuals "Hint Screen" only sets how long a
// hint screen stays ("Hint screens are displayed for a limited time only."), and System "Reset
// Training Tips" only brings them back (bout 252's title Options walk, 208 labels).
//
// The pop-ups are the trainers: the game's `t_train_*` / `t_retrain_*` tasks (149 named here;
// docs/ITEMS-AND-INVENTORY.md 1.2, docs/STORY-STAMP.md "Trainers: complete"). A loose trainer
// (no mission) has its graph state Unavailable and runs as its row: none -> active (the card up,
// often a script time stop, PromptStop.h) -> complete (story probe logs, bouts 252..256: e.g.
// t_train_windicator_selector, "You can now track new locations with the Guiding Wind"). A
// trainer whose row is already complete is never shown again.
//
// `off` (the default, and with no file): every loose trainer not complete yet is asked complete
// through the graph's own request (OccupationGame.h RequestState), once per graph (a load builds
// a new one), so the game skips its card. Trainers inside a mission (the stealth and bow lessons,
// the standoff, the whistle: mission steps) are left to the mission, and so are the real story
// prompts and choices (PlayerChoiceMenu, a mission's own UI). Only in the mod's save folder (as
// the story stamp), never in the title world, and not while the story stamp holds the world's
// requests (the spirit start). The completions are saved with the game; the game's own
// "Reset Training Tips" brings them back (with `on`).
// `on`: the game's own tutorials, nothing asked. `probe`: the picks logged, nothing asked.
//
// Names and ids: the task ids are the game's identifiers (cited as facts, as StoryStamp.h does),
// named through the package table (docs/STORY-STAMP.md "Method"). No game file is read for them.

#include <cctype>
#include <cstddef>
#include <cstdint>
#include <string>
#include <vector>

namespace tsv::tutorials {

enum class Mode { Off, On, Probe };

inline const char* ModeName(Mode m) {
    switch (m) {
        case Mode::Off: return "off";
        case Mode::On: return "on";
        case Mode::Probe: return "probe";
    }
    return "?";
}

struct Config {
    Mode mode = Mode::Off;
    bool unknown = false;  // a word not understood
};

// tutorials.txt's text (no file: empty, off). Words, any case, separated by spaces, commas or
// lines; `#` starts a comment. The last of off / on / probe wins.
inline Config Parse(const std::string& text) {
    Config c;
    std::string word;
    bool comment = false;
    auto take = [&]() {
        if (word.empty()) return;
        if (word == "off" || word == "no" || word == "0") c.mode = Mode::Off;
        else if (word == "on" || word == "yes" || word == "1" || word == "game") c.mode = Mode::On;
        else if (word == "probe") c.mode = Mode::Probe;
        else c.unknown = true;
        word.clear();
    };
    for (char ch : text) {
        if (ch == '\n' || ch == '\r') {
            take();
            comment = false;
            continue;
        }
        if (comment) continue;
        if (ch == '#') {
            take();
            comment = true;
            continue;
        }
        if (ch == ' ' || ch == '\t' || ch == ',' || ch == ';') {
            take();
            continue;
        }
        word.push_back(static_cast<char>(std::tolower(static_cast<unsigned char>(ch))));
    }
    take();
    return c;
}

struct Named {
    uint64_t id;
    const char* name;
};

// Every `t_train_*` and `t_retrain_*` task of the package table (149).
inline constexpr Named kTrainers[] = {
    {0xC85760A1DB0B2B04ull, "t_retrain_kill_combo_damaged"},
    {0x33539BFA93D87B12ull, "t_retrain_kill_combo"},
    {0x996E891EFC1C3404ull, "t_train_geo_political_conflict"},
    {0xBB3B87C5C1A21901ull, "t_train_targeting"},
    {0xCC37376F1C09EA52ull, "t_train_arrow_dodge_showstopper"},
    {0x224F601AB36E24D4ull, "t_train_arrow_dodge_hitch"},
    {0x7AF5D8933B15DB50ull, "t_retrain_standoff"},
    {0x72D91BF68F818A08ull, "t_train_player_whistle"},
    {0x2DB7B2BE8488D911ull, "t_train_traveller_armor"},
    {0x56975A405256C499ull, "t_train_swim_submerge"},
    {0x3E105EA1CB88F081ull, "t_train_onsen_load_screen"},
    {0xEB9338A4CD6D10CCull, "t_train_haiku_load_screen"},
    {0xABD738EFF93F1BAAull, "t_train_bamboo_load_screen"},
    {0x5EA7E8E94FF0C733ull, "t_train_shop_merchant"},
    {0x823461E6542DD4BBull, "t_train_shop_trapper"},
    {0x33FB7306F097CC40ull, "t_train_shop_tailor"},
    {0x33FB72DB3C2E489Dull, "t_train_shop_bowyer"},
    {0x2E94AA10DB66DB65ull, "t_train_shop_swordsmith"},
    {0x5EA3BEE53BB048A8ull, "t_train_shop_blackdye"},
    {0x5EABBAD3208D1650ull, "t_train_shop_whitedye"},
    {0xD3D1D5547C436B85ull, "t_train_shop_mysterious"},
    {0x33FB730224307DE6ull, "t_train_shop_reddye"},
    {0x094EBF9F8C519EA6ull, "t_train_shop_mysterious_loading_tip"},
    {0xD9A82B741EB0F907ull, "t_train_ghost_flower"},
    {0x90ED81A42A321944ull, "t_train_focus"},
    {0x553D801BE980954Full, "t_train_concentration"},
    {0x77BC8390D5BA1EF0ull, "t_train_stance_alignment"},
    {0xAF75B63FD5EB492Aull, "t_train_stance_acquisition"},
    {0xC16BD1630A3DD5FBull, "t_train_switch_stance"},
    {0x870865534C8F13A6ull, "t_train_unblockable"},
    {0xC0BCDD6E38ACD153ull, "t_train_reversible"},
    {0xCACD82308F9B660Dull, "t_train_ranged_weapon_swapping_0"},
    {0x5A368FA593778F9Dull, "t_train_ranged_ammo_poison"},
    {0x378EC162FE743940ull, "t_train_ranged_ammo_hallucination"},
    {0xEF1EBDB86343206Dull, "t_train_ranged_ammo_arrow_fire"},
    {0x5720D9BF35A1F634ull, "t_train_ranged_ammo_arrow_heavy"},
    {0x3706712BC3BE550Eull, "t_train_ranged_ammo_arrow_explosive"},
    {0xE79DAE4D8878BE1Cull, "t_train_ranged_ammo_bell"},
    {0x9786A3AA089D2A5Full, "t_train_ranged_ammo_grenade"},
    {0x801C5CD4C185B299ull, "t_train_ranged_ammo_fire_cracker"},
    {0x6135C496FD193A73ull, "t_train_ranged_ammo_hints"},
    {0xF8433D26DCB26D03ull, "t_train_collectible_flowers"},
    {0xF28601890B2544ADull, "t_train_collectible_crickets"},
    {0xF843392F4CDB5F82ull, "t_train_collectible_banners"},
    {0x5101FD3877665D97ull, "t_train_collectible_hints"},
    {0xFB1635B54E9D7FCDull, "t_train_caught_fire"},
    {0x380225C23F2780CFull, "t_train_caught_poison"},
    {0x1400510446467A5Eull, "t_train_rockclimbing_inputhint"},
    {0xD48ACCB9912BA690ull, "t_train_horse_controls"},
    {0xCDA57A1E6534B44Aull, "t_train_standoff_streak_1"},
    {0x1545338AEEEEA1B6ull, "t_train_standoff_feint"},
    {0x092B2232BCE85028ull, "t_train_assassination_guilt_01"},
    {0x897A4583B58EEE2Eull, "t_train_lightning_slash"},
    {0x2D1064177AF574A6ull, "t_train_gear_horse_charge_load_screen"},
    {0x39E30C967FC0DD3Eull, "t_train_collectible_sakai_banners"},
    {0x7AA77DDA9278C263ull, "t_train_stance_stone_ronin"},
    {0x6414A72F8D6359C5ull, "t_train_stance_stone_mongol"},
    {0x89128F67997DA324ull, "t_train_stance_water"},
    {0xE802B7EA36C09433ull, "t_train_stance_wind"},
    {0xE802B7EA36244D96ull, "t_train_stance_moon"},
    {0xCACD82308F9B660Eull, "t_train_ranged_weapon_swapping_1"},
    {0x2538690977A5E0A0ull, "t_train_rockclimbing_inputhint_chinup"},
    {0x37420177EF4FB0F3ull, "t_train_horse_rush_reminder"},
    {0xCDA57A1E6534B44Bull, "t_train_standoff_streak_2"},
    {0x092B2232BCE85029ull, "t_train_assassination_guilt_02"},
    {0xCACD82308F9B660Full, "t_train_ranged_weapon_swapping_2"},
    {0x092B2232BCE8502Aull, "t_train_assassination_guilt_03"},
    {0x2DB425E1AD01E161ull, "t_train_ranged"},
    {0x0812E86B7431974Eull, "t_train_helmets"},
    {0x0812E861A9B70762ull, "t_train_halberd"},
    {0xB8FF5F0C19CD261Full, "t_train_enemy_dog"},
    {0x99531B55DF18D4FFull, "t_train_eagle_showstopper"},
    {0xB8FA6D55B9841C9Aull, "t_train_eagle_tip"},
    {0x92A3800FD74DF3A2ull, "t_train_enemy_leader"},
    {0x1C2A6286E24E1156ull, "t_train_guide_bird"},
    {0x3D44955246A81BF0ull, "t_train_shaman_loading_screen"},
    {0xA001BEAE3B361D5Eull, "t_train_eagle_loading_screen"},
    {0xD2D65794E3E6204Aull, "t_train_melee_targeting_load_screen"},
    {0xCEBE64BF4CBBA8ACull, "t_train_undiscovered_place_of_interest"},
    {0x40A4D0E61418F546ull, "t_train_earning_resolve_loadscreen"},
    {0x0D377332CD5157C8ull, "t_train_windicator"},
    {0x23EDA85F1FAE9FFDull, "t_train_rescue_component"},
    {0x6F1D26019AB641ACull, "t_train_talent_points"},
    {0x8A41C317E277454Eull, "t_train_legendoftheghost"},
    {0xC6EE2A51189F1704ull, "t_train_fox_shrines"},
    {0x2CDA7DF84C1B1342ull, "t_train_hardened_resolve"},
    {0x7AE1E10664B7631Cull, "t_retrain_rescue_component"},
    {0xABFB8C61E33E4E67ull, "t_retrain_fox_shrines"},
    {0x763104A386AF1ACCull, "t_train_charm_equipping"},
    {0x2DB425BD22DEFB4Eull, "t_train_charms"},
    {0xE7013BCBE6849FA3ull, "t_train_ninja_tool_switching_0"},
    {0x6B2C5A6224305859ull, "t_train_combat_kunai"},
    {0xF6729D4B9081E245ull, "t_train_ninja_tool_fire_blade"},
    {0xBC5B89342DF7890Aull, "t_train_ninja_tool_smoke_bomb"},
    {0xB97223205ECFB51Eull, "t_train_ninja_tool_sticky_bomb"},
    {0xAD2471889DFB489Eull, "t_train_ninja_tool_hints"},
    {0x7766464A2BE14437ull, "t_train_charm_multishot"},
    {0x56A62ACAD036D124ull, "t_train_charm_perfect_defense"},
    {0x5A3C419833D32AC7ull, "t_train_charm_kunai_chain_assassination"},
    {0x3D38A034D29294BAull, "t_train_charm_stealth_snapshot_1"},
    {0x11C7FB7FEEF85888ull, "t_train_gear_saddlebag_deposit"},
    {0x03ED7A10D8859726ull, "t_train_gear_saddlebag_withdraw"},
    {0x49448DC6D4B321D9ull, "t_train_gear_grapple_pull"},
    {0xE7013BCBE6849FA4ull, "t_train_ninja_tool_switching_1"},
    {0xAD247188B1536A44ull, "t_train_ninja_tool_kunai"},
    {0x583A8987B14389C6ull, "t_train_loading_fire_blade"},
    {0x3D38A034D29294BBull, "t_train_charm_stealth_snapshot_2"},
    {0xB8E2B927460EBC6Full, "t_train_gear_saddlebag_load_screen"},
    {0xE7013BCBE6849FA5ull, "t_train_ninja_tool_switching_2"},
    {0x45A9FED96F4BC906ull, "t_train_location_foxshrine"},
    {0x6ED38AB018F308F2ull, "t_train_items_page_unlocked"},
    {0x2F7741FBA3706847ull, "t_train_loadouts"},
    {0x8E97576D50BAEEA1ull, "t_train_silver_mission_discovered"},
    {0x5E9EB2B1FC622F0Dull, "t_train_iki_mission_discovered"},
    {0xA63E0C08F833EB47ull, "t_train_legendary_mission_discovered"},
    {0x346A6BE6AFD0B50Dull, "t_train_bow_acquired"},
    {0xBB8FE0663C2FE6B6ull, "t_train_first_item_exploration"},
    {0x3696E83D78736456ull, "t_train_first_item_activities"},
    {0x7E293A658916D51Full, "t_train_first_item_artifact"},
    {0x525BB914B2B2012Dull, "t_train_first_item_satchel"},
    {0x4D3422F271902390ull, "t_train_charm_acquired"},
    {0xBB1501B42E83FC37ull, "t_train_saddlebag"},
    {0xEFAC184C2D625184ull, "t_train_windicator_selector"},
    {0xFC8A484437ECB717ull, "t_train_technique_horse_rush"},
    {0xBACFAFF7B00FBBD7ull, "t_train_quest_log"},
    {0x211FCBFDD7BE9B74ull, "t_train_wind_intensity"},
    {0x6F1D25E6E733938Aull, "t_train_talent_excess"},
    {0x0812F6F09AD1501Aull, "t_train_wind_01"},
    {0x7A2D4E59119FF165ull, "t_train_windicator_control_changed"},
    {0x0812F6F09AD1501Bull, "t_train_wind_02"},
    {0xC3CEA870FCE7633Bull, "t_train_focus_intro"},
    {0xB88C683A5C741044ull, "t_train_bow_setup"},
    {0xB0D6C1C97C039E6Aull, "t_train_bow_target_01"},
    {0xB0D6C1C97C039E6Bull, "t_train_bow_target_02"},
    {0xB0D6C1C97C039E6Cull, "t_train_bow_target_03"},
    {0xCD3815B74273EB19ull, "t_train_traveller_item_detection"},
    {0xCED4E372D037FD58ull, "t_retrain_traveller_item_detection"},
    {0x40BE652A0A84FB8Full, "t_retrain_focus"},
    {0xD02207AA834CBE50ull, "t_train_stealth_traversal"},
    {0xE322E7FBEFB03C39ull, "t_train_shaman_showstopper"},
    {0x8B1DE9B5CAC7F837ull, "t_retrain_shaman"},
    {0xAE2A6B1209237D38ull, "t_retrain_sakai_armor"},
    {0x2A74986A23EE28B6ull, "t_train_horse_rush"},
    {0x008C04BA1D518E9Full, "t_train_horse_rush_group_2"},
    {0x27455E502715B3BEull, "t_train_horse_armor_showstopper"},
    {0xA50D83F08DF3FC78ull, "t_retrain_horse_armor"},
    {0x9BA186BFB2AD6DA9ull, "t_train_gifts_after_pickup"},
    {0x90ED81A40A74E0AFull, "t_train_act_4"},
    {0x5D77B93FAF86D346ull, "t_train_replay_mission"},
};

inline const char* TrainerName(uint64_t id) {
    for (const Named& n : kTrainers) {
        if (n.id == id) return n.name;
    }
    return nullptr;
}

// The graph's task state (SystemicDump.h TaskStateName) and the row's (RowStateName).
inline constexpr int32_t kGraphComplete = 4;
inline constexpr int32_t kRowComplete = 2;
// The state request's code for complete (OccupationGame.h RequestState).
inline constexpr int kAskComplete = 2;
// Between passes over the graph, and the most asked in one pass.
inline constexpr uint64_t kPassEveryMs = 2000;
inline constexpr size_t kMostPerPass = 200;

struct Row {
    uint32_t word = 0;
    uint64_t id = 0;
    int32_t graph = -9;     // -9 not read
    int32_t row = -9;       // -9 not read
    uint64_t mission = 0;   // 0: loose (no mission)
    bool missionRead = true;
};

// The words to ask complete: a named trainer, loose, read, neither its graph nor its row
// complete, and not asked already in this graph (`asked`, indexed by word).
inline std::vector<uint32_t> Pick(const std::vector<Row>& rows, const std::vector<uint8_t>& asked) {
    std::vector<uint32_t> out;
    for (const Row& r : rows) {
        if (out.size() >= kMostPerPass) break;
        if (!r.id || !TrainerName(r.id)) continue;
        if (!r.missionRead || r.mission != 0) continue;
        if (r.graph == -9 || r.row == -9) continue;
        if (r.graph == kGraphComplete || r.row == kRowComplete) continue;
        if (r.word < asked.size() && asked[r.word]) continue;
        out.push_back(r.word);
    }
    return out;
}

// HOTFIX 2026-12-09 (bout 259): asking trainers complete while the prologue runs makes the game's
// rules push the intro forward (m_gp_invasion went to Complete 0.8 s after 117 trainers were asked,
// before the spirit start could arm): the New game opened on a frozen sky shot on the floating
// screen. So tutorials act only once EVERY prologue mission the graph holds is Complete (after the
// spirit start, or on a save past the prologue). TODO after 0.2: decouple: one "world requests"
// gate shared by every system that writes to the task graph (stamp, overrun, fortress, tutorials).
struct MissionState {
    uint64_t mission = 0;   // the task's mission id (0: loose)
    int32_t graph = -9;     // the graph's state for that task
};
inline constexpr uint64_t kPrologueMissions[] = {
    0x72FE562F15BBF931ull,  // m_gp_invasion
    0x38B83A390F4CD736ull,  // m_gp_invasion_2
    0x921B30CEA1E78B3Full,  // m_gp_occupation
    0x36F684D790106E5Aull,  // m_gp_omi_training
    0x6767B1D2B27AAA3Full,  // m_gp_escape
    0xCBE924442F83133Bull,  // m_gp_assault
    0xCBE9291CBB4D6DA7ull,  // m_gp_funeral
    0x84D36725E9255C7Bull,  // m_gp_storm
};
inline bool IsPrologueMission(uint64_t mission) {
    for (uint64_t m : kPrologueMissions) {
        if (m == mission) return true;
    }
    return false;
}
// True only when at least one prologue task was read and every one read is Complete.
inline bool PrologueDone(const std::vector<MissionState>& tasks) {
    int seen = 0;
    for (const MissionState& t : tasks) {
        if (!IsPrologueMission(t.mission)) continue;
        ++seen;
        if (t.graph != kGraphComplete) return false;
    }
    return seen > 0;
}

}  // namespace tsv::tutorials
