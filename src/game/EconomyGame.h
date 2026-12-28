#pragma once

#include <cstdint>
#include <string>

#include "game/GearForge.h"
#include "game/Morale.h"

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

// The headman's Collect (DialogueGame.cpp), made at once: village `id`'s stock taken from the book and paid
// into the purse, everything looked at again in that one step (Book::TakeStock), the way the War page's
// Collect is paid. `there`: the onryō stands before its headman, so the ride there is not asked for (a
// headman may be put anywhere, villages.txt). `ok` false: nothing changed hands. No banner of its own: the
// one who asked tells it. The game's thread.
struct Collected {
    bool ok = false;
    forge::Cost items;
    int food = 0;
    std::string why;
};
Collected CollectFrom(uint64_t id, bool there);

// --- The villages' people (Morale.h, docs/MORALE.md) and the Food carried ---------------------------
//
// Kept beside each of the book's files (<slot>.folk), so a load takes both back together.
//
// The Food the player carries; -1 with the economy off. Any thread.
int FoodCarried();
// Food given to village `id` by the onryō standing in it (the headman's Feed; the War page has its own
// row). "" when it was (`given`: how much), else why not. `there`: as CollectFrom's. The game's thread.
std::string FeedVillage(uint64_t id, int* given, bool there = false);
// How a village's people are, as of the last step; false when it is not the onryō's, or morale is off.
// Any thread. (Dialogue.h FillFolk takes both.)
bool PeopleOf(uint64_t id, morale::Folk* folk, morale::Sight* sight);
// WP6's side of a hire: the Food taken and one fighter counted at the village (one mouth more), both or
// neither: ask before spawning, and FighterGone if the spawn fails, the fighter dies or is sent home
// (a failed spawn's Food is WP6's to give back with GiveFood). The game's thread.
bool HireFrom(uint64_t id, int price);
void FighterGone(uint64_t id);
void GiveFood(int n);

// The feature table's row (src/feature/Features.cpp).
feature::Feature& TableRow();

}  // namespace tsv::economy
