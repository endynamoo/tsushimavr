#pragma once

// The Samurai page's pictures (game/MenuArt.h; the owner, 2026-12-18: "it's too much text and we need
// images"): what the samurai wears now as a grid of pictures (InGameMenu.h GridCell), each lit with its
// row: Look, Mask, Helmet, Hair and Voice on the first view; the head's rows on the Head view. A mask or
// helmet whose first mesh is one of the inventory's game models (ItemModelIndex.h, read from the install
// at runtime, never stored) shows that model (item_models.txt); the rest the menu's ink icons.
//
// Added to the creator's page by SamuraiCreatorGame.cpp Content (the page itself, SamuraiCreator.h Page,
// is unchanged: its lines stay for the More-free text and the selftests; the cells stand over them).
// Pure: menu_ink_selftest.

#include <string>

#include "game/InGameMenu.h"
#include "game/ItemModelTable.h"
#include "game/SamuraiCreator.h"

namespace tsv::samuraiart {

namespace cr = tsv::creator;
namespace ig = tsv::ingamemenu;

// An option's first mesh when the inventory's models know it ("" none).
inline std::string ModelOf(const cr::Option& o) {
    if (!o.meshes || !*o.meshes) return "";
    std::string first = o.meshes;
    const size_t space = first.find(' ');
    if (space != std::string::npos) first.resize(space);
    return itemmodel::IndexOf(first.c_str()) >= 0 ? first : std::string();
}

inline const char* IconOf(cr::Row r) {
    switch (r) {
        case cr::Row::Look: return "armour";
        case cr::Row::Mask: return "mask";
        case cr::Row::Helmet: return "helmet";
        case cr::Row::Sounds: return "sounds";
        case cr::Row::Beard: return "beard";
        case cr::Row::Band: return "band";
        case cr::Row::Brow: return "head";
        default: return "hair";
    }
}

// The line of `p` that starts with `head` (-1 none): the cell stands for it.
inline int LineOf(const ig::PageContent& p, const std::string& head) {
    for (size_t i = 0; i < p.lines.size(); ++i) {
        if (p.lines[i].rfind(head, 0) == 0) return static_cast<int>(i);
    }
    return -1;
}

inline ig::GridCell CellOf(const cr::Look& l, cr::Row r, const std::string& row, int line) {
    ig::GridCell cell;
    const cr::Option& o = cr::PickedOption(l, r);
    cell.icon = IconOf(r);
    cell.caption = l.at(r) ? o.label : (r == cr::Row::Look ? "own armour" : "game's");
    cell.badge = cr::RowTitleFor(l.body, r);
    cell.row = row;
    cell.line = line;
    cell.dim = l.at(r) == 0;
    cell.detail = std::string(cr::RowTitleFor(l.body, r)) + ": " + o.label;
    if (r == cr::Row::Mask || r == cr::Row::Helmet) cell.mesh = ModelOf(o);
    return cell;
}

// The grid onto the creator's page `p` (built by creator::Page from the same look, config and state).
inline void AddGrid(ig::PageContent* p, const cr::Look& l, const cr::Config& c, const cr::PageState& s) {
    if (!c.on || p->rows.empty()) return;
    p->hero = false;
    if (s.headView) {
        for (const cr::Row r : cr::HeadRows(cr::HerBody(l.body))) {
            p->grid.push_back(CellOf(l, r, std::string(cr::kNextPrefix) + cr::RowKey(r), -1));
        }
    } else {
        p->grid.push_back(CellOf(l, cr::Row::Look, std::string(cr::kNextPrefix) + "look", LineOf(*p, "Look: ")));
        p->grid.push_back(CellOf(l, cr::Row::Mask, std::string(cr::kNextPrefix) + "mask", -1));
        p->grid.push_back(CellOf(l, cr::Row::Helmet, std::string(cr::kNextPrefix) + "helmet", -1));
        p->grid.push_back(CellOf(l, cr::Row::Hair, cr::kHeadView, LineOf(*p, "Hair: ")));
        if (c.sounds) p->grid.push_back(CellOf(l, cr::Row::Sounds, std::string(cr::kNextPrefix) + "sounds", LineOf(*p, "Voice: ")));
    }
    ig::AddGridModels(p);
}

}  // namespace tsv::samuraiart
