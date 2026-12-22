// EconomyPlay: what the running game does with the economy's rules (Economy.h), still without any game
// or Windows code, so the selftests can play it: economy.txt, the clock production runs on, one step of
// production over the whole book, what is paid only once over a reload, which raids pay, and what the
// War page says about Collect. EconomyGame.cpp wires it (docs/MACRO-LOOP.md 5.2).
#pragma once

#include <cmath>
#include <cstdint>
#include <cstdio>
#include <limits>
#include <map>
#include <set>
#include <sstream>
#include <string>
#include <vector>

#include "game/Economy.h"
#include "game/FortressReact.h"
#include "game/KiLevel.h"
#include "game/Liberation.h"
#include "game/Morale.h"
#include "game/Raids.h"
#include "game/Territory.h"
#include "game/Villages.h"

namespace tsv::economy {

// --- economy.txt ---------------------------------------------------------------------------------------

// The file there: on, unless it says `off`. `#` starts a comment. Every other word is left alone and not
// complained about: `probe` is the craft bank probe's own (it reads the file itself), and an older mod
// reads a newer file.
struct Switch {
    bool on = false;
    bool morale = true;  // `no_morale`: the villages' needs and morale stand still and change nothing
};
inline Switch ParseSwitch(const std::string& text, bool present) {
    Switch s;
    s.on = present;
    std::istringstream lines(text);
    std::string line;
    while (std::getline(lines, line)) {
        const size_t hash = line.find('#');
        if (hash != std::string::npos) line.resize(hash);
        std::istringstream words(line);
        std::string w;
        while (words >> w) {
            w = villages::Lower(w);
            if (w == "off") s.on = false;
            if (w == "on") s.on = present;
            if (w == "no_morale") s.morale = false;
            if (w == "morale") s.morale = true;
        }
    }
    return s;
}

// --- The play clock ------------------------------------------------------------------------------------

// Production runs on time played: only between two images of play, and never more than kMostImageMs for
// one step, so a pause, a menu, a cutscene, a load or a hitch adds nothing (a wall clock would jump by all
// of it at the next image).
struct PlayClock {
    static constexpr uint64_t kMostImageMs = 250;
    uint64_t lastMs = 0;     // the last image of play; 0: none since a pause
    uint64_t playedMs = 0;   // this session
    uint64_t waitingMs = 0;  // played and not yet given to production

    void Image(uint64_t nowMs) {
        if (lastMs && nowMs > lastMs) {
            const uint64_t d = nowMs - lastMs;
            const uint64_t add = d > kMostImageMs ? kMostImageMs : d;
            playedMs += add;
            waitingMs += add;
        }
        lastMs = nowMs;
    }
    void Pause() { lastMs = 0; }
    // A load: what was played before it belongs to the book that is gone.
    void Load() {
        lastMs = 0;
        waitingMs = 0;
    }
    // The time to give production, once there is `leastMs` of it (else 0).
    uint64_t Take(uint64_t leastMs) {
        if (waitingMs < leastMs) return 0;
        const uint64_t t = waitingMs;
        waitingMs = 0;
        return t;
    }
};

// --- One step over the book -----------------------------------------------------------------------------

// The village's name for people: the table's, else the town's we know, else the book's without its id.
inline std::string VillageName(const territory::Place& p, const villages::Table& table) {
    if (const villages::Village* v = villages::Find(table, p.id)) {
        if (!v->name.empty()) return v->name;
    }
    const int town = fortressreact::TownOf(p.id);
    return fortressreact::ShortName(town >= 0 ? std::string(fortressreact::kTowns[town].name) : p.name);
}

// Fortresses that are the onryō's in each campaign region (the +25% each: Tuning::fortressPermille). One
// under a raid does not count until it is held: what it guards is not safe.
struct RegionForts {
    int n[kilevel::kRegions] = {};
    int Of(Region r) const {
        const int i = static_cast<int>(r);
        return i >= 0 && i < kilevel::kRegions ? n[i] : 0;
    }
};
template <typename Places>
inline RegionForts FortressesFreed(const Places& places, const kilevel::Config& cfg) {
    RegionForts f;
    for (const territory::Place& p : places) {
        if (p.kind != territory::Kind::Fortress || !p.placed) continue;
        if (territory::HolderOf(territory::PhaseOf(p)) != territory::Holder::You) continue;
        ++f.n[static_cast<int>(kilevel::RegionOf(cfg, p.y))];
    }
    return f;
}

// One village that is the onryō's (or is being raided), as of the last step.
struct Lot {
    uint64_t id = 0;
    std::string name;
    float x = 0, y = 0;  // world cm
    Phase phase = Phase::Freed;
    VillagePlan plan;
    int forts = 0;
    uint64_t stockMs = 0;
    uint64_t addedMs = 0;  // this step
    bool full = false;
    int restore = 0;       // the book's restore stage (Morale.h: shelter)

