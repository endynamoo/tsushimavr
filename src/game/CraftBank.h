#pragma once

// The craft bank (docs/MACRO-LOOP.md 5.3, docs/MACRO-PROBES.md): the game's own craft items
// (Supplies, Steel, Silk ...) given and taken through the game's own function, so that its HUD, its
// menus and its save follow. The pure part first (tests/craft_bank_selftest.cpp), then the game
// side's calls (CraftBank.cpp).
//
// The function: +0x8E26C0(hero, kind, delta, reason, flag, spill), ADJUST_CRAFT_ITEM_COUNT's
// (SmokeAtPoint.h has its signature and calls it for the gadgets, kinds under 19). Read in the exe
// of build v1053.9.1110.1020 [static]:
//   - it has no upper limit on the kind; for 19 and up it only skips the horse's share of ammo;
//   - ADDING IS CLAMPED TO THE HERO'S MOST of the kind (+0x40D8 + kind*4), from above too: a count
//     already over the most, or a most of 0, comes out LOWER than it went in. So nothing is added
//     here unless count + delta fits under the most (Plan: OverMost);
//   - it ends in the setter +0x52C970, which writes nothing when its kind test (+0x6C3FF0) says
//     no, else writes the count, marks the save changed, ASKS THE GAME FOR AN AUTOSAVE (+0x525AB0)
//     and posts event 0x7B (the HUD's counter);
//   - the first count above 0 of a kind also sets the kind's "found" flag, which taking the item
//     away again does not clear: the probe leaves kinds the player has none of alone (NoneYet);
//   - then it sets the horse's count of the kind (+0x52CB00) to what it read, or to 0 with no horse
//     share: a kind whose horse count is not 0 is left alone (HorseShare).

#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <sstream>
#include <string>
#include <vector>

#include "game/GameInventory.h"

