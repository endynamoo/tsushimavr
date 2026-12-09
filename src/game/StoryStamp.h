#pragma once

// The story stamp, step A (docs/STORY-STAMP.md, "Built"): a new game in the mod's save folder is
// stamped to the shore after the bridge. The pure part: the lists, the new-game guard, the
// request plan, the check afterwards and the backup's name; tested on its own
// (story_stamp_selftest). The game side is StoryStampGame.cpp.
//
// story.txt's word `stamp` (off by default; StoryProbe.h Parse). It acts only when:
// - the mod's save folder is in use (any save.txt choice since 2026-12-09; never the
//   game's own save folder), and
// - the task graph is a new game's, just started (Guard below): m_gp_invasion Active with at most
//   kMostEarlyRows of its rows complete, the other seven prologue missions, the systemics switch
//   and the temple Unavailable, the loose t_open_world_start not done, and the new game's
//   starting rows set (huptask_stone_stance complete), seen for kSettleMs in a row.
//
// Then, once: the player's save folder is copied to TsushimaVR Save\backup-<time>\<id>\, and
// the requests go through the graph's own +0x6C2520 (OccupationGame.h RequestState), one
// mission's at a time with the queue run after each:
// 1. the 8 prologue missions' rows complete, in word order, as the played save has them (the
//    rows that save left none stay none: unused branches, the horses not picked, the temporary
//    gear), then the mission itself complete. The gear rows stay in: t_fade_out_and_equip_armor
//    (the armour) and t_inside_armory_collect_katana (the katana) complete; the tanto is the new
//    game's own (guptask_tanto_upgrade_base complete at the start);
// 2. m_am_suppress_systemics complete as the save has it (the open world's encounters released);
// 3. the loose tasks the played prologue completed (t_open_world_start, ...);
// 4. `gifts` (on with the stamp unless `nogifts`): stances, techniques, gadgets, ghost tools;
// 5. a second look: what the plan would still ask then (a rule undid it), asked once more.
// m_am_ariake_temple is left as the rules make it (Available): asking it back to Unavailable
// (until bout 253) rolled the story back to m_gp_occupation's end, and the game then started young
// Jin's training flashback. Then every request is read back (Verify): each one that did not take is logged, and so is
// each task that changed without being asked (the missions' rules ran on it).
//
// Never available (bout 256): Iki's gate and camps (IkiGate.h) are never asked, whatever list
// names them; the read-back and a watch after it log loudly if the expansion's start moved.
//
// Names and ids: the task ids are the game's identifiers (cited as facts, as the notes cite
// task names), read from the owner's flat run (bout 247) and named through the package table
// (docs/STORY-STAMP.md "Method"). No game file is read for them at runtime.

#include <cmath>
#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <string>
#include <vector>

#include "game/IkiGate.h"

