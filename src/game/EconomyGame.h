#pragma once

#include <string>

namespace tsv::feature {
class Feature;
}  // namespace tsv::feature

// The economy in play (economy.txt; the rules Economy.h, how the game runs them EconomyPlay.h,
// docs/MACRO-LOOP.md 5): the freed villages make the game's craft items while you play, a retaken one
// loses what it had, a raid beaten and a camp or fortress that falls pay at once, and the War page's
// Collect takes a village's stock while you are at it. What a village makes is villages.txt's word
// (VillagesGame.h). Every payment goes to the smith's purse through gear::GiveMaterials: today the mod's
// ledger, the game's own inventory once a craft bank is set there (GearGame.h SetForgeBank). Nothing here
// writes the game's memory or its save.
//
// Threads: production, payments and Collect are the game's thread's, which owns the book between loads;
// a load's book is fitted on the control thread before the game's thread may use it (BookWatcher::loaded);
// the War page only asks.
namespace tsv::economy {

// The control thread, twice a second: economy.txt, the parts it listens to (once), the log's lines.
void ReadSwitch(const std::wstring& dir);

// Every image of the main view, the game's thread, after the territory book's loop.
void NoteImage(bool gameplay, bool menu);

// The feature table's row (src/feature/Features.cpp).
feature::Feature& TableRow();

}  // namespace tsv::economy
