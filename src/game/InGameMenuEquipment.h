#pragma once

// The in-game VR menu's Equipment page: the VR inventory's first version (docs/VR-INVENTORY-
// RESEARCH.md 4.4 and 5; the owner, 2026-12-14: "finish the VR menu equipment ... override the
// single player inventory system for our VR menu inventory system").
//
// A view over two owners, never a copy: the game's own inventory (GameInventory.h, read only:
// counts, Supplies, what the game's 25 slots hold) and the mod's gear (Gear.h, tsushimavr_gear.json:
// what the mod's 7 slots wear, the 6-item satchel). The mod's gear is worn, stashed and dropped
// from here through GearGame's request queue (the game's thread); nothing of the game's is
// written.
//
// Views (the page's rows in the right column, InGameMenu.h PageContent::side; the owner keeps the
// view, as the war table does):
//   Worn      what is worn (the mod's pieces, else the game's katana, tanto and bow), the money,
//             the satchel's count; rows to the views and links to the jutsu and loadout pages
//   Satchel   its items, one row each; a row opens the item
//   Item      one piece (from the satchel: Wear it, Drop it; worn: To the satchel, Drop it)
//   Take off  the mod's worn pieces, one row each; a row opens the item
//   Gadgets & ammo, Materials, The game's gear: lines only, Next for more
//
// Player-facing text is gender-neutral ("your own katana"). Pure: in_game_menu_selftest.

#include <cstdio>
#include <string>
#include <vector>

#include "game/GameInventory.h"
#include "game/Gear.h"
#include "game/InGameMenu.h"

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
        default: return "?";
    }
}

// "Legendary katana, Masamune's Edge (Ki 60)".
inline std::string ItemText(const gear::Item& item) {
    std::string text = gear::RarityName(item.rarity);
    text += " ";
    text += item.kind == gear::Kind::Armour ? "armour" : gear::KindName(item.kind);
    if (!item.name.empty()) text += ", " + item.name;
    char level[24];
    std::snprintf(level, sizeof(level), " (Ki %d)", item.level);
    return text + level;
}

// "MeleeDamageScale +9.6%" / "KunaiClipSize +2"; "" for none.
inline std::string PerkText(const gear::Item& item) {
    if (item.stat == gear::Stat::None) return "";
    char perk[64];
    if (gear::WholePerk(item.stat)) {
        std::snprintf(perk, sizeof(perk), "%s +%d", gear::StatName(item.stat), static_cast<int>(item.value));
    } else {
        std::snprintf(perk, sizeof(perk), "%s +%.1f%%", gear::StatName(item.stat), item.value * 100.0f);
    }
    return perk;
}

namespace equip {

enum class View : uint8_t { Worn, Satchel, Item, TakeOff, Ammo, Materials, Game };

inline const char* ViewName(View v) {
    switch (v) {
        case View::Worn: return "worn";
        case View::Satchel: return "satchel";
        case View::Item: return "item";
        case View::TakeOff: return "take off";
        case View::Ammo: return "gadgets & ammo";
        case View::Materials: return "materials";
        case View::Game: return "the game's gear";
    }
    return "?";
}

// The page's place, kept by its owner. Item: `id` the piece shown (the satchel's or a worn one).
struct State {
    View view = View::Worn;
    uint32_t id = 0;
    int part = 0;  // Next: which ten lines of a long list
};

inline constexpr int kLinesPerPart = 9;  // a list's lines per part (a heading line above them)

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
};

// What a row asks for (its id).
struct RowAsk {
    enum class What : uint8_t { None, Go, Open, Next, Wear, Stash, Drop, Link } what = What::None;
    View view = View::Worn;
    uint32_t id = 0;
    std::string page;
};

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
    }
    return a;
}

// The view a navigation row leads to (Go, Open, Next); the actions leave the view to the owner.
inline void Navigate(State* s, const RowAsk& a) {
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
        case RowAsk::What::Next: ++s->part; break;
        default: break;
    }
}

// Where piece `id` is: worn (`*slot`), in the satchel (`*index`), or nowhere (false).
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