    morale::Sight Seen(const Tuning& t = Tuning{}) const {
        morale::Sight s;
        s.phase = phase;
        s.restore = restore;
        s.stockMs = stockMs;
        s.ratePermille = RatePermille(phase, forts, TuningFor(plan, t));
        s.trade = plan.trade;
        s.on = plan.on;
        return s;
    }
};

// How each village's people work now (Morale.h Band::workPermille), for the step below; one not in it
// works as usual.
using Work = std::map<uint64_t, int>;

// `elapsedMs` of play for every village of the book: each one's phase is read and its stock grown in one
// locked step (Book::GrowStock). A place the game has not shown yet this session (`placed` false) has no
// position, so no region: it waits. 0 ms only reads (after a Collect). Returns the onryō's villages.
inline std::vector<Lot> AccrueBook(territory::Book& book, const villages::Table& table, const kilevel::Config& cfg,
                                   uint64_t elapsedMs, const Tuning& t = Tuning{}, const Work* work = nullptr) {
    std::vector<Lot> lots;
    const std::vector<territory::Place> places = book.Snapshot();
    const RegionForts forts = FortressesFreed(places, cfg);
    for (const territory::Place& p : places) {
        if (!Produces(p.kind) || !p.placed) continue;
        const villages::Design d = villages::DesignOf(table, p.id, kilevel::RegionOf(cfg, p.y), t);
        Lot lot;
        lot.id = p.id;
        lot.x = p.x;
        lot.y = p.y;
        lot.forts = forts.Of(d.region);
        lot.plan.trade = d.trade;
        lot.plan.capHours = d.capHours;
        lot.plan.on = d.on;
        if (work) {
            const auto w = work->find(p.id);
            if (w != work->end()) lot.plan.workPermille = w->second;
        }
        book.GrowStock(p.id, [&](const territory::Place& now, uint64_t* stockMs) {
            lot.phase = territory::PhaseOf(now);
            lot.restore = now.restore;
            const Accrual a = Accrue(*stockMs, elapsedMs, lot.phase, lot.forts, lot.plan, t);
            *stockMs = a.stockMs;
            lot.stockMs = a.stockMs;
            lot.addedMs = a.addedMs;
            lot.full = a.full;
        });
        const territory::Holder h = territory::HolderOf(lot.phase);
        if (h != territory::Holder::You && h != territory::Holder::Raid) continue;
        lot.name = VillageName(p, table);
        lots.push_back(lot);
    }
    return lots;
}

// One step of the people of those villages, by the same play time (Morale.h). A line for each whose mood
// or needs changed: "Azamo: Hungry -> Wary: Azamo Wary 41 (food short: ...)". `ledger` holds them.
inline std::vector<std::string> LiveBook(morale::Ledger* ledger, const std::vector<Lot>& lots, uint64_t elapsedMs,
                                         const Tuning& t = Tuning{}, const morale::Tuning& m = morale::Tuning{}) {
    std::vector<std::string> said;
    for (const Lot& l : lots) {
        const bool met = ledger->Find(l.id) != nullptr;
        morale::Folk& f = ledger->Of(l.id, m);
        const morale::Sight s = l.Seen(t);
        const morale::Needs before = morale::NeedsOf(f, s, m);
        const morale::Mood was = morale::MoodOf(f, before, m);
        morale::Step(&f, s, elapsedMs, m);
        const morale::Needs after = morale::NeedsOf(f, s, m);
        const morale::Mood now = morale::MoodOf(f, after, m);
        if (!met) said.push_back(l.name + ": its people: " + morale::LogText(l.name, f, s, m));
        else if (now != was) said.push_back(l.name + ": " + morale::MoodName(was) + " -> " + morale::MoodName(now) + ": " + morale::LogText(l.name, f, s, m));
        else if (after != before) said.push_back(l.name + ": a need changed: " + morale::LogText(l.name, f, s, m));
    }
    return said;
}
// How they work, for the next step's production.
inline Work WorkOf(const morale::Ledger& ledger, const morale::Tuning& m = morale::Tuning{}) {
    Work w;
    for (const auto& [id, f] : ledger.folk) w[id] = morale::BandOf(f.Level(), m).workPermille;
    return w;
}

// The log's once-a-minute line: "2 village(s): Azamo (rice): 34 Supplies waiting (Freed x0.5), 125 min to
// full; Komatsu (forge) is off in villages.txt". At most `most` are named.
inline std::string SummaryLine(const std::vector<Lot>& lots, float plunder, size_t most = 6, const Tuning& t = Tuning{}) {
    std::string s = std::to_string(lots.size()) + " village(s): ";
    for (size_t i = 0; i < lots.size() && i < most; ++i) {
        const Lot& l = lots[i];
        if (i) s += "; ";
        if (!l.plan.on) {
            s += l.name + " (" + TradeName(l.plan.trade) + ") is off in villages.txt";
            continue;
        }
        s += WaitingLine(l.name, l.plan.trade, l.phase, Waiting(l.stockMs, l.plan, plunder, t), l.full,
                         WaitingFood(l.stockMs, l.plan.trade, plunder, t));
        const uint64_t left = MsToFull(l.stockMs, l.phase, l.forts, l.plan, t);
        if (left) s += ", " + std::to_string((left + 59999) / 60000) + " min to full";
        if (l.forts) s += ", " + std::to_string(l.forts) + " fortress(es)";
    }
    if (lots.size() > most) s += "; and " + std::to_string(lots.size() - most) + " more";
    return s;
}

// --- Paying ---------------------------------------------------------------------------------------------

// A payment that could not be made (the gear is off, the bank refused) goes back to its village, inside
// Book::TakeStock, unless the village was lost meanwhile (its stock is the Mongols' then).
inline bool GiveBack(const territory::Place& p, uint64_t* stockMs, uint64_t takenMs) {
    if (territory::HolderOf(territory::PhaseOf(p)) != territory::Holder::You) return false;
    *stockMs += takenMs;
    return true;
}

// Which of the book's moves is a raid beaten. Raided -> Freed alone is not enough: a raid that fizzled
// (no attacker could be made) and one a load cut short (Raids.h Reset) make the same move, and paying
// x1.5 for those would make reloading the best way to farm.
inline bool RaidPays(const territory::Change& c) {
    return c.from == territory::State::Raided && c.to == territory::State::Freed && c.why == "raid beaten";
}

// "Supplies 120 -> 154, Steel 3 -> 5": what a payment did to the purse.
inline std::string PaidText(const Cost& items, const forge::Purse& before, const forge::Purse& after) {
    std::string s;
    for (int m = 0; m < gear::kMaterials; ++m) {
        if (items.n[m] <= 0) continue;
        s += (s.empty() ? "" : ", ") + std::string(gear::MaterialName(static_cast<Material>(m))) + " " +
             std::to_string(before.have[m]) + " -> " + std::to_string(after.have[m]);
    }
    return s.empty() ? std::string("nothing") : s;
}

// The verdicts of a fall, as FallCache wants them.
inline Verdicts VerdictsOf(const liberation::Verdict& v) {
    Verdicts out;
    out.unseen = v.judged && v.unseen;
    out.swift = v.judged && v.swift;
    out.unbroken = v.judged && v.unbroken;
    return out;
}

// What was already paid, over a reload. The book goes back with the save; the mod's ledger does not when
// that save has no gear file beside it (the logs of 2026-12-18: "has no gear file ... your inventory
// carries over" at every load). So: collect, die before the next save, and the village would hold the
// same stock again with its items still in the purse. This remembers each payment and which saves the
// running game had by then; a save of those that was last written before the payment gives that village
// back with nothing waiting. Another playthrough's save is not touched, nor is one written since, nor a
// load that took the ledger back too. Not needed (never told) once the bank is in the game's own save.
//
// Food is the other way round: it is kept beside the book (Morale.h), so a load takes it back while the
// items stay. A village that starts empty because it was paid already owes its Food again: FoodPaid says
// how much, and the load gives it. Neither is ever had twice, and neither is lost.
class PaidMemory {
public:
    // The running game comes from `slot` now (empty: none was read).
    void Loaded(const std::string& slot) {
        line_.clear();
        if (!slot.empty()) line_.insert(slot);
    }
    // The book is about to be written beside `slot`.
    void Writing(const std::string& slot) {
        if (slot.empty()) return;
        line_.insert(slot);
        written_[slot] = ++at_;
    }
    // Village `id` was paid. `ledgerLoads`: GearGame.h LedgerLoads() then.
    void Paid(uint64_t id, uint32_t ledgerLoads, int food = 0) {
        paid_[id] = Entry{++at_, ledgerLoads, line_};
        if (food > 0) food_.push_back({food, paid_[id]});
        if (food_.size() > 512) food_.erase(food_.begin());
    }
    // The Food of every payment `slot`'s book does not know of (before Loaded(slot)).
    int FoodPaid(const std::string& slot, uint32_t ledgerLoads) const {
        int n = 0;
        for (const auto& [food, e] : food_) n += Before(slot, ledgerLoads, e) ? food : 0;
        return n;
    }
    // The villages whose stock in `slot`'s book was paid already (before Loaded(slot)).
    std::vector<uint64_t> AlreadyPaid(const std::string& slot, uint32_t ledgerLoads) const {
        std::vector<uint64_t> out;
        for (const auto& [id, e] : paid_) {
            if (Before(slot, ledgerLoads, e)) out.push_back(id);
        }
        return out;
    }

private:
    struct Entry {
        uint64_t at = 0;
        uint32_t ledgerLoads = 0;
        std::set<std::string> line;  // the saves of that running game
    };
    // `slot` was last written before payment `e`, in the same game, and the items of it are still there.
    bool Before(const std::string& slot, uint32_t ledgerLoads, const Entry& e) const {
        const auto w = written_.find(slot);
        return e.at > (w == written_.end() ? 0 : w->second) && e.ledgerLoads == ledgerLoads && e.line.count(slot) != 0;
    }
    uint64_t at_ = 0;  // the order of writes and payments, not a time
    std::set<std::string> line_;
    std::map<std::string, uint64_t> written_;
    std::map<uint64_t, Entry> paid_;
    std::vector<std::pair<int, Entry>> food_;
};

// --- The War page's Collect -------------------------------------------------------------------------------

struct CollectView {
    bool shown = false;             // a village is the onryō's: the row and its line are there
    uint64_t id = 0;
    std::string name;
    std::string line;               // the page's line
    const char* refused = nullptr;  // why not now (nullptr: it may be collected here)
    Cost waiting;
    int food = 0;                   // the Food in it
    bool here = false;              // the onryō is at it (Collect's reach): it can be fed too
};

// The village Collect is about: the one the onryō is at, else the nearest (one that is off only when no
// other is there); with no position known, the one with the most waiting. The line says what waits and,
// when it cannot be had here, what to do about it (of several materials only how many items there, so
// the line fits left of the map):
//   "Azamo: 34 Supplies waiting"   "Ride to Azamo, 1.2 km north: 34 Supplies"   "Defend Azamo first: 34 Supplies"
// Longer than this and "here" counts them too: "Komatsu: 161 items, 9 Food waiting, full".
inline constexpr size_t kLineChars = 50;
inline constexpr size_t kRideChars = 56;  // "Ride to Komatsu Forge, north-east: 161 items, 9 Food"
inline CollectView ViewOf(const std::vector<Lot>& lots, bool known, float x, float y, float plunder,
                          const Tuning& t = Tuning{}) {
    CollectView v;
    const Lot* best = nullptr;
    float bestM = 0.0f;
    const float unknown = std::numeric_limits<float>::infinity();
    for (const Lot& l : lots) {
        const float dx = l.x - x, dy = l.y - y;
        const float m = known ? std::sqrt(dx * dx + dy * dy) / 100.0f : unknown;
        const bool better = !best || (l.plan.on != best->plan.on ? l.plan.on
                                                                 : known ? m < bestM : l.stockMs > best->stockMs);
        if (!better) continue;
        best = &l;
        bestM = m;
    }
    if (!best) return v;
    v.shown = true;
    v.id = best->id;
    v.name = best->name;
    v.waiting = Waiting(best->stockMs, best->plan, plunder, t);
    v.food = best->plan.on ? WaitingFood(best->stockMs, best->plan.trade, plunder, t) : 0;
    v.here = bestM <= t.collectM;
    v.refused = CollectRefusal(best->phase, best->stockMs, best->plan, bestM, t);
    int kinds = v.food > 0, count = 0;
    for (const int n : v.waiting.n) {
        kinds += n > 0;
        count += n;
    }
    // Food is named whenever there is some: it is what a hungry village is ridden to for.
    const std::string counted = std::to_string(count) + " items" + (v.food > 0 ? ", " + std::to_string(v.food) + " Food" : "");
    const std::string items = v.waiting.Empty() && v.food <= 0 ? std::string("nothing yet") : GoodsText(v.waiting, v.food);
    if (!best->plan.on) {
        v.line = v.name + ": trades nothing now";
    } else if (best->phase == Phase::UnderThreat) {
        v.line = "Defend " + v.name + " first: " + items;
        if (v.line.size() > kLineChars) v.line = "Defend " + v.name + " first: " + counted;
    } else if (!(bestM <= t.collectM)) {
        const std::string ride = "Ride to " + v.name, what = ": " + (kinds > 1 ? counted : items);
        v.line = ride + what;
        if (known) {
            const float from[3] = {x, y, 0.0f}, to[3] = {best->x, best->y, 0.0f};
            char b[48];
            if (bestM >= 1000.0f) std::snprintf(b, sizeof(b), ", %.1f km %s", bestM / 1000.0f, raids::Bearing(from, to));
            else std::snprintf(b, sizeof(b), ", %.0f m %s", bestM, raids::Bearing(from, to));
            v.line = ride + b + what;
            // Too long with both: the way there, not how far (the map beside it shows that).
            if (v.line.size() > kRideChars) v.line = ride + ", " + raids::Bearing(from, to) + what;
        }
    } else {
        const bool none = v.waiting.Empty() && v.food <= 0;
        const std::string end = std::string(" waiting") + (best->full ? ", full" : "");
        v.line = v.name + ": " + (none ? std::string("nothing") : items) + end;
        if (v.line.size() > kLineChars) v.line = v.name + ": " + counted + end;
    }
    return v;
}

// A refusal on the panel's status line: "Not yet: ride to the village."
inline std::string RefusalText(const char* refused) { return std::string("Not yet: ") + refused + "."; }

}  // namespace tsv::economy
