#pragma once

#include <cstdint>
#include <functional>
#include <memory>
#include <string>

#include "game/Liberation.h"
#include "game/LiberationPeople.h"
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

// Who holds what, and whose people are whose (LiberationPeople.h): what overrun.txt's `peds` and
// `pools` go by. Never null; not ready (with the reason) before a save's book is in, at the title and
// with liberation.txt off or `no_repopulate`. Any thread; it is never changed, only replaced.
std::shared_ptr<const liberation::people::Ground> PeopleGround();

// The slots the game has read so far (a cheap number): another one, another load's people. Any thread.
uint32_t SlotReads();

// Jin is within `town` m of a freed village and liberation.txt lets its people come back: a villager
// whose place cannot be told (no known mission, no place read) is let through then. Any thread.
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

// The play-style verdicts' inputs from the other packages (docs/MACRO-LOOP.md 1.2; any thread,
// handled at the loop's next tick). `id` 0: the place being cleared nearest the onryō.
//   NoteSpotted: an enemy SPOTTED the onryō (SneakNotice, the relief director WP3): Unseen is lost.
//   NoteReliefArrived: relief arrived at it (WP3): Swift is lost.
//   NoteParty: followers in the party when its attempt began (WP6); NoteFollowerLost: one lost there.
void NoteSpotted(uint64_t id);
void NoteReliefArrived(uint64_t id);
void NoteParty(uint64_t id, int followers);
void NoteFollowerLost(uint64_t id);

// A place fell (Freed, not a raid held): its verdicts, after the banner and Unbroken's neighbour.
// Listeners run on the game's thread (the loot of Unseen and Swift: WP2/WP4; Warband: WP6).
using FallListener = std::function<void(const liberation::Fall&)>;
void ListenFalls(FallListener listener);

// --- The book's life, for the parts that live beside it (the economy, the campaign) ---------------
//
// Where a load's book came from: `slot` the save's name as a file stem ("auto"; empty when none was read).
struct LoadedBook {
    uint32_t load = 0;
    liberation::Source source = liberation::Source::Keep;
    std::string slot;
};
// A part that keeps a file of its own beside each of the book's (<slot><ext>, and current<ext>), or
// only wants to know when the book is read and written. Everything runs on the control thread; `loaded`
// runs before the game's thread may use the load's book, so the part owns the book there.
struct BookWatcher {
    const wchar_t* ext = nullptr;    // ".campaign"; nullptr: no file
    std::string (*save)() = nullptr;  // its text, when the book's file is written (empty: none written)
    // The load's book is in (`text`: its file beside it, nullptr when there is none). Not called when
    // the book in memory is kept (Source::Keep): the part keeps its own then too.
    void (*loaded)(const LoadedBook& book, const std::string* text) = nullptr;
    // The book is about to be written beside `slot` (what changes after this may not be in it).
    void (*writing)(const std::string& slot) = nullptr;
};
// Before the first load (the features' first switch read). At most kMostWatchers.
void WatchBook(const BookWatcher& watcher);

// The book is the running load's: the game's thread may move, accrue and pay. False between a load
// and its book, and with liberation.txt off. `load`: its number (another one: another load's book).
// The game's thread.
bool BookReady(uint32_t* load = nullptr);

// The control thread (twice a second): liberation.txt, the book's files and the log.
void ReadSwitch(const std::wstring& dir);

// Every image of the main view, the game's thread: the load watch, the book's places and the
// loop.
void NoteImage(bool gameplay, bool menu);

// The feature table's row (src/feature/Features.cpp).
feature::Feature& TableRow();

}  // namespace tsv::territory
