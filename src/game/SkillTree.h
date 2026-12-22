#pragma once

// The skill tree (2026-12-16; the design: docs/JUTSU-TREE.md section 4). The owner, 2026-12-16
// ~11:35: "Let's start building the jutsu skill tree since we have space."
//
// Four schools (Combat 武, Elements 天, Spirit 霊, Stealth 影), tiers 0 to 3. A node is an art (a
// jutsu, equipped on the loadout), a skill (a passive) or the secret (found, never learned). A node
// with ranks (II, III, or a skill's rank 2) is bought rank by rank, in order.
//   tier 0  learned from the start, free (the six basics, Ghost Host, Genjutsu, Sumigakure: nothing
//           a player has today is taken away)
//   tier 1  1 Tama, open
//   tier 2  2 Tama, once 3 Tama are spent in all (any school)
//   tier 3  3 Tama, once 6 Tama are spent in that school
// Tier 0 never counts as spent. The whole tree costs 86 Tama (12 tier-1 ranks, 19 tier-2, 12
// tier-3); every school can reach its tier 3 (skill_tree_selftest).
//
// Tama 魂 (souls) is earned by deeds the mod already sees (Deed below: kills, assassinations,
// standoffs, freed camps, fortresses and villages, elites, raids held, reward cards; the rates of
// docs/JUTSU-TREE.md 4.4). The game's own experience turned into Tama comes later (4.2).
//
// The arts are coded by their spell ids (Jutsu.h kSpellTable): the tree is data. Whether an art can
// be cast is asked of the arts' registry (JutsuArts.h Arts()): an art whose code is not in this
// build is "coming later", cannot be learned or equipped, and slots in by itself when its file
// registers it; a stand-in (the old spell it replaced, `interim`) casts until then. A rank whose
// effect is not built yet (`built` false below: the arts' II and III) is shown the same way: flip it
// when the art's II or III is in. The arts play at the rank learned (JutsuArts.h TreeRank, set by
// SkillTreeGame.cpp); other parts ask a node's rank (SkillTreeGame.h Rank).
//
// The skills that move numbers do it through the files' own words: each rank names the sneak.txt
// or ki.txt words it sets (RankInfo::sneak, ::ki), added after the player's file; a word the
// player's file names is the player's (the mod owns its settings, the player's file wins).
//
// Respec: every Tama spent back, tier 0 kept, the loadout keeps only what is still learned; free,
// out of combat only (`respec anywhere` lifts that). Slots: 6 (jutsu_loadout.txt's), 7 with Kuji.
//
// A class's starting jutsu (Classes.h ClassInfo::gift, docs/CLASSES.md): one rank given free, once a
// save (GiveClassGift; kept in the gifts list), never counted as spent, kept through a respec.
//
// The save is the mod's own, never the game's: tsushimavr_skills.json in the game folder (the last
// state, written after a change), and one per game save slot beside the player's saves
// (SkillTreeSave.h the files: a backup first, a damaged one set aside). Read strictly: a broken file
// is never half used; ids this build does not know are kept, not used.
//
// skill_tree.txt (the game folder; the mod ships it with `on`):
//   on                 the tree (with no file: none, as `off`)
//   off                no tree: every art is yours, no skill's numbers, Tama still counted
//   all                everything learned (tests, the owner's runs)
//   start <tama>       the first run's gift (0)
//   rate <x>           every gain times x (1)
//   gain <deed> <tama> one deed's Tama (DeedId's words)
//   respec anywhere    respec in a fight too
//   no_banner          no Tama banner (the log still says each gain)
//
// With the tree off the Skills page shows the Jutsu page it took the place of (JutsuLoadoutGame.h
// OldPage).
//
// The VR menu's Skills page (it took the Jutsu page's place on the first page, 2026-12-16): the
// tree by school with its tiers, Tama, learned, locked and equipped at a glance; one word a button
// (Learn, Equip, Unequip, Back, Respec, Confirm, the schools, the arts' and skills' names). The
// player-facing text is gender-neutral ("you", "the onryō"), never he or the hero's name, and never
// the base game's name.
//
// Pure: tests/skill_tree_selftest.cpp; SkillTreeGame.cpp is the game's side.

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <map>
#include <string>
#include <vector>

#include "game/InGameMenu.h"
#include "game/Jutsu.h"
#include "game/JutsuArts.h"
#include "game/JutsuLoadout.h"
#include "game/Territory.h"
#include "launcher/Json.h"

