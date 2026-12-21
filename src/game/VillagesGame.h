#pragma once

#include <cstdint>
#include <memory>
#include <string>

#include "game/Villages.h"

namespace tsv::feature {
class Feature;
}  // namespace tsv::feature

// The village table, the game side (villages.txt, game/Villages.h, docs/VILLAGES.md): read at the
// start and again whenever the file's modification time changes (checked every 2 s on the control
// thread, never on the game's or the XR thread), so the editor's changes reach a running game.
// It only reads and logs; nothing in play uses it yet (the economy's game side will, through
// Current() and villages::PlanOf).
namespace tsv::villages {

// Control thread, twice a second (the feature table's row); the file is looked at every 2 s.
void ReadSwitch(const std::wstring& dir);

// The table as last read (empty, never null, before the first read or without the file). Any
// thread: a snapshot that a later reload never changes under the caller.
std::shared_ptr<const Table> Current();

// The feature table's row (src/feature/Features.cpp, docs/FEATURE-BASE.md).
feature::Feature& TableRow();

}  // namespace tsv::villages
