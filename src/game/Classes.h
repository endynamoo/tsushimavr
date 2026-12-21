#pragma once

// The onryō's paths: four classes, one a jutsu school (docs/CLASSES.md, 2026-12-18; the owner:
// "let's build classes based off jutsu schools in a way that blends with the lore"). A class is the
// shape the onryō's grudge takes: its school's arts cost less Ki and strike harder, one signature
// passive, and the Legends class's look and voice that fit it (set when the class is picked; the
// Samurai page's Look and Sounds rows still change them). Every art stays open to every class.
//
//   Yaiba 刃 "the blade"           Combat 武    Ichigeki: Ki from standoffs and decapitations x1.5
//   Raika 雷火 "lightning fire"    Elements 天  Hinoko: Ki from every kill x1.5
//   Kannagi 巫 "the medium"        Spirit 霊    Tamayobi: out of combat, Ki returns twice as fast
//   Kagerō 陽炎 "the heat haze"    Stealth 影   Utsuroi: every pace noticed x0.85
//
// Each class also starts with one rank of its school's art (ClassInfo::gift, 2026-12-18; the owner:
// "starting jutsu per class"): Yaiba Urami II (Tatari), Raika Ikazuchi II (Inazuma), Kannagi
// Hitodama II (Shiryō), Kagerō Reigan. Given free through the skill tree the first time a class is
// walked on a save (SkillTree.h GiveClassGift; SkillTreeGame.cpp: once the menu is closed), once a
// save: another class later gives nothing more.
//
// The levers are the ones the skill tree already uses (SkillTree.h TreeWords): the class's ki.txt and
// sneak.txt words come after the player's file and the tree's, each a number so far times the
// class's factor (so a player's own cost is scaled, never replaced). The jutsu's power is
// JutsuArts.h CastIn::classPower, read by the arts that have a number to scale.
//
// classes.txt (the game folder; nothing without it: shipped off for now), `#` a comment:
//   off                the same as no file: no Class row, no class effects
//   on                 (the file being there is on)
//   cost <x>           the class's school's Ki costs times this (0.25..1, 0.75)
//   power <x>          the class's school's jutsu power times this (1..2, 1.25)
//   other <x>          the other schools' jutsu costs times this (1..2, 1: no penalty)
//   passive on|off     the signature passive (on)
//   look on|off        picking a class sets its look and voice (on)
//
// Pure: no game or Windows code (tests/classes_selftest.cpp). The game's side: ClassesGame.cpp; the
// Samurai page's row and the save: SamuraiCreator.h. Player text: "you", "the onryō"; never the base
// game's name.

#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <string>
#include <vector>

#include "game/Jutsu.h"
#include "game/Ki.h"
#include "game/Sneak.h"

