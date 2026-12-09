// Offline checks for Legends gear in single player (src/game/Gear.h, docs/LEGENDS-GEAR.md):
// gear.txt, the drop rolls and their rarity spread, the perk ranges, the save's round trip and
// a broken save's recovery, the slot swap that gives back the old item, the satchel's six, the
// refusal of a gadget Jin has not unlocked, the pouch's count clamp and the katana's
// multiplier of the hits-to-kill floor.
//
//   build\bin\gear_selftest.exe

#include <cmath>
#include <cstdio>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <string>

#include "game/Gear.h"
#include "game/GearLook.h"

using namespace tsv::gear;
namespace hk = tsv::hitskill;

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

Item Make(uint32_t id, Kind kind, Rarity rarity, Stat stat, float value) {
    Item item;
    item.id = id;
    item.kind = kind;
    item.rarity = rarity;
    item.stat = stat;
    item.value = value;
    item.level = 30;
    item.augment = kind == Kind::Katana ? "MeleeStone" : kind == Kind::KunaiPouch ? "Kunai" : "SmokeBomb";
    return item;
}

void TestSwitch() {
    Check("switch: on with no file", Parse("", false).on && !Parse("", false).probe);
    Check("switch: an empty file is on", Parse("", true).on);
    Check("switch: off", !Parse("off\n", true).on);
    Check("switch: probe keeps it on", Parse("probe\n", true).on && Parse("probe\n", true).probe);
    Check("switch: words in any case", Parse("On Probe", true).probe && Parse("OFF", true).on == false);
    Check("switch: armour_probe", Parse("armour_probe\n", true).armourProbe && !Parse("probe", true).armourProbe);
    Check("switch: armor_probe, with off", Parse("off armor_probe", true).armourProbe && !Parse("off armor_probe", true).on);
}

void TestRolls() {
    // Each class's drop rate over many rolls is near its chance; rarity follows the table.
    const hk::Kind classes[] = {hk::Kind::Normal, hk::Kind::Brute, hk::Kind::Oni, hk::Kind::Boss};
    for (const hk::Kind k : classes) {
        Rng rng(1234u + static_cast<uint32_t>(k));
        int drops = 0;
        const int n = 20000;
        int rarity[kRarities] = {};
        int kinds[kKinds] = {};
        bool inRange = true, levelOk = true, perkOk = true;
        for (int i = 0; i < n; ++i) {
            const Item item = RollDrop(rng, k, static_cast<uint32_t>(i + 1));
            if (!item.Valid()) continue;
            ++drops;
            ++rarity[static_cast<int>(item.rarity)];
            ++kinds[static_cast<int>(item.kind)];
            const Range r = PerkRange(item.stat, item.rarity);
            inRange = inRange && item.value >= r.low - 1e-6f && item.value <= r.high + 1e-6f;
            levelOk = levelOk && item.level >= kLeastLevel && item.level <= kMostLevel;
            perkOk = perkOk && PerkFits(item.kind, item.stat) && !item.augment.empty();
        }
        const float rate = static_cast<float>(drops) / static_cast<float>(n);
        Check("rolls: the drop rate is the class's chance", std::fabs(rate - DropChance(k)) < 0.02f);
        Check("rolls: every perk in its rarity's range", inRange);
        Check("rolls: levels 1 to 120", levelOk);
        Check("rolls: a perk its kind may have, and an augment kind", perkOk);
        if (drops > 0) {
            for (int i = 0; i < kKinds; ++i) {
                Check("rolls: every kind drops", kinds[i] > drops / 5);
            }
        }
        if (k == hk::Kind::Normal) {
            const float common = static_cast<float>(rarity[0]) / static_cast<float>(drops);
            const float uncommon = static_cast<float>(rarity[1]) / static_cast<float>(drops);
            Check("rolls: a normal enemy's drops are 60% Common", std::fabs(common - 0.60f) < 0.04f);
            Check("rolls: and 25% Uncommon", std::fabs(uncommon - 0.25f) < 0.04f);
            Check("rolls: Legendary is rare", rarity[4] < drops / 30);
        }
        if (k == hk::Kind::Oni || k == hk::Kind::Boss) {
            Check("rolls: an Oni or a boss never drops a Common", rarity[0] == 0);
            const float uncommon = static_cast<float>(rarity[1]) / static_cast<float>(drops);
            Check("rolls: one tier better (60% Uncommon)", std::fabs(uncommon - 0.60f) < 0.04f);
        }
    }
    Check("rolls: a boss always drops", DropChance(hk::Kind::Boss) == 1.0f);
    Check("rolls: normal < brute < oni", DropChance(hk::Kind::Normal) < DropChance(hk::Kind::Brute) &&
                                             DropChance(hk::Kind::Brute) < DropChance(hk::Kind::Oni));
    Check("rolls: the rarity table's ends", RollRarity(0.0f, 0) == Rarity::Common &&
                                                RollRarity(0.995f, 0) == Rarity::Legendary &&
                                                RollRarity(0.995f, 1) == Rarity::Legendary &&
                                                RollRarity(0.70f, 0) == Rarity::Uncommon);
    // Only the kinds asked for.
    Rng rng(7u);
    bool onlyPouches = true;
    for (int i = 0; i < 2000; ++i) {
        const Item item = RollDrop(rng, hk::Kind::Boss, 1, (1u << 0) | (1u << 1));
        onlyPouches = onlyPouches && item.Valid() && item.kind != Kind::Katana;
    }
    Check("rolls: a kinds mask is kept", onlyPouches);
    // A legendary katana is Masamune's Edge.
    bool masamune = false;
    Rng lucky(99u);
    for (int i = 0; i < 20000 && !masamune; ++i) {
        const Item item = RollDrop(lucky, hk::Kind::Boss, 5, 1u << 2);
        if (item.rarity == Rarity::Legendary) {
            masamune = item.augment == "MeleeCrit" && item.name == "Masamune's Edge" &&
                       item.stat == Stat::DoubleDamageChance && std::fabs(item.value - 0.20f) < 1e-6f;
        }
    }
    Check("rolls: a Legendary katana is Masamune's Edge (20% double damage)", masamune);
}

