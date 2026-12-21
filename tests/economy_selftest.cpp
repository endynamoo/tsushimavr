// Offline checks for the economy (src/game/Economy.h, docs/MACRO-LOOP.md 5): the trades and their
// regions, production by phase and the fortress bonus, the cap, zero and huge elapsed times, the
// items a stock is worth, Collect and its refusals, the retake, a held raid, the fall cache by
// verdict, Plunder, the War page line, and that all of it is deterministic.
//   build\bin\economy_selftest.exe

#include <cstdio>
#include <cstring>
#include <limits>
#include <set>
#include <string>

#include "game/Economy.h"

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

}  // namespace

int main() {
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