namespace tsv::classes {

inline constexpr const char* kName = "classes";
inline constexpr const wchar_t* kSwitchFile = L"classes.txt";

enum class Class : uint8_t { None, Yaiba, Raika, Kannagi, Kagero, Count };
inline constexpr int kClasses = static_cast<int>(Class::Count);

// A gain the passive multiplies (ki.txt `gain <source>`).
struct Gain {
    ki::Source source = ki::Source::Count;
    float times = 1.0f;
};

inline constexpr int kMostExtras = 3;
inline constexpr int kMostGains = 2;

struct ClassInfo {
    Class cls = Class::None;
    const char* id = "";        // in the save ("yaiba")
    const char* name = "";      // one word: the row's value, the log
    const char* kanji = "";     // UTF-8
    const char* meaning = "";   // "the blade"
    jutsu::School school = jutsu::School::None;
    const char* style = "";     // its play style, for the page and the log
    const char* passive = "";   // the signature passive's name
    const char* passiveKanji = "";
    const char* passiveSays = "";  // one line
    const char* lookHero = "";  // the Look row's key on the hero's model ("" none)
    const char* lookHer = "";   // on the heroine's model
    const char* voice = "";     // the Sounds row's key
    const char* icon = "";      // the menu art's picture (game/MenuArt.h)
    // Abilities outside the jutsu table that belong to the school (its Ki costs scaled too).
    ki::Ability extras[kMostExtras] = {ki::Ability::Count, ki::Ability::Count, ki::Ability::Count};
    Gain gains[kMostGains] = {};
    float regenTimes = 1.0f;   // out of combat Ki (ki.txt `regen`)
    float noticeTimes = 1.0f;  // sneak.txt notice, notice_creep, notice_stand, notice_run
    // The passive in plain words, for the page ("you", "the onryō").
    const char* passivePlain = "";
    // The starting jutsu: a rank of its school's art in the skill tree (SkillTree.h kNodes), learned
    // free the first time the class is walked on a save (SkillTree.h GiveClassGift), once a save.
    const char* gift = "";       // the node's id ("urami")
    int giftRank = 0;            // its rank (2: the art's II)
    const char* giftName = "";   // for the page: "Urami II (Tatari)" (skill_tree_selftest: the tree's names)
};

using ki::Ability;
using ki::Source;
using jutsu::School;

inline constexpr ClassInfo kTable[] = {
    {.cls = Class::None, .id = "none", .name = "none", .icon = "samurai"},
    {.cls = Class::Yaiba, .id = "yaiba", .name = "Yaiba", .kanji = "\xE5\x88\x83", .meaning = "the blade",
     .school = School::Combat, .style = "the duelist", .passive = "Ichigeki", .passiveKanji = "\xE4\xB8\x80\xE6\x92\x83",
     .passiveSays = "Ki from standoffs won and decapitations x1.5", .lookHero = "samurai_blood",
     .lookHer = "samurai_blood", .voice = "samurai", .icon = "school_combat",
     .extras = {Ability::Mushin, Ability::Iai, Ability::Raiken},
     .gains = {{Source::StandoffWin, 1.5f}, {Source::Decapitation, 1.5f}},
     .passivePlain = "50% more Ki from standoffs won and decapitations.", .gift = "urami",
     .giftRank = 2, .giftName = "Urami II (Tatari)"},
    {.cls = Class::Raika, .id = "raika", .name = "Raika", .kanji = "\xE9\x9B\xB7\xE7\x81\xAB",
     .meaning = "lightning fire", .school = School::Elements, .style = "the storm caster", .passive = "Hinoko",
     .passiveKanji = "\xE7\x81\xAB\xE3\x81\xAE\xE7\xB2\x89", .passiveSays = "Ki from every kill x1.5",
     .lookHero = "hunter", .lookHer = "hunter", .voice = "hunter", .icon = "school_elements",
     .extras = {Ability::Arrow, Ability::Bomb, Ability::Count},
     .gains = {{Source::Kill, 1.5f}, {Source::CleanKill, 1.5f}},
     .passivePlain = "50% more Ki from every kill.", .gift = "ikazuchi", .giftRank = 2,
     .giftName = "Ikazuchi II (Inazuma)"},
    {.cls = Class::Kannagi, .id = "kannagi", .name = "Kannagi", .kanji = "\xE5\xB7\xAB", .meaning = "the medium",
     .school = School::Spirit, .style = "the warden", .passive = "Tamayobi",
     .passiveKanji = "\xE9\xAD\x82\xE5\x91\xBC\xE3\x81\xB3",
     .passiveSays = "out of combat, Ki returns twice as fast", .lookHero = "ronin", .lookHer = "guardian",
     .voice = "ronin", .icon = "school_spirit", .extras = {Ability::Gourd, Ability::Count, Ability::Count},
     .regenTimes = 2.0f, .passivePlain = "out of a fight, your Ki comes back twice as fast.", .gift = "hitodama",
     .giftRank = 2, .giftName = "Hitodama II (Shiry\xC5\x8D)"},
    {.cls = Class::Kagero, .id = "kagero", .name = "Kager\xC5\x8D", .kanji = "\xE9\x99\xBD\xE7\x82\x8E",
     .meaning = "the heat haze", .school = School::Stealth, .style = "the shadow", .passive = "Utsuroi",
     .passiveKanji = "\xE7\xA7\xBB\xE3\x82\x8D\xE3\x81\x84", .passiveSays = "every pace is noticed x0.85",
     .lookHero = "assassin", .lookHer = "samurai_ink", .voice = "assassin", .icon = "school_stealth",
     .extras = {Ability::KageKubi, Ability::Smoke, Ability::Kunai}, .noticeTimes = 0.85f,
     .passivePlain = "enemies notice you 15% less at every pace.", .gift = "reigan", .giftRank = 1,
     .giftName = "Reigan"},
};
static_assert(sizeof(kTable) / sizeof(kTable[0]) == kClasses, "one row a class");

inline const ClassInfo& InfoOf(Class c) {
    const int i = static_cast<int>(c);
    return kTable[i >= 0 && i < kClasses ? i : 0];
}
inline const char* IdOf(Class c) { return InfoOf(c).id; }
inline const char* NameOf(Class c) { return InfoOf(c).name; }

// A save's id ("yaiba"; "kagero"), or "" / "none" for no class. False: not a class this build knows.
inline bool OfId(const std::string& id, Class* out) {
    if (id.empty()) {
        if (out) *out = Class::None;
        return true;
    }
    for (const ClassInfo& c : kTable) {
        if (id == c.id) {
            if (out) *out = c.cls;
            return true;
        }
    }
    return false;
}

// The next class on the row (none, Yaiba, Raika, Kannagi, Kagerō, none).
inline Class Next(Class c) {
    const int i = static_cast<int>(c) + 1;
    return static_cast<Class>(i >= 0 && i < kClasses ? i : 0);
}

// --- classes.txt ---------------------------------------------------------------------------------

inline constexpr float kDefaultCost = 0.75f, kLeastCost = 0.25f, kMostCostTimes = 1.0f;
inline constexpr float kDefaultPower = 1.25f, kLeastPower = 1.0f, kMostPower = 2.0f;
inline constexpr float kDefaultOther = 1.0f, kLeastOther = 1.0f, kMostOther = 2.0f;

struct Settings {
    bool on = false;
    float cost = kDefaultCost;
    float power = kDefaultPower;
    float other = kDefaultOther;
    bool passive = true;
    bool look = true;
    int unknown = 0;
    std::string firstBad;
};

namespace detail {
inline std::vector<std::string> Words(const std::string& line) {
    std::vector<std::string> out;
    std::string w;
    for (size_t i = 0; i <= line.size(); ++i) {
        const char c = i < line.size() ? line[i] : ' ';
        if (c == ' ' || c == '\t' || c == '\r' || c == ',' || c == '=' || c == ':') {
            if (!w.empty()) out.push_back(w);
            w.clear();
        } else {
            w += static_cast<char>(c >= 'A' && c <= 'Z' ? c - 'A' + 'a' : c);
        }
    }
    return out;
}
inline bool Number(const std::string& w, float lo, float hi, float* out) {
    if (w.empty()) return false;
    char* end = nullptr;
    const double v = std::strtod(w.c_str(), &end);
    if (end != w.c_str() + w.size() || !std::isfinite(v) || v < lo - 1e-6 || v > hi + 1e-6) return false;
    *out = static_cast<float>(v);
    return true;
}
inline bool OnOff(const std::string& w, bool* out) {
    if (w == "on") {
        *out = true;
        return true;
    }
    if (w == "off") {
        *out = false;
        return true;
    }
    return false;
}
}  // namespace detail

// `present`: the file is there (it is on unless it says `off`).
inline Settings Parse(bool present, const std::string& text) {
    Settings s;
    s.on = present;
    size_t at = 0;
    while (at <= text.size()) {
        size_t end = text.find('\n', at);
        if (end == std::string::npos) end = text.size();
        std::string line = text.substr(at, end - at);
        at = end + 1;
        const size_t hash = line.find('#');
        if (hash != std::string::npos) line.resize(hash);
        const std::vector<std::string> w = detail::Words(line);
        if (w.empty()) continue;
        bool ok = false;
        if (w.size() == 1 && (w[0] == "on" || w[0] == "off")) {
            s.on = present && w[0] == "on";
            ok = true;
        } else if (w.size() == 2) {
            if (w[0] == "cost") ok = detail::Number(w[1], kLeastCost, kMostCostTimes, &s.cost);
            else if (w[0] == "power") ok = detail::Number(w[1], kLeastPower, kMostPower, &s.power);
            else if (w[0] == "other") ok = detail::Number(w[1], kLeastOther, kMostOther, &s.other);
            else if (w[0] == "passive") ok = detail::OnOff(w[1], &s.passive);
            else if (w[0] == "look") ok = detail::OnOff(w[1], &s.look);
        }
        if (!ok) {
            if (!s.unknown) s.firstBad = line;
            ++s.unknown;
        }
    }
    return s;
}

// --- What a class does ---------------------------------------------------------------------------

// The school of a Ki ability that is a jutsu (kSpellTable's `ability`), else None.
inline School SchoolOfAbility(Ability a) {
    for (const jutsu::SpellInfo& s : jutsu::kSpellTable) {
        if (s.ability == a) return s.school;
    }
    return School::None;
}

// `a` is the class's: a jutsu of its school, or one of its extras.
inline bool Owns(Class c, Ability a) {
    const ClassInfo& info = InfoOf(c);
    if (c == Class::None || a == Ability::Count) return false;
    if (info.school != School::None && SchoolOfAbility(a) == info.school) return true;
    for (const Ability x : info.extras) {
        if (x == a) return true;
    }
    return false;
}

// What `a`'s Ki cost is times, for class `c`: `cost` for its own, `other` for another school's
// jutsu, else 1.
inline float CostTimes(Class c, const Settings& s, Ability a) {
    if (!s.on || c == Class::None) return 1.0f;
    if (Owns(c, a)) return s.cost;
    const School school = SchoolOfAbility(a);
    if (school != School::None) return s.other;
    return 1.0f;
}

// The jutsu's power times this (JutsuArts.h CastIn::classPower): `power` for the class's school.
inline float PowerFor(Class c, const Settings& s, jutsu::Spell spell) {
    if (!s.on || c == Class::None) return 1.0f;
    const jutsu::SpellInfo* info = jutsu::InfoOf(spell);
    return info && info->school != School::None && info->school == InfoOf(c).school ? s.power : 1.0f;
}

namespace detail {
inline std::string Num(float v) {
    char b[32];
    std::snprintf(b, sizeof(b), "%.4g", static_cast<double>(v));
    return b;
}
inline float Clamp(float v, float lo, float hi) { return v < lo ? lo : v > hi ? hi : v; }
}  // namespace detail

// The class's ki.txt words, after the player's file and the tree's: `now` is what those give
// (ki::Parse of them). Each in-school cost (and, with `other`, each other school's jutsu cost) the
// cost so far times the factor; the passive's gains and regen the same. "" for none.
inline std::string KiWords(Class c, const Settings& s, const ki::Config& now) {
    if (!s.on || c == Class::None) return "";
    std::string out;
    for (int i = 0; i < ki::kAbilities; ++i) {
        const Ability a = static_cast<Ability>(i);
        const float t = CostTimes(c, s, a);
        const float was = now.cost(a).ki;
        if (std::fabs(t - 1.0f) < 1e-4f || !(was > 0.0f)) continue;
        out += std::string("cost ") + ki::AbilityId(a) + " " + detail::Num(detail::Clamp(was * t, 0.0f, ki::kMostCost)) + "\n";
    }
    if (!s.passive) return out;
    const ClassInfo& info = InfoOf(c);
    for (const Gain& g : info.gains) {
        if (g.source == Source::Count || std::fabs(g.times - 1.0f) < 1e-4f) continue;
        out += std::string("gain ") + ki::SourceId(g.source) + " " +
               detail::Num(detail::Clamp(now.gain(g.source) * g.times, 0.0f, ki::kMostGain)) + "\n";
    }
    if (std::fabs(info.regenTimes - 1.0f) >= 1e-4f) {
        out += "regen " + detail::Num(detail::Clamp(now.regen() * info.regenTimes, 0.0f, 1.0f)) + "\n";
    }
    return out;
}

// The class's sneak.txt words, after the player's file and the tree's (`now`: sneak::Parse of them).
inline std::string SneakWords(Class c, const Settings& s, const sneak::Settings& now) {
    if (!s.on || !s.passive || c == Class::None) return "";
    const float t = InfoOf(c).noticeTimes;
    if (std::fabs(t - 1.0f) < 1e-4f) return "";
    auto line = [t](const char* key, float was) {
        return std::string(key) + " " + detail::Num(detail::Clamp(was * t, 0.1f, 1.0f)) + "\n";
    };
    return line("notice", now.notice) + line("notice_creep", now.noticeCreep) + line("notice_stand", now.noticeStand) +
           line("notice_run", now.noticeRun);
}

// "Onibi, Ikazuchi, arrow, bomb": the class's own costs, for the page and the log.
inline std::string OwnedText(Class c) {
    std::string out;
    for (int i = 0; i < ki::kAbilities; ++i) {
        const Ability a = static_cast<Ability>(i);
        if (!Owns(c, a)) continue;
        out += (out.empty() ? "" : ", ") + std::string(ki::IsGadget(a) ? ki::AbilityId(a) : ki::AbilityName(a));
    }
    return out;
}

// One line for the log: what the class does now.
inline std::string Summary(Class c, const Settings& s) {
    if (c == Class::None) return "no class: every school as it is";
    const ClassInfo& info = InfoOf(c);
    const char* school = jutsu::SchoolOf(info.school).name;
    char b[512];
    std::snprintf(b, sizeof(b), "%s cost x%.2f; %s jutsu x%.2f power; other schools x%.2f; %s%s%s", OwnedText(c).c_str(),
                  static_cast<double>(s.cost), school, static_cast<double>(s.power), static_cast<double>(s.other),
                  info.passive, s.passive ? ": " : " (off by classes.txt)", s.passive ? info.passiveSays : "");
    return b;
}

// The page's line for the class: "Class: Yaiba 刃, the blade (Combat)".
inline std::string PageLine(Class c) {
    if (c == Class::None) return "Class: none (click Class to walk a path)";
    const ClassInfo& info = InfoOf(c);
    return std::string("Class: ") + info.name + " " + info.kanji + ", " + info.meaning + " (" +
           jutsu::SchoolOf(info.school).name + ")";
}

// The status after a click (short: the panel's line).
inline std::string StatusLine(Class c, const Settings& s) {
    if (c == Class::None) return "Class: none";
    const ClassInfo& info = InfoOf(c);
    char b[160];
    std::snprintf(b, sizeof(b), "%s: %s arts Ki x%.2f; %s", info.name, jutsu::SchoolOf(info.school).name,
                  static_cast<double>(s.cost), info.passive);
    return b;
}

// --- The Class row's lines (the Samurai page, SamuraiCreator.h) -----------------------------------
// After a click on the Class row the page's left side is the class: its name, school, what its school's
// jutsu get, its passive, and its starting jutsu with what the skill tree says of it.

// What the skill tree says of the class's starting jutsu now (SkillTreeGame.h ClassGiftNow).
struct GiftNow {
    bool tree = true;     // the tree gives: skill_tree.txt on and not `all`
    std::string givenTo;  // the class id this save's gift went to ("" none yet)
    bool owned = false;   // the class's starting jutsu is learned already (bought)
};

inline constexpr size_t kPageChars = 48;  // a line's most bytes (the page's left column)

namespace detail {
// The words of `text` into lines of at most `most` bytes.
inline std::vector<std::string> Wrap(const std::string& text, size_t most) {
    std::vector<std::string> out;
    std::string line, word;
    for (size_t i = 0; i <= text.size(); ++i) {
        const char c = i < text.size() ? text[i] : ' ';
        if (c != ' ') {
            word += c;
            continue;
        }
        if (word.empty()) continue;
        if (!line.empty() && line.size() + 1 + word.size() > most) {
            out.push_back(line);
            line.clear();
        }
        line += (line.empty() ? "" : " ") + word;
        word.clear();
    }
    if (!line.empty()) out.push_back(line);
    return out;
}
inline int Percent(float x) { return static_cast<int>(std::lround(std::fabs(static_cast<double>(x)) * 100.0)); }
}  // namespace detail

// "School jutsu: 25% less Ki, 25% stronger." (classes.txt's cost and power).
inline std::string SchoolJutsuLine(const Settings& s) {
    const int less = detail::Percent(1.0f - s.cost), stronger = detail::Percent(s.power - 1.0f);
    if (!less && !stronger) return "School jutsu: as any other school's.";
    std::string out = "School jutsu: ";
    if (less) out += std::to_string(less) + "% less Ki";
    if (less && stronger) out += ", ";
    if (stronger) out += std::to_string(stronger) + "% stronger";
    return out + ".";
}

// "Starting jutsu: Urami II (Tatari), given."
inline std::string GiftLine(Class c, const GiftNow& g) {
    const ClassInfo& info = InfoOf(c);
    if (c == Class::None || !*info.gift) return "";
    return std::string("Starting jutsu: ") + info.giftName + (g.givenTo == info.id ? ", given." : ".");
}

// The line under it: what happens to it on this save.
inline std::string GiftStateLine(Class c, const GiftNow& g) {
    const ClassInfo& info = InfoOf(c);
    if (c == Class::None || !*info.gift) return "";
    if (!g.tree) return "Every art is yours already: nothing to give.";
    if (g.givenTo == info.id) return "Learned: it is on the Skills page.";
    if (!g.givenTo.empty()) {
        Class other = Class::None;
        const char* name = OfId(g.givenTo, &other) && other != Class::None ? NameOf(other) : "another class";
        return std::string("Not given: one a save; ") + name + "'s came first.";
    }
    if (g.owned) return "Already learned: nothing more to give.";
    return "Free, once a save: yours when the menu closes.";
}

// The page's left lines for the class (each at most kPageChars bytes).
inline std::vector<std::string> ClassLines(Class c, const Settings& s, const GiftNow& g) {
    std::vector<std::string> out;
    if (c == Class::None) {
        out.push_back("Class: none.");
        for (const std::string& l : detail::Wrap("Walk a path: each class is a jutsu school. Its jutsu cost less Ki "
                                                 "and strike harder; it has a passive of its own and a starting "
                                                 "jutsu, free, once a save.",
                                                 kPageChars)) {
            out.push_back(l);
        }
        out.push_back("Click Class for the next path.");
        return out;
    }
    const ClassInfo& info = InfoOf(c);
    const jutsu::SchoolInfo& school = jutsu::SchoolOf(info.school);
    out.push_back(std::string(info.name) + " " + info.kanji + ", " + info.meaning + ": " + info.style + ".");
    out.push_back(std::string("School: ") + school.name + " " + school.kanji + ".");
    out.push_back(SchoolJutsuLine(s));
    if (detail::Percent(s.other - 1.0f)) {
        out.push_back("Other schools' jutsu: " + std::to_string(detail::Percent(s.other - 1.0f)) + "% more Ki.");
    }
    const std::string passive = std::string(info.passive) + " " + info.passiveKanji + ": " +
                                (s.passive ? info.passivePlain : "off (classes.txt).");
    for (const std::string& l : detail::Wrap(passive, kPageChars)) out.push_back(l);
    if (*info.gift) {
        out.push_back(GiftLine(c, g));
        out.push_back(GiftStateLine(c, g));
    }
    out.push_back("Click Class for the next path.");
    return out;
}

}  // namespace tsv::classes
