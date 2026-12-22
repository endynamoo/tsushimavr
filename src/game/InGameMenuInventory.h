#pragma once

// The in-game VR menu's Inventory page: everything the player carries, one press from the menu's
// first page (the owner, 2026-12-15: "We need to have an inventory system in the VR menu too").
//
// Before it, the inventory was a row inside the Equipment page (InGameMenuEquipment.h), and that
// page was the read-only fallback in every log of 12-14/12-15: ingamemenu::Setup put its own
// read-only Equipment page over the VR inventory's (fixed with this page).
//
// A view over the same two owners as the Equipment page, never a copy: the mod's gear (Gear.h:
// its 11 slots and the 24-piece satchel, kept per save) and the game's own counts (GameInventory.h,
// read only). Grouped:
//   Worn            the mod's pieces worn (katana, back, head, armour, belt, charms), and the
//                   enemy weapon slung, and the shield (read only)
//   Weapons         kept enemy weapons and katanas in the satchel; your own katana, tanto and bow
//                   (the game's, read only)
//   Gadgets         kunai and smoke-bomb pouches in the satchel; the game's ammo and gadget
//                   counts (read only)
//   Satchel         the rest of the satchel: armour and charms
//   Materials       the game's materials, supplies and flowers (read only)
// Each piece opens its own view (Inspect: perk, what it does, what it replaces) with its actions:
// Equip, Unequip (stash it in the satchel), Drop (it lies in front of you). The actions go
// through GearGame's request queue, as the Equipment page's; nothing of the game's is written.
// Every button is one word (InGameMenu.h OneWord): a full satchel greys Unequip, and says so.
//
// Views (the side layout, InGameMenu.h PageContent::side: text left, rows right):
//   Top    the totals and the five groups (a row each, with its count), Sort, Equipment
//   Group  six entries a part (pieces numbered, read-only lines as they are); Inspect n, Next, Back
//   Item   one piece (the Equipment page's item text); Equip or Unequip, Drop, Smith, Back
//   Smith, Reroll  equipment v2: the Equipment page's smith's views (InGameMenuEquipment.h), its rows
//
// Player-facing text is gender-neutral. Pure: in_game_menu_selftest.

#include <string>
#include <vector>

#include "game/InGameMenuEquipment.h"

