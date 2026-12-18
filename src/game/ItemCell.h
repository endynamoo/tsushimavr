#pragma once

// Inventory v2 (docs/INVENTORY-3D.md): one picture cell of a VR menu page (InGameMenu.h
// PageContent::models): an item's game model in the menu's ink look (game/ItemInk.h), or its icon
// when it has none, in a box of the panel's picture. Drawn over the page after it is composed
// (game/ItemShelf.h DrawCells), so a turning model never re-composes the page.

#include <string>

namespace tsv::itemshelf {

struct Cell {
    std::string mesh;   // the game mesh (game/ItemModelIndex.h names); "" none: the icon
    std::string icon;   // the menu art's picture when there is no model (or it is not read yet)
    int x0 = 0, y0 = 0, x1 = 0, y1 = 0;  // the panel's pixels
    int rarity = -1;    // gear::Rarity (its colour on the model's rim and the cell's foot); -1 none
    bool turning = false;  // turns slowly (the one piece a page is about), else posed
    bool dim = false;      // an empty slot, or the game's own piece: drawn quieter
    bool fresh = false;    // not yet seen ("NEW"): a vermilion mark
    bool operator==(const Cell& o) const {
        return mesh == o.mesh && icon == o.icon && x0 == o.x0 && y0 == o.y0 && x1 == o.x1 && y1 == o.y1 &&
               rarity == o.rarity && turning == o.turning && dim == o.dim && fresh == o.fresh;
    }
};

}  // namespace tsv::itemshelf