namespace tsv::craftbank {

// --- Kinds ------------------------------------------------------------------------------------

inline constexpr int kKinds = gameinv::kCraftKinds;
inline constexpr int kSupplies = 42, kSteel = 31;

// The kinds the bank deals in: the materials and the money. Never the ammo (0 to 18: the
// gadgets' own path), the test item (45) or the survival currency (46).
inline bool BankKind(int kind) { return (kind >= 19 && kind <= 44) || kind == 47; }

// --- What a change needs, and what came of it --------------------------------------------------

// One kind as read from the game, -1 for what could not be read.
struct Reading {
    int count = -1;  // the player's own count (the HUD's)
    int most = -1;   // the most the hero carries of it
    int horse = -1;  // the horse's count of it
};

inline constexpr int kMostDelta = 9999;

enum class Why : uint8_t { Ok, NotKind, NoChange, TooMuch, NotRead, NoneYet, OverMost, NotEnough, HorseShare, Count };

inline const char* WhyText(Why w) {
    switch (w) {
        case Why::Ok: return "fits";
        case Why::NotKind: return "not one of the bank's kinds";
        case Why::NoChange: return "no change asked";
        case Why::TooMuch: return "more than the bank moves at once";
        case Why::NotRead: return "its count, its most or the horse's count could not be read";
        case Why::NoneYet: return "the player has none yet: the first one also marks the kind as found, which cannot be put back";
        case Why::OverMost: return "it would not fit under the hero's most (the game would cut the count down to the most)";
        case Why::NotEnough: return "the player has not that many";
        case Why::HorseShare: return "the horse carries some of it (the game would set that count too)";
        default: return "?";
    }
}

// Whether `delta` of `kind` may be asked of the game. `first`: a kind the player has none of may be
// given (the economy's first Steel); the probe says false, since it must be able to put all back.
inline Why Plan(int kind, int delta, const Reading& r, bool first) {
    if (!BankKind(kind)) return Why::NotKind;
    if (delta == 0) return Why::NoChange;
    if (delta > kMostDelta || delta < -kMostDelta) return Why::TooMuch;
    if (r.count < 0 || r.most < 0 || r.horse < 0) return Why::NotRead;
    if (r.horse != 0) return Why::HorseShare;
    if (delta < 0) return r.count + delta >= 0 ? Why::Ok : Why::NotEnough;
    if (r.count == 0 && !first) return Why::NoneYet;
    return r.count + delta <= r.most ? Why::Ok : Why::OverMost;
}

// How much of `delta` fits (the economy's payout: the rest stays in the village).
inline int Fits(int delta, const Reading& r) {
    if (r.count < 0 || r.most < 0) return 0;
    if (delta <= 0) return -delta <= r.count ? delta : -r.count;
    const int room = r.most > r.count ? r.most - r.count : 0;
    return delta < room ? delta : room;
}

enum class Outcome : uint8_t { Took, Refused, Partial, Wrong };

inline const char* OutcomeText(Outcome o) {
    switch (o) {
        case Outcome::Took: return "TOOK it";
        case Outcome::Refused: return "REFUSED it (the count did not move)";
        case Outcome::Partial: return "took only a PART of it";
        case Outcome::Wrong: return "moved the count the WRONG way or too far";
    }
    return "?";
}

inline Outcome Verify(int before, int delta, int after) {
    const int moved = after - before;
    if (before < 0 || after < 0) return Outcome::Wrong;
    if (moved == delta) return Outcome::Took;
    if (moved == 0) return Outcome::Refused;
    const bool sameWay = (moved > 0) == (delta > 0);
    const bool less = delta > 0 ? moved < delta : moved > delta;
    return sameWay && less ? Outcome::Partial : Outcome::Wrong;
}

// --- A trade of several kinds at once: all of it or none -----------------------------------------

inline constexpr int kMostTrade = 16;

struct TradeItem {
    int kind = -1;
    int delta = 0;
};

struct TradeResult {
    bool ok = false;
    int moved = 0;          // items moved (and, when not ok, put back)
    int stuck = 0;          // items that could not be put back: the player keeps the difference
    int kind = -1;          // the kind it failed on
    const char* why = "";
};

// `read(kind, &Reading)` and `move(kind, delta) -> Result` as the game side's. Everything is planned before
// anything moves; a move that still fails puts the earlier ones back, the newest first. What is taken goes
// first, so a trade never gives what it was not paid for.
template <class ReadFn, class MoveFn>
TradeResult Trade(const TradeItem* items, int count, ReadFn&& read, MoveFn&& move) {
    TradeResult out;
    if (count < 0 || count > kMostTrade) {
        out.why = "too many kinds";
        return out;
    }
    for (int i = 0; i < count; ++i) {
        if (items[i].delta == 0) continue;
        Reading r;
        read(items[i].kind, &r);
        const Why w = Plan(items[i].kind, items[i].delta, r, true);
        if (w != Why::Ok) {
            out.kind = items[i].kind;
            out.why = WhyText(w);
            return out;
        }
    }
    int done[kMostTrade] = {}, n = 0;
    for (int pass = 0; pass < 2; ++pass) {
        for (int i = 0; i < count; ++i) {
            const int d = items[i].delta;
            if (d == 0 || (d < 0) != (pass == 0)) continue;
            const char* why = "";
            int part = 0;
            if (move(items[i].kind, d, &part, &why)) {
                done[n++] = i;
                ++out.moved;
                continue;
            }
            out.kind = items[i].kind;
            out.why = why;
            const char* ignored = "";
            int rest = 0;
            if (part != 0 && !move(items[i].kind, -part, &rest, &ignored)) ++out.stuck;
            while (n > 0) {
                const TradeItem& back = items[done[--n]];
                if (!move(back.kind, -back.delta, &rest, &ignored)) ++out.stuck;
            }
            return out;
        }
    }
    out.ok = true;
    return out;
}

// --- The probe: what it adds, and what it owes back --------------------------------------------

inline constexpr int kProbeAdd = 10;

// The second kind beside Supplies: Steel, else the first other material the player already has and
// that fits. -1: none.
inline int SecondKind(const Reading (&all)[kKinds]) {
    static constexpr int kOrder[] = {kSteel, 22, 19, 37, 27, 38, 39, 40, 41, 34, 30, 43, 24, 25, 28, 29, 26, 33, 32};
    for (const int k : kOrder) {
        if (Plan(k, kProbeAdd, all[k], false) == Why::Ok) return k;
    }
    return -1;
}

// What was added and is still to be put back.
struct Owed {
    int kind = -1;
    int added = 0;   // what the count really moved by
    int before = 0;  // the count before it
};

// What a count says about an owed item after a load.
enum class Found : uint8_t { Exact, Gained, NotThere, Unclear };

inline const char* FoundText(Found f) {
    switch (f) {
        case Found::Exact: return "the added items SURVIVED the save and load";
        case Found::Gained: return "the added items survived, and more came since";
        case Found::NotThere: return "the count is the one from before: this save does not hold the added items";
        case Found::Unclear: return "the count is neither with nor without them (played on, or another save)";
    }
    return "?";
}

inline Found Judge(const Owed& o, int now) {
    if (now == o.before + o.added) return Found::Exact;
    if (now == o.before) return Found::NotThere;
    return now > o.before + o.added ? Found::Gained : Found::Unclear;
}

// How many to take back. Never from a save that does not hold them; when it is unclear, only on the
// developer's own word (`asked`), and never below 0.
inline int TakeBack(const Owed& o, int now, bool asked) {
    if (o.added <= 0 || now < o.added) return 0;
    switch (Judge(o, now)) {
        case Found::Exact:
        case Found::Gained: return o.added;
        case Found::NotThere: return 0;
        case Found::Unclear: return asked ? o.added : 0;
    }
    return 0;
}

// The owed items' file: written before anything is added, so a crash in between leaves a record.
inline constexpr const char* kOwedHead = "craft_probe 1";

inline std::string OwedText(const std::vector<Owed>& all) {
    std::string out = std::string(kOwedHead) + "\n";
    for (const Owed& o : all) {
        char b[96];
        std::snprintf(b, sizeof(b), "owed %d %d %d\n", o.kind, o.added, o.before);
        out += b;
    }
    return out;
}

inline std::vector<Owed> ParseOwed(const std::string& text) {
    std::vector<Owed> out;
    std::istringstream lines(text);
    std::string line;
    if (!std::getline(lines, line) || line.rfind(kOwedHead, 0) != 0) return out;
    while (std::getline(lines, line)) {
        Owed o;
        if (std::sscanf(line.c_str(), "owed %d %d %d", &o.kind, &o.added, &o.before) != 3) continue;
        if (BankKind(o.kind) && o.added > 0 && o.added <= kMostDelta && o.before >= 0) out.push_back(o);
    }
    return out;
}

// --- The fallback: a ledger of the mod's own ----------------------------------------------------
//
// If the game's function cannot be trusted, the economy keeps its items here, one file per game slot
// (tsushimavr_economy.ini, "economy 1", a line per kind); the Materials page shows them beside the
// game's own counts. Lines not understood are kept as they are, for a newer mod's file.
struct Ledger {
    int have[kKinds] = {};
    std::vector<std::string> other;

