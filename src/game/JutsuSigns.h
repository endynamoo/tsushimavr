#pragma once

// The player's own signs, and the jutsu levels (2026-12-18, docs/JUTSU-SIGNS.md). The owner: "The jutsu
// need to have customizable input ... the jutsus should have levels and If it's one hand sign it's level
// one and if it's two it's level two and three is level three"; "all should be customizable so it's like
// the users creates their Onryo".
//
// Each art has a chain of up to kMostLevels signs a way: the clap (the two-hand seal stance's signs,
// HandSigns.h: "R+90", "L-90R+90") and the seal (the one-hand seal's tips, OneHandSeal.h: "forward",
// "back", "in", "out"; the fist seal reads the same). Level N is cast by the chain's first N signs, up
// to the rank learned in the skill tree (the recognizers get only the levels learned: with rank I the
// first sign casts at once; with more, a sign that could go on waits HandSigns.h kAloneS, or the hands
// letting go).
//
// The one rule between arts: among the arts that cast now, no two share a FIRST sign in a way; after
// it the chain is the art's alone. The Guide's first signs (L-90; the seal's out, its chain "out out")
// and the secret's (L+90R-90) are reserved; their chains are fixed (never in the book, never shown).
//
// The book: the chains the player changed (the rest are kDefaults), kept in the loadout's record
// (JutsuLoadout.h Loadout::book: per save slot, and current.jutsu).
//
// Pure: tests/jutsu_signs_selftest.cpp. The game's side: JutsuLoadoutGame.cpp (the book, the
// recording), xr/HeadTracking.cpp (the tables, the casts), SkillTree.h (the Skills page's Signs).

#include <atomic>
#include <cstdint>
#include <string>
#include <vector>

#include "game/HandSigns.h"
#include "game/Jutsu.h"
#include "game/OneHandSeal.h"