// The lines of a long list, `part` of them (wrapping round), under `heading`; Next when there
// are more.
inline void List(PageContent* p, const std::string& heading, const std::vector<std::string>& items, int part,
                 const std::string& empty) {
    p->lines.push_back(heading);
    if (items.empty()) {
        p->lines.push_back(empty);
        return;
    }
    const int parts = (static_cast<int>(items.size()) + kLinesPerPart - 1) / kLinesPerPart;
    const int at = ((part % parts) + parts) % parts;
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

}  // namespace detail

inline PageContent Build(const State& st, const In& in) {
    PageContent p;
    p.side = true;
    const gear::Inventory empty;
    const gear::Inventory& inv = in.inv ? *in.inv : empty;
    const gameinv::Snapshot* g = in.game && in.game->read ? in.game : nullptr;
    const bool acts = gameinv::Acts(in.mode) && in.gearOn;
    const std::string back = ViewId(View::Worn);
    switch (st.view) {
        case View::Worn: {
            p.title = "Equipment";
            if (!in.gearError.empty()) p.lines.push_back("Your gear could not be read: " + in.gearError);
            const gear::Item& katana = inv.In(gear::Slot::Katana);
            p.lines.push_back("Katana: " + (katana.Valid() ? ItemText(katana)
                                            : g && g->slot[gameinv::kSlotKatana] >= 0
                                                ? gameinv::WornText(*g, gameinv::kSlotKatana)
                                                : std::string("your own katana")));
            p.lines.push_back("Tanto: " + (g && g->slot[gameinv::kSlotTanto] >= 0 ? gameinv::WornText(*g, gameinv::kSlotTanto)
                                                                                  : std::string("your own tanto")));
            if (g && g->slot[gameinv::kSlotBow] >= 0) p.lines.push_back("Bow: " + gameinv::WornText(*g, gameinv::kSlotBow));
            for (int s = 1; s < gear::kSlots; ++s) {
                const gear::Item& item = inv.equipped[s];
                if (item.Valid()) p.lines.push_back(std::string(SlotTitle(static_cast<gear::Slot>(s))) + ": " + ItemText(item));
            }
            if (g && g->countsRead) {
                p.lines.push_back("Supplies " + std::to_string(g->count[gameinv::kSupplies]) + ", flowers " +
                                  std::to_string(g->count[gameinv::kFlowers]));
            } else if (!g && gameinv::Reads(in.mode)) {
                p.lines.push_back(detail::GameNotRead(in));
            }
            if (!in.last.empty()) p.lines.push_back(in.last);
            if (in.mode == gameinv::Mode::Off) p.lines.push_back("Read only (inventory.txt off).");
            else if (in.mode == gameinv::Mode::Probe) p.lines.push_back("Read only (inventory.txt probe).");
            else if (!in.gearOn) p.lines.push_back("Read only: the mod's gear is off (gear.txt).");
            if (p.lines.size() > static_cast<size_t>(kMaxLines)) p.lines.resize(kMaxLines);
            if (in.mode == gameinv::Mode::Off) break;
            detail::Row(&p, ViewId(View::Satchel),
                        "Satchel " + std::to_string(inv.satchel.size()) + "/" + std::to_string(gear::kSatchelSize));
            detail::Row(&p, ViewId(View::TakeOff), "Take off (" + std::to_string(detail::Worn(inv)) + ")",
                        detail::Worn(inv) > 0);
            detail::Row(&p, ViewId(View::Ammo), "Gadgets & ammo", g != nullptr);
            detail::Row(&p, ViewId(View::Materials), "Materials", g != nullptr);
            detail::Row(&p, ViewId(View::Game), "The game's gear", g != nullptr);
            detail::Row(&p, "link:" + in.jutsuPage, in.jutsuPage.empty() ? "Jutsu (soon)" : "Jutsu", !in.jutsuPage.empty());
            detail::Row(&p, "link:" + in.loadoutPage, "Loadout", !in.loadoutPage.empty());
            break;
        }
        case View::Satchel: {
            p.title = "Satchel";
            p.lines.push_back(std::to_string(inv.satchel.size()) + " of " + std::to_string(gear::kSatchelSize) +
                              " items. Pick one to wear or drop it.");
            for (size_t i = 0; i < inv.satchel.size() && i < static_cast<size_t>(gear::kSatchelSize); ++i) {
                p.lines.push_back(std::to_string(i + 1) + ". " + ItemText(inv.satchel[i]));
                detail::Row(&p, "open:" + std::to_string(inv.satchel[i].id), "Item " + std::to_string(i + 1));
            }
            if (inv.satchel.empty()) p.lines.push_back("Empty: enemies drop gear; the hip satchel takes it.");
            p.lines.push_back("Kept for all saves (tsushimavr_gear.json).");
            if (!in.last.empty()) p.lines.push_back(in.last);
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
                detail::Row(&p, ViewId(View::Satchel), "Satchel");
                detail::Row(&p, back, "Back");
                break;
            }
            const bool worn = slot != gear::Slot::Count;
            p.title = worn ? SlotTitle(slot) : "Satchel item";
            p.lines.push_back(ItemText(item));
            const std::string perk = PerkText(item);
            if (!perk.empty()) p.lines.push_back("Perk: " + perk);
            const gear::Slot to = gear::SlotOfItem(item);
            if (worn) {
                p.lines.push_back("Worn as your " + std::string(SlotTitle(slot)) + ".");
            } else if (to == gear::Slot::Count) {
                p.lines.push_back("Not a piece you can wear.");
            } else {
                const gear::Item& now = inv.In(to);
                p.lines.push_back("Goes on as your " + std::string(SlotTitle(to)) + ";");
                p.lines.push_back(now.Valid() ? "what you wear there goes into the satchel."
                                  : item.kind == gear::Kind::Armour ? "your own piece there goes into the satchel."
                                                                     : "it takes the place of your own.");
            }
            if (!in.last.empty()) p.lines.push_back(in.last);
            const std::string id = std::to_string(item.id);
            if (worn) {
                detail::Row(&p, "stash:" + id, "To the satchel",
                            acts && inv.satchel.size() < static_cast<size_t>(gear::kSatchelSize));
            } else {
                detail::Row(&p, "wear:" + id, "Wear it", acts && to != gear::Slot::Count);
            }
            detail::Row(&p, "drop:" + id, "Drop it", acts);
            detail::Row(&p, worn ? ViewId(View::TakeOff) : ViewId(View::Satchel), "Back");
            break;
        }
        case View::TakeOff: {
            p.title = "Take off";
            p.lines.push_back("Your gear worn now. Pick one to stash or drop it.");
            for (int s = 0; s < gear::kSlots; ++s) {
                const gear::Item& item = inv.equipped[s];
                if (!item.Valid()) continue;
                const char* title = SlotTitle(static_cast<gear::Slot>(s));
                p.lines.push_back(std::string(title) + ": " + ItemText(item));
                detail::Row(&p, "open:" + std::to_string(item.id), title);
            }
            if (detail::Worn(inv) == 0) p.lines.push_back("Nothing of yours is worn: the game's own gear.");
            if (!in.last.empty()) p.lines.push_back(in.last);
            detail::Row(&p, back, "Back");
            break;
        }
        case View::Ammo:
        case View::Materials: {
            const bool ammo = st.view == View::Ammo;
            p.title = ammo ? "Gadgets & ammo" : "Materials";
            if (!g || !g->countsRead) {
                p.lines.push_back(detail::GameNotRead(in));
            } else {
                std::vector<std::string> items;
                for (int k = 0; k < gameinv::kCraftKinds; ++k) {
                    const gameinv::CraftGroup group = gameinv::GroupOf(k);
                    if (ammo && group == gameinv::CraftGroup::Ammo && (g->most[k] > 0 || g->count[k] > 0)) {
                        items.push_back(gameinv::CountText(*g, k));
                    }
                    if (!ammo && (group == gameinv::CraftGroup::Material || group == gameinv::CraftGroup::Money) &&
                        g->count[k] > 0) {
                        items.push_back(gameinv::CountText(*g, k));
                    }
                }
                detail::List(&p, ammo ? "What you carry (the game's own counts):" : "Your materials and money:", items,
                             st.part, ammo ? "Nothing yet." : "None yet.");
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
                for (int s = 0; s < gameinv::kGearSlots; ++s) {
                    if (g->slot[s] >= 0) items.push_back(std::string(gameinv::SlotName(s)) + ": " + gameinv::WornText(*g, s));
                }
                detail::List(&p, "The game's slots (its smiths and shops change them):", items, st.part, "All empty.");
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