namespace tsv::storystamp {

struct Named {
    uint64_t id;
    const char* name;
};

// --- The rows each prologue mission leaves none in the played save (story_tasks_22, the
// owner's save; the pampas snapshot 21 is the same for these missions but m_gp_storm). ---------
// m_gp_invasion: 63 rows (words 2515..2577), 56 complete, 7 left none
inline constexpr Named kLeave_gp_invasion[] = {
    {0x63E42E3BE215E842ull, "t_artillery_volley_from_mongols"},
    {0xEFF2E6D2B02B55F0ull, "t_give_temp_gear_nosave"},
    {0xD687F8253D1C6F1Aull, "t_narrow_fov"},
    {0x1B8D27EE586A53F7ull, "t_move_up_2_and_3"},
    {0x1A56327B6A719484ull, "t_call_for_reinforcements"},
    {0xC4DE89EF19A41F42ull, "t_spawn_end_canyon_precombat_right_group"},
    {0x002C8BD4DC26E72Full, "t_alarms"},
};
// m_gp_invasion_2: 11 rows (words 6614..6624), 10 complete, 1 left none
inline constexpr Named kLeave_gp_invasion_2[] = {
    {0xEFF2E6D2B02B55F0ull, "t_give_temp_gear_nosave"},
};
// m_gp_occupation: 85 rows (words 6625..6709), 76 complete, 9 left none
inline constexpr Named kLeave_gp_occupation[] = {
    {0x1BA99622928D4B88ull, "t_investigate_ridge"},
    {0x7D36901D75AF46F1ull, "t_investigate_ridge_complete_conv"},
    {0x1E0D9DA97372F4CEull, "t_vfx_house_ext"},
    {0x9E81F8CDCFF136F1ull, "t_check_position"},
    {0x029ACEEB9F8EC13Full, "t_convo_callout"},
    {0x05BE14706B47880Bull, "t_finished_convo_auto_move_yuna"},
    {0x7E110373BD14EFC1ull, "t_main_street_spawns"},
    {0xB4B1C3BE8A457646ull, "t_convo_up_help_lines"},
    {0xD962744713031E1Cull, "t_armory_window_convo"},
};
// m_gp_omi_training: 18 rows (words 6711..6728), 18 complete, 0 left none
// m_gp_escape: 35 rows (words 6740..6774), 29 complete, 6 left none
inline constexpr Named kLeave_gp_escape[] = {
    {0x030C83140F97E21Cull, "t_riders_down_road"},
    {0x1BDB682E753B473Bull, "t_warparty_finish_move"},
    {0x704A1B9761E1AEB8ull, "t_picked_dapple_horse"},
    {0x8001A5E0E71A49F3ull, "t_picked_ngp_horse"},
    {0xB490A24550287EABull, "t_picked_white_horse"},
    {0x283B48B34529DC89ull, "t_picked_deluxe_horse"},
};
// m_gp_assault: 38 rows (words 6776..6813), 35 complete, 3 left none
inline constexpr Named kLeave_gp_assault[] = {
    {0xCC8967AE90C818DDull, "t_cam_only_arrival"},
    {0x562D1A5F3ABC5053ull, "t_look_at_hwacha"},
    {0x224F601AB36E24D4ull, "t_train_arrow_dodge_hitch"},
};
// m_gp_funeral: 15 rows (words 6820..6834), 11 complete, 4 left none
inline constexpr Named kLeave_gp_funeral[] = {
    {0x0B54BC821B02BA4Cull, "t_give_funeral_gear"},
    {0xC7BCB1C97E997812ull, "t_yuriko_finish"},
    {0x0CAF31A4157F3830ull, "t_complete_masako_adachi"},
    {0x1EE46BC3239FF550ull, "t_complete_ishikawa"},
};
// m_gp_storm: 21 rows (words 6835..6855), 19 complete, 2 left none
inline constexpr Named kLeave_gp_storm[] = {
    {0x52565789F3E471C3ull, "t_hero_gear"},
    {0xEF1112C8087682BBull, "t_deer_run"},
};
// m_am_suppress_systemics: 6 rows (words 6856..6861), 4 complete, 2 left none
inline constexpr Named kLeave_am_suppress_systemics[] = {
    {0x33A4066692B752D0ull, "t_player_has_died"},
    {0x1E21318202465C9Bull, "t_player_leaves_area"},
};

// --- The missions --------------------------------------------------------------------------------

struct MissionPlan {
    uint64_t id;
    const char* name;
    int rows;            // its rows in this build (a different count: another build, no stamp)
    const Named* leave;  // the rows left none
    size_t leaveCount;
};

template <size_t N>
constexpr size_t Count(const Named (&)[N]) {
    return N;
}

// In the story's order; the last is the open world's systemics switch.
inline constexpr MissionPlan kMissions[] = {
    {0x72FE562F15BBF931ull, "m_gp_invasion", 63, kLeave_gp_invasion, Count(kLeave_gp_invasion)},
    {0x38B83A390F4CD736ull, "m_gp_invasion_2", 11, kLeave_gp_invasion_2, Count(kLeave_gp_invasion_2)},
    {0x921B30CEA1E78B3Full, "m_gp_occupation", 85, kLeave_gp_occupation, Count(kLeave_gp_occupation)},
    {0x36F684D790106E5Aull, "m_gp_omi_training", 18, nullptr, 0},
    {0x6767B1D2B27AAA3Full, "m_gp_escape", 35, kLeave_gp_escape, Count(kLeave_gp_escape)},
    {0xCBE924442F83133Bull, "m_gp_assault", 38, kLeave_gp_assault, Count(kLeave_gp_assault)},
    {0xCBE9291CBB4D6DA7ull, "m_gp_funeral", 15, kLeave_gp_funeral, Count(kLeave_gp_funeral)},
    {0x84D36725E9255C7Bull, "m_gp_storm", 21, kLeave_gp_storm, Count(kLeave_gp_storm)},
    {0xA1F900CAD6C260E9ull, "m_am_suppress_systemics", 6, kLeave_am_suppress_systemics,
     Count(kLeave_am_suppress_systemics)},
};
inline constexpr size_t kMissionCount = sizeof(kMissions) / sizeof(kMissions[0]);
inline constexpr size_t kInvasion = 0;  // kMissions' index of the first mission

// m_am_ariake_temple: the occupation's end makes it Available (friendly temple people). The
// guard wants it Unavailable (a new game); the stamp leaves it as the rules make it (bout 253:
// asking it back rolled the story back to the training flashback).
inline constexpr Named kTemple = {0x9845090629313514ull, "m_am_ariake_temple"};

// --- Loose tasks (no mission) ----------------------------------------------------------------------

// What the played prologue completed outside its missions (and the save keeps complete).
inline constexpr Named kLoose[] = {
    {0xC41D953CC89B30CBull, "t_title_menu_mark"},
    {0x996E891EFC1C3404ull, "t_train_geo_political_conflict"},
    {0x19F95218AAA83ECDull, "t_game_story_yuna"},
    {0x550EAF7A7EF32EE4ull, "huptask_heal_unlock"},
    {0x6CC82ACB0543A774ull, "huptask_standoff"},
    {0x7AF5D8933B15DB50ull, "t_retrain_standoff"},
    {0x9971E26218BD1E25ull, "t_open_world_start"},  // the loose one (Iki's mission has another)
};

// `gifts`: the give list (docs/STORY-STAMP.md section 3): the stances, the base techniques, the
// gadgets and the ghost tools, as Act 1's start has them. The bow and the health stay out.
inline constexpr Named kGifts[] = {
    {0xCD8D876347724B37ull, "huptask_water_stance"},
    {0x664729D2BB36C9B2ull, "huptask_wind_stance"},
    {0xDFCC9CB1199201F9ull, "huptask_moon_stance"},
    {0x75E5F8F812168056ull, "huptask_melee_reversal"},
    {0x0C0D7F16A321CC30ull, "huptask_roll"},
    {0x478E4984AE804521ull, "huptask_melee_dodge"},
    {0x2728FAA219268296ull, "huptask_dash_attack"},
    {0x33AA33A0CAA8896Eull, "huptask_sprint_attack"},
    {0x02ADC6EB0A4FD9B7ull, "huptask_parry_arrow"},
    {0x43DB576E996DCCEDull, "huptask_wounded_heal_unlock"},
    {0xF98F1E79C29546BAull, "huptask_assassination_unlock"},
    {0xF41250F70828C272ull, "huptask_focus_unlock"},
    {0xC966AFADD38EF9BEull, "t_unlock_ninja_tools"},
    {0x60F02991BF297365ull, "huptask_throwing_dagger_unlock"},
    {0xA03D1C506721B444ull, "huptask_smoke_bomb_unlock"},
    {0xBD30523DFD5E95C4ull, "huptask_sticky_bomb_unlock"},
    {0x6E666851F75B1597ull, "huptask_fire_bomb_unlock"},
};

// The new game's starting rows are set once this is complete (70.7 s into the run, 1 s after
// the graph): the guard waits for it.
inline constexpr Named kStoneStance = {0x111ADE8C8A0229A5ull, "huptask_stone_stance"};
inline constexpr size_t kOpenWorldStart = 6;  // kLoose's index of t_open_world_start

// --- States ----------------------------------------------------------------------------------------

// The graph's (a mission's slot): 0 Unavailable, 1 Locked, 2 Available, 3 Active, 4 Complete.
inline constexpr int32_t kUnavailable = 0, kAvailable = 2, kActive = 3, kComplete = 4;
// The running row's: 0 none, 1 active, 2 complete.
inline constexpr int32_t kRowNone = 0, kRowComplete = 2;
// The request's codes (+0x6C2520's third argument).
inline constexpr int kAskUnavailable = 0, kAskComplete = 2;
inline constexpr int32_t kUnread = -9;

// The new game "just started": at most this many of m_gp_invasion's rows complete (t_init,
// t_menu_banners, t_post_press_x, t_start: the first 30 s of the run).
inline constexpr int kMostEarlyRows = 4;
// The guard holds this long before anything is written (the new game's rows settle).
inline constexpr uint64_t kSettleMs = 3000;

// Where Jin wakes on the shore after the bridge (world cm, z up; the flat run at control).
inline constexpr float kShore[3] = {60334.0f, -266742.0f, -453.0f};

// One word of the graph as the game side read it.
struct Row {
    uint32_t word = 0;
    uint64_t id = 0;       // 0: no task at this word
    uint64_t mission = 0;  // its mission's id (0: a loose task)
    int16_t slot = -1;     // its state slot (a mission's rows share the mission's)
    int32_t graph = kUnread;
    int32_t row = kUnread;
};

namespace detail {

inline bool InList(const Named* list, size_t n, uint64_t id) {
    for (size_t i = 0; i < n; ++i) {
        if (list[i].id == id) return true;
    }
    return false;
}

// The first loose row with `id` (nullptr: none).
inline const Row* Loose(const std::vector<Row>& rows, uint64_t id) {
    for (const Row& r : rows) {
        if (r.id == id && r.mission == 0) return &r;
    }
    return nullptr;
}

// A mission's graph state (its first row's) and its row count.
inline int32_t MissionState(const std::vector<Row>& rows, uint64_t mission, int* count,
                            int* complete = nullptr, int16_t* slot = nullptr) {
    int32_t state = kUnread;
    int n = 0, done = 0;
    for (const Row& r : rows) {
        if (r.mission != mission || !r.id) continue;
        if (n == 0) {
            state = r.graph;
            if (slot) *slot = r.slot;
        }
        ++n;
        if (r.row == kRowComplete) ++done;
    }
    if (count) *count = n;
    if (complete) *complete = done;
    return state;
}

}  // namespace detail

// --- The guard -------------------------------------------------------------------------------------

struct GuardResult {
    bool newGame = false;  // the graph is a just-started new game
    std::string why;       // what it read, or why not
};

// `anyRows`: the spirit start's guard (story.txt `at_grant`): m_gp_invasion Active with any
// number of its rows complete (the beach ride is under way when the gear is granted); the rest
// as above.
inline GuardResult Guard(const std::vector<Row>& rows, bool anyRows = false) {
    GuardResult g;
    char b[256];
    if (rows.empty()) {
        g.why = "no task graph read";
        return g;
    }
    for (size_t i = 0; i < kMissionCount; ++i) {
        const MissionPlan& m = kMissions[i];
        int n = 0, done = 0;
        const int32_t state = detail::MissionState(rows, m.id, &n, &done);
        if (n != m.rows) {
            std::snprintf(b, sizeof(b), "%s has %d rows, not %d (another game build?)", m.name, n,
                          m.rows);
            g.why = b;
            return g;
        }
        if (i == kInvasion) {
            if (state != kActive) {
                std::snprintf(b, sizeof(b), "%s is %d, not Active (not a new game)", m.name, state);
                g.why = b;
                return g;
            }
            if (!anyRows && done > kMostEarlyRows) {
                std::snprintf(b, sizeof(b),
                              "%s has %d rows complete (more than %d: the beach is under way, not "
                              "just started)",
                              m.name, done, kMostEarlyRows);
                g.why = b;
                return g;
            }
        } else if (state != kUnavailable) {
            std::snprintf(b, sizeof(b), "%s is %d, not Unavailable (a played save)", m.name, state);
            g.why = b;
            return g;
        }
    }
    int templeRows = 0;
    const int32_t temple = detail::MissionState(rows, kTemple.id, &templeRows);
    if (templeRows == 0 || temple != kUnavailable) {
        std::snprintf(b, sizeof(b), "%s is %d (%d rows), not Unavailable", kTemple.name, temple,
                      templeRows);
        g.why = b;
        return g;
    }
    const Row* open = detail::Loose(rows, kLoose[kOpenWorldStart].id);
    if (!open || open->row != kRowNone) {
        std::snprintf(b, sizeof(b), "%s is %s", kLoose[kOpenWorldStart].name,
                      open ? "done (the open world was entered)" : "not in the graph");
        g.why = b;
        return g;
    }
    const Row* stone = detail::Loose(rows, kStoneStance.id);
    if (!stone || stone->row != kRowComplete) {
        g.why = "the new game's starting rows are not set yet (huptask_stone_stance not complete)";
        return g;
    }
    g.newGame = true;
    g.why = anyRows ? "a new game's prologue: m_gp_invasion Active, the rest of the prologue Unavailable"
                    : "a new game, just started: m_gp_invasion Active, the rest of the prologue Unavailable";
    return g;
}

// The guard held since when (0: not holding). Ready once it held kSettleMs.
class Settle {
public:
    bool Update(bool ok, uint64_t now) {
        if (!ok) {
            since_ = 0;
            return false;
        }
        if (!since_) since_ = now ? now : 1;
        return now - since_ >= kSettleMs;
    }

private:
    uint64_t since_ = 0;
};

// --- The plan --------------------------------------------------------------------------------------

enum class Kind : uint8_t { Row, Mission, Loose, Gift, Back };

inline const char* KindName(Kind k) {
    switch (k) {
        case Kind::Row: return "row";
        case Kind::Mission: return "mission";
        case Kind::Loose: return "loose";
        case Kind::Gift: return "gift";
        default: return "back";
    }
}

struct Request {
    Kind kind = Kind::Row;
    int group = 0;        // one queue run per group: a mission's index; loose, gifts after them
    uint32_t word = 0;    // Row, Loose, Gift: the task's word
    int16_t slot = -1;    // Mission, Back: the mission's state slot (its node)
    uint64_t id = 0;      // the task's or the mission's
    uint64_t mission = 0; // Row: its mission
    int code = kAskComplete;
    const char* name = "";  // a name when the lists have one ("" for a plain row)
};

struct Plan {
    std::vector<Request> requests;
    std::vector<std::string> missing;  // listed tasks not found in the graph
    int rows = 0, missions = 0, loose = 0, gifts = 0, already = 0;
    int groups = 0;
};

inline constexpr int kLooseGroup = static_cast<int>(kMissionCount);
inline constexpr int kGiftGroup = kLooseGroup + 1;

inline Plan MakePlan(const std::vector<Row>& rows, bool gifts) {
    Plan p;
    for (size_t i = 0; i < kMissionCount; ++i) {
        const MissionPlan& m = kMissions[i];
        int16_t slot = -1;
        int n = 0;
        const int32_t state = detail::MissionState(rows, m.id, &n, nullptr, &slot);
        if (n == 0) {
            p.missing.push_back(m.name);
            continue;
        }
        for (const Row& r : rows) {
            if (r.mission != m.id || !r.id || detail::InList(m.leave, m.leaveCount, r.id)) continue;
            if (ikigate::Never(r.id)) continue;  // never available (IkiGate.h)
            if (r.row == kRowComplete) {
                ++p.already;
                continue;
            }
            Request q;
            q.kind = Kind::Row;
            q.group = static_cast<int>(i);
            q.word = r.word;
            q.slot = r.slot;
            q.id = r.id;
            q.mission = m.id;
            p.requests.push_back(q);
            ++p.rows;
        }
        if (state == kComplete) {
            ++p.already;
        } else {
            Request q;
            q.kind = Kind::Mission;
            q.group = static_cast<int>(i);
            q.slot = slot;
            q.id = m.id;
            q.name = m.name;
            p.requests.push_back(q);
            ++p.missions;
        }
    }
    const auto loose = [&](const Named* list, size_t n, Kind kind, int group, int* count) {
        for (size_t i = 0; i < n; ++i) {
            if (ikigate::Never(list[i].id)) continue;  // never available (IkiGate.h)
            const Row* r = detail::Loose(rows, list[i].id);
            if (!r) {
                p.missing.push_back(list[i].name);
                continue;
            }
            if (r->row == kRowComplete) {
                ++p.already;
                continue;
            }
            Request q;
            q.kind = kind;
            q.group = group;
            q.word = r->word;
            q.slot = r->slot;
            q.id = r->id;
            q.name = list[i].name;
            p.requests.push_back(q);
            ++*count;
        }
    };
    loose(kLoose, Count(kLoose), Kind::Loose, kLooseGroup, &p.loose);
    if (gifts) loose(kGifts, Count(kGifts), Kind::Gift, kGiftGroup, &p.gifts);
    p.groups = gifts ? kGiftGroup + 1 : kLooseGroup + 1;
    return p;
}

// --- Iki stays out (IkiGate.h) -------------------------------------------------------------------

// Iki's gate as the graph has it now: "m_gp_iki_onboard Complete, t_iki_unlock complete" for
// each that moved from a new game's (a mission not Unavailable, a loose task not none); empty
// when Iki is still shut. Missions by their state, loose tasks by their row.
inline std::string IkiMoved(const std::vector<Row>& rows) {
    std::string out;
    for (const ikigate::Named& g : ikigate::kGate) {
        char b[96];
        b[0] = '\0';
        if (g.name[0] == 'm') {
            int n = 0;
            const int32_t state = detail::MissionState(rows, g.id, &n);
            static constexpr const char* kStates[] = {"Unavailable", "Locked", "Available", "Active",
                                                      "Complete"};
            if (n > 0 && state != kUnavailable) {
                std::snprintf(b, sizeof(b), "%s %s", g.name,
                              state >= 0 && state <= 4 ? kStates[state] : "?");
            }
        } else if (const Row* r = detail::Loose(rows, g.id)) {
            if (r->row != kRowNone) {
                std::snprintf(b, sizeof(b), "%s %s", g.name, r->row == kRowComplete ? "complete" : "active");
            }
        }
        if (!b[0]) continue;
        if (!out.empty()) out += ", ";
        out += b;
    }
    return out;
}

// --- The check afterwards --------------------------------------------------------------------------

struct Miss {
    Request request;
    int32_t graph = kUnread;  // what it read afterwards
    int32_t row = kUnread;
};

struct Readback {
    int took = 0;
    std::vector<Miss> missed;
    // Rows that changed between `before` and `after` that no request named, and missions whose
    // state changed that no request named: the missions' rules ran on them (or the game did).
    std::vector<uint32_t> unasked;
    struct MissionChange {
        uint64_t mission = 0;
        int32_t before = kUnread, after = kUnread;
    };
    std::vector<MissionChange> unaskedMissions;
};

inline const Row* AtWord(const std::vector<Row>& rows, uint32_t word) {
    return word < rows.size() && rows[word].word == word ? &rows[word] : nullptr;
}

inline Readback Verify(const std::vector<Row>& before, const std::vector<Row>& after,
                    const std::vector<Request>& asked) {
    Readback c;
    std::vector<bool> named(after.size(), false);
    for (const Request& q : asked) {
        Miss m;
        m.request = q;
        bool ok = false;
        if (q.kind == Kind::Mission || q.kind == Kind::Back) {
            int n = 0;
            const int32_t state = detail::MissionState(after, q.id, &n);
            m.graph = state;
            ok = n > 0 && state == (q.kind == Kind::Back ? kUnavailable : kComplete);
        } else {
            const Row* r = AtWord(after, q.word);
            if (r && r->id == q.id) {
                m.graph = r->graph;
                m.row = r->row;
                ok = r->row == kRowComplete;
            }
            if (q.word < named.size()) named[q.word] = true;
        }
        if (ok) ++c.took;
        else c.missed.push_back(m);
    }
    const size_t n = before.size() < after.size() ? before.size() : after.size();
    for (size_t w = 0; w < n; ++w) {
        if (named[w] || before[w].id != after[w].id || !after[w].id) continue;
        if (before[w].row != after[w].row) c.unasked.push_back(static_cast<uint32_t>(w));
    }
    for (size_t w = 0; w < n; ++w) {
        const Row& a = after[w];
        if (!a.mission || before[w].id != a.id || before[w].graph == a.graph) continue;
        bool wasAsked = false, seen = false;
        for (const Request& q : asked) {
            wasAsked = wasAsked || ((q.kind == Kind::Mission || q.kind == Kind::Back) && q.id == a.mission);
        }
        for (const Readback::MissionChange& m : c.unaskedMissions) seen = seen || m.mission == a.mission;
        if (!wasAsked && !seen) c.unaskedMissions.push_back({a.mission, before[w].graph, a.graph});
    }
    return c;
}

inline std::string Hex(uint64_t v) {
    char b[24];
    std::snprintf(b, sizeof(b), "0x%016llX", static_cast<unsigned long long>(v));
    return b;
}

inline std::string MissLine(const Miss& m) {
    char b[256];
    const Request& q = m.request;
    if (q.kind == Kind::Mission || q.kind == Kind::Back) {
        std::snprintf(b, sizeof(b), "did NOT take: %s %s %s (asked %d), its graph state now %d",
                      KindName(q.kind), q.name, Hex(q.id).c_str(), q.code, m.graph);
    } else {
        std::snprintf(b, sizeof(b),
                      "did NOT take: %s word %u %s %s%s(asked %d), now graph %d row %d",
                      KindName(q.kind), q.word, Hex(q.id).c_str(), q.name, *q.name ? " " : "",
                      q.code, m.graph, m.row);
    }
    return b;
}

// --- Jin and the shore -----------------------------------------------------------------------------

inline float ShoreDistance(const float p[3]) {
    const float dx = p[0] - kShore[0], dy = p[1] - kShore[1], dz = p[2] - kShore[2];
    return std::sqrt(dx * dx + dy * dy + dz * dz);
}

// --- The rollback ----------------------------------------------------------------------------------

// The backup folder's name for a local time: "backup-20261209-154501".
inline std::wstring BackupName(int year, int month, int day, int hour, int minute, int second) {
    wchar_t b[48];
    std::swprintf(b, sizeof(b) / sizeof(b[0]), L"backup-%04d%02d%02d-%02d%02d%02d", year, month, day,
                  hour, minute, second);
    return b;
}

// Where the backup goes: <saves base>\backup-<time>\<player folder's name>\. The player's folder
// is one level under the base (the Steam id); the backup keeps that one level, so the folder
// directly under the base holds no .sav and nothing lists it as a player (MainMenuGame.cpp
// NewestSave). Empty when the player's folder is not under the base.
inline std::wstring BackupFolder(const std::wstring& base, const std::wstring& player,
                                 const std::wstring& name) {
    if (base.empty() || player.size() <= base.size() ||
        player.compare(0, base.size(), base) != 0) {
        return {};
    }
    std::wstring id = player.substr(base.size());
    while (!id.empty() && (id.back() == L'\\' || id.back() == L'/')) id.pop_back();
    if (id.empty() || id.find_first_of(L"\\/") != std::wstring::npos) return {};
    return base + name + L"\\" + id + L"\\";
}

}  // namespace tsv::storystamp
