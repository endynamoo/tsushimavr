#pragma once

// The in-game VR menu's Equipment page, a placeholder (InGameMenu.h; the owner, 2026-12-09: "we
// rework the equipment system and wire it into our VR menu"). It lists what the mod knows of
// Jin's gear: the mod's own inventory (Gear.h, tsushimavr_gear.json in the game folder), and
// Jin's own katana and tanto when no gear of ours is in a slot. Read only: nothing is equipped
// from here yet. The equipment work replaces this page through ingamemenu::AddPage("Equipment",
// ...) with its own (same name: it takes this one's place).
//
// Pure: tested by in_game_menu_selftest.

#include <cstdio>
#include <string>

#include "game/Gear.h"
#include "game/InGameMenu.h"

namespace tsv::ingamemenu {

inline const char* SlotTitle(gear::Slot s) {
    switch (s) {
        case gear::Slot::Katana: return "Katana";
        case gear::Slot::Gadget1: return "Ghost weapon 1";
        case gear::Slot::Gadget2: return "Ghost weapon 2";
        case gear::Slot::Head: return "Head";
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
    text += gear::KindName(item.kind);
    if (!item.name.empty()) text += ", " + item.name;
    char level[24];
    std::snprintf(level, sizeof(level), " (Ki %d)", item.level);
    return text + level;
}

// The page: `inv` read from the save (`saveThere`: the file was there and read; `error`: it was
// there but could not be read).
inline PageContent EquipmentPage(const gear::Inventory& inv, bool saveThere, const std::string& error) {
    PageContent page;
    page.title = "Equipment";
    if (!error.empty()) {
        page.lines.push_back("The mod's gear could not be read: " + error);
    }
    for (int s = 0; s < gear::kSlots; ++s) {
        const gear::Slot slot = static_cast<gear::Slot>(s);
        const gear::Item& item = inv.In(slot);
        if (item.Valid()) {
            page.lines.push_back(std::string(SlotTitle(slot)) + ": " + ItemText(item));
        } else if (slot == gear::Slot::Katana) {
            page.lines.push_back("Katana: Jin's own");
        }
    }
    page.lines.push_back("Tanto: Jin's own");
    page.lines.push_back("Satchel: " + std::to_string(inv.satchel.size()) + " of " +
                         std::to_string(gear::kSatchelSize) + " items");
    if (!saveThere) page.lines.push_back("No gear of the mod's yet: enemies drop it.");
    page.lines.push_back("Changing gear here is coming. Wear it with your hands for now.");
    return page;
}

}  // namespace tsv::ingamemenu