namespace tsv::skills {

inline constexpr const char* kName = "skills";
inline constexpr const wchar_t* kSwitchFile = L"skill_tree.txt";
inline constexpr const wchar_t* kSaveFile = L"tsushimavr_skills.json";
inline constexpr const char* kFormat = "tsushimavr-skills";
inline constexpr int kVersion = 1;
inline constexpr int kBaseSlots = jutsu::loadout::kDefaultSlots;
inline constexpr int kMostRanks = 3;
inline constexpr int kTiers = 4;
inline constexpr int kTierCost[kTiers] = {0, 1, 2, 3};
inline constexpr double kTier2Spent = 3.0;   // spent in all, for tier 2
inline constexpr double kTier3School = 6.0;  // spent in the school, for tier 3
inline constexpr double kMostTama = 10000.0;
inline constexpr double kSlack = 1e-6;
inline constexpr size_t kLineChars = jutsu::loadout::kLineChars;
inline constexpr int kPerPage = 6;  // node rows on a page that needs Next (then Next and Back)

// --- The schools --------------------------------------------------------------------------------

enum class School : uint8_t { Combat, Elements, Spirit, Stealth, None };
inline constexpr int kSchools = 4;

struct SchoolInfo {
    School school;
    const char* id;
    const char* name;   // one word: its button
    const char* kanji;
    const char* says;
};

inline constexpr SchoolInfo kSchoolTable[kSchools] = {
    {School::Combat, "combat", "Combat", "\xE6\xAD\xA6", "the blade and the grudge"},
    {School::Elements, "elements", "Elements", "\xE5\xA4\xA9", "ghost fire and thunder"},
    {School::Spirit, "spirit", "Spirit", "\xE9\x9C\x8A", "the onry\xC5\x8D's ward and souls"},
    {School::Stealth, "stealth", "Stealth", "\xE5\xBD\xB1", "ink, shadow and silence"},
};

inline const SchoolInfo* InfoOf(School s) {
    const int i = static_cast<int>(s);
    return i >= 0 && i < kSchools ? &kSchoolTable[i] : nullptr;
}

inline const char* SchoolName(School s) {
    const SchoolInfo* info = InfoOf(s);
    return info ? info->name : "outside the tree";
}

inline bool SchoolOfId(const std::string& id, School* out) {
    for (const SchoolInfo& s : kSchoolTable) {
        if (id == s.id) {
            if (out) *out = s.school;
            return true;
        }
    }
    return false;
}

// --- The nodes ----------------------------------------------------------------------------------

enum class Kind : uint8_t { Art, Skill, Secret };

struct RankInfo {
    uint8_t tier;
    bool built;          // its effect is in this build (an art's rank I also needs its spell)
    const char* name;    // "" none ("II" is shown), "Kaeshi"
    const char* says;    // what this rank does, for the page
    const char* sneak;   // the sneak.txt words it sets ("name value" lines), "" none
    const char* ki;      // the ki.txt words it sets, "" none
    int slots;           // loadout slots it adds
};

inline constexpr RankInfo R(uint8_t tier, bool built, const char* name, const char* says, const char* sneak = "",
                            const char* ki = "", int slots = 0) {
    return RankInfo{tier, built, name, says, sneak, ki, slots};
}

struct Node {
    const char* id;      // the art's spell id (hand_signs.txt's effect), or the skill's id
    const char* button;  // one word: its row on the page
    const char* name;
    const char* kanji;   // UTF-8, "" none
    School school;
    Kind kind;
    const char* says;    // one line: what it is
    int ranks;
    RankInfo rank[kMostRanks];
};

// The tree (docs/JUTSU-TREE.md 4.3), school by school, in the page's order.
inline constexpr Node kNodes[] = {
    // Combat 武. Also learned from the start, shown only: Mushin, Iai, Raiken, Kage-Kubi.
    {"urami", "Urami", "Urami", "\xE6\x80\xA8", School::Combat, Kind::Art,
     "Every enemy your blade cuts is marked. Mark three, and the grudge bursts on all of them at once. While it burns, enemies fall one strike sooner.", 3,
     {R(0, true, "", "A toggle: the blade burns with the onry\xC5\x8D's grudge."),
      R(2, true, "Tatari", "A burst passes one mark to the nearest enemy within 3 m."),
      R(3, true, "Onry\xC5\x8D-giri", "An Iai Flash or a Mushin cut on a marked enemy kills outright.")}},
    {"hara", "Hara", "Hara", "\xE8\x85\xB9", School::Combat, Kind::Skill, "A deeper breath: you hold more Ki.", 2,
     {R(1, true, "", "You hold 6 Ki, not 5.", "", "most 6\n"),
      R(2, true, "", "You hold 7 Ki.", "", "most 7\n")}},
    {"zanshin", "Zanshin", "Zanshin", "\xE6\xAE\x8B\xE5\xBF\x83", School::Combat, Kind::Skill,
     "Awareness after the cut: more Ki from parries and perfect dodges.", 2,
     {R(1, true, "", "Parries and perfect dodges give a quarter more Ki.", "",
        "gain perfect_parry 0.625\ngain perfect_dodge 0.5\ngain parry 0.125\n"),
      R(2, true, "", "Parries and perfect dodges give half as much Ki again.", "", "gain perfect_parry 0.75\ngain perfect_dodge 0.6\ngain parry 0.15\n")}},

    // Elements 天.
    {"onibi", "Onibi", "Onibi", "\xE9\xAC\xBC\xE7\x81\xAB", School::Elements, Kind::Art,
     "A ball of ghost fire burns in your hand; throw it and it homes in and burns.", 3,
     {R(0, true, "", "The fire in the hand, thrown as a kunai."),
      R(2, true, "H\xC5\x8Dka", "Every throw bursts: the fire spreads where it lands."),
      R(3, false, "Mitsu-bi", "Three wisps in a fan, each to its own enemy.")}},
    {"ikazuchi", "Ikazuchi", "Ikazuchi", "\xE9\x9B\xB7", School::Elements, Kind::Art,
     "Point: the sky answers with a bolt on that enemy.", 3,
     {R(0, true, "", "A bolt: two strikes' damage and a stun."),
      R(2, true, "Inazuma", "The bolt jumps to 2 more enemies within 6 m."),
      R(3, false, "Raik\xC5\x8D", "The onry\xC5\x8D follows the bolt: a dash-cut through the struck.")}},
    {"raiu", "Raiu", "Raiu", "\xE9\x9B\xB7\xE9\x9B\xA8", School::Elements, Kind::Skill,
     "While Mushin's storm rages, Ikazuchi costs 1 Ki less and always jumps.", 1,
     {R(2, false, "", "Ikazuchi in the storm: 1 Ki less, and it jumps.")}},

    // Spirit 霊.
    {"gofu", "Gofu", "Gofu", "\xE8\xAD\xB7\xE7\xAC\xA6", School::Spirit, Kind::Art,
     "Three talismans circle you; each takes one blow meant for you.", 3,
     {R(0, true, "", "3 talismans for 20 s; two hands, 5."),
      R(2, true, "Kaeshi", "An absorbed blow staggers its striker."),
      R(3, false, "Kekkai", "While it stands, arrows that would reach you are turned away.")}},
    {"hitodama", "Hitodama", "Hitodama", "\xE4\xBA\xBA\xE9\xAD\x82", School::Spirit, Kind::Art,
     "The souls around you come to the onry\xC5\x8D: a quarter of your health back.", 3,
     {R(0, true, "", "A quarter of your health over 1.5 s."),
      R(2, true, "Shiry\xC5\x8D", "More for every enemy slain near you in the last 30 s."),
      R(3, true, "Nagori", "After the heal, 1% a second for 15 s.")}},
    {"tsukumo", "Tsukumo", "Tsukumo", "\xE4\xBB\x98\xE5\x96\xAA", School::Spirit, Kind::Art,
     "Spectral kunai circle you and strike nearby enemies on their own.", 3,
     {R(0, true, "", "3 kunai for 30 s or 9 strikes."),
      R(2, true, "", "5 kunai always, striking every 0.8 s."),
      R(3, false, "Kakure-tsukumo", "They strike the unaware too, silently.")}},
    {"ghost_host", "Bunshin", "Bunshin", "\xE5\x88\x86\xE8\xBA\xAB", School::Spirit, Kind::Art,
     "A shadow double steps out beside you; your next strikes echo on the nearest other enemy.", 3,
     {R(0, true, "", "For 8 s, your next 3 strikes echo on another enemy within 6 m."),
      R(2, true, "Kasane", "4 echoes, and the double stays 10 s."),
      R(3, true, "Kage-uchi", "Each echo staggers the enemy it lands on, a boss never.")}},
    {"genjutsu", "Genjutsu", "Genjutsu", "\xE5\xB9\xBB\xE8\xA1\x93", School::Spirit, Kind::Art,
     "The next blow that would kill you swaps you with your killer.", 1,
     {R(0, true, "", "One killing blow turned on its striker.")}},
    {"inori", "Inori", "Inori", "\xE7\xA5\x88\xE3\x82\x8A", School::Spirit, Kind::Skill,
     "A prayer at rest: out of combat, Ki climbs back to 2, not 1.", 1,
     {R(1, true, "", "Out of combat, Ki climbs back to 2.", "", "regen_to 2\n")}},
    {"musubi", "Musubi", "Musubi", "\xE7\xB5\x90\xE3\x81\xB3", School::Spirit, Kind::Skill,
     "Bound hands: a two-hand cast costs x1.1, not x1.25.", 1,
     {R(2, false, "", "Two hands cost a tenth more, not a quarter.")}},
    {"kuji", "Kuji", "Kuji", "\xE4\xB9\x9D\xE5\xAD\x97", School::Spirit, Kind::Skill,
     "The nine syllables: a seventh loadout slot.", 1,
     {R(3, true, "", "One more slot on the loadout.", "", "", 1)}},

    // Stealth 影.
    {"sumigakure", "Sumigakure", "Sumigakure", "\xE5\xA2\xA8\xE9\x9A\xA0\xE3\x82\x8C", School::Stealth, Kind::Art,
     "The onry\xC5\x8D dissolves into ink: unseen by the unaware, lost in smoke by the rest.", 3,
     {R(0, true, "", "8 s of ink and a smoke bomb at your feet."),
      R(2, true, "Sumi-nagare", "14 s, and a sprint no longer ends it."),
      R(3, false, "Sumi-uchi", "The first strike from the ink is an assassination.")}},
    {"kagefumi", "Kagefumi", "Kagefumi", "\xE5\xBD\xB1\xE8\xB8\x8F\xE3\x81\xBF", School::Stealth, Kind::Art,
     "Point to a spot within 8 m: you are there, silently.", 3,
     {R(1, true, "", "One silent step to where you point."),
      R(2, false, "", "14 m; behind an unaware enemy, the assassination is ready at once."),
      R(3, false, "", "Two steps in one cast.")}},
    {"reigan", "Reigan", "Reigan", "\xE9\x9C\x8A\xE7\x9C\xBC", School::Stealth, Kind::Art,
     "For a breath, every enemy near glows through wood and stone.", 3,
     {R(1, true, "", "15 s: enemies within 40 m, coloured by what they know."),
      R(2, false, "", "Each enemy's sight drawn on the ground."),
      R(3, false, "", "A toggle while crouched.")}},
    {"nukegara", "Nukegara", "Nukegara", "\xE6\x8A\x9C\xE3\x81\x91\xE6\xAE\xBB", School::Stealth, Kind::Art,
     "The onry\xC5\x8D steps out of its own shape; they strike the empty shell.", 3,
     {R(1, true, "", "A husk stays behind for 8 s and draws them."),
      R(2, false, "Kodama", "Cast where you point: an echo draws them to look."),
      R(3, false, "", "Two husks.")}},
    {"shijima", "Shijima", "Shijima", "\xE9\x9D\x99\xE5\xAF\x82", School::Stealth, Kind::Art,
     "For a while the onry\xC5\x8D makes no sound the living can hear.", 3,
     {R(1, true, "", "30 s unheard (two hands only)."),
      R(2, false, "", "A kill in the silence does not alert the group."),
      R(3, false, "", "45 s.")}},
    {"nukiashi", "Nukiashi", "Nukiashi", "\xE6\x8A\x9C\xE3\x81\x8D\xE8\xB6\xB3", School::Stealth, Kind::Skill,
     "Quieter steps: creeping and crouched, you are noticed less.", 2,
     {R(1, true, "", "Creeping x0.32 (not 0.40), crouched x0.25 (not 0.30).", "notice_creep 0.32\nnotice 0.25\n"),
      R(2, true, "", "Creeping x0.25, crouched x0.20, walking x0.45.",
        "notice_creep 0.25\nnotice 0.20\nnotice_stand 0.45\n")}},
    {"kagebashiri", "Kagebashiri", "Kagebashiri", "\xE5\xBD\xB1\xE8\xB5\xB0\xE3\x82\x8A", School::Stealth, Kind::Skill,
     "Quiet at a faster pace.", 1,
     {R(1, true, "", "A creep counts up to 200 cm/s (not 150); a crouched run is noticed x0.8 less.",
        "creep_speed 200\ncrouch_run 0.8\n")}},
    {"kakure", "Kakure", "Kakure", "\xE9\x9A\xA0\xE3\x82\x8C", School::Stealth, Kind::Skill,
     "Deeper cover: in tall grass and ducked low, you are noticed less.", 2,
     {R(1, true, "", "Cover x0.40 (not 0.50); ducked low x0.60 (not 0.70).", "notice_cover 0.40\nnotice_duck 0.60\n"),
      R(2, true, "", "Cover x0.30; ducked low x0.50, from 30% down.",
        "notice_cover 0.30\nnotice_duck 0.50\nduck_share 0.30\n")}},
    {"kagenote", "Kagenote", "Kagenote", "\xE5\xBD\xB1\xE3\x81\xAE\xE6\x89\x8B", School::Stealth, Kind::Skill,
     "A longer reach for assassinations from behind.", 2,
     {R(1, true, "", "The neck within 20 cm more from behind (not 10).", "behind_reach 20\n"),
      R(2, true, "", "30 cm more from behind.", "behind_reach 30\n")}},
    {"kasumi", "Kasumi", "Kasumi", "\xE9\x9C\x9E", School::Stealth, Kind::Skill,
     "A haze: a grace before each enemy's meter fills.", 1,
     {R(2, true, "", "Each enemy's meter fills at half speed for the first second they notice you.",
        "grace 1.0\ngrace_scale 0.5\n")}},
    {"mimi", "Mimi", "Mimi", "\xE8\x80\xB3", School::Stealth, Kind::Skill,
     "Sharp ears: an earlier warning buzz.", 1,
     {R(1, true, "", "The buzz when a meter passes 0.15 (not 0.25), every 2 s (not 4).", "tell_at 0.15\ntell_gap 2\n")}},

    // Outside the tree: found, not learned (JutsuLoadout.h found).
    {"kanashibari", "Shura", "Shurad\xC5\x8D: Kanashibari", "", School::None, Kind::Secret,
     "A secret jutsu. Find its sign.", 1, {R(0, true, "", "")}},
};
inline constexpr int kNodeCount = static_cast<int>(sizeof(kNodes) / sizeof(kNodes[0]));

// The combat abilities every player has, shown in the Combat school (not nodes: never bought).
inline constexpr const char* kAlsoCombat = "Also yours: Mushin, Iai, Raiken, Kage-Kubi.";

inline const Node* NodeOf(const std::string& id) {
    for (const Node& n : kNodes) {
        if (id == n.id) return &n;
    }
    return nullptr;
}

inline const RankInfo* RankAt(const Node& n, int rank) {
    return rank >= 1 && rank <= n.ranks && rank <= kMostRanks ? &n.rank[rank - 1] : nullptr;
}

// The ranks learned from the start (tier 0, in order).
inline int BaseRank(const Node& n) {
    int r = 0;
    while (r < n.ranks && n.rank[r].tier == 0) ++r;
    return n.kind == Kind::Secret ? 0 : r;
}

inline double CostOf(const Node& n, int rank) {
    const RankInfo* r = RankAt(n, rank);
    return r && r->tier < kTiers ? static_cast<double>(kTierCost[r->tier]) : 0.0;
}

// "II", "III" (rank 1 is the art itself: "I").
inline const char* Roman(int rank) {
    switch (rank) {
        case 1: return "I";
        case 2: return "II";
        case 3: return "III";
        default: return "?";
    }
}

// The spell of an art or the secret (its id is the spell's). False: a skill.
inline bool SpellFor(const Node& n, jutsu::Spell* out) {
    return n.kind != Kind::Skill && jutsu::SpellOfId(n.id, out);
}

// The code that casts it in this build (JutsuArts.h), nullptr: none yet.
inline const jutsu::Art* ArtOf(const Node& n) {
    jutsu::Spell s = jutsu::Spell::Count;
    return SpellFor(n, &s) ? jutsu::Arts().Of(s) : nullptr;
}

// The node of a spell; nullptr: none (the guide).
inline const Node* NodeOfSpell(jutsu::Spell s) { return NodeOf(jutsu::SpellId(s)); }

// Rank `rank` of `n` can be had in this build: its effect is built, and an art has code to cast it (its
// own for II and III: a stand-in has none of them).
inline bool Built(const Node& n, int rank) {
    const RankInfo* r = RankAt(n, rank);
    if (!r || !r->built) return false;
    const jutsu::Art* art = ArtOf(n);
    return n.kind == Kind::Skill || (art && (rank <= 1 || !art->interim));
}

// --- Deeds and Tama -----------------------------------------------------------------------------

enum class Deed : uint8_t {
    Kill, Assassination, StandoffWin, Elite, Camp, Fortress, Village, Raid, Reward, Count
};
inline constexpr int kDeeds = static_cast<int>(Deed::Count);

inline const char* DeedId(Deed d) {
    switch (d) {
        case Deed::Kill: return "kill";
        case Deed::Assassination: return "assassination";
        case Deed::StandoffWin: return "standoff_win";
        case Deed::Elite: return "elite";
        case Deed::Camp: return "camp";
        case Deed::Fortress: return "fortress";
        case Deed::Village: return "village";
        case Deed::Raid: return "raid";
        case Deed::Reward: return "reward";
        default: return "?";
    }
}

inline const char* DeedName(Deed d) {
    switch (d) {
        case Deed::Kill: return "a kill";
        case Deed::Assassination: return "an assassination";
        case Deed::StandoffWin: return "a standoff won";
        case Deed::Elite: return "an elite down";
        case Deed::Camp: return "a camp freed";
        case Deed::Fortress: return "a fortress freed";
        case Deed::Village: return "a village freed";
        case Deed::Raid: return "a raid held";
        case Deed::Reward: return "a reward found";
        default: return "?";
    }
}

inline double DefaultGain(Deed d) {
    switch (d) {
        case Deed::Kill: return 0.02;
        case Deed::Assassination: return 0.10;
        case Deed::StandoffWin: return 0.25;
        case Deed::Elite: return 0.50;
        case Deed::Camp: return 1.0;
        case Deed::Fortress: return 2.0;
        case Deed::Village: return 1.0;
        case Deed::Raid: return 0.50;
        case Deed::Reward: return 0.50;
        default: return 0.0;
    }
}

inline bool DeedOfId(const std::string& id, Deed* out) {
    for (int i = 0; i < kDeeds; ++i) {
        if (id == DeedId(static_cast<Deed>(i))) {
            if (out) *out = static_cast<Deed>(i);
            return true;
        }
    }
    return false;
}

// A kill the mod saw (RealHit.cpp KiKill's `how`): an assassination (the tanto's, the game's,
// Kage-Kubi's cut) or a kill.
inline Deed KillDeed(const char* how) {
    const std::string h = how ? how : "";
    if (h.find("assassination") != std::string::npos || h.find("Kage-Kubi") != std::string::npos) {
        return Deed::Assassination;
    }
    return Deed::Kill;
}

// A move of the territory book (Territory.h Listen): the deed it is, if any. A camp, a fortress or a
// village freed from the enemy; a raid beaten. Not a deed: a raid that fizzled, one a load reset
// (Raids.h), anything lost.
inline bool DeedOfMove(const territory::Change& c, territory::Kind kind, Deed* out) {
    if (c.to != territory::State::Freed) return false;
    if (c.from == territory::State::Raided) {
        *out = Deed::Raid;
        return c.why == "raid beaten";
    }
    switch (kind) {
        case territory::Kind::Camp: *out = Deed::Camp; return true;
        case territory::Kind::Fortress: *out = Deed::Fortress; return true;
        case territory::Kind::Village: *out = Deed::Village; return true;
        default: return false;
    }
}

// The game's reward cards (screens 83 and 85) are not only finds: in the logs of 2026-12-17 (bouts
// 368 to 370: 12 cards, 46 kills) every one was a fight's own small reward, up at its last kill (11
// within 0.8 s, one 16 s after), and at 0.5 each they would have paid six times what the kills did.
// So a card counts as a find only with no kill and no fight in the last kFightRewardMs.
inline constexpr uint64_t kFightRewardMs = 30000;
inline bool CardIsFind(uint64_t now, uint64_t lastFightMs) {
    return lastFightMs == 0 || (now >= lastFightMs && now - lastFightMs >= kFightRewardMs);
}

// --- The switch -------------------------------------------------------------------------------

inline constexpr double kMostStart = 100.0;
inline constexpr double kMostRate = 10.0;
inline constexpr double kMostGain = 10.0;

struct Settings {
    bool on = false;
    bool all = false;
    double start = 0.0;
    double rate = 1.0;
    double gains[kDeeds] = {};
    bool respecAnywhere = false;
    bool banner = true;
    int unknown = 0;
    std::string firstBad;
    Settings() {
        for (int i = 0; i < kDeeds; ++i) gains[i] = DefaultGain(static_cast<Deed>(i));
    }
    double gain(Deed d) const { return d < Deed::Count ? gains[static_cast<int>(d)] : 0.0; }
};

inline bool Num(const std::string& w, double lo, double hi, double* out) {
    char* end = nullptr;
    const double v = std::strtod(w.c_str(), &end);
    if (w.empty() || end != w.c_str() + w.size() || !std::isfinite(v) || v < lo || v > hi) return false;
    *out = v;
    return true;
}

// The switch's text; `there`: the file is there.
inline Settings ParseSettings(bool there, const std::string& text) {
    Settings s;
    s.on = there;
    size_t at = 0;
    while (at <= text.size()) {
        size_t end = text.find('\n', at);
        if (end == std::string::npos) end = text.size();
        std::string line = text.substr(at, end - at);
        at = end + 1;
        const size_t hash = line.find('#');
        if (hash != std::string::npos) line.resize(hash);
        const std::vector<std::string> w = jutsu::Words(line);
        for (size_t i = 0; i < w.size(); ++i) {
            double v = 0.0;
            Deed d = Deed::Count;
            if (w[i] == "on") continue;
            if (w[i] == "off") {
                s.on = false;
                continue;
            }
            if (w[i] == "all") {
                s.all = true;
                continue;
            }
            if (w[i] == "no_banner") {
                s.banner = false;
                continue;
            }
            if (w[i] == "start" && i + 1 < w.size() && Num(w[i + 1], 0.0, kMostStart, &v)) {
                s.start = v;
                ++i;
                continue;
            }
            if (w[i] == "rate" && i + 1 < w.size() && Num(w[i + 1], 0.0, kMostRate, &v)) {
                s.rate = v;
                ++i;
                continue;
            }
            if (w[i] == "gain" && i + 2 < w.size() && DeedOfId(w[i + 1], &d) && Num(w[i + 2], 0.0, kMostGain, &v)) {
                s.gains[static_cast<int>(d)] = v;
                i += 2;
                continue;
            }
            if (w[i] == "respec" && i + 1 < w.size() && w[i + 1] == "anywhere") {
                s.respecAnywhere = true;
                ++i;
                continue;
            }
            if (s.unknown++ == 0) s.firstBad = w[i];
        }
    }
    if (!s.on) s.all = false;  // no tree: nothing to learn
    return s;
}

// --- The player's state -------------------------------------------------------------------------

struct State {
    double tama = 0.0;    // to spend
    double earned = 0.0;  // ever earned
    // Bought ranks by node id (tier 0 is implied, never here). Ids this build does not know are
    // kept as they are (a newer build's art survives an older build) and not used.
    std::map<std::string, int> learned;
    std::vector<std::string> gifts;            // "first-run"
    std::map<std::string, long long> sources;  // deeds counted, by DeedId (for tuning)
};

inline bool HasWord(const std::vector<std::string>& list, const std::string& w) {
    for (const std::string& x : list) {
        if (x == w) return true;
    }
    return false;
}

inline int Stored(const State& st, const Node& n) {
    const auto it = st.learned.find(n.id);
    if (it == st.learned.end()) return 0;
    const int r = it->second;
    return r < 0 ? 0 : r > n.ranks ? n.ranks : r;
}

// --- A rank given free: a class's starting jutsu (Classes.h ClassInfo::gift, docs/CLASSES.md) ---
// One a save, kept in the gifts list as "class:<class id>:<node id>:<rank>" (so the save's format is
// the same, and an older build keeps the word without using it). A given rank is the node's from then
// on: never paid for, so never counted as spent and never given back by a respec (it stays).

inline constexpr const char* kGiftClassPrefix = "class:";

struct RankGift {
    std::string from;  // the class's id ("yaiba")
    std::string id;    // the node's id ("urami")
    int rank = 0;
};

inline std::string RankGiftWord(const std::string& from, const std::string& id, int rank) {
    return std::string(kGiftClassPrefix) + from + ":" + id + ":" + std::to_string(rank);
}

// "class:yaiba:urami:2". False: not a class gift (or not one that makes sense).
inline bool ParseRankGift(const std::string& w, RankGift* out) {
    const size_t pre = std::char_traits<char>::length(kGiftClassPrefix);
    if (w.compare(0, pre, kGiftClassPrefix) != 0) return false;
    const size_t a = w.find(':', pre);
    const size_t b = a == std::string::npos ? std::string::npos : w.find(':', a + 1);
    if (b == std::string::npos || a == pre || b == a + 1 || b + 2 != w.size()) return false;
    const char r = w[b + 1];
    if (r < '1' || r > '0' + kMostRanks) return false;
    if (out) {
        out->from = w.substr(pre, a - pre);
        out->id = w.substr(a + 1, b - a - 1);
        out->rank = r - '0';
    }
    return true;
}

// The save's class gift, when one was given (any class). True and `*out`.
inline bool ClassGiftOf(const State& st, RankGift* out) {
    for (const std::string& w : st.gifts) {
        if (ParseRankGift(w, out)) return true;
    }
    return false;
}

// The rank of `n` given free (0 none).
inline int GivenRank(const State& st, const Node& n) {
    int most = 0;
    RankGift g;
    for (const std::string& w : st.gifts) {
        if (ParseRankGift(w, &g) && g.id == n.id && g.rank > most) most = g.rank;
    }
    return most > n.ranks ? n.ranks : most;
}

// The rank of `n` now: `all` every rank; no tree (off) every art's first rank and no skill; else
// what was bought or given, and tier 0 always. The secret is the loadout's (found).
inline int RankOf(const State& st, const Settings& s, const Node& n) {
    if (n.kind == Kind::Secret) return 0;
    if (!s.on) return n.kind == Kind::Art ? 1 : 0;
    if (s.all) return n.ranks;
    const int base = BaseRank(n);
    const int bought = Stored(st, n);
    const int given = GivenRank(st, n);
    const int most = bought > given ? bought : given;
    return most > base ? most : base;
}

inline int RankOf(const State& st, const Settings& s, const std::string& id) {
    const Node* n = NodeOf(id);
    return n ? RankOf(st, s, *n) : 0;
}

// What was spent on `n` (its bought ranks over tier 0 and over a rank given free).
inline double SpentOn(const State& st, const Node& n) {
    double sum = 0.0;
    const int r = Stored(st, n);
    for (int i = GivenRank(st, n) + 1; i <= r; ++i) sum += CostOf(n, i);
    return sum;
}

inline double Spent(const State& st) {
    double sum = 0.0;
    for (const Node& n : kNodes) sum += SpentOn(st, n);
    return sum;
}

inline double SpentIn(const State& st, School school) {
    double sum = 0.0;
    for (const Node& n : kNodes) {
        if (n.school == school) sum += SpentOn(st, n);
    }
    return sum;
}

// Why a rank cannot be had now.
enum class Why : uint8_t { Ok, Unknown, Secret, TreeOff, All, Max, NotBuilt, NeedSpent, NeedSchool, NoTama };

inline const char* WhyName(Why w) {
    switch (w) {
        case Why::Ok: return "learnable";
        case Why::Unknown: return "not a node of the tree";
        case Why::Secret: return "a secret: found, not learned";
        case Why::TreeOff: return "skill_tree.txt is off (every art is yours)";
        case Why::All: return "skill_tree.txt all (everything learned)";
        case Why::Max: return "every rank learned";
        case Why::NotBuilt: return "coming later";
        case Why::NeedSpent: return "tier 2 needs 3 Tama spent first";
        case Why::NeedSchool: return "tier 3 needs 6 Tama spent in its school first";
        case Why::NoTama: return "not enough Tama";
    }
    return "?";
}

// The next rank of a node, and whether it can be bought now.
struct Offer {
    Why why = Why::Unknown;
    int rank = 0;       // the rank offered (0 none)
    int tier = 0;
    double cost = 0.0;
    double have = 0.0;  // NeedSpent: spent in all; NeedSchool: spent in the school; NoTama: Tama
};

inline Offer NextOf(const State& st, const Settings& s, const Node& n) {
    Offer o;
    if (n.kind == Kind::Secret) {
        o.why = Why::Secret;
        return o;
    }
    if (!s.on) {
        o.why = Why::TreeOff;
        return o;
    }
    if (s.all) {
        o.why = Why::All;
        return o;
    }
    const int now = RankOf(st, s, n);
    if (now >= n.ranks) {
        o.why = Why::Max;
        return o;
    }
    o.rank = now + 1;
    const RankInfo& r = n.rank[now];
    o.tier = r.tier;
    o.cost = CostOf(n, o.rank);
    if (!Built(n, o.rank)) {
        o.why = Why::NotBuilt;
        return o;
    }
    if (r.tier >= 2 && Spent(st) + kSlack < kTier2Spent) {
        o.why = Why::NeedSpent;
        o.have = Spent(st);
        return o;
    }
    if (r.tier >= 3 && SpentIn(st, n.school) + kSlack < kTier3School) {
        o.why = Why::NeedSchool;
        o.have = SpentIn(st, n.school);
        return o;
    }
    if (st.tama + kSlack < o.cost) {
        o.why = Why::NoTama;
        o.have = st.tama;
        return o;
    }
    o.why = Why::Ok;
    return o;
}

// Buys the next rank of `id`: Tama spent, the rank kept. The offer says what happened.
inline Offer Learn(State* st, const Settings& s, const std::string& id) {
    const Node* n = NodeOf(id);
    if (!n) return Offer{};
    const Offer o = NextOf(*st, s, *n);
    if (o.why != Why::Ok) return o;
    st->tama -= o.cost;
    if (st->tama < 0.0) st->tama = 0.0;
    st->learned[n->id] = o.rank;
    return o;
}

// Every Tama spent back; tier 0 and a class's starting jutsu stay (they were never bought). Ids this build does not know are
// left as they are. Returns the Tama given back.
inline double Respec(State* st) {
    double back = 0.0;
    for (const Node& n : kNodes) {
        back += SpentOn(*st, n);
        st->learned.erase(n.id);
    }
    st->tama += back;
    if (st->tama > kMostTama) st->tama = kMostTama;
    return back;
}

// Respec may go now: something was spent, and out of combat (or `respec anywhere`).
inline bool CanRespec(const State& st, const Settings& s, bool calm, std::string* why) {
    if (!s.on || s.all) {
        if (why) *why = s.on ? "skill_tree.txt all: nothing was bought" : "skill_tree.txt is off";
        return false;
    }
    if (Spent(st) < kSlack) {
        if (why) *why = "nothing spent yet";
        return false;
    }
    if (!calm && !s.respecAnywhere) {
        if (why) *why = "not in a fight: no aware enemy for 10 s";
        return false;
    }
    if (why) why->clear();
    return true;
}

// The loadout's slots: `base` (jutsu_loadout.txt's) and what the learned ranks add (Kuji).
inline int ExtraSlots(const State& st, const Settings& s) {
    int extra = 0;
    for (const Node& n : kNodes) {
        const int r = RankOf(st, s, n);
        for (int i = 1; i <= r; ++i) extra += n.rank[i - 1].slots;
    }
    return extra;
}

// An art's spell may be equipped: its node is learned (a spell of no node, the guide, always).
inline bool SpellLearned(const State& st, const Settings& s, jutsu::Spell spell) {
    const Node* n = NodeOfSpell(spell);
    if (!n || n->kind == Kind::Secret) return true;
    return RankOf(st, s, *n) >= 1;
}

// The spells not learned now (for the loadout to take off).
inline std::vector<jutsu::Spell> NotLearned(const State& st, const Settings& s) {
    std::vector<jutsu::Spell> out;
    for (int i = 0; i < jutsu::kSpells; ++i) {
        const jutsu::Spell spell = static_cast<jutsu::Spell>(i);
        if (!SpellLearned(st, s, spell)) out.push_back(spell);
    }
    return out;
}

// Counts for the page and the log.
struct Counts {
    int arts = 0, artsOf = 0;
    int upgrades = 0, upgradesOf = 0;
    int skills = 0, skillsOf = 0;
};

inline Counts CountsOf(const State& st, const Settings& s) {
    Counts c;
    for (const Node& n : kNodes) {
        const int r = RankOf(st, s, n);
        if (n.kind == Kind::Art) {
            ++c.artsOf;
            c.arts += r >= 1 && Built(n, 1) ? 1 : 0;
            c.upgradesOf += n.ranks - 1;
            c.upgrades += r > 1 ? r - 1 : 0;
        } else if (n.kind == Kind::Skill) {
            ++c.skillsOf;
            c.skills += r >= 1 ? 1 : 0;
        }
    }
    return c;
}

// For the log: "urami, onibi, ..." (learned arts), "nukiashi 2, mimi 1" (bought ranks).
inline std::string LearnedText(const State& st, const Settings& s, Kind kind) {
    std::string out;
    for (const Node& n : kNodes) {
        if (n.kind != kind) continue;
        const int r = RankOf(st, s, n);
        if (r < 1) continue;
        out += (out.empty() ? "" : ", ") + std::string(n.id);
        if (n.ranks > 1) out += " " + std::to_string(r);
    }
    return out.empty() ? "none" : out;
}

// A deed's Tama: the rate's share added, counted. Returns what was added.
inline double Gain(State* st, const Settings& s, Deed d) {
    if (d >= Deed::Count) return 0.0;
    double add = s.gain(d) * s.rate;
    if (!(add > 0.0) || !std::isfinite(add)) add = 0.0;
    if (st->tama + add > kMostTama) add = kMostTama - st->tama;
    if (add < 0.0) add = 0.0;
    st->tama += add;
    st->earned += add;
    if (st->earned > kMostTama * 100.0) st->earned = kMostTama * 100.0;
    ++st->sources[DeedId(d)];
    return add;
}

inline constexpr const char* kGiftFirstRun = "first-run";

// A state with no record anywhere: the first run's gift (skill_tree.txt start), once. True if new.
inline bool FirstRun(State* st, const Settings& s) {
    if (HasWord(st->gifts, kGiftFirstRun)) return false;
    st->gifts.push_back(kGiftFirstRun);
    st->tama += s.start;
    st->earned += s.start;
    return true;
}

// A class's starting jutsu (Classes.h ClassInfo::gift): what giving it did.
enum class GiftHow : uint8_t {
    Given,     // learned now, free: the gift word kept in the save
    Already,   // this save's class gift was given before (to this class or another): nothing more
    Owned,     // the rank is learned already (bought): nothing changes, nothing kept
    TreeOff,   // skill_tree.txt off: every art is the player's, nothing to give
    All,       // skill_tree.txt all: everything learned
    NotBuilt,  // the rank cannot be had in this build
    Unknown,   // not a node and rank of the tree
};

inline const char* GiftHowName(GiftHow h) {
    switch (h) {
        case GiftHow::Given: return "given";
        case GiftHow::Already: return "this save's class gift was already given";
        case GiftHow::Owned: return "already learned: nothing changes";
        case GiftHow::TreeOff: return "skill_tree.txt is off (every art is yours)";
        case GiftHow::All: return "skill_tree.txt all (everything learned)";
        case GiftHow::NotBuilt: return "coming later in this build";
        case GiftHow::Unknown: return "not a node and rank of the tree";
    }
    return "?";
}

// The ranks of `n` bought over rank `free` (one that cost nothing) given back for what they cost, and
// the node back to what it was before any was bought. Returns the Tama given back.
inline double PayBack(State* st, const Node& n, int free) {
    double back = 0.0;
    for (int i = free + 1; i <= Stored(*st, n); ++i) back += CostOf(n, i);
    st->learned.erase(n.id);
    st->tama += back;
    if (st->tama > kMostTama) st->tama = kMostTama;
    return back;
}

// A save whose class gift was taken off while a rank bought over it was kept (the builds before
// 2026-12-22): that node counts its given rank as bought. Every Tama had is earned or was spent, so
// the Tama and the spent together over the earned are exactly such ranks' cost, or it is not this.
// `gifts`: the classes' (their node and rank). Put right as ClearClassGift does now: what was paid
// goes back. Returns what was put right ("" nothing).
inline std::string RepairClearedGifts(State* st, const std::vector<RankGift>& gifts) {
    constexpr double kNear = 0.01;  // the file's four decimals, saved many times
    double over = st->tama + Spent(*st) - st->earned;
    std::vector<std::pair<const Node*, int>> found;
    for (const RankGift& g : gifts) {
        const Node* n = NodeOf(g.id);
        if (!n || GivenRank(*st, *n) > 0 || Stored(*st, *n) <= g.rank) continue;
        double free = 0.0;
        for (int i = 1; i <= g.rank; ++i) free += CostOf(*n, i);
        if (free < kNear || over < free - kNear) continue;
        over -= free;
        found.push_back({n, g.rank});
    }
    if (found.empty() || std::fabs(over) > kNear) return "";
    std::string said;
    for (const auto& [n, rank] : found) {
        said += (said.empty() ? "" : ", ") + std::string(n->id) + " " + Roman(Stored(*st, *n));
        PayBack(st, *n, rank);
    }
    return said;
}

// A new save begun (a new game's spirit start) on a state carried from the last one: its class gift is
// taken off (the rank with it), so the new save's own comes with its class. Returns what was taken
// ("" none). A rank bought over the given one goes back too, for what it cost: kept, it would count
// the given rank as bought, and a respec would pay Tama nobody spent. `*back`: the Tama given back.
inline std::string ClearClassGift(State* st, double* back = nullptr) {
    std::string gone;
    double sum = 0.0;
    RankGift g;
    for (const std::string& w : st->gifts) {
        const Node* n = ParseRankGift(w, &g) ? NodeOf(g.id) : nullptr;
        if (n && Stored(*st, *n) > GivenRank(*st, *n)) sum += PayBack(st, *n, GivenRank(*st, *n));
    }
    if (back) *back = sum;
    for (size_t i = 0; i < st->gifts.size();) {
        if (ParseRankGift(st->gifts[i], nullptr)) {
            gone += (gone.empty() ? "" : ", ") + st->gifts[i];
            st->gifts.erase(st->gifts.begin() + static_cast<std::ptrdiff_t>(i));
        } else {
            ++i;
        }
    }
    return gone;
}

// Whether the class's starting jutsu may be given now: a save is in play (`saveKnown`: the game read
// or wrote a slot, or a new game's spirit start came; `feedSeen` false: the slots cannot be seen, so
// play alone says so) and the play view is up. At the start the class is the last look's and the state
// the last save's: given there, the banner and the chime came at the title, then again after the load.
inline bool GiftMoment(bool saveKnown, bool feedSeen, bool play) { return play && (saveKnown || !feedSeen); }

// What giving class `from` its starting jutsu (`id` at `rank`) would do now; `*before` the save's
// gift when it was given already.
inline GiftHow ClassGiftCheck(const State& st, const Settings& s, const std::string& id, int rank,
                              RankGift* before = nullptr) {
    if (!s.on) return GiftHow::TreeOff;
    if (s.all) return GiftHow::All;
    if (ClassGiftOf(st, before)) return GiftHow::Already;
    const Node* n = NodeOf(id);
    if (!n || n->kind == Kind::Secret || rank < 1 || rank > n->ranks) return GiftHow::Unknown;
    for (int r = BaseRank(*n) + 1; r <= rank; ++r) {
        if (!Built(*n, r)) return GiftHow::NotBuilt;
    }
    if (RankOf(st, s, *n) >= rank) return GiftHow::Owned;
    return GiftHow::Given;
}

// Gives the class's starting jutsu through the tree: the rank learned, no Tama spent and no tier's
// gate asked (it is a gift), once a save. Anything but Given leaves `*st` as it was.
inline GiftHow GiveClassGift(State* st, const Settings& s, const std::string& from, const std::string& id, int rank,
                             RankGift* before = nullptr) {
    const GiftHow h = ClassGiftCheck(*st, s, id, rank, before);
    if (h == GiftHow::Given) st->gifts.push_back(RankGiftWord(from, id, rank));
    return h;
}

// "3.42"
inline std::string TamaText(double t) {
    char b[32];
    std::snprintf(b, sizeof(b), "%.2f", std::isfinite(t) ? t : 0.0);
    return b;
}

// "Tama 3 (the next at 42%)"
inline std::string TamaLine(double t) {
    if (!std::isfinite(t) || t < 0.0) t = 0.0;
    const double whole = std::floor(t + kSlack);
    int part = static_cast<int>((t - whole) * 100.0 + 0.5);
    if (part > 99) part = 99;
    if (part < 0) part = 0;
    char b[64];
    std::snprintf(b, sizeof(b), "Tama %.0f (the next at %d%%)", whole, part);
    return b;
}

// --- The Tama banner ----------------------------------------------------------------------------
// Quiet: never in a fight (nor for kBannerCalmMs after it), and what was earned meanwhile is one
// banner ("Tama +0.36: 3.42 (9 deeds)"), at most one every kBannerGapMs. A gain under kBannerLeast (a
// kill or two) waits for more, unless it reached a whole Tama.

inline constexpr uint64_t kBannerGapMs = 15000;
inline constexpr uint64_t kBannerCalmMs = 4000;
inline constexpr double kBannerLeast = 0.10;

class TamaBanner {
public:
    void Note(double added, const std::string& what, double tamaNow) {
        if (!(added > 0.0)) return;
        if (!pending_) startTama_ = tamaNow - added;
        pending_ += added;
        ++deeds_;
        what_ = what;
    }
    // A banner to show now: true with its text.
    bool Due(uint64_t now, bool fight, double tamaNow, std::string* text) {
        if (fight) fightAt_ = now ? now : 1;
        if (!(pending_ > 0.0) || fight) return false;
        if (fightAt_ && now - fightAt_ < kBannerCalmMs) return false;
        if (shownAt_ && now >= shownAt_ && now - shownAt_ < kBannerGapMs) return false;
        const bool whole = std::floor(tamaNow + kSlack) > std::floor(startTama_ + kSlack);
        if (!whole && pending_ + kSlack < kBannerLeast) return false;
        char b[160];
        if (deeds_ == 1 && !what_.empty()) {
            std::snprintf(b, sizeof(b), "Tama +%.2f: %s (%s)", pending_, TamaText(tamaNow).c_str(), what_.c_str());
        } else {
            std::snprintf(b, sizeof(b), "Tama +%.2f: %s (%d deeds)", pending_, TamaText(tamaNow).c_str(), deeds_);
        }
        *text = b;
        if (whole) *text += ". A new Tama to spend";
        pending_ = 0.0;
        deeds_ = 0;
        what_.clear();
        shownAt_ = now ? now : 1;
        return true;
    }
    bool pending() const { return pending_ > 0.0; }

private:
    double pending_ = 0.0;
    double startTama_ = 0.0;
    int deeds_ = 0;
    std::string what_;
    uint64_t shownAt_ = 0;
    uint64_t fightAt_ = 0;
};

// --- The words the skills set (sneak.txt, ki.txt) -----------------------------------------------

enum class File : uint8_t { Sneak, Ki };

// A line's key: its first word, lower case ('=' and ':' as spaces for sneak.txt); for ki.txt's
// gain, cost and cooldown, the first two ("gain perfect_parry").
inline std::string KeyOf(std::string line, File f) {
    const size_t cut = line.find_first_of(f == File::Sneak ? "#;" : "#");
    if (cut != std::string::npos) line.resize(cut);
    for (char& c : line) {
        if (c >= 'A' && c <= 'Z') c = static_cast<char>(c - 'A' + 'a');
        if (c == '\t' || c == '\r' || c == ',' || (f == File::Sneak && (c == '=' || c == ':'))) c = ' ';
    }
    const std::vector<std::string> w = jutsu::Words(line);
    if (w.empty()) return "";
    if (f == File::Ki && (w[0] == "gain" || w[0] == "cost" || w[0] == "cooldown") && w.size() >= 2) {
        return w[0] + " " + w[1];
    }
    return w[0];
}

inline std::vector<std::string> KeysOf(const std::string& text, File f) {
    std::vector<std::string> out;
    size_t at = 0;
    while (at <= text.size()) {
        size_t end = text.find('\n', at);
        if (end == std::string::npos) end = text.size();
        const std::string key = KeyOf(text.substr(at, end - at), f);
        at = end + 1;
        if (!key.empty() && !HasWord(out, key)) out.push_back(key);
    }
    return out;
}

// The lines the learned skills add to `file` after the player's `text` (each skill's highest
// rank's words), less the words the player's text names (the player's file wins). `kept`: those
// left to the player's file, for the log.
inline std::string TreeWords(const State& st, const Settings& s, File f, const std::string& text,
                             std::string* kept = nullptr) {
    if (kept) kept->clear();
    if (!s.on) return "";
    const std::vector<std::string> named = KeysOf(text, f);
    std::string out;
    for (const Node& n : kNodes) {
        if (n.kind != Kind::Skill) continue;
        const int r = RankOf(st, s, n);
        if (r < 1 || !Built(n, r)) continue;
        const char* words = f == File::Sneak ? n.rank[r - 1].sneak : n.rank[r - 1].ki;
        if (!words || !*words) continue;
        const std::string all = words;
        size_t at = 0;
        while (at < all.size()) {
            size_t end = all.find('\n', at);
            if (end == std::string::npos) end = all.size();
            const std::string line = all.substr(at, end - at);
            at = end + 1;
            const std::string key = KeyOf(line, f);
            if (key.empty()) continue;
            if (HasWord(named, key)) {
                if (kept) *kept += (kept->empty() ? "" : ", ") + key;
                continue;
            }
            out += line + "\n";
        }
    }
    return out;
}

// "notice_creep 0.32, notice 0.25" from a rank's words.
inline std::string WordsText(const char* words) {
    std::string out;
    for (const char* p = words ? words : ""; *p; ++p) {
        if (*p == '\n') {
            if (p[1]) out += ", ";
        } else {
            out += *p;
        }
    }
    return out;
}

// --- The save (tsushimavr_skills.json) ----------------------------------------------------------

namespace detail {
inline std::string Quote(const std::string& s) {
    std::string out = "\"";
    for (const char c : s) {
        if (c == '"' || c == '\\') {
            out += '\\';
            out += c;
        } else if (static_cast<unsigned char>(c) < 0x20) {
            out += ' ';
        } else {
            out += c;
        }
    }
    return out + "\"";
}

inline std::string Number(double v) {
    if (!std::isfinite(v)) v = 0.0;
    char b[48];
    std::snprintf(b, sizeof(b), "%.4f", v);
    std::string s = b;
    while (s.size() > 1 && s.back() == '0') s.pop_back();
    if (!s.empty() && s.back() == '.') s.pop_back();
    if (s == "-0") s = "0";
    return s;
}

inline std::string List(const std::vector<std::string>& l) {
    std::string out = "[";
    for (size_t i = 0; i < l.size(); ++i) out += (i ? ", " : " ") + Quote(l[i]);
    return out + (l.empty() ? "]" : " ]");
}

inline bool Double(const json::Value& v, double* out) {
    if (v.type != json::Value::Type::Number || v.text.empty()) return false;
    char* end = nullptr;
    const double d = std::strtod(v.text.c_str(), &end);
    if (!end || *end != '\0' || !std::isfinite(d)) return false;
    *out = d;
    return true;
}

inline bool Strings(const json::Value& v, std::vector<std::string>* out, bool optional) {
    out->clear();
    if (v.type == json::Value::Type::Null) return optional;
    if (!v.IsArray()) return false;
    for (const json::Value& x : v.items) {
        if (!x.IsString() || x.text.empty() || x.text.size() > 64) return false;
        out->push_back(x.text);
    }
    return true;
}
}  // namespace detail

inline std::string ToJson(const State& st) {
    std::string out = "{\n";
    out += "  \"format\": " + detail::Quote(kFormat) + ",\n";
    out += "  \"version\": " + std::to_string(kVersion) + ",\n";
    out += "  \"tama\": " + detail::Number(st.tama) + ",\n";
    out += "  \"earned\": " + detail::Number(st.earned) + ",\n";
    out += "  \"learned\": {";
    bool first = true;
    for (const auto& [id, rank] : st.learned) {
        out += std::string(first ? " " : ", ") + detail::Quote(id) + ": " + std::to_string(rank);
        first = false;
    }
    out += first ? "},\n" : " },\n";
    out += "  \"gifts\": " + detail::List(st.gifts) + ",\n";
    out += "  \"sources\": {";
    first = true;
    for (const auto& [id, n] : st.sources) {
        out += std::string(first ? " " : ", ") + detail::Quote(id) + ": " + std::to_string(n);
        first = false;
    }
    out += first ? "}\n" : " }\n";
    out += "}\n";
    return out;
}

// Reads a save strictly: false (with `*error`) for anything that is not one whole and sound, and
// `*out` is untouched then. Ids this build does not know are kept.
inline bool FromJson(const std::string& text, State* out, std::string* error) {
    std::string unused;
    if (!error) error = &unused;
    json::Value root;
    std::string why;
    json::Parser parser;
    if (!parser.Parse(text, &root, &why)) {
        *error = "not JSON (" + why + ")";
        return false;
    }
    if (!root.IsObject()) {
        *error = "not an object";
        return false;
    }
    if (!root["format"].IsString() || root["format"].text != kFormat) {
        *error = "not tsushimavr-skills";
        return false;
    }
    if (root["version"].Integer() != kVersion) {
        *error = "not version 1";
        return false;
    }
    State st;
    if (!detail::Double(root["tama"], &st.tama) || st.tama < 0.0 || st.tama > kMostTama) {
        *error = "no Tama (or out of its range)";
        return false;
    }
    if (!detail::Double(root["earned"], &st.earned) || st.earned < 0.0 || st.earned > kMostTama * 100.0) {
        *error = "no earned (or below 0)";
        return false;
    }
    const json::Value& learned = root["learned"];
    if (!learned.IsObject()) {
        *error = "no learned";
        return false;
    }
    for (const auto& [id, v] : learned.members) {
        const long long r = v.Integer();
        if (id.empty() || id.size() > 64 || r < 1 || r > kMostRanks) {
            *error = "a learned rank that makes no sense (" + id + ")";
            return false;
        }
        st.learned[id] = static_cast<int>(r);
    }
    if (!detail::Strings(root["gifts"], &st.gifts, true)) {
        *error = "a list that is not a list of names";
        return false;
    }
    const json::Value& sources = root["sources"];
    if (sources.type != json::Value::Type::Null) {
        if (!sources.IsObject()) {
            *error = "sources is not an object";
            return false;
        }
        for (const auto& [id, v] : sources.members) {
            const long long n = v.Integer();
            if (id.empty() || id.size() > 64 || n < 0) {
                *error = "a source count that makes no sense (" + id + ")";
                return false;
            }
            st.sources[id] = n;
        }
    }
    *out = st;
    return true;
}

// The ids the file has that this build does not know (kept, not used), for the log.
inline std::string UnknownIds(const State& st) {
    std::string out;
    for (const auto& [id, rank] : st.learned) {
        if (!NodeOf(id)) out += (out.empty() ? "" : ", ") + id;
    }
    return out;
}

// --- The page (InGameMenu.h, PageContent::side) -----------------------------------------------

// Replace: whose slot `node` takes; Signs: the art's own sign chains (JutsuSigns.h, docs/JUTSU-SIGNS.md).
enum class View : uint8_t { Home, School, Node, Loadout, Respec, Replace, Signs, Pick };

struct PageState {
    View view = View::Home;
    School school = School::Combat;
    int page = 0;             // School, Loadout, Replace: which page of rows
    std::string node;         // Node, Replace: its id
    View from = View::Home;   // Node: where Back goes (a school or the loadout)
    int fromPage = 0;
    int text = 0;             // which page of a long text (More); back to 0 at any other press
    int way = 0;              // Pick: 0 the clap, 1 the seal
    int level = 1;            // Pick: the sign being picked (1..3)
    char hand = 0;            // Pick, the clap: the hands picked ('L', 'R', 'B', 'T'), 0 not yet
};

// What the player reads of an art now, when it is not the node's own: the old spell's, while that one
// stands in for it (JutsuArts.h Art::interim). `name` nullptr: the node's own.
struct Face {
    const char* name = nullptr;
    const char* kanji = "";
    const char* button = "";
    const char* says = "";
};

// What the game side knows now.
struct PageIn {
    const State* state = nullptr;
    Settings settings;
    bool loadoutOn = true;               // jutsu_loadout.txt
    std::vector<jutsu::Spell> equipped;  // in slot order
    uint32_t found = 0;                  // the secrets found (the loadout's)
    int slots = kBaseSlots;              // the loadout's now (with Kuji's)
    bool calm = true;                    // no aware enemy for 10 s
    std::string unit = "Ki";
    jutsu::loadout::SpellNow spells[jutsu::kSpells];
    std::string tips[jutsu::kSpells];  // the one-hand seal's tips in words ("" none)
    Face old[jutsu::kSpells];
    jutsu::signs::Book book;                       // the player's own chains (the loadout's record)
    jutsu::Spell recording = jutsu::Spell::Count;  // a recording asked now: its art and way
    jutsu::signs::Way recordingWay = jutsu::signs::Way::Clap;
};

struct RowAsk {
    // Swap: Equip with every slot full (which one to replace?); Replace: the equipped one that gives its
    // slot.
    // Signs: the art's chains; Clap, Seal: record one (the game side); Reset: both back to the shipped.
    enum class What : uint8_t {
        None, School, Node, Loadout, Respec, Next, Back, Learn, Equip, Unequip, Confirm, Swap, Replace,
        Signs, Clap, Seal, Reset, More, Hand, Dir, Tip, Clear, Done
    };
    What what = What::None;
    std::string id;  // the school's or the node's
};

inline RowAsk ParseRow(const std::string& id) {
    RowAsk a;
    using W = RowAsk::What;
    if (id == "loadout") a.what = W::Loadout;
    if (id == "respec") a.what = W::Respec;
    if (id == "next") a.what = W::Next;
    if (id == "more") a.what = W::More;
    if (id == "clear") a.what = W::Clear;
    if (id == "done") a.what = W::Done;
    if (id == "back") a.what = W::Back;
    if (id == "confirm") a.what = W::Confirm;
    if (a.what != W::None) return a;
    const size_t colon = id.find(':');
    if (colon == std::string::npos) return a;
    const std::string verb = id.substr(0, colon);
    a.id = id.substr(colon + 1);
    if (verb == "school" && SchoolOfId(a.id, nullptr)) a.what = W::School;
    if (verb == "node" && NodeOf(a.id)) a.what = W::Node;
    if (verb == "learn" && NodeOf(a.id)) a.what = W::Learn;
    if (verb == "equip" && NodeOf(a.id)) a.what = W::Equip;
    if (verb == "unequip" && NodeOf(a.id)) a.what = W::Unequip;
    if (verb == "swap" && NodeOf(a.id)) a.what = W::Swap;
    if (verb == "replace" && NodeOf(a.id)) a.what = W::Replace;
    if (verb == "signs" && NodeOf(a.id)) a.what = W::Signs;
    if (verb == "clap" && NodeOf(a.id)) a.what = W::Clap;
    if (verb == "seal" && NodeOf(a.id)) a.what = W::Seal;
    if (verb == "reset" && NodeOf(a.id)) a.what = W::Reset;
    if (verb == "hand" && a.id.size() == 1 && std::string("LRBT").find(a.id[0]) != std::string::npos) a.what = W::Hand;
    if (verb == "dir" && (a.id == "forward" || a.id == "back")) a.what = W::Dir;
    if (verb == "tip" && (a.id == "forward" || a.id == "back" || a.id == "in" || a.id == "out")) a.what = W::Tip;
    if (a.what == W::None) a.id.clear();
    return a;
}

inline std::vector<const Node*> SchoolNodes(School school) {
    std::vector<const Node*> out;
    for (const Node& n : kNodes) {
        if (n.school == school) out.push_back(&n);
    }
    return out;
}

inline const State& StateOf(const PageIn& in) {
    static const State kNone;
    return in.state ? *in.state : kNone;
}

inline bool Found(const PageIn& in, jutsu::Spell s) {
    return s < jutsu::Spell::Count && ((in.found >> static_cast<int>(s)) & 1u) != 0;
}

inline int SlotIn(const PageIn& in, jutsu::Spell s) {
    for (size_t i = 0; i < in.equipped.size(); ++i) {
        if (in.equipped[i] == s) return static_cast<int>(i);
    }
    return -1;
}

// The loadout's list: the learned arts, and the secret (shown as ??? until found). One whose code is
// not in this build only while it is equipped (to take it off).
inline std::vector<const Node*> LoadoutNodes(const PageIn& in) {
    std::vector<const Node*> out;
    const State& st = StateOf(in);
    for (const Node& n : kNodes) {
        jutsu::Spell s = jutsu::Spell::Count;
        if (n.kind == Kind::Skill || !SpellFor(n, &s)) continue;
        if (n.kind == Kind::Art && RankOf(st, in.settings, n) < 1) continue;
        if (!ArtOf(n) && SlotIn(in, s) < 0) continue;
        out.push_back(&n);
    }
    return out;
}

// Pages of a list of `n` rows: all on one when they fit with Back (kSideRows), else kPerPage a page.
inline int PagesOf(size_t n) {
    if (n + 1 <= static_cast<size_t>(ingamemenu::kSideRows)) return 1;
    return static_cast<int>((n + kPerPage - 1) / kPerPage);
}

// The page's own moves (not the actions: learn, equip, unequip, confirm are the game side's, which
// then keeps the view). True if the view changed.
inline bool Go(PageState* st, const RowAsk& a, const PageIn& in) {
    using W = RowAsk::What;
    if (a.what != W::More) st->text = 0;  // a new page of text starts at its first part
    switch (a.what) {
        case W::More:
            ++st->text;  // Build wraps it round
            return true;
        // The picker: Clap or Seal opens it at the first sign; a hand, then a way (the clap), or a tip (the seal)
        // sets the sign (SkillTreeGame.cpp stores it) and goes on to the next; Clear ends the chain there, Done
        // goes back to the art's signs.
        case W::Clap:
        case W::Seal: {
            const Node* n = NodeOf(a.id);
            if (!n || st->view != View::Signs) return false;
            st->view = View::Pick;
            st->node = n->id;
            st->way = a.what == W::Clap ? 0 : 1;
            st->level = 1;
            st->hand = 0;
            return true;
        }
        case W::Hand:
            if (st->view != View::Pick || st->way != 0) return false;
            st->hand = a.id[0];
            return true;
        case W::Dir:
        case W::Tip:
            if (st->view != View::Pick) return false;
            st->hand = 0;
            st->level = st->level >= jutsu::signs::kMostLevels ? jutsu::signs::kMostLevels : st->level + 1;
            return true;
        case W::Clear:
        case W::Done:
            if (st->view != View::Pick) return false;
            st->view = View::Signs;
            st->hand = 0;
            return true;
        case W::School: {
            School s = School::Combat;
            if (!SchoolOfId(a.id, &s)) return false;
            *st = PageState{};
            st->view = View::School;
            st->school = s;
            return true;
        }
        case W::Loadout:
            *st = PageState{};
            st->view = View::Loadout;
            return true;
        case W::Respec:
            *st = PageState{};
            st->view = View::Respec;
            return true;
        case W::Node: {
            const Node* n = NodeOf(a.id);
            if (!n) return false;
            if (st->view == View::School || st->view == View::Loadout) {
                st->from = st->view;
                st->fromPage = st->page;
            } else if (st->view != View::Node) {
                st->from = View::Home;
                st->fromPage = 0;
            }
            if (st->from == View::School && n->school != School::None) st->school = n->school;
            st->view = View::Node;
            st->node = n->id;
            return true;
        }
        case W::Next: {
            const size_t count = st->view == View::School    ? SchoolNodes(st->school).size()
                                 : st->view == View::Loadout ? LoadoutNodes(in).size()
                                 : st->view == View::Replace ? in.equipped.size()
                                                             : 0;
            const int pages = PagesOf(count);
            if (pages <= 1) return false;
            st->page = (st->page + 1) % pages;
            return true;
        }
        case W::Swap: {
            const Node* n = NodeOf(a.id);
            if (!n || st->view != View::Node) return false;
            st->view = View::Replace;  // `from` and `fromPage` stay the node's
            st->node = n->id;
            st->page = 0;
            return true;
        }
        case W::Signs: {
            const Node* n = NodeOf(a.id);
            if (!n || st->view != View::Node) return false;
            st->view = View::Signs;  // `from` and `fromPage` stay the node's
            st->node = n->id;
            return true;
        }
        case W::Back:
            if (st->view == View::Pick) {  // a step back: the hands again, else the art's signs
                if (st->hand) {
                    st->hand = 0;
                } else {
                    st->view = View::Signs;
                }
                return true;
            }
            if (st->view == View::Replace || st->view == View::Signs) {  // back to the art
                st->view = View::Node;
                st->page = 0;
                return true;
            }
            if (st->view == View::Node && (st->from == View::School || st->from == View::Loadout)) {
                st->view = st->from;
                st->page = st->fromPage;
                st->node.clear();
                return true;
            }
            {
                const School keep = st->school;
                *st = PageState{};
                st->school = keep;
            }
            return true;
        default: return false;
    }
}

// Words cut into lines (JutsuLoadout.h Wrap), at most `most` of them (the last ends in "...").
// Every line whole (the owner, 2026-12-18: "a long sentence will become ... cutting off what you're trying to
// read"): `most` is kept for the callers' intent only; a page with more lines than fit gets More (Build).
inline std::vector<std::string> WrapAtMost(const std::string& text, size_t most) {
    (void)most;
    return jutsu::loadout::Wrap(text, kLineChars);
}

// The old spell that stands in for `n` now; nullptr: the node as it is.
inline const Face* OldFace(const Node& n, const PageIn& in) {
    jutsu::Spell s = jutsu::Spell::Count;
    const jutsu::Art* art = ArtOf(n);
    return art && art->interim && SpellFor(n, &s) && in.old[static_cast<int>(s)].name ? &in.old[static_cast<int>(s)]
                                                                                       : nullptr;
}

// "Gofu 護符" / "Ghost Host"
inline std::string NameOf(const Node& n) {
    std::string out = n.name;
    if (n.kanji && *n.kanji) out += std::string(" ") + n.kanji;
    return out;
}

// The same, as the player knows it now ("Chi-Homura 血焔" until Urami's own code is there).
inline std::string NameNow(const Node& n, const PageIn& in) {
    const Face* old = OldFace(n, in);
    if (!old) return NameOf(n);
    return std::string(old->name) + (*old->kanji ? std::string(" ") + old->kanji : "");
}

// A rank's name for the page: "II Kaeshi", "II", "I".
inline std::string RankName(const Node& n, int rank) {
    const RankInfo* r = RankAt(n, rank);
    std::string out = Roman(rank);
    if (r && r->name && *r->name) out += std::string(" ") + r->name;
    return out;
}

// Why the next rank cannot be had, for the page ("" when it can).
inline std::string WhyLine(const Offer& o, const Node& n) {
    char b[128];
    switch (o.why) {
        case Why::Ok: return "";
        case Why::NotBuilt: return "Coming later.";
        case Why::NeedSpent:
            std::snprintf(b, sizeof(b), "Tier 2: spend 3 Tama first (%s so far).", TamaText(o.have).c_str());
            return b;
        case Why::NeedSchool:
            std::snprintf(b, sizeof(b), "Tier 3: 6 Tama in %s first (%s so far).", SchoolName(n.school),
                          TamaText(o.have).c_str());
            return b;
        case Why::NoTama:
            std::snprintf(b, sizeof(b), "It costs %.0f Tama; you have %s.", o.cost, TamaText(o.have).c_str());
            return b;
        case Why::Max: return "Every rank learned.";
        case Why::TreeOff: return "The tree is off (skill_tree.txt): every art is yours.";
        case Why::All: return "skill_tree.txt all: everything is learned.";
        default: return "";
    }
}

// One node's line in its school: "Gofu 護符: learned; II: 2 Tama", "Kagefumi 影踏み: locked, coming later".
inline std::string NodeLine(const Node& n, const PageIn& in) {
    const State& st = StateOf(in);
    const int r = RankOf(st, in.settings, n);
    const Offer o = NextOf(st, in.settings, n);
    std::string state;
    char b[96];
    if (!Built(n, 1)) {
        state = "locked, coming later";
    } else if (r >= 1 && (o.why == Why::Max || o.why == Why::All || o.why == Why::TreeOff)) {
        state = r > 1 ? std::string("rank ") + Roman(r) : "learned";
    } else if (r >= 1) {
        state = r > 1 ? std::string("rank ") + Roman(r) : "learned";
        if (o.why == Why::NotBuilt) {
            std::snprintf(b, sizeof(b), "; %s later", Roman(o.rank));
        } else {
            std::snprintf(b, sizeof(b), "; %s: %.0f Tama", Roman(o.rank), o.cost);
        }
        state += b;
    } else if (o.why == Why::TreeOff) {
        state = "not learned";
    } else if (o.why == Why::NeedSpent) {
        state = "tier 2: 3 Tama spent first";
    } else if (o.why == Why::NeedSchool) {
        std::snprintf(b, sizeof(b), "tier 3: 6 in %s first", SchoolName(n.school));
        state = b;
    } else {
        std::snprintf(b, sizeof(b), "%.0f Tama", o.cost);
        state = b;
    }
    return NameNow(n, in) + ": " + state;
}

inline ingamemenu::PageRow Row(const std::string& id, const std::string& label, bool enabled = true) {
    ingamemenu::PageRow r;
    r.id = id;
    r.label = label;
    r.enabled = enabled;
    return r;
}

// The rows of one page of a list (node rows, then Next when there are pages, then Back).
inline void ListRows(ingamemenu::PageContent* p, const std::vector<const Node*>& nodes, int page, const PageIn& in,
                     std::vector<const Node*>* shown) {
    const int pages = PagesOf(nodes.size());
    if (page < 0 || page >= pages) page = 0;
    const size_t from = pages > 1 ? static_cast<size_t>(page) * kPerPage : 0;
    const size_t to = pages > 1 ? std::min(nodes.size(), from + kPerPage) : nodes.size();
    const State& st = StateOf(in);
    for (size_t i = from; i < to; ++i) {
        const Node& n = *nodes[i];
        const Face* old = OldFace(n, in);
        ingamemenu::PageRow r = Row(std::string("node:") + n.id, old ? old->button : n.button);
        r.toggle = true;
        if (n.kind == Kind::Secret) {
            jutsu::Spell s = jutsu::Spell::Count;
            const bool known = SpellFor(n, &s) && Found(in, s);
            if (!known) r.label = "???";
            r.ticked = known && SlotIn(in, s) >= 0;
        } else if (shown == nullptr) {
            // The loadout: ticked when equipped.
            jutsu::Spell s = jutsu::Spell::Count;
            r.ticked = SpellFor(n, &s) && SlotIn(in, s) >= 0;
        } else {
            r.ticked = RankOf(st, in.settings, n) >= 1 && Built(n, 1);
        }
        p->rows.push_back(r);
        if (shown) shown->push_back(&n);
    }
    if (pages > 1) {
        char b[48];
        std::snprintf(b, sizeof(b), "Next (%d of %d)", page + 1, pages);
        p->rows.push_back(Row("next", b));
    }
    p->rows.push_back(Row("back", "Back"));
}

inline ingamemenu::PageContent Build(const PageState& st, const PageIn& in);

// The page with all its lines; Build shows them a part at a time.
inline ingamemenu::PageContent BuildAll(const PageState& st, const PageIn& in) {
    using ingamemenu::PageContent;
    PageContent p;
    p.title = ingamemenu::kPageSkills;
    p.side = true;
    const State& state = StateOf(in);
    const Settings& s = in.settings;
    auto add = [&](const std::string& line) {
        if (!line.empty()) p.lines.push_back(line);
    };
    auto addWrapped = [&](const std::string& text, size_t most) {
        for (const std::string& l : WrapAtMost(text, most)) add(l);
    };
    char b[160];

    switch (st.view) {
        case View::Home:
        default: {
            add(TamaLine(state.tama));
            p.art = "tama";  // the Tama to spend, as a picture under the lines (game/MenuArt.h)
            p.artCaption = TamaText(state.tama);
            p.artNote = "Tama";
            const Counts c = CountsOf(state, s);
            std::snprintf(b, sizeof(b), "Learned: %d of %d arts, %d of %d upgrades, %d of %d skills.", c.arts,
                          c.artsOf, c.upgrades, c.upgradesOf, c.skills, c.skillsOf);
            addWrapped(b, 2);
            if (in.loadoutOn) {
                std::snprintf(b, sizeof(b), "Equipped: %d of %d slots.", static_cast<int>(in.equipped.size()), in.slots);
            } else {
                std::snprintf(b, sizeof(b), "The loadout is off: every jutsu casts.");
            }
            add(b);
            if (!s.on) {
                add("The tree is off (skill_tree.txt): every art is yours.");
            } else if (s.all) {
                add("skill_tree.txt all: everything is learned.");
            } else {
                addWrapped("Earn Tama by kills, standoffs, freed camps, elites, raids held and rewards.", 2);
            }
            for (const SchoolInfo& school : kSchoolTable) {
                p.rows.push_back(Row(std::string("school:") + school.id, school.name));
                // The schools as pictures (InGameMenu.h grid), lit with their rows.
                ingamemenu::GridCell cell;
                cell.icon = std::string("school_") + school.id;
                cell.caption = school.name;
                cell.row = std::string("school:") + school.id;
                cell.detail = std::string(school.name) + " " + school.kanji + ": " + school.says;
                const double spent = SpentIn(state, school.school);
                if (spent > 0.0) cell.badge = TamaText(spent) + " spent";
                p.grid.push_back(cell);
            }
            {
                ingamemenu::GridCell cell;
                cell.icon = "loadout";
                cell.caption = "Loadout";
                cell.row = "loadout";
                if (in.loadoutOn) cell.badge = std::to_string(in.equipped.size()) + " / " + std::to_string(in.slots);
                p.grid.push_back(cell);
            }
            p.rows.push_back(Row("loadout", "Loadout"));
            p.rows.push_back(Row("respec", "Respec", s.on && !s.all));
            return p;
        }
        case View::School: {
            const SchoolInfo* info = InfoOf(st.school);
            if (!info) return Build(PageState{}, in);
            add(std::string(info->name) + " " + info->kanji + ": " + info->says);
            // The school's picture under the lines (game/MenuArt.h), its kanji and name beside it.
            p.art = std::string("school_") + info->id;
            p.artCaption = info->kanji;
            p.artNote = info->name;
            p.artSub = info->says;
            p.hero = true;  // the school's picture stands for this first line
            std::snprintf(b, sizeof(b), "Tama %s. Spent: %s here, %s in all.", TamaText(state.tama).c_str(),
                          TamaText(SpentIn(state, st.school)).c_str(), TamaText(Spent(state)).c_str());
            add(b);
            const std::vector<const Node*> nodes = SchoolNodes(st.school);
            std::vector<const Node*> shown;
            ListRows(&p, nodes, st.page, in, &shown);
            for (const Node* n : shown) {
                // Each node a picture (InGameMenu.h grid) standing for its line: its rank or price above
                // it, greyed until learned; its line under the grid while its row is lit.
                ingamemenu::GridCell cell;
                cell.line = static_cast<int>(p.lines.size());
                add(NodeLine(*n, in));
                const Face* old = OldFace(*n, in);
                cell.icon = n->id;
                cell.caption = old ? old->button : n->button;
                cell.row = std::string("node:") + n->id;
                cell.detail = p.lines.back();
                const int r = RankOf(state, s, *n);
                const Offer o = NextOf(state, s, *n);
                if (!Built(*n, 1)) {
                    cell.badge = "later";
                } else if (r >= 1) {
                    cell.badge = Roman(r);
                } else if (o.why == Why::Ok || o.why == Why::NoTama) {
                    std::snprintf(b, sizeof(b), "%.0f Tama", o.cost);
                    cell.badge = b;
                } else {
                    cell.badge = "locked";
                }
                cell.dim = r < 1;
                p.grid.push_back(cell);
            }
            if (st.school == School::Combat) add(kAlsoCombat);
            return p;
        }
        case View::Loadout: {
            if (in.loadoutOn) {
                std::snprintf(b, sizeof(b), "Equipped: %d of %d slots. Only these cast.",
                              static_cast<int>(in.equipped.size()), in.slots);
            } else {
                std::snprintf(b, sizeof(b), "The loadout is off: every jutsu casts.");
            }
            add(b);
            int i = 0;
            for (jutsu::Spell spell : in.equipped) {
                ++i;
                const Node* n = NodeOfSpell(spell);
                std::snprintf(b, sizeof(b), "%d. ", i);
                std::string line = b;
                if (n && n->kind == Kind::Secret) {
                    line += n->name;
                } else if (n) {
                    line += NameNow(*n, in);
                    if (!ArtOf(*n)) line += " (coming later)";
                } else {
                    line += jutsu::SpellName(spell);
                }
                if (p.lines.size() + 2 < static_cast<size_t>(ingamemenu::kMaxLines)) {
                    // The slot as a picture (InGameMenu.h grid) standing for its line.
                    ingamemenu::GridCell cell;
                    cell.line = static_cast<int>(p.lines.size());
                    add(line);
                    cell.icon = n ? n->id : "seal";
                    cell.caption = line.substr(line.find(' ') + 1);
                    if (n && n->kind != Kind::Secret) cell.caption = NameNow(*n, in);
                    const size_t space = cell.caption.find(' ');
                    if (space != std::string::npos) cell.caption.resize(space);  // the name, not its kanji
                    cell.badge = std::to_string(i);
                    if (n) cell.row = std::string("node:") + n->id;
                    cell.detail = line;
                    p.grid.push_back(cell);
                }
            }
            for (int k = static_cast<int>(in.equipped.size()); in.loadoutOn && k < in.slots; ++k) {
                ingamemenu::GridCell cell;
                cell.icon = "seal";
                cell.caption = "free";
                cell.badge = std::to_string(k + 1);
                cell.dim = true;
                p.grid.push_back(cell);
            }
            add("Pick an art: Equip or Unequip.");
            ListRows(&p, LoadoutNodes(in), st.page, in, nullptr);
            return p;
        }
        case View::Respec: {
            const double spent = Spent(state);
            add("Respec: every Tama you spent comes back.");
            std::snprintf(b, sizeof(b), "You spent %s Tama; the basics stay.", TamaText(spent).c_str());
            add(b);
            add("The loadout keeps only what is still learned.");
            std::string why;
            const bool ok = CanRespec(state, s, in.calm, &why);
            if (ok) {
                add(s.respecAnywhere ? "Free, anywhere (skill_tree.txt)." : "Free, out of combat only.");
                add("Confirm to take it all back.");
            } else {
                add("Not now: " + why + ".");
            }
            p.rows.push_back(Row("confirm", "Confirm", ok));
            p.rows.push_back(Row("back", "Back"));
            return p;
        }
        case View::Replace: {
            const Node* n = NodeOf(st.node);
            jutsu::Spell spell = jutsu::Spell::Count;
            if (!n || !SpellFor(*n, &spell)) return Build(PageState{}, in);
            if (SlotIn(in, spell) >= 0 || in.equipped.empty()) {  // nothing to replace (any more)
                PageState back = st;
                back.view = View::Node;
                return Build(back, in);
            }
            std::snprintf(b, sizeof(b), "Every slot is full (%d of %d).", static_cast<int>(in.equipped.size()), in.slots);
            add(b);
            addWrapped("Pick the one " + NameNow(*n, in) + " takes the place of:", 2);
            const int pages = PagesOf(in.equipped.size());
            const int page = st.page >= 0 && st.page < pages ? st.page : 0;
            const size_t from = pages > 1 ? static_cast<size_t>(page) * kPerPage : 0;
            const size_t to = pages > 1 ? std::min(in.equipped.size(), from + kPerPage) : in.equipped.size();
            for (size_t i = from; i < to; ++i) {
                const Node* out = NodeOfSpell(in.equipped[i]);
                if (!out) continue;
                const Face* old = OldFace(*out, in);
                std::snprintf(b, sizeof(b), "%d. ", static_cast<int>(i) + 1);
                ingamemenu::GridCell cell;
                cell.line = static_cast<int>(p.lines.size());
                add(b + (out->kind == Kind::Secret ? std::string(out->name) : NameNow(*out, in)));
                p.rows.push_back(Row(std::string("replace:") + out->id, old ? old->button : out->button));
                cell.icon = out->id;
                cell.caption = old ? old->button : out->button;
                cell.badge = std::to_string(static_cast<int>(i) + 1);
                cell.row = std::string("replace:") + out->id;
                cell.detail = p.lines.back();
                p.grid.push_back(cell);
            }
            if (pages > 1) {
                std::snprintf(b, sizeof(b), "Next (%d of %d)", page + 1, pages);
                p.rows.push_back(Row("next", b));
            }
            p.rows.push_back(Row("back", "Back"));
            return p;
        }
        case View::Signs: {
            namespace sg = jutsu::signs;
            const Node* n = NodeOf(st.node);
            jutsu::Spell spell = jutsu::Spell::Count;
            if (!n || !SpellFor(*n, &spell) || !sg::Editable(spell)) return Build(PageState{}, in);
            int built = 1;
            for (int k = 1; k <= n->ranks && k <= sg::kMostLevels; ++k) {
                if (Built(*n, k)) built = k;
            }
            int learned = RankOf(state, s, *n);
            learned = learned < 1 ? 1 : learned > built ? built : learned;
            // What the two ways are, and what a level is (the owner, 2026-12-18: "I don't understand the
            // difference behind it so it needs to be more specific"). Ten lines in all: the chains two each.
            std::snprintf(b, sizeof(b), ": a level a sign (yours up to %s)", Roman(learned));
            add(NameNow(*n, in) + b);
            add("Clap: palms together at the chest, tip them.");
            add("Seal: one fist at the chest, tip it. Weaker.");
            std::vector<std::string> notes;
            const sg::Plan plan = sg::MakePlan(in.book, in.equipped, nullptr);
            for (int w = 0; w < sg::kWays; ++w) {
                const sg::Way way = static_cast<sg::Way>(w);
                const char* hands = way == sg::Way::Clap ? "Clap: " : "Seal: ";
                const std::string chain = sg::ChainOf(in.book, spell, way);
                if (chain.empty()) {
                    add(std::string(hands) + "none; this one needs both hands.");
                    continue;
                }
                addWrapped(hands + sg::ChainSays(way, chain, learned, built), 2);
                for (const sg::Left& l : plan.left) {
                    if (l.spell != spell || l.way != way) continue;
                    // The other art as the player knows it now (an old spell's name while it stands in).
                    const char* by = jutsu::InfoOf(l.by) ? jutsu::ShownOf(jutsu::Arts(), l.by).name : nullptr;
                    notes.push_back(std::string(way == sg::Way::Clap ? "Clap" : "Seal") + ": its first sign is " +
                                    (l.by == jutsu::Spell::Guide ? std::string("the Guide's")
                                     : l.by == jutsu::Spell::Kanashibari || !by ? std::string("taken")
                                                                                 : std::string(by) + "'s") +
                                    ". Record another.");
                }
            }
            for (const std::string& line : notes) addWrapped(line, 1);
            addWrapped("Clap or Seal: pick each sign from a list.", 1);
            const bool own = sg::IsOwn(in.book, spell, sg::Way::Clap) || sg::IsOwn(in.book, spell, sg::Way::Seal);
            p.rows.push_back(Row(std::string("clap:") + n->id, "Clap"));
            p.rows.push_back(Row(std::string("seal:") + n->id, "Seal", !sg::TwoHandsOnly(spell)));
            p.rows.push_back(Row(std::string("reset:") + n->id, "Reset", own));
            p.rows.push_back(Row("back", "Back"));
            return p;
        }
        case View::Pick: {
            namespace sg = jutsu::signs;
            const Node* n = NodeOf(st.node);
            jutsu::Spell spell = jutsu::Spell::Count;
            if (!n || !SpellFor(*n, &spell) || !sg::Editable(spell)) return Build(PageState{}, in);
            const sg::Way way = st.way == 0 ? sg::Way::Clap : sg::Way::Seal;
            const std::string chain = sg::ChainOf(in.book, spell, way);
            const int level = st.level < 1 ? 1 : st.level;
            std::snprintf(b, sizeof(b), ": %s, sign %s", way == sg::Way::Clap ? "Clap" : "Seal", Roman(level));
            add(NameNow(*n, in) + b);
            addWrapped("Now: " + (chain.empty() ? std::string("none") : sg::ChainSays(way, chain, 3, 3)), 2);
            if (way == sg::Way::Clap && !st.hand) {
                add("Which hands tip? Twist: one forward,");
                add("one back.");
                p.rows.push_back(Row("hand:L", "Left"));
                p.rows.push_back(Row("hand:R", "Right"));
                p.rows.push_back(Row("hand:B", "Both"));
                p.rows.push_back(Row("hand:T", "Twist"));
            } else if (way == sg::Way::Clap) {
                const char* whose = st.hand == 'L' ? "the left hand" : st.hand == 'R' ? "the right hand"
                                    : st.hand == 'B'                ? "both hands"
                                                                    : "a twist (right, left the other way)";
                add(std::string("Picked: ") + whose + ".");
                add("Which way does it tip?");
                add("Forward: the fingertips away from you.");
                add("Back: the fingertips toward you.");
                p.rows.push_back(Row("dir:forward", "Forward"));
                p.rows.push_back(Row("dir:back", "Back"));
            } else {
                add("Which way does the fist tip? In: toward");
                add("your middle. Out: away from it.");
                p.rows.push_back(Row("tip:forward", "Forward"));
                p.rows.push_back(Row("tip:back", "Back"));
                p.rows.push_back(Row("tip:in", "In"));
                p.rows.push_back(Row("tip:out", "Out"));
            }
            const int count = static_cast<int>(handsigns::Words(chain).size());
            p.rows.push_back(Row("clear", "Clear", level >= 2 && level <= count));
            p.rows.push_back(Row("done", "Done"));
            p.rows.push_back(Row("back", "Back"));
            return p;
        }
        case View::Node: {
            const Node* n = NodeOf(st.node);
            if (!n) return Build(PageState{}, in);
            jutsu::Spell spell = jutsu::Spell::Count;
            const bool hasSpell = SpellFor(*n, &spell);
            const jutsu::Art* art = ArtOf(*n);
            const bool casts = art != nullptr;  // its code is in this build
            if (n->kind == Kind::Secret) {
                const bool known = hasSpell && Found(in, spell);
                if (!known) {
                    add(jutsu::loadout::kSecretText);
                    add("Cast it once and it is yours.");
                    p.rows.push_back(Row("back", "Back"));
                    return p;
                }
                const jutsu::SpellInfo* info = jutsu::InfoOf(spell);
                p.art = n->id;
                p.artNote = info ? info->name : n->name;
                p.artSub = "A secret jutsu";
                p.hero = true;
                add(info ? jutsu::loadout::FullName(*info) : std::string(n->name));
                if (info && info->says) addWrapped(info->says, 3);
                add("Two hands: the secret sign you found.");
                add("One hand, fists: no; two hands only.");
            } else {
                const SchoolInfo* school = InfoOf(n->school);
                const int r = RankOf(state, s, *n);
                const Face* old = OldFace(*n, in);
                // The art's picture under the lines (game/MenuArt.h), its kanji and name beside it.
                p.art = n->id;
                p.artCaption = old ? old->kanji : n->kanji;
                p.artNote = old && old->name ? old->name : n->name;
                p.hero = true;  // the art's picture, kanji and name stand for the heading line
                p.artSub = std::string(school ? school->name : "") + (n->kind == Kind::Skill ? " skill" : " art");
                if (r >= 1 && n->ranks > 1) p.artSub += std::string(", rank ") + Roman(r) + " of " + Roman(n->ranks);
                std::snprintf(b, sizeof(b), "%s, %s%s", NameNow(*n, in).c_str(), school ? school->name : "",
                              n->kind == Kind::Skill ? " skill" : "");
                add(b);
                // The rest, then fitted: the node's line cut to one when all would not fit.
                std::vector<std::string> body;
                auto put = [&](const std::string& line) {
                    if (!line.empty()) body.push_back(line);
                };
                auto putWrapped = [&](const std::string& text, size_t most) {
                    for (const std::string& l : WrapAtMost(text, most)) body.push_back(l);
                };
                // Its rank and the loadout, in one line.
                std::string rank;
                if (!Built(*n, 1)) {
                    rank = "Locked: coming later.";
                } else if (r >= 1) {
                    rank = n->ranks > 1 ? std::string("Rank ") + Roman(r) + " of " + Roman(n->ranks) + "." : "Learned.";
                } else {
                    std::snprintf(b, sizeof(b), "Not learned (tier %d).", n->rank[0].tier);
                    rank = b;
                }
                if (r >= 1 && n->kind == Kind::Art && casts) {
                    const int slot = SlotIn(in, spell);
                    if (slot >= 0) {
                        std::snprintf(b, sizeof(b), " Equipped, slot %d of %d.", slot + 1, in.slots);
                    } else if (in.loadoutOn && static_cast<int>(in.equipped.size()) >= in.slots) {
                        std::snprintf(b, sizeof(b), " Slots full: Equip replaces.");
                    } else {
                        std::snprintf(b, sizeof(b), " Not equipped.");
                    }
                    rank += b;
                }
                put(rank);
                const Offer o = NextOf(state, s, *n);
                if (old) {
                    putWrapped("It becomes " + NameOf(*n) + " later: " + n->says, 3);
                } else if (o.rank >= 1 && Built(*n, 1)) {
                    // A rank not built yet says so in its own line ("Later, II Kaeshi: ...").
                    if (o.why == Why::NotBuilt) {
                        std::snprintf(b, sizeof(b), "Later, %s: ", RankName(*n, o.rank).c_str());
                    } else {
                        std::snprintf(b, sizeof(b), "%s %s (%.0f Tama): ", r >= 1 ? "Next," : "Learn",
                                      RankName(*n, o.rank).c_str(), o.cost);
                    }
                    putWrapped(b + std::string(n->rank[o.rank - 1].says), 2);
                }
                if (o.why != Why::NotBuilt) put(WhyLine(o, *n));
                if (n->kind == Kind::Skill && r >= 1) putWrapped(std::string("Now: ") + n->rank[r - 1].says, 2);
                if (n->kind == Kind::Art && casts) {
                    const jutsu::loadout::SpellNow& now = in.spells[static_cast<int>(spell)];
                    const jutsu::SpellInfo* info = jutsu::InfoOf(spell);
                    const bool twoOnly = info && info->twoHandsOnly;
                    put("Cost: " + jutsu::loadout::CostWords(now, in.unit, false) + (twoOnly ? "" : ", x1.25 by clap (stronger)"));
                    if (art->interim && !old) put(std::string("For now: ") + art->what + ".");
                    putWrapped("Clap (both hands): " + (now.clap.empty() ? std::string("none in hand_signs.txt") : now.clap), 2);
                    const std::string& tips = in.tips[static_cast<int>(spell)];
                    put("Seal (one fist): " + (twoOnly ? std::string("none; needs both hands") : tips.empty() ? std::string("none yet: Signs") : tips));
                }
                // What it is in two lines when they fit, else one; the rest as many as fit.
                // Its first sentence up top (the hero's picture says the rest of what it is: the owner,
                // 2026-12-18, "it's too much text and we need images"); the other sentences after the
                // rank, the price and the signs, where More reaches them on a long page.
                const std::string what = old ? old->says : n->says;
                const size_t stop = what.find(". ");
                const std::string first = stop == std::string::npos ? what : what.substr(0, stop + 1);
                const std::string rest = stop == std::string::npos ? std::string() : what.substr(stop + 2);
                for (const std::string& l : WrapAtMost(first, 0)) add(l);
                for (const std::string& l : body) add(l);
                if (!rest.empty()) {
                    for (const std::string& l : WrapAtMost(rest, 0)) add(l);
                }
                // Learn: there is a rank to buy (greyed with the line above saying why).
                if (o.rank >= 1) p.rows.push_back(Row(std::string("learn:") + n->id, "Learn", o.why == Why::Ok));
            }
            if (hasSpell && (n->kind == Kind::Secret || RankOf(state, s, *n) >= 1)) {
                if (SlotIn(in, spell) >= 0) {
                    p.rows.push_back(Row(std::string("unequip:") + n->id, "Unequip"));
                } else if (casts) {
                    const bool room = static_cast<int>(in.equipped.size()) < in.slots;
                    // With every slot full Equip asks which one gives its place (never greyed: the
                    // owner, 2026-12-17, could not equip Ghost Host and the page did not say why).
                    p.rows.push_back(Row(std::string(room ? "equip:" : "swap:") + n->id, "Equip"));
                }
            }
            // The art's own signs (JutsuSigns.h): set by doing, on its Signs view.
            if (hasSpell && casts && n->kind == Kind::Art && jutsu::signs::Editable(spell) && RankOf(state, s, *n) >= 1) {
                p.rows.push_back(Row(std::string("signs:") + n->id, "Signs"));
            }
            p.rows.push_back(Row("back", "Back"));
            return p;
        }
    }
}

// The page as shown: at most ingamemenu::kMaxLines lines, the rest a press of More away (one word; it goes
// round to the first part again). Each later part starts with the page's first line again (the art's name).
inline ingamemenu::PageContent Build(const PageState& st, const PageIn& in) {
    ingamemenu::PageContent p = BuildAll(st, in);
    const size_t most = static_cast<size_t>(ingamemenu::kMaxLines);
    if (p.lines.size() <= most) return p;
    const size_t each = most - 1;  // after the first part: the heading again, then the next lines
    const size_t rest = p.lines.size() - most;
    const int parts = 1 + static_cast<int>((rest + each - 1) / each);
    const int part = (st.text % parts + parts) % parts;
    std::vector<std::string> shown;
    if (part == 0) {
        shown.assign(p.lines.begin(), p.lines.begin() + static_cast<long>(most));
    } else {
        const size_t from = most + static_cast<size_t>(part - 1) * each;
        shown.push_back(p.lines.front());
        shown.insert(shown.end(), p.lines.begin() + static_cast<long>(from),
                     p.lines.begin() + static_cast<long>(std::min(p.lines.size(), from + each)));
    }
    p.lines = std::move(shown);
    auto at = p.rows.end();
    if (!p.rows.empty() && p.rows.back().id == "back") at = p.rows.end() - 1;
    p.rows.insert(at, Row("more", "More"));
    return p;
}

}  // namespace tsv::skills
