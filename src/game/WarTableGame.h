#pragma once

#include <string>

namespace tsv::feature {
class Feature;
}  // namespace tsv::feature

// The war table (Big Crunch 0.2d, wartable.txt; docs/WAR-TABLE.md). The in-game VR menu's
// "War table" page (WarTable.h), the upgrades from freed villages and the four loadouts
// (WarUpgrades.h), handed to Jin's buffs (jinbuffs::SetExtra). Reads the territory book only
// (Territory.h Global(), filled by 0.2b and 0.2c), and listens to it for raids held.
namespace tsv::wartable {

// The switch, the page (added the first time it is on), the war table's save next to the mod's
// save folder, and the buffs worked out again. Control thread, twice a second.
void ReadSwitch(const std::wstring& dir);

// The feature table's row (src/feature/Features.cpp, docs/FEATURE-BASE.md).
feature::Feature& TableRow();

}  // namespace tsv::wartable
