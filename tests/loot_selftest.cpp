// Offline checks for the loot table v1 (src/game/Loot.h, docs/EQUIPMENT-LOOT.md 5; equip-loot):
// the drop chance with the fortress level, the kind weights per class, the rarity bonus, a kept
// weapon's type (the enemy's own, else his class's), the charms, every roll valid and in its
// perk's range, and the kept item made by a first take.
//
//   build\bin\loot_selftest.exe

#include <cmath>
#include <cstdio>
#include <string>

#include "game/Loot.h"

namespace gr = tsv::gear;
namespace hk = tsv::hitskill;
namespace lt = tsv::loot;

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

void TestChance() {
    Check("chance: the class's at fortress level 0", lt::Chance(hk::Kind::Normal, 0) == gr::DropChance(hk::Kind::Normal));
    Check("chance: +5% a level", std::fabs(lt::Chance(hk::Kind::Normal, 3) - (gr::DropChance(hk::Kind::Normal) + 0.15f)) < 1e-6f);
    Check("chance: the level kept in 0..3", lt::Chance(hk::Kind::Normal, 9) == lt::Chance(hk::Kind::Normal, 3) &&
                                                lt::Chance(hk::Kind::Normal, -2) == lt::Chance(hk::Kind::Normal, 0));
    Check("chance: never over 1", lt::Chance(hk::Kind::Boss, 3) == 1.0f);
    Check("bonus: Oni one, level 2 one more", lt::Bonus(hk::Kind::Normal, 1) == 0 && lt::Bonus(hk::Kind::Normal, 2) == 1 &&
                                                  lt::Bonus(hk::Kind::Oni, 0) == 1 && lt::Bonus(hk::Kind::Boss, 3) == 2);
}

void TestPick() {
    float w[gr::kKinds] = {0, 0, 1, 0, 3, 0};
    Check("pick: by weight", lt::PickKind(0.0f, w) == gr::Kind::Katana && lt::PickKind(0.2f, w) == gr::Kind::Katana &&
                                 lt::PickKind(0.3f, w) == gr::Kind::Taken && lt::PickKind(0.999f, w) == gr::Kind::Taken);
    Check("pick: the top end", lt::PickKind(1.0f, w) == gr::Kind::Taken);
    float zero[gr::kKinds] = {};
    Check("pick: no weights: a katana", lt::PickKind(0.5f, zero) == gr::Kind::Katana);
}

void TestRolls() {
    const hk::Kind classes[] = {hk::Kind::Normal, hk::Kind::Brute, hk::Kind::Elite, hk::Kind::Oni, hk::Kind::Boss};
    for (const hk::Kind k : classes) {
        gr::Rng rng(777u + static_cast<uint32_t>(k));
        const int n = 30000;
        int drops = 0, kinds[gr::kKinds] = {}, rarity[gr::kRarities] = {};
        bool valid = true, inRange = true, fresh = true, typed = true, named = true;
        for (int i = 0; i < n; ++i) {
            const gr::Item item = lt::RollLoot(rng, k, static_cast<uint32_t>(i + 1));
            if (!item.Valid()) continue;
            ++drops;
            ++kinds[static_cast<int>(item.kind)];
            ++rarity[static_cast<int>(item.rarity)];
            valid = valid && gr::PerkFits(item.kind, item.stat) && item.level >= gr::kLeastLevel &&
                    item.level <= gr::kMostLevel;
            const gr::Range r = gr::PerkRange(item.stat, item.rarity);
            inRange = inRange && item.value >= r.low - 1e-6f && item.value <= r.high + 1e-6f;
            fresh = fresh && item.fresh && gr::SourceOfItem(item) == gr::Source::Dropped;
            if (item.kind == gr::Kind::Taken) {
                typed = typed && tsv::foreignweapon::Takeable(item.type) && gr::SlotOfItem(item) == gr::Slot::Back &&
                        item.name == lt::TakenName(item.type);
            }
            if (item.kind == gr::Kind::Charm) named = named && item.name == lt::CharmName(item.stat);
        }
        const float rate = static_cast<float>(drops) / static_cast<float>(n);
        Check("rolls: the drop rate is the chance", std::fabs(rate - lt::Chance(k, 0)) < 0.02f);
        Check("rolls: every item valid, a perk its kind may have", valid);
        Check("rolls: every perk in its range", inRange);
        Check("rolls: new and dropped", fresh);
        Check("rolls: a kept weapon has a type the weapon system takes", typed);
        Check("rolls: a charm named by its perk", named);
        float w[gr::kKinds];
        lt::KindWeights(k, w);
        float sum = 0.0f;
        for (const float x : w) sum += x;
        bool spread = true;
        for (int i = 0; i < gr::kKinds; ++i) {
            if (i == static_cast<int>(gr::Kind::Armour)) continue;  // armour's rarity may step down
            const float want = w[i] / sum;
            const float got = static_cast<float>(kinds[i]) / static_cast<float>(drops);
            spread = spread && std::fabs(got - want) < 0.03f;
        }
        Check("rolls: the kinds follow the class's weights", spread);
        if (k == hk::Kind::Oni || k == hk::Kind::Boss) {
            Check("rolls: an Oni or a boss drops no Common", rarity[0] == 0);
        }
    }
    // A strong fortress: one tier better, more drops.
    gr::Rng rng(99u);
    int common = 0, drops = 0;
    for (int i = 0; i < 20000; ++i) {
        const gr::Item item = lt::RollLoot(rng, hk::Kind::Normal, 1, gr::kFromMongol, 0, 2);
        if (!item.Valid()) continue;
        ++drops;
        common += item.rarity == gr::Rarity::Common && item.kind != gr::Kind::Armour ? 1 : 0;
    }
    Check("rolls: fortress level 2: no Common (but armour by its look)", common == 0);
    Check("rolls: fortress level 2: more drops", std::fabs(static_cast<float>(drops) / 20000.0f - 0.25f) < 0.02f);
}

