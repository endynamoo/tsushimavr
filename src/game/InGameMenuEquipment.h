#pragma once

// The in-game VR menu's Equipment page: the VR inventory (docs/VR-INVENTORY-RESEARCH.md 4.4 and 5;
// the owner, 2026-12-14: "finish the VR menu equipment ... override the single player inventory
// system for our VR menu inventory system"), reworked by equip-loot (docs/EQUIPMENT-LOOT.md 7:
// "We need an equipment system and inventory so we can equip to the equipment screen and start
// building loot").
//
// A view over two owners, never a copy: the game's own inventory (GameInventory.h, read only:
// counts, Supplies, what the game's 25 slots hold) and the mod's gear (Gear.h: its 11 slots, the
// 24-piece inventory, kept per save). The mod's gear is worn, put away and dropped from here
// through GearGame's request queue (the game's thread); nothing of the game's is written.
//
// Views (the side layout, InGameMenu.h PageContent::side: text left, rows right):
//   Worn       the paper doll (katana, back, head, armour, belt, charms, tanto and bow) and the
//              summed stats left; Inventory, Worn, Gadgets, Materials, Gear (the game's views) and
//              the links (Jutsu, Loadout) right
//   Inventory  five pieces a part, sorted (newest, slot, rarity), "NEW" marked; Sort, Next
//   Item       one piece: its perks, what they do, what is worn there; Equip or Unequip, Drop, Smith
//   Smith      equipment v2 (perks.txt; GearForge.h): the piece's perks and Ki, what an upgrade,
//              a reroll and salvage cost or give, the forge's purse; Upgrade, Reroll, Salvage (it
//              asks twice: Confirm)
//   Reroll     one perk a new stat and value (Reroll n) or its value only (Value n), with the costs
//   Take off   the worn pieces, a row each
//   Gadgets & ammo, Materials, The game's gear: lines only, Next for more
// Every button is one word (InGameMenu.h OneWord).
//
// Player-facing text is gender-neutral ("your own katana"). Pure: in_game_menu_selftest.

#include <cstdio>
#include <initializer_list>
#include <string>
#include <vector>

#include "game/GameInventory.h"
#include "game/Gear.h"
#include "game/GearForge.h"
#include "game/InGameMenu.h"
#include "game/ItemModelTable.h"
#include "game/ItemShelf.h"

