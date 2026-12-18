#pragma once

// The arts' registration (2026-12-16, docs/JUTSU-TREE.md; the owner: "Let's start building the
// jutsu skill tree"). Each art's data is one row of Jutsu.h's kSpellTable (its name, school, signs,
// Ki row, power, cast sound: one table, so the sign tables and the costs are checked together),
// and each art's code lives in its own files and registers itself here by id:
//
//   // src/game/GofuGame.cpp
//   namespace {
//   bool Cast(const tsv::jutsu::CastIn& in) { ... return true; }  // false: it could not start
//   bool Up() { return g_up; }                                     // optional: running now
//   void End(const char* why) { ... }                              // optional: the sign again
//   const bool g_registered = tsv::jutsu::Register({.id = "gofu", .cast = Cast, .running = Up, .end = End});
//   }  // namespace
//
// The jutsu gate (JutsuGame.cpp Ask: the loadout, the cost, the cooldown, the refusals and their
// sounds) runs first; the art's `cast` gets what it needs (the power, the hand, how it is paid).
// The cast's sound (the table row's `sound`, or the art's own `sound`) and the refusal's fizzle
// are played by the gate: an art need not play them (it may play more of its own through
// JutsuSound.h Play).
//
// Registration is safe from a static initialiser (a function-local registry, a fixed table, no
// log, no allocation): JutsuGame.cpp's Install logs what was registered. One registration a
// spell: a second for the same id is refused, unless the first was `interim` (a stand-in: the
// old effect of the Legends copy the art replaced, until the art's own code is registered), which
// the real one replaces in either order. An id the table does not have, an old id
// ("chi_homura"), or no `cast` is refused.
//
// Pure: tests/jutsu_selftest.cpp.

#include <atomic>
#include <cstdint>
#include <string>

#include "game/HandSigns.h"
#include "game/Jutsu.h"
#include "game/JutsuSynth.h"
#include "game/OneHandSeal.h"

namespace tsv::jutsu {

// What a cast hands the art (the XR thread, after the gate).
struct CastIn {
    Spell spell = Spell::Count;
    float power = 1.0f;       // Jutsu.h PowerOf: 1 with one hand, the row's power with two
    bool empowered = false;   // cast with two hands (the clap, the fist seal)
    // The class's (Classes.h, docs/CLASSES.md): its school's arts x classes.txt `power` (1.25), else 1.
    // Apart from `power`, so the two-hand extras still follow `empowered`; each art with a number to
    // scale multiplies it in (Gofu, Hitodama, Bunshin, Tsukumo, Onibi, Ikazuchi, Sumigakure).
    float classPower = 1.0f;
    int hand = 2;             // the hand that made the last sign: 0 left, 1 right, 2 both
    Pay pay = Pay::Nothing;   // how it is paid (Book::Decide)
    float ki = 0.0f;          // Pay::Resolve: what to spend when it goes (ki::Pay, the row's ability)
    uint64_t now = 0;         // ms (GetTickCount64)
};

// An art's code. Only `id` and `cast` are needed.
struct Art {
    const char* id = "";                          // kSpellTable's id ("gofu")
    bool (*cast)(const CastIn&) = nullptr;        // start it; false: it could not (nothing spent)
    bool (*running)() = nullptr;                  // up now: its sign again ends it (no cost)
    void (*end)(const char* why) = nullptr;       // end it (with `running`)
    // The game's thread, each camera update (RealHit's), for an art that lives on it.
    void (*gameStep)(uintptr_t jin, bool dead, uint64_t now) = nullptr;
    jutsusynth::Sound sound = jutsusynth::Sound::Count;  // its own cast sound; Count: the row's
    bool interim = false;                         // a stand-in until the art's own code
    const char* what = "";                        // a few words for the log ("Chi-Homura's fire")
    // Optional: whether its code may be used now (an art behind its own switch file: ki levels'
    // Ki sense standing in for Reigan, KiLevelGame.cpp). False: as if not built (Of: nullptr), so
    // the loadout cannot equip it and its signs say "coming later". Any thread, cheap.
    bool (*available)() = nullptr;
};

enum class Added : uint8_t {
    New,        // registered
    Replaced,   // it replaced an interim one
    Kept,       // an interim one, after the art's own: not used
    Twice,      // a second for the same id: refused, the first kept
    Unknown,    // no such id in the table (an old id included)
    NoCast,     // no `cast`
    BadSound,   // its own sound is no cast sound (JutsuSynth.h CastLike)
};

inline const char* AddedName(Added a) {
    switch (a) {
        case Added::New: return "registered";
        case Added::Replaced: return "registered, replacing its stand-in";
        case Added::Kept: return "a stand-in after the art's own: not used";
        case Added::Twice: return "REFUSED: registered twice (the first kept)";
        case Added::Unknown: return "REFUSED: no such art in the table";
        case Added::NoCast: return "REFUSED: no cast";
        case Added::BadSound: return "REFUSED: its sound is no cast sound";
    }
    return "?";
}

class Registry {
public:
    static constexpr int kMostNotes = 48;