void TestTakenType() {
    gr::Rng rng(5u);
    bool own = true;
    for (int i = 0; i < 200; ++i) own = own && lt::TakenTypeFor(rng, hk::Kind::Normal, 16) == 16;
    Check("type: the enemy's own when the weapon system takes it", own);
    bool brute = true;
    for (int i = 0; i < 300; ++i) {
        const int32_t t = lt::TakenTypeFor(rng, hk::Kind::Brute, 999);
        brute = brute && (t == 33 || t == 50 || t == 18);
    }
    Check("type: not known: a brute's mace, heavy axe or tall shield", brute);
    bool every = true;
    for (const hk::Kind k : {hk::Kind::Normal, hk::Kind::Brute, hk::Kind::Elite, hk::Kind::Oni, hk::Kind::Boss}) {
        for (int i = 0; i < 3; ++i) every = every && tsv::foreignweapon::Takeable(lt::ClassWeapons(k)[i]);
    }
    Check("type: every class's weapons are in ForeignWeapon.h's table", every);
    Check("type: the name", lt::TakenName(15) == "enemy's spear" && lt::TakenName(33) == "enemy's mace");
}

void TestKept() {
    const gr::Item k = lt::KeptFromTake(17, 42);
    Check("kept: a Common kept round shield, new, taken", k.id == 42 && k.kind == gr::Kind::Taken && k.type == 17 &&
                                                              k.rarity == gr::Rarity::Common && k.fresh &&
                                                              gr::SourceOfItem(k) == gr::Source::Taken &&
                                                              k.name == "enemy's round shield");
    Check("kept: its perk the low end of its range", k.stat == gr::Stat::TakenHit &&
                                                         k.value == gr::PerkRange(gr::Stat::TakenHit, gr::Rarity::Common).low);
    gr::Inventory inv;
    Check("kept: once per type", !gr::HasTaken(inv, 17) && gr::Stash(inv, k) && gr::HasTaken(inv, 17));
    // And it survives the save.
    gr::Inventory back;
    std::string error;
    Check("kept: the save round trip", gr::FromJson(gr::ToJson(inv), &back, &error) && back.satchel.size() == 1 &&
                                           back.satchel[0].type == 17 && back.satchel[0].fresh &&
                                           back.satchel[0].name == "enemy's round shield");
}

// Equipment v2 (perks.txt; docs/MACRO-LOOP.md 4.2 and 4.4): a drop's perks by rarity, none added
// with perks off, and the held place's fortress level by distance.
void TestPerksAndFort() {
    gr::Rng rng(5150u);
    bool counts = true, offOne = true, primary = true;
    int byRarity[gr::kRarities] = {}, perksByRarity[gr::kRarities] = {};
    for (int i = 0; i < 20000; ++i) {
        const gr::Item item = lt::RollLoot(rng, hk::Kind::Boss, 1, gr::kFromAll, 0, 1, true);
        if (!item.Valid()) continue;
        gr::Item bare = item;
        bare.extras = 0;
        gr::Stat pool[gr::kStats];
        const int most = 1 + gr::SecondaryPool(bare, pool);
        const int want = gr::PerksFor(item.rarity) < most ? gr::PerksFor(item.rarity) : most;
        counts = counts && gr::PerkCount(item) == want;
        primary = primary && gr::V1Stat(item.stat);
        ++byRarity[static_cast<int>(item.rarity)];
        perksByRarity[static_cast<int>(item.rarity)] += gr::PerkCount(item);
    }
    Check("v2 loot: 1/1/2/2/3 perks by rarity (fewer only where the kind has no more)", counts);
    Check("v2 loot: the first perk an older build reads", primary);
    Check("v2 loot: a legendary averages over two perks",
          byRarity[4] > 0 && static_cast<float>(perksByRarity[4]) / static_cast<float>(byRarity[4]) > 2.0f);
    gr::Rng off(5150u);
    for (int i = 0; i < 5000; ++i) {
        const gr::Item item = lt::RollLoot(off, hk::Kind::Boss, 1, gr::kFromAll, 0, 1, false);
        if (item.Valid()) offOne = offOne && gr::PerkCount(item) == 1;
    }
    Check("v2 loot: perks off: one perk a drop", offOne);
    // The fortress level where he died.
    const lt::HeldPlace held[3] = {{0.0f, 0.0f, 2}, {20000.0f, 0.0f, 3}, {9000.0f, 0.0f, 9}};
    int which = -2;
    Check("v2 fort: the nearest held place within 150 m", lt::FortAt(held, 3, 1000.0f, 0.0f, lt::kFortRadiusCm, &which) == 2 &&
                                                              which == 0);
    Check("v2 fort: its level kept in 0..3", lt::FortAt(held, 3, 9500.0f, 0.0f) == 3);
    Check("v2 fort: none near: 0", lt::FortAt(held, 3, 0.0f, 50000.0f, lt::kFortRadiusCm, &which) == 0 && which == -1);
    Check("v2 fort: no places: 0", lt::FortAt(nullptr, 0, 0.0f, 0.0f) == 0);
}

}  // namespace

int main() {
    TestChance();
    TestPick();
    TestRolls();
    TestTakenType();
    TestKept();
    TestPerksAndFort();
    std::printf("loot_selftest: %d checks, %d failures\n", g_checks, g_failures);
    return g_failures == 0 ? 0 : 1;
}
