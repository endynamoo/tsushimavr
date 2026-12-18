#pragma once

#include <cstdint>
#include <string>

#include "debug/DebugPanel.h"
#include "game/ItemCell.h"

// Inventory v2, the game's side (docs/INVENTORY-3D.md; item_models.txt, shipped present): a worker
// thread of its own, at the lowest priority, reads the items' meshes from the player's own install
// (cache_pc/psarc/gapack_meshes.psarc and the records' gapack_misc_*.psarc, game/ItemModelIndex.h), makes
// each a model (game/ItemModel.h) and draws its pictures in the menu's ink look (game/ItemInk.h). The
// VR menu (InGameMenuGame.cpp, the XR thread) only blits the pictures that are ready: it never waits on
// a disk or a draw. Nothing is written anywhere; nothing of the game's is kept after the process.
namespace tsv::itemmodels {

// item_models.txt in `dir` (the game folder, with its slash), read once: there and not `off`, the
// Equipment page shows the items' models. Any thread.
bool Enabled(const std::wstring& dir);
bool Enabled();  // as last read (false before the first read)

// The XR thread, drawing the menu (ItemShelf.h ModelBlit): the picture of `cell`'s model at w x h
// blitted into `c` at x, y. False (nothing drawn) until the worker has it (asked here: the model read
// once, the picture drawn once, a turning cell's next step about every ItemShelf kStepMs).
bool BlitModel(debugpanel::Canvas* c, const itemshelf::Cell& cell, int x, int y, int w, int h);

// Moves each time a picture is ready (the menu sends its picture again then). Any thread.
uint64_t Version();

}  // namespace tsv::itemmodels