void TestPerkRanges() {
    const Stat stats[] = {Stat::MeleeDamageScale, Stat::DamageVsOniScale, Stat::DoubleDamageChance,
                          Stat::KunaiClipSize, Stat::SmokeBombClipSize};
    for (const Stat s : stats) {
        for (int r = 0; r < kRarities; ++r) {
            const Range now = PerkRange(s, static_cast<Rarity>(r));
            Check("perks: low <= high", now.low <= now.high);
            if (r > 0) {
                const Range before = PerkRange(s, static_cast<Rarity>(r - 1));
                Check("perks: a better tier is never worse", now.low >= before.low && now.high >= before.high);
            }
        }
    }
    Check("perks: melee +5..15% over the tiers", PerkRange(Stat::MeleeDamageScale, Rarity::Common).low >= 0.03f &&
                                                     PerkRange(Stat::MeleeDamageScale, Rarity::Legendary).high <= 0.15f);
    Check("perks: about +10% at Rare", PerkRange(Stat::MeleeDamageScale, Rarity::Rare).low <= 0.10f &&
                                          PerkRange(Stat::MeleeDamageScale, Rarity::Rare).high >= 0.10f);
    Check("perks: a clip is whole", ClampPerk(Stat::KunaiClipSize, Rarity::Rare, 1.6f) == 2.0f);
    Check("perks: clamped into range", ClampPerk(Stat::MeleeDamageScale, Rarity::Common, 9.0f) == 0.05f &&
                                           ClampPerk(Stat::MeleeDamageScale, Rarity::Common, NAN) == 0.03f);
    Check("perks: a katana has no clip", !PerkFits(Kind::Katana, Stat::KunaiClipSize) &&
                                             PerkFits(Kind::KunaiPouch, Stat::KunaiClipSize) &&
                                             !PerkFits(Kind::SmokePouch, Stat::KunaiClipSize));
}