namespace tsv::ingamemenu::invpage {

inline constexpr const char* kPageName = kPageInventory;

enum class Group : uint8_t { Worn, Weapons, Gadgets, Satchel, Materials, Count };
inline constexpr int kGroups = static_cast<int>(Group::Count);

inline const char* GroupName(Group g) {
    switch (g) {
        case Group::Worn: return "Worn";
        case Group::Weapons: return "Weapons";
        case Group::Gadgets: return "Gadgets";
        case Group::Satchel: return "Satchel";
        case Group::Materials: return "Materials";
        default: return "?";
    }
}

// The row ids' word for a group.
inline const char* GroupKey(Group g) {
    switch (g) {
        case Group::Worn: return "worn";
        case Group::Weapons: return "weapons";
        case Group::Gadgets: return "gadgets";
        case Group::Satchel: return "satchel";
        case Group::Materials: return "materials";
        default: return "?";
    }
}

// The group a satchel piece is listed in.
inline Group GroupOfItem(const gear::Item& item) {
    switch (item.kind) {
        case gear::Kind::Katana:
        case gear::Kind::Taken: return Group::Weapons;
        case gear::Kind::KunaiPouch:
        case gear::Kind::SmokePouch: return Group::Gadgets;
        default: return Group::Satchel;
    }
}

enum class View : uint8_t { Top, Group, Item, Smith, Reroll };

inline const char* ViewName(View v) {
    switch (v) {
        case View::Top: return "top";
        case View::Group: return "group";
        case View::Item: return "item";
        case View::Smith: return "smith";
        case View::Reroll: return "reroll";
    }
    return "?";
}

// The page's place, kept by its owner.
struct State {
    View view = View::Top;
    Group group = Group::Worn;
    uint32_t id = 0;  // Item: the piece shown
    int part = 0;     // Next: which part of a group
    gear::SortBy sort = gear::SortBy::Newest;
    uint32_t confirm = 0;  // equipment v2: the piece whose Salvage was pressed once (Confirm shown)
};

inline constexpr int kPerPart = 6;  // a group's entries per part (rows: + Next, Back = 8)

// The page is built from the Equipment page's inputs (InGameMenuEquipment.h equip::In).
using In = equip::In;

// One line of a group: a piece of the mod's (id != 0, a row opens it) or a read-only line.
struct Entry {
    std::string text;
    uint32_t id = 0;
    bool fresh = false;
};

namespace detail {

inline const gameinv::Snapshot* GameOf(const In& in) { return in.game && in.game->read ? in.game : nullptr; }
inline const gameinv::Snapshot* CountsOf(const In& in) {
    return in.game && in.game->countsRead ? in.game : nullptr;
}

}  // namespace detail

// A group's entries: its pieces first (the satchel's in `sort` order), then the read-only lines.
inline std::vector<Entry> Entries(const In& in, Group group, gear::SortBy sort) {
    std::vector<Entry> out;
    const gear::Inventory empty;
    const gear::Inventory& inv = in.inv ? *in.inv : empty;
    const gameinv::Snapshot* g = detail::GameOf(in);
    const gameinv::Snapshot* counts = detail::CountsOf(in);
    if (group == Group::Worn) {
        for (int s = 0; s < gear::kSlots; ++s) {
            const gear::Item& item = inv.equipped[s];
            if (!item.Valid()) continue;
            out.push_back({std::string(SlotTitle(static_cast<gear::Slot>(s))) + ": " + ItemText(item), item.id, item.fresh});
        }
        if (!in.onBack.empty()) out.push_back({"Carried: " + in.onBack, 0, false});
        return out;
    }
    if (group != Group::Materials) {
        for (const int i : gear::SortedSatchel(inv, sort)) {
            const gear::Item& item = inv.satchel[static_cast<size_t>(i)];
            if (GroupOfItem(item) != group) continue;
            out.push_back({std::string(item.fresh ? "NEW " : "") + ItemText(item), item.id, item.fresh});
        }
    }
    if (group == Group::Weapons) {
        if (!in.onBack.empty()) out.push_back({"Carried: " + in.onBack, 0, false});
        if (g) {
            const int slots[3] = {gameinv::kSlotKatana, gameinv::kSlotTanto, gameinv::kSlotBow};
            const char* names[3] = {"Katana", "Tanto", "Bow"};
            for (int k = 0; k < 3; ++k) {
                if (g->slot[slots[k]] >= 0) {
                    out.push_back({std::string(names[k]) + ": " + gameinv::WornText(*g, slots[k]), 0, false});
                }
            }
        }
    } else if (group == Group::Gadgets || group == Group::Materials) {
        if (counts) {
            for (int k = 0; k < gameinv::kCraftKinds; ++k) {
                const gameinv::CraftGroup cg = gameinv::GroupOf(k);
                const bool ammo = cg == gameinv::CraftGroup::Ammo && (counts->most[k] > 0 || counts->count[k] > 0);
                const bool material = (cg == gameinv::CraftGroup::Material || cg == gameinv::CraftGroup::Money) &&
                                      counts->count[k] > 0;
                if (group == Group::Gadgets ? ammo : material) out.push_back({gameinv::CountText(*counts, k), 0, false});
            }
        }
    }
    return out;
}

// How many pieces of the mod's a group holds (its rows), and its entries in all.
struct Counts {
    int pieces[kGroups] = {};
    int entries[kGroups] = {};
    int carried = 0;  // in the satchel
    int worn = 0;
    int fresh = 0;
};

inline Counts CountsOf(const In& in) {
    Counts c;
    for (int k = 0; k < kGroups; ++k) {
        const std::vector<Entry> e = Entries(in, static_cast<Group>(k), gear::SortBy::Newest);
        c.entries[k] = static_cast<int>(e.size());
        for (const Entry& x : e) c.pieces[k] += x.id ? 1 : 0;
    }
    if (in.inv) {
        c.carried = static_cast<int>(in.inv->satchel.size());
        for (const gear::Item& i : in.inv->equipped) c.worn += i.Valid() ? 1 : 0;
        c.fresh = gear::FreshCount(*in.inv);
    }
    return c;
}

// What a row asks for (its id).
struct RowAsk {
    // Equipment v2: the smith's rows (InGameMenuEquipment.h ParseForge's ids).
    enum class What : uint8_t {
        None, Group, Open, Next, Sort, Back, Wear, Stash, Drop, Link, Smith, Rerolls, Upgrade, Reroll, Revalue, Salvage, Scrap
    } what = What::None;
    Group group = Group::Worn;
    uint32_t id = 0;
    std::string page;
    int perk = 0;  // Reroll, Revalue: the perk's place
};

inline const char* WhatName(RowAsk::What w) {
    switch (w) {
        case RowAsk::What::None: return "none";
        case RowAsk::What::Group: return "group";
        case RowAsk::What::Open: return "inspect";
        case RowAsk::What::Next: return "next";
        case RowAsk::What::Sort: return "sort";
        case RowAsk::What::Back: return "back";
        case RowAsk::What::Wear: return "equip";
        case RowAsk::What::Stash: return "unequip";
        case RowAsk::What::Drop: return "drop";
        case RowAsk::What::Link: return "link";
        case RowAsk::What::Smith: return "smith";
        case RowAsk::What::Rerolls: return "rerolls";
        case RowAsk::What::Upgrade: return "upgrade";
        case RowAsk::What::Reroll: return "reroll";
        case RowAsk::What::Revalue: return "revalue";
        case RowAsk::What::Salvage: return "salvage";
        case RowAsk::What::Scrap: return "salvage (confirmed)";
    }
    return "?";
}

inline std::string GroupId(Group g) { return std::string("group:") + GroupKey(g); }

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
    const auto idAfter = [&](const char* prefix, RowAsk::What what) {
        const std::string p(prefix);
        if (id.rfind(p, 0) != 0) return false;
        a.id = num(id.substr(p.size()));
        if (a.id) a.what = what;
        return true;
    };
    if (id.rfind("group:", 0) == 0) {
        const std::string key = id.substr(6);
        for (int g = 0; g < kGroups; ++g) {
            if (key == GroupKey(static_cast<Group>(g))) {
                a.what = RowAsk::What::Group;
                a.group = static_cast<Group>(g);
            }
        }
    } else if (id == "next") {
        a.what = RowAsk::What::Next;
    } else if (id == "sort") {
        a.what = RowAsk::What::Sort;
    } else if (id == "back") {
        a.what = RowAsk::What::Back;
    } else if (id.rfind("link:", 0) == 0 && id.size() > 5) {
        a.what = RowAsk::What::Link;
        a.page = id.substr(5);
    } else if (idAfter("open:", RowAsk::What::Open) || idAfter("wear:", RowAsk::What::Wear) ||
               idAfter("stash:", RowAsk::What::Stash) || idAfter("drop:", RowAsk::What::Drop)) {
    } else {
        // Equipment v2: the smith's rows, as the Equipment page's.
        equip::RowAsk::What w = equip::RowAsk::What::None;
        uint32_t piece = 0;
        int perk = 0;
        if (equip::ParseForge(id, &w, &piece, &perk)) {
            a.id = piece;
            a.perk = perk;
            switch (w) {
                case equip::RowAsk::What::Smith: a.what = RowAsk::What::Smith; break;
                case equip::RowAsk::What::Rerolls: a.what = RowAsk::What::Rerolls; break;
                case equip::RowAsk::What::Upgrade: a.what = RowAsk::What::Upgrade; break;
                case equip::RowAsk::What::Reroll: a.what = RowAsk::What::Reroll; break;
                case equip::RowAsk::What::Revalue: a.what = RowAsk::What::Revalue; break;
                case equip::RowAsk::What::Salvage: a.what = RowAsk::What::Salvage; break;
                case equip::RowAsk::What::Scrap: a.what = RowAsk::What::Scrap; break;
                default: a.id = 0; break;
            }
        }
    }
    return a;
}

