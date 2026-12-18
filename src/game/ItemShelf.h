#pragma once

// Inventory v2 (docs/INVENTORY-3D.md): the item cells of a VR menu page (game/ItemCell.h) drawn over
// the composed page: each cell's plate, its model's picture (game/ItemInk.h, drawn by the worker in
// ItemModelGame.cpp) or else its icon, the rarity's line at its foot, the "new" mark. The layout of the
// Equipment page's cells is here too. Pure: item_model_selftest.

#include <algorithm>
#include <cstdint>
#include <functional>
#include <string>
#include <vector>

#include "debug/DebugPanel.h"
#include "game/ItemCell.h"

namespace tsv::itemshelf {

namespace dp = tsv::debugpanel;

// The rarities' colours (Gear.h Rarity): the menu art's (feat/menu-art MenuArt.h kRarity), so a frame
// and a model's rim match the icons'.
inline constexpr dp::Rgba kRarity[5] = {
    {196, 188, 176, 255}, {120, 186, 104, 255}, {92, 150, 222, 255}, {176, 112, 214, 255}, {232, 178, 72, 255}};
inline dp::Rgba RarityColour(int r) { return kRarity[r < 0 ? 0 : r > 4 ? 4 : r]; }
inline constexpr dp::Rgba kPaper{244, 236, 220, 255};
inline constexpr dp::Rgba kVermilion{206, 52, 36, 255};

// The turn: one round in kTurnMs, pictures kStepMs apart (8 a second: the panel's picture is sent
// again only that often while a turning cell is up).
inline constexpr uint64_t kTurnMs = 9000;
inline constexpr uint64_t kStepMs = 125;
inline constexpr int kSteps = static_cast<int>(kTurnMs / kStepMs);  // 72
inline int StepAt(uint64_t nowMs) { return static_cast<int>((nowMs / kStepMs) % static_cast<uint64_t>(kSteps)); }
inline float PhaseOf(int step) { return static_cast<float>(((step % kSteps) + kSteps) % kSteps) / static_cast<float>(kSteps); }

// --- The Equipment page's cells (InGameMenuEquipment.h): in the left part of the side layout ---------

inline constexpr int kLeft = 40, kRight = 624;  // the side layout's text area (InGameMenu.h kSideX0 - 16)
inline constexpr int kTileW = 110, kTileH = 104, kTileGap = 8;
inline constexpr int kTilesARow = 5;
inline constexpr int kTop = 96;  // the first line's top (InGameMenuPanel.h)
inline constexpr int kLineH = 28;

// Tile `i` of a grid from `top` (kTilesARow a row).
inline Cell Tile(int i, int top) {
    Cell c;
    const int col = i % kTilesARow, row = i / kTilesARow;
    c.x0 = kLeft + col * (kTileW + kTileGap);
    c.y0 = top + row * (kTileH + 10);
    c.x1 = c.x0 + kTileW;
    c.y1 = c.y0 + kTileH;
    return c;
}

// How many of the page's text lines (InGameMenu.h kMaxLines, kLineH apart from kTop) the cells from
// `top` to `bottom` take: the lines left blank before the words under them.
inline int LinesUnder(int bottom) { return (bottom - kTop + kLineH - 1) / kLineH; }

// --- Drawing ------------------------------------------------------------------------------------------

// Blits the model's picture for `cell` into `c` at x, y (w x h): true when it drew one (a picture
// ready: the worker's), false (nothing drawn) when it has none yet.
using ModelBlit = std::function<bool(dp::Canvas* c, const Cell& cell, int x, int y, int w, int h)>;
// The same for the icon `cell.icon`.
using IconBlit = std::function<bool(dp::Canvas* c, const Cell& cell, int x, int y, int w, int h)>;

// The icons' source for the cells with no model (feat/menu-art's menuart::Library, once both are
// merged: one line sets it); none: such a cell shows its plate and foot only.
inline IconBlit& IconSource() {
    static IconBlit source;
    return source;
}

struct Drawn {
    int models = 0, icons = 0, bare = 0;  // cells drawn with a model, with an icon, with neither
};

// Premultiplied `v` (alpha a) over a rectangle.
inline void Wash(dp::Canvas* c, int x0, int y0, int x1, int y1, dp::Rgba col, float a) {
    const uint32_t v = c->Pack(col, a);
    const uint32_t keep = 255u - (v >> 24);
    x0 = std::max(0, x0), y0 = std::max(0, y0), x1 = std::min(c->width, x1), y1 = std::min(c->height, y1);
    for (int y = y0; y < y1; ++y) {
        uint32_t* d = &c->pixels[static_cast<size_t>(y) * c->width];
        for (int x = x0; x < x1; ++x) {
            const uint32_t o = d[x];
            const uint32_t rb = (((o & 0x00FF00FFu) * keep) >> 8) & 0x00FF00FFu;
            const uint32_t ga = ((((o >> 8) & 0x00FF00FFu) * keep) >> 8) & 0x00FF00FFu;
            d[x] = v + (rb | (ga << 8));
        }
    }
}

// Premultiplied `src` over `c` from (x0, y0) (as MenuInk.h Blit).
inline void Over(dp::Canvas* c, const dp::Canvas& src, int x0, int y0) {
    for (int y = 0; y < src.height; ++y) {
        const int cy = y0 + y;
        if (cy < 0 || cy >= c->height) continue;
        const uint32_t* s = &src.pixels[static_cast<size_t>(y) * static_cast<size_t>(src.width)];
        uint32_t* d = &c->pixels[static_cast<size_t>(cy) * static_cast<size_t>(c->width)];
        for (int x = 0; x < src.width; ++x) {
            const int cx = x0 + x;
            const uint32_t v = s[x];
            if (!v || cx < 0 || cx >= c->width) continue;
            const uint32_t keep = 255u - (v >> 24);
            if (keep == 0) {
                d[cx] = v;
                continue;
            }
            const uint32_t o = d[cx];
            const uint32_t rb = (((o & 0x00FF00FFu) * keep) >> 8) & 0x00FF00FFu;
            const uint32_t ga = ((((o >> 8) & 0x00FF00FFu) * keep) >> 8) & 0x00FF00FFu;
            d[cx] = v + (rb | (ga << 8));
        }
    }
}

inline Drawn DrawCells(dp::Canvas* c, const std::vector<Cell>& cells, const ModelBlit& model, const IconBlit& icon) {
    Drawn out;
    for (const Cell& cell : cells) {
        const int w = cell.x1 - cell.x0, h = cell.y1 - cell.y0;
        if (w <= 8 || h <= 8) continue;
        // The plate: a breath of paper, quieter for an empty slot.
        Wash(c, cell.x0, cell.y0, cell.x1, cell.y1, kPaper, cell.dim ? 0.03f : 0.06f);
        const int pad = 4, foot = 6;
        const int iw = w - 2 * pad, ih = h - 2 * pad - foot;
        bool drawn = false;
        if (!cell.mesh.empty() && model && model(c, cell, cell.x0 + pad, cell.y0 + pad, iw, ih)) {
            ++out.models;
            drawn = true;
        }
        if (!drawn && !cell.icon.empty() && icon) {
            const int s = std::min(iw, ih);
            if (icon(c, cell, cell.x0 + (w - s) / 2, cell.y0 + pad + (ih - s) / 2, s, s)) {
                ++out.icons;
                drawn = true;
            }
        }
        if (!drawn) ++out.bare;
        // The foot: the rarity's line (none for an empty slot or the game's own piece).
        if (cell.rarity >= 0 && !cell.dim) {
            Wash(c, cell.x0 + pad, cell.y1 - 4, cell.x1 - pad, cell.y1 - 1, RarityColour(cell.rarity), 0.9f);
        } else {
            Wash(c, cell.x0 + pad, cell.y1 - 3, cell.x1 - pad, cell.y1 - 2, kPaper, 0.12f);
        }
        if (cell.fresh) {  // the "new" mark: a vermilion seal at the top right
            Wash(c, cell.x1 - 16, cell.y0 + 6, cell.x1 - 6, cell.y0 + 16, kVermilion, 0.95f);
        }
    }
    return out;
}

// Whether any cell turns (the panel then sends its picture every kStepMs).
inline bool AnyTurning(const std::vector<Cell>& cells) {
    for (const Cell& c : cells) {
        if (c.turning && !c.mesh.empty()) return true;
    }
    return false;
}

}  // namespace tsv::itemshelf
