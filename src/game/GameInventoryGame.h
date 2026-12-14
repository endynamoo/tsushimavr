#pragma once

#include <string>

#include "game/GameInventory.h"

namespace tsv::feature {
class Feature;
}  // namespace tsv::feature

// The VR inventory's game side (GameInventory.h, docs/VR-INVENTORY-RESEARCH.md 5): inventory.txt,
// the game's inventory read (the snapshot: once a second while the VR menu is up, once when it
// opens; logged once, then on each change), the Equipment page (InGameMenuEquipment.h) put in
// the VR menu with its rows wired to GearGame's request queue, and the game's Gear tab sent to it.
// Nothing of the game's inventory or its save is written here.
namespace tsv::gameinv {

// inventory.txt as last read (any thread).
Mode Current();

// The latest snapshot (read again first when it is older than ~2 s and `fresh`). Any thread: the
// reads are guarded and read only.
Snapshot Latest(bool fresh);

// The feature table's row (src/feature/Features.cpp): the layout followed at install, the switch,
// the snapshot and the Gear tab each image.
feature::Feature& TableRow();

}  // namespace tsv::gameinv