namespace tsv::jutsu::signs {

enum class Way : uint8_t { Clap, Seal };
inline constexpr int kWays = 2;
inline constexpr int kMostLevels = 3;
inline constexpr float kBookStep = 90.0f;      // the book's signs are written in degrees, steps of 90
inline constexpr uint64_t kRecordMs = 60000;   // a recording waits this long for the signs
inline constexpr const char* kRecordEffect = "rec";
inline constexpr const char* kRecordSeal = "rec:";  // the seal's recording rows: "rec:back in"

inline const char* WayId(Way w) { return w == Way::Clap ? "clap" : "seal"; }
inline const char* WayName(Way w) { return w == Way::Clap ? "the clap" : "the one-hand seal"; }
inline bool WayOfId(const std::string& id, Way* out) {
    if (id != "clap" && id != "seal") return false;
    *out = id == "clap" ? Way::Clap : Way::Seal;
    return true;
}

// --- The shipped chains ---------------------------------------------------------------------------
//
// Today's first signs kept where they can be: the first-run six (Gofu, Hitodama, Urami, Onibi, Ikazuchi,
// Tsukumo) and the owner's six (Urami, Sumigakure, Ikazuchi, Tsukumo, Genjutsu, the secret) each have
// six different first clap signs (tests/jutsu_signs_selftest.cpp). The seal has 4 tips, all free as a first
// tip (the owner, 2026-12-18: "free it up"): the Guide is `out out`, so only a chain that STARTS `out out`
// is reserved. At most 4 equipped arts have a seal chain at once; an art whose first tip is `out` waits
// `alone` at the clasp even at rank I (`out` might still become the Guide's `out out`).
struct Default {
    Spell spell;
    const char* clap;
    const char* seal;  // "" none (two hands only)
};

inline constexpr Default kDefaults[] = {
    {Spell::Gofu, "R+90 L+90 R-90", "back in out"},
    {Spell::Hitodama, "L-90R+90 L-90 L+90", "back out in"},
    {Spell::Urami, "L-90R-90 L+90R+90 R+90", "forward back forward"},
    {Spell::Onibi, "L+90R+90 R+90 L+90", "in forward back"},
    {Spell::Ikazuchi, "L+90 L+90 R+90", "in in forward"},
    {Spell::Tsukumo, "R-90 R+90 L+90", "back forward in"},
    {Spell::Sumigakure, "L-90R+90 R-90 L-90", "back in back"},
    {Spell::GhostHost, "R+90 L+90 L-90R-90", "forward in back"},
    {Spell::Genjutsu, "L+90R+90 R-90 L-90", "in out forward"},
    {Spell::Kagefumi, "L-90R+90 R+90 L+90", "back in forward"},
    {Spell::Reigan, "L-90R+90 L+90 R+90", "back in in"},
    {Spell::Nukegara, "L-90R+90 L-90 R-90", "back in out"},
    {Spell::Shijima, "L-90R+90 L-90R+90 L+90R+90", ""},
};

// The fixed chains (never in the book): the secret's and the Guide's.
inline constexpr const char* kSecretClap = "L+90R-90 out in";
inline constexpr const char* kGuideClap = "L-90";
inline constexpr const char* kGuideSeal = "out out";

// The plain signs a chain may use, in the order a free first sign is given (the clap's last two are
// reserved as first signs; every seal tip may be one, 2026-12-18).
inline constexpr const char* kClapSigns[] = {"R+90", "L+90", "R-90", "L+90R+90", "L-90R-90", "L-90R+90", "L-90", "L+90R-90"};
inline constexpr int kClapFirsts = 6;
inline constexpr const char* kSealSigns[] = {"forward", "in", "back", "out"};
inline constexpr int kSealFirsts = 4;

inline bool Fixed(Spell s) { return s == Spell::Kanashibari || s == Spell::Guide; }

// An art whose chains the player sets.
inline bool Editable(Spell s) { return s < Spell::Count && !Fixed(s) && InfoOf(s) != nullptr; }

inline bool TwoHandsOnly(Spell s) {
    const SpellInfo* info = InfoOf(s);
    return !info || info->twoHandsOnly;
}

inline const Default* DefaultOf(Spell s) {
    for (const Default& d : kDefaults) {
        if (d.spell == s) return &d;
    }
    return nullptr;
}

// --- Chains in words ------------------------------------------------------------------------------

// One sign of the way, written the book's way ("L-90R+90", "back"); false: not a plain sign of it.
inline bool CanonSign(Way w, const std::string& word, std::string* out) {
    if (w == Way::Seal) {
        for (const char* t : kSealSigns) {
            if (word == t) {
                *out = t;
                return true;
            }
        }
        return false;
    }
    handsigns::Sign sign;
    if (!handsigns::ParseSign(word, &sign, kBookStep) || sign.Tip() || sign.OffAxis()) return false;
    if (sign.l < -1 || sign.l > 1 || sign.r < -1 || sign.r > 1) return false;  // no 180
    *out = handsigns::SignText(sign, kBookStep);
    return true;
}

// A chain of the way in the book's words: 1..kMostLevels plain signs. False: not one.
inline bool Canon(Way w, const std::string& text, std::string* out) {
    const std::vector<std::string> words = handsigns::Words(text);
    if (words.empty() || static_cast<int>(words.size()) > kMostLevels) return false;
    std::string chain;
    for (const std::string& word : words) {
        std::string one;
        if (!CanonSign(w, word, &one)) return false;
        chain += (chain.empty() ? "" : " ") + one;
    }
    *out = chain;
    return true;
}

inline std::string FirstOf(const std::string& chain) {
    const std::vector<std::string> words = handsigns::Words(chain);
    return words.empty() ? "" : words[0];
}

inline int CountOf(const std::string& chain) { return static_cast<int>(handsigns::Words(chain).size()); }

// The chain's first `n` signs.
inline std::string FirstSigns(const std::string& chain, int n) {
    std::string out;
    int i = 0;
    for (const std::string& word : handsigns::Words(chain)) {
        if (i++ >= n) break;
        out += (out.empty() ? "" : " ") + word;
    }
    return out;
}

// The fixed art a first sign of the way is reserved for, else Spell::Count.
inline Spell ReservedBy(Way w, const std::string& first) {
    if (w == Way::Clap) {
        if (first == FirstOf(kGuideClap)) return Spell::Guide;
        if (first == FirstOf(kSecretClap)) return Spell::Kanashibari;
        return Spell::Count;
    }
    return Spell::Count;  // every seal tip may start an art's chain; `out out` is the Guide's (ReservedChain)
}

// The fixed art a whole chain of the way runs into, else Spell::Count: the seal's `out out` (the Guide's).
inline Spell ReservedChain(Way w, const std::string& chain) {
    if (w != Way::Seal) return Spell::Count;
    const std::string g = kGuideSeal;
    return chain.compare(0, g.size(), g) == 0 && (chain.size() == g.size() || chain[g.size()] == ' ') ? Spell::Guide
                                                                                                      : Spell::Count;
}

// --- The book -------------------------------------------------------------------------------------

struct Book {
    std::string own[kSpells][kWays];  // the player's chain in the book's words; "" the default
    bool seeded = false;              // hand_signs.txt's own spell lines were read into it once
    bool operator==(const Book& o) const {
        for (int i = 0; i < kSpells; ++i) {
            for (int w = 0; w < kWays; ++w) {
                if (own[i][w] != o.own[i][w]) return false;
            }
        }
        return seeded == o.seeded;
    }
    bool operator!=(const Book& o) const { return !(*this == o); }
};

// The chain of `s` in the way now: the fixed one, the player's, else the default ("" none).
inline std::string ChainOf(const Book& b, Spell s, Way w) {
    if (s == Spell::Kanashibari) return w == Way::Clap ? kSecretClap : "";
    if (s == Spell::Guide) return w == Way::Clap ? kGuideClap : kGuideSeal;
    if (!Editable(s)) return "";
    if (w == Way::Seal && TwoHandsOnly(s)) return "";
    const std::string& own = b.own[static_cast<int>(s)][static_cast<int>(w)];
    if (!own.empty()) return own;
    const Default* d = DefaultOf(s);
    return d ? (w == Way::Clap ? d->clap : d->seal) : "";
}

inline bool IsOwn(const Book& b, Spell s, Way w) {
    return Editable(s) && !b.own[static_cast<int>(s)][static_cast<int>(w)].empty();
}

// Sets the player's chain (one equal to the default is the default again).
inline void SetChain(Book* b, Spell s, Way w, const std::string& chain) {
    if (!Editable(s)) return;
    const Default* d = DefaultOf(s);
    const char* def = d ? (w == Way::Clap ? d->clap : d->seal) : "";
    b->own[static_cast<int>(s)][static_cast<int>(w)] = chain == def ? "" : chain;
}

// The record's lines ("sign gofu clap R+90 L+90 R-90"), the player's chains only.
inline std::string BookLines(const Book& b) {
    std::string out;
    for (int i = 0; i < kSpells; ++i) {
        for (int w = 0; w < kWays; ++w) {
            if (b.own[i][w].empty()) continue;
            out += std::string("sign ") + SpellId(static_cast<Spell>(i)) + " " + WayId(static_cast<Way>(w)) + " " +
                   b.own[i][w] + "\n";
        }
    }
    if (b.seeded) out += "signs_seeded\n";
    return out;
}

// One line of the record: 1 read into the book, 0 not a sign line, -1 a sign line not understood.
inline int ReadBookLine(const std::vector<std::string>& w, Book* b) {
    if (w.size() == 1 && w[0] == "signs_seeded") {
        b->seeded = true;
        return 1;
    }
    if (w.empty() || w[0] != "sign") return 0;
    Spell s = Spell::Count;
    Way way = Way::Clap;
    if (w.size() < 4 || !SpellOfId(w[1], &s) || !Editable(s) || !WayOfId(w[2], &way)) return -1;
    std::string text;
    for (size_t i = 3; i < w.size(); ++i) text += (text.empty() ? "" : " ") + w[i];
    std::string chain;
    if (!Canon(way, text, &chain) || (way == Way::Seal && TwoHandsOnly(s))) return -1;
    SetChain(b, s, way, chain);
    return 1;
}

// --- The arts that cast, and their levels ---------------------------------------------------------

struct Row {
    Spell spell = Spell::Count;
    std::string chain;  // the book's words
    int levels = 1;     // the levels it casts now: min(the chain's signs, the rank learned)
    int learned = 1;
};

// An art left without a chain in a way: its first sign reserved, or another's (`by`).
struct Left {
    Spell spell = Spell::Count;
    Way way = Way::Clap;
    std::string first;
    Spell by = Spell::Count;  // the art that has it (Guide, Kanashibari: reserved)
};

struct Plan {
    std::vector<Row> rows[kWays];
    std::vector<Left> left;
};

inline int Learned(int rank) { return rank < 1 ? 1 : rank > kMostLevels ? kMostLevels : rank; }

// `casting`: the arts that cast now, the ones that keep their first signs first (the equipped in slot
// order); fixed arts are skipped (their chains are always in the tables). `learned`: each art's rank.
inline Plan MakePlan(const Book& b, const std::vector<Spell>& casting, const int learned[kSpells]) {
    Plan p;
    for (int w = 0; w < kWays; ++w) {
        const Way way = static_cast<Way>(w);
        std::vector<std::pair<std::string, Spell>> taken;
        for (Spell s : casting) {
            if (!Editable(s)) continue;
            bool twice = false;
            for (const Row& r : p.rows[w]) twice = twice || r.spell == s;
            if (twice) continue;
            const std::string chain = ChainOf(b, s, way);
            if (chain.empty()) continue;
            const std::string first = FirstOf(chain);
            Spell by = ReservedBy(way, first);
            if (by == Spell::Count) by = ReservedChain(way, chain);
            for (const auto& t : taken) {
                if (by == Spell::Count && t.first == first) by = t.second;
            }
            if (by != Spell::Count) {
                p.left.push_back(Left{s, way, first, by});
                continue;
            }
            taken.emplace_back(first, s);
            Row r;
            r.spell = s;
            r.chain = chain;
            r.learned = Learned(learned ? learned[static_cast<int>(s)] : 1);
            const int count = CountOf(chain);
            r.levels = count < r.learned ? count : r.learned;
            p.rows[w].push_back(r);
        }
    }
    return p;
}

// Gives each art that arrived (in `equipped`, not in `incumbents`) whose first sign is taken a free
// first sign: the one of `replaced` (the art whose slot it took) when that is free, else the first free
// in kClapSigns / kSealSigns order; written as the art's own. With none free (the seal) it stays as it
// is and MakePlan leaves it out. `said` gets one line a change. How many chains changed.
inline int Settle(Book* b, const std::vector<Spell>& equipped, const std::vector<Spell>& incumbents,
                  Spell replaced = Spell::Count, std::vector<std::string>* said = nullptr,
                  std::vector<Left>* stuck = nullptr) {
    auto has = [](const std::vector<Spell>& v, Spell s) {
        for (Spell x : v) {
            if (x == s) return true;
        }
        return false;
    };
    std::vector<Spell> order;
    for (Spell s : equipped) {
        if (has(incumbents, s) && !has(order, s)) order.push_back(s);
    }
    for (Spell s : equipped) {
        if (!has(order, s)) order.push_back(s);
    }
    int changed = 0;
    for (int w = 0; w < kWays; ++w) {
        const Way way = static_cast<Way>(w);
        std::vector<std::pair<std::string, Spell>> taken;
        auto takenBy = [&](const std::string& first) {
            Spell by = ReservedBy(way, first);
            for (const auto& t : taken) {
                if (by == Spell::Count && t.first == first) by = t.second;
            }
            return by;
        };
        // First every art whose first sign is free keeps it (in order); then the others look for one, so
        // that none takes a sign from an art later in the order that has it already.
        std::vector<Spell> yields;
        for (Spell s : order) {
            if (!Editable(s)) continue;
            const std::string chain = ChainOf(*b, s, way);
            if (chain.empty()) continue;
            const std::string first = FirstOf(chain);
            if (takenBy(first) == Spell::Count) {
                taken.emplace_back(first, s);
            } else {
                yields.push_back(s);
            }
        }
        for (Spell s : yields) {
            const std::string chain = ChainOf(*b, s, way);
            const std::string first = FirstOf(chain);
            const Spell by = takenBy(first);
            std::vector<std::string> pick;
            if (replaced != Spell::Count && !has(incumbents, s)) pick.push_back(FirstOf(ChainOf(*b, replaced, way)));
            const int firsts = way == Way::Clap ? kClapFirsts : kSealFirsts;
            for (int i = 0; i < firsts; ++i) pick.push_back(way == Way::Clap ? kClapSigns[i] : kSealSigns[i]);
            std::string rest;
            const std::vector<std::string> words = handsigns::Words(chain);
            for (size_t i = 1; i < words.size(); ++i) rest += " " + words[i];
            std::string free;
            for (const std::string& f : pick) {
                // Never a chain that runs into the Guide's (`out` then `out`).
                if (free.empty() && !f.empty() && takenBy(f) == Spell::Count &&
                    ReservedChain(way, f + rest) == Spell::Count) {
                    free = f;
                }
            }
            const char* whose = by == Spell::Guide ? "the Guide's" : by == Spell::Kanashibari ? "reserved" : nullptr;
            const std::string was = whose ? whose : std::string(SpellId(by)) + "'s";
            if (free.empty()) {
                if (stuck) stuck->push_back(Left{s, way, first, by});
                if (said) {
                    said->push_back(std::string(SpellId(s)) + "'s " + WayId(way) + " chain starts with " + first + " (" +
                                    was + ") and no first sign is free: none until one is recorded");
                }
                continue;
            }
            SetChain(b, s, way, free + rest);
            taken.emplace_back(free, s);
            ++changed;
            if (said) {
                said->push_back(std::string(SpellId(s)) + "'s " + WayId(way) + " chain now starts with " + free + " (" + first +
                                " was " + was + ")");
            }
        }
    }
    return changed;
}

// --- The recognizers' tables ----------------------------------------------------------------------

// A level's id in the tables ("gofu:2"); a static string (OneHandSeal.h Entry::effect).
inline const char* LevelId(Spell s, int level) {
    static const std::vector<std::string> ids = [] {
        std::vector<std::string> v;
        for (int i = 0; i < kSpells; ++i) {
            for (int l = 1; l <= kMostLevels; ++l) v.push_back(std::string(kSpellTable[i].id) + ":" + std::to_string(l));
        }
        return v;
    }();
    const int i = static_cast<int>(s);
    if (i < 0 || i >= kSpells || level < 1 || level > kMostLevels) return "";
    return ids[static_cast<size_t>(i * kMostLevels + level - 1)].c_str();
}

// "gofu:2" is gofu at level 2; anything else is itself at level 0 (the rank learned).
inline void ParseLevelId(const std::string& id, std::string* effect, int* level) {
    const size_t colon = id.rfind(':');
    *level = 0;
    *effect = id;
    if (colon == std::string::npos || colon + 2 != id.size() || id[colon + 1] < '1' ||
        id[colon + 1] > '0' + kMostLevels) {
        return;
    }
    *effect = id.substr(0, colon);
    *level = id[colon + 1] - '0';
}

inline bool AddClap(handsigns::Config* c, const std::string& id, const std::string& effect, const std::string& chain) {
    handsigns::Spell one;
    one.id = id;
    one.effect = effect;
    for (const std::string& word : handsigns::Words(chain)) {
        handsigns::Sign sign;
        if (!handsigns::ParseSign(word, &sign, c->step)) return false;
        one.signs.push_back(sign);
    }
    if (one.signs.empty()) return false;
    c->spells.push_back(one);
    return true;
}

// The clap's table: `base`'s settings (hand_signs.txt's: hold, tolerance, timeout, purity, settle,
// menutap...), a spell a level of each row, the Guide and the secret.
inline handsigns::Config ClapTable(const handsigns::Config& base, const Plan& p, std::string* bad = nullptr) {
    handsigns::Config c = base;
    c.spells.clear();
    c.builtIn = false;
    for (const Row& r : p.rows[static_cast<int>(Way::Clap)]) {
        for (int n = 1; n <= r.levels; ++n) {
            if (!AddClap(&c, LevelId(r.spell, n), SpellId(r.spell), FirstSigns(r.chain, n)) && bad) {
                *bad += (bad->empty() ? "" : ", ") + std::string(LevelId(r.spell, n));
            }
        }
    }
    AddClap(&c, SpellId(Spell::Guide), SpellId(Spell::Guide), kGuideClap);
    AddClap(&c, SpellId(Spell::Kanashibari), SpellId(Spell::Kanashibari), kSecretClap);
    c.axes = false;
    return c;
}

// The one-hand and fist seals' table: a row a level, and the Guide's.
inline onehandseal::Table SealTable(const Plan& p) {
    onehandseal::Table t;
    for (const Row& r : p.rows[static_cast<int>(Way::Seal)]) {
        for (int n = 1; n <= r.levels; ++n) {
            onehandseal::Entry e{LevelId(r.spell, n), {}, 0};
            if (onehandseal::ParseTips(LevelId(r.spell, n), FirstSigns(r.chain, n), &e)) t.Add(e);
        }
    }
    onehandseal::Entry guide{SpellId(Spell::Guide), {}, 0};
    if (onehandseal::ParseTips(SpellId(Spell::Guide), kGuideSeal, &guide)) t.Add(guide);
    return t;
}

// The recording's tables: every chain of 1 to kMostLevels plain signs (the clap: 8 + 64 + 512; the
// seal: 4 + 16 + 64), so the recognizers' own timing ends the chain.
inline handsigns::Config RecordClapTable(const handsigns::Config& base) {
    handsigns::Config c = base;
    c.spells.clear();
    c.builtIn = false;
    c.axes = false;
    std::vector<std::string> chains = {""};
    for (int len = 1; len <= kMostLevels; ++len) {
        std::vector<std::string> next;
        for (const std::string& head : chains) {
            for (const char* s : kClapSigns) next.push_back(head.empty() ? s : head + " " + s);
        }
        for (const std::string& chain : next) AddClap(&c, kRecordEffect, kRecordEffect, chain);
        chains = next;
    }
    return c;
}

inline const std::vector<std::string>& RecordSealIds() {
    static const std::vector<std::string> ids = [] {
        std::vector<std::string> out, chains = {""};
        for (int len = 1; len <= kMostLevels; ++len) {
            std::vector<std::string> next;
            for (const std::string& head : chains) {
                for (const char* s : kSealSigns) next.push_back(head.empty() ? s : head + " " + s);
            }
            for (const std::string& chain : next) out.push_back(kRecordSeal + chain);
            chains = next;
        }
        return out;
    }();
    return ids;
}

inline onehandseal::Table RecordSealTable() {
    onehandseal::Table t;
    for (const std::string& id : RecordSealIds()) {
        onehandseal::Entry e{id.c_str(), {}, 0};
        if (onehandseal::ParseTips(id.c_str(), id.substr(std::string(kRecordSeal).size()), &e)) t.Add(e);
    }
    return t;
}

// --- Recording ------------------------------------------------------------------------------------

enum class Took : uint8_t { Kept, Same, Bad, Reserved, Taken, Fixed };

inline const char* TookName(Took t) {
    switch (t) {
        case Took::Kept: return "kept";
        case Took::Same: return "the same as before";
        case Took::Bad: return "REFUSED: no plain sign";
        case Took::Reserved: return "REFUSED: its first sign is reserved";
        case Took::Taken: return "REFUSED: its first sign is another equipped art's";
        case Took::Fixed: return "REFUSED: this art's signs are not the player's to set in this way";
    }
    return "?";
}

struct Recorded {
    Took took = Took::Bad;
    std::string chain;         // the book's words
    Spell other = Spell::Count;  // Taken: whose; Reserved: Guide or Kanashibari
};

// A chain made while recording `s`'s way: checked against the reserved first signs and the first signs
// of the other arts in `equipped`, and kept when it may be.
inline Recorded Record(Book* b, Spell s, Way w, const std::string& made, const std::vector<Spell>& equipped) {
    Recorded r;
    if (!Editable(s) || (w == Way::Seal && TwoHandsOnly(s))) {
        r.took = Took::Fixed;
        return r;
    }
    if (!Canon(w, made, &r.chain)) {
        r.took = Took::Bad;
        return r;
    }
    const std::string first = FirstOf(r.chain);
    r.other = ReservedBy(w, first);
    if (r.other == Spell::Count) r.other = ReservedChain(w, r.chain);
    if (r.other != Spell::Count) {
        r.took = Took::Reserved;
        return r;
    }
    for (Spell e : equipped) {
        if (e != s && Editable(e) && FirstOf(ChainOf(*b, e, w)) == first) {
            r.other = e;
            r.took = Took::Taken;
            return r;
        }
    }
    r.took = ChainOf(*b, s, w) == r.chain ? Took::Same : Took::Kept;
    SetChain(b, s, w, r.chain);
    return r;
}

// A recording asked (the Skills page's Clap or Seal): which art and way, until when. Any thread.
struct Arm {
    std::atomic<int> spell{-1};
    std::atomic<int> way{0};
    std::atomic<uint64_t> until{0};
};
inline Arm& Armed() {
    static Arm arm;
    return arm;
}
inline void ArmRecord(Spell s, Way w, uint64_t now) {
    Arm& a = Armed();
    a.way.store(static_cast<int>(w), std::memory_order_relaxed);
    a.until.store(now + kRecordMs, std::memory_order_relaxed);
    a.spell.store(static_cast<int>(s), std::memory_order_release);
}
inline void Disarm() { Armed().spell.store(-1, std::memory_order_release); }
// The recording asked now (false: none, or its time is up).
inline bool ArmedNow(uint64_t now, Spell* s, Way* w) {
    Arm& a = Armed();
    const int spell = a.spell.load(std::memory_order_acquire);
    if (spell < 0 || spell >= kSpells || now > a.until.load(std::memory_order_relaxed)) return false;
    *s = static_cast<Spell>(spell);
    *w = static_cast<Way>(a.way.load(std::memory_order_relaxed));
    return true;
}

// --- hand_signs.txt's own spell lines -------------------------------------------------------------

// Once (Book::seeded): a player's own table's spell lines give the arts they name (an old id is the art
// that took its place) their clap chains: the line's plain signs (at most kMostLevels; a tip, or a sign
// not of 90 degrees, ends them), then the default's after those. How many arts. The caller passes only
// a player's own table (JutsuArts.h IsShippedTable false).
inline int Seed(Book* b, const handsigns::Config& file) {
    if (b->seeded || file.builtIn) return 0;
    b->seeded = true;
    int n = 0;
    bool done[kSpells] = {};
    for (const handsigns::Spell& spell : file.spells) {
        Spell s = Spell::Count;
        if (!SpellOfId(spell.effect, &s) || !Editable(s) || done[static_cast<int>(s)]) continue;
        std::string chain;
        int count = 0;
        for (const handsigns::Sign& sign : spell.signs) {
            std::string word;
            if (count >= kMostLevels || !CanonSign(Way::Clap, handsigns::SignText(sign, file.step), &word)) break;
            chain += (chain.empty() ? "" : " ") + word;
            ++count;
        }
        if (count == 0) continue;
        const Default* d = DefaultOf(s);
        const std::vector<std::string> rest = handsigns::Words(d ? d->clap : "");
        for (size_t i = static_cast<size_t>(count); i < rest.size() && i < static_cast<size_t>(kMostLevels); ++i) {
            chain += " " + rest[i];
        }
        done[static_cast<int>(s)] = true;
        SetChain(b, s, Way::Clap, chain);
        ++n;
    }
    return n;
}

// --- The picker (the Jutsu page's Clap and Seal; the owner, 2026-12-18: "jutsu should have input picker in the
// menu not something you have to gesture so it's more clear that it's changing") --------------------------

// The clap's sign of a hand pick and a way: 'L' the left hand, 'R' the right, 'B' both, 'T' twisted (the two
// opposite: Forward = left back + right forward). Its word in the book ("" none).
inline std::string PickSign(char hand, bool forward) {
    switch (hand) {
        case 'L': return forward ? "L+90" : "L-90";
        case 'R': return forward ? "R+90" : "R-90";
        case 'B': return forward ? "L+90R+90" : "L-90R-90";
        case 'T': return forward ? "L-90R+90" : "L+90R-90";
        default: return "";
    }
}

// `chain` with its sign at `level` (1..kMostLevels) set to `sign`: the ones before kept (a gap is not
// allowed: a level past the end is the next one), the ones after kept.
inline std::string ChainWith(const std::string& chain, int level, const std::string& sign) {
    std::vector<std::string> words = handsigns::Words(chain);
    const size_t at = level < 1 ? 0 : static_cast<size_t>(level - 1);
    if (at < words.size()) {
        words[at] = sign;
    } else {
        words.push_back(sign);
    }
    std::string out;
    for (size_t i = 0; i < words.size() && i < static_cast<size_t>(kMostLevels); ++i) out += (i ? " " : "") + words[i];
    return out;
}

// `chain` ending before `level` (Clear): the first `level - 1` signs; the first always stays.
inline std::string ChainBefore(const std::string& chain, int level) {
    const std::vector<std::string> words = handsigns::Words(chain);
    const size_t keep = level < 2 ? 1 : static_cast<size_t>(level - 1);
    std::string out;
    for (size_t i = 0; i < words.size() && i < keep; ++i) out += (i ? " " : "") + words[i];
    return out;
}

// --- Words ----------------------------------------------------------------------------------------

// One sign as the player says it (the owner, 2026-12-18: "I don't understand the difference behind it so it
// needs to be more specific"). The clap: which hand tips which way, the fingertips "forward" (away from the
// chest) or "back" (toward it): "right forward", "both back", "left back + right forward". The seal: the
// fist's tip, "forward", "back", "in" (toward the body's middle) or "out".
inline std::string SignSays(Way w, const std::string& word) {
    if (w == Way::Seal) return word;
    handsigns::Sign s;
    if (!handsigns::ParseSign(word, &s, kBookStep) || s.Tip() || s.OffAxis()) return word;
    auto way = [](int bin) { return bin > 0 ? "forward" : "back"; };
    if (s.l != 0 && s.r != 0 && (s.l > 0) == (s.r > 0)) return std::string("both ") + way(s.l);
    std::string out;
    if (s.l != 0) out += std::string("left ") + way(s.l);
    if (s.r != 0) out += (out.empty() ? "" : " + ") + std::string("right ") + way(s.r);
    return out;
}

inline const char* LevelName(int level) { return level == 1 ? "I" : level == 2 ? "II" : level == 3 ? "III" : "?"; }

// "I right forward, II left forward, III right back (rank III)": a level a sign, each made after the one
// before it.
inline std::string ChainSays(Way w, const std::string& chain, int learned, int ranks = kMostLevels) {
    std::string out;
    int level = 0;
    for (const std::string& word : handsigns::Words(chain)) {
        ++level;
        out += std::string(out.empty() ? "" : ", ") + LevelName(level) + " " + SignSays(w, word);
        if (level > ranks) {
            out += " (later)";
        } else if (level > learned) {
            out += " (rank " + std::string(LevelName(level)) + ")";
        }
    }
    return out;
}

// For the log: "gofu R+90 L+90 R-90 (1 of 3 levels), ...".
inline std::string Describe(const Plan& p, Way w) {
    std::string out;
    for (const Row& r : p.rows[static_cast<int>(w)]) {
        out += (out.empty() ? "" : ", ") + std::string(SpellId(r.spell)) + " " + r.chain + " (" + std::to_string(r.levels) +
               " of " + std::to_string(CountOf(r.chain)) + " levels, rank " + LevelName(r.learned) + ")";
    }
    return out.empty() ? "none" : out;
}

inline std::string DescribeLeft(const Plan& p) {
    std::string out;
    for (const Left& l : p.left) {
        out += (out.empty() ? "" : ", ") + std::string(SpellId(l.spell)) + " " + WayId(l.way) + " (" + l.first + " is " +
               (l.by == Spell::Guide ? std::string("the Guide's") : l.by == Spell::Kanashibari ? std::string("reserved")
                                                                                               : std::string(SpellId(l.by)) + "'s") +
               ")";
    }
    return out.empty() ? "none" : out;
}

}  // namespace tsv::jutsu::signs