void TestSave() {
    Inventory inv;
    inv.nextId = 40;
    Item k = Make(7, Kind::Katana, Rarity::Legendary, Stat::DoubleDamageChance, 0.20f);
    k.augment = "MeleeCrit";
    k.name = "Masamune's Edge";
    k.level = 60;
    Item old;
    Equip(inv, k, &old);
    Equip(inv, Make(12, Kind::KunaiPouch, Rarity::Rare, Stat::KunaiClipSize, 2.0f), &old);
    Stash(inv, Make(15, Kind::SmokePouch, Rarity::Common, Stat::SmokeBombClipSize, 1.0f));
    Stash(inv, Make(21, Kind::Katana, Rarity::Epic, Stat::MeleeDamageScale, 0.12f));
    const std::string text = ToJson(inv);
    Inventory back;
    std::string error;
    int skipped = -1;
    Check("save: reads back", FromJson(text, &back, &error, &skipped) && skipped == 0);
    Check("save: next id", back.nextId == 40);
    Check("save: the katana", back.In(Slot::Katana).id == 7 && back.In(Slot::Katana).name == "Masamune's Edge" &&
                                  back.In(Slot::Katana).augment == "MeleeCrit" &&
                                  back.In(Slot::Katana).level == 60 &&
                                  std::fabs(back.In(Slot::Katana).value - 0.20f) < 1e-4f);
    Check("save: the kunai pouch", back.In(Slot::Gadget1).id == 12 &&
                                       back.In(Slot::Gadget1).stat == Stat::KunaiClipSize &&
                                       back.In(Slot::Gadget1).value == 2.0f);
    Check("save: ghost 2 empty", !back.In(Slot::Gadget2).Valid());
    Check("save: the satchel in order", back.satchel.size() == 2 && back.satchel[0].id == 15 &&
                                            back.satchel[1].id == 21 &&
                                            back.satchel[1].rarity == Rarity::Epic);
    Check("save: the same text again", ToJson(back) == text);
    // Vanilla: an empty inventory.
    Inventory empty;
    Check("save: vanilla reads back", FromJson(ToJson(empty), &back, &error) && !back.In(Slot::Katana).Valid() &&
                                          back.satchel.empty());

    // Broken files: nothing used, the reason said.
    Check("corrupt: not JSON", !FromJson("{ \"version\": 1, ", &back, &error) && !error.empty() &&
                                   back.satchel.empty() && !back.In(Slot::Katana).Valid());
    Check("corrupt: empty", !FromJson("", &back, &error));
    Check("corrupt: binary", !FromJson(std::string("\x00\xFF\x13", 3), &back, &error));
    Check("corrupt: another version", !FromJson("{ \"version\": 2, \"items\": [] }", &back, &error));
    Check("corrupt: an array", !FromJson("[1, 2]", &back, &error));
    // Bad items inside a good file are left out, the rest kept.
    const std::string mixed =
        "{ \"version\": 1, \"next_id\": 3, \"equipped\": { \"katana\": 2, \"ghost1\": 1, \"ghost2\": 9 },"
        " \"satchel\": [ 4, 4, 5, 6, 7, 8, 10, 11 ], \"items\": ["
        " { \"id\": 1, \"kind\": \"katana\", \"rarity\": \"Rare\", \"level\": 500,"
        "   \"perks\": [ { \"stat\": \"MeleeDamageScale\", \"value\": 3.0 } ] },"
        " { \"id\": 2, \"kind\": \"katana\", \"rarity\": \"Rare\", \"level\": 50,"
        "   \"perks\": [ { \"stat\": \"MeleeDamageScale\", \"value\": 3.0 } ] },"
        " { \"id\": 2, \"kind\": \"smoke_pouch\", \"rarity\": \"Rare\", \"perks\": [ { \"stat\": \"SmokeBombClipSize\", \"value\": 1 } ] },"
        " { \"id\": 3, \"kind\": \"spear\", \"rarity\": \"Rare\", \"perks\": [] },"
        " { \"id\": 4, \"kind\": \"kunai_pouch\", \"rarity\": \"Gold\", \"perks\": [ { \"stat\": \"KunaiClipSize\", \"value\": 1 } ] },"
        " { \"id\": 5, \"kind\": \"kunai_pouch\", \"rarity\": \"Common\", \"perks\": [ { \"stat\": \"MeleeDamageScale\", \"value\": 1 } ] },"
        " { \"id\": 6, \"kind\": \"kunai_pouch\", \"rarity\": \"Common\", \"perks\": [ { \"stat\": \"KunaiClipSize\", \"value\": 1 } ] },"
        " { \"id\": 7, \"kind\": \"kunai_pouch\", \"rarity\": \"Common\", \"perks\": [ { \"stat\": \"KunaiClipSize\", \"value\": 1 } ] },"
        " { \"id\": 8, \"kind\": \"kunai_pouch\", \"rarity\": \"Common\", \"perks\": [ { \"stat\": \"KunaiClipSize\", \"value\": 1 } ] },"
        " { \"id\": 10, \"kind\": \"kunai_pouch\", \"rarity\": \"Common\", \"perks\": [ { \"stat\": \"KunaiClipSize\", \"value\": 1 } ] },"
        " { \"id\": 11, \"kind\": \"kunai_pouch\", \"rarity\": \"Common\", \"perks\": [ { \"stat\": \"KunaiClipSize\", \"value\": 1 } ] }"
        " ] }";
    int bad = 0;
    Check("corrupt items: the file still reads", FromJson(mixed, &back, &error, &bad));
    Check("corrupt items: the katana is the second (its value clamped)",
          back.In(Slot::Katana).id == 2 && back.In(Slot::Katana).value == 0.11f);
    Check("corrupt items: a katana id in a gadget slot is refused", !back.In(Slot::Gadget1).Valid());
    Check("corrupt items: a missing id leaves the slot empty", !back.In(Slot::Gadget2).Valid());
    Check("corrupt items: the satchel keeps the good ones, six at most",
          back.satchel.size() == 5 && back.satchel[0].id == 6 && back.satchel[4].id == 11);
    Check("corrupt items: counted", bad >= 6);
    Check("corrupt items: the next id is past every id", back.nextId == 12);

    // The atomic write: the old file stays whole until the new one is complete; no temp left.
    namespace fs = std::filesystem;
    const fs::path dir = fs::temp_directory_path() / "tsv_gear_selftest";
    fs::create_directories(dir);
    const fs::path file = dir / kSaveName;
    std::string why;
    Check("write: first", WriteAtomic(file, text, &why));
    Check("write: over the old one", WriteAtomic(file, ToJson(empty), &why));
    std::ifstream in(file, std::ios::binary);
    const std::string read((std::istreambuf_iterator<char>(in)), std::istreambuf_iterator<char>());
    in.close();
    Check("write: the new text", read == ToJson(empty));
    fs::path temp = file;
    temp += ".tmp";
    Check("write: no temp left", !fs::exists(temp));
    Check("write: a folder that is not there fails, said",
          !WriteAtomic(dir / "missing" / kSaveName, text, &why) && !why.empty());
    std::error_code ec;
    fs::remove_all(dir, ec);
}