    struct Note {
        const char* id = "";
        Added added = Added::New;
    };

    Added Add(const Art& art) {
        const Added a = Decide(art);
        if (notes_ < kMostNotes) note_[notes_++] = Note{art.id ? art.id : "", a};
        return a;
    }

    // The art registered for `s` (nullptr: none, not built yet).
    const Art* Of(Spell s) const {
        const int i = static_cast<int>(s);
        if (!(i >= 0 && i < kSpells && have_[i])) return nullptr;
        return !art_[i].available || art_[i].available() ? &art_[i] : nullptr;
    }

    // The sound a cast of `s` plays: the art's own, else the table row's.
    jutsusynth::Sound SoundFor(Spell s) const {
        const Art* a = Of(s);
        if (a && a->sound != jutsusynth::Sound::Count) return a->sound;
        return SoundOf(s);
    }

    int Count() const {
        int n = 0;
        for (bool h : have_) n += h ? 1 : 0;
        return n;
    }
    int Notes() const { return notes_; }
    const Note& NoteAt(int i) const { return note_[i < 0 ? 0 : i >= notes_ ? notes_ - 1 : i]; }
    void Clear() { *this = Registry(); }

private:
    Added Decide(const Art& art) {
        Spell s = Spell::Count;
        bool old = false;
        if (!art.id || !SpellOfId(art.id, &s, &old) || old) return Added::Unknown;
        if (!art.cast) return Added::NoCast;
        if (art.sound != jutsusynth::Sound::Count && !jutsusynth::CastLike(art.sound)) return Added::BadSound;
        const int i = static_cast<int>(s);
        if (have_[i]) {
            if (art_[i].interim && !art.interim) {
                art_[i] = art;
                return Added::Replaced;
            }
            return art.interim ? Added::Kept : Added::Twice;
        }
        art_[i] = art;
        have_[i] = true;
        return Added::New;
    }

