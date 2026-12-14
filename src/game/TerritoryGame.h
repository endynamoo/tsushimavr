#pragma once

#include <cstdint>
#include <string>

#include "game/Liberation.h"
#include "game/Territory.h"

namespace tsv::feature {
class Feature;
}  // namespace tsv::feature

namespace tsv::occupation {
struct Location;
}  // namespace tsv::occupation

// The territory book's game side and Big Crunch 0.2b, liberation (liberation.txt; the rules in
// Liberation.h, the player's page docs/LIBERATION.md). Defines territory::Global(): the book
// filled from the game's map locations (OccupationGame.h ReadLocations) once each load settles,
// kept beside the game's saves (<the player's save folder>\TsushimaVR Territory\: one file per
// game slot, written when the game writes that slot, and current.txt, written 2 s after each
// change), and loaded again when the game reads a slot. Then the loop: clearing, freeing, the
// region's village, and its people back. Nothing here writes the game's task graph.
namespace tsv::territory {

// The book's id of a map location: its liberation (Occupied-kind) mission's task id, else its
// NotOccupied mission's, else its label; 0 for none. The same as fortress.txt's keys for camps.
uint64_t IdOf(const occupation::Location& l);

// liberation.txt is on and the book holds `id` freed (or raided): the parts that put the
// game's camps back (fortress.txt reoccupy, overrun.txt camps) or garrison a town (overrun.txt
// towns) leave it. Any thread.
bool KeepsFreed(uint64_t id);

// Jin is within `town` m of a freed village and liberation.txt lets its villagers come back:
// overrun.txt `peds` refuses no villager then. Any thread.
bool JinInFreedTown();

// liberation.txt's settings as last read, and whether it is on. Any thread.
liberation::Settings Current();
bool On();

// fortress_react.txt's death verdict (FortressReactGame.cpp), the game's thread only. JinPlace:
// Jin's place (world cm) at the loop's last tick this load (false: none yet). AbandonAtDeath: a
// place being cleared goes back to occupied with `why` (the book's move: its listeners see
// clearing -> occupied, as for "rode off"), and its watch starts again, so the same attempt is
// not failed twice. False when it is not being cleared or liberation.txt is off.
bool JinPlace(float out[3]);
bool AbandonAtDeath(uint64_t id, const char* why);

// The control thread (twice a second): liberation.txt, the book's files and the log.
void ReadSwitch(const std::wstring& dir);

// Every image of the main view, the game's thread: the load watch, the book's places and the
// loop.
void NoteImage(bool gameplay, bool menu);

// The feature table's row (src/feature/Features.cpp).
feature::Feature& TableRow();

}  // namespace tsv::territory