void TestSlots() {
    Inventory inv;
    Item old;
    Equip(inv, Make(1, Kind::KunaiPouch, Rarity::Common, Stat::KunaiClipSize, 0.0f), &old);
    Check("slots: the first equip gives nothing back", !old.Valid());
    Equip(inv, Make(2, Kind::KunaiPouch, Rarity::Rare, Stat::KunaiClipSize, 2.0f), &old);
    Check("slots: the swap gives back the old pouch (to drop)", old.id == 1 && inv.In(Slot::Gadget1).id == 2);
    Equip(inv, Make(3, Kind::SmokePouch, Rarity::Rare, Stat::SmokeBombClipSize, 1.0f), &old);
    Check("slots: the smoke pouch is ghost 2, the kunai stays", !old.Valid() && inv.In(Slot::Gadget2).id == 3 &&
                                                                    inv.In(Slot::Gadget1).id == 2);
    Equip(inv, Make(4, Kind::Katana, Rarity::Rare, Stat::MeleeDamageScale, 0.1f), &old);
    Equip(inv, Make(5, Kind::Katana, Rarity::Epic, Stat::MeleeDamageScale, 0.12f), &old);
    Check("slots: a katana swaps the katana", old.id == 4 && inv.In(Slot::Katana).id == 5);
    Check("slots: the slots by kind", SlotOf(Kind::Katana) == Slot::Katana &&
                                         SlotOf(Kind::KunaiPouch) == Slot::Gadget1 &&
                                         SlotOf(Kind::SmokePouch) == Slot::Gadget2);
}