    // False, and nothing changed, for another kind or more than there is.
    bool Add(int kind, int delta) {
        if (!BankKind(kind) || delta > kMostDelta || delta < -kMostDelta) return false;
        if (have[kind] + delta < 0 || have[kind] + delta > 1000000) return false;
        have[kind] += delta;
        return true;
    }
};

inline constexpr const char* kLedgerHead = "economy 1";

inline std::string LedgerText(const Ledger& l) {
    std::string out = std::string(kLedgerHead) + "\n";
    for (int k = 0; k < kKinds; ++k) {
        if (l.have[k] > 0) out += "item " + std::to_string(k) + " " + std::to_string(l.have[k]) + "\n";
    }
    for (const std::string& s : l.other) out += s + "\n";
    return out;
}

// False (and `out` empty) when the text is not a ledger.
inline bool ParseLedger(const std::string& text, Ledger* out) {
    *out = Ledger{};
    std::istringstream lines(text);
    std::string line;
    if (!std::getline(lines, line)) return false;
    if (!line.empty() && line.back() == '\r') line.pop_back();
    if (line != kLedgerHead) return false;
    while (std::getline(lines, line)) {
        if (!line.empty() && line.back() == '\r') line.pop_back();
        if (line.empty()) continue;
        int kind = -1, n = -1;
        char rest = 0;
        if (std::sscanf(line.c_str(), "item %d %d %c", &kind, &n, &rest) == 2 && BankKind(kind) && n >= 0 && n <= 1000000) {
            out->have[kind] = n;
        } else {
            out->other.push_back(line);
        }
    }
    return true;
}

}  // namespace tsv::craftbank

// --- The game side (CraftBank.cpp) ---------------------------------------------------------------

namespace tsv::feature {
class Feature;
}  // namespace tsv::feature

namespace tsv::craftbank {

// The headset session of docs/MACRO-PROBES.md passed on 2026-12-28 (bout 411, 09:45:55 to 09:46:23): Supplies
// 93 -> 103 and Ore 8 -> 18 by the game's adjust, both kept by a save and a load, both taken back exactly, and the
// owner saw the game's own counter follow. So the smith and the villages use the game's own items.
inline constexpr bool kProven = true;

// The game's code was found (the adjust, and the counts' own path). `why` when not. Any thread.
bool Ready(const char** why = nullptr);

// One kind as the game has it now. False: not readable (not ready, no hero). Any thread.
bool Read(int kind, Reading* out);

struct Result {
    bool ok = false;     // the count moved by exactly `delta`
    int before = -1, after = -1;
    int moved = 0;       // what it really moved by
    const char* why = "";
};

// `delta` of `kind` given (or taken) through the game's own function; read back and checked. The
// GAME'S THREAD only (a feature's OnImage). The game autosaves after it on its own.
Result Adjust(int kind, int delta);

// The feature table's row: the code found at the start, economy.txt's probe words, the probe.
feature::Feature& TableRow();

}  // namespace tsv::craftbank