namespace tsv::ingamemenu {

inline const char* SlotTitle(gear::Slot s) {
    switch (s) {
        case gear::Slot::Katana: return "Katana";
        case gear::Slot::Gadget1: return "Ghost weapon 1";
        case gear::Slot::Gadget2: return "Ghost weapon 2";
        case gear::Slot::Head: return "Helmet";
        case gear::Slot::MaskHalf: return "Half mask";
        case gear::Slot::MaskFull: return "Mask";
        case gear::Slot::Chest: return "Armour";
        case gear::Slot::Back: return "Back";
        case gear::Slot::Charm1: return "Charm 1";
        case gear::Slot::Charm2: return "Charm 2";
        case gear::Slot::Charm3: return "Charm 3";
        default: return "?";
    }
}

// A piece's picture (game/MenuArt.h): armour by the slot it goes in, the rest by its kind.
inline const char* ItemIcon(const gear::Item& item) {
    switch (item.kind) {
        case gear::Kind::Katana: return "katana";
        case gear::Kind::KunaiPouch: return "kunai_pouch";
        case gear::Kind::SmokePouch: return "smoke_pouch";
        case gear::Kind::Taken: return "taken";
        case gear::Kind::Charm: return "charm";
        case gear::Kind::Armour:
            switch (gear::SlotOfItem(item)) {
                case gear::Slot::Head: return "helmet";
                case gear::Slot::MaskHalf: return "half_mask";
                case gear::Slot::MaskFull: return "mask";
                case gear::Slot::Back: return "back";
                default: return "armour";
            }
        default: return "satchel";
    }
}

// An empty slot's picture.
inline const char* SlotIcon(gear::Slot s) {
    switch (s) {
        case gear::Slot::Katana: return "katana";
        case gear::Slot::Gadget1:
        case gear::Slot::Gadget2: return "gadgets";
        case gear::Slot::Head: return "helmet";
        case gear::Slot::MaskHalf: return "half_mask";
        case gear::Slot::MaskFull: return "mask";
        case gear::Slot::Chest: return "armour";
        case gear::Slot::Back: return "back";
        default: return "charm";
    }
}

// The plate of a piece's own view (PageContent::art): its picture in its rarity's frame, the rarity
// beside it, its Ki level under that.
inline void ItemPlate(PageContent* p, const gear::Item& item) {
    const int r = static_cast<int>(item.rarity);
    p->art = ItemIcon(item);
    p->artFrame = r < 0 ? 0 : r > 4 ? 4 : r;
    static constexpr const char* kNames[5] = {"Common", "Uncommon", "Rare", "Epic", "Legendary"};
    p->artCaption = kNames[p->artFrame];
    p->artNote = "Ki " + std::to_string(item.level);
}

// "Armour, Ronin's Hat": a piece's name without its rarity (the hero's caption says that).
inline std::string ItemSub(const gear::Item& item) {
    const std::string full = gear::DisplayName(item);
    const std::string rarity = gear::RarityName(item.rarity);
    std::string out = full.rfind(rarity + " ", 0) == 0 ? full.substr(rarity.size() + 1) : full;
    if (!out.empty() && out[0] >= 'a' && out[0] <= 'z') out[0] = static_cast<char>(out[0] - 'a' + 'A');
    return out;
}

// The hero of a piece's own view (InGameMenu.h PageContent::hero; docs/VR-MENU-QUALITY.md): its
// picture in its rarity's frame at the top left, `size` across (0: kHeroSize), the rarity, its Ki and
// its name beside it; line 0 (its whole name) stands under it.
inline void ItemHero(PageContent* p, const gear::Item& item, int size) {
    ItemPlate(p, item);
    p->hero = true;
    p->heroSize = size;
    p->artSub = ItemSub(item);
}

// A slot's short name, at the top of its cell in the Equipment page's grid.
inline const char* SlotBadge(gear::Slot s) {
    switch (s) {
        case gear::Slot::Gadget1: return "Gadget 1";
        case gear::Slot::Gadget2: return "Gadget 2";
        case gear::Slot::MaskHalf:
        case gear::Slot::MaskFull: return "Mask";
        default: return SlotTitle(s);
    }
}

// The game's own ammo, gadgets and materials (GameInventory.h CraftName's kinds) as pictures.
inline const char* CraftIcon(int kind) {
    if (kind >= 0 && kind <= 5) return "arrows";
    if (kind >= 6 && kind <= 9) return "dart";
    if (kind == 15) return "kunai_pouch";
    if (kind == 16) return "smoke_pouch";
    if (kind >= 10 && kind <= 18) return "bomb";
    switch (kind) {
        case 19: return "wood";  // bamboo
        case 22: return "ore";
        case 30: case 31: case 34: return "steel";  // gold, steel, silver
        case 27: case 37: case 39: return "cloth";  // cloth, linen, silk
        case 40: case 41: return "wood";           // yew, wax tree
        case 42: return "supplies";
        case 44: case 47: return "flowers";
        default: return "materials";
    }
}

// "Legendary katana, Masamune's Edge (Ki 60)".
inline std::string ItemText(const gear::Item& item) {
    char level[24];
    std::snprintf(level, sizeof(level), " (Ki %d)", item.level);
    return gear::DisplayName(item) + level;
}

// What a perk does, in words ("+9.6% hit", "+2 kunai", "7.0% less damage taken"); "" for none.
// Equipment v2: a perk whose part is not built yet says "(coming)".
inline std::string PerkWords(const gear::Perk& p, gear::Kind kind) {
    if (p.stat == gear::Stat::None) return "";
    char perk[96];
    const float pct = p.value * 100.0f;
    const bool own = kind == gear::Kind::Taken;  // a kept weapon's acts on its own type
    switch (p.stat) {
        case gear::Stat::MeleeDamageScale: std::snprintf(perk, sizeof(perk), "+%.1f%% hit", pct); break;
        case gear::Stat::DamageVsOniScale: std::snprintf(perk, sizeof(perk), "+%.1f%% hit on the Oni", pct); break;
        case gear::Stat::DoubleDamageChance:
            std::snprintf(perk, sizeof(perk), "%.1f%% chance of double damage", pct);
            break;
        case gear::Stat::KunaiClipSize: std::snprintf(perk, sizeof(perk), "+%d kunai", static_cast<int>(p.value)); break;
        case gear::Stat::SmokeBombClipSize:
            std::snprintf(perk, sizeof(perk), "+%d smoke bombs", static_cast<int>(p.value));
            break;
        case gear::Stat::Defence: std::snprintf(perk, sizeof(perk), "%.1f%% less damage taken", pct); break;
        case gear::Stat::ResolveGain: std::snprintf(perk, sizeof(perk), "+%.1f%% Resolve gains", pct); break;
        case gear::Stat::TakenHit:
            std::snprintf(perk, sizeof(perk), "+%.1f%% hit with %s", pct, own ? "its kind" : "taken weapons");
            break;
        case gear::Stat::TakenLight:
            std::snprintf(perk, sizeof(perk), "%.1f%% lighter %s", pct, own ? "weapons of its kind" : "taken weapons");
            break;
        // Equipment v2 (docs/MACRO-LOOP.md 4.3).
        case gear::Stat::Quiet: std::snprintf(perk, sizeof(perk), "%.0f%% harder to notice", pct); break;
        case gear::Stat::Muffled: std::snprintf(perk, sizeof(perk), "%.0f%% less heat from your fights", pct); break;
        case gear::Stat::Opening:
            std::snprintf(perk, sizeof(perk), "+%.1f s opening after a perfect parry or dodge", p.value);
            break;
        case gear::Stat::Healing: std::snprintf(perk, sizeof(perk), "+%.0f%% healing", pct); break;
        case gear::Stat::ParryWindow: std::snprintf(perk, sizeof(perk), "+%.0f%% perfect parry window", pct); break;
        case gear::Stat::DodgeWindow: std::snprintf(perk, sizeof(perk), "+%.0f%% perfect dodge window", pct); break;
        case gear::Stat::Swift: std::snprintf(perk, sizeof(perk), "+%.0f s before relief arrives", p.value); break;
        case gear::Stat::Command: std::snprintf(perk, sizeof(perk), "+%d follower", static_cast<int>(p.value)); break;
        case gear::Stat::Rally: std::snprintf(perk, sizeof(perk), "%.0f%% less heat from your party", pct); break;
        case gear::Stat::Plunder: std::snprintf(perk, sizeof(perk), "+%.0f%% village stock and caches", pct); break;
        default: return "";
    }
    std::string out = perk;
    if (!gear::PerkActive(p.stat)) out += " (coming)";
    return out;
}
// The primary perk's words (as before equipment v2).
inline std::string PerkText(const gear::Item& item) { return PerkWords(gear::PerkAt(item, 0), item.kind); }
// Every perk's words, joined with "; " ("+9.4% hit; +0.6 s opening ...").
inline std::string PerksText(const gear::Item& item) {
    std::string out;
    for (int i = 0; i < gear::PerkCount(item); ++i) {
        const std::string w = PerkWords(gear::PerkAt(item, i), item.kind);
        if (!w.empty()) out += (out.empty() ? "" : "; ") + w;
    }
    return out;
}

// "Stats: +8.0% hit, 10.0% less damage taken" (the worn pieces summed; the katana's own perk is
// its line's).
inline std::string StatsText(const gear::Inventory& inv) {
    const gear::Totals t = gear::TotalsOf(inv);
    std::string out;
    const auto add = [&](float v, const char* fmt) {
        if (!(v > 0.0f)) return;
        char b[64];
        std::snprintf(b, sizeof(b), fmt, v * 100.0f);
        out += (out.empty() ? "" : ", ") + std::string(b);
    };
    add(t.melee, "+%.1f%% hit");
    add(t.oni, "+%.1f%% on the Oni");
    add(t.defence, "%.1f%% less damage taken");
    add(t.resolve, "+%.1f%% Resolve");
    add(t.takenHit, "+%.1f%% taken hit");
    add(t.takenLight, "%.1f%% lighter taken");
    // Equipment v2: the new stats that act now.
    add(t.quiet, "%.0f%% quiet");
    add(t.healing, "+%.0f%% healing");
    add(t.parry, "+%.0f%% parry window");
    add(t.dodge, "+%.0f%% dodge window");
    return "Stats: " + (out.empty() ? std::string("your own") : out);
}

// ki levels (ki_levels.txt, docs/KI-LEVELS.md 2): your Ki level before the stats, on one line (the
// page holds kMaxLines); `ki` "" (ki levels off): the stats alone, as before.
inline std::string StatsLine(const gear::Inventory& inv, const std::string& ki) {
    return ki.empty() ? StatsText(inv) : ki + ". " + StatsText(inv);
}

namespace equip {

enum class View : uint8_t { Worn, Inventory, Item, TakeOff, Ammo, Materials, Game, Smith, Reroll };

inline const char* ViewName(View v) {
    switch (v) {
        case View::Worn: return "worn";
        case View::Inventory: return "inventory";
        case View::Item: return "item";
        case View::TakeOff: return "take off";
        case View::Ammo: return "gadgets & ammo";
        case View::Materials: return "materials";
        case View::Game: return "the game's gear";
        case View::Smith: return "smith";
        case View::Reroll: return "reroll";
    }
    return "?";
}

// The page's place, kept by its owner. Item: `id` the piece shown (the inventory's or a worn one).
struct State {
    View view = View::Worn;
    uint32_t id = 0;
    int part = 0;  // Next: which part of a long list
    gear::SortBy sort = gear::SortBy::Newest;
    uint32_t confirm = 0;  // equipment v2: the piece whose Salvage was pressed once (Confirm shown)
};

inline constexpr int kLinesPerPart = 9;  // a list's lines per part (a heading line above them)
inline constexpr int kItemsPerPart = 5;  // the inventory's pieces per part (rows: + Sort, Next, Back)
inline constexpr int kWornPerPart = 6;   // the worn list's (rows: + Next, Back)

// What the page is built from.
struct In {
    const gear::Inventory* inv = nullptr;  // the mod's gear (nullptr: none)
    bool gearOn = false;                   // gear.txt on and its save read: the mod's gear can change
    std::string gearError;                 // tsushimavr_gear.json could not be read
    const gameinv::Snapshot* game = nullptr;  // the game's inventory (nullptr: not read)
    gameinv::Mode mode = gameinv::Mode::On;
    std::string gameWhy;                   // why it is not read
    std::string jutsuPage, loadoutPage;    // the pages the links open ("" none yet)
    std::string last;                      // the last menu action's result
    // equip-loot: the game weapon types on you now (held or slung: a kept weapon goes on the back
    // only with one of its type), and what the back slot holds ("" nothing).
    std::vector<int32_t> present;
    std::string onBack;
    // ki levels: "Your Ki 34 (gear 32.4, Hara +2)" (KiLevelGame.h MenuText); "" while off.
    std::string kiLine;
    // Inventory v2 (item_models.txt; docs/INVENTORY-3D.md): the pieces shown as their game models in
    // cells (ItemShelf.h), fewer words; false: the words as before.
    bool models = false;
    std::string lookPage;  // the page that shows the samurai wearing it all (the creator's: "Samurai"); "" none
    // Equipment v2 (perks.txt; GearForge.h): the smith's work offered, the forge's purse (read:
    // `purseKnown`) and its bank's name, and the chapter's gear cap the upgrade stops at.
    bool forge = false;
    bool purseKnown = false;
    forge::Purse purse;
    std::string bank = "the ledger";
    int gearCap = gear::kMostLevel;
    // The Food carried (EconomyGame.h FoodCarried: the mod's own, for villages and fighters); -1: no economy.
    int food = -1;
};

// What a row asks for (its id).
struct RowAsk {
    // Equipment v2: Smith opens the smith's view, Rerolls the reroll view; Upgrade, Reroll (a new
    // stat), Revalue (its value) and Scrap (salvage, confirmed) are asked of the gear; Salvage
    // asks for the Confirm first.
    enum class What : uint8_t {
        None, Go, Open, Next, Wear, Stash, Drop, Link, Sort, Smith, Rerolls, Upgrade, Reroll, Revalue, Salvage, Scrap
    } what = What::None;
    View view = View::Worn;
    uint32_t id = 0;
    std::string page;
    int perk = 0;  // Reroll, Revalue: the perk's place (0 the first)
};

// Equipment v2: the smith's rows' ids, shared by the Inventory page ("smith:7", "upgrade:7",
// "rerolls:7", "reroll:7:1", "revalue:7:0", "salvage:7", "scrap:7"). False: not one of them.
inline bool ParseForge(const std::string& id, RowAsk::What* what, uint32_t* piece, int* perk) {
    const auto num = [](const std::string& s) -> uint32_t {
        uint32_t v = 0;
        if (s.empty() || s.size() > 9) return 0;
        for (const char c : s) {
            if (c < '0' || c > '9') return 0;
            v = v * 10 + static_cast<uint32_t>(c - '0');
        }
        return v;
    };
    static const struct {
        const char* prefix;
        RowAsk::What what;
        bool perk;
    } kIds[] = {{"smith:", RowAsk::What::Smith, false},     {"rerolls:", RowAsk::What::Rerolls, false},
                {"upgrade:", RowAsk::What::Upgrade, false}, {"reroll:", RowAsk::What::Reroll, true},
                {"revalue:", RowAsk::What::Revalue, true},  {"salvage:", RowAsk::What::Salvage, false},
                {"scrap:", RowAsk::What::Scrap, false}};
    for (const auto& k : kIds) {
        const std::string p(k.prefix);
        if (id.rfind(p, 0) != 0) continue;
        std::string rest = id.substr(p.size());
        int place = 0;
        if (k.perk) {
            const size_t colon = rest.find(':');
            if (colon == std::string::npos || colon + 2 != rest.size()) return false;
            const char c = rest[colon + 1];
            if (c < '0' || c >= '0' + gear::kMostItemPerks) return false;
            place = c - '0';
            rest.resize(colon);
        }
        const uint32_t n = num(rest);
        if (!n) return false;
        *what = k.what;
        *piece = n;
        *perk = place;
        return true;
    }
    return false;
}

inline std::string ViewId(View v) { return std::string("view:") + ViewName(v); }

inline RowAsk ParseRow(const std::string& id) {
    RowAsk a;
    const auto num = [](const std::string& s) -> uint32_t {
        uint32_t v = 0;
        if (s.empty() || s.size() > 9) return 0;
        for (const char c : s) {
            if (c < '0' || c > '9') return 0;
            v = v * 10 + static_cast<uint32_t>(c - '0');
        }
        return v;
    };
    if (id.rfind("view:", 0) == 0) {
        const std::string name = id.substr(5);
        for (int v = 0; v <= static_cast<int>(View::Game); ++v) {
            if (name == ViewName(static_cast<View>(v)) && static_cast<View>(v) != View::Item) {
                a.what = RowAsk::What::Go;
                a.view = static_cast<View>(v);
            }
        }
    } else if (id.rfind("open:", 0) == 0) {
        a.id = num(id.substr(5));
        if (a.id) a.what = RowAsk::What::Open;
    } else if (id == "next") {
        a.what = RowAsk::What::Next;
    } else if (id == "sort") {
        a.what = RowAsk::What::Sort;
    } else if (id.rfind("wear:", 0) == 0) {
        a.id = num(id.substr(5));
        if (a.id) a.what = RowAsk::What::Wear;
    } else if (id.rfind("stash:", 0) == 0) {
        a.id = num(id.substr(6));
        if (a.id) a.what = RowAsk::What::Stash;
    } else if (id.rfind("drop:", 0) == 0) {
        a.id = num(id.substr(5));
        if (a.id) a.what = RowAsk::What::Drop;
    } else if (id.rfind("link:", 0) == 0 && id.size() > 5) {
        a.what = RowAsk::What::Link;
        a.page = id.substr(5);
    } else {
        ParseForge(id, &a.what, &a.id, &a.perk);  // equipment v2
    }
    return a;
}

// The view a navigation row leads to (Go, Open, Next, Sort; equipment v2: Smith, Rerolls, and
// Salvage's first press, which shows Confirm); the actions leave the view to the owner.
inline void Navigate(State* s, const RowAsk& a) {
    if (a.what != RowAsk::What::Salvage) s->confirm = 0;
    switch (a.what) {
        case RowAsk::What::Go:
            s->view = a.view;
            s->id = 0;
            s->part = 0;
            break;
        case RowAsk::What::Open:
            s->view = View::Item;
            s->id = a.id;
            s->part = 0;
            break;
        case RowAsk::What::Smith:
            s->view = View::Smith;
            s->id = a.id;
            break;
        case RowAsk::What::Rerolls:
            s->view = View::Reroll;
            s->id = a.id;
            break;
        case RowAsk::What::Salvage:
            s->view = View::Smith;
            s->id = a.id;
            s->confirm = a.id;
            break;
        case RowAsk::What::Next: ++s->part; break;
        case RowAsk::What::Sort:
            s->sort = static_cast<gear::SortBy>((static_cast<int>(s->sort) + 1) % static_cast<int>(gear::SortBy::Count));
            s->part = 0;
            break;
        default: break;
    }
}

// Where piece `id` is: worn (`*slot`), in the inventory (`*index`), or nowhere (false).
inline bool Find(const gear::Inventory& inv, uint32_t id, gear::Slot* slot, int* index, gear::Item* item) {
    if (!id) return false;
    for (int s = 0; s < gear::kSlots; ++s) {
        if (inv.equipped[s].id == id) {
            if (slot) *slot = static_cast<gear::Slot>(s);
            if (index) *index = -1;
            if (item) *item = inv.equipped[s];
            return true;
        }
    }
    for (size_t i = 0; i < inv.satchel.size(); ++i) {
        if (inv.satchel[i].id == id) {
            if (slot) *slot = gear::Slot::Count;
            if (index) *index = static_cast<int>(i);
            if (item) *item = inv.satchel[i];
            return true;
        }
    }
    return false;
}

namespace detail {

inline void Row(PageContent* p, const std::string& id, const std::string& label, bool enabled = true) {
    p->rows.push_back({id, label, enabled, false, false});
}

inline int Worn(const gear::Inventory& inv) {
    int n = 0;
    for (const gear::Item& i : inv.equipped) n += i.Valid() ? 1 : 0;
    return n;
}

// The part shown of `count` things, `per` a part (wrapping round), and how many parts.
inline int PartOf(int part, int count, int per, int* parts) {
    *parts = count <= 0 ? 1 : (count + per - 1) / per;
    return ((part % *parts) + *parts) % *parts;
}

// The lines of a long list, `part` of them (wrapping round), under `heading`; Next when there
// are more.
inline void List(PageContent* p, const std::string& heading, const std::vector<std::string>& items, int part,
                 const std::string& empty) {
    p->lines.push_back(heading);
    if (items.empty()) {
        p->lines.push_back(empty);
        return;
    }
    int parts = 1;
    const int at = PartOf(part, static_cast<int>(items.size()), kLinesPerPart, &parts);
    for (int i = at * kLinesPerPart; i < static_cast<int>(items.size()) && i < (at + 1) * kLinesPerPart; ++i) {
        p->lines.push_back(items[static_cast<size_t>(i)]);
    }
    if (parts > 1) {
        Row(p, "next", "Next (" + std::to_string(at + 1) + " of " + std::to_string(parts) + ")");
    }
}

inline std::string GameNotRead(const In& in) {
    return "The game's inventory is not read" + (in.gameWhy.empty() ? std::string(".") : " (" + in.gameWhy + ").");
}

// A slot's piece, or `none`.
inline std::string Piece(const gear::Inventory& inv, gear::Slot s, const std::string& none) {
    const gear::Item& i = inv.In(s);
    return i.Valid() ? ItemText(i) : none;
}

// The worn pieces of several slots joined, or `none`.
inline std::string Pieces(const gear::Inventory& inv, std::initializer_list<gear::Slot> slots, const std::string& none) {
    std::string out;
    for (const gear::Slot s : slots) {
        const gear::Item& i = inv.In(s);
        if (i.Valid()) out += (out.empty() ? "" : "; ") + gear::DisplayName(i);
    }
    return out.empty() ? none : out;
}

// A piece's cell in a page's grid of pictures (InGameMenu.h GridCell; docs/VR-MENU-QUALITY.md): its
// picture in its rarity's frame, `badge` at its top ("NEW" for a new piece), its Ki under it. `line`:
// the line it stands for; `row`: the row that lights it; `detail`: the line shown while it is lit.
// item_models.txt: its game model in its picture's place (AddGridModels).
inline GridCell PieceCell(const gear::Item& item, const std::string& badge, int line, const std::string& row,
                          const std::string& detail, bool models) {
    GridCell c;
    c.icon = ItemIcon(item);
    c.frame = static_cast<int>(item.rarity);
    c.caption = "Ki " + std::to_string(item.level);
    c.badge = item.fresh ? std::string("NEW") : badge;
    c.line = line;
    c.row = row;
    c.detail = detail;
    if (models) c.mesh = itemmodel::MeshOf(item);
    return c;
}

// The paper doll's lines (their places in the page's lines), each stood for by its slots' cells.
struct DollLines {
    int katana = -1, back = -1, head = -1, armour = -1, belt = -1, charms = -1;
};

// The paper doll as pictures: the mod's ten slots (the two masks one cell), two rows of five, each
// standing for its line. A worn piece lights with the Worn row (the first carries the names of all);
// an empty slot is its icon, greyed, with what is there instead ("your own", "none").
inline constexpr gear::Slot kDollSlots[10] = {gear::Slot::Katana,  gear::Slot::Head,    gear::Slot::MaskFull,
                                              gear::Slot::Chest,   gear::Slot::Back,    gear::Slot::Gadget1,
                                              gear::Slot::Gadget2, gear::Slot::Charm1,  gear::Slot::Charm2,
                                              gear::Slot::Charm3};
inline void DollGrid(PageContent* p, const gear::Inventory& inv, const DollLines& at, const In& in) {
    std::string names;
    for (const gear::Item& i : inv.equipped) {
        if (i.Valid()) names += (names.empty() ? "" : "; ") + ItemSub(i);
    }
    bool first = true;
    for (gear::Slot s : kDollSlots) {
        if (s == gear::Slot::MaskFull && !inv.In(s).Valid()) s = gear::Slot::MaskHalf;  // one cell for the masks
        const bool gadget = s == gear::Slot::Gadget1 || s == gear::Slot::Gadget2;
        const bool head = s == gear::Slot::Head || s == gear::Slot::MaskHalf || s == gear::Slot::MaskFull;
        const int line = s == gear::Slot::Katana ? at.katana
                         : s == gear::Slot::Back ? at.back
                         : head                  ? at.head
                         : s == gear::Slot::Chest ? at.armour
                         : gadget                ? at.belt
                                                 : at.charms;
        const gear::Item& item = inv.In(s);
        if (item.Valid()) {
            GridCell c = PieceCell(item, SlotBadge(s), line, ViewId(View::TakeOff), first ? "Worn: " + names : "", in.models);
            c.badge = SlotBadge(s);  // its slot, here (a new mark is the Inventory's)
            first = false;
            p->grid.push_back(c);
            continue;
        }
        GridCell c;
        c.icon = SlotIcon(s);
        c.dim = true;
        c.badge = SlotBadge(s);
        c.caption = s == gear::Slot::Katana || s == gear::Slot::Chest || s == gear::Slot::Head || gadget ? "your own"
                    : s == gear::Slot::Back && !in.onBack.empty()                                        ? "carrying"
                                                                                                         : "none";
        c.line = line;
        if (in.models && s == gear::Slot::Katana) c.mesh = itemmodel::kOwnKatana;  // your own katana (a stand-in mesh)
        p->grid.push_back(c);
    }
}

// Equipment v2: a row with its own icon.
inline void IconRow(PageContent* p, const std::string& id, const std::string& label, bool enabled, const char* icon) {
    Row(p, id, label, enabled);
    p->rows.back().icon = icon;
}

// A line with its own picture (the page's last line).
inline void IconLine(PageContent* p, const std::string& text, const char* icon) {
    p->lines.push_back(text);
    SetLineIcon(p, p->lines.size() - 1, icon);
}

// "Perk: +9.4% hit" (one perk) or "Perk: 2. +0.6 s opening ..." (numbered when there are more).
inline void PerkLines(PageContent* p, const gear::Item& item) {
    const int n = gear::PerkCount(item);
    for (int i = 0; i < n; ++i) {
        const std::string w = PerkWords(gear::PerkAt(item, i), item.kind);
        if (w.empty()) continue;
        IconLine(p, "Perk: " + (n > 1 ? std::to_string(i + 1) + ". " : std::string()) + w, "perk");
    }
}

// "Supplies 40, 3 Steel" style: what the forge's purse holds, for the page.
inline std::string PurseLine(const In& in) {
    if (!in.purseKnown) return "Your materials are not known now.";
    forge::Cost all;
    for (int m = 0; m < gear::kMaterials; ++m) all.n[m] = in.purse.have[m];
    return "Your stock (" + in.bank + "): " + (all.Empty() ? std::string("none yet: salvage gear for it") : forge::CostText(all)) +
           ".";
}

// Whether the smith's work can be asked now (perks.txt on, the gear's actions live).
inline bool ForgeActs(const In& in) { return in.forge && in.gearOn && gameinv::Acts(in.mode); }

// Equipment v2: the smith's view of piece `item` (`worn`: it is worn). `confirm`: Salvage was
// pressed once (its Confirm shown). `back`: the Back row's id. The piece is the page's hero (its model
// with item_models.txt), each of the smith's works a line with its picture and its cost.
inline void SmithView(PageContent* p, const gear::Item& item, bool worn, const In& in, bool confirm,
                      const std::string& back) {
    p->title = "Smith";
    ItemHero(p, item, 0);
    p->lines.push_back(ItemText(item));  // under the hero
    PerkLines(p, item);
    const bool acts = ForgeActs(in);
    const std::string id = std::to_string(item.id);
    const char* upRefusal = forge::UpgradeRefusal(item, in.gearCap);
    const forge::Cost up = forge::UpgradeCost(item);
    if (upRefusal) {
        IconLine(p, std::string("Upgrade: not now, ") + upRefusal + ".", "smith");
    } else {
        IconLine(p, "Upgrade: Ki " + std::to_string(item.level) + " -> " + std::to_string(forge::UpgradedLevel(item, in.gearCap)) +
                        " for " + forge::CostText(up) + ".",
                 "smith");
    }
    IconLine(p, "Reroll a perk: " + forge::CostText(forge::RerollCost(item)) + ".", "respec");
    IconLine(p, "Reroll its value only: " + forge::CostText(forge::RerollCost(item, true)) + ".", "respec");
    const char* scrapRefusal = forge::SalvageRefusal(item, worn);
    IconLine(p, scrapRefusal ? std::string("Salvage: not now, ") + scrapRefusal + "." : "Salvage: gives " + forge::SalvageText(item) + ".",
             "salvage");
    IconLine(p, PurseLine(in), "supplies");
    if (confirm && !scrapRefusal) IconLine(p, "Break " + gear::DisplayName(item) + " down? Press Confirm.", "salvage");
    if (!in.forge) p->lines.push_back("The smith's work is off (perks.txt).");
    if (!in.last.empty()) p->lines.push_back(in.last);
    if (p->lines.size() > static_cast<size_t>(kMaxLines)) p->lines.resize(kMaxLines);
    if (in.models) AddHeroModel(p, itemmodel::MeshOf(item), false);
    const bool covers = in.purseKnown && in.purse.Covers(up);
    IconRow(p, "upgrade:" + id, "Upgrade", acts && !upRefusal && covers, "smith");
    IconRow(p, "rerolls:" + id, "Reroll", acts && gear::PerkCount(item) > 0, "respec");
    if (confirm && !scrapRefusal) {
        IconRow(p, "scrap:" + id, "Confirm", acts, "done");
    } else {
        IconRow(p, "salvage:" + id, "Salvage", acts && !scrapRefusal, "salvage");
    }
    IconRow(p, back, "Back", true, "previous");
}

// Equipment v2: the reroll view of piece `item`: each perk, a new stat (Reroll n) or its value only
// (Value n), with the costs. Back to the smith's view.
inline void RerollView(PageContent* p, const gear::Item& item, const In& in) {
    p->title = "Reroll";
    ItemHero(p, item, 0);
    p->lines.push_back(ItemText(item));  // under the hero
    PerkLines(p, item);
    const forge::Cost full = forge::RerollCost(item), value = forge::RerollCost(item, true);
    IconLine(p, "Cost: " + forge::CostText(full) + " a new perk.", "respec");
    IconLine(p, "Its value only: " + forge::CostText(value) + ". Each reroll doubles them.", "respec");
    if (gear::MajorLocked(item, 0)) p->lines.push_back("Perk 1 is fixed: a legendary's major perk.");
    IconLine(p, PurseLine(in), "supplies");
    if (!in.last.empty()) p->lines.push_back(in.last);
    if (p->lines.size() > static_cast<size_t>(kMaxLines)) p->lines.resize(kMaxLines);
    if (in.models) AddHeroModel(p, itemmodel::MeshOf(item), false);
    const bool acts = ForgeActs(in);
    const std::string id = std::to_string(item.id);
    const int n = gear::PerkCount(item);
    for (int i = 0; i < n; ++i) {
        IconRow(p, "reroll:" + id + ":" + std::to_string(i), "Reroll " + std::to_string(i + 1),
                acts && !forge::RerollRefusal(item, i, false) && in.purseKnown && in.purse.Covers(full), "respec");
    }
    for (int i = 0; i < n; ++i) {
        IconRow(p, "revalue:" + id + ":" + std::to_string(i), "Value " + std::to_string(i + 1),
                acts && !forge::RerollRefusal(item, i, true) && in.purseKnown && in.purse.Covers(value), "respec");
    }
    IconRow(p, "smith:" + id, "Back", true, "previous");
}

// The game's own worn slots (GameInventory.h SlotName) as pictures.
inline const char* GameSlotIcon(int slot) {
    switch (slot) {
        case 0: return "helmet";
        case 1: return "half_mask";
        case 2: return "mask";
        case 3: return "armour";
        case 10: case 18: return "tanto";
        case 11: case 17: return "katana";
        case 12: case 19: return "bow";
        case 15: return "arrows";
        case 16: return "gadgets";
        case 20: return "war";
        case 21: case 22: return "satchel";
        case 13: case 14: case 23: case 24: return "seal";
        default: return "charm";  // charms 1 to 6
    }
}

}  // namespace detail

inline PageContent Build(const State& st, const In& in) {
    PageContent p;
    p.side = true;
    const gear::Inventory empty;
    const gear::Inventory& inv = in.inv ? *in.inv : empty;
    const gameinv::Snapshot* g = in.game && in.game->read ? in.game : nullptr;
    const bool acts = gameinv::Acts(in.mode) && in.gearOn;
    const bool room = inv.satchel.size() < static_cast<size_t>(gear::kSatchelSize);
    const std::string back = ViewId(View::Worn);
    switch (st.view) {
        case View::Worn: {
            // The paper doll: its slots as pictures (docs/VR-MENU-QUALITY.md), the words under them
            // only when the grid does not fit (then the page is words, as before).
            p.title = "Equipment";
            if (!in.gearError.empty()) p.lines.push_back("Your gear could not be read: " + in.gearError);
            detail::DollLines at;
            const gear::Item& katana = inv.In(gear::Slot::Katana);
            at.katana = static_cast<int>(p.lines.size());
            p.lines.push_back("Katana: " + (katana.Valid() ? ItemText(katana)
                                            : g && g->slot[gameinv::kSlotKatana] >= 0
                                                ? gameinv::WornText(*g, gameinv::kSlotKatana)
                                                : std::string("your own katana")));
            std::string backLine = "Back: " + detail::Piece(inv, gear::Slot::Back, in.onBack.empty() ? "empty" : "");
            if (!in.onBack.empty()) backLine += (inv.In(gear::Slot::Back).Valid() ? "; carrying " : "carrying ") + in.onBack;
            at.back = static_cast<int>(p.lines.size());
            p.lines.push_back(backLine);
            at.head = static_cast<int>(p.lines.size());
            p.lines.push_back("Head: " + detail::Pieces(inv, {gear::Slot::Head, gear::Slot::MaskHalf, gear::Slot::MaskFull}, "your own"));
            at.armour = static_cast<int>(p.lines.size());
            p.lines.push_back("Armour: " + detail::Piece(inv, gear::Slot::Chest, "your own"));
            at.belt = static_cast<int>(p.lines.size());
            p.lines.push_back("Belt: " + detail::Pieces(inv, {gear::Slot::Gadget1, gear::Slot::Gadget2}, "your own gadgets"));
            at.charms = static_cast<int>(p.lines.size());
            p.lines.push_back("Charms: " + detail::Pieces(inv, {gear::Slot::Charm1, gear::Slot::Charm2, gear::Slot::Charm3}, "none"));
            // Under the pictures: the last action's result, your Ki and the stats, the satchel, the money.
            if (!in.last.empty()) p.lines.push_back(in.last);
            detail::IconLine(&p, StatsLine(inv, in.kiLine), "ki");
            if (in.mode != gameinv::Mode::Off) {
                const int fresh = gear::FreshCount(inv);
                p.lines.push_back("Satchel: " + std::to_string(inv.satchel.size()) + " of " + std::to_string(gear::kSatchelSize) +
                                  " carried" + (fresh ? " (" + std::to_string(fresh) + " new)" : ""));
            }
            if (g && g->countsRead) {
                p.lines.push_back("Supplies " + std::to_string(g->count[gameinv::kSupplies]) + ", flowers " +
                                  std::to_string(g->count[gameinv::kFlowers]));
            } else if (!g && gameinv::Reads(in.mode)) {
                p.lines.push_back(detail::GameNotRead(in));
            }
            if (in.mode == gameinv::Mode::Off) p.lines.push_back("Read only (inventory.txt off).");
            else if (in.mode == gameinv::Mode::Probe) p.lines.push_back("Read only (inventory.txt probe).");
            else if (!in.gearOn) p.lines.push_back("Read only: the mod's gear is off (gear.txt).");
            std::string also = "Tanto: " + (g && g->slot[gameinv::kSlotTanto] >= 0 ? gameinv::WornText(*g, gameinv::kSlotTanto)
                                                                                  : std::string("your own tanto"));
            if (g && g->slot[gameinv::kSlotBow] >= 0) also += "; Bow: " + gameinv::WornText(*g, gameinv::kSlotBow);
            p.lines.push_back(also);
            if (p.lines.size() > static_cast<size_t>(kMaxLines)) p.lines.resize(kMaxLines);
            detail::DollGrid(&p, inv, at, in);
            AddGridModels(&p);
            if (in.mode == gameinv::Mode::Off) break;
            const int fresh = gear::FreshCount(inv);
            // The satchel's count is its line; the row's pill says what is new (a longer label was cut).
            detail::Row(&p, ViewId(View::Inventory), "Inventory");
            if (fresh) p.rows.back().badge = "New";  // (how many: the Satchel line)
            detail::Row(&p, ViewId(View::TakeOff), "Worn (" + std::to_string(detail::Worn(inv)) + ")",
                        detail::Worn(inv) > 0);
            detail::Row(&p, ViewId(View::Ammo), "Gadgets", g != nullptr);
            detail::Row(&p, ViewId(View::Materials), "Materials", g != nullptr);
            detail::Row(&p, ViewId(View::Game), "Gear", g != nullptr);  // the game's own gear
            detail::Row(&p, "link:" + in.jutsuPage, "Jutsu", !in.jutsuPage.empty());  // the loadout; greyed: no page yet
            detail::Row(&p, "link:" + in.loadoutPage, "Loadout", !in.loadoutPage.empty());
            // Inventory v2: the samurai wearing it all (the creator's preview, the game's own body).
            if (in.models && !in.lookPage.empty()) detail::Row(&p, "link:" + in.lookPage, "Look");
            break;
        }
        case View::Inventory: {
            // The satchel's pieces as pictures (the Inventory page's groups' grid), their lines under them
            // only when it does not fit; the row lit lights its piece and shows its line.
            p.title = "Inventory";
            const std::vector<int> order = gear::SortedSatchel(inv, st.sort);
            int parts = 1;
            const int at = detail::PartOf(st.part, static_cast<int>(order.size()), kItemsPerPart, &parts);
            p.lines.push_back(std::to_string(inv.satchel.size()) + " of " + std::to_string(gear::kSatchelSize) +
                              ", by " + gear::SortName(st.sort) + ". Pick one to see it.");
            for (int k = at * kItemsPerPart; k < static_cast<int>(order.size()) && k < (at + 1) * kItemsPerPart; ++k) {
                const gear::Item& item = inv.satchel[static_cast<size_t>(order[static_cast<size_t>(k)])];
                const std::string n = std::to_string(k + 1);
                const std::string text = (item.fresh ? "NEW " : "") + ItemText(item);
                p.lines.push_back(n + ". " + text);
                SetLineIcon(&p, p.lines.size() - 1, ItemIcon(item));
                const std::string id = "open:" + std::to_string(item.id);
                p.grid.push_back(detail::PieceCell(item, n, static_cast<int>(p.lines.size()) - 1, id, text, in.models));
                detail::Row(&p, id, "Item " + n + (item.fresh ? " (new)" : ""));
                p.rows.back().icon = ItemIcon(item);
            }
            if (inv.satchel.empty()) p.lines.push_back("Empty: enemies drop gear; let it go close to you to keep it.");
            p.lines.push_back("Kept with each save.");
            if (!in.last.empty()) p.lines.push_back(in.last);
            AddGridModels(&p);
            detail::Row(&p, "sort", std::string("Sort: ") + gear::SortName(st.sort), inv.satchel.size() > 1);
            if (parts > 1) detail::Row(&p, "next", "Next (" + std::to_string(at + 1) + " of " + std::to_string(parts) + ")");
            detail::Row(&p, back, "Back");
            break;
        }
        case View::Item: {
            gear::Slot slot = gear::Slot::Count;
            int index = -1;
            gear::Item item;
            if (!Find(inv, st.id, &slot, &index, &item)) {
                p.title = "Equipment";
                p.lines.push_back("That piece is no longer there.");
                if (!in.last.empty()) p.lines.push_back(in.last);
                detail::Row(&p, ViewId(View::Inventory), "Inventory");
                detail::Row(&p, back, "Back");
                break;
            }
            const bool worn = slot != gear::Slot::Count;
            p.title = worn ? SlotTitle(slot) : "Inventory item";
            // The piece large at the top (its game model turning there with item_models.txt), its
            // rarity, Ki and name beside it; its perks and where it goes under it, a picture each.
            ItemHero(&p, item, kHeroLarge);
            p.lines.push_back(std::string(item.fresh ? "NEW " : "") + ItemText(item));  // under the hero
            detail::PerkLines(&p, item);  // equipment v2: every perk (one line each)
            if (item.kiSlots) detail::IconLine(&p, "Ki slot: you hold one more Ki while it is worn (+2 at most from gear).", "ki");
            const gear::Slot to = gear::SlotFor(inv, item);
            const char* refused = nullptr;
            if (item.kind == gear::Kind::Taken) {
                p.lines.push_back("Acts when you hold " + (item.name.empty() ? std::string("its kind") : "an " + item.name) + ".");
                refused = gear::TakenRefusal(item, in.present.data(), static_cast<int>(in.present.size()));
                if (refused && !worn) p.lines.push_back("None on you: take one in hand or sling one to wear it.");
            } else if (item.kind == gear::Kind::Charm) {
                p.lines.push_back("A charm: its perk acts while worn.");
            }
            if (worn) {
                detail::IconLine(&p, "Worn as your " + std::string(SlotTitle(slot)) + ".", "worn");
                if (!room) p.lines.push_back("The satchel is full: drop a piece to unequip this.");
            } else if (to == gear::Slot::Count) {
                p.lines.push_back("Not a piece you can wear.");
            } else {
                const gear::Item& now = inv.In(to);
                detail::IconLine(&p, "Goes on as your " + std::string(SlotTitle(to)) + ";", "equip");
                p.lines.push_back(now.Valid() ? "now: " + gear::DisplayName(now) + " (into the inventory)."
                                  : item.kind == gear::Kind::Armour ? "your own piece there goes into the inventory."
                                                                     : "it takes the place of your own.");
            }
            p.lines.push_back(std::string("Source: ") + gear::SourceName(gear::SourceOfItem(item)) + ".");
            if (!in.last.empty()) p.lines.push_back(in.last);
            if (p.lines.size() > static_cast<size_t>(kMaxLines)) p.lines.resize(kMaxLines);
            if (in.models) AddHeroModel(&p, itemmodel::MeshOf(item), true);
            const std::string id = std::to_string(item.id);
            if (worn) {
                detail::Row(&p, "stash:" + id, "Unequip", acts && room);  // into the inventory
            } else {
                detail::Row(&p, "wear:" + id, "Equip", acts && to != gear::Slot::Count && !refused);
            }
            detail::Row(&p, "drop:" + id, "Drop", acts);
            detail::IconRow(&p, "smith:" + id, "Smith", in.forge && in.gearOn, "smith");  // equipment v2
            detail::IconRow(&p, worn ? ViewId(View::TakeOff) : ViewId(View::Inventory), "Back", true, "previous");
            break;
        }
        case View::Smith:
        case View::Reroll: {
            // Equipment v2 (GearForge.h): the smith's work on one piece.
            gear::Slot slot = gear::Slot::Count;
            gear::Item item;
            if (!Find(inv, st.id, &slot, nullptr, &item)) {
                p.title = "Smith";
                p.lines.push_back("That piece is no longer there.");
                if (!in.last.empty()) p.lines.push_back(in.last);
                detail::Row(&p, ViewId(View::Inventory), "Inventory");
                detail::Row(&p, back, "Back");
                break;
            }
            if (st.view == View::Smith) {
                detail::SmithView(&p, item, slot != gear::Slot::Count, in, st.confirm == item.id,
                                  "open:" + std::to_string(item.id));
            } else {
                detail::RerollView(&p, item, in);
            }
            break;
        }
        case View::TakeOff: {
            // The worn pieces as pictures (a row each lights its own), their lines under them only
            // when the grid does not fit.
            p.title = "Worn";
            p.lines.push_back("Your gear worn now. Pick one to put it away or drop it.");
            std::vector<int> worn;
            for (int s = 0; s < gear::kSlots; ++s) {
                if (inv.equipped[s].Valid()) worn.push_back(s);
            }
            int parts = 1;
            const int at = detail::PartOf(st.part, static_cast<int>(worn.size()), kWornPerPart, &parts);
            for (int k = at * kWornPerPart; k < static_cast<int>(worn.size()) && k < (at + 1) * kWornPerPart; ++k) {
                const int s = worn[static_cast<size_t>(k)];
                const gear::Item& item = inv.equipped[s];
                const char* title = SlotTitle(static_cast<gear::Slot>(s));
                p.lines.push_back(std::string(title) + ": " + ItemText(item));
                SetLineIcon(&p, p.lines.size() - 1, ItemIcon(item));
                const std::string id = "open:" + std::to_string(item.id);
                p.grid.push_back(detail::PieceCell(item, SlotBadge(static_cast<gear::Slot>(s)), static_cast<int>(p.lines.size()) - 1,
                                                   id, p.lines.back(), in.models));
                p.grid.back().badge = SlotBadge(static_cast<gear::Slot>(s));
                detail::Row(&p, id, title);
                p.rows.back().icon = ItemIcon(item);
            }
            if (worn.empty()) p.lines.push_back("Nothing of yours is worn: the game's own gear.");
            if (!in.last.empty() && p.lines.size() < static_cast<size_t>(kMaxLines)) p.lines.push_back(in.last);
            AddGridModels(&p);
            if (parts > 1) detail::Row(&p, "next", "Next (" + std::to_string(at + 1) + " of " + std::to_string(parts) + ")");
            detail::Row(&p, back, "Back");
            break;
        }
        case View::Ammo:
        case View::Materials: {
            // The game's own counts as pictures: a cell a kind, its count at its top, its name under it.
            const bool ammo = st.view == View::Ammo;
            p.title = ammo ? "Gadgets & ammo" : "Materials";
            if (!ammo && in.forge) detail::IconLine(&p, detail::PurseLine(in), "supplies");  // equipment v2: the forge's own
            if (!ammo && in.food >= 0) detail::IconLine(&p, "Food: " + std::to_string(in.food) + " (for villages and fighters)", "food");
            if (!g || !g->countsRead) {
                p.lines.push_back(detail::GameNotRead(in));
            } else {
                std::vector<int> kinds;
                for (int k = 0; k < gameinv::kCraftKinds; ++k) {
                    const gameinv::CraftGroup group = gameinv::GroupOf(k);
                    if (ammo && group == gameinv::CraftGroup::Ammo && (g->most[k] > 0 || g->count[k] > 0)) kinds.push_back(k);
                    if (!ammo && (group == gameinv::CraftGroup::Material || group == gameinv::CraftGroup::Money) &&
                        g->count[k] > 0) {
                        kinds.push_back(k);
                    }
                }
                p.lines.push_back(ammo ? "What you carry (the game's own counts):" : "Your materials and money:");
                if (kinds.empty()) p.lines.push_back(ammo ? "Nothing yet." : "None yet.");
                int parts = 1;
                const int at = detail::PartOf(st.part, static_cast<int>(kinds.size()), kLinesPerPart, &parts);
                for (int i = at * kLinesPerPart; i < static_cast<int>(kinds.size()) && i < (at + 1) * kLinesPerPart; ++i) {
                    const int k = kinds[static_cast<size_t>(i)];
                    detail::IconLine(&p, gameinv::CountText(*g, k), CraftIcon(k));
                    GridCell c;
                    c.icon = CraftIcon(k);
                    c.caption = gameinv::CraftName(k);
                    c.badge = std::to_string(g->count[k]) + (ammo && g->most[k] > 0 ? "/" + std::to_string(g->most[k]) : "");
                    c.dim = g->count[k] <= 0;
                    c.line = static_cast<int>(p.lines.size()) - 1;
                    p.grid.push_back(c);
                }
                if (parts > 1) detail::Row(&p, "next", "Next (" + std::to_string(at + 1) + " of " + std::to_string(parts) + ")");
            }
            detail::Row(&p, back, "Back");
            break;
        }
        case View::Game: {
            p.title = "The game's gear";
            if (!g) {
                p.lines.push_back(detail::GameNotRead(in));
            } else {
                std::vector<std::string> items;
                std::vector<int> slots;
                for (int s = 0; s < gameinv::kGearSlots; ++s) {
                    if (g->slot[s] < 0) continue;
                    items.push_back(std::string(gameinv::SlotName(s)) + ": " + gameinv::WornText(*g, s));
                    slots.push_back(s);
                }
                // The game's weapons as the page's picture, how many slots hold something beside it.
                p.art = "weapons";
                p.hero = true;
                p.artCaption = std::to_string(items.size()) + " of " + std::to_string(gameinv::kGearSlots);
                p.artNote = "slots";
                p.artSub = "The game's own: its smiths and shops change them.";
                const size_t first = p.lines.size() + 1;
                detail::List(&p, "The game's slots (its smiths and shops change them):", items, st.part, "All empty.");
                int parts = 1;
                const int at = detail::PartOf(st.part, static_cast<int>(items.size()), kLinesPerPart, &parts);
                for (size_t i = first; i < p.lines.size(); ++i) {
                    const size_t k = static_cast<size_t>(at * kLinesPerPart) + (i - first);
                    if (k < slots.size()) SetLineIcon(&p, i, detail::GameSlotIcon(slots[k]));
                }
            }
            detail::Row(&p, back, "Back");
            break;
        }
    }
    return p;
}

}  // namespace equip

// The page as it was before the VR inventory (inventory.txt off, and until its part is set up):
// the mod's gear, read only. `saveThere`: tsushimavr_gear.json was there; `error`: it could not be
// read.
inline PageContent EquipmentPage(const gear::Inventory& inv, bool saveThere, const std::string& error) {
    equip::In in;
    in.inv = &inv;
    in.gearError = error;
    in.mode = gameinv::Mode::Off;
    PageContent page = equip::Build(equip::State{}, in);
    if (!saveThere && page.lines.size() < static_cast<size_t>(kMaxLines)) {
        page.lines.push_back("No gear of the mod's yet: enemies drop it.");
    }
    return page;
}

}  // namespace tsv::ingamemenu
