#pragma once

#include <cmath>
#include <cstdint>
#include <cstdlib>
#include <string>
#include <vector>

#include "game/GenjutsuSky.h"
#include "game/JutsuSynth.h"
#include "game/Ki.h"

// Jutsu: the hand-sign spells' shared rules (docs/JUTSU.md 2.4, 2026-12-09). The signs are
// HandSigns.h's; this says whether a spell cast by them may go now, what it costs, how long
// until it may be cast again, and why it was refused. It also says when the seal stance's
// feedback buzzes (the hum while held, the tick half way to a sign).
//
// The onryō's arts (2026-12-16, docs/JUTSU-TREE.md; the owner: "Research more jutsus to add, to
// replace copies of Legends skills"): 15 spells in four schools, each one row of kSpellTable (its
// name, school, signs, cost, power, cast sound: the data, in one table), and each art's code in
// its own files, registered by id (JutsuArts.h Register). The first sign names the school, the
// second the art (docs/JUTSU-TREE.md 2.1):
//   Combat 武    L-90R-90 (both back)              one hand: out, back
//   Elements 天  L+90 (left forward)               one hand: in
//   Spirit 霊    R-90 (right back)                 one hand: back
//   Stealth 影   L-90R+90 (left back, right fwd)   one hand: out, in
// The four Legends copies are gone; their ids are read as the arts that took their place
// (hand_signs.txt, jutsu.txt, ki.txt, the saved loadouts): chi_homura -> urami, kemuri ->
// sumigakure, hachiman -> ikazuchi, spirit_dog -> tsukumo (OldId, SpellOfId).
// No spell has a cooldown by default (2026-12-11): Ki (or Resolve) is the only limiter; a spell
// that is still running (Urami burning) refuses a recast until it ends: its sign again ends it
// (JutsuArts.h Art::running, Art::end). Bunshin's double refuses a recast while it is out (nothing
// spent; jutsu/ShadowDouble.h).
//
// jutsu.txt (the game folder; the defaults above without it):
//   cost <spell> <Resolve>       0 to 10 (the Resolve path, Ki off; Ki's keys are ki.txt's)
//   cooldown <spell> <s>         0 to 600 (default 0: none)
//   key ikazuchi <hex>           the game's flurry's ability key (Hachiman's old word, read as
//                                Ikazuchi's: its III follows the bolt with the dash-cut chain)
//   off                          no costs and no cooldowns here (each effect's own still apply)
// An old id (`cost chi_homura 1`) is read as the art that replaced it.
// infinite_resolve.txt makes every Resolve cost free.
//
// Pure: tests/jutsu_selftest.cpp; JutsuGame.cpp asks it.
namespace tsv::jutsu {

// The order is the first-run loadout's (JutsuLoadout.h Default: the table's first six that are
// not secret): the six basics the owner asked for first ("shield, health, damage, fireball,
// lightning, ghost kunai"). The save is by id, so the order may change.
enum class Spell : uint8_t {
    Gofu, Hitodama, Urami, Onibi, Ikazuchi, Tsukumo, Sumigakure, GhostHost, Genjutsu, Kagefumi,
    Reigan, Nukegara, Shijima, Kanashibari, Guide, Count,
    // The replaced spells' names, for the code not moved yet (2026-12-16): each is the art that
    // took its place. New code names the art.
    ChiHomura = Urami, Kemuri = Sumigakure, Hachiman = Ikazuchi, SpiritDog = Tsukumo,
};
inline constexpr int kSpells = static_cast<int>(Spell::Count);

// --- The schools (docs/JUTSU-TREE.md 2.1) ---------------------------------------------------

enum class School : uint8_t { None, Combat, Elements, Spirit, Stealth, Count };
inline constexpr int kSchools = static_cast<int>(School::Count);

struct SchoolInfo {
    School school;
    const char* name;     // one word (a button)
    const char* kanji;
    const char* sign2h;   // the first sign, two hands ("" none)
    const char* tips1h;   // the first tips, one hand ("" none)
};

inline constexpr SchoolInfo kSchoolTable[] = {
    {School::None, "", "", "", ""},
    {School::Combat, "Combat", "\xE6\xAD\xA6", "L-90R-90", "out back"},
    {School::Elements, "Elements", "\xE5\xA4\xA9", "L+90", "in"},
    {School::Spirit, "Spirit", "\xE9\x9C\x8A", "R-90", "back"},
    {School::Stealth, "Stealth", "\xE5\xBD\xB1", "L-90R+90", "out in"},
};
static_assert(sizeof(kSchoolTable) / sizeof(kSchoolTable[0]) == kSchools, "one row a school");

inline const SchoolInfo& SchoolOf(School s) {
    const int i = static_cast<int>(s);
    return kSchoolTable[i >= 0 && i < kSchools ? i : 0];
}

// --- The rules (the Resolve path; Ki's keys are Ki.h's) --------------------------------------

struct Rule {
    float cost = 0.0f;        // Resolve needed (refused under it when Resolve is known)
    float cooldownS = 0.0f;   // after a cast, before the next
    bool smokeFirst = false;  // one of the onryō's smoke bombs pays instead, when it has one
    bool selfPays = false;    // the effect spends its own Resolve (only checked here)
};

// --- The spell table (2026-12-14; the onryō's arts 2026-12-16) -------------------------------
//
// One row a spell, in Spell's order: the log, the guide, the Jutsu page, the sign tables' checks
// (HandSigns.h kBetaTable and OneHandSeal.h kTable must give each art its `signs2h` and
// `signs1h`: tests/jutsu_selftest.cpp), the costs and the cast sound. `icon` is shown before the
// name (empty: none); a `secret` spell's sign is never shown, only `says`. The text is the
// player's: gender-neutral ("you", "the onryō"), never he or the hero's name, never the base
// game's name.
struct SpellInfo {
    Spell spell = Spell::Count;
    const char* id = "";     // hand_signs.txt's effect id
    const char* name = "";
    const char* kanji = "";  // "" none
    const char* icon = "";   // UTF-8, "" none
    bool secret = false;     // the sign is not shown
    bool twoHandsOnly = false;  // no one-hand or fist seal form
    const char* says = "";   // one line for the guide
    // The art (2026-12-16, docs/JUTSU-TREE.md):
    const char* button = "";       // one word for any button (InGameMenu.h OneWord)
    School school = School::None;  // its first sign's
    int tier = 0;                  // 0: learned from the start; 1 and up: earned (the skill tree)
    const char* signs2h = "";      // the two-hand chain in hand_signs.txt's words ("R-90 L+90")
    const char* signs1h = "";      // the one-hand tips ("back in"); "" none
    ki::Ability ability = ki::Ability::Count;  // its Ki row (Ki.h: the keys it costs); Count none
    Rule rule = {};                // the Resolve path (Ki off): cost, cooldown, who pays
    float power = 1.0f;            // what two hands give (PowerOf); 1: nothing more
    jutsusynth::Sound sound = jutsusynth::Sound::Count;  // its cast sound (JutsuSynth.h)
    const char* replaces = "";     // the old id it took the place of ("chi_homura"), "" none
};

using jutsusynth::Sound;
using ki::Ability;

inline constexpr SpellInfo kSpellTable[] = {
    // Spirit 霊: right back, then the art.
    {.spell = Spell::Gofu, .id = "gofu", .name = "Gofu", .kanji = "\xE8\xAD\xB7\xE7\xAC\xA6",
     .says = "Three talismans circle you. Each one takes a blow meant for you.", .button = "Gofu",
     .school = School::Spirit, .signs2h = "R-90 L+90", .signs1h = "back in", .ability = Ability::Gofu,
     .rule = {1.0f}, .power = 5.0f / 3.0f, .sound = Sound::CastSpirit},
    {.spell = Spell::Hitodama, .id = "hitodama", .name = "Hitodama", .kanji = "\xE4\xBA\xBA\xE9\xAD\x82",
     .says = "The souls around you come to the onry\xC5\x8D, and its wounds close.", .button = "Hitodama",
     .school = School::Spirit, .signs2h = "R-90 L-90", .signs1h = "back out", .ability = Ability::Hitodama,
     .rule = {1.0f}, .power = 1.5f, .sound = Sound::CastSpirit},
    // Combat 武: both back, then both forward (the old Hachiman chain).
    {.spell = Spell::Urami, .id = "urami", .name = "Urami", .kanji = "\xE6\x80\xA8",
     .says = "A toggle: the blade carries the onry\xC5\x8D's grudge. Every enemy it cuts is marked; mark three and they all burst.",
     .button = "Urami", .school = School::Combat, .signs2h = "L-90R-90 L+90R+90", .signs1h = "out back forward",
     .ability = Ability::Urami, .rule = {0.0f, 0.0f, false, true}, .power = 1.5f, .sound = Sound::CastCombat,
     .replaces = "chi_homura"},
    // Elements 天: left forward, then the art.
    {.spell = Spell::Onibi, .id = "onibi", .name = "Onibi", .kanji = "\xE9\xAC\xBC\xE7\x81\xAB",
     .says = "A ball of ghost fire burns in your hand. Throw it.", .button = "Onibi", .school = School::Elements,
     .signs2h = "L+90 R+90", .signs1h = "in forward", .ability = Ability::Onibi, .rule = {1.0f}, .power = 1.5f,
     .sound = Sound::CastElements},
    {.spell = Spell::Ikazuchi, .id = "ikazuchi", .name = "Ikazuchi", .kanji = "\xE9\x9B\xB7",
     .says = "Point. The sky answers: a bolt strikes the enemy.", .button = "Ikazuchi", .school = School::Elements,
     .signs2h = "L+90 L+90", .signs1h = "in in", .ability = Ability::Ikazuchi, .rule = {2.0f}, .power = 2.0f,
     .sound = Sound::CastElements, .replaces = "hachiman"},
    {.spell = Spell::Tsukumo, .id = "tsukumo", .name = "Tsukumo", .kanji = "\xE4\xBB\x98\xE5\x96\xAA",
     .says = "Spectral kunai circle you and strike nearby enemies on their own.", .button = "Tsukumo",
     .school = School::Spirit, .signs2h = "R-90 R+90", .signs1h = "back forward", .ability = Ability::Tsukumo,
     .rule = {2.0f}, .power = 5.0f / 3.0f, .sound = Sound::CastSpirit, .replaces = "spirit_dog"},
    // Stealth 影: left back with right forward, then the art.
    {.spell = Spell::Sumigakure, .id = "sumigakure", .name = "Sumigakure",
     .kanji = "\xE5\xA2\xA8\xE9\x9A\xA0\xE3\x82\x8C",
     .says = "The onry\xC5\x8D dissolves into ink: those who have not seen you will not.", .button = "Sumigakure",
     .school = School::Stealth, .signs2h = "L-90R+90 R-90", .signs1h = "out in back", .ability = Ability::Sumigakure,
     .rule = {1.0f, 0.0f, true, false}, .power = 1.5f, .sound = Sound::CastStealth, .replaces = "kemuri"},
    // The mod's own, kept (docs/JUTSU-TREE.md 0): one sign each. Bunshin (分身) is Ghost Host reworked
    // (2026-12-18, jutsu/ShadowDouble.h): its id stays ghost_host (loadouts, saves, signs, Ki keys).
    {.spell = Spell::GhostHost, .id = "ghost_host", .name = "Bunshin", .kanji = "\xE5\x88\x86\xE8\xBA\xAB",
     .says = "A shadow double steps out beside you. Your next three strikes echo on the nearest other enemy.",
     .button = "Bunshin", .school = School::Spirit, .signs2h = "R+90", .signs1h = "forward",
     .ability = Ability::GhostHost, .rule = {2.0f}, .power = 4.0f / 3.0f, .sound = Sound::BunshinAppear},
    {.spell = Spell::Genjutsu, .id = "genjutsu", .name = "Genjutsu", .kanji = "\xE5\xB9\xBB\xE8\xA1\x93",
     .says = "The next blow that would kill you swaps you with your killer", .button = "Genjutsu",
     .school = School::Spirit, .signs2h = "L+90R+90", .signs1h = "out forward", .ability = Ability::Genjutsu,
     .rule = {2.0f}, .power = 2.0f, .sound = Sound::CastSpirit},
    // Stealth, earned (tier 1): the skill tree's.
    {.spell = Spell::Kagefumi, .id = "kagefumi", .name = "Kagefumi", .kanji = "\xE5\xBD\xB1\xE8\xB8\x8F\xE3\x81\xBF",
     .says = "Point to a shadow. The onry\xC5\x8D is there.", .button = "Kagefumi", .school = School::Stealth,
     .tier = 1, .signs2h = "L-90R+90 R+90", .signs1h = "out in forward", .ability = Ability::Kagefumi,
     .rule = {1.0f}, .power = 1.5f, .sound = Sound::CastStealth},
    {.spell = Spell::Reigan, .id = "reigan", .name = "Reigan", .kanji = "\xE9\x9C\x8A\xE7\x9C\xBC",
     .says = "For a breath, you see every enemy near, through wood and stone.", .button = "Reigan",
     .school = School::Stealth, .tier = 1, .signs2h = "L-90R+90 L+90", .signs1h = "out in in",
     .ability = Ability::Reigan, .rule = {1.0f}, .power = 1.5f, .sound = Sound::CastStealth},
    {.spell = Spell::Nukegara, .id = "nukegara", .name = "Nukegara", .kanji = "\xE6\x8A\x9C\xE3\x81\x91\xE6\xAE\xBB",
     .says = "The onry\xC5\x8D steps out of its own shape. They strike the empty shell.", .button = "Nukegara",
     .school = School::Stealth, .tier = 1, .signs2h = "L-90R+90 L-90", .signs1h = "out in out",
     .ability = Ability::Nukegara, .rule = {1.0f}, .power = 1.5f, .sound = Sound::CastStealth},
    {.spell = Spell::Shijima, .id = "shijima", .name = "Shijima", .kanji = "\xE9\x9D\x99\xE5\xAF\x82",
     .twoHandsOnly = true, .says = "For a while, the onry\xC5\x8D makes no sound the living can hear.",
     .button = "Shijima", .school = School::Stealth, .tier = 1, .signs2h = "L-90R+90 L-90R+90",
     .ability = Ability::Shijima, .rule = {1.0f}, .power = 1.0f, .sound = Sound::CastStealth},
    // 修羅道・金縛り, the torii ⛩ (U+26E9): the way into another realm. The secret: outside the
    // schools and the tree (found, not learned).
    {.spell = Spell::Kanashibari, .id = "kanashibari", .name = "Shurad\xC5\x8D: Kanashibari",
     .kanji = "\xE4\xBF\xAE\xE7\xBE\x85\xE9\x81\x93\xE3\x83\xBB\xE9\x87\x91\xE7\xB8\x9B\xE3\x82\x8A",
     .icon = "\xE2\x9B\xA9", .secret = true, .twoHandsOnly = true,
     .says = "A secret jutsu. The onry\xC5\x8D can take its enemies to the realm they sent it to. Find the sign.",
     .button = "Shura", .signs2h = "L+90R-90 out in", .ability = Ability::Kanashibari,
     .rule = {1.0f, 0.0f, false, true}, .sound = Sound::Cast},
    // The VR menu: free, never a slot.
    {.spell = Spell::Guide, .id = "guide", .name = "Guide", .says = "Opens the VR menu", .button = "Guide",
     .signs2h = "L-90", .signs1h = "out out", .sound = Sound::Tick3},
};
inline constexpr int kSpellTableCount = static_cast<int>(sizeof(kSpellTable) / sizeof(kSpellTable[0]));
static_assert(kSpellTableCount == kSpells, "one row of kSpellTable a spell");

// The row of `s` (nullptr for Count).
inline const SpellInfo* InfoOf(Spell s) {
    const int i = static_cast<int>(s);
    return i >= 0 && i < kSpellTableCount && kSpellTable[i].spell == s ? &kSpellTable[i] : nullptr;
}

inline const char* SpellId(Spell s) {
    const SpellInfo* info = InfoOf(s);
    return info ? info->id : "?";
}

inline const char* SpellName(Spell s) {
    const SpellInfo* info = InfoOf(s);
    return info ? info->name : "?";
}

// The four spells the arts replace, as the player has them until the art that takes the place is
// registered (2026-12-17: "each only when its art is registered"): while the art's code is a
// stand-in (JutsuArts.h Art::interim), it keeps the old spell's name, sign and two-hand power
// (JutsuArts.h ShownOf, ActiveSigns, PowerNow).
struct OldSpell {
    const char* id;
    Spell now;            // the art that takes its place
    const char* name;
    const char* kanji;
    const char* button;   // one word
    const char* says;
    const char* signs2h;  // the two-hand chain the player knows
    const char* signs1h;  // the one-hand tips
    float power;          // what two hands give it
};
inline constexpr OldSpell kOldTable[] = {
    {"chi_homura", Spell::Urami, "Chi-Homura", "\xE8\xA1\x80\xE7\x84\x94", "Chi-Homura",
     "A toggle: the blade burns, and your hits heal you", "L+90", "in", 2.0f},
    {"kemuri", Spell::Sumigakure, "Kemuri", "\xE7\x85\x99", "Kemuri", "A smoke bomb at your feet", "R-90", "back",
     3.0f},
    {"hachiman", Spell::Ikazuchi, "Hachiman's Fury", "", "Hachiman", "A chain of dash-cuts through up to 3 enemies",
     "L-90R-90 L+90R+90", "out back", 5.0f / 3.0f},
    {"spirit_dog", Spell::Tsukumo, "Spirit Dog", "", "Dog", "A dog fights on your side", "L-90R+90", "out in", 1.5f},
};

// The old spell the art `s` takes the place of, nullptr for none.
inline const OldSpell* OldOf(Spell s) {
    for (const OldSpell& o : kOldTable) {
        if (o.now == s) return &o;
    }
    return nullptr;
}

// The spell an old id names (the Legends copies' ids, 2026-12-16): Count for none.
inline Spell OldId(const std::string& id) {
    for (const SpellInfo& row : kSpellTable) {
        if (*row.replaces && id == row.replaces) return row.spell;
    }
    return Spell::Count;
}

// The spell of an effect id, an old id included (`old`: it was one); false for one the mod does
// not know.
inline bool SpellOfId(const std::string& id, Spell* out, bool* old = nullptr) {
    if (old) *old = false;
    for (int i = 0; i < kSpells; ++i) {
        if (id == SpellId(static_cast<Spell>(i))) {
            if (out) *out = static_cast<Spell>(i);
            return true;
        }
    }
    const Spell was = OldId(id);
    if (was == Spell::Count) return false;
    if (out) *out = was;
    if (old) *old = true;
    return true;
}

// The spell's Ki row (Ki.h), Ability::Count for none (the guide).
inline ki::Ability AbilityOf(Spell s) {
    const SpellInfo* info = InfoOf(s);
    return info ? info->ability : ki::Ability::Count;
}

// The spell's cast sound (JutsuSynth.h).
inline jutsusynth::Sound SoundOf(Spell s) {
    const SpellInfo* info = InfoOf(s);
    return info ? info->sound : jutsusynth::Sound::Count;
}

inline Rule DefaultRule(Spell s) {
    // No cooldowns (the owner, 2026-12-11: "No more cooldowns. We cool down when we die"): Ki is
    // the only limiter. jutsu.txt's `cooldown <spell> <s>` still sets one.
    const SpellInfo* info = InfoOf(s);
    return info ? info->rule : Rule{};
}

// --- Empowered casts (2026-12-11) -----------------------------------------------------------
//
// The owner: "if you use two hands, you get a more powerful spell". A spell cast with both hands
// (the clap's seal stance, or the fist seal) is EMPOWERED; the one-hand seal (OneHandSeal.h)
// casts the plain one. Each spell's power (kSpellTable's `power`) is a multiplier on one thing of
// its own, logged at the cast and by the spell (docs/JUTSU-TREE.md 2.3, each art's "Two hands"):
//   gofu        x5/3 talismans (3 -> 5)
//   hitodama    x1.5 the heal (25% -> 37%)
//   urami       x1.5: the burst at 2 marks, not 3
//   onibi       x1.5: a bigger ball, its burst the fire bomb's
//   ikazuchi    x2 the bolt's damage
//   tsukumo     x5/3 kunai (3 -> 5), and longer
//   sumigakure  x1.5 the ink's time (8 -> 12 s), and three smoke bombs (a wall of smoke)
//   ghost_host  Bunshin: x4/3 echoes (3 -> 4, II 4 -> 5; jutsu/ShadowDouble.h PlanFor)
//   genjutsu    x2 the health kept: the spared hit leaves half the health, not a quarter
//   kagefumi    x1.5 the reach (8 -> 12 m); reigan x1.5 its time; nukegara x1.5 the shell's time
//   shijima, kanashibari, guide  x1 (two hands only, or nothing to empower)
// The cost: x kEmpoweredCost (a quarter more) of what is spent here and of the gate's check for
// the arts that spend their own. Two hands are slower to free in a fight, so a little more Ki
// buys a lot more spell.
inline constexpr float kEmpoweredCost = 1.25f;
inline constexpr float kKemuriSpreadCm = 200.0f;

inline float PowerOf(Spell s, bool empowered) {
    if (!empowered) return 1.0f;
    const SpellInfo* info = InfoOf(s);
    return info && info->power > 0.0f ? info->power : 1.0f;
}

// What the power does to a spell's count `base` (ghosts, cuts, smoke bombs): rounded, 1..most.
inline int Empowered(int base, float power, int most) {
    if (!(power > 0.0f) || !std::isfinite(power)) power = 1.0f;
    int n = static_cast<int>(std::lround(static_cast<float>(base) * power));
    if (n < 1) n = 1;
    if (n > most) n = most;
    return n;
}

// A share (a heal, a kept health) times the power, at most `most`.
inline float EmpoweredShare(float share, float power, float most = 1.0f) {
    if (!(power > 0.0f) || !std::isfinite(power)) power = 1.0f;
    const float v = share * power;
    return v > most ? most : v;
}

// The cast's power for the log: "empowered (two hands) x1.5" or "one hand".
inline const char* PowerWord(bool empowered) { return empowered ? "EMPOWERED (two hands)" : "plain"; }

inline constexpr float kMostCost = 10.0f;
inline constexpr float kMostCooldownS = 600.0f;

struct Config {
    bool on = true;  // "off": no costs, no cooldowns
    Rule rules[kSpells];
    uint64_t flurryKey = 0;  // "key ikazuchi <hex>" (or the old "key hachiman"): the game's flurry's key (0: none)
    genjutsu::Sky sky;       // "genjutsu sky ...": Genjutsu's black sky (GenjutsuSky.h)
    int badLines = 0;
    std::string firstBad;
    Config() {
        for (int i = 0; i < kSpells; ++i) rules[i] = DefaultRule(static_cast<Spell>(i));
    }
    const Rule& rule(Spell s) const { return rules[static_cast<int>(s)]; }
};

inline std::vector<std::string> Words(const std::string& line) {
    std::vector<std::string> w;
    size_t i = 0;
    while (i < line.size()) {
        while (i < line.size() && (line[i] == ' ' || line[i] == '\t' || line[i] == '\r')) ++i;
        const size_t start = i;
        while (i < line.size() && line[i] != ' ' && line[i] != '\t' && line[i] != '\r') ++i;
        if (i > start) w.push_back(line.substr(start, i - start));
    }
    return w;
}

inline bool Number(const std::string& word, float lo, float hi, float* out) {
    char* end = nullptr;
    const float v = std::strtof(word.c_str(), &end);
    if (end == word.c_str() || *end != '\0' || !(v >= lo) || !(v <= hi)) return false;
    *out = v;
    return true;
}

// A 64-bit ability key in hex (with or without 0x), not 0.
inline bool Hex(const std::string& word, uint64_t* out) {
    size_t i = word.size() > 2 && word[0] == '0' && (word[1] == 'x' || word[1] == 'X') ? 2 : 0;
    if (word.size() - i == 0 || word.size() - i > 16) return false;
    uint64_t v = 0;
    for (; i < word.size(); ++i) {
        const char ch = word[i];
        int d = -1;
        if (ch >= '0' && ch <= '9') d = ch - '0';
        if (ch >= 'a' && ch <= 'f') d = ch - 'a' + 10;
        if (ch >= 'A' && ch <= 'F') d = ch - 'A' + 10;
        if (d < 0) return false;
        v = (v << 4) | static_cast<uint64_t>(d);
    }
    if (v == 0) return false;
    *out = v;
    return true;
}

// jutsu.txt's text (an empty text: the defaults).
inline Config Parse(const std::string& text) {
    Config c;
    size_t at = 0;
    while (at <= text.size()) {
        size_t end = text.find('\n', at);
        if (end == std::string::npos) end = text.size();
        std::string line = text.substr(at, end - at);
        at = end + 1;
        const size_t hash = line.find('#');
        if (hash != std::string::npos) line.resize(hash);
        const std::vector<std::string> w = Words(line);
        if (w.empty()) continue;
        bool ok = false;
        Spell s = Spell::Count;
        if (w.size() == 1 && w[0] == "off") {
            c.on = false;
            ok = true;
        } else if (!w.empty() && w[0] == "genjutsu") {
            ok = genjutsu::SkyLine(w, &c.sky);
        } else if (w.size() == 3 && SpellOfId(w[1], &s)) {
            Rule& r = c.rules[static_cast<int>(s)];
            if (w[0] == "cost") ok = Number(w[2], 0.0f, kMostCost, &r.cost);
            if (w[0] == "cooldown") ok = Number(w[2], 0.0f, kMostCooldownS, &r.cooldownS);
            if (w[0] == "key" && s == Spell::Ikazuchi) ok = Hex(w[2], &c.flurryKey);
        }
        if (!ok && c.badLines++ == 0) c.firstBad = line;
    }
    return c;
}

// --- A cast's decision ----------------------------------------------------------------------

struct Situation {
    uint64_t now = 0;           // ms
    bool resolveKnown = false;  // Jin's Resolve was read
    float resolve = 0.0f;
    bool free = false;          // infinite_resolve.txt
    int smokeBombs = -1;        // Jin's smoke bombs, -1 not known
};

enum class Refusal : uint8_t { None, Cooldown, Resolve, EffectOff, Failed, Count };

inline const char* RefusalName(Refusal r) {
    switch (r) {
        case Refusal::None: return "cast";
        case Refusal::Cooldown: return "still cooling down";
        case Refusal::Resolve: return "not enough Resolve";
        case Refusal::EffectOff: return "the spell's own switch is off";
        case Refusal::Failed: return "the game did not take it";
        default: return "?";
    }
}

// What the cast costs.
enum class Pay : uint8_t {
    Nothing,    // no cost (or the rules are off)
    Free,       // infinite_resolve.txt
    NotKnown,   // Resolve not read: free, as the other Resolve spells do
    Effect,     // the effect spends its own Resolve
    SmokeBomb,  // one of Jin's smoke bombs
    Resolve,    // `resolve` Resolve, spent here
};

inline const char* PayName(Pay p) {
    switch (p) {
        case Pay::Nothing: return "free";
        case Pay::Free: return "free (infinite_resolve.txt)";
        case Pay::NotKnown: return "free (Jin's Resolve not known)";
        case Pay::Effect: return "the spell's own Resolve";
        case Pay::SmokeBomb: return "one smoke bomb";
        case Pay::Resolve: return "Resolve";
        default: return "?";
    }
}

struct Decision {
    Refusal refusal = Refusal::None;
    Pay pay = Pay::Nothing;
    float resolve = 0.0f;  // Pay::Resolve: how much
    float leftS = 0.0f;    // Refusal::Cooldown: how long still
    float need = 0.0f;     // Refusal::Resolve: the cost
};

// The spells' cooldowns.
class Book {
public:
    // `empowered`: a two-hand cast, its cost x kEmpoweredCost.
    Decision Decide(Spell s, const Config& c, const Situation& in, bool empowered = false) const {
        Decision d;
        if (s == Spell::Count || !c.on) return d;
        Rule r = c.rule(s);
        if (empowered) r.cost *= kEmpoweredCost;
        const float left = LeftS(s, in.now);
        if (left > 0.0f) {
            d.refusal = Refusal::Cooldown;
            d.leftS = left;
            return d;
        }
        if (r.smokeFirst && in.smokeBombs >= 1) {
            d.pay = Pay::SmokeBomb;
            return d;
        }
        if (!(r.cost > 0.0f)) return d;
        if (in.free) {
            d.pay = Pay::Free;
            return d;
        }
        if (!in.resolveKnown) {
            d.pay = Pay::NotKnown;
            return d;
        }
        if (in.resolve + 0.001f < r.cost) {
            d.refusal = Refusal::Resolve;
            d.need = r.cost;
            return d;
        }
        if (r.selfPays) {
            d.pay = Pay::Effect;
        } else {
            d.pay = Pay::Resolve;
            d.resolve = r.cost;
        }
        return d;
    }

