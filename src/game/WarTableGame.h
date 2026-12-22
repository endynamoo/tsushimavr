#pragma once

#include <functional>
#include <string>
#include <vector>

#include "game/InGameMenu.h"
#include "game/WarTable.h"

namespace tsv::feature {
class Feature;
}  // namespace tsv::feature

// The war table (Big Crunch 0.2d, wartable.txt; docs/WAR-TABLE.md). The in-game VR menu's
// "War" page (WarTable.h), the upgrades from freed villages and the four loadouts
// (WarUpgrades.h), handed to Jin's buffs (jinbuffs::SetExtra). Reads the territory book only
// (Territory.h Global(), filled by 0.2b and 0.2c), and listens to it for raids held.
namespace tsv::wartable {

// The switch, the page (added the first time it is on), the war table's save next to the mod's
// save folder, and the buffs worked out again. Control thread, twice a second.
void ReadSwitch(const std::wstring& dir);

// Rows another package adds to the map view of the War page, before Loadouts (docs/MACRO-LOOP.md
// 9, WP4's Collect). `rows` is asked each time the page is drawn (the menu's thread: quick, no
// game reads); a picked row whose id starts with `prefix` goes to `pick`, whose `status` is shown.
using MapRowsFn = std::function<std::vector<ingamemenu::PageRow>()>;
using MapPickFn = std::function<bool(const std::string& id, std::string* status)>;
void AddMapRows(const std::string& prefix, MapRowsFn rows, MapPickFn pick);

// Lines another package adds to the map view, first under its title, in the order added (WarTable.h
// TableIn::extraLines). Asked as the rows are: quick, no game reads.
using MapLinesFn = std::function<std::vector<war::MapLine>()>;
void AddMapLines(MapLinesFn lines);

// The feature table's row (src/feature/Features.cpp, docs/FEATURE-BASE.md).
feature::Feature& TableRow();

}  // namespace tsv::wartable
