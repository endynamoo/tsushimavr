#pragma once

// Iki Island (the Director's Cut expansion) stays out (docs/STORY-STAMP.md "Bout 256: Iki"):
// the lists the story stamp never makes available and overrun / fortress never ask for. Tested
// by spirit_start_selftest and overrun_selftest.
//
// Bout 256: overrun's camps, asked Available right after the spirit start, included Iki's four
// roadblocks (m_rb_iki_*). The missions' rules completed what those camps stand on: the Iki
// story's start (m_gp_iki_onboard, m_gp_iki_shipwrecked, t_iki_unlock, t_act_iki_start) and
// made m_gp_iki_eagle Available with its open-world lines active (t_goto_owr_dialog): Jin's
// voice about Iki after the black, the Iki intro's fast-travel lock and horse-summon block
// active on Tsushima. Asking them back is not done: a request back runs the rules backward too
// (bout 253's temple rolled the story back to the training flashback).
//
// The ids are the game's identifiers (cited as facts, named through the package table,
// docs/STORY-STAMP.md "Method"). No game file is read for them at runtime.

#include <cstddef>
#include <cstdint>

namespace tsv::ikigate {

struct Named {
    uint64_t id;
    const char* name;
};

// Iki's camps (their Occupied-kind mission: the id overrun and fortress key a camp by). Never
// asked Available or put back: their rules start the Iki story.
inline constexpr Named kCamps[] = {
    {0x2730C68A28A99CF0ull, "m_rb_iki_monkey_rock_overlook"},
    {0xEFF2A071D554E8D8ull, "m_rb_iki_NW_settlement"},
    {0xF708152D180C2C7Eull, "m_rb_iki_island_center"},
    {0xFA4AB4B6C8C0D548ull, "m_rb_iki_hunting_blockade"},
    {0xDA769CF2656F73B0ull, "m_rb_iki_monkey_rock_overlook_replay"},
    {0xA65C5D9F46511C78ull, "m_rb_iki_nw_settlement_replay"},
    {0x386040BF8E705066ull, "m_rb_iki_island_center_replay"},
    {0x503BB824EF9CB228ull, "m_rb_iki_hunting_blockade_replay"},
    {0x0AB8EAA8B9A7E18Eull, "m_li_iki_horsearmor"},
    {0x2DA7565485CCBB67ull, "m_li_iki_pirate_treasure"},
    {0x8949D8AD284B0CFBull, "m_li_iki_pirate_treasure_replay"},
};

// Iki's gate: the expansion's start (its missions, `m_*`, and loose tasks, `t_*`). Never asked by
// the stamp (never available); watched after it (a loud line names any that moved).
inline constexpr Named kGate[] = {
    {0x31316BFA139EB4F3ull, "m_gp_iki_onboard"},
    {0x6784427885FA69DBull, "m_gp_iki_shipwrecked"},
    {0x5E56CF798AF9AECCull, "m_gp_iki_eagle"},
    {0x58CBBFFCFAAE98F1ull, "m_sm_road_iki_onboard_crier"},
    {0x8C216CB4CF970C43ull, "t_iki_unlock"},
    {0x4C18B83EC640E9B8ull, "t_act_iki_start"},
    {0x527F1048B6A555B1ull, "t_iki_start"},
    {0x7B23B4EB62B00C64ull, "t_iki_onboard_rumor"},
    {0x2F05B43BEC8E10FAull, "t_crier_m_gp_iki_onboard"},
    {0x015FD74018B59231ull, "t_iki_intro_lock_fast_travel"},
    {0xE7CB9722A4103D11ull, "t_iki_intro_disable_summon_hero_horse"},
};

template <size_t N>
inline const char* Find(const Named (&list)[N], uint64_t id) {
    if (!id) return nullptr;
    for (const Named& n : list) {
        if (n.id == id) return n.name;
    }
    return nullptr;
}

// An Iki camp's name (nullptr: not one).
inline const char* Camp(uint64_t id) { return Find(kCamps, id); }
// An Iki gate task's or mission's name (nullptr: not one).
inline const char* Gate(uint64_t id) { return Find(kGate, id); }
// Never available: Iki's camps and its gate.
inline bool Never(uint64_t id) { return Camp(id) || Gate(id); }

}  // namespace tsv::ikigate
