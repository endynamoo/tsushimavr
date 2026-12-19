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
#include "game/GearDrop.h"
#include "game/GearForge.h"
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
            perkOk = perkOk && !item.augment.empty() &&
                     (item.kind == Kind::Armour ? item.stat == Stat::Defence && GameSlotOf(item.gearKind) >= 0
                                                : PerkFits(item.kind, item.stat));
        }
        const float rate = static_cast<float>(drops) / static_cast<float>(n);
        Check("rolls: the drop rate is the class's chance", std::fabs(rate - DropChance(k)) < 0.02f);
        Check("rolls: every perk in its rarity's range", inRange);
        Check("rolls: levels 1 to 120", levelOk);
        Check("rolls: a perk its kind may have, and an augment kind", perkOk);
        if (drops > 0) {
            for (int i = 0; i < kKinds; ++i) {  // equip-loot: RollDrop rolls the legacy kinds only
                if (kLegacyKinds & (1u << i)) {
                    Check("rolls: every legacy kind drops", kinds[i] > drops / 5);
                } else {
                    Check("rolls: no kept weapon or charm from RollDrop (Loot.h's)", kinds[i] == 0);
                }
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

Item Piece(uint32_t id, int gearKind, int dye = -1, int tier = 1) {
    Item item;
    item.id = id;
    item.kind = Kind::Armour;
    item.gearKind = gearKind;
    item.augment = "ChestSakai";
    item.name = "Sakai Clan Armor";
    item.dye = dye;
    item.tier = tier;
    item.rarity = ArmourRarity(Theme::Base, dye, tier);
    return item;
}

void TestArmourRolls() {
    // The rarity rule (docs/ARMOUR.md 4).
    Check("armour rarity: a plain outfit is Common", ArmourRarity(Theme::Base, -1, 1) == Rarity::Common);
    Check("armour rarity: a better tier is Uncommon", ArmourRarity(Theme::Base, -1, 2) == Rarity::Uncommon);
    Check("armour rarity: a first dye is Uncommon", ArmourRarity(Theme::Base, 0, 1) == Rarity::Uncommon &&
                                                       ArmourRarity(Theme::Base, 3, 3) == Rarity::Uncommon);
    Check("armour rarity: a later dye is Rare", ArmourRarity(Theme::Base, 4, 1) == Rarity::Rare);
    Check("armour rarity: a merchant's is Rare", ArmourRarity(Theme::Merchant, -1, 1) == Rarity::Rare);
    Check("armour rarity: a Legends theme is Epic", ArmourRarity(Theme::Legends, -1, 1) == Rarity::Epic);
    Check("armour rarity: the Ash is Legendary", ArmourRarity(Theme::Crossover, -1, 1) == Rarity::Legendary);

    // The table: every row a piece Jin wears; the Ash is in it, Legendary, from the Oni.
    bool rowsOk = true, ash = false;
    for (const ArmourEntry& e : kArmourTable) {
        rowsOk = rowsOk && GameSlotOf(e.gearKind) >= 0 && e.from != 0 && e.gearName && *e.gearName && e.name;
        if (std::string(e.skin) == kAshSkin) {
            ash = e.gearKind == kChestSamurai && e.theme == Theme::Crossover && (e.from & kFromOni);
        }
    }
    Check("armour table: every row a worn piece", rowsOk);
    Check("armour table: the Ash Samurai", ash);

    // Sources by the game's flags.
    Check("armour source: a Mongol", SourceOf(0x04000225, hk::Kind::Normal) == kFromMongol);
    Check("armour source: an Oni", SourceOf(0x04008031, hk::Kind::OniBrute) == kFromOni);
    Check("armour source: a ronin", SourceOf(0x05080025, hk::Kind::Elite) == kFromRonin);
    Check("armour source: a bandit", SourceOf(0x04100025, hk::Kind::Normal) == kFromRonin);
    Check("armour source: a boss: everyone's", SourceOf(0x04000225, hk::Kind::Boss) == kFromAll);

    // Rolls: always the rule's rarity, from the source's rows, the fields in range.
    const uint8_t sources[] = {kFromMongol, kFromRonin, kFromOni, kFromAll};
    for (const uint8_t from : sources) {
        Rng rng(77u + from);
        bool ruled = true, fromOk = true, fields = true;
        int rarity[kRarities] = {};
        for (int i = 0; i < 5000; ++i) {
            Item item;
            const Rarity wanted = static_cast<Rarity>(rng.Below(kRarities));
            RollArmour(rng, from, wanted, &item);
            ruled = ruled && item.rarity == ArmourRarity(item.theme, item.dye, item.tier) && item.rarity <= wanted;
            bool listed = false;
            for (const ArmourEntry& e : kArmourTable) {
                listed = listed || (e.gearKind == item.gearKind && item.name == e.name && (e.from & from));
            }
            fromOk = fromOk && listed;
            fields = fields && item.kind == Kind::Armour && item.tier >= kLeastTier && item.tier <= kMostTier &&
                     item.dye >= -1 && item.dye <= 7 && item.cosmetic == kDefaultCosmetic && !item.own;
            ++rarity[static_cast<int>(item.rarity)];
        }
        Check("armour rolls: the rarity is the rule's, never above the roll", ruled);
        Check("armour rolls: only the source's rows", fromOk);
        Check("armour rolls: fields in their ranges", fields);
        if (from == kFromMongol) {
            Check("armour rolls: a Mongol never drops a Legends look", rarity[3] == 0 && rarity[4] == 0);
            Check("armour rolls: a Mongol drops Commons and Rares", rarity[0] > 0 && rarity[2] > 0);
        }
        if (from == kFromOni) {
            Check("armour rolls: the Oni drop the Legends looks", rarity[3] > 0 && rarity[4] > 0);
        }
    }
    // Through RollDrop: a boss's Legendary armour is the Ash Samurai.
    Rng lucky(5u);
    bool sawAsh = false, sawMongolArmour = false;
    for (int i = 0; i < 20000; ++i) {
        const Item item = RollDrop(lucky, hk::Kind::Boss, 9, 1u << static_cast<int>(Kind::Armour), kFromAll);
        if (item.rarity == Rarity::Legendary) sawAsh = sawAsh || item.skin == kAshSkin;
        sawMongolArmour = sawMongolArmour || item.gearKind == 280;
    }
    Check("armour drops: a boss can drop the Ash Samurai", sawAsh);
    Check("armour drops: and the Mongol Commander's armour", sawMongolArmour);
    Check("armour drops: the descriptions", Describe(Piece(3, 276, 5, 2)).find("Sakai Clan Armor") != std::string::npos &&
                                                Describe(Piece(3, 276, 5, 2)).find("dye 5") != std::string::npos);
}

void TestArmourSlots() {
    Check("armour slots: the game's slots", GameSlotOf(0) == 0 && GameSlotOf(105) == 0 && GameSlotOf(106) == 1 &&
                                               GameSlotOf(145) == 1 && GameSlotOf(146) == 2 && GameSlotOf(160) == 2 &&
                                               GameSlotOf(270) == 3 && GameSlotOf(291) == 3);
    Check("armour slots: charms and swords are not worn", GameSlotOf(161) == -1 && GameSlotOf(292) == -1 &&
                                                             GameSlotOf(-1) == -1 && GameSlotOf(400) == -1);
    Inventory inv;
    Item old;
    Equip(inv, Piece(1, 276), &old);
    Check("armour slots: a chest piece in the chest, nothing back", !old.Valid() && inv.In(Slot::Chest).id == 1);
    Equip(inv, Piece(2, 279, 4), &old);
    Check("armour slots: a chest swap gives back the old one", old.id == 1 && inv.In(Slot::Chest).id == 2);
    Equip(inv, Piece(3, 2), &old);
    Check("armour slots: a helmet to the head, the chest stays", !old.Valid() && inv.In(Slot::Head).id == 3 &&
                                                                     inv.In(Slot::Chest).id == 2);
    Equip(inv, Piece(4, 107), &old);
    Equip(inv, Piece(5, 148), &old);
    Check("armour slots: half and full masks apart", inv.In(Slot::MaskHalf).id == 4 && inv.In(Slot::MaskFull).id == 5);
    Equip(inv, Piece(6, 150), &old);
    Check("armour slots: a mask swaps a mask", old.id == 5 && inv.In(Slot::MaskFull).id == 6);
    Item charm = Piece(7, 170);
    Check("armour slots: a charm is refused", Refusal(charm, -1) != nullptr && SlotOfItem(charm) == Slot::Count);
    Equip(inv, charm, &old);
    Check("armour slots: and given back as it came", old.id == 7);
    Check("armour slots: the katana's untouched", !inv.In(Slot::Katana).Valid());

    // Pressed to the chest, or the head.
    Places p;
    const float torso[3] = {16, 0, 129}, head[3] = {6, 0, 165}, chest[3] = {20, -17, 135}, satchel[3] = {-20, -17, 95};
    std::memcpy(p.at[static_cast<int>(Spot::Torso)], torso, sizeof(torso));
    std::memcpy(p.at[static_cast<int>(Spot::Head)], head, sizeof(head));
    std::memcpy(p.at[static_cast<int>(Spot::Chest)], chest, sizeof(chest));
    std::memcpy(p.at[static_cast<int>(Spot::Satchel)], satchel, sizeof(satchel));
    for (const Spot s : {Spot::Torso, Spot::Head, Spot::Chest, Spot::Satchel}) p.known[static_cast<int>(s)] = true;
    Spot spot = Spot::Count;
    const float atTorso[3] = {20, 3, 125};
    Check("armour press: a chest piece at the chest is worn", Decide(Piece(1, 276), atTorso, p, &spot) == Release::Equip &&
                                                                  spot == Spot::Torso);
    // equip-loot: not its slot, but close to the body: into the inventory; held out: it drops.
    Check("armour press: a helmet there is not worn: kept", Decide(Piece(2, 2), atTorso, p, &spot) == Release::Stash &&
                                                                 spot == Spot::Torso);
    const float heldOut[3] = {70, 10, 125};
    Check("armour press: held out at arm's length: it drops", Decide(Piece(2, 2), heldOut, p, &spot) == Release::Drop);
    const float atHead[3] = {12, 4, 170};
    Check("armour press: a helmet at the head is worn", Decide(Piece(2, 2), atHead, p, &spot) == Release::Equip &&
                                                            spot == Spot::Head);
    Check("armour press: a mask at the head is worn", Decide(Piece(3, 147), atHead, p, &spot) == Release::Equip);
    Check("armour press: a chest piece at the head is not", Decide(Piece(1, 276), atHead, p, &spot) == Release::Drop);
    Check("armour press: a pouch at the head is not", Decide(Kind::KunaiPouch, atHead, p, &spot) == Release::Drop);
    const float atSatchel[3] = {-18, -15, 97};
    Check("armour press: the satchel keeps a piece", Decide(Piece(1, 276), atSatchel, p, &spot) == Release::Stash);
}

void TestArmourLook() {
    const uint64_t ids[3] = {0x11, 0x22, 0x33};
    WornLook look;
    Item plain = Piece(1, 276);
    Check("look: a plain piece is ready", ResolveLook(plain, true, 3, ids, 3, kDefaultCosmetic, &look) == LookState::Ready &&
                                              look.slot == 3 && look.kind == 276 && look.cosmetic == kDefaultCosmetic &&
                                              look.tier == 1);
    Item dyed = Piece(2, 276, 1, 3);
    Check("look: a dye by its place", ResolveLook(dyed, true, 3, ids, 3, kDefaultCosmetic, &look) == LookState::Ready &&
                                          look.cosmetic == 0x22 && look.tier == 3);
    dyed.dye = 7;
    ResolveLook(dyed, true, 2, ids, 3, kDefaultCosmetic, &look);
    Check("look: a dye past the list wraps, a tier past the look's is its last", look.cosmetic == 0x22 && look.tier == 2);
    Check("look: not loaded: pending", ResolveLook(dyed, false, -1, nullptr, 0, kDefaultCosmetic, &look) ==
                                           LookState::PendingLook && look.slot == 3);
    Item ash = Piece(3, kChestSamurai);
    ash.skin = kAshSkin;
    Check("look: the Ash without its id: pending probe",
          ResolveLook(ash, true, 3, ids, 3, kDefaultCosmetic, &look) == LookState::PendingSkin);
    Check("look: the Ash with its id", ResolveLook(ash, true, 3, ids, 3, 0xA5A5, &look) == LookState::Ready &&
                                           look.cosmetic == 0xA5A5 && look.kind == kChestSamurai);
    Item own = Piece(4, 279);
    own.cosmetic = 0xBEEF;
    own.tier = 2;
    Check("look: Jin's own, his cosmetic", ResolveLook(own, true, 3, ids, 3, kDefaultCosmetic, &look) == LookState::Ready &&
                                               look.cosmetic == 0xBEEF && look.tier == 2);
    Check("look: a pouch is not worn", ResolveLook(Make(5, Kind::KunaiPouch, Rarity::Rare, Stat::KunaiClipSize, 1), true, 3,
                                                   ids, 3, kDefaultCosmetic, &look) == LookState::NotWorn);
    Check("look: the same record", SameLook(look, look.kind, look.cosmetic, look.tier) &&
                                       !SameLook(WornLook{3, 276, 0x22, 3}, 276, 0x22, 2));
    // gear.txt's skin ids.
    const Config c = Parse("armour_probe cosmetic:WarriorDamage01=0x1A2B3C cosmetic:warriordamage02=FF00 "
                           "cosmetic:bad=xyz cosmetic:=12",
                           true);
    Check("switch: a skin's cosmetic", SkinCosmeticOf(c, kAshSkin) == 0x1A2B3C);
    Check("switch: any case, no 0x", SkinCosmeticOf(c, "WarriorDamage02") == 0xFF00);
    Check("switch: a bad one is not kept", c.skins.size() == 2 && SkinCosmeticOf(c, "bad") == kDefaultCosmetic);
    Check("switch: the words still read", c.on && c.armourProbe);
    Check("switch: a skin set again", SkinCosmeticOf(Parse("cosmetic:a=1 cosmetic:a=2", true), "a") == 2);
}

void TestArmourSave() {
    Inventory inv;
    inv.nextId = 50;
    Item old;
    Item sakai = Piece(11, 276, 5, 2);
    sakai.level = 44;
    Equip(inv, sakai, &old);
    Item ash = Piece(12, kChestSamurai);
    ash.augment = "ChestSamurai";
    ash.name = "Legends Samurai, Ash";
    ash.skin = kAshSkin;
    ash.theme = Theme::Crossover;
    ash.rarity = Rarity::Legendary;
    Stash(inv, ash);
    Item own = Piece(13, 146);
    own.own = true;
    own.cosmetic = 0x8000000000000001ull;
    own.name = "Jin's own HeadOniMask01";
    Equip(inv, own, &old);
    Equip(inv, Make(14, Kind::Katana, Rarity::Rare, Stat::MeleeDamageScale, 0.1f), &old);
    const std::string text = ToJson(inv);
    Inventory back;
    std::string error;
    int skipped = -1;
    Check("armour save: reads back", FromJson(text, &back, &error, &skipped) && skipped == 0);
    const Item& c = back.In(Slot::Chest);
    Check("armour save: the chest", c.id == 11 && c.kind == Kind::Armour && c.gearKind == 276 && c.dye == 5 &&
                                        c.tier == 2 && c.rarity == Rarity::Rare && c.level == 44 &&
                                        c.name == "Sakai Clan Armor" && c.augment == "ChestSakai" && !c.own);
    const Item& m = back.In(Slot::MaskFull);
    Check("armour save: Jin's own mask, its 64-bit cosmetic", m.id == 13 && m.own && m.cosmetic == 0x8000000000000001ull);
    Check("armour save: the Ash in the satchel", back.satchel.size() == 1 && back.satchel[0].skin == kAshSkin &&
                                                     back.satchel[0].theme == Theme::Crossover &&
                                                     back.satchel[0].rarity == Rarity::Legendary);
    Check("armour save: the katana beside them", back.In(Slot::Katana).id == 14);
    Check("armour save: the same text again", ToJson(back) == text);
    // A broken piece is left out; a piece in the wrong slot is refused.
    const std::string bad =
        "{ \"version\": 1, \"equipped\": { \"chest\": 2, \"head\": 3 }, \"items\": ["
        " { \"id\": 1, \"kind\": \"armour\", \"rarity\": \"Rare\", \"gear_kind\": 170, \"perks\": [] },"
        " { \"id\": 2, \"kind\": \"armour\", \"rarity\": \"Common\", \"gear_kind\": 2, \"tier\": 9, \"dye\": 99 },"
        " { \"id\": 3, \"kind\": \"armour\", \"rarity\": \"Common\", \"gear_kind\": 3, \"tier\": 0,"
        "   \"cosmetic\": \"nothex\", \"skin\": \"War<rior\" } ] }";
    int count = 0;
    Check("armour corrupt: the file reads", FromJson(bad, &back, &error, &count));
    Check("armour corrupt: a charm is left out, a helmet in the chest refused", !back.In(Slot::Chest).Valid() && count == 2);
    const Item& h = back.In(Slot::Head);
    Check("armour corrupt: values put back in range", h.id == 3 && h.tier == 1 && h.cosmetic == kDefaultCosmetic &&
                                                          h.skin == "Warrior");
    Check("armour corrupt: an old save (no armour slots) still reads",
          FromJson("{ \"version\": 1, \"equipped\": { \"katana\": 0 }, \"items\": [] }", &back, &error) &&
              !back.In(Slot::Chest).Valid());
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
    // ki levels: the Ki-slot perk saves only when there is one, and reads back only where it may be.
    {
        Inventory ks;
        ks.nextId = 9;
        Item charm = Make(3, Kind::Charm, Rarity::Epic, Stat::Defence, 0.12f);
        charm.kiSlots = 1;
        Item common = Make(4, Kind::Charm, Rarity::Common, Stat::Defence, 0.03f);
        Stash(ks, charm);
        Stash(ks, common);
        const std::string t = ToJson(ks);
        Check("ki slot: written for the Epic charm only",
              t.find("\"ki_slots\": 1") != std::string::npos && t.find("\"ki_slots\"") == t.rfind("\"ki_slots\""));
        Inventory b;
        std::string e;
        Check("ki slot: reads back", FromJson(t, &b, &e) && b.satchel.size() == 2 && b.satchel[0].kiSlots == 1 &&
                                         b.satchel[1].kiSlots == 0);
        Check("ki slot: the same text again", ToJson(b) == t);
        Check("ki slot: in the log's description", Describe(b.satchel[0]).find("+1 Ki slot") != std::string::npos &&
                                                       Describe(b.satchel[1]).find("Ki slot") == std::string::npos);
        // A hand-edited file cannot put it on a Common.
        std::string forged = ToJson(ks);
        const size_t at = forged.find("\"source\"", forged.find("\"id\": 4"));
        forged.insert(at, "\"ki_slots\": 1, ");
        Check("ki slot: not on a Common, even from the file", FromJson(forged, &b, &e) && b.satchel.size() == 2 &&
                                                                  b.satchel[1].kiSlots == 0);
        Check("ki slot: where it may be", KiSlotFits(charm) && !KiSlotFits(common) &&
                                              !KiSlotFits(Make(5, Kind::Katana, Rarity::Legendary, Stat::MeleeDamageScale, 0.1f)));
        Item chest;
        chest.id = 6;
        chest.kind = Kind::Armour;
        chest.rarity = Rarity::Legendary;
        chest.gearKind = kChestSamurai;
        Item helmet = chest;
        helmet.gearKind = 0;  // HeadHelmet01
        Check("ki slot: a chest piece, not a helmet", KiSlotFits(chest) && !KiSlotFits(helmet));
    }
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
        Check("satchel: takes 24", Stash(inv, Make(10 + i, Kind::SmokePouch, Rarity::Common, Stat::SmokeBombClipSize, 0)));
    }
    Check("satchel: the 25th is refused", !Stash(inv, Make(90, Kind::Katana, Rarity::Rare, Stat::MeleeDamageScale, 0.1f)));
    Check("satchel: still 24", inv.satchel.size() == 24 && kSatchelSize == 24);
    Check("satchel: nothing invalid goes in", !Stash(inv, Item{}));
    Item out;
    Check("satchel: the last in is the first out", TakeOut(inv, &out) && out.id == static_cast<uint32_t>(10 + kSatchelSize - 1));
    Check("satchel: then room again", Stash(inv, Make(91, Kind::Katana, Rarity::Rare, Stat::MeleeDamageScale, 0.1f)));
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

void TestMenuActions() {
    Inventory inv;
    const Item worn = Make(1, Kind::Katana, Rarity::Rare, Stat::MeleeDamageScale, 0.1f);
    Item old;
    Equip(inv, worn, &old);
    Stash(inv, Make(2, Kind::KunaiPouch, Rarity::Rare, Stat::KunaiClipSize, 1));
    Stash(inv, Make(3, Kind::Katana, Rarity::Legendary, Stat::MeleeDamageScale, 0.2f));
    Check("menu: where", SatchelIndex(inv, 3) == 1 && SatchelIndex(inv, 1) == -1 && WornSlot(inv, 1) == Slot::Katana &&
                             WornSlot(inv, 2) == Slot::Count && SatchelIndex(inv, 0) == -1);
    Item on, was;
    Check("menu: wear from the satchel", WearFromSatchel(inv, 3, &on, &was) && on.id == 3 && was.id == 1);
    Check("menu: the old one takes its place in the satchel",
          inv.In(Slot::Katana).id == 3 && inv.satchel.size() == 2 && inv.satchel[1].id == 1);
    Check("menu: a pouch into an empty slot", WearFromSatchel(inv, 2, &on, &was) && !was.Valid() &&
                                                 inv.In(Slot::Gadget1).id == 2 && inv.satchel.size() == 1);
    Check("menu: not in the satchel: nothing", !WearFromSatchel(inv, 2, &on, &was) && inv.satchel.size() == 1);
    Item charm = Make(4, Kind::Armour, Rarity::Rare, Stat::None, 0);
    charm.gearKind = 200;  // a charm: not a piece that is worn
    Stash(inv, charm);
    Check("menu: not a worn piece: nothing", !WearFromSatchel(inv, 4, &on, &was) && inv.satchel.size() == 2);
    Item moved;
    Check("menu: stash a worn one", StashWorn(inv, 2, &moved) && moved.id == 2 && !inv.In(Slot::Gadget1).Valid() &&
                                        inv.satchel.size() == 3);
    Check("menu: stash what is not worn: nothing", !StashWorn(inv, 2, &moved));
    while (static_cast<int>(inv.satchel.size()) < kSatchelSize) Stash(inv, Make(inv.NewId() + 50, Kind::SmokePouch, Rarity::Common, Stat::SmokeBombClipSize, 1));
    Check("menu: a full satchel takes nothing", !StashWorn(inv, 3, &moved) && inv.In(Slot::Katana).id == 3);
    Item gone;
    bool wasWorn = false;
    Check("menu: drop a worn one", TakeAway(inv, 3, &gone, &wasWorn) && wasWorn && gone.id == 3 &&
                                       !inv.In(Slot::Katana).Valid());
    const size_t before = inv.satchel.size();
    Check("menu: drop from the satchel", TakeAway(inv, 1, &gone, &wasWorn) && !wasWorn && gone.id == 1 &&
                                             inv.satchel.size() == before - 1);
    Check("menu: drop what is not there: nothing", !TakeAway(inv, 1, &gone, &wasWorn) && !TakeAway(inv, 0, &gone, &wasWorn));
    Check("menu: refusals are gender-neutral",
          std::string(Refusal(Make(5, Kind::KunaiPouch, Rarity::Rare, Stat::KunaiClipSize, 1), 0)).find("Jin") ==
              std::string::npos);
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
    // The reason by kind (2026-12-16: a kept tall shield's said "a pouch").
    Check("look: a kept weapon's reason is its own",
          std::strstr(ChooseLook(Kind::Taken, 0, at, blades, 4, true, 0).why, "kept weapon") != nullptr &&
              ChooseLook(Kind::Taken, 0, at, blades, 4, true, 0).look == Look::Marker);
    Check("look: armour's and a charm's reasons are their own",
          std::strstr(ChooseLook(Kind::Armour, 0, at, blades, 4, true, 0).why, "armour") != nullptr &&
              std::strstr(ChooseLook(Kind::Charm, 0, at, blades, 4, true, 0).why, "charm") != nullptr &&
              std::strstr(ChooseLook(Kind::KunaiPouch, 0, at, blades, 4, true, 0).why, "pouch") != nullptr);
}

// The VR menu's Drop (GearDrop.h, the owner 2026-12-16: "doesn't actually drop items in front of
// you"): where it appears, the rays, the fall.
bool Near(float a, float b, float tolerance = 0.01f) { return std::fabs(a - b) <= tolerance; }

void TestMenuDrop() {
    namespace gd = tsv::geardrop;
    const float up[3] = {0.0f, 0.0f, 1.0f};
    // The 12-16 drop: the view 70 deg left of Jin's root ("turn: ... view-root=70").
    const float eye[3] = {8.0f, 2.0f, 160.0f};
    const float rad = 70.0f / 57.29578f;
    const float look[3] = {std::cos(rad), std::sin(rad), 0.0f};
    gd::Start s = gd::StartAt(eye, look, up, true, 0);
    Check("drop: by the view's heading", s.from == gd::Heading::View && Near(s.offDeg, 70.0f, 0.1f));
    Check("drop: kAhead cm in front of the eye, level",
          Near(std::hypot(s.at[0] - eye[0], s.at[1] - eye[1]), gd::kAhead) &&
              Near((s.at[0] - eye[0]) / gd::kAhead, look[0]) && Near((s.at[1] - eye[1]) / gd::kAhead, look[1]));
    Check("drop: chest to waist (55 under the eye)", Near(s.at[2], 105.0f));
    const float oldFront[3] = {80.0f, 0.0f, 0.0f};  // GearGame InFront before: the root's forward, on the ground
    Check("drop: not where the old one lay (the root's forward)",
          std::hypot(s.at[0] - oldFront[0], s.at[1] - oldFront[1]) > 70.0f);
    Check("drop: the near place kNear in front", Near(std::hypot(s.nearAt[0] - eye[0], s.nearAt[1] - eye[1]), gd::kNear) &&
                                                     Near(s.nearAt[2], s.at[2]));
    Check("drop: the eye kept for the wall ray", Near(s.eye[0], eye[0]) && Near(s.eye[2], eye[2]));
    // Looking at the floor: the view's forward is nearly straight down; its up lies along the heading.
    const float down[3] = {0.05f, 0.0f, -0.999f};
    const float downUp[3] = {0.999f, 0.0f, 0.05f};
    s = gd::StartAt(eye, down, downUp, true, 0);
    Check("drop: looking down: the heading by the view's up", s.from == gd::Heading::ViewUp && Near(s.way[0], 1.0f) &&
                                                                  Near(s.at[0], eye[0] + gd::kAhead));
    const float sky[3] = {0.0f, 0.0f, 1.0f};
    const float skyUp[3] = {-1.0f, 0.0f, 0.0f};  // looking straight up: the up points back
    s = gd::StartAt(eye, sky, skyUp, true, 0);
    Check("drop: looking up: the up points back, the heading forward", s.from == gd::Heading::ViewUp &&
                                                                         Near(s.way[0], 1.0f));
    // Not known: Jin's forward from an eye over his root.
    s = gd::StartAt(eye, look, up, false, 0);
    Check("drop: no view: Jin's forward", s.from == gd::Heading::Body && Near(s.at[0], gd::kAhead) &&
                                              Near(s.at[1], 0.0f) && Near(s.at[2], gd::kBodyEye - gd::kBelowEye));
    const float nan3[3] = {NAN, 0.0f, 0.0f};
    Check("drop: a view not finite: Jin's forward", gd::StartAt(eye, nan3, up, true, 0).from == gd::Heading::Body &&
                                                        gd::StartAt(nan3, look, up, true, 0).from == gd::Heading::Body);
    const float farEye[3] = {400.0f, 0.0f, 160.0f};
    Check("drop: an eye far from his root is not his", gd::StartAt(farEye, look, up, true, 0).from == gd::Heading::Body);
    const float flat[3] = {0.0f, 0.0f, -1.0f};
    const float flatUp[3] = {0.0f, 0.0f, 1.0f};  // no heading anywhere
    Check("drop: no heading at all: Jin's forward", gd::StartAt(eye, flat, flatUp, true, 0).from == gd::Heading::Body);
    // Height: a crouch still in sight, a tall eye still at the chest.
    const float low[3] = {0.0f, 0.0f, 100.0f};
    const float high[3] = {0.0f, 0.0f, 250.0f};
    Check("drop: height kept between kLowest and kHighest",
          Near(gd::StartAt(low, look, up, true, 0).at[2], gd::kLowest) &&
              Near(gd::StartAt(high, look, up, true, 0).at[2], gd::kHighest));
    // Several in one image: side by side (left +), never further than kMostSide.
    Check("drop: spread 0, +1, -1, +2", Near(gd::SideOf(0), 0.0f) && Near(gd::SideOf(1), gd::kSpread) &&
                                            Near(gd::SideOf(2), -gd::kSpread) && Near(gd::SideOf(3), 2 * gd::kSpread) &&
                                            Near(gd::SideOf(7), gd::kMostSide) && Near(gd::SideOf(8), -gd::kMostSide));
    const float ahead[3] = {1.0f, 0.0f, 0.0f};
    const float origin[3] = {0.0f, 0.0f, 160.0f};
    s = gd::StartAt(origin, ahead, up, true, 1);
    Check("drop: the second stands to the left", Near(s.at[0], gd::kAhead) && Near(s.at[1], gd::kSpread) &&
                                                     Near(s.nearAt[1], gd::kSpread));
    // The rays (world).
    const float eyeW[3] = {100.0f, 200.0f, 4540.0f};
    const float startW[3] = {150.0f, 250.0f, 4485.0f};
    const float nearW[3] = {118.0f, 218.0f, 4485.0f};
    const gd::Rays r = gd::RaysFor(eyeW, startW, nearW);
    Check("rays: the wall ray from the eye to the start", r.sweep[gd::kWallRay] && Near(r.from[gd::kWallRay][2], 4540.0f) &&
                                                             Near(r.to[gd::kWallRay][0], 150.0f));
    Check("rays: straight down from over the start and the near place",
          !r.sweep[gd::kStartRay] && !r.sweep[gd::kNearRay] && Near(r.from[gd::kStartRay][2], 4485.0f + gd::kRayUp) &&
              Near(r.from[gd::kStartRay][0], 150.0f) && Near(r.from[gd::kNearRay][1], 218.0f) &&
              Near(r.to[gd::kStartRay][2], 4485.0f + gd::kRayUp - gd::kRayDown));
    const float feet = 4390.0f;
    gd::Landing l = gd::Resolve(false, true, 4395.0f, true, 4380.0f, startW[2], feet);
    Check("resolve: no wall: the ground at the start", !l.wall && l.known && Near(l.ground, 4395.0f));
    l = gd::Resolve(true, true, 4395.0f, true, 4380.0f, startW[2], feet);
    Check("resolve: a wall: the near place's ground", l.wall && l.known && Near(l.ground, 4380.0f));
    l = gd::Resolve(true, true, 4395.0f, false, 0.0f, startW[2], feet);
    Check("resolve: a wall, no ground at the near place: the feet's", l.wall && !l.known);
    Check("resolve: a ground over the start is not under it",
          !gd::Resolve(false, true, startW[2] + 50.0f, false, 0.0f, startW[2], feet).known);
    Check("resolve: a hole in the world (far under the feet) is not used",
          !gd::Resolve(false, true, feet - 400.0f, false, 0.0f, startW[2], feet).known &&
              gd::Resolve(false, true, feet - 250.0f, false, 0.0f, startW[2], feet).known);
    Check("resolve: not finite or no hit: not known", !gd::Resolve(false, true, NAN, false, 0.0f, startW[2], feet).known &&
                                                          !gd::Resolve(false, false, 4395.0f, false, 0.0f, startW[2], feet).known);
    // The fall: from the chest to the feet, with gravity.
    gd::Fall f = gd::Begin(4495.0f, feet);
    Check("fall: starts in the air on the feet's height", !f.landed && Near(f.floor, feet) && f.by == gd::Floor::Feet);
    int steps = 0;
    bool landedStep = false;
    while (!f.landed && steps < 200) {
        landedStep = gd::Step(&f, 1.0f / 30.0f);
        ++steps;
    }
    const float expected = std::sqrt(2.0f * 105.0f / gd::kGravity);  // 0.46 s
    Check("fall: lands on the floor in about sqrt(2h/g)", f.landed && landedStep && Near(f.z, feet) &&
                                                             std::fabs(f.time - expected) < 0.05f);
    Check("fall: landed: no more steps", !gd::Step(&f, 0.03f) && Near(f.z, feet));
    gd::Fall g = gd::Begin(4495.0f, feet);
    gd::Step(&g, 5.0f);  // a hitch (the menu's pause): one step of kMostStep only
    Check("fall: a long image steps kMostStep only",
          Near(g.z, 4495.0f - gd::kGravity * gd::kMostStep * gd::kMostStep, 0.05f) && !g.landed);
    Check("fall: no time, no step", !gd::Step(&g, 0.0f) && !gd::Step(&g, -1.0f) && !gd::Step(&g, NAN));
    // The ray's ground: lower, it falls on; higher, it comes up; unknown, nothing.
    gd::Landing lower;
    lower.known = true;
    lower.ground = feet - 60.0f;
    Check("fall: a ray's lower ground after landing: it falls on",
          gd::SetGround(&f, lower) && !f.landed && f.by == gd::Floor::Ray && Near(f.floor, feet - 60.0f));
    while (!f.landed && steps < 400) {
        gd::Step(&f, 1.0f / 30.0f);
        ++steps;
    }
    Check("fall: lands on the ray's ground", f.landed && Near(f.z, feet - 60.0f));
    gd::Landing higher;
    higher.known = true;
    higher.ground = feet + 20.0f;
    Check("fall: under the ground: up on to it, landed", gd::SetGround(&f, higher) && f.landed && Near(f.z, feet + 20.0f));
    Check("fall: an unknown ground changes nothing", !gd::SetGround(&f, gd::Landing{}) && Near(f.z, feet + 20.0f));
    Check("fall: begun under the feet: at the feet, landed", gd::Begin(feet - 5.0f, feet).landed &&
                                                                 Near(gd::Begin(feet - 5.0f, feet).z, feet));
    Check("drop: names", std::strstr(gd::HeadingName(gd::Heading::View), "view") != nullptr &&
                             std::strstr(gd::FloorName(gd::Floor::Ray), "ray") != nullptr);
}

}  // namespace

// equip-loot (docs/EQUIPMENT-LOOT.md): the new kinds and slots, the equip rules, the stats, the
// sort and the "new" marks, the save's round trip of the new fields.
Item Kept(uint32_t id, int32_t type, Stat stat, float value, Rarity r = Rarity::Rare) {
    Item item = Make(id, Kind::Taken, r, stat, value);
    item.type = type;
    item.name = "enemy's spear";
    item.augment = "Taken";
    return item;
}
Item Charm(uint32_t id, Stat stat, float value, Rarity r = Rarity::Rare) {
    Item item = Make(id, Kind::Charm, r, stat, value);
    item.name = "Iron charm";
    item.augment = "Charm";
    return item;
}

void TestEquipLoot() {
    // Slots.
    Inventory inv;
    Item old;
    Check("loot slots: a kept weapon goes on the back", SlotOfItem(Kept(1, 15, Stat::TakenHit, 0.1f)) == Slot::Back);
    Item typeless = Kept(2, 0, Stat::TakenHit, 0.1f);
    Check("loot slots: a kept weapon with no type is not worn",
          SlotOfItem(typeless) == Slot::Count && Refusal(typeless, -1) != nullptr);
    Equip(inv, Charm(3, Stat::Defence, 0.1f), &old);
    Equip(inv, Charm(4, Stat::Defence, 0.05f), &old);
    Equip(inv, Charm(5, Stat::ResolveGain, 0.2f), &old);
    Check("loot slots: three charms fill the three slots", !old.Valid() && inv.In(Slot::Charm1).id == 3 &&
                                                               inv.In(Slot::Charm2).id == 4 && inv.In(Slot::Charm3).id == 5);
    Check("loot slots: a fourth goes to the first", SlotFor(inv, Charm(6, Stat::Defence, 0.1f)) == Slot::Charm1);
    Equip(inv, Charm(6, Stat::Defence, 0.1f), &old);
    Check("loot slots: and gives back the first", old.id == 3 && inv.In(Slot::Charm1).id == 6);
    Check("loot slots: a charm fits any charm slot, nothing else",
          FitsSlot(Charm(7, Stat::Defence, 0.1f), Slot::Charm3) && !FitsSlot(Charm(7, Stat::Defence, 0.1f), Slot::Back));
    Check("loot slots: a perk the kind may have", PerkFits(Kind::Charm, Stat::TakenLight) &&
                                                      !PerkFits(Kind::Charm, Stat::KunaiClipSize) &&
                                                      PerkFits(Kind::Taken, Stat::TakenHit) &&
                                                      !PerkFits(Kind::Taken, Stat::Defence) &&
                                                      PerkFits(Kind::Armour, Stat::Defence));

    // The kept weapon's rule: on the back only with one of its type on you.
    const Item spear = Kept(8, 15, Stat::TakenHit, 0.1f);
    const int32_t none[1] = {0};
    const int32_t held[2] = {8, 15};
    Check("loot rule: none on you: refused", TakenRefusal(spear, none, 0) != nullptr &&
                                                 TakenRefusal(spear, nullptr, 0) != nullptr);
    Check("loot rule: another type on you: refused", TakenRefusal(spear, held, 1) != nullptr);
    Check("loot rule: its type on you: it may", TakenRefusal(spear, held, 2) == nullptr);
    Check("loot rule: not a kept weapon: no say", TakenRefusal(Charm(9, Stat::Defence, 0.1f), none, 0) == nullptr);

    // Stats.
    Inventory st;
    Equip(st, Make(10, Kind::Katana, Rarity::Rare, Stat::MeleeDamageScale, 0.1f), &old);
    Item helm = Piece(11, 2);
    helm.stat = Stat::Defence;
    helm.value = 0.1f;
    Equip(st, helm, &old);
    Equip(st, Charm(12, Stat::Defence, 0.15f), &old);
    Equip(st, Charm(13, Stat::MeleeDamageScale, 0.05f), &old);
    Equip(st, Charm(14, Stat::TakenLight, 0.2f), &old);
    Totals t = TotalsOf(st);
    Check("loot stats: the katana's own perk is left out", std::fabs(t.melee - 0.05f) < 1e-6f);
    Check("loot stats: armour and charm Defence add", std::fabs(t.defence - 0.25f) < 1e-6f &&
                                                          std::fabs(DamageTakenScale(t) - 0.75f) < 1e-6f);
    Check("loot stats: damage taken never under x0.5", [] {
        Totals big;
        big.defence = 0.9f;
        return DamageTakenScale(big) == kLeastTakenScale;
    }());
    Check("loot stats: Resolve", ResolveScale(t) == 1.0f);
    Check("loot stats: the charms' floor on top", std::fabs(CharmFloorScale(t, tsv::hitskill::Kind::Normal) - 1.05f) < 1e-6f);
    float hit = 0.0f, mass = 0.0f;
    TakenScales(st, 15, &hit, &mass);
    Check("loot stats: a charm lightens every taken weapon", hit == 1.0f && std::fabs(mass - 0.8f) < 1e-6f);
    Equip(st, Kept(15, 15, Stat::TakenHit, 0.12f), &old);
    TakenScales(st, 15, &hit, &mass);
    Check("loot stats: the back's kept weapon on its own type", std::fabs(hit - 1.12f) < 1e-6f);
    TakenScales(st, 16, &hit, &mass);
    Check("loot stats: not on another type", hit == 1.0f && std::fabs(mass - 0.8f) < 1e-6f);
    Check("loot stats: the back's left out of the totals", TotalsOf(st).takenHit == 0.0f);

    // The inventory: sort, new marks, kept types.
    Inventory bag;
    Stash(bag, Make(20, Kind::Katana, Rarity::Common, Stat::MeleeDamageScale, 0.03f));
    Item rare = Charm(21, Stat::Defence, 0.1f, Rarity::Epic);
    rare.fresh = true;
    Stash(bag, rare);
    Stash(bag, Make(22, Kind::KunaiPouch, Rarity::Rare, Stat::KunaiClipSize, 1));
    Stash(bag, Kept(23, 33, Stat::TakenHit, 0.1f, Rarity::Legendary));
    std::vector<int> o = SortedSatchel(bag, SortBy::Newest);
    Check("loot sort: newest: the new one first, then the last in", o.size() == 4 && o[0] == 1 && o[1] == 3 &&
                                                                         o[2] == 2 && o[3] == 0);
    o = SortedSatchel(bag, SortBy::Rarity);
    Check("loot sort: by rarity, the best first", o[0] == 3 && o[1] == 1 && o[2] == 2 && o[3] == 0);
    o = SortedSatchel(bag, SortBy::Slot);
    Check("loot sort: by slot (katana, pouch, back, charm)", o[0] == 0 && o[1] == 2 && o[2] == 3 && o[3] == 1);
    Check("loot new: counted", FreshCount(bag) == 1);
    Check("loot new: opened, no longer new", MarkSeen(bag, 21) && FreshCount(bag) == 0 && !MarkSeen(bag, 21));
    Check("loot kept: has a mace, not a spear", HasTaken(bag, 33) && !HasTaken(bag, 15));

    // The save: the new fields round trip; a kept weapon with no type is left out.
    Inventory save;
    save.nextId = 40;
    Equip(save, Kept(30, 16, Stat::TakenLight, 0.2f), &old);
    Item c = Charm(31, Stat::ResolveGain, 0.15f);  // in Rare's range (values are clamped to it)
    save.equipped[static_cast<int>(Slot::Charm2)] = c;
    Item armour = Piece(32, 276);
    armour.stat = Stat::Defence;
    armour.value = 0.03f;  // in Common's range
    armour.fresh = true;
    armour.source = static_cast<uint8_t>(Source::Own);
    Stash(save, armour);
    Item k = Kept(33, 33, Stat::TakenHit, 0.1f);
    k.source = static_cast<uint8_t>(Source::Taken);
    Stash(save, k);
    const std::string json = ToJson(save);
    Inventory back;
    std::string error;
    int skipped = -1;
    Check("loot save: reads back", FromJson(json, &back, &error, &skipped) && skipped == 0);
    Check("loot save: the back slot's kept weapon and its type", back.In(Slot::Back).id == 30 &&
                                                                     back.In(Slot::Back).type == 16 &&
                                                                     back.In(Slot::Back).stat == Stat::TakenLight);
    Check("loot save: a charm in the second charm slot", back.In(Slot::Charm2).id == 31 &&
                                                             back.In(Slot::Charm2).stat == Stat::ResolveGain &&
                                                             std::fabs(back.In(Slot::Charm2).value - 0.15f) < 1e-4f);
    Check("loot save: armour's Defence, new, own", back.satchel.size() == 2 && back.satchel[0].stat == Stat::Defence &&
                                                       std::fabs(back.satchel[0].value - 0.03f) < 1e-4f &&
                                                       back.satchel[0].fresh &&
                                                       SourceOfItem(back.satchel[0]) == Source::Own);
    Check("loot save: the kept one's source", SourceOfItem(back.satchel[1]) == Source::Taken && !back.satchel[1].fresh &&
                                                  back.satchel[1].type == 33);
    std::string broken = json;
    const size_t at = broken.find("\"type\": 33");
    if (at != std::string::npos) broken.replace(at, 10, "\"type\": 0");
    Check("loot save: a kept weapon with no type is left out", FromJson(broken, &back, &error, &skipped) &&
                                                                   skipped >= 1 && back.satchel.size() == 1);
    // A file from before (no source, no new, armour with no perks) reads as dropped, seen.
    const std::string before =
        "{ \"version\": 1, \"next_id\": 3, \"equipped\": { \"chest\": 1 }, \"satchel\": [ 2 ], \"items\": [\n"
        "  { \"id\": 1, \"kind\": \"armour\", \"augment\": \"ChestSakai\", \"name\": \"x\", \"rarity\": \"Common\", "
        "\"level\": 20, \"gear_kind\": 276, \"perks\": [] },\n"
        "  { \"id\": 2, \"kind\": \"katana\", \"augment\": \"MeleeStone\", \"name\": \"\", \"rarity\": \"Rare\", "
        "\"level\": 40, \"perks\": [ { \"stat\": \"MeleeDamageScale\", \"value\": 0.09 } ] } ] }";
    Check("loot save: a file from before reads", FromJson(before, &back, &error, &skipped) && skipped == 0 &&
                                                     back.In(Slot::Chest).id == 1 &&
                                                     back.In(Slot::Chest).stat == Stat::None &&
                                                     back.satchel.size() == 1 && !back.satchel[0].fresh &&
                                                     SourceOfItem(back.satchel[0]) == Source::Dropped);
    Check("loot names: the page's", DisplayName(Kept(1, 15, Stat::TakenHit, 0.1f)) == "Rare enemy's spear" &&
                                        DisplayName(Charm(1, Stat::Defence, 0.1f)) == "Rare Iron charm" &&
                                        DisplayName(Make(1, Kind::KunaiPouch, Rarity::Common, Stat::KunaiClipSize, 1)) ==
                                            "Common kunai pouch");
}

// --- Equipment v2 (perks.txt; docs/MACRO-LOOP.md 4): perks by rarity, the perk table, the save --

// A piece of `kind` at `rarity` with its primary perk rolled as a drop's (RollKind; a charm and a
// kept weapon as Loot.h makes them), then its secondaries (RollExtraPerks).
Item Rolled(Rng& rng, Kind kind, Rarity rarity, uint32_t id) {
    Item item;
    if (kind == Kind::Charm || kind == Kind::Taken) {
        item.id = id;
        item.kind = kind;
        item.rarity = rarity;
        item.level = 40;
        Stat pool[kMostPerks];
        const int n = PerksOf(kind, pool);
        item.stat = pool[rng.Below(n)];
        item.value = RollPerkValue(rng, item.stat, rarity);
        if (kind == Kind::Taken) item.type = 15;
    } else {
        item = RollKind(rng, hk::Kind::Normal, kind, rarity, id, kFromAll);
        item.rarity = rarity;  // (armour's rarity is its look's: asked again)
        if (kind == Kind::Armour) item.value = ClampPerk(item.stat, rarity, item.value);
    }
    RollExtraPerks(rng, &item);
    return item;
}

void TestPerksV2() {
    Check("v2: perks by rarity 1/1/2/2/3", PerksFor(Rarity::Common) == 1 && PerksFor(Rarity::Uncommon) == 1 &&
                                              PerksFor(Rarity::Rare) == 2 && PerksFor(Rarity::Epic) == 2 &&
                                              PerksFor(Rarity::Legendary) == 3);
    Check("v2: the table in order", PerkTableInOrder());
    Check("v2: the v1 stats", V1Stat(Stat::TakenLight) && !V1Stat(Stat::Quiet) && kV1Stats == 10);
    for (int i = 1; i < kStats; ++i) {
        const Stat s = static_cast<Stat>(i);
        for (int r = 0; r < kRarities; ++r) {
            const Range now = PerkRange(s, static_cast<Rarity>(r));
            Check("v2 table: low <= high", now.low <= now.high);
            if (r > 0) {
                const Range before = PerkRange(s, static_cast<Rarity>(r - 1));
                Check("v2 table: a better tier is never worse", now.low >= before.low && now.high >= before.high);
            }
        }
        Check("v2 table: a name each", std::string(StatName(s)) != "None");
    }
    Check("v2 table: the plan's numbers", PerkRange(Stat::Quiet, Rarity::Common).low == 0.04f &&
                                              PerkRange(Stat::Quiet, Rarity::Legendary).high == 0.20f &&
                                              PerkRange(Stat::Opening, Rarity::Rare).low == 0.6f &&
                                              PerkRange(Stat::Swift, Rarity::Legendary).high == 15.0f &&
                                              PerkRange(Stat::Plunder, Rarity::Epic).low == 0.20f);
    // The rolls: every kind at every rarity, many seeds.
    const Kind kinds[] = {Kind::KunaiPouch, Kind::SmokePouch, Kind::Katana, Kind::Armour, Kind::Taken, Kind::Charm};
    bool counts = true, primaryV1 = true, fits = true, distinct = true, inRange = true, commandEpic = true;
    int seen[kStats] = {};
    int threes = 0;
    Rng rng(4242);
    for (int round = 0; round < 300; ++round) {
        for (const Kind kind : kinds) {
            for (int r = 0; r < kRarities; ++r) {
                const Rarity rarity = static_cast<Rarity>(r);
                const Item item = Rolled(rng, kind, rarity, 1);
                const int n = PerkCount(item);
                Stat pool[kStats];
                Item primaryOnly = item;
                primaryOnly.extras = 0;
                const int most = 1 + SecondaryPool(primaryOnly, pool);
                const int want = PerksFor(rarity) < most ? PerksFor(rarity) : most;
                counts = counts && n == want;
                threes += n == 3 ? 1 : 0;
                primaryV1 = primaryV1 && V1Stat(item.stat) && PerkFits(kind, item.stat);
                for (int i = 0; i < n; ++i) {
                    const Perk p = PerkAt(item, i);
                    ++seen[static_cast<int>(p.stat)];
                    const Range range = PerkRange(p.stat, rarity);
                    inRange = inRange && p.value >= range.low - 1e-6f && p.value <= range.high + 1e-6f;
                    if (i > 0) fits = fits && SecondaryFits(item, p.stat);
                    for (int k = 0; k < i; ++k) distinct = distinct && PerkAt(item, k).stat != p.stat;
                    if (p.stat == Stat::Command) commandEpic = commandEpic && rarity >= Rarity::Epic && p.value == 1.0f;
                }
            }
        }
    }
    Check("v2 rolls: the count by rarity (fewer only where the kind has no more)", counts);
    Check("v2 rolls: some legendaries carry three", threes > 0);
    Check("v2 rolls: the primary is always a v1 stat of its kind", primaryV1);
    Check("v2 rolls: every secondary fits its kind, slot and rarity", fits);
    Check("v2 rolls: never a stat twice", distinct);
    Check("v2 rolls: values in their rarity's range", inRange);
    Check("v2 rolls: Command only on an Epic or Legendary, +1", commandEpic);
    bool everyNew = true;
    for (int i = kV1Stats; i < kStats; ++i) everyNew = everyNew && seen[i] > 0;
    Check("v2 rolls: every new perk turns up", everyNew);
    // Where they may go.
    Item katana = Make(1, Kind::Katana, Rarity::Rare, Stat::MeleeDamageScale, 0.09f);
    Item pouch = Make(2, Kind::KunaiPouch, Rarity::Legendary, Stat::KunaiClipSize, 3.0f);
    Item helm;
    helm.id = 3;
    helm.kind = Kind::Armour;
    helm.gearKind = 0;  // a helmet
    helm.rarity = Rarity::Epic;
    helm.stat = Stat::Defence;
    helm.value = 0.12f;
    Item chest = helm;
    chest.gearKind = kChestSamurai;
    Check("v2 fits: a katana's Opening and parry window", SecondaryFits(katana, Stat::Opening) &&
                                                             SecondaryFits(katana, Stat::ParryWindow) &&
                                                             !SecondaryFits(katana, Stat::Quiet));
    Check("v2 fits: a pouch's Muffled only", SecondaryFits(pouch, Stat::Muffled) && !SecondaryFits(pouch, Stat::Opening) &&
                                                 !SecondaryFits(pouch, Stat::KunaiClipSize));
    Check("v2 fits: Rally on a helmet, not a chest", SecondaryFits(helm, Stat::Rally) && !SecondaryFits(chest, Stat::Rally));
    Check("v2 fits: Healing and Command on a chest, not a helmet", SecondaryFits(chest, Stat::Healing) &&
                                                                       SecondaryFits(chest, Stat::Command) &&
                                                                       !SecondaryFits(helm, Stat::Healing));
    Item rareChest = chest;
    rareChest.rarity = Rarity::Rare;
    Check("v2 fits: no Command below Epic", !SecondaryFits(rareChest, Stat::Command));
    Rng prng(7);
    RollExtraPerks(prng, &pouch);
    Check("v2 rolls: a legendary pouch: its clip and Muffled (no third fits)",
          PerkCount(pouch) == 2 && pouch.extra[0].stat == Stat::Muffled);
    // Masamune's Edge: its major perk fixed, two rolled.
    Rng lrng(99);
    Item edge = RollKind(lrng, hk::Kind::Boss, Kind::Katana, Rarity::Legendary, 5);
    RollExtraPerks(lrng, &edge);
    Check("v2 rolls: Masamune's Edge: DoubleDamageChance and two more", edge.stat == Stat::DoubleDamageChance &&
                                                                          PerkCount(edge) == 3 && MajorLocked(edge, 0) &&
                                                                          !MajorLocked(edge, 1));
    // Deterministic: the same seed rolls the same piece.
    Rng a(1234), b(1234);
    const Item x = Rolled(a, Kind::Charm, Rarity::Legendary, 9), y = Rolled(b, Kind::Charm, Rarity::Legendary, 9);
    Check("v2 rolls: the same seed, the same perks", PerksLog(x) == PerksLog(y) && !PerksLog(x).empty());
    // The log names every perk.
    Item two = katana;
    two.extra[0] = {Stat::Opening, 0.6f};
    two.extras = 1;
    Check("v2 describe: every perk", Describe(two).find("MeleeDamageScale +9.0%, Opening +0.6 s") != std::string::npos);
    // perks.txt.
    Check("v2 switch: on with no file or text", PerksSwitchOn("") && PerksSwitchOn("on\n") && PerksSwitchOn("# off\n"));
    Check("v2 switch: off", !PerksSwitchOn("off\n") && !PerksSwitchOn("  OFF  "));
}

// The effects: every perk of every worn piece, the katana's hit perks per strike.
void TestPerkEffects() {
    Inventory inv;
    Item katana = Make(1, Kind::Katana, Rarity::Legendary, Stat::MeleeDamageScale, 0.10f);
    katana.extra[0] = {Stat::DamageVsOniScale, 0.20f};
    katana.extra[1] = {Stat::ParryWindow, 0.15f};
    katana.extras = 2;
    Item old;
    Equip(inv, katana, &old);
    Check("v2 floor: melee and Oni multiply on an Oni", std::fabs(FloorScale(katana, hk::Kind::Oni, 1.0f) - 1.1f * 1.2f) < 1e-5f);
    Check("v2 floor: melee alone on a normal", std::fabs(FloorScale(katana, hk::Kind::Normal, 1.0f) - 1.1f) < 1e-5f);
    Item charm;
    charm.id = 2;
    charm.kind = Kind::Charm;
    charm.rarity = Rarity::Legendary;
    charm.stat = Stat::Defence;
    charm.value = 0.15f;
    charm.extra[0] = {Stat::Quiet, 0.20f};
    charm.extra[1] = {Stat::Healing, 0.20f};
    charm.extras = 2;
    Equip(inv, charm, &old);
    Item chest;
    chest.id = 3;
    chest.kind = Kind::Armour;
    chest.gearKind = kChestSamurai;
    chest.rarity = Rarity::Epic;
    chest.stat = Stat::Defence;
    chest.value = 0.11f;
    chest.extra[0] = {Stat::Quiet, 0.16f};
    chest.extra[1] = {Stat::Command, 1.0f};
    chest.extras = 2;
    Equip(inv, chest, &old);
    const Totals t = TotalsOf(inv);
    Check("v2 totals: the katana's hit perks are not the charms'", t.melee == 0.0f && t.oni == 0.0f);
    Check("v2 totals: the katana's parry window counts", std::fabs(t.parry - 0.15f) < 1e-6f);
    Check("v2 totals: Defence from both", std::fabs(t.defence - 0.26f) < 1e-6f);
    Check("v2 totals: Quiet summed", std::fabs(t.quiet - 0.36f) < 1e-6f);
    Check("v2 totals: healing, command", std::fabs(t.healing - 0.20f) < 1e-6f && CommandOf(t) == 1);
    Check("v2 quiet: the noticing x0.64", std::fabs(QuietScale(t) - 0.64f) < 1e-6f);
    Totals loud;
    loud.quiet = 2.0f;
    loud.command = 5.0f;
    Check("v2 quiet: at most half", QuietScale(loud) == 0.5f && QuietScale(Totals{}) == 1.0f);
    Check("v2 command: at most +2 from gear", CommandOf(loud) == 2);
    StatPush rules[3];
    const int n = GearStatRules(t, rules);
    Check("v2 stats: healing plus, parry times", n == 2 && rules[0].id == kHealingStat && rules[0].op == '+' &&
                                                     std::fabs(rules[0].value - 0.20f) < 1e-6f && rules[1].id == kParryWindowStat &&
                                                     rules[1].op == 'x' && std::fabs(rules[1].value - 1.15f) < 1e-6f);
    Totals big;
    big.healing = 3.0f;
    big.dodge = 3.0f;
    const int m = GearStatRules(big, rules);
    Check("v2 stats: held to their ceilings", m == 2 && rules[0].value == kMostHealing && rules[1].id == kDodgeWindowStat &&
                                                  rules[1].value == 1.0f + kMostWindow);
    Check("v2 stats: none worn, none pushed", GearStatRules(Totals{}, rules) == 0);
    // A kept weapon on the back: both of its perks act on its type.
    Item spear;
    spear.id = 4;
    spear.kind = Kind::Taken;
    spear.rarity = Rarity::Rare;
    spear.type = 15;
    spear.stat = Stat::TakenHit;
    spear.value = 0.10f;
    spear.extra[0] = {Stat::TakenLight, 0.12f};
    spear.extras = 1;
    Inventory backInv;
    Equip(backInv, spear, &old);
    float hit = 0.0f, mass = 0.0f;
    TakenScales(backInv, 15, &hit, &mass);
    Check("v2 taken: its hit and weight", std::fabs(hit - 1.10f) < 1e-6f && std::fabs(mass - 0.88f) < 1e-6f);
}

// The save: still version 1, the extras as perks[1..], each bad one dropped alone.
void TestSaveV2() {
    Inventory inv;
    inv.nextId = 20;
    Item k = Make(7, Kind::Katana, Rarity::Legendary, Stat::DoubleDamageChance, 0.20f);
    k.augment = "MeleeCrit";
    k.name = "Masamune's Edge";
    k.extra[0] = {Stat::Opening, 1.0f};
    k.extra[1] = {Stat::MeleeDamageScale, 0.14f};
    k.extras = 2;
    k.level = 62;
    k.baseLevel = 52;
    k.upgrades = 2;
    k.rerolls = 3;
    Item old;
    Equip(inv, k, &old);
    Item c;
    c.id = 8;
    c.kind = Kind::Charm;
    c.rarity = Rarity::Rare;
    c.level = 40;
    c.stat = Stat::ResolveGain;
    c.value = 0.15f;
    c.extra[0] = {Stat::Plunder, 0.15f};
    c.extras = 1;
    c.augment = "Charm";
    c.name = "Resolve charm";
    Stash(inv, c);
    inv.stock[static_cast<int>(Material::Supplies)] = 140;
    inv.stock[static_cast<int>(Material::Steel)] = 3;
    const std::string text = ToJson(inv);
    Check("v2 save: still version 1", text.find("\"version\": 1") != std::string::npos);
    Check("v2 save: three perks written", text.find("\"Opening\"") != std::string::npos &&
                                              text.find("\"DoubleDamageChance\"") < text.find("\"Opening\""));
    Check("v2 save: the marks and the stock", text.find("\"base_level\": 52, \"upgrades\": 2,") != std::string::npos &&
                                                  text.find("\"rerolls\": 3,") != std::string::npos &&
                                                  text.find("\"stock\": { \"supplies\": 140, \"steel\": 3 }") != std::string::npos);
    Inventory back;
    std::string error;
    int skipped = -1, dropped = -1;
    Check("v2 save: reads back", FromJson(text, &back, &error, &skipped, &dropped) && skipped == 0 && dropped == 0);
    const Item& kb = back.In(Slot::Katana);
    Check("v2 save: three perks back, in place", PerkCount(kb) == 3 && kb.stat == Stat::DoubleDamageChance &&
                                                     kb.extra[0].stat == Stat::Opening && kb.extra[1].stat == Stat::MeleeDamageScale);
    Check("v2 save: the marks back", kb.baseLevel == 52 && kb.upgrades == 2 && kb.rerolls == 3 && kb.level == 62);
    Check("v2 save: the stock back", back.stock[static_cast<int>(Material::Supplies)] == 140 &&
                                         back.stock[static_cast<int>(Material::Steel)] == 3 &&
                                         back.stock[static_cast<int>(Material::Gold)] == 0);
    Check("v2 save: the same text again", ToJson(back) == text);
    // An older build's read: perks[0] only, by the v1 names (the stats before equipment v2) and its
    // kind's list; every item's first perk must pass it, and the version stays 1.
    {
        tsv::json::Value root;
        std::string why;
        bool parsed = tsv::json::Parse(text, &root, &why);
        bool oldOk = parsed && root["items"].items.size() == 2;
        for (const tsv::json::Value& v : root["items"].items) {
            const tsv::json::Value& first = v["perks"].items.empty() ? v["perks"] : v["perks"].items[0];
            bool v1 = false;
            Kind kind = Kind::Katana;
            for (int i = 0; i < kKinds; ++i) {
                if (v["kind"].text == KindKey(static_cast<Kind>(i))) kind = static_cast<Kind>(i);
            }
            for (int i = 1; i < kV1Stats; ++i) {
                if (first["stat"].text == StatName(static_cast<Stat>(i)) && PerkFits(kind, static_cast<Stat>(i))) v1 = true;
            }
            oldOk = oldOk && v1;
        }
        Check("v2 save: an older build reads every first perk", oldOk);
    }
    // A v1-era file (one perk, no marks, no stock) reads as before.
    const std::string v1 =
        "{ \"version\": 1, \"next_id\": 5, \"equipped\": { \"katana\": 3 }, \"satchel\": [ 4 ],\n"
        "  \"items\": [ { \"id\": 3, \"kind\": \"katana\", \"augment\": \"MeleeStone\", \"rarity\": \"Rare\", \"level\": 47,\n"
        "    \"perks\": [ { \"stat\": \"MeleeDamageScale\", \"value\": 0.0940 } ] },\n"
        "    { \"id\": 4, \"kind\": \"kunai_pouch\", \"augment\": \"Kunai\", \"rarity\": \"Common\", \"level\": 20,\n"
        "    \"perks\": [ { \"stat\": \"KunaiClipSize\", \"value\": 1 } ] } ] }\n";
    Check("v2 save: a v1-era file reads", FromJson(v1, &back, &error, &skipped, &dropped) && skipped == 0 && dropped == 0 &&
                                              PerkCount(back.In(Slot::Katana)) == 1 && back.In(Slot::Katana).upgrades == 0 &&
                                              BaseLevelOf(back.In(Slot::Katana)) == 47 && back.satchel.size() == 1);
    // A bad secondary is dropped alone; the item stays.
    const std::string bad =
        "{ \"version\": 1, \"next_id\": 9, \"equipped\": {}, \"satchel\": [ 3, 4, 5 ],\n"
        "  \"items\": [ { \"id\": 3, \"kind\": \"katana\", \"augment\": \"MeleeStone\", \"rarity\": \"Rare\", \"level\": 47,\n"
        "    \"perks\": [ { \"stat\": \"MeleeDamageScale\", \"value\": 0.09 }, { \"stat\": \"KunaiClipSize\", \"value\": 2 } ] },\n"
        "    { \"id\": 4, \"kind\": \"katana\", \"augment\": \"MeleeStone\", \"rarity\": \"Rare\", \"level\": 47,\n"
        "    \"perks\": [ { \"stat\": \"MeleeDamageScale\", \"value\": 0.09 }, { \"stat\": \"MeleeDamageScale\", \"value\": 0.1 },"
        " { \"stat\": \"Opening\", \"value\": 9 }, { \"stat\": \"ParryWindow\", \"value\": 0.08 } ] },\n"
        "    { \"id\": 5, \"kind\": \"charm\", \"augment\": \"Charm\", \"rarity\": \"Rare\", \"level\": 47,\n"
        "    \"perks\": [ { \"stat\": \"Defence\", \"value\": 0.08 }, { \"stat\": \"Command\", \"value\": 1 },"
        " { \"stat\": \"Nonsense\", \"value\": 1 } ] } ] }\n";
    Check("v2 save: bad secondaries dropped, the items kept", FromJson(bad, &back, &error, &skipped, &dropped) && skipped == 0 &&
                                                               back.satchel.size() == 3 && dropped == 5);
    Check("v2 save: a clip on a katana dropped", PerkCount(back.satchel[0]) == 1);
    Check("v2 save: a repeat dropped, the next kept and clamped, the rarity's count kept",
          PerkCount(back.satchel[1]) == 2 && back.satchel[1].extra[0].stat == Stat::Opening &&
              back.satchel[1].extra[0].value == 0.6f);
    Check("v2 save: Command below Epic and an unknown stat dropped", PerkCount(back.satchel[2]) == 1);
    // A new stat as the first perk: the item makes no sense (an older build would refuse it too).
    const std::string newFirst =
        "{ \"version\": 1, \"next_id\": 9, \"equipped\": {}, \"satchel\": [ 3 ],\n"
        "  \"items\": [ { \"id\": 3, \"kind\": \"charm\", \"augment\": \"Charm\", \"rarity\": \"Rare\", \"level\": 47,\n"
        "    \"perks\": [ { \"stat\": \"Quiet\", \"value\": 0.1 } ] } ] }\n";
    // (two: the item, and the satchel's id that names nothing now)
    Check("v2 save: a new stat first is refused", FromJson(newFirst, &back, &error, &skipped) && skipped == 2 && back.satchel.empty());
    // The stock: held to its range; a base Ki over the level put back.
    const std::string odd =
        "{ \"version\": 1, \"next_id\": 9, \"equipped\": {}, \"satchel\": [ 3 ], \"stock\": { \"supplies\": -5, \"gold\": 99999999 },\n"
        "  \"items\": [ { \"id\": 3, \"kind\": \"katana\", \"augment\": \"MeleeStone\", \"rarity\": \"Rare\", \"level\": 47,\n"
        "    \"upgrades\": 1, \"base_level\": 90, \"perks\": [ { \"stat\": \"MeleeDamageScale\", \"value\": 0.09 } ] } ] }\n";
    Check("v2 save: odd numbers held", FromJson(odd, &back, &error) && back.stock[static_cast<int>(Material::Supplies)] == 0 &&
                                           back.stock[static_cast<int>(Material::Gold)] == kMostStock &&
                                           back.satchel[0].baseLevel == 47);
}

// The smith's work (GearForge.h).
void TestForge() {
    namespace fg = tsv::forge;
    Item k = Make(1, Kind::Katana, Rarity::Rare, Stat::MeleeDamageScale, 0.09f);
    k.level = 52;
    k.extra[0] = {Stat::Opening, 0.6f};
    k.extras = 1;
    fg::Cost up = fg::UpgradeCost(k);
    Check("forge: Ki 52's upgrade: 36 Supplies, 2 Steel", up[Material::Supplies] == 36 && up[Material::Steel] == 2 &&
                                                              fg::CostText(up) == "36 Supplies, 2 Steel");
    Check("forge: the materials by kind", fg::MaterialOf(k) == Material::Steel &&
                                              fg::MaterialOf(Make(2, Kind::KunaiPouch, Rarity::Common, Stat::KunaiClipSize, 1)) ==
                                                  Material::Cloth);
    Item silk;
    silk.kind = Kind::Armour;
    silk.rarity = Rarity::Epic;
    Item leather = silk;
    leather.rarity = Rarity::Rare;
    Item gold;
    gold.kind = Kind::Charm;
    gold.rarity = Rarity::Legendary;
    Check("forge: armour Leather then Silk, a legendary charm Gold",
          fg::MaterialOf(silk) == Material::Silk && fg::MaterialOf(leather) == Material::Leather &&
              fg::MaterialOf(gold) == Material::Gold);
    Item u = k;
    Check("forge: upgrade +5", fg::Upgrade(&u, 120) && u.level == 57 && u.baseLevel == 52 && u.upgrades == 1);
    for (int i = 0; i < 10; ++i) fg::Upgrade(&u, 120);
    Check("forge: at most +30 over the drop", u.level == 82 && u.upgrades == 6 && fg::UpgradeRefusal(u, 120) != nullptr);
    Item capped = k;
    Check("forge: the chapter cap stops it", fg::Upgrade(&capped, 55) && capped.level == 55 && !fg::Upgrade(&capped, 55) &&
                                                 capped.level == 55 &&
                                                 std::string(fg::UpgradeRefusal(capped, 55)).find("cap") != std::string::npos);
    Item top = k;
    top.level = 118;
    top.baseLevel = 100;
    Check("forge: never past 120", fg::Upgrade(&top, 120) && top.level == 120 && fg::UpgradeRefusal(top, 120) != nullptr);
    // Reroll costs: doubling, Gold at Epic and up, the value at half.
    Item r = k;
    Check("forge: a Rare's reroll 120 Supplies", fg::RerollCost(r)[Material::Supplies] == 120 &&
                                                     fg::RerollCost(r)[Material::Gold] == 0 &&
                                                     fg::RerollCost(r, true)[Material::Supplies] == 60);
    r.rerolls = 2;
    Check("forge: doubling with each reroll", fg::RerollCost(r)[Material::Supplies] == 480);
    r.rerolls = 500;
    Check("forge: the doubling stops", fg::RerollCost(r)[Material::Supplies] == 120 * 1024);
    Item e = k;
    e.rarity = Rarity::Epic;
    Check("forge: an Epic's reroll asks 1 Gold", fg::RerollCost(e)[Material::Gold] == 1 && fg::RerollCost(e, true)[Material::Gold] == 1);
    // Rerolls: never a duplicate, the primary a v1 stat, the major fixed.
    Rng rng(77);
    bool primaryOk = true, secondaryOk = true;
    for (int i = 0; i < 200; ++i) {
        Item p = k;
        p.rerolls = 0;
        fg::Reroll(rng, &p, 0, false);
        primaryOk = primaryOk && V1Stat(p.stat) && PerkFits(Kind::Katana, p.stat) && p.stat != Stat::MeleeDamageScale &&
                    p.stat != p.extra[0].stat && p.rerolls == 1;
        Item q = k;
        fg::Reroll(rng, &q, 1, false);
        secondaryOk = secondaryOk && q.extra[0].stat != Stat::Opening && q.extra[0].stat != q.stat &&
                      SecondaryFits(q, q.extra[0].stat) && q.stat == Stat::MeleeDamageScale && q.value == 0.09f;
        const Range range = PerkRange(q.extra[0].stat, q.rarity);
        secondaryOk = secondaryOk && q.extra[0].value >= range.low && q.extra[0].value <= range.high;
    }
    Check("forge: the primary rerolls among its kind's v1 stats, never a repeat", primaryOk);
    Check("forge: a secondary rerolls alone, never a repeat, in range", secondaryOk);
    Item v = k;
    Check("forge: a value reroll keeps the stat", fg::Reroll(rng, &v, 0, true) && v.stat == Stat::MeleeDamageScale &&
                                                      v.value >= 0.08f && v.value <= 0.11f && v.rerolls == 1);
    Check("forge: Opening's value is fixed per rarity", fg::RerollRefusal(k, 1, true) != nullptr);
    Item edge = Make(3, Kind::Katana, Rarity::Legendary, Stat::DoubleDamageChance, 0.2f);
    edge.augment = kLegendaryKatana;
    edge.extra[0] = {Stat::Opening, 1.0f};
    edge.extras = 1;
    Check("forge: a legendary's major perk is fixed", fg::RerollRefusal(edge, 0, false) != nullptr &&
                                                          fg::RerollRefusal(edge, 0, true) != nullptr &&
                                                          fg::RerollRefusal(edge, 1, false) == nullptr);
    Item pouch = Make(4, Kind::KunaiPouch, Rarity::Common, Stat::KunaiClipSize, 0.0f);
    Check("forge: a pouch's clip has no other stat, its value may", fg::RerollRefusal(pouch, 0, false) != nullptr &&
                                                                        fg::RerollRefusal(pouch, 0, true) == nullptr);
    Check("forge: no such perk", fg::RerollRefusal(k, 2, false) != nullptr && !fg::Reroll(rng, &pouch, 0, false));
    // Salvage.
    const fg::Cost y = fg::SalvageYield(k, 0.0f), y3 = fg::SalvageYield(k, 0.99f);
    Check("forge: salvage: Supplies by rarity, 1 to 3 of its material",
          y[Material::Supplies] == 15 && y[Material::Steel] == 1 && y3[Material::Steel] == 3);
    Check("forge: never a worn piece, never your own outfit", fg::SalvageRefusal(k, true) != nullptr &&
                                                                  fg::SalvageRefusal(k, false) == nullptr);
    Item own = silk;
    own.id = 9;
    own.own = true;
    Check("forge: your own outfit stays", fg::SalvageRefusal(own, false) != nullptr);
    // The ledger: all or nothing; held to its most.
    int stock[kMaterials] = {};
    stock[static_cast<int>(Material::Supplies)] = 40;
    stock[static_cast<int>(Material::Steel)] = 1;
    Check("forge: short: nothing taken", !fg::PayFrom(stock, up) && stock[static_cast<int>(Material::Supplies)] == 40);
    fg::Purse purse;
    for (int m = 0; m < kMaterials; ++m) purse.have[m] = stock[m];
    Check("forge: what is short", fg::ShortText(purse, up) == "1 Steel" && !purse.Covers(up));
    fg::GiveTo(stock, y3);
    Check("forge: salvage fills it, then it pays", fg::PayFrom(stock, up) && stock[static_cast<int>(Material::Supplies)] == 19 &&
                                                       stock[static_cast<int>(Material::Steel)] == 2);
    fg::Cost lots;
    lots[Material::Gold] = kMostStock;
    fg::GiveTo(stock, lots);
    fg::GiveTo(stock, lots);
    Check("forge: held to its most", stock[static_cast<int>(Material::Gold)] == kMostStock);
}

int main() {
    TestSwitch();
    TestEquipLoot();
    TestArmourRolls();
    TestArmourSlots();
    TestArmourLook();
    TestArmourSave();
    TestRolls();
    TestPerkRanges();
    TestSave();
    TestSlots();
    TestSatchel();
    TestRefusal();
    TestMenuActions();
    TestCounts();
    TestFloor();
    TestRelease();
    TestLook();
    TestMenuDrop();
    TestPerksV2();
    TestPerkEffects();
    TestSaveV2();
    TestForge();
    std::printf("gear_selftest: %d checks, %d failures\n", g_checks, g_failures);
    return g_failures == 0 ? 0 : 1;
}
