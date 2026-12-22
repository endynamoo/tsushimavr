// Offline checks for the economy (src/game/Economy.h, docs/MACRO-LOOP.md 5): the trades and their
// regions, production by phase and the fortress bonus, the cap, zero and huge elapsed times, the
// items a stock is worth, Collect and its refusals, the retake, a held raid, the fall cache by
// verdict, Plunder, the War page line, and that all of it is deterministic.
// And how the game runs them (src/game/EconomyPlay.h): economy.txt, the play clock, a step over the book,
// Collect against a retake, two saves, a village turned off, an old book, the payments over a reload,
// which raids pay, and the War page's line.
//   build\bin\economy_selftest.exe

#include <atomic>
#include <cstdio>
#include <cstring>
#include <limits>
#include <set>
#include <map>
#include <string>
#include <thread>
#include <vector>

#include "game/Economy.h"
#include "game/EconomyPlay.h"

namespace {

int g_checks = 0;
int g_failures = 0;

void Check(const char* name, bool ok) {
    ++g_checks;
    if (!ok) {
        ++g_failures;
        std::printf("FAIL %s\n", name);
    }
}

using namespace tsv::economy;
using tsv::gear::CraftKindOf;

const Tuning kT;
constexpr uint64_t kH = kHourMs;

void TestTrades() {
    // Each region has its own three trades, in the plan's order.
    for (int i = 0; i < kTradeCount; ++i) {
        const TradeRow& r = kTrades[i];
        Check("trades: rows in enum order", static_cast<int>(r.trade) == i);
        Check("trades: three per region", static_cast<int>(r.region) == i / kTradesPerRegion);
        Check("trades: every trade makes Supplies", r.lines[0].material == Material::Supplies && r.lines[0].perHour >= 30);
    }
    Check("trades: Izuhara rice bamboo weavers", RowOf(Trade::Rice).region == Region::Izuhara &&
                                                    RowOf(Trade::Bamboo).region == Region::Izuhara &&
                                                    RowOf(Trade::Weavers).region == Region::Izuhara);
    Check("trades: Toyotama mine forge tannery", RowOf(Trade::Mine).region == Region::Toyotama &&
                                                    RowOf(Trade::Forge).region == Region::Toyotama &&
                                                    RowOf(Trade::Tannery).region == Region::Toyotama);
    Check("trades: Kamiagata silk mint timber", RowOf(Trade::Silk).region == Region::Kamiagata &&
                                                   RowOf(Trade::Mint).region == Region::Kamiagata &&
                                                   RowOf(Trade::Timber).region == Region::Kamiagata);
    // The game's own craft kinds (MACRO-LOOP.md 5.1): the materials map to them through Gear.h.
    Check("kinds: Supplies 42", CraftKindOf(Material::Supplies) == 42);
    Check("kinds: Steel 31, Ore 22", CraftKindOf(Material::Steel) == 31 && CraftKindOf(Material::Ore) == 22);
    Check("kinds: Silk 39, Gold 30", CraftKindOf(Material::Silk) == 39 && CraftKindOf(Material::Gold) == 30);
    Check("kinds: Yew 40, Wax tree 41", CraftKindOf(Material::Yew) == 40 && CraftKindOf(Material::WaxTree) == 41);
    Check("trades: forge makes Steel and Ore", RowOf(Trade::Forge).lines[1].material == Material::Steel &&
                                                  RowOf(Trade::Forge).lines[2].material == Material::Ore);
    Check("trades: mint makes Silver and Gold", RowOf(Trade::Mint).lines[1].material == Material::Silver &&
                                                   RowOf(Trade::Mint).lines[2].material == Material::Gold);

    // TradeOf: always within the region, the same every call, and spread across the three.
    for (int r = 0; r < tsv::kilevel::kRegions; ++r) {
        std::set<int> seen;
        bool inRegion = true, stable = true;
        for (uint64_t id = 1; id < 200; ++id) {
            const uint64_t big = id * 0x9E3779B97F4A7C15ull;
            const Trade a = TradeOf(big, static_cast<Region>(r));
            inRegion = inRegion && RowOf(a).region == static_cast<Region>(r);
            stable = stable && TradeOf(big, static_cast<Region>(r)) == a;
            seen.insert(static_cast<int>(a));
        }
        Check("tradeof: stays in its region", inRegion);
        Check("tradeof: deterministic", stable);
        Check("tradeof: all three picked", seen.size() == 3);
    }
    // A fixed id gives a fixed trade on every machine (the hash is spelt out, not std::hash).
    Check("tradeof: Mix is splitmix64", Mix(0) == 0xE220A8397B1DCDAFull);
    Check("tradeof: bad region reads as Izuhara", RowOf(TradeOf(7, static_cast<Region>(9))).region == Region::Izuhara);
    Check("tradeof: name", std::strcmp(TradeName(Trade::Rice), "rice") == 0);
}

void TestRates() {
    Check("rate: Freed 500", RatePermille(Phase::Freed, 0) == 500);
    Check("rate: Restored 1000", RatePermille(Phase::Restored, 0) == 1000);
    Check("rate: Thriving 1500", RatePermille(Phase::Thriving, 0) == 1500);
    const Phase none[] = {Phase::Held, Phase::DugIn1, Phase::DugIn2, Phase::DugIn3, Phase::Contested,
                          Phase::UnderThreat, Phase::Retaken};
    bool zero = true;
    for (Phase p : none) zero = zero && RatePermille(p, 3) == 0;
    Check("rate: other phases make nothing", zero);
    // The table agrees with the book's ProductionOf.
    bool agree = true;
    for (int i = 0; i < tsv::territory::kPhases; ++i) {
        const Phase p = static_cast<Phase>(i);
        agree = agree && PhasePermille(p) == static_cast<int>(tsv::territory::ProductionOf(p) * 1000.0f + 0.5f);
    }
    Check("rate: matches territory::ProductionOf", agree);
    Check("rate: +25% per freed fortress", RatePermille(Phase::Restored, 2) == 1500);
    Check("rate: fortress bonus on Freed", RatePermille(Phase::Freed, 1) == 625);
    Check("rate: fortresses capped", RatePermille(Phase::Restored, 50) == RatePermille(Phase::Restored, kT.mostFortresses));
    Check("rate: negative fortresses read 0", RatePermille(Phase::Restored, -3) == 1000);
    Check("cap: 3 h at x1", CapMs(1000) == 3 * kH);
    Check("cap: 1.5 h of base at x0.5", CapMs(500) == 3 * kH / 2);
    Check("cap: nothing at rate 0", CapMs(0) == 0);
    Check("produces: villages only", Produces(tsv::territory::Kind::Village) && !Produces(tsv::territory::Kind::Camp) &&
                                         !Produces(tsv::territory::Kind::Fortress));
}

void TestAccrue() {
    // Zero elapsed adds nothing.
    Accrual a = Accrue(1000, 0, Phase::Restored, 0);
    Check("accrue: zero elapsed", a.stockMs == 1000 && a.addedMs == 0 && !a.full);
    // An hour Restored is an hour of base; Freed half; Thriving 1.5.
    Check("accrue: Restored 1 h", Accrue(0, kH, Phase::Restored, 0).stockMs == kH);
    Check("accrue: Freed 1 h", Accrue(0, kH, Phase::Freed, 0).stockMs == kH / 2);
    Check("accrue: Thriving 1 h", Accrue(0, kH, Phase::Thriving, 0).stockMs == kH * 3 / 2);
    Check("accrue: one fortress", Accrue(0, kH, Phase::Restored, 1).stockMs == kH * 5 / 4);
    // Paused and none.
    a = Accrue(5000, kH, Phase::UnderThreat, 0);
    Check("accrue: under threat pauses, keeps stock", a.stockMs == 5000 && a.addedMs == 0 && !a.full);
    Check("accrue: Held makes nothing", Accrue(0, kH, Phase::Held, 0).stockMs == 0);
    Check("accrue: Retaken makes nothing", Accrue(0, kH, Phase::Retaken, 0).stockMs == 0);
    // The cap: 3 h worth at the current rate.
    a = Accrue(0, 10 * kH, Phase::Restored, 0);
    Check("cap: stops at 3 h", a.stockMs == 3 * kH && a.full);
    a = Accrue(0, 10 * kH, Phase::Thriving, 0);
    Check("cap: Thriving stops at 4.5 h of base", a.stockMs == 9 * kH / 2 && a.full);
    a = Accrue(3 * kH - 10, 1000, Phase::Restored, 0);
    Check("cap: the last bit fills it exactly", a.stockMs == 3 * kH && a.addedMs == 10 && a.full);
    a = Accrue(3 * kH, 1000, Phase::Restored, 0);
    Check("cap: full adds nothing", a.stockMs == 3 * kH && a.addedMs == 0 && a.full);
    // The rate fell (Thriving -> Freed): the stock over the new cap is kept, not cut, and grows no more.
    a = Accrue(4 * kH, kH, Phase::Freed, 0);
    Check("cap: over a lower cap is kept", a.stockMs == 4 * kH && a.addedMs == 0 && a.full);
    // Huge elapsed times and stocks do not overflow.
    a = Accrue(0, ~0ull, Phase::Thriving, 4);
    Check("overflow: max elapsed caps", a.stockMs == CapMs(RatePermille(Phase::Thriving, 4)) && a.full);
    a = Accrue(~0ull, ~0ull, Phase::Thriving, 4);
    Check("overflow: max stock is clamped", a.stockMs == kMostSpanMs && a.addedMs == 0);
    Check("elapsed: forward", Elapsed(1000, 3500) == 2500);
    Check("elapsed: clock back is 0", Elapsed(5000, 1000) == 0);
    Check("elapsed: same is 0", Elapsed(5000, 5000) == 0);
    Check("elapsed: huge is clamped", Elapsed(0, ~0ull) == kMostSpanMs);
    // Ticking in small steps lands where one big step does (1 s ticks, exact at these rates).
    uint64_t s = 0;
    for (int i = 0; i < 3600; ++i) s = Accrue(s, 1000, Phase::Thriving, 1).stockMs;
    Check("accrue: 3600 one-second ticks = one hour", s == Accrue(0, kH, Phase::Thriving, 1).stockMs);
    // Odd ticks lose at most a fraction of a ms each.
    s = 0;
    for (int i = 0; i < 1000; ++i) s = Accrue(s, 17, Phase::Restored, 1).stockMs;
    Check("accrue: 17 ms ticks lose under 1 ms each", s <= 21250 && s >= 21250 - 1000);
    Check("tofull: empty Restored is 3 h", MsToFull(0, Phase::Restored, 0) == 3 * kH);
    Check("tofull: empty Freed is 3 h of play", MsToFull(0, Phase::Freed, 0) == 3 * kH);
    Check("tofull: full is 0", MsToFull(3 * kH, Phase::Restored, 0) == 0);
    Check("tofull: makes nothing is 0", MsToFull(0, Phase::Held, 0) == 0);
}

void TestItems() {
    // An hour of base: rice 36 Supplies; forge 30 Supplies, 3 Steel, 3 Ore; mint 5 Silver, 1 Gold.
    Cost c = ItemsOf(kH, Trade::Rice, 1000);
    Check("items: rice 1 h", c[Material::Supplies] == 36 && c[Material::Steel] == 0);
    c = ItemsOf(kH, Trade::Forge, 1000);
    Check("items: forge 1 h", c[Material::Supplies] == 30 && c[Material::Steel] == 3 && c[Material::Ore] == 3);
    c = ItemsOf(kH, Trade::Mint, 1000);
    Check("items: mint 1 h", c[Material::Silver] == 5 && c[Material::Gold] == 1);
    c = ItemsOf(kH, Trade::Weavers, 1000);
    Check("items: weavers 1 h", c[Material::Cloth] == 3 && c[Material::Linen] == 3);
    c = ItemsOf(kH, Trade::Timber, 1000);
    Check("items: timber 1 h", c[Material::Yew] == 3 && c[Material::WaxTree] == 3);
    // Rounded down per material: 30 min of mint is 15 Supplies, 2 Silver, no Gold.
    c = ItemsOf(kH / 2, Trade::Mint, 1000);
    Check("items: rounded down", c[Material::Supplies] == 15 && c[Material::Silver] == 2 && c[Material::Gold] == 0);
    Check("food: rice makes it, everybody has a little", FoodOf(kH, Trade::Rice, 1000) == 12 && FoodOf(kH, Trade::Mint, 1000) == 2 &&
                                                              FoodOf(0, Trade::Rice, 1000) == 0);
    for (const TradeRow& r : kTrades) Check("food: from every village, rice the most", r.foodPerHour > 0 && (r.trade == Trade::Rice || r.foodPerHour * 4 <= RowOf(Trade::Rice).foodPerHour));
    Check("food: held to the most", FoodOf(~0ull, Trade::Rice, 10000) == tsv::gear::kMostStock);
    Check("food: said with the rest", GoodsText(c, 3) == tsv::forge::CostText(c) + ", 3 Food" && GoodsText(Cost{}, 3) == "3 Food" &&
                                          GoodsText(Cost{}, 0) == "nothing");
    Check("items: none from 0", ItemsOf(0, Trade::Rice, 1000).Empty());
    // The plan's headset example: Azamo (rice) Freed x0.5, about 34 Supplies waiting.
    // 114 min of play at x0.5 is 57 min of base: 36 x 57 / 60 = 34.2.
    const uint64_t stock = Accrue(0, Elapsed(0, 114 * 60000ull), Phase::Freed, 0).stockMs;
    Check("items: Azamo example 34 Supplies", Waiting(stock, Trade::Rice, 0.0f)[Material::Supplies] == 34);
    // Plunder +25%: 36 -> 45.
    Check("plunder: +25%", Waiting(kH, Trade::Rice, 0.25f)[Material::Supplies] == 45);
    Check("plunder: negative is none", Waiting(kH, Trade::Rice, -1.0f)[Material::Supplies] == 36);
    const float nan = std::numeric_limits<float>::quiet_NaN();
    Check("plunder: NaN is none", Waiting(kH, Trade::Rice, nan)[Material::Supplies] == 36);
    Check("plunder: clamped", PlunderPermille(100.0f) == 1000 + static_cast<uint64_t>(kT.mostPlunder * 1000.0f + 0.5f));
    // Overflow: the biggest stock and multiplier stay in range and under the ledger's most.
    c = ItemsOf(~0ull, Trade::Rice, ~0ull);
    Check("overflow: items held to the most", c[Material::Supplies] == tsv::gear::kMostStock);
    c = ItemsOf(kMostSpanMs, Trade::Mint, 1000);
    Check("overflow: big stock counts right", c[Material::Gold] == static_cast<int>(kMostSpanMs / kH));
}

void TestCollect() {
    uint64_t stock = 2 * kH;
    Payout p = Collect(&stock, Phase::Restored, Trade::Forge, 0.0f, 20.0f);
    Check("collect: paid", p.Paid() && p.items[Material::Supplies] == 60 && p.items[Material::Steel] == 6 &&
                               p.items[Material::Ore] == 6);
    Check("collect: and its Food", p.food == 4);
    Check("collect: stock emptied", stock == 0 && p.takenMs == 2 * kH);
    // Again at once: nothing waiting, refused, nothing changes.
    p = Collect(&stock, Phase::Restored, Trade::Forge, 0.0f, 20.0f);
    Check("collect: twice refused", !p.Paid() && p.items.Empty() && stock == 0 && p.takenMs == 0);
    // Too little for one item: refused, and the stock is kept to grow.
    stock = 1000;
    p = Collect(&stock, Phase::Restored, Trade::Rice, 0.0f, 20.0f);
    Check("collect: under one item refused, kept", !p.Paid() && stock == 1000);
    // Too far.
    stock = kH;
    p = Collect(&stock, Phase::Thriving, Trade::Rice, 0.0f, 151.0f);
    Check("collect: too far refused", !p.Paid() && stock == kH && std::strcmp(p.refused, "ride to the village") == 0);
    p = Collect(&stock, Phase::Thriving, Trade::Rice, 0.0f, std::numeric_limits<float>::quiet_NaN());
    Check("collect: unknown distance refused", !p.Paid() && stock == kH);
    p = Collect(&stock, Phase::Thriving, Trade::Rice, 0.0f, 150.0f);
    Check("collect: at 150 m paid", p.Paid() && stock == 0);
    // Not the onryō's: under threat, retaken, held.
    stock = kH;
    p = Collect(&stock, Phase::UnderThreat, Trade::Rice, 0.0f, 0.0f);
    Check("collect: under threat refused", !p.Paid() && stock == kH && std::strcmp(p.refused, "defend it first") == 0);
    p = Collect(&stock, Phase::Retaken, Trade::Rice, 0.0f, 0.0f);
    Check("collect: retaken refused", !p.Paid() && stock == kH);
    p = Collect(&stock, Phase::Held, Trade::Rice, 0.0f, 0.0f);
    Check("collect: held refused", !p.Paid() && stock == kH);
    p = Collect(nullptr, Phase::Restored, Trade::Rice, 0.0f, 0.0f);
    Check("collect: no village", !p.Paid());
    // Plunder applies at collect.
    stock = kH;
    p = Collect(&stock, Phase::Restored, Trade::Rice, 0.25f, 0.0f);
    Check("collect: Plunder", p.items[Material::Supplies] == 45);
}

void TestRetakeAndRaid() {
    uint64_t stock = 2 * kH;
    Check("retake: loses all", Retake(&stock) == 2 * kH && stock == 0);
    Check("retake: empty loses nothing", Retake(&stock) == 0 && stock == 0);
    Check("retake: null", Retake(nullptr) == 0);
    Tuning half;
    half.retakeKeepPermille = 500;
    stock = 2 * kH;
    Check("retake: tuned keep half", Retake(&stock, half) == kH && stock == kH);
    // Retake while collecting: the two orders the book's lock allows.
    // Collect first, then the retake: paid once, the retake takes nothing.
    stock = kH;
    Payout p = Collect(&stock, Phase::Restored, Trade::Rice, 0.0f, 0.0f);
    Check("race: collect then retake", p.Paid() && Retake(&stock) == 0);
    // The retake first: the phase read with the stock is Retaken, so Collect pays nothing.
    stock = kH;
    Retake(&stock);
    p = Collect(&stock, Phase::Retaken, Trade::Rice, 0.0f, 0.0f);
    Check("race: retake then collect", !p.Paid() && p.items.Empty());
    // Freed again after a retake: starts from nothing.
    Check("race: freed again starts empty", Accrue(stock, 0, Phase::Freed, 0).stockMs == 0);
    // A held raid: x1.5 at once, the stock emptied.
    stock = 2 * kH;
    p = RaidHeld(&stock, Trade::Rice, 0.0f);
    Check("raid held: x1.5", p.Paid() && p.items[Material::Supplies] == 108 && stock == 0);
    stock = 2 * kH;
    p = RaidHeld(&stock, Trade::Rice, 0.25f);
    Check("raid held: with Plunder", p.items[Material::Supplies] == 135);
    Check("raid held: null", !RaidHeld(nullptr, Trade::Rice, 0.0f).Paid());
}

void TestFallCache() {
    using tsv::territory::Kind;
    Verdicts none;
    Check("cache: fort 0 is 20", FallCache(Kind::Camp, 0, none, 0.0f)[Material::Supplies] == 20);
    Check("cache: fort 3 is 80", FallCache(Kind::Camp, 3, none, 0.0f)[Material::Supplies] == 80);
    Check("cache: fort clamped", FallCache(Kind::Camp, 9, none, 0.0f)[Material::Supplies] == 80 &&
                                     FallCache(Kind::Camp, -2, none, 0.0f)[Material::Supplies] == 20);
    Check("cache: Food too, by the same verdicts", FallFood(Kind::Camp, 0, none, 0.0f) == 6 && FallFood(Kind::Camp, 3, none, 0.0f) == 24 &&
                                                       FallFood(Kind::Village, 1, none, 0.0f) == 0);
    Check("cache: fortress pays", FallCache(Kind::Fortress, 1, none, 0.0f)[Material::Supplies] == 40);
    Check("cache: village pays none", FallCache(Kind::Village, 1, none, 0.0f).Empty());
    Check("cache: other pays none", FallCache(Kind::Other, 1, none, 0.0f).Empty());
    Verdicts unseen;
    unseen.unseen = true;
    Check("cache: Unseen x2", FallCache(Kind::Camp, 1, unseen, 0.0f)[Material::Supplies] == 80);
    Verdicts all;
    all.unseen = all.swift = all.unbroken = true;
    Check("cache: Swift and Unbroken x1 by default", FallCache(Kind::Camp, 1, all, 0.0f)[Material::Supplies] == 80);
    Tuning t;
    t.swiftPermille = 1500;
    Verdicts swift;
    swift.swift = true;
    Check("cache: Swift tunable", FallCache(Kind::Camp, 1, swift, 0.0f, t)[Material::Supplies] == 60);
    Check("cache: Plunder", FallCache(Kind::Camp, 1, unseen, 0.25f)[Material::Supplies] == 100);
    Check("cache: only Supplies", FallCache(Kind::Camp, 1, all, 0.0f)[Material::Steel] == 0);
}

void TestText() {
    const uint64_t stock = Accrue(0, 2 * kH, Phase::Freed, 0).stockMs;
    std::string line = WaitingLine("Azamo", Trade::Rice, Phase::Freed, Waiting(stock, Trade::Rice, 0.0f), false);
    Check("text: waiting line", line == "Azamo (rice): 36 Supplies waiting (Freed x0.5)");
    line = WaitingLine("Komatsu", Trade::Forge, Phase::Restored, Waiting(3 * kH, Trade::Forge, 0.0f), true);
    Check("text: full, two materials", line == "Komatsu (forge): 90 Supplies, 9 Ore, 9 Steel waiting (Restored x1, full)");
    line = WaitingLine("Komatsu", Trade::Forge, Phase::UnderThreat, Cost{}, false);
    Check("text: nothing", line == "Komatsu (forge): nothing waiting (Under threat x0)");
    std::printf("  %s\n", line.c_str());
}

void TestDeterminism() {
    // The same inputs give the same stock and items, run after run.
    const auto run = [] {
        uint64_t stock = 0;
        uint64_t sum = 0;
        for (uint64_t id = 1; id <= 14; ++id) {
            const Trade t = TradeOf(id * 0x1234567ull, static_cast<Region>(id % 3));
            stock = Accrue(stock, id * 777777ull, static_cast<Phase>(5 + id % 3), static_cast<int>(id % 4)).stockMs;
            const Cost c = Waiting(stock, t, 0.1f * static_cast<float>(id % 3));
            for (int m = 0; m < tsv::gear::kMaterials; ++m) sum = sum * 31 + static_cast<uint64_t>(c.n[m]);
            sum = sum * 31 + static_cast<uint64_t>(t);
        }
        return sum ^ stock;
    };
    const uint64_t a = run();
    Check("determinism: same run twice", a == run());
}

// --- In play (EconomyPlay.h) ------------------------------------------------------------------------------

namespace tt = tsv::territory;
namespace vil = tsv::villages;
const tsv::kilevel::Config kKi{};
constexpr float kSouth = -400000.0f, kMiddle = 0.0f;  // cm: Izuhara, Toyotama

tt::Place At(uint64_t id, tt::Kind k, float yCm, float xCm = 1000.0f) {
    tt::Place p;
    p.id = id;
    p.name = (k == tt::Kind::Village ? "village Town 0x" : "camp Farmstead 0x") + std::to_string(id);
    p.kind = k;
    p.x = xCm;
    p.y = yCm;
    return p;
}
uint64_t StockOf(const tt::Book& b, uint64_t id) {
    tt::Place p;
    return b.Get(id, &p) ? p.stockMs : ~0ull;
}
const Lot* LotOf(const std::vector<Lot>& lots, uint64_t id) {
    for (const Lot& l : lots) {
        if (l.id == id) return &l;
    }
    return nullptr;
}

void TestSwitch() {
    Check("switch: no file, off", !ParseSwitch("", false).on);
    Check("switch: an empty file, on", ParseSwitch("", true).on);
    Check("switch: on", ParseSwitch("on\n", true).on);
    Check("switch: off", !ParseSwitch("Off # for now\r\n", true).on);
    Check("switch: the probe's word is not ours", ParseSwitch("on probe\n", true).on && ParseSwitch("probe\n", true).on);
    Check("switch: morale is on with it", ParseSwitch("on\n", true).morale && !ParseSwitch("on no_morale\n", true).morale);
    Check("switch: a comment's word does nothing", ParseSwitch("on # off\n", true).on);
}

void TestPlayClock() {
    PlayClock c;
    c.Image(1000);
    for (int i = 1; i <= 100; ++i) c.Image(1000 + i * 10);
    Check("clock: a second of play", c.playedMs == 1000 && c.Take(1000) == 1000 && c.Take(1) == 0);
    // Paused for an hour (a menu, a cutscene): nothing.
    c.Pause();
    c.Image(3602000);
    c.Image(3602010);
    Check("clock: a pause adds nothing", c.waitingMs == 10);
    // A hitch counts as one image's most.
    c.Image(3602010 + 60000);
    Check("clock: a hitch is held", c.waitingMs == 10 + PlayClock::kMostImageMs);
    // A load drops what the old book was owed, and the time it took.
    c.Load();
    c.Image(9000000);
    Check("clock: a load does not jump", c.waitingMs == 0 && c.Take(1) == 0);
    c.Image(8000000);  // a clock gone back
    Check("clock: back in time adds nothing", c.waitingMs == 0);
}

void TestBookStep() {
    tt::Book b;
    b.Know(At(1, tt::Kind::Village, kSouth));
    b.Know(At(2, tt::Kind::Village, kMiddle));
    b.Know(At(3, tt::Kind::Fortress, kSouth));
    b.Know(At(4, tt::Kind::Camp, kSouth));
    tt::Place far = At(5, tt::Kind::Village, 0.0f, 0.0f);  // the origin: not placed yet
    b.Know(far);
    const vil::Table none;
    for (const uint64_t id : {1, 2, 4, 5}) b.Move(id, tt::State::Freed, "x", 1);
    std::vector<Lot> lots = AccrueBook(b, none, kKi, kH);
    Check("step: the placed freed villages", lots.size() == 2 && LotOf(lots, 1) && LotOf(lots, 2));
    Check("step: Freed makes half", StockOf(b, 1) == kH / 2 && StockOf(b, 2) == kH / 2);
    Check("step: a camp makes nothing", StockOf(b, 4) == 0);
    Check("step: a place not shown yet waits", StockOf(b, 5) == 0);
    Check("step: the hash's trade of its region", RowOf(LotOf(lots, 1)->plan.trade).region == Region::Izuhara &&
                                                      RowOf(LotOf(lots, 2)->plan.trade).region == Region::Toyotama);
    Check("step: its name without the id", LotOf(lots, 1)->name == "Town");
    // The region's fortress: +25% there only; under a raid it does not count.
    b.Move(3, tt::State::Freed, "x", 2);
    lots = AccrueBook(b, none, kKi, 1000);
    Check("step: the fortress helps its region", LotOf(lots, 1)->addedMs == 625 && LotOf(lots, 2)->addedMs == 500);
    b.Move(3, tt::State::Raided, "x", 3);
    lots = AccrueBook(b, none, kKi, 1000);
    Check("step: not while it is raided", LotOf(lots, 1)->addedMs == 500);
    // Under threat: shown, paused.
    b.Move(1, tt::State::Raided, "raid", 4);
    const uint64_t held = StockOf(b, 1);
    lots = AccrueBook(b, none, kKi, kH);
    Check("step: a raid pauses it", LotOf(lots, 1) && StockOf(b, 1) == held);
    // 0 ms only reads.
    lots = AccrueBook(b, none, kKi, 0);
    Check("step: nothing in no time", LotOf(lots, 2)->addedMs == 0);
    // The table: the name, a trade, a region of its own (the fortress of that region helps it).
    b.Move(3, tt::State::Freed, "raid beaten", 5);
    const vil::Table t = vil::Parse("2 Komatsu izuhara mint 1h on\n");
    b.SetStock(2, 0);
    lots = AccrueBook(b, t, kKi, 1000);
    Check("step: villages.txt's word", LotOf(lots, 2)->name == "Komatsu" && LotOf(lots, 2)->plan.trade == Trade::Mint &&
                                           LotOf(lots, 2)->addedMs == 625);
    lots = AccrueBook(b, t, kKi, 10 * kH);
    Check("step: and its cap", LotOf(lots, 2)->full && StockOf(b, 2) == kH * 625 / 1000);
    std::printf("  %s\n", SummaryLine(lots, 0.0f).c_str());
    Check("step: the summary names both", SummaryLine(lots, 0.0f).rfind("2 village(s): ", 0) == 0 &&
                                              SummaryLine(lots, 0.0f).find("Komatsu (mint)") != std::string::npos);
}

void TestOffMidway() {
    tt::Book b;
    b.Know(At(2, tt::Kind::Village, kMiddle));
    b.Move(2, tt::State::Freed, "x", 1);
    const vil::Table on = vil::Parse("2 Komatsu mine on\n"), off = vil::Parse("2 Komatsu mine off\n");
    AccrueBook(b, on, kKi, 2 * kH);
    const uint64_t made = StockOf(b, 2);
    std::vector<Lot> lots = AccrueBook(b, off, kKi, kH);
    Check("off midway: the stock is kept, not grown", made == kH && StockOf(b, 2) == made && LotOf(lots, 2)->addedMs == 0);
    const CollectView v = ViewOf(lots, true, 1000.0f, kMiddle, 0.0f);
    Check("off midway: Collect says so", v.shown && v.refused && v.line == "Komatsu: trades nothing now");
    lots = AccrueBook(b, on, kKi, kH);
    Check("off midway: on again it goes on", StockOf(b, 2) == made + kH / 2);
    Check("off midway: the summary", SummaryLine(AccrueBook(b, off, kKi, 0), 0.0f).find("is off in villages.txt") !=
                                         std::string::npos);
}

// The race the locked step is for: a retake lands while the menu's Collect runs. Whichever comes first,
// the stock is either paid or the Mongols', never both and never lost to neither.
void TestRetakeDuringCollect() {
    int paidRuns = 0, lostRuns = 0, wrong = 0;
    for (int i = 0; i < 400; ++i) {
        tt::Book b;
        b.Know(At(1, tt::Kind::Village, kSouth));
        b.Move(1, tt::State::Freed, "x", 1);
        b.SetStock(1, kH);
        uint64_t lost = 0;
        b.Listen([&](const tt::Change& c) {
            if (c.to != tt::State::Lost) return;
            b.TakeStock(c.id, [&](const tt::Place&, uint64_t* s) { lost = Retake(s); });
        });
        Payout paid[2];
        std::atomic<bool> go{false};
        std::thread raid([&] {
            while (!go.load()) std::this_thread::yield();
            b.Move(1, tt::State::Raided, "raid", 2);
            b.Move(1, tt::State::Lost, "raid lost", 3);
        });
        go = true;
        // A little later each run, so both orders come up.
        for (volatile int spin = 0; spin < i * 50;) spin = spin + 1;
        for (Payout& p : paid) {
            b.TakeStock(1, [&](const tt::Place& q, uint64_t* s) {
                p = Collect(s, tt::PhaseOf(q), Trade::Rice, 0.0f, 0.0f);
            });
        }
        raid.join();
        const uint64_t taken = (paid[0].Paid() ? paid[0].takenMs : 0) + (paid[1].Paid() ? paid[1].takenMs : 0);
        wrong += taken + lost + StockOf(b, 1) != kH || (taken && lost) || StockOf(b, 1) != 0;
        paidRuns += taken != 0;
        lostRuns += lost != 0;
    }
    std::printf("  retake during collect: %d paid first, %d lost first\n", paidRuns, lostRuns);
    Check("race: the stock is paid once or lost once", wrong == 0 && paidRuns + lostRuns == 400);
    // The two orders, for certain.
    tt::Book b;
    b.Know(At(1, tt::Kind::Village, kSouth));
    b.Move(1, tt::State::Freed, "x", 1);
    b.SetStock(1, kH);
    b.Move(1, tt::State::Raided, "raid", 2);
    b.Move(1, tt::State::Lost, "raid lost", 3);
    Payout p;
    b.TakeStock(1, [&](const tt::Place& q, uint64_t* s) { p = Collect(s, tt::PhaseOf(q), Trade::Rice, 0.0f, 0.0f); });
    Check("race: a lost village pays nothing", !p.Paid() && StockOf(b, 1) == kH);
    // A payment that failed after the village was lost does not hand its stock to the Mongols' next loss.
    bool back = true;
    b.TakeStock(1, [&](const tt::Place& q, uint64_t* s) { back = GiveBack(q, s, 5000); });
    Check("give back: not to a lost village", !back && StockOf(b, 1) == kH);
    b.Move(1, tt::State::Freed, "x", 4);
    b.TakeStock(1, [&](const tt::Place& q, uint64_t* s) { back = GiveBack(q, s, 5000); });
    Check("give back: to a village that is yours", back && StockOf(b, 1) == kH + 5000);
}

// A load as TerritoryGame.cpp makes it: every place back to occupied, then the slot's text.
void LoadSlot(tt::Book& b, const std::string& text) {
    b.Load(tsv::liberation::ResetText(b.Snapshot()));
    b.Load(text);
}

void TestSaves() {
    tt::Book b;
    b.Know(At(1, tt::Kind::Village, kSouth));
    b.Know(At(2, tt::Kind::Village, kMiddle));
    b.Move(1, tt::State::Freed, "x", 1);
    AccrueBook(b, {}, kKi, 2 * kH);
    const std::string a = b.Save();  // manual_0001: village 1, an hour in stock
    LoadSlot(b, "territory 3\n2 freed 1 0 5 0 2 0 7200000 0 0\n");  // manual_0002: village 2, Restored, two hours
    std::vector<Lot> lots = AccrueBook(b, {}, kKi, 0);
    Check("two saves: the second has its own village and stock", lots.size() == 1 && LotOf(lots, 2) &&
                                                                     StockOf(b, 2) == 2 * kH && StockOf(b, 1) == 0);
    AccrueBook(b, {}, kKi, kH);
    Check("two saves: and grows on its own", StockOf(b, 2) == 3 * kH);
    LoadSlot(b, a);
    lots = AccrueBook(b, {}, kKi, 0);
    Check("two saves: the first is as it was left", lots.size() == 1 && StockOf(b, 1) == kH && StockOf(b, 2) == 0);
    // A book from before the stock (version 2, version 1): it starts empty and fills.
    LoadSlot(b, "territory 2\n1 freed 1 0 5 0 3 0\n");
    Check("old book: no stock", StockOf(b, 1) == 0);
    AccrueBook(b, {}, kKi, kH);
    Check("old book: Thriving fills it", StockOf(b, 1) == kH + kH / 2);
    LoadSlot(b, "1 freed 1 0 5\n");
    AccrueBook(b, {}, kKi, kH);
    Check("oldest book: so does Freed", StockOf(b, 1) == kH / 2);
}

void TestPaidMemory() {
    using V = std::vector<uint64_t>;
    PaidMemory m;
    m.Loaded("auto");
    Check("paid: nothing yet", m.AlreadyPaid("auto", 0).empty());
    // Collected, then a death before the next save: the save's stock was paid.
    m.Paid(7, 0);
    Check("paid: a save from before the payment", m.AlreadyPaid("auto", 0) == V{7});
    Check("paid: not when the ledger went back too", m.AlreadyPaid("auto", 1).empty());
    Check("paid: not another playthrough's save", m.AlreadyPaid("manual_0002", 0).empty());
    m.Loaded("auto");
    Check("paid: and at a second death", m.AlreadyPaid("auto", 0) == V{7});
    // Written since: its book has the payment.
    m.Writing("auto");
    Check("paid: a save written since is right as it is", m.AlreadyPaid("auto", 0).empty());
    // A manual save made in the same game before a payment holds the paid stock as well.
    m.Writing("manual_0001");
    m.Paid(8, 0);
    m.Writing("auto");
    Check("paid: a manual save of the same game, older", m.AlreadyPaid("manual_0001", 0) == V{8} &&
                                                             m.AlreadyPaid("auto", 0).empty());
    // A new game writes over the autosave.
    m.Paid(9, 0);
    m.Loaded("");
    m.Writing("auto");
    Check("paid: a new game's autosave is its own", m.AlreadyPaid("auto", 0).empty());
}

void TestRaidPays() {
    // The raids' own director: only a raid beaten pays (Raids.h's words for its moves).
    const auto run = [](tsv::raids::News news, int made, bool load) {
        tt::Book b;
        b.Know(At(1, tt::Kind::Village, kSouth));
        b.Move(1, tt::State::Freed, "x", 1);
        b.Move(1, tt::State::Raided, "raid", 2);
        int pays = 0, moves = 0;
        b.Listen([&](const tt::Change& c) {
            ++moves;
            pays += RaidPays(c);
        });
        tsv::raids::Settings s;
        s.on = true;
        tsv::raids::Input in;
        in.playMs = 1000;
        tsv::raids::Director d;
        if (load) {
            d.Reset(b, 1000, s);
        } else {
            d.phase = tsv::raids::Phase::Fight;
            d.id = 1;
            d.made = made;
            d.Hear(b, news, 0, in, s);
        }
        return moves == 1 ? pays : -1;
    };
    Check("raid: beaten pays", run(tsv::raids::News::Held, 5, false) == 1);
    Check("raid: fizzled does not", run(tsv::raids::News::Held, 0, false) == 0);
    Check("raid: no place to fight does not", run(tsv::raids::News::NoPlace, 0, false) == 0);
    Check("raid: lost does not", run(tsv::raids::News::Lost, 5, false) == 0);
    Check("raid: cut short by a load does not", run(tsv::raids::News::Held, 5, true) == 0);
    tsv::liberation::Verdict v;
    v.unseen = true;
    Check("verdicts: only a judged fall's", !VerdictsOf(v).unseen);
    v.judged = true;
    Check("verdicts: unseen", VerdictsOf(v).unseen && !VerdictsOf(v).swift && !VerdictsOf(v).unbroken);
    Cost c;
    c[Material::Supplies] = 34;
    tsv::forge::Purse before, after;
    before.have[static_cast<int>(Material::Supplies)] = 120;
    after.have[static_cast<int>(Material::Supplies)] = 154;
    Check("paid text", PaidText(c, before, after) == "Supplies 120 -> 154" && PaidText(Cost{}, before, after) == "nothing");
}

void TestCollectView() {
    Lot azamo;
    azamo.id = 1;
    azamo.name = "Azamo";
    azamo.y = 0.0f;
    azamo.stockMs = kH;
    Lot far = azamo;
    far.id = 2;
    far.name = "Komatsu";
    far.plan.trade = Trade::Forge;
    far.y = 120000.0f;  // 1.2 km north
    far.stockMs = 2 * kH;
    std::vector<Lot> lots = {azamo, far};
    Check("view: no village, no row", !ViewOf({}, true, 0, 0, 0.0f).shown);
    CollectView v = ViewOf(lots, true, 0.0f, 0.0f, 0.0f);
    Check("view: here", v.id == 1 && !v.refused && v.line == "Azamo: 36 Supplies, 12 Food waiting" && v.food == 12 && v.here);
    v = ViewOf({far}, true, 0.0f, 0.0f, 0.0f);
    Check("view: ride to it", v.refused && v.line == "Ride to Komatsu, 1.2 km north: 72 items, 4 Food" && !v.here);
    Lot forge = far;
    forge.name = "Komatsu Forge";
    forge.x = 1000000.0f;
    forge.y = 1000000.0f;
    v = ViewOf({forge}, true, 0.0f, 0.0f, 0.0f);
    Check("view: too long a line drops how far, keeps the way",
          v.line == "Ride to Komatsu Forge, north-east: 72 items, 4 Food");
    Check("view: the press says why", RefusalText(v.refused) == "Not yet: ride to the village.");
    v = ViewOf(lots, true, 0.0f, 110000.0f, 0.0f);
    Check("view: the nearest", v.id == 2 && !v.refused);
    v = ViewOf(lots, false, 0.0f, 0.0f, 0.0f);
    Check("view: where you are not known: the fullest", v.id == 2 && v.refused && v.line.rfind("Ride to Komatsu: ", 0) == 0);
    azamo.phase = Phase::UnderThreat;
    v = ViewOf({azamo}, true, 0.0f, 0.0f, 0.0f);
    Check("view: under threat", v.refused && v.line == "Defend Azamo first: 36 Supplies, 12 Food");
    azamo.phase = Phase::Freed;
    azamo.stockMs = 0;
    v = ViewOf({azamo}, true, 0.0f, 0.0f, 0.0f);
    Check("view: nothing yet", v.refused && v.line == "Azamo: nothing waiting");
    azamo.stockMs = kH;
    azamo.full = true;
    Check("view: full", ViewOf({azamo}, true, 0.0f, 0.0f, 0.0f).line == "Azamo: 36 Supplies, 12 Food waiting, full");
    azamo.plan.on = false;
    v = ViewOf({azamo, far}, true, 0.0f, 0.0f, 0.0f);
    Check("view: one that trades nothing gives way", v.id == 2);
    // What the page says is waiting is what Collect pays, Plunder included.
    v = ViewOf({far}, true, 0.0f, 120000.0f, 0.25f);
    uint64_t s = far.stockMs;
    const Payout p = Collect(&s, far.phase, far.plan, 0.25f, 0.0f);
    bool same = p.Paid();
    for (int m = 0; m < tsv::gear::kMaterials; ++m) same = same && p.items.n[m] == v.waiting.n[m];
    Check("view: what it shows is what is paid", same && p.food == v.food && p.food == 5);
    // Too long for the page's width: counted.
    far.stockMs = 9 * kH / 2;
    far.full = true;
    v = ViewOf({far}, true, 0.0f, 120000.0f, 0.0f);
    Check("view: here, counted when it is long", v.line == "Komatsu: 161 items, 9 Food waiting, full");
}

}  // namespace

int main() {
    TestSwitch();
    TestPlayClock();
    TestBookStep();
    TestOffMidway();
    TestRetakeDuringCollect();
    TestSaves();
    TestPaidMemory();
    TestRaidPays();
    TestCollectView();
    TestTrades();
    TestRates();
    TestAccrue();
    TestItems();
    TestCollect();
    TestRetakeAndRaid();
    TestFallCache();
    TestText();
    TestDeterminism();
    std::printf("economy_selftest: %d checks, %d failures\n", g_checks, g_failures);
    return g_failures == 0 ? 0 : 1;
}
