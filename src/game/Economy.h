// Economy: what a freed village makes, how much it holds, what a fall pays, and what Collect takes
// out (docs/MACRO-LOOP.md 5, WP4a). The owner, 2026-12-21, on what a freed village produces: "Game's
// craft items: Supplies, Steel and so on, the game's own items: they show in its menus".
//
//   Trade        one per village: villages.txt's pick (Villages.h, VillagePlan below), else picked
//                from its id within its region's table (5.2)
//   Production   only while the onryō holds the village: Freed x0.5, Restored x1.0, Thriving x1.5,
//                +25% per freed fortress in its region; Under threat pauses it, Retaken has none
//   Stock        kept in the territory book as `stockMs` (Territory.h, book v3): milliseconds of
//                production at the village's base rate (x1.0, no fortress bonus). Accrue adds the
//                elapsed time weighted by the multiplier, so one number holds every material. It
//                stops at 3 hours' worth, so idle farming has a ceiling
//   Retaken      the village loses its stock (the Mongols' gain), all of it by default
//   Raid held    pays the village's stock x1.5 at once
//   Fall cache   each freed camp or fortress pays Supplies 20 x (fort + 1), x2 when Unseen
//   Collect      turns the stock into whole craft items (Payout) and empties it; the game side pays
//                them into the game's inventory (the craft bank, 5.3) or the mod's ledger
//
// The items are the game's own craft kinds, through Gear.h's Material (CraftKindOf gives the game's
// kind number: Supplies 42, Steel 31, ...), so a Payout is a forge::Cost and can go straight to
// GearGame.h's ForgeBank::give. Prices at the smith (upgrade, reroll, salvage, 4.6) stay in
// GearForge.h: this file only earns, it never prices.
//
// Food is the mod's own good (the owner, 2026-12-22: "Hiring fighters should take food, its what the
// strawmen fought for"): the game has no such item, so it is a plain count beside every Cost here, never
// one of the craft kinds, and never in the game's save (EconomyPlay.h keeps it, Morale.h spends it). Rice
// is what makes it; every other village has a little to spare, and a fallen camp gives back what it took.
//
// Every number the plan marks [guess] is in Tuning or kTrades below, to be tuned in the headset.
// Pure: no game memory, no Windows, no I/O, no clock of its own (the caller passes the mod's ms).
// Selftested by tests/economy_selftest.cpp.
#pragma once

#include <cstdint>
#include <cstdio>
#include <string>

#include "game/Gear.h"
#include "game/GearForge.h"
#include "game/KiLevel.h"
#include "game/Territory.h"