// The view a navigation row leads to (Group, Open, Next, Sort, Back; equipment v2: Smith, Rerolls,
// and Salvage's first press, which shows Confirm); the actions leave the view to AfterAction.
inline void Navigate(State* s, const RowAsk& a) {
    if (a.what != RowAsk::What::Salvage) s->confirm = 0;
    switch (a.what) {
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
        case RowAsk::What::Group:
            s->view = View::Group;
            s->group = a.group;
            s->id = 0;
            s->part = 0;
            break;
        case RowAsk::What::Open:
            s->view = View::Item;
            s->id = a.id;
            break;
        case RowAsk::What::Next: ++s->part; break;
        case RowAsk::What::Sort:
            s->sort = static_cast<gear::SortBy>((static_cast<int>(s->sort) + 1) % static_cast<int>(gear::SortBy::Count));
            s->part = 0;
            break;
        case RowAsk::What::Back:
            if (s->view == View::Item) {
                s->view = View::Group;  // the group it was opened from, at the same part
            } else {
                s->view = View::Top;
                s->part = 0;
            }
            s->id = 0;
            break;
        default: break;
    }
}

// After an Equip, Unequip, Drop or Salvage was asked: back to the group the piece was in (it has
// moved). (Upgrade and Reroll keep the view: the piece stays where it is.)
inline void AfterAction(State* s) {
    s->view = View::Group;
    s->id = 0;
    s->part = 0;
    s->confirm = 0;
}