void TestSatchel() {
    Inventory inv;
    for (int i = 0; i < kSatchelSize; ++i) {
        Check("satchel: takes six", Stash(inv, Make(10 + i, Kind::SmokePouch, Rarity::Common, Stat::SmokeBombClipSize, 0)));
    }
    Check("satchel: the seventh is refused", !Stash(inv, Make(30, Kind::Katana, Rarity::Rare, Stat::MeleeDamageScale, 0.1f)));
    Check("satchel: still six", inv.satchel.size() == 6);
    Check("satchel: nothing invalid goes in", !Stash(inv, Item{}));
    Item out;
    Check("satchel: the last in is the first out", TakeOut(inv, &out) && out.id == 15);
    Check("satchel: then room again", Stash(inv, Make(31, Kind::Katana, Rarity::Rare, Stat::MeleeDamageScale, 0.1f)));
    while (TakeOut(inv, &out)) {
    }
    Check("satchel: empty takes nothing", !TakeOut(inv, &out) && inv.satchel.empty());
}

void TestRefusal() {
    const Item kunai = Make(1, Kind::KunaiPouch, Rarity::Rare, Stat::KunaiClipSize, 1);
    const Item smoke = Make(2, Kind::SmokePouch, Rarity::Rare, Stat::SmokeBombClipSize, 1);
    const Item katana = Make(3, Kind::Katana, Rarity::Rare, Stat::MeleeDamageScale, 0.1f);
    Check("unlock: a kunai pouch before the kunai is refused", Refusal(kunai, 0) != nullptr);
    Check("unlock: a smoke pouch before the smoke bomb is refused", Refusal(smoke, 0) != nullptr);
    Check("unlock: unlocked, it may", Refusal(kunai, 2) == nullptr && Refusal(smoke, 3) == nullptr);
    Check("unlock: not known, the game judges", Refusal(kunai, -1) == nullptr);
    Check("unlock: a katana needs nothing", Refusal(katana, 0) == nullptr);
}

void TestCounts() {
    Inventory inv;
    Check("counts: no pouch, no capacity", Capacity(inv, kCraftKunai, 2) == -1);
    Item old;
    Equip(inv, Make(1, Kind::KunaiPouch, Rarity::Epic, Stat::KunaiClipSize, 2.0f), &old);
    Check("counts: the game's most + the clip", Capacity(inv, kCraftKunai, 3) == 5);
    Check("counts: not the smoke's", Capacity(inv, kCraftSmoke, 3) == -1);
    Check("counts: the game's most not known", Capacity(inv, kCraftKunai, -1) == -1);
    Check("counts: no pouch: the game's", ClampCount(2, 9, 3, -1) == 9);
    Check("counts: above the capacity: the capacity", ClampCount(5, 7, 3, 5) == 5);
    Check("counts: a refill to the game's most: the pouch's", ClampCount(1, 3, 3, 5) == 5);
    Check("counts: a spend is the game's", ClampCount(5, 4, 3, 5) == 4);
    Check("counts: a single pickup below the most is the game's", ClampCount(1, 2, 3, 5) == 2);
    Check("counts: a common pouch (+0) is the game's most", ClampCount(1, 3, 3, 3) == 3);
}

void TestFloor() {
    const Item melee = Make(1, Kind::Katana, Rarity::Rare, Stat::MeleeDamageScale, 0.10f);
    const Item oni = Make(2, Kind::Katana, Rarity::Rare, Stat::DamageVsOniScale, 0.20f);
    const Item twice = Make(3, Kind::Katana, Rarity::Legendary, Stat::DoubleDamageChance, 0.20f);
    Check("floor: no katana of ours: x1", FloorScale(Item{}, hk::Kind::Normal, 0.0f) == 1.0f);
    Check("floor: +10% at Rare", std::fabs(FloorScale(melee, hk::Kind::Normal, 0.5f) - 1.10f) < 1e-6f);
    Check("floor: against Oni only", FloorScale(oni, hk::Kind::Normal, 0.5f) == 1.0f &&
                                         std::fabs(FloorScale(oni, hk::Kind::Oni, 0.5f) - 1.2f) < 1e-6f &&
                                         std::fabs(FloorScale(oni, hk::Kind::OniBrute, 0.5f) - 1.2f) < 1e-6f);
    bool doubled = false;
    Check("floor: double damage under the chance", FloorScale(twice, hk::Kind::Boss, 0.1f, &doubled) == 2.0f && doubled);
    Check("floor: not over it", FloorScale(twice, hk::Kind::Boss, 0.5f, &doubled) == 1.0f && !doubled);
    // With HitsToKill: a normal enemy of 138 health, N 4: the floor 34.5 becomes 37.95.
    const float floor = hk::Floor(138.0f, 4) * FloorScale(melee, hk::Kind::Normal, 0.5f);
    Check("floor: on the hits-to-kill floor", std::fabs(floor - 138.0f / 4.0f * 1.0005f * 1.1f) < 1e-3f);
    Check("floor: a pouch is no katana", FloorScale(Make(4, Kind::KunaiPouch, Rarity::Rare, Stat::KunaiClipSize, 2), hk::Kind::Normal, 0.0f) == 1.0f);
}

