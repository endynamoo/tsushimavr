#pragma once

// The jutsu loadout (2026-12-14). The owner: "I do want to change that system where the jutsus are
// something that you can equip from the VR menu, so you can kind of create your own samurai jutsu
// setup."
//
// The player equips up to `slots` jutsu (kDefaultSlots: 6) on the in-game VR menu's Jutsu page
// (linked from the Equipment page). Only an equipped jutsu can be cast: the sign of one that is not
// equipped does nothing (the soft refusal buzz, and a log line). The guide's sign (the VR menu) is
// not a jutsu to equip: it always works.
//
// Why 6 slots: the six jutsu every player had (Ghost Host, Chi-Homura, Kemuri, Hachiman's Fury, the
// Spirit Dog, Genjutsu) all fit, so the update took no spell away. Since the onryō's arts
// (2026-12-16, docs/JUTSU-TREE.md) the first-run loadout is the six basics (Gofu, Hitodama, Urami,
// Onibi, Ikazuchi, Tsukumo: the table's first six that are learned from the start and not secret),
// and an old record keeps its six through the old ids (chi_homura is read as urami, kemuri as
// sumigakure, hachiman as ikazuchi, spirit_dog as tsukumo; the record is written back with the new
// ids). The first-run loadout equips only what can be cast in this build (the arts with code, the
// stand-ins of the old spells included: JutsuArts.h CastableMask) and, while the player has not
// changed it (the record's `first_run` line), is worked out again at each start, so an art built
// later gets its place (Refresh). Any change the player makes, and a found secret that takes a slot,
// ends that: a loadout the player has changed, and any record from before this line, is never
// touched. A secret jutsu (Jutsu.h SpellInfo::secret, Shurado: Kanashibari) is
// shown as "??? - a secret sign. Find it" until it has been cast once; its first cast always goes
// (that is how it is found), and it then takes a free slot when there is one, else waits on the
// page for one. From then on it follows the loadout like the rest. `slots <n>` in
// jutsu_loadout.txt sets fewer (or more) slots.
//
// Everything shown comes from Jutsu.h's kSpellTable (name, kanji, icon, secret, the one line it
// says), the hand-sign table (the two-hand signs, HandSigns.h), OneHandSeal.h's table (the one-hand
// and fist tips) and the costs now (JutsuGame.cpp). Nothing about a spell is written here.
//
// The loadout is the mod's own record, never the game's save: one small text file per game save
// slot beside the player's saves (<save folder>\TsushimaVR Jutsu\<slot>.jutsu, written when the
// game writes that slot, read when the game reads it), and current.jutsu (written on every change).
// A slot with no record of its own takes current.jutsu, else the first-run loadout.
//
// jutsu_loadout.txt (the game folder; the mod ships it with `on`): words `on`, `off` (every jutsu
// can be cast, as before the loadout; the page still shows them), `slots <n>` (1 to kSpells).
//
// The player-facing text is gender-neutral ("you", "the onryo"), never he or Jin.
//
// Pure: tests/jutsu_loadout_selftest.cpp; JutsuLoadoutGame.cpp is the game's side.

#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <string>
#include <vector>

#include "game/HandSigns.h"
#include "game/InGameMenu.h"
#include "game/Jutsu.h"
#include "game/JutsuSigns.h"
#include "game/OneHandSeal.h"