    // A cast went: its cooldown starts.
    void Commit(Spell s, const Config& c, uint64_t now) {
        if (s == Spell::Count) return;
        const float cd = c.on ? c.rule(s).cooldownS : 0.0f;
        readyAt_[static_cast<int>(s)] = cd > 0.0f ? now + static_cast<uint64_t>(cd * 1000.0f + 0.5f) : 0;
    }
    // The effect could not go after all: no cooldown.
    void Refund(Spell s) {
        if (s != Spell::Count) readyAt_[static_cast<int>(s)] = 0;
    }
    float LeftS(Spell s, uint64_t now) const {
        if (s == Spell::Count) return 0.0f;
        const uint64_t at = readyAt_[static_cast<int>(s)];
        return at > now ? static_cast<float>(at - now) / 1000.0f : 0.0f;
    }
    void Clear() {
        for (uint64_t& at : readyAt_) at = 0;
    }

private:
    uint64_t readyAt_[kSpells] = {};
};

// --- The seal stance's feel -----------------------------------------------------------------
//
// So the player knows what to do after the clap (docs/JUTSU.md 1.3: the owner held the stance
// and waited): a soft hum on both hands every kHumEveryS while in the stance, and a faint tick
// on a hand when its turn passes half a step from upright (45 deg with step 90), once each way
// out (it re-arms kHalfBackDeg under it).

inline constexpr float kHumEveryS = 0.5f;
inline constexpr float kHalfBackDeg = 8.0f;

struct FeelIn {
    bool stance = false;
    float dt = 0.0f;
    float turn[2] = {};   // each hand's turn from its baseline, degrees (its biggest axis), 0..180
    float step = 90.0f;   // hand_signs.txt's step
};

struct FeelOut {
    bool hum = false;
    bool half[2] = {false, false};
};

class Feel {
public:
    FeelOut Update(const FeelIn& in) {
        FeelOut out;
        if (!in.stance) {
            *this = Feel();
            return out;
        }
        float dt = in.dt;
        if (!(dt > 0.0f)) dt = 0.0f;
        if (dt > 0.1f) dt = 0.1f;
        sinceHum_ += dt;
        if (sinceHum_ >= kHumEveryS) {
            sinceHum_ -= kHumEveryS;
            if (sinceHum_ >= kHumEveryS) sinceHum_ = 0.0f;
            out.hum = true;
        }
        const float half = 0.5f * in.step;
        for (int side = 0; side < 2; ++side) {
            const float t = std::fabs(in.turn[side]);
            if (!std::isfinite(t)) continue;
            if (armed_[side] && t >= half) {
                armed_[side] = false;
                out.half[side] = true;
            } else if (!armed_[side] && t < half - kHalfBackDeg) {
                armed_[side] = true;
            }
        }
        return out;
    }

private:
    float sinceHum_ = 0.0f;
    bool armed_[2] = {true, true};
};

}  // namespace tsv::jutsu