    Art art_[kSpells] = {};
    bool have_[kSpells] = {};
    Note note_[kMostNotes] = {};
    int notes_ = 0;
};

// The spells that can be cast now, a bit a Spell: each with code, a stand-in's included
// (JutsuLoadout.h: the first-run loadout equips only these).
static_assert(kSpells <= 32, "a bit a spell");
inline uint32_t CastableMask(const Registry& r) {
    uint32_t mask = 0;
    for (int i = 0; i < kSpells; ++i) {
        if (r.Of(static_cast<Spell>(i))) mask |= 1u << i;
    }
    return mask;
}

// --- The four replaced spells, until their arts are registered (2026-12-17) --------------------
//
// "Urami replaces Chi-Homura, Sumigakure Kemuri, Ikazuchi Hachiman's Fury, Tsukumo the Spirit Dog,
// each only when its art is registered": while a stand-in answers for an art, the player sees and
// makes the old spell.

// The old spell shown and signed in place of `s` now (nullptr: the art itself).
inline const OldSpell* StandsFor(const Registry& r, Spell s) {
    const Art* a = r.Of(s);
    return a && a->interim ? OldOf(s) : nullptr;
}

// What the player reads of a spell now.
struct Shown {
    const char* name = "?";
    const char* kanji = "";
    const char* button = "";
    const char* says = "";
};
inline Shown ShownOf(const Registry& r, Spell s) {
    if (const OldSpell* o = StandsFor(r, s)) return Shown{o->name, o->kanji, o->button, o->says};
    const SpellInfo* info = InfoOf(s);
    return info ? Shown{info->name, info->kanji, info->button, info->says} : Shown{};
}

// What two hands give it now: the old spell's while it stands in (Chi-Homura's heal x2), else the
// art's (Jutsu.h PowerOf).
inline float PowerNow(const Registry& r, Spell s, bool empowered) {
    if (!empowered) return 1.0f;
    const OldSpell* o = StandsFor(r, s);
    return o ? o->power : PowerOf(s, true);
}

// The signs of every spell now, worked out from what is registered:
//   - a stand-in: the old spell's own signs (nothing a player does today changes);
//   - a registered art: its own signs; but where those are still a live old spell's (Urami's are
//     Hachiman's Fury's), the art keeps the signs of the spell it replaced until that one goes too;
//   - an art with no code: its own signs (they are refused: "not built yet"), unless an old spell's
//     sign still starts them: then none, so that the old sign casts at once.
// A live old sign that is also a registered art's school sign casts when no art's sign follows
// (HandSigns.h kAloneS). With every art registered these are the shipped tables, unchanged.
struct SignsNow {
    const char* signs2h[kSpells] = {};  // "" none now
    const char* signs1h[kSpells] = {};
    std::string old;      // "urami as chi_homura" (its sign now is the old spell's), for the log
    std::string left;     // the arts with no sign now
};

// `a` is `b`, or its first signs (both are words).
inline bool ChainStarts(const std::string& a, const std::string& b) {
    return !a.empty() && (a == b || (b.size() > a.size() && b.compare(0, a.size(), a) == 0 && b[a.size()] == ' '));
}

inline SignsNow ActiveSigns(const Registry& r) {
    SignsNow out;
    bool old[kSpells] = {};
    const auto add = [](std::string* list, const std::string& word) { *list += (list->empty() ? "" : ", ") + word; };
    const auto useOld = [&](int i, const OldSpell& o) {
        old[i] = true;
        out.signs2h[i] = o.signs2h;
        out.signs1h[i] = o.signs1h;
        add(&out.old, std::string(kSpellTable[i].id) + " as " + o.id);
    };
    for (int i = 0; i < kSpells; ++i) {
        out.signs2h[i] = out.signs1h[i] = "";
        if (const OldSpell* o = StandsFor(r, static_cast<Spell>(i))) useOld(i, *o);
    }
    for (int i = 0; i < kSpells; ++i) {
        const Spell s = static_cast<Spell>(i);
        if (old[i] || !r.Of(s)) continue;
        bool taken = false;
        for (const OldSpell& o : kOldTable) {
            taken = taken || (o.now != s && StandsFor(r, o.now) && std::string(o.signs2h) == kSpellTable[i].signs2h);
        }
        const OldSpell* mine = OldOf(s);
        if (taken && mine) {
            useOld(i, *mine);
        } else {
            out.signs2h[i] = kSpellTable[i].signs2h;
            out.signs1h[i] = kSpellTable[i].signs1h;
        }
    }
    for (int i = 0; i < kSpells; ++i) {
        if (r.Of(static_cast<Spell>(i))) continue;
        bool started = false;
        for (int k = 0; k < kSpells; ++k) {
            started = started || (old[k] && (ChainStarts(out.signs2h[k], kSpellTable[i].signs2h) ||
                                             ChainStarts(out.signs1h[k], kSpellTable[i].signs1h)));
        }
        if (started) {
            add(&out.left, kSpellTable[i].id);
        } else {
            out.signs2h[i] = kSpellTable[i].signs2h;
            out.signs1h[i] = kSpellTable[i].signs1h;
        }
    }
    return out;
}

// The one registry (any thread after start; from static initialisers at load).
inline Registry& Arts() {
    static Registry registry;
    return registry;
}

// Registers an art's code (see the top). True if it is now the one used.
inline bool Register(const Art& art) {
    const Added a = Arts().Add(art);
    return a == Added::New || a == Added::Replaced;
}

// The skill tree's rank of each art (SkillTreeGame.cpp sets it, at most a second after the tree
// changes; 0: the tree says nothing). Any thread, no lock.
inline std::atomic<int>& TreeRank(Spell s) {
    static std::atomic<int> ranks[kSpells + 1] = {};
    const int i = static_cast<int>(s);
    return ranks[i >= 0 && i < kSpells ? i : kSpells];
}
// The level of an art's last cast (docs/JUTSU-SIGNS.md: the signs made, at most the rank learned; the
// gate, JutsuGame.cpp Ask, sets it just before the art's `cast`); 0: the rank learned (a cast with no
// level, or none yet). Any thread, no lock.
inline std::atomic<int>& CastLevel(Spell s) {
    static std::atomic<int> levels[kSpells + 1] = {};
    const int i = static_cast<int>(s);
    return levels[i >= 0 && i < kSpells ? i : kSpells];
}
// The rank an art plays at: the level of its last cast, else the tree's; its own file's `rank` (a
// test's) when that is higher.
inline int RankNow(Spell s, int file) {
    const int level = CastLevel(s).load(std::memory_order_relaxed);
    int rank = level > 0 ? level : TreeRank(s).load(std::memory_order_relaxed);
    if (file > rank) rank = file;
    return rank < 1 ? 1 : rank > 3 ? 3 : rank;
}

// What the player reads, after the art's name, when a cast did not go (the owner, 2026-12-17: the
// Spirit Dog said why only in the log): the log's reason in the player's words, "" when the refusal
// already has its own banner (Ki's and the cooldown's: Ki.h; Ikazuchi's "point at an enemy"). The
// first row whose words are in the reason.
inline const char* WhyFor(const char* why) {
    struct Row {
        const char* in;
        const char* says;
    };
    static constexpr Row kRows[] = {
        {"Resolve", ""},
        {"cooling down", ""},
        {"no enemy where a hand points", ""},
        {"he is gone", "the enemy is gone"},  // before "dead": the enemy's, not yours
        {"cancelled while aiming", "called off, nothing spent"},
        {"went stale", "not now. Try again"},
        {"did not answer", "not now. Try again"},
        {"says off", "turned off in its settings file"},
        {"smoke bomb", "no smoke could be made here"},
        {"dog kind is resident", "no dog is near to answer"},
        {"no dog", "no dog is near to answer"},
        {"dog never appeared", "no dog is near to answer"},
        {"already out", "it is already out"},
        {"dead", "not while you are down"},
        {"down", "not while you are down"},
        {"cutscene", "not during a scene"},
        {"a menu", "close the menu first"},
        {"horse", "not on the horse"},
        {"a game move", "not in the middle of a move"},
        {"burns already", "it burns already"},
        {"could not be paid", "its Ki could not be paid"},
        {"hits are off", "the mod's hits are off until a restart"},
        {"not found", "not ready yet. Try again"},
        {"not read", "not ready yet. Try again"},
        {"not ready", "not ready yet. Try again"},
        {"not known", "not ready yet. Try again"},
    };
    const std::string w = why ? why : "";
    for (const Row& r : kRows) {
        if (w.find(r.in) != std::string::npos) return r.says;
    }
    return "it could not start here, nothing spent";
}

// For the log at start: "gofu, hitodama (stand-in: Chi-Homura's fire) ..." and the arts with no
// code yet.
inline std::string Describe(const Registry& r, std::string* missing = nullptr) {
    std::string out, none;
    for (int i = 0; i < kSpells; ++i) {
        const Spell s = static_cast<Spell>(i);
        const Art* a = r.Of(s);
        if (!a) {
            none += (none.empty() ? "" : ", ") + std::string(SpellId(s));
            continue;
        }
        out += (out.empty() ? "" : ", ") + std::string(SpellId(s));
        if (a->interim) out += std::string(" (stand-in: ") + (a->what && *a->what ? a->what : "?") + ")";
    }
    if (missing) *missing = none;
    return out.empty() ? "none" : out;
}

// Every spell has a cast sound (the owner, 2026-12-16: "Jutsus should always get sounds"): the
// first spell with none (or one that is no cast sound), else Spell::Count.
inline Spell FirstWithoutSound(const Registry& r) {
    for (int i = 0; i < kSpells; ++i) {
        const Spell s = static_cast<Spell>(i);
        if (!jutsusynth::CastLike(r.SoundFor(s))) return s;
    }
    return Spell::Count;
}

// --- The sign tables against the spell table --------------------------------------------------

// The two-hand chain a hand-sign table gives `s` ("R-90 L+90"; the first spell line whose effect
// is it, an old id included), "" none.
inline std::string ChainOf(const handsigns::Config& c, Spell s) {
    for (const handsigns::Spell& spell : c.spells) {
        Spell of = Spell::Count;
        if (!SpellOfId(spell.effect, &of) || of != s) continue;
        std::string out;
        for (const handsigns::Sign& sign : spell.signs) out += (out.empty() ? "" : " ") + handsigns::SignText(sign, c.step);
        return out;
    }
    return "";
}

// A hand-sign table with exactly the shipped spells (HandSigns.h kBetaTable's; its settings may be
// the player's), not a player's own.
inline bool IsShippedTable(const handsigns::Config& c) {
    int rows = 0;
    for (const SpellInfo& row : kSpellTable) rows += *row.signs2h ? 1 : 0;
    if (c.builtIn || static_cast<int>(c.spells.size()) != rows) return false;
    for (const handsigns::Spell& spell : c.spells) {
        Spell s = Spell::Count;
        bool old = false;
        if (spell.effect != spell.id || !SpellOfId(spell.effect, &s, &old) || old) return false;
        if (ChainOf(c, s) != InfoOf(s)->signs2h) return false;
    }
    return true;
}

// The hand-sign table in use: the shipped one with each spell's signs as they are now (ActiveSigns);
// a player's own is never touched (its old ids cast as they always did).
inline handsigns::Config ActiveTable(const handsigns::Config& c, const Registry& r) {
    if (!IsShippedTable(c)) return c;
    const SignsNow now = ActiveSigns(r);
    handsigns::Config out = c;
    out.spells.clear();
    for (const handsigns::Spell& spell : c.spells) {
        Spell s = Spell::Count;
        if (!SpellOfId(spell.effect, &s) || !*now.signs2h[static_cast<int>(s)]) continue;
        handsigns::Spell one = spell;
        one.signs.clear();
        bool ok = true;
        for (const std::string& word : handsigns::Words(now.signs2h[static_cast<int>(s)])) {
            handsigns::Sign sign;
            ok = ok && handsigns::ParseSign(word, &sign, c.step);
            one.signs.push_back(sign);
        }
        out.spells.push_back(ok ? one : spell);
    }
    return out;
}

// The one-hand and fist seals' table in use (OneHandSeal.h Recognizer::SetTable), the same way.
inline onehandseal::Table ActiveTips(const Registry& r) {
    const SignsNow now = ActiveSigns(r);
    onehandseal::Table t;
    for (int i = 0; i < kSpells; ++i) {
        onehandseal::Entry e;
        if (onehandseal::ParseTips(kSpellTable[i].id, now.signs1h[i], &e)) t.Add(e);
    }
    return t;
}

// Whether today's shipped `line` of hand_signs.txt may be added to the player's own text
// (SwitchMigrate.h Fits; 2026-12-17). Every setting may. A spell:
//   - never when the spell lines are exactly a table the mod shipped: HandSigns.h Migrated reads them
//     as today's whole table, and a line more would make them the player's own, with the Legends
//     copies' signs (chi_homura L+90) in the way of the arts' (onibi L+90 R+90);
//   - not one the player's table has (by its old id too: chi_homura is Urami);
//   - not one whose chain is, starts or is started by one of the player's: theirs stay as they are.
inline bool SignLineFits(const std::string& player, const std::string& line) {
    const std::string spell = handsigns::SpellLines(handsigns::Lines(line), true);
    if (spell.empty()) return true;
    if (handsigns::ShippedSpells(player)) return false;
    const handsigns::Config theirs = handsigns::Parse(true, player);
    const handsigns::Config one =
        handsigns::Parse(true, handsigns::SpellLines(handsigns::Lines(player), false) + spell);
    if (one.builtIn || one.spells.size() != 1) return false;  // not read with their `step`
    const std::vector<handsigns::Sign>& chain = one.spells[0].signs;
    Spell art = Spell::Count;
    const bool known = SpellOfId(one.spells[0].effect, &art);
    for (const handsigns::Spell& s : theirs.spells) {
        Spell is = Spell::Count;
        if (known && SpellOfId(s.effect, &is) && is == art) return false;
        bool same = true;
        for (size_t i = 0; same && i < chain.size() && i < s.signs.size(); ++i) same = chain[i] == s.signs[i];
        if (same) return false;
    }
    return true;
}

// What a hand-sign table (hand_signs.txt, read) says about the arts, for the log at load: its old
// ids ("chi_homura as urami"), the effects no art has, and the arts it gives no sign (the secret
// is never named: it is found).
struct TableCheck {
    std::string old;       // "chi_homura as urami, kemuri as sumigakure"
    std::string unknown;   // "foo, bar"
    std::string missing;   // "gofu, hitodama"
    int missingCount = 0;
};

inline TableCheck CheckTable(const handsigns::Config& c) {
    TableCheck t;
    bool given[kSpells] = {};
    for (const handsigns::Spell& spell : c.spells) {
        Spell s = Spell::Count;
        bool old = false;
        if (!SpellOfId(spell.effect, &s, &old)) {
            t.unknown += (t.unknown.empty() ? "" : ", ") + spell.effect;
            continue;
        }
        given[static_cast<int>(s)] = true;
        if (old) t.old += (t.old.empty() ? "" : ", ") + spell.effect + " as " + SpellId(s);
    }
    for (int i = 0; i < kSpells; ++i) {
        const SpellInfo& row = kSpellTable[i];
        if (given[i] || row.secret) continue;
        t.missing += (t.missing.empty() ? "" : ", ") + std::string(row.id);
        ++t.missingCount;
    }
    return t;
}

}  // namespace tsv::jutsu