void TestRelease() {
    Places p;
    const float kunai[3] = {10, 20, 120}, chest[3] = {20, -17, 135}, hilt[3] = {15, 15, 100},
                satchel[3] = {-20, -17, 95}, hip[3] = {0, 20, 95};
    std::memcpy(p.at[static_cast<int>(Spot::Kunai)], kunai, sizeof(kunai));
    std::memcpy(p.at[static_cast<int>(Spot::Chest)], chest, sizeof(chest));
    std::memcpy(p.at[static_cast<int>(Spot::Hilt)], hilt, sizeof(hilt));
    std::memcpy(p.at[static_cast<int>(Spot::Satchel)], satchel, sizeof(satchel));
    std::memcpy(p.at[static_cast<int>(Spot::Hip)], hip, sizeof(hip));
    for (const Spot s : {Spot::Kunai, Spot::Chest, Spot::Hilt, Spot::Satchel, Spot::Hip}) {
        p.known[static_cast<int>(s)] = true;
    }
    Spot spot = Spot::Count;
    const float atKunai[3] = {12, 22, 121};
    Check("release: a kunai pouch at its place equips", Decide(Kind::KunaiPouch, atKunai, p, &spot) == Release::Equip &&
                                                            spot == Spot::Kunai);
    Check("release: a katana there does not", Decide(Kind::Katana, atKunai, p, &spot) != Release::Equip);
    const float atChest[3] = {18, -15, 133};
    Check("release: a smoke pouch at the chest equips", Decide(Kind::SmokePouch, atChest, p, &spot) == Release::Equip &&
                                                            spot == Spot::Chest);
    const float atHilt[3] = {15, 12, 104};
    Check("release: a katana at the hilt equips", Decide(Kind::Katana, atHilt, p, &spot) == Release::Equip &&
                                                      spot == Spot::Hilt);
    const float atSatchel[3] = {-18, -15, 97};
    Check("release: anything at the satchel is stashed", Decide(Kind::Katana, atSatchel, p, &spot) == Release::Stash &&
                                                             spot == Spot::Satchel);
    const float away[3] = {60, 0, 120};
    Check("release: elsewhere it drops", Decide(Kind::KunaiPouch, away, p, &spot) == Release::Drop);
    Check("release: the satchel's reach", InSatchel(atSatchel, p) && !InSatchel(away, p));
    Places none;
    Check("release: places not known: it drops", Decide(Kind::KunaiPouch, atKunai, none, &spot) == Release::Drop);
}

// The drop's look (GearLook.h): a katana on the game's blade when there is one, else the marker.
BladeSeen Blade(uintptr_t weapon, uintptr_t owner, float x, bool loose, bool takeable = true) {
    BladeSeen b;
    b.weapon = weapon;
    b.owner = owner;
    b.takeable = takeable;
    b.loose = loose;
    b.at[0] = x;
    return b;
}

