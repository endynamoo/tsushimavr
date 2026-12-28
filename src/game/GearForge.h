#pragma once

// Equipment v2: the smith's work on the mod's gear (perks.txt; docs/MACRO-LOOP.md 4.6). The owner,
// 2026-12-18: "give a way for a player to reroll requipment or upgrade it to increase its key.
// Meaning we need perk systems and stats so we can manipulate them and add them to weapons you
// collect in the world. While resources to make the equipment is farmed from villages."
//
//   Upgrade       Ki +5, up to the chapter's gear cap and at most +30 over the Ki it dropped at
//   Reroll        one chosen perk becomes a new stat (its kind's, never one the item has) with a
//                 new value in its rarity's range; the others stay. A primary perk rerolls among the
//                 v1 stats only (an older build reads perks[0]); a Legendary's major perk is fixed
//   Reroll value  one perk's value rolled again, the same stat
//   Salvage       the item is broken down into materials (never a worn one; the page asks twice)
//
// The costs are paid in materials (Gear.h Material: the game's own craft kinds). What pays is the
// game side's (GearGame.h ForgeBank): the mod's own ledger in the gear save until the game's counts
// can be paid from (the craft bank, WP0-A / WP4). Every number is docs/MACRO-LOOP.md 4.6's [guess],
// to be tuned in the headset. No game or Windows code: gear_selftest.

#include <cstdint>
#include <string>

#include "game/Gear.h"