namespace tsv::economy {

using forge::Cost;
using gear::Material;
using kilevel::Region;
using territory::Phase;

inline constexpr uint64_t kHourMs = 3600000ull;
// Any time span or stock is held under this (about 277 hours) before it is multiplied, so a clock
// jump or a corrupt book cannot overflow 64 bits. Far over any cap, so play never meets it.
inline constexpr uint64_t kMostSpanMs = 1000000000000ull;

// --- The tuning table: every [guess] of docs/MACRO-LOOP.md 5 in one place ----------------------------

struct Tuning {
    // Production by phase, per mille of the base rate (2.1: Freed x0.5, Restored x1.0, Thriving x1.5).
    // Matches territory::ProductionOf; kept here so the economy is tuned in one place.
    int freedPermille = 500;
    int restoredPermille = 1000;
    int thrivingPermille = 1500;
    // +25% per freed fortress in the village's region [guess]; at most this many count, so a
    // miscounted region cannot run away.
    int fortressPermille = 250;
    int mostFortresses = 4;
    // The stock stops at this many hours of production at the village's current rate [guess].
    int capHours = 3;
    // What a Retaken village keeps of its stock, per mille (5.2: "loses its stock": none kept).
    int retakeKeepPermille = 0;
    // A held raid pays the stock x1.5 at once (5.2 farming loop 4) [guess].
    int raidHeldPermille = 1500;
    // The fall cache (5.2): Supplies per (fort + 1) [guess], and each verdict's multiplier per mille.
    // Unseen x2 is the plan's; Swift and Unbroken earn their bonus elsewhere (an extra drop, a
    // neighbour's fort level down: 1.2), so their craft-item multiplier is x1 until tuned.
    int cacheSupplies = 20;
    int cacheFood = 6;  // Food per (fort + 1), beside the Supplies: what the garrison had taken
    int unseenPermille = 2000;
    int swiftPermille = 1000;
    int unbrokenPermille = 1000;
    // The most the Plunder perk counts (Gear.h Totals::plunder, five charms of 25%: 1.25) [guess].
    float mostPlunder = 1.25f;
    // Collect from the War page within this many metres of the village (5.2).
    float collectM = 150.0f;
};

// --- Trades: one per village, by region (5.2) --------------------------------------------------------

enum class Trade : uint8_t { Rice, Bamboo, Weavers, Mine, Forge, Tannery, Silk, Mint, Timber, Count };
inline constexpr int kTradesPerRegion = 3;
inline constexpr int kMostLines = 3;  // the materials one trade makes, Supplies included

struct Line {
    Material material = Material::Count;  // Count: an unused line
    int perHour = 0;                      // items per hour at the base rate (x1.0)
};

struct TradeRow {
    Trade trade;
    const char* name;     // log and War page word ("Azamo (rice)")
    Region region;
    Line lines[kMostLines];
    int foodPerHour = 0;  // Food an hour at the base rate, over what the village eats itself (Morale.h)
};

// The rates [guess]: Supplies 30 an hour for every trade, plus 6 of the trade's own material, split
// when the trade makes two (rice's own material is Supplies: 36). Food [guess]: 12 from rice, enough in
// an hour to hire one fighter at any mood; 2 from the rest (fish, buckwheat), so nobody is ever stuck.
// The mint's Gold is the rarest (Epic and Legendary rerolls cost it), so it gets 1 of the 6.
inline constexpr TradeRow kTrades[] = {
    {Trade::Rice, "rice", Region::Izuhara, {{Material::Supplies, 36}, {}, {}}, 12},
    {Trade::Bamboo, "bamboo", Region::Izuhara, {{Material::Supplies, 30}, {Material::Bamboo, 6}, {}}, 2},
    {Trade::Weavers, "weavers", Region::Izuhara, {{Material::Supplies, 30}, {Material::Cloth, 3}, {Material::Linen, 3}}, 2},
    {Trade::Mine, "mine", Region::Toyotama, {{Material::Supplies, 30}, {Material::Ore, 6}, {}}, 2},
    {Trade::Forge, "forge", Region::Toyotama, {{Material::Supplies, 30}, {Material::Steel, 3}, {Material::Ore, 3}}, 2},
    {Trade::Tannery, "tannery", Region::Toyotama, {{Material::Supplies, 30}, {Material::Leather, 6}, {}}, 2},
    {Trade::Silk, "silk", Region::Kamiagata, {{Material::Supplies, 30}, {Material::Silk, 6}, {}}, 2},
    {Trade::Mint, "mint", Region::Kamiagata, {{Material::Supplies, 30}, {Material::Silver, 5}, {Material::Gold, 1}}, 2},
    {Trade::Timber, "timber", Region::Kamiagata, {{Material::Supplies, 30}, {Material::Yew, 3}, {Material::WaxTree, 3}}, 2},
};
inline constexpr int kTradeCount = static_cast<int>(Trade::Count);
static_assert(sizeof(kTrades) / sizeof(kTrades[0]) == static_cast<size_t>(Trade::Count), "one row per trade");

inline const TradeRow& RowOf(Trade t) {
    const int i = static_cast<int>(t);
    return kTrades[i >= 0 && i < kTradeCount ? i : 0];
}
inline const char* TradeName(Trade t) { return RowOf(t).name; }

// A well-mixed 64-bit hash (splitmix64's finaliser): ids that differ in one bit pick unrelated trades,
// and the same id always picks the same one, on every machine.
inline uint64_t Mix(uint64_t x) {
    x += 0x9E3779B97F4A7C15ull;
    x = (x ^ (x >> 30)) * 0xBF58476D1CE4E5B9ull;
    x = (x ^ (x >> 27)) * 0x94D049BB133111EBull;
    return x ^ (x >> 31);
}

// The village's trade: one of its region's three, from its id (5.2). A region out of range reads as
// Izuhara (the start of the campaign) rather than failing: the caller resolves the region from the
// village's position (kilevel::RegionOf), so this only guards a bad value.
inline Trade TradeOf(uint64_t villageId, Region region) {
    int r = static_cast<int>(region);
    if (r < 0 || r >= kilevel::kRegions) r = 0;
    return static_cast<Trade>(r * kTradesPerRegion + static_cast<int>(Mix(villageId) % kTradesPerRegion));
}

// --- Production rate ---------------------------------------------------------------------------------

// Which places make anything: villages (the book's Village kind; the plan's 14 towns and hubs).
// Camps and fortresses pay a one-off cache when they fall instead (FallCache).
inline bool Produces(territory::Kind k) { return k == territory::Kind::Village; }

// The phase's share of the base rate, per mille: only the onryō's phases produce. Under threat
// (a raid) pauses it, Held, Dug in, Contested and Retaken make nothing.
inline int PhasePermille(Phase p, const Tuning& t = Tuning{}) {
    switch (p) {
        case Phase::Freed: return t.freedPermille;
        case Phase::Restored: return t.restoredPermille;
        case Phase::Thriving: return t.thrivingPermille;
        default: return 0;
    }
}

// The village's whole rate, per mille of the base: phase x (1 + 25% per freed fortress in its
// region). 0: it makes nothing now.
inline uint64_t RatePermille(Phase p, int fortressesFreed, const Tuning& t = Tuning{}) {
    const int phase = PhasePermille(p, t);
    if (phase <= 0) return 0;
    int forts = fortressesFreed < 0 ? 0 : fortressesFreed;
    if (forts > t.mostFortresses) forts = t.mostFortresses;
    const int bonus = 1000 + forts * (t.fortressPermille < 0 ? 0 : t.fortressPermille);
    return static_cast<uint64_t>(phase) * static_cast<uint64_t>(bonus) / 1000ull;
}

// The most stock (ms at the base rate) a village holds at this rate: capHours of its production.
inline uint64_t CapMs(uint64_t ratePermille, const Tuning& t = Tuning{}) {
    const uint64_t hours = t.capHours < 0 ? 0 : static_cast<uint64_t>(t.capHours);
    return hours * kHourMs * ratePermille / 1000ull;
}

// --- Accrue: elapsed time into stock -----------------------------------------------------------------

// Time between two readings of the mod's clock; 0 when the clock went back (a load of an older book).
inline uint64_t Elapsed(uint64_t sinceMs, uint64_t nowMs) {
    if (nowMs <= sinceMs) return 0;
    const uint64_t d = nowMs - sinceMs;
    return d > kMostSpanMs ? kMostSpanMs : d;
}

struct Accrual {
    uint64_t stockMs = 0;   // the stock now
    uint64_t addedMs = 0;   // what this step added
    bool full = false;      // it is at its cap (the War page says "full")
};

// One step of production: `elapsedMs` of play in phase `p`. The stock grows by elapsed x rate and
// stops at the cap. A stock already over the cap (the rate fell: Thriving became Freed, a fortress
// was lost) is not cut: it just grows no more until collected. Integer ms, so a 16 ms tick loses
// at most a fraction of a ms per step; the game side should accrue about once a second.
inline Accrual Accrue(uint64_t stockMs, uint64_t elapsedMs, Phase p, int fortressesFreed, const Tuning& t = Tuning{}) {
    Accrual a;
    a.stockMs = stockMs > kMostSpanMs ? kMostSpanMs : stockMs;
    const uint64_t rate = RatePermille(p, fortressesFreed, t);
    const uint64_t cap = CapMs(rate, t);
    if (rate == 0 || a.stockMs >= cap) {
        a.full = rate != 0;
        return a;
    }
    const uint64_t span = elapsedMs > kMostSpanMs ? kMostSpanMs : elapsedMs;
    uint64_t add = span * rate / 1000ull;  // at most 1e12 x ~3000: well inside 64 bits
    if (add > cap - a.stockMs) add = cap - a.stockMs;
    a.stockMs += add;
    a.addedMs = add;
    a.full = a.stockMs >= cap;
    return a;
}

// How long until the village is full at this rate (ms of play); 0: full already or makes nothing.
inline uint64_t MsToFull(uint64_t stockMs, Phase p, int fortressesFreed, const Tuning& t = Tuning{}) {
    const uint64_t rate = RatePermille(p, fortressesFreed, t);
    const uint64_t cap = CapMs(rate, t);
    if (rate == 0 || stockMs >= cap) return 0;
    return ((cap - stockMs) * 1000ull + rate - 1) / rate;
}

// --- Stock into items --------------------------------------------------------------------------------

// The Plunder perk's share (Gear.h Totals::plunder, 0.25 for +25%) as a per mille multiplier,
// clamped to 0 .. the tuning's most. A NaN reads as none.
inline uint64_t PlunderPermille(float plunder, const Tuning& t = Tuning{}) {
    float v = plunder == plunder ? plunder : 0.0f;
    if (v < 0.0f) v = 0.0f;
    if (v > t.mostPlunder) v = t.mostPlunder;
    return 1000ull + static_cast<uint64_t>(v * 1000.0f + 0.5f);
}

// The whole items `stockMs` is worth for trade `trade`, times `permille` (the Plunder multiplier,
// and the raid's x1.5). Each material is rounded down on its own; each count is held to the
// gear ledger's most (gear::kMostStock).
inline Cost ItemsOf(uint64_t stockMs, Trade trade, uint64_t permille) {
    Cost c;
    const uint64_t s = stockMs > kMostSpanMs ? kMostSpanMs : stockMs;
    const uint64_t m = permille > 10000ull ? 10000ull : permille;
    for (const Line& l : RowOf(trade).lines) {
        if (l.material == Material::Count || l.perHour <= 0) continue;
        const uint64_t per = static_cast<uint64_t>(l.perHour > 1000 ? 1000 : l.perHour);
        // s <= 1e12, per <= 1e3, m <= 1e4: the product is at most 1e19, under 2^64 (1.8e19).
        const uint64_t n = s * per * m / (kHourMs * 1000ull);
        const int most = gear::kMostStock;
        const int v = n > static_cast<uint64_t>(most) ? most : static_cast<int>(n);
        c[l.material] += v;
        if (c[l.material] > most) c[l.material] = most;
    }
    return c;
}

// The Food the same stock is worth, by the same rule.
inline int FoodOf(uint64_t stockMs, Trade trade, uint64_t permille) {
    const int perHour = RowOf(trade).foodPerHour;
    if (perHour <= 0) return 0;
    const uint64_t s = stockMs > kMostSpanMs ? kMostSpanMs : stockMs;
    const uint64_t m = permille > 10000ull ? 10000ull : permille;
    const uint64_t n = s * static_cast<uint64_t>(perHour > 1000 ? 1000 : perHour) * m / (kHourMs * 1000ull);
    return n > static_cast<uint64_t>(gear::kMostStock) ? gear::kMostStock : static_cast<int>(n);
}
inline int WaitingFood(uint64_t stockMs, Trade trade, float plunder, const Tuning& t = Tuning{}) {
    return FoodOf(stockMs, trade, PlunderPermille(plunder, t));
}
// "30 Supplies, 12 Food" ("nothing" when neither): craft items and Food in one breath.
inline std::string GoodsText(const Cost& c, int food) {
    if (food <= 0) return forge::CostText(c);
    return (c.Empty() ? std::string() : forge::CostText(c) + ", ") + std::to_string(food) + " Food";
}

// What is waiting at the village now (what Collect would pay), for the War page and the log.
inline Cost Waiting(uint64_t stockMs, Trade trade, float plunder, const Tuning& t = Tuning{}) {
    return ItemsOf(stockMs, trade, PlunderPermille(plunder, t));
}

// --- Collect -----------------------------------------------------------------------------------------

// Why Collect is refused (nullptr: it may go ahead). Player-facing, short and neutral.
inline const char* CollectRefusal(Phase p, uint64_t stockMs, Trade trade, float distanceM, const Tuning& t = Tuning{}) {
    if (p == Phase::UnderThreat) return "defend it first";
    if (p == Phase::Retaken) return "the Mongols took it";
    if (territory::HolderOf(p) != territory::Holder::You) return "it is not free";
    if (!(distanceM <= t.collectM)) return "ride to the village";
    if (ItemsOf(stockMs, trade, 1000).Empty()) return "nothing waiting yet";
    return nullptr;
}

struct Payout {
    Cost items;              // what the game side pays into the inventory (or the ledger)
    int food = 0;            // and the Food, into the mod's own count
    uint64_t takenMs = 0;    // the stock it took (the book's stockMs goes down by this)
    const char* refused = nullptr;  // why nothing was paid (nullptr: paid)
    bool Paid() const { return refused == nullptr; }
};

// Collect at the village: the whole stock becomes whole items (Plunder applied now, from what the
// onryō wears while collecting) and the stock goes to 0. The part of an item not yet made is lost
// with it [guess: simpler than a per-material remainder, and the stock is only ms]. Refused, nothing
// changes: `*stockMs` is left as it was.
//
// The phase passed must be read with the stock, under the book's lock (see the report: Book needs a
// TakeStock that reads both and zeroes the stock in one step), so a raid or retake that lands between
// reading and paying cannot pay twice or pay a lost village.
inline Payout Collect(uint64_t* stockMs, Phase p, Trade trade, float plunder, float distanceM, const Tuning& t = Tuning{}) {
    Payout out;
    if (!stockMs) {
        out.refused = "no village";
        return out;
    }
    out.refused = CollectRefusal(p, *stockMs, trade, distanceM, t);
    if (out.refused) return out;
    out.items = ItemsOf(*stockMs, trade, PlunderPermille(plunder, t));
    out.food = WaitingFood(*stockMs, trade, plunder, t);
    out.takenMs = *stockMs;
    *stockMs = 0;
    return out;
}

// --- Raids and the retake ----------------------------------------------------------------------------

// A village retaken by the Mongols: its stock is taken (5.2), all of it by default. Returns what it
// lost (ms); `*stockMs` keeps retakeKeepPermille of it.
inline uint64_t Retake(uint64_t* stockMs, const Tuning& t = Tuning{}) {
    if (!stockMs) return 0;
    int keep = t.retakeKeepPermille < 0 ? 0 : t.retakeKeepPermille > 1000 ? 1000 : t.retakeKeepPermille;
    const uint64_t s = *stockMs > kMostSpanMs ? kMostSpanMs : *stockMs;
    const uint64_t kept = s * static_cast<uint64_t>(keep) / 1000ull;
    *stockMs = kept;
    return s - kept;
}

// A raid held off: the village's stock pays at once x1.5 (and Plunder), and the stock goes to 0. No
// distance check: the onryō is there, having fought for it.
inline Payout RaidHeld(uint64_t* stockMs, Trade trade, float plunder, const Tuning& t = Tuning{}) {
    Payout out;
    if (!stockMs) {
        out.refused = "no village";
        return out;
    }
    const uint64_t raid = static_cast<uint64_t>(t.raidHeldPermille < 0 ? 0 : t.raidHeldPermille);
    out.items = ItemsOf(*stockMs, trade, raid * PlunderPermille(plunder, t) / 1000ull);
    out.food = FoodOf(*stockMs, trade, raid * PlunderPermille(plunder, t) / 1000ull);
    out.takenMs = *stockMs;
    *stockMs = 0;
    return out;
}

// --- The fall cache: what a freed camp pays at once (5.2), by verdict (1.2) --------------------------

// The fall's verdicts (Liberation.h / Reinforce.h Judge): plain flags, so either judge can feed it.
struct Verdicts {
    bool unseen = false;    // nobody SPOTTED the onryō
    bool swift = false;     // it fell before the first relief arrived
    bool unbroken = false;  // no death in the attempt
};

// Supplies 20 x (fort + 1) for a camp or a fortress that falls, x2 when Unseen (and Swift and
// Unbroken's multipliers, x1 by default), x Plunder. A village pays through production instead, so
// its fall pays no cache. `fort` is its level before the fall (0..3).
inline Cost FallCache(territory::Kind kind, int fort, const Verdicts& v, float plunder, const Tuning& t = Tuning{}) {
    Cost c;
    if (kind != territory::Kind::Camp && kind != territory::Kind::Fortress) return c;
    const int f = fort < 0 ? 0 : fort > territory::Book::kMostFort ? territory::Book::kMostFort : fort;
    uint64_t n = static_cast<uint64_t>(t.cacheSupplies < 0 ? 0 : t.cacheSupplies) * static_cast<uint64_t>(f + 1);
    const auto times = [&](bool on, int permille) {
        if (on) n = n * static_cast<uint64_t>(permille < 0 ? 0 : permille > 10000 ? 10000 : permille) / 1000ull;
    };
    times(v.unseen, t.unseenPermille);
    times(v.swift, t.swiftPermille);
    times(v.unbroken, t.unbrokenPermille);
    n = n * PlunderPermille(plunder, t) / 1000ull;
    c[Material::Supplies] = n > static_cast<uint64_t>(gear::kMostStock) ? gear::kMostStock : static_cast<int>(n);
    return c;
}

// The Food in the same cache: cacheFood x (fort + 1), by the same verdicts and Plunder. A player who has
// freed no rice village still eats, and feeds others, by taking camps.
inline int FallFood(territory::Kind kind, int fort, const Verdicts& v, float plunder, const Tuning& t = Tuning{}) {
    Tuning food = t;
    food.cacheSupplies = t.cacheFood;
    return FallCache(kind, fort, v, plunder, food)[Material::Supplies];
}

// --- The village table's say (villages.txt, Villages.h, docs/VILLAGES.md) ----------------------------
//
// What the design table decides about one village, as the economy needs it: its trade, its stock's
// ceiling and whether it takes part at all. Villages.h fills it from villages.txt (PlanOf) and falls
// back to DefaultPlan for a village with no line, so a game without the file plays exactly as the
// calls above (the hash's trade, the tuning's cap, on). This file does not read the table itself:
// Villages.h depends on Economy.h, not the other way round.
struct VillagePlan {
    Trade trade = Trade::Rice;
    int capHours = Tuning{}.capHours;
    bool on = true;  // off: no production and no Collect (testing or balance)
    int workPermille = 1000;  // how its people work (Morale.h: more when they are glad to), not the table's
};

// The built-in plan: today's hash pick in the village's region, the tuning's cap, on.
inline VillagePlan DefaultPlan(uint64_t villageId, Region region, const Tuning& t = Tuning{}) {
    VillagePlan v;
    v.trade = TradeOf(villageId, region);
    v.capHours = t.capHours;
    return v;
}

// The tuning with the village's own cap in place of the shared one, and its people's work in its rates.
inline Tuning TuningFor(const VillagePlan& v, Tuning t) {
    t.capHours = v.capHours;
    const int work = v.workPermille < 0 ? 0 : v.workPermille > 3000 ? 3000 : v.workPermille;
    for (int* rate : {&t.freedPermille, &t.restoredPermille, &t.thrivingPermille}) *rate = *rate * work / 1000;
    return t;
}

// Accrue for one village of the table: its own cap; an off village makes nothing (its stock is kept
// as it was, not lost, so turning it on again gives it back).
inline Accrual Accrue(uint64_t stockMs, uint64_t elapsedMs, Phase p, int fortressesFreed, const VillagePlan& v,
                      const Tuning& t = Tuning{}) {
    if (!v.on) {
        Accrual a;
        a.stockMs = stockMs > kMostSpanMs ? kMostSpanMs : stockMs;
        return a;
    }
    return Accrue(stockMs, elapsedMs, p, fortressesFreed, TuningFor(v, t));
}

inline uint64_t MsToFull(uint64_t stockMs, Phase p, int fortressesFreed, const VillagePlan& v, const Tuning& t = Tuning{}) {
    return v.on ? MsToFull(stockMs, p, fortressesFreed, TuningFor(v, t)) : 0;
}

inline Cost Waiting(uint64_t stockMs, const VillagePlan& v, float plunder, const Tuning& t = Tuning{}) {
    return Waiting(stockMs, v.trade, plunder, t);
}

inline const char* CollectRefusal(Phase p, uint64_t stockMs, const VillagePlan& v, float distanceM, const Tuning& t = Tuning{}) {
    if (!v.on) return "this village trades nothing now";
    return CollectRefusal(p, stockMs, v.trade, distanceM, t);
}

inline Payout Collect(uint64_t* stockMs, Phase p, const VillagePlan& v, float plunder, float distanceM,
                      const Tuning& t = Tuning{}) {
    if (!v.on) {
        Payout out;
        out.refused = stockMs ? CollectRefusal(p, *stockMs, v, distanceM, t) : "no village";
        return out;
    }
    return Collect(stockMs, p, v.trade, plunder, distanceM, t);
}

// A raid held pays even when the village is off: the onryō fought for what is there.
inline Payout RaidHeld(uint64_t* stockMs, const VillagePlan& v, float plunder, const Tuning& t = Tuning{}) {
    return RaidHeld(stockMs, v.trade, plunder, t);
}

// --- Text for the log and the War page ---------------------------------------------------------------

// "Azamo (rice): 34 Supplies, 11 Food waiting (Freed x0.5)"; "... full" when at the cap.
inline std::string WaitingLine(const std::string& village, Trade trade, Phase p, const Cost& waiting, bool full, int food = 0) {
    std::string out = village + " (" + TradeName(trade) + "): ";
    out += GoodsText(waiting, food);
    out += " waiting (";
    out += territory::PhaseName(p);
    const int pm = PhasePermille(p);
    char mult[16];
    if (pm % 1000 == 0) std::snprintf(mult, sizeof(mult), " x%d", pm / 1000);
    else std::snprintf(mult, sizeof(mult), " x%d.%d", pm / 1000, (pm % 1000) / 100);
    out += mult;
    if (full) out += ", full";
    out += ")";
    return out;
}

}  // namespace tsv::economy