namespace tsv::jutsu::loadout {

inline constexpr const wchar_t* kSwitchFile = L"jutsu_loadout.txt";
inline constexpr const char* kPage = ingamemenu::kPageJutsu;  // the Equipment page's link looks for this name
inline constexpr int kDefaultSlots = 6;
inline constexpr int kMostSlots = kSpells;
inline constexpr const char* kHeader = "tsushimavr-jutsu 1";
// "??? — a secret sign. Find it" (UTF-8 em dash).
inline constexpr const char* kSecretText = "??? \xE2\x80\x94 a secret sign. Find it";

// --- The switch -------------------------------------------------------------------------------

struct Settings {
    bool on = false;
    int slots = kDefaultSlots;
    int unknown = 0;  // words not understood
};

// The switch's text; `there`: the file is there (or the launcher's run says so).
inline Settings ParseSettings(bool there, const std::string& text) {
    Settings s;
    s.on = there;
    const std::vector<std::string> lines = [&] {
        std::vector<std::string> out;
        size_t at = 0;
        while (at <= text.size()) {
            size_t end = text.find('\n', at);
            if (end == std::string::npos) end = text.size();
            std::string line = text.substr(at, end - at);
            const size_t hash = line.find('#');
            if (hash != std::string::npos) line.resize(hash);
            out.push_back(line);
            at = end + 1;
        }
        return out;
    }();
    for (const std::string& line : lines) {
        const std::vector<std::string> w = Words(line);
        for (size_t i = 0; i < w.size(); ++i) {
            if (w[i] == "on") continue;
            if (w[i] == "off") {
                s.on = false;
                continue;
            }
            float n = 0.0f;
            if (w[i] == "slots" && i + 1 < w.size() && Number(w[i + 1], 1.0f, static_cast<float>(kMostSlots), &n)) {
                s.slots = static_cast<int>(n + 0.5f);
                ++i;
                continue;
            }
            ++s.unknown;
        }
    }
    return s;
}

// --- The loadout --------------------------------------------------------------------------------

inline bool Equippable(Spell s) { return s != Spell::Guide && s != Spell::Count && InfoOf(s) != nullptr; }
inline bool Secret(Spell s) {
    const SpellInfo* info = InfoOf(s);
    return info && info->secret;
}

struct Loadout {
    std::vector<Spell> equipped;  // in slot order
    uint32_t found = 0;           // secret spells cast once (a bit a Spell)
    bool firstRun = false;        // the mod's own choice (Default), not changed by the player
    signs::Book book;             // the player's own sign chains (JutsuSigns.h; docs/JUTSU-SIGNS.md)
};

inline constexpr uint32_t kEverySpell = 0xFFFFFFFFu;  // every spell has its code (a castable mask)
inline bool Castable(uint32_t mask, Spell s) { return s != Spell::Count && ((mask >> static_cast<int>(s)) & 1u) != 0; }

inline bool Known(const Loadout& l, Spell s) {
    return !Secret(s) || ((l.found >> static_cast<int>(s)) & 1u) != 0;
}

inline int SlotOf(const Loadout& l, Spell s) {
    for (size_t i = 0; i < l.equipped.size(); ++i) {
        if (l.equipped[i] == s) return static_cast<int>(i);
    }
    return -1;
}

// The first-run loadout: every jutsu learned from the start (tier 0) that is not secret and can be
// cast (`castable`: JutsuArts.h CastableMask), in the table's order, up to `slots` (the six basics
// first).
inline Loadout Default(int slots = kDefaultSlots, uint32_t castable = kEverySpell) {
    Loadout l;
    l.firstRun = true;
    for (int i = 0; i < kSpellTableCount; ++i) {
        const Spell s = kSpellTable[i].spell;
        if (Equippable(s) && !Secret(s) && Castable(castable, s) && kSpellTable[i].tier == 0 &&
            static_cast<int>(l.equipped.size()) < slots) {
            l.equipped.push_back(s);
        }
    }
    return l;
}

// A first-run loadout the player has not changed, worked out again (an art built since, the slots
// changed). True if it is another now. Any other loadout is left as it is.
inline bool Refresh(Loadout* l, int slots, uint32_t castable) {
    if (!l->firstRun) return false;
    Loadout now = Default(slots, castable);
    if (now.equipped == l->equipped) return false;
    l->equipped = now.equipped;
    return true;
}

// More equipped than `slots` (jutsu_loadout.txt's slots made fewer): the last ones taken off.
// How many were.
inline int Fit(Loadout* l, int slots) {
    int dropped = 0;
    while (static_cast<int>(l->equipped.size()) > slots && slots >= 0) {
        l->equipped.pop_back();
        ++dropped;
    }
    return dropped;
}

// What a sign of `s` may do.
enum class Gate : uint8_t {
    Cast,      // equipped (or the loadout off, or the guide)
    Discover,  // a secret jutsu not found yet: its first cast goes, and finds it
    Refused,   // not equipped: nothing happens
};

inline const char* GateName(Gate g) {
    switch (g) {
        case Gate::Cast: return "equipped";
        case Gate::Discover: return "a secret, found by this cast";
        case Gate::Refused: return "not equipped";
    }
    return "?";
}

inline Gate Check(const Loadout& l, Spell s, bool on) {
    if (!on || !Equippable(s)) return Gate::Cast;
    if (SlotOf(l, s) >= 0) return Gate::Cast;
    if (Secret(s) && !Known(l, s)) return Gate::Discover;
    return Gate::Refused;
}

enum class Change : uint8_t { Equipped, TakenOff, Full, Unknown, NotJutsu, Already };

inline const char* ChangeName(Change c) {
    switch (c) {
        case Change::Equipped: return "equipped";
        case Change::TakenOff: return "taken off";
        case Change::Full: return "every slot is taken";
        case Change::Unknown: return "a secret not found yet";
        case Change::NotJutsu: return "not a jutsu to equip";
        case Change::Already: return "nothing to change";
    }
    return "?";
}

inline Change Equip(Loadout* l, Spell s, int slots) {
    if (!Equippable(s)) return Change::NotJutsu;
    if (!Known(*l, s)) return Change::Unknown;
    if (SlotOf(*l, s) >= 0) return Change::Already;
    if (static_cast<int>(l->equipped.size()) >= slots) return Change::Full;
    l->equipped.push_back(s);
    l->firstRun = false;
    return Change::Equipped;
}

inline Change TakeOff(Loadout* l, Spell s) {
    const int at = SlotOf(*l, s);
    if (at < 0) return Change::Already;
    l->equipped.erase(l->equipped.begin() + at);
    l->firstRun = false;
    return Change::TakenOff;
}

// `in` in the slot of `out`, which is taken off (every slot full: the page asks which; the owner,
// 2026-12-17: "for some reason I can't equip Ghost Host"). Equipped: done; Already: `out` is not
// equipped, or `in` is; else as Equip.
inline Change Replace(Loadout* l, Spell out, Spell in) {
    if (!Equippable(in)) return Change::NotJutsu;
    if (!Known(*l, in)) return Change::Unknown;
    const int at = SlotOf(*l, out);
    if (at < 0 || SlotOf(*l, in) >= 0) return Change::Already;
    l->equipped[static_cast<size_t>(at)] = in;
    l->firstRun = false;
    return Change::Equipped;
}

// A secret jutsu's first cast: found, and equipped when a slot is free. True if it is new.
inline bool Found(Loadout* l, Spell s, int slots, bool* equipped = nullptr) {
    if (equipped) *equipped = false;
    if (!Secret(s) || Known(*l, s)) return false;
    l->found |= 1u << static_cast<int>(s);
    const Change c = Equip(l, s, slots);
    if (equipped) *equipped = c == Change::Equipped;
    return true;
}

// The record's text: the header, `first_run` (not changed by the player), `found <id>` lines, then
// `equip <id>` in slot order. (A build from before `first_run` reads the rest and drops that line.)
inline std::string SaveText(const Loadout& l) {
    std::string out = std::string(kHeader) + "\n";
    if (l.firstRun) out += "first_run\n";
    for (int i = 0; i < kSpells; ++i) {
        if ((l.found >> i) & 1u) out += std::string("found ") + SpellId(static_cast<Spell>(i)) + "\n";
    }
    for (Spell s : l.equipped) out += std::string("equip ") + SpellId(s) + "\n";
    out += signs::BookLines(l.book);  // `sign <id> clap|seal <signs>`: a build from before them drops them
    return out;
}

// A record read back. False: not one (no header). `bad`: lines not understood (a spell this
// build does not know, an equip twice, a secret equipped before it was found). `old`: lines with
// an old id, read as the art that replaced it (Jutsu.h SpellOfId), in the same slot.
inline bool LoadText(const std::string& text, Loadout* out, int* bad = nullptr, int* old = nullptr) {
    int badLines = 0;
    int oldIds = 0;
    std::vector<std::vector<std::string>> lines;
    size_t at = 0;
    bool header = false;
    while (at <= text.size()) {
        size_t end = text.find('\n', at);
        if (end == std::string::npos) end = text.size();
        std::string line = text.substr(at, end - at);
        at = end + 1;
        const size_t hash = line.find('#');
        if (hash != std::string::npos) line.resize(hash);
        std::vector<std::string> w = Words(line);
        if (w.empty()) continue;
        if (!header) {
            if (w.size() == 2 && w[0] + " " + w[1] == kHeader) {
                header = true;
                continue;
            }
            if (bad) *bad = 1;
            return false;
        }
        lines.push_back(std::move(w));
    }
    if (!header) {
        if (bad) *bad = 0;
        return false;
    }
    Loadout l;
    bool firstRun = false;
    for (const auto& w : lines) {  // found first: a secret's equip may come before it in the file
        Spell s = Spell::Count;
        if (w.size() == 2 && w[0] == "found" && SpellOfId(w[1], &s) && Secret(s)) l.found |= 1u << static_cast<int>(s);
    }
    for (const auto& w : lines) {
        Spell s = Spell::Count;
        bool wasOld = false;
        if (w.size() == 1 && w[0] == "first_run") {
            firstRun = true;
            continue;
        }
        if (w.size() == 2 && w[0] == "found" && SpellOfId(w[1], &s) && Secret(s)) continue;
        if (const int sign = signs::ReadBookLine(w, &l.book)) {
            if (sign < 0) ++badLines;
            continue;
        }
        if (w.size() == 2 && w[0] == "equip" && SpellOfId(w[1], &s, &wasOld) &&
            Equip(&l, s, kMostSlots) == Change::Equipped) {
            if (wasOld) ++oldIds;
            continue;
        }
        ++badLines;
    }
    l.firstRun = firstRun;
    *out = l;
    if (bad) *bad = badLines;
    if (old) *old = oldIds;
    return true;
}

// For the log: "ghost_host, kemuri (found: kanashibari)".
inline std::string Describe(const Loadout& l) {
    std::string out;
    for (Spell s : l.equipped) out += (out.empty() ? "" : ", ") + std::string(SpellId(s));
    if (out.empty()) out = "nothing";
    std::string found;
    for (int i = 0; i < kSpells; ++i) {
        if ((l.found >> i) & 1u) found += (found.empty() ? "" : ", ") + std::string(SpellId(static_cast<Spell>(i)));
    }
    if (!found.empty()) out += " (found: " + found + ")";
    if (l.firstRun) out += " (the first run's, not changed)";
    return out;
}

// --- The signs in words -----------------------------------------------------------------------

// One two-hand sign as the player says it: "left forward, right back", "both back". Anything not
// a plain 90-degree tip about x is the sign's own text (HandSigns.h SignText).
inline std::string SignWords(const handsigns::Sign& s, float step) {
    const int unit = static_cast<int>(step + 0.5f);
    const bool plain = !s.OffAxis() && (s.l == 0 || std::abs(s.l * unit) == 90) &&
                       (s.r == 0 || std::abs(s.r * unit) == 90);
    if (!plain) return handsigns::SignText(s, step);
    auto way = [](int bin) { return bin > 0 ? "forward" : "back"; };
    if (s.l != 0 && s.r != 0 && (s.l > 0) == (s.r > 0)) return std::string("both ") + way(s.l);
    std::string out;
    if (s.l != 0) out += std::string("left ") + way(s.l);
    if (s.r != 0) out += (out.empty() ? "" : ", ") + std::string("right ") + way(s.r);
    return out;
}

// A spell's signs in the hand-sign table ("" when the table has none for it). An old id in a player's
// own table is the art that took its place.
inline std::string ClapWords(const handsigns::Config& c, const std::string& effect) {
    if (!c.on) return "";
    Spell want = Spell::Count;
    const bool known = SpellOfId(effect, &want);
    for (const handsigns::Spell& spell : c.spells) {
        Spell is = Spell::Count;
        if (spell.effect != effect && !(known && SpellOfId(spell.effect, &is) && is == want)) continue;
        std::string out;
        for (const handsigns::Sign& sign : spell.signs) out += (out.empty() ? "" : "; then ") + SignWords(sign, c.step);
        return out;
    }
    return "";
}

// The one-hand seal's tips for a spell in `table` ("tip forward", "out, then in"); "" none.
inline std::string TipWords(const std::string& effect, const onehandseal::Table& table) {
    for (int k = 0; k < table.count; ++k) {
        const onehandseal::Entry& e = table.rows[k];
        if (effect != e.effect) continue;
        std::string out;
        for (int i = 0; i < e.count; ++i) out += (i ? ", then " : "tip ") + std::string(onehandseal::TipName(e.tips[i]));
        return out;
    }
    return "";
}

inline std::string TipWords(const std::string& effect) { return TipWords(effect, onehandseal::FullTable()); }

// --- The page (InGameMenu.h, PageContent::side) -----------------------------------------------

// What the game side knows of a spell now (JutsuGame.cpp's costs, the hand-sign table).
struct SpellNow {
    float cost = 0.0f;        // the gate's cost now (Ki while on, else Resolve)
    bool smokeFirst = false;  // one smoke bomb pays first
    bool selfPays = false;    // its own file spends (the cost is the gate's check)
    std::string clap;         // the two-hand signs in words ("" none in the table)
    // The player's own chains (JutsuSigns.h): `seal` the one-hand tips in words, used when `fromBook`.
    std::string seal;
    bool fromBook = false;
    bool built = true;        // it can be cast (its code is registered); else the list leaves it out
    // What the player reads of it when it is not the table's (an old spell's, until the art that
    // takes its place is registered: JutsuArts.h ShownOf); nullptr: the table's.
    const char* name = nullptr;
    const char* kanji = nullptr;
    const char* button = nullptr;
    const char* says = nullptr;
};

struct PageIn {
    const Loadout* loadout = nullptr;
    Settings settings;
    std::string unit = "Ki";
    SpellNow spells[kSpells];
    const onehandseal::Table* tips = nullptr;  // the one-hand table in use (nullptr: the full one)
};

// The row as the player reads it now.
inline SpellInfo RowNow(const SpellInfo& row, const SpellNow& now) {
    SpellInfo r = row;
    if (now.name) {
        r.name = now.name;
        r.kanji = now.kanji ? now.kanji : "";
        r.button = now.button ? now.button : "";
        r.says = now.says ? now.says : "";
        r.school = School::None;  // an old spell has no school
    }
    return r;
}

enum class View : uint8_t { List, Detail, Replace };  // Replace: which jutsu `spell` takes the place of

struct PageState {
    View view = View::List;
    Spell spell = Spell::Count;
    int first = 0;  // the list's first jutsu shown (kPerPage a page, More for the next)
    int slot = 0;   // Replace: the first slot shown
};

// The list's jutsu a page: the side column's rows less one for More (InGameMenu.h kSideRows), when
// there are more jutsu than rows (14 since the onryō's arts).
inline constexpr int kPerPage = ingamemenu::kSideRows - 1;

struct RowAsk {
    enum class What : uint8_t { None, Pick, Equip, TakeOff, List, More, Swap, Replace } what = What::None;
    Spell spell = Spell::Count;
};

// The jutsu the list shows, in the table's order: everything but the guide that can be cast
// (`castable`), and one equipped that cannot (so it can be taken off).
inline bool Listed(Spell s, uint32_t castable, const Loadout* l = nullptr) {
    return Equippable(s) && (Castable(castable, s) || (l && SlotOf(*l, s) >= 0));
}
inline int ListCount(uint32_t castable = kEverySpell, const Loadout* l = nullptr) {
    int n = 0;
    for (const SpellInfo& row : kSpellTable) n += Listed(row.spell, castable, l) ? 1 : 0;
    return n;
}

// The next page's first jutsu (back to the first after the last).
inline int NextFirst(int first, uint32_t castable = kEverySpell, const Loadout* l = nullptr) {
    const int n = ListCount(castable, l);
    if (n <= ingamemenu::kSideRows) return 0;
    const int next = (first < 0 ? 0 : first) + kPerPage;
    return next >= n ? 0 : next;
}

inline RowAsk ParseRow(const std::string& id) {
    RowAsk a;
    if (id == "list") {
        a.what = RowAsk::What::List;
        return a;
    }
    if (id == "more") {
        a.what = RowAsk::What::More;
        return a;
    }
    const size_t colon = id.find(':');
    if (colon == std::string::npos) return a;
    const std::string verb = id.substr(0, colon);
    Spell s = Spell::Count;
    if (!SpellOfId(id.substr(colon + 1), &s)) return a;
    a.spell = s;
    if (verb == "pick") a.what = RowAsk::What::Pick;
    if (verb == "equip") a.what = RowAsk::What::Equip;
    if (verb == "takeoff") a.what = RowAsk::What::TakeOff;
    if (verb == "swap") a.what = RowAsk::What::Swap;        // Equip with every slot full: which to replace
    if (verb == "replace") a.what = RowAsk::What::Replace;  // `spell` gives its slot
    if (a.what == RowAsk::What::None) a.spell = Spell::Count;
    return a;
}

// The cost as the page says it: "Ki 2 (x1.25 with two hands)", "one smoke bomb, or Ki 1".
inline std::string CostWords(const SpellNow& n, const std::string& unit, bool off) {
    char b[96];
    if (n.cost <= 0.0f) {
        std::snprintf(b, sizeof(b), "%s", n.selfPays ? "its own (its file's)" : "free");
    } else if (n.smokeFirst) {
        std::snprintf(b, sizeof(b), "one smoke bomb, or %s %g", unit.c_str(), n.cost);
    } else {
        std::snprintf(b, sizeof(b), "%s %g", unit.c_str(), n.cost);
    }
    return off ? std::string(b) + " (Ki off)" : std::string(b);
}

// Words cut into lines of at most `width` characters (UTF-8 continuation bytes not counted).
inline std::vector<std::string> Wrap(const std::string& text, size_t width) {
    std::vector<std::string> out;
    std::string line;
    size_t len = 0;
    auto chars = [](const std::string& w) {
        size_t n = 0;
        for (char c : w) n += (static_cast<unsigned char>(c) & 0xC0) == 0x80 ? 0 : 1;
        return n;
    };
    for (const std::string& w : Words(text)) {
        const size_t wl = chars(w);
        if (!line.empty() && len + 1 + wl > width) {
            out.push_back(line);
            line.clear();
            len = 0;
        }
        line += (line.empty() ? "" : " ") + w;
        len += (len ? 1 : 0) + wl;
    }
    if (!line.empty()) out.push_back(line);
    return out;
}

inline constexpr size_t kLineChars = 46;  // a line left of the side column, at scale 2

// The name with its icon and kanji: "⛩ Shuradō: Kanashibari  修羅道・金縛り".
inline std::string FullName(const SpellInfo& info) {
    std::string out;
    if (info.icon && *info.icon) out += std::string(info.icon) + " ";
    out += info.name;
    if (info.kanji && *info.kanji) out += std::string("  ") + info.kanji;
    return out;
}

inline ingamemenu::PageContent Build(const PageState& st, const PageIn& in) {
    using ingamemenu::PageContent;
    using ingamemenu::PageRow;
    PageContent p;
    p.title = "Jutsu";
    p.side = true;
    static const Loadout kNone;
    const Loadout& l = in.loadout ? *in.loadout : kNone;
    const int slots = in.settings.slots;
    uint32_t castable = 0;
    for (int i = 0; i < kSpells; ++i) castable |= in.spells[i].built ? 1u << i : 0u;
    auto add = [&](const std::string& line) {
        if (p.lines.size() < static_cast<size_t>(ingamemenu::kMaxLines)) p.lines.push_back(line);
    };
    const SpellInfo* info = st.view != View::List ? InfoOf(st.spell) : nullptr;
    if (!info || !Listed(st.spell, castable, &l)) {
        // The list: what is equipped on the left, every jutsu on the right (ticked: equipped).
        char head[96];
        if (in.settings.on) {
            std::snprintf(head, sizeof(head), "Equipped: %d of %d slots. Only these cast.",
                          static_cast<int>(l.equipped.size()), slots);
        } else {
            std::snprintf(head, sizeof(head), "The loadout is off: every jutsu casts.");
        }
        add(head);
        // A page of them (kPerPage, then More) when they are more than the side column holds.
        const int count = ListCount(castable, &l);
        const bool paged = count > ingamemenu::kSideRows;
        const int first = paged && st.first > 0 && st.first < count ? st.first : 0;
        int index = -1;
        for (int i = 0; i < kSpellTableCount; ++i) {
            if (!Listed(kSpellTable[i].spell, castable, &l)) continue;
            const SpellInfo row = RowNow(kSpellTable[i], in.spells[i]);
            ++index;
            if (paged && (index < first || index >= first + kPerPage)) continue;
            const bool known = Known(l, row.spell);
            const int slot = SlotOf(l, row.spell);
            char mark[8];
            std::snprintf(mark, sizeof(mark), slot >= 0 ? "%d. " : "-  ", slot + 1);
            if (!known) {
                add(std::string("   ") + kSecretText);
            } else {
                const SpellNow& now = in.spells[static_cast<int>(row.spell)];
                std::string line = mark;
                if (row.icon && *row.icon) line += std::string(row.icon) + " ";
                line += std::string(row.name) + " (" +
                        (now.built ? CostWords(now, in.unit, false) : std::string("not built yet")) + ")";
                if (row.kanji && *row.kanji) line += std::string("  ") + row.kanji;
                add(line);
            }
            PageRow r;
            r.id = std::string("pick:") + row.id;
            r.label = known ? (row.button && *row.button ? row.button : row.name) : "???";
            r.toggle = true;
            r.ticked = slot >= 0;
            p.rows.push_back(r);
        }
        if (paged) {
            PageRow more;
            more.id = "more";
            const int shown = first + kPerPage < count ? first + kPerPage : count;
            char label[48];
            std::snprintf(label, sizeof(label), "More (%d-%d of %d)", first + 1, shown, count);
            more.label = label;  // one word and its count (InGameMenu.h OneWord)
            p.rows.push_back(more);
        }
        if (p.lines.size() < static_cast<size_t>(ingamemenu::kMaxLines)) {
            add(paged ? "Pick one: its signs, Equip or Unequip. More: the rest." : "Pick one: its signs, Equip or Unequip.");
        }
        return p;
    }

    // One jutsu: its name, what it does, its cost and signs, and Equip or Unequip (one word a button,
    // InGameMenu.h OneWord; with every slot full Equip asks which one it takes the place of).
    const Spell s = st.spell;
    const bool known = Known(l, s);
    const int slot = SlotOf(l, s);
    if (st.view == View::Replace && known && slot < 0 && !l.equipped.empty()) {
        const SpellInfo shown = RowNow(*info, in.spells[static_cast<int>(s)]);
        add("Every slot is full.");
        for (const std::string& line : Wrap(std::string("Pick the one ") + shown.name + " takes the place of:", kLineChars)) {
            add(line);
        }
        const int n = static_cast<int>(l.equipped.size());
        const bool paged = n + 1 > ingamemenu::kSideRows;
        const int each = paged ? ingamemenu::kSideRows - 2 : n;
        const int first = paged && st.slot > 0 && st.slot < n ? st.slot : 0;
        for (int i = first; i < n && i < first + each; ++i) {
            const Spell out = l.equipped[static_cast<size_t>(i)];
            const SpellInfo row = RowNow(*InfoOf(out), in.spells[static_cast<int>(out)]);
            char num[8];
            std::snprintf(num, sizeof(num), "%d. ", i + 1);
            add(num + std::string(row.name));
            PageRow r;
            r.id = std::string("replace:") + row.id;
            r.label = row.button && *row.button ? row.button : row.name;
            p.rows.push_back(r);
        }
        if (paged) {
            PageRow more;
            more.id = "more";
            more.label = "More";
            p.rows.push_back(more);
        }
        PageRow back;
        back.id = std::string("pick:") + info->id;
        back.label = "Back";
        p.rows.push_back(back);
        return p;
    }
    if (!known) {
        add(kSecretText);
        add("Cast it once and it is yours.");
    } else {
        const SpellNow& now = in.spells[static_cast<int>(s)];
        const SpellInfo shown = RowNow(*info, now);
        add(FullName(shown));
        for (const std::string& line : Wrap(shown.says ? shown.says : "", kLineChars)) add(line);
        if (shown.school != School::None) {
            const SchoolInfo& school = SchoolOf(shown.school);
            add(std::string("School: ") + school.name + " " + school.kanji + (info->tier > 0 ? ", earned" : ""));
        }
        add("Cost: " + CostWords(now, in.unit, false) + (info->twoHandsOnly ? "" : ", x1.25 with two hands"));
        if (info->secret) {
            // A secret's sign is never shown (Jutsu.h SpellInfo), even once found.
            add("Two hands: the secret sign you found.");
        } else {
            add("Two hands: " + (now.clap.empty() ? std::string("none in hand_signs.txt") : now.clap));
        }
        if (info->twoHandsOnly) {
            add("One hand, fists: no; two hands only.");
        } else {
            const std::string tips = now.fromBook ? now.seal : in.tips ? TipWords(info->id, *in.tips) : TipWords(info->id);
            add("One hand: " + (tips.empty() ? std::string("none") : tips));
            add("Fists: " + (tips.empty() ? std::string("none") : "both, " + tips));
        }
        char b[96];
        if (!now.built) {
            std::snprintf(b, sizeof(b), "Not built yet: its sign does nothing.");
        } else if (slot >= 0) {
            std::snprintf(b, sizeof(b), "Equipped, slot %d of %d.", slot + 1, slots);
        } else if (in.settings.on && static_cast<int>(l.equipped.size()) >= slots) {
            std::snprintf(b, sizeof(b), "Every slot is full: Equip replaces one.");
        } else if (in.settings.on) {
            std::snprintf(b, sizeof(b), "Not equipped: its sign does nothing.");
        } else {
            std::snprintf(b, sizeof(b), "Not equipped (the loadout is off: it casts).");
        }
        add(b);
    }
    if (known) {
        PageRow r;
        if (slot >= 0) {
            r.id = std::string("takeoff:") + info->id;
            r.label = "Unequip";
        } else if (static_cast<int>(l.equipped.size()) >= slots) {
            r.id = std::string("swap:") + info->id;  // every slot full: which one it replaces
            r.label = "Equip";
        } else {
            r.id = std::string("equip:") + info->id;
            r.label = "Equip";
        }
        p.rows.push_back(r);
    }
    PageRow back;
    back.id = "list";
    back.label = "Back";  // to the list of every jutsu
    p.rows.push_back(back);
    return p;
}

}  // namespace tsv::jutsu::loadout