namespace tsv::forge {

using gear::Item;
using gear::kMaterials;
using gear::Material;

inline constexpr int kUpgradeStep = 5;        // Ki per upgrade
inline constexpr int kMostOverBase = 30;      // Ki at most over the drop's (six steps)
inline constexpr int kMostDoublings = 10;     // the reroll cost stops doubling here (x1024)

// What the work costs, or what salvage gives: a count per material.
struct Cost {
    int n[kMaterials] = {};
    int& operator[](Material m) { return n[static_cast<int>(m)]; }
    int operator[](Material m) const { return n[static_cast<int>(m)]; }
    bool Empty() const {
        for (const int v : n) {
            if (v > 0) return false;
        }
        return true;
    }
};

// What a purse holds (the ledger's stock, or the game's counts through a craft bank).
struct Purse {
    int have[kMaterials] = {};
    bool Covers(const Cost& c) const {
        for (int m = 0; m < kMaterials; ++m) {
            if (c.n[m] > 0 && have[m] < c.n[m]) return false;
        }
        return true;
    }
};

// "36 Supplies, 2 Steel" ("nothing" when empty).
inline std::string CostText(const Cost& c) {
    std::string out;
    for (int m = 0; m < kMaterials; ++m) {
        if (c.n[m] <= 0) continue;
        out += (out.empty() ? "" : ", ") + std::to_string(c.n[m]) + " " + gear::MaterialName(static_cast<Material>(m));
    }
    return out.empty() ? std::string("nothing") : out;
}

// What a purse lacks for a cost ("12 Supplies, 1 Steel"; "" when it covers it).
inline std::string ShortText(const Purse& p, const Cost& c) {
    Cost lack;
    for (int m = 0; m < kMaterials; ++m) lack.n[m] = c.n[m] > p.have[m] ? c.n[m] - p.have[m] : 0;
    return lack.Empty() ? std::string() : CostText(lack);
}

// The ledger's own arithmetic (Gear.h Inventory::stock): pay (false, nothing taken, when short)
// and receive (each count held to kMostStock).
inline bool PayFrom(int stock[kMaterials], const Cost& c) {
    for (int m = 0; m < kMaterials; ++m) {
        if (c.n[m] > 0 && stock[m] < c.n[m]) return false;
    }
    for (int m = 0; m < kMaterials; ++m) {
        if (c.n[m] > 0) stock[m] -= c.n[m];
    }
    return true;
}
inline void GiveTo(int stock[kMaterials], const Cost& c) {
    for (int m = 0; m < kMaterials; ++m) {
        if (c.n[m] <= 0) continue;
        const long long v = static_cast<long long>(stock[m]) + c.n[m];
        stock[m] = v > gear::kMostStock ? gear::kMostStock : static_cast<int>(v);
    }
}

// A trade in one step (the trader's shelf and swaps, Dialogue.h): `pay` out and `get` in, both or neither.
// nullptr: done. Else why not, and nothing moved: too little to pay with, or no room for what comes (the
// count would be cut at kMostStock, and that part paid for nothing).
inline const char* Exchange(int stock[kMaterials], const Cost& pay, const Cost& get) {
    for (int m = 0; m < kMaterials; ++m) {
        const int out = pay.n[m] > 0 ? pay.n[m] : 0, in = get.n[m] > 0 ? get.n[m] : 0;
        if (stock[m] < out) return "you have too little to pay with";
        if (static_cast<long long>(stock[m]) - out + in > gear::kMostStock) return "you can carry no more of it";
    }
    PayFrom(stock, pay);
    GiveTo(stock, get);
    return nullptr;
}

// --- Through a bank that may say no --------------------------------------------------------------
//
// The game's own counts (the craft bank, CraftBank.h Adjust) can refuse a kind, a full count or one the
// player never had, and may have moved part of it before it says so. So a gift or a trade is only done
// when all of it is; else what moved is found by reading again, and put back.
//   read(Purse*)  what is there now; false: not known
//   give(Cost), take(Cost)  false: not, or not all of it
struct Moved {
    const char* why = nullptr;  // nullptr: done, all of it. Else a few plain words, and nothing changed hands
    bool back = true;           // ... unless this is false: what had moved could not be put back
};
template <typename Read, typename Give, typename Take>
inline bool PutBack(const Purse& before, Read&& read, Give&& give, Take&& take) {
    Purse now;
    if (!read(&now)) return false;
    Cost extra, missing;
    for (int m = 0; m < kMaterials; ++m) {
        extra.n[m] = now.have[m] > before.have[m] ? now.have[m] - before.have[m] : 0;
        missing.n[m] = before.have[m] > now.have[m] ? before.have[m] - now.have[m] : 0;
    }
    if (!missing.Empty()) give(missing);
    if (!extra.Empty()) take(extra);
    if (!read(&now)) return false;
    for (int m = 0; m < kMaterials; ++m) {
        if (now.have[m] != before.have[m]) return false;
    }
    return true;
}
template <typename Read, typename Give, typename Take>
inline Moved GiveThrough(const Cost& get, Read&& read, Give&& give, Take&& take) {
    Purse before;
    if (!read(&before)) return {"what you carry could not be read", true};
    if (give(get)) return {};
    return {"you cannot carry it", PutBack(before, read, give, take)};
}
// The goods come first and are paid for once they are there: a refusal of them has taken nothing.
template <typename Read, typename Give, typename Take>
inline Moved TradeThrough(const Cost& pay, const Cost& get, Read&& read, Give&& give, Take&& take) {
    Purse before;
    if (!read(&before)) return {"what you carry could not be read", true};
    Purse tried = before;
    if (const char* no = Exchange(tried.have, pay, get)) return {no, true};
    if (!give(get)) return {"you cannot carry it", PutBack(before, read, give, take)};
    if (!take(pay)) return {"the payment was refused", PutBack(before, read, give, take)};
    return {};
}

// The material an item's work takes (docs/MACRO-LOOP.md 4.6): a katana Steel; armour Leather
// (Common to Rare) or Silk (Epic and Legendary); a charm Silver (Gold at Legendary); a pouch Cloth;
// a kept enemy weapon Ore.
inline Material MaterialOf(const Item& item) {
    switch (item.kind) {
        case gear::Kind::Katana: return Material::Steel;
        case gear::Kind::Armour: return item.rarity >= gear::Rarity::Epic ? Material::Silk : Material::Leather;
        case gear::Kind::Charm: return item.rarity == gear::Rarity::Legendary ? Material::Gold : Material::Silver;
        case gear::Kind::Taken: return Material::Ore;
        default: return Material::Cloth;
    }
}

// --- Upgrade -------------------------------------------------------------------------------------

// The most Ki an upgrade may bring `item` to: the chapter's gear cap (`cap`; KiLevel's chapters,
// docs/MACRO-LOOP.md 1.1), its drop Ki + kMostOverBase, and the gear's 120.
inline int UpgradeLimit(const Item& item, int cap) {
    int most = gear::BaseLevelOf(item) + kMostOverBase;
    if (cap < most) most = cap;
    if (gear::kMostLevel < most) most = gear::kMostLevel;
    return most;
}

// The Ki an upgrade brings it to (at most the limit; its own when it is there already).
inline int UpgradedLevel(const Item& item, int cap) {
    const int limit = UpgradeLimit(item, cap);
    const int to = item.level + kUpgradeStep;
    return item.level >= limit ? item.level : to > limit ? limit : to;
}

// Supplies 10 x (1 + Ki/20), and the item's material x (1 + Ki/30), at the Ki it has now
// (docs/MACRO-LOOP.md 4.6; Ki 52: 36 Supplies, 2 Steel).
inline Cost UpgradeCost(const Item& item) {
    Cost c;
    const int ki = item.level < 0 ? 0 : item.level;
    c[Material::Supplies] = 10 + ki / 2;
    c[MaterialOf(item)] += 1 + ki / 30;
    return c;
}

// Why `item` cannot be upgraded under `cap` (nullptr: it can).
inline const char* UpgradeRefusal(const Item& item, int cap) {
    if (!item.Valid()) return "no piece";
    if (item.level >= gear::kMostLevel) return "it is at Ki 120, the most";
    if (item.level >= gear::BaseLevelOf(item) + kMostOverBase) return "it is 30 Ki over the Ki it dropped at, the most";
    if (item.level >= cap) return "it is at this chapter's gear cap: free the region to raise it";
    return nullptr;
}

// Upgrades `item` (its drop Ki remembered on the first). False, nothing changed: refused.
inline bool Upgrade(Item* item, int cap) {
    if (UpgradeRefusal(*item, cap)) return false;
    if (item->baseLevel <= 0) item->baseLevel = item->level;
    item->level = UpgradedLevel(*item, cap);
    if (item->upgrades < 255) ++item->upgrades;
    return true;
}

// --- Reroll --------------------------------------------------------------------------------------

// Supplies 40 x (rarity + 1) x 2^rerolls (doubling with every reroll of the piece, either kind),
// and 1 Gold for an Epic or a Legendary. Reroll value: half the Supplies, the Gold the same.
inline Cost RerollCost(const Item& item, bool valueOnly = false) {
    Cost c;
    const int doublings = item.rerolls < kMostDoublings ? item.rerolls : kMostDoublings;
    const int supplies = 40 * (static_cast<int>(item.rarity) + 1) * (1 << doublings);
    c[Material::Supplies] = valueOnly ? supplies / 2 : supplies;
    if (item.rarity >= gear::Rarity::Epic) c[Material::Gold] = 1;
    return c;
}

// The stats perk `perk` of `item` may become (not its own, not one of the others): the primary
// among its kind's v1 stats (PerksOf), a secondary from the perk table (SecondaryPool). How many.
inline int RerollPool(const Item& item, int perk, gear::Stat out[gear::kStats]) {
    if (perk < 0 || perk >= gear::PerkCount(item)) return 0;
    const gear::Stat own = gear::PerkAt(item, perk).stat;
    int n = 0;
    if (perk == 0) {
        gear::Stat primary[gear::kMostPerks];
        const int count = gear::PerksOf(item.kind, primary);
        for (int i = 0; i < count; ++i) {
            if (primary[i] == own) continue;
            bool taken = false;
            for (int k = 1; k < gear::PerkCount(item); ++k) taken = taken || gear::PerkAt(item, k).stat == primary[i];
            if (!taken) out[n++] = primary[i];
        }
        return n;
    }
    gear::Stat pool[gear::kStats];
    const int count = gear::SecondaryPool(item, pool, perk);
    for (int i = 0; i < count; ++i) {
        if (pool[i] != own) out[n++] = pool[i];
    }
    return n;
}

// Why perk `perk` of `item` cannot be rerolled (`valueOnly`: its value only); nullptr: it can.
inline const char* RerollRefusal(const Item& item, int perk, bool valueOnly) {
    if (!item.Valid()) return "no piece";
    if (perk < 0 || perk >= gear::PerkCount(item)) return "no such perk";
    if (gear::MajorLocked(item, perk)) return "a legendary's major perk is fixed";
    if (item.rerolls >= gear::kMostRerolls) return "it was rerolled too often";
    if (valueOnly) {
        const gear::Range r = gear::PerkRange(gear::PerkAt(item, perk).stat, item.rarity);
        if (r.high <= r.low) return "its value is fixed at this rarity";
        return nullptr;
    }
    gear::Stat pool[gear::kStats];
    if (RerollPool(item, perk, pool) == 0) return "no other perk fits this piece";
    return nullptr;
}

// Rerolls perk `perk` (`valueOnly`: its value, the same stat). False, nothing changed: refused.
// A charm's name follows its primary perk (Loot.h CharmName: the caller renames it).
inline bool Reroll(gear::Rng& rng, Item* item, int perk, bool valueOnly) {
    if (RerollRefusal(*item, perk, valueOnly)) return false;
    gear::Perk p = gear::PerkAt(*item, perk);
    if (!valueOnly) {
        gear::Stat pool[gear::kStats];
        const int n = RerollPool(*item, perk, pool);
        p.stat = pool[rng.Below(n)];
    }
    p.value = gear::RollPerkValue(rng, p.stat, item->rarity);
    gear::SetPerkAt(*item, perk, p);
    ++item->rerolls;
    return true;
}

// --- Salvage -------------------------------------------------------------------------------------

// Supplies 5 x (rarity + 1) and 1 to 3 of the item's material (`unit` 0 to 1 picks how many).
inline Cost SalvageYield(const Item& item, float unit) {
    Cost c;
    c[Material::Supplies] = 5 * (static_cast<int>(item.rarity) + 1);
    int extra = static_cast<int>(unit * 3.0f);
    extra = extra < 0 ? 0 : extra > 2 ? 2 : extra;
    c[MaterialOf(item)] += 1 + extra;
    return c;
}

// "10 Supplies and 1 to 3 Steel" for the page (before the roll).
inline std::string SalvageText(const Item& item) {
    return std::to_string(5 * (static_cast<int>(item.rarity) + 1)) + " Supplies and 1 to 3 " +
           gear::MaterialName(MaterialOf(item));
}

// Why `item` cannot be salvaged (`worn`: it is worn); nullptr: it can.
inline const char* SalvageRefusal(const Item& item, bool worn) {
    if (!item.Valid()) return "no piece";
    if (worn) return "take it off first";
    if (item.own) return "your own outfit is not broken down";
    return nullptr;
}

}  // namespace tsv::forge