void TestLook() {
    const float at[3] = {0, 0, 0};
    BladeSeen blades[4] = {Blade(0x100, 0xA, 120, false), Blade(0x200, 0xB, 50, true),
                           Blade(0x300, 0xC, 20, true, false), Blade(0x400, 0xD, 900, true)};
    LookChoice c = ChooseLook(Kind::KunaiPouch, 0xA, at, blades, 4, true, 0);
    Check("look: a pouch is the marker", c.look == Look::Marker);
    c = ChooseLook(Kind::SmokePouch, 0xA, at, blades, 4, true, 5000);
    Check("look: a smoke pouch is the marker", c.look == Look::Marker);
    c = ChooseLook(Kind::Katana, 0xA, at, blades, 4, true, 0);
    Check("look: his own sword first, even still in his hand", c.look == Look::GameBlade && c.index == 0);
    c = ChooseLook(Kind::Katana, 0xA, at, blades, 4, false, 0);
    Check("look: no take: the marker", c.look == Look::Marker);
    c = ChooseLook(Kind::Katana, 0xE, at, blades, 4, true, 0);
    Check("look: no sword of his: the nearest loose takeable one", c.look == Look::GameBlade && c.index == 1);
    blades[1].claimed = true;
    c = ChooseLook(Kind::Katana, 0xE, at, blades, 4, true, 0);
    Check("look: a claimed blade is not reused; his may come: wait", c.look == Look::Wait);
    c = ChooseLook(Kind::Katana, 0xE, at, blades, 4, true, kWaitForBladeMs);
    Check("look: waited long enough: the marker", c.look == Look::Marker);
    Check("look: a spear (not takeable) never shows it", ChooseLook(Kind::Katana, 0xC, at, blades + 2, 1, true,
                                                                    kWaitForBladeMs).look == Look::Marker);
    blades[1].claimed = false;
    blades[1].taken = true;
    c = ChooseLook(Kind::Katana, 0, at, blades, 4, true, 0);
    Check("look: a blade in Jin's hand is not reused; a give-back never waits", c.look == Look::Marker);
    blades[1].taken = false;
    blades[1].at[0] = 200;  // within a death's reach, past a give-back's
    Check("look: a death reuses a loose sword within 3 m",
          ChooseLook(Kind::Katana, 0xE, at, blades, 4, true, kWaitForBladeMs).index == 1);
    Check("look: a give-back only within 1.5 m",
          ChooseLook(Kind::Katana, 0, at, blades, 4, true, 0).look == Look::Marker);
    Check("look: his own sword far off (flown) still his",
          ChooseLook(Kind::Katana, 0xD, at, blades, 4, true, 0).index == 3);
    BladeSeen far = Blade(0x500, 0xF, kOwnBladeCm + 10, true);
    Check("look: his sword past its reach: wait, then the marker",
          ChooseLook(Kind::Katana, 0xF, at, &far, 1, true, 0).look == Look::Wait &&
              ChooseLook(Kind::Katana, 0xF, at, &far, 1, true, kWaitForBladeMs).look == Look::Marker);
    BladeSeen bad = Blade(0x600, 0xA, NAN, true);
    Check("look: a blade whose place is not known is not used",
          ChooseLook(Kind::Katana, 0xA, at, &bad, 1, true, kWaitForBladeMs).look == Look::Marker);
    Check("look: none at all: the marker", ChooseLook(Kind::Katana, 0, at, nullptr, 0, true, 0).look == Look::Marker);
    // Riding.
    Check("ride: not followed any more: gone", RideOf(nullptr) == Ride::Gone);
    BladeSeen held = blades[0];
    held.taken = true;
    Check("ride: taken: in the hand", RideOf(&held) == Ride::InHand);
    Check("ride: lying: lies", RideOf(&blades[1]) == Ride::Lies);
    Check("ride: a sword kept in a dead hand gives up", !StillHeldTooLong(kStillHeldMs - 1) &&
                                                         StillHeldTooLong(kStillHeldMs));
    // The highlight's hue: 0 the orange, 1 + the rarity.
    Check("hue: Common 1, Legendary 5", RarityHue(Rarity::Common) == 1.0f && RarityHue(Rarity::Legendary) == 5.0f);
    for (int i = 0; i < kRarities; ++i) {
        Check("hue: never the orange", RarityHue(static_cast<Rarity>(i)) >= 1.0f);
    }
    Check("look: names", std::strcmp(LookName(Look::GameBlade), "the game's blade") == 0);
}

}  // namespace

int main() {
    TestSwitch();
    TestRolls();
    TestPerkRanges();
    TestSave();
    TestSlots();
    TestSatchel();
    TestRefusal();
    TestCounts();
    TestFloor();
    TestRelease();
    TestLook();
    std::printf("gear_selftest: %d checks, %d failures\n", g_checks, g_failures);
    return g_failures == 0 ? 0 : 1;
}