namespace detail {

inline void Row(PageContent* p, const std::string& id, const std::string& label, bool enabled = true) {
    p->rows.push_back({id, label, enabled, false, false});
}

inline void Trim(PageContent* p) {
    if (p->lines.size() > static_cast<size_t>(kMaxLines)) p->lines.resize(kMaxLines);
    if (p->rows.size() > static_cast<size_t>(kSideRows)) p->rows.resize(kSideRows);
}

inline std::string CountLine(const gameinv::Snapshot& c, int kind) { return gameinv::CountText(c, kind); }

}  // namespace detail

inline PageContent Build(const State& st, const In& in) {
    PageContent p;
    p.side = true;
    const gear::Inventory empty;
    const gear::Inventory& inv = in.inv ? *in.inv : empty;
    const gameinv::Snapshot* counts = detail::CountsOf(in);
    const bool acts = gameinv::Acts(in.mode) && in.gearOn;
    const bool room = inv.satchel.size() < static_cast<size_t>(gear::kSatchelSize);
    const auto readOnly = [&](PageContent* page) {
        if (in.mode == gameinv::Mode::Off) page->lines.push_back("Read only (inventory.txt off).");
        else if (in.mode == gameinv::Mode::Probe) page->lines.push_back("Read only (inventory.txt probe).");
        else if (!in.gearOn) page->lines.push_back("Read only: the mod's gear is off (gear.txt).");
    };
    switch (st.view) {
        case View::Top: {
            p.title = kPageName;
            const Counts c = CountsOf(in);
            if (!in.gearError.empty()) p.lines.push_back("Your gear could not be read: " + in.gearError);
            p.lines.push_back("Satchel: " + std::to_string(c.carried) + " of " + std::to_string(gear::kSatchelSize) +
                              " carried" + (c.fresh ? " (" + std::to_string(c.fresh) + " new)" : ""));
            p.lines.push_back("Worn: " + std::to_string(c.worn) + (c.worn == 1 ? " piece" : " pieces") + " of yours");
            const gear::Item& back = inv.In(gear::Slot::Back);
            std::string backLine = "Back: " + (back.Valid() ? gear::DisplayName(back) : std::string("empty"));
            if (!in.onBack.empty()) backLine += "; carrying " + in.onBack;
            p.lines.push_back(backLine);
            if (counts) {
                p.lines.push_back(detail::CountLine(*counts, gear::kCraftKunai) + "; " +
                                  detail::CountLine(*counts, gear::kCraftSmoke));
                SetLineIcon(&p, p.lines.size() - 1, "kunai_pouch");
                p.lines.push_back("Supplies " + std::to_string(counts->count[gameinv::kSupplies]) + ", flowers " +
                                  std::to_string(counts->count[gameinv::kFlowers]));
            } else if (gameinv::Reads(in.mode)) {
                p.lines.push_back(equip::detail::GameNotRead(in));
            }
            p.lines.push_back(StatsLine(inv, in.kiLine));
            SetLineIcon(&p, p.lines.size() - 1, "ki");
            p.lines.push_back("Pick a group, then a piece to inspect it.");
            // Pictures before words (docs/VR-MENU-QUALITY.md): the satchel as the page's hero, how full it
            // is beside it (line 0, the satchel's line, under it); the groups as a grid, each lit with its row.
            p.art = "satchel";
            p.hero = p.lines.size() > 0 && p.lines[0].rfind("Satchel:", 0) == 0;
            p.artCaption = std::to_string(c.carried) + " / " + std::to_string(gear::kSatchelSize);
            p.artNote = "carried";
            p.artSub = c.fresh ? std::to_string(c.fresh) + (c.fresh == 1 ? " new piece" : " new pieces") : std::string("Kept with each save.");
            if (!in.last.empty()) p.lines.push_back(in.last);
            readOnly(&p);
            for (int k = 0; k < kGroups; ++k) {
                const Group g = static_cast<Group>(k);
                const bool game = g == Group::Materials;
                const int n = game ? c.entries[k] : c.pieces[k];
                std::string label = GroupName(g);
                if (!game || counts) label += " (" + std::to_string(n) + ")";
                detail::Row(&p, GroupId(g), label, c.entries[k] > 0);
                GridCell cell;
                cell.icon = GroupKey(g);  // worn, weapons, gadgets, satchel, materials: their pictures
                cell.caption = GroupName(g);
                cell.badge = !game || counts ? std::to_string(n) : std::string();
                cell.dim = c.entries[k] <= 0;
                cell.row = GroupId(g);
                p.grid.push_back(cell);
            }
            detail::Row(&p, "sort", std::string("Sort: ") + gear::SortName(st.sort), inv.satchel.size() > 1);
            detail::Row(&p, "link:Equipment", "Equipment");
            break;
        }
        case View::Group: {
            p.title = GroupName(st.group);
            const std::vector<Entry> entries = Entries(in, st.group, st.sort);
            int parts = 1;
            const int at = equip::detail::PartOf(st.part, static_cast<int>(entries.size()), kPerPart, &parts);
            int pieces = 0;
            for (const Entry& e : entries) pieces += e.id ? 1 : 0;
            std::string head;
            switch (st.group) {
                case Group::Worn: head = "Your gear worn now."; break;
                case Group::Materials: head = "The game's own counts (read only)."; break;
                case Group::Gadgets: head = "Pouches, and the game's counts (read only)."; break;
                default:
                    head = std::to_string(pieces) + (pieces == 1 ? " piece" : " pieces") + ", by " + gear::SortName(st.sort) +
                           ".";
                    break;
            }
            p.lines.push_back(head);
            int number = 0;
            for (int k = 0; k < at * kPerPart && k < static_cast<int>(entries.size()); ++k) {
                number += entries[static_cast<size_t>(k)].id ? 1 : 0;
            }
            for (int k = at * kPerPart; k < static_cast<int>(entries.size()) && k < (at + 1) * kPerPart; ++k) {
                const Entry& e = entries[static_cast<size_t>(k)];
                if (!e.id) {
                    p.lines.push_back(e.text);
                    continue;
                }
                const std::string n = std::to_string(++number);
                p.lines.push_back(n + ". " + e.text);
                detail::Row(&p, "open:" + std::to_string(e.id), "Inspect " + n + (e.fresh ? " (new)" : ""));
                gear::Item item;
                if (in.inv && equip::Find(*in.inv, e.id, nullptr, nullptr, &item)) {
                    SetLineIcon(&p, p.lines.size() - 1, ItemIcon(item));
                    p.rows.back().icon = ItemIcon(item);
                    // The piece as a picture (InGameMenu.h grid) standing for its line: its rarity's
                    // frame, its Ki level under it; its line under the grid while its row is lit.
                    GridCell cell;
                    cell.icon = ItemIcon(item);
                    cell.frame = static_cast<int>(item.rarity);
                    cell.caption = "Ki " + std::to_string(item.level);
                    cell.badge = e.fresh ? "NEW" : n;
                    cell.line = static_cast<int>(p.lines.size()) - 1;
                    cell.row = "open:" + std::to_string(e.id);
                    cell.detail = e.text;
                    if (in.models) cell.mesh = itemmodel::MeshOf(item);
                    p.grid.push_back(cell);
                }
            }
            if (entries.empty()) {
                switch (st.group) {
                    case Group::Worn: p.lines.push_back("Nothing of the mod's is worn: your own gear."); break;
                    case Group::Materials:
                    case Group::Gadgets:
                        if (!counts) {
                            p.lines.push_back(equip::detail::GameNotRead(in));
                            break;
                        }
                        p.lines.push_back("None yet.");
                        break;
                    default: p.lines.push_back("None yet: enemies drop gear; let it go close to you to keep it."); break;
                }
            }
            if (!in.last.empty()) p.lines.push_back(in.last);
            if (parts > 1) detail::Row(&p, "next", "Next (" + std::to_string(at + 1) + " of " + std::to_string(parts) + ")");
            detail::Row(&p, "back", "Back");
            AddGridModels(&p);
            break;
        }
        case View::Item: {
            // Inspect: the Equipment page's item text, this page's rows.
            equip::State es;
            es.view = equip::View::Item;
            es.id = st.id;
            const PageContent text = equip::Build(es, in);
            gear::Slot slot = gear::Slot::Count;
            gear::Item item;
            if (!equip::Find(inv, st.id, &slot, nullptr, &item)) {
                p.title = kPageName;
                p.lines.push_back("That piece is no longer there.");
                if (!in.last.empty()) p.lines.push_back(in.last);
                detail::Row(&p, "back", "Back");
                break;
            }
            // The Equipment page's view of it whole (its hero, its model with item_models.txt), this
            // page's rows.
            p = text;
            p.rows.clear();
            p.side = true;
            const bool worn = slot != gear::Slot::Count;
            const std::string id = std::to_string(item.id);
            if (worn) {
                detail::Row(&p, "stash:" + id, "Unequip", acts && room);  // to the satchel; full: greyed
            } else {
                const gear::Slot to = gear::SlotFor(inv, item);
                const char* refused = item.kind == gear::Kind::Taken
                                          ? gear::TakenRefusal(item, in.present.data(), static_cast<int>(in.present.size()))
                                          : nullptr;
                detail::Row(&p, "wear:" + id, "Equip", acts && to != gear::Slot::Count && !refused);
            }
            detail::Row(&p, "drop:" + id, "Drop", acts);
            equip::detail::IconRow(&p, "smith:" + id, "Smith", in.forge && in.gearOn, "smith");  // equipment v2
            detail::Row(&p, "back", "Back");
            if (!acts) readOnly(&p);
            break;
        }
        case View::Smith:
        case View::Reroll: {
            // Equipment v2: the Equipment page's smith's views; Back to the piece.
            gear::Slot slot = gear::Slot::Count;
            gear::Item item;
            if (!equip::Find(inv, st.id, &slot, nullptr, &item)) {
                p.title = kPageName;
                p.lines.push_back("That piece is no longer there.");
                if (!in.last.empty()) p.lines.push_back(in.last);
                detail::Row(&p, "back", "Back");
                break;
            }
            if (st.view == View::Smith) {
                equip::detail::SmithView(&p, item, slot != gear::Slot::Count, in, st.confirm == item.id,
                                         "open:" + std::to_string(item.id));
            } else {
                equip::detail::RerollView(&p, item, in);
            }
            break;
        }
    }
    detail::Trim(&p);
    return p;
}

}  // namespace tsv::ingamemenu::invpage
