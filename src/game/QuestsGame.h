#pragma once

#include <cstdint>
#include <string>
#include <vector>

#include "game/QuestBook.h"

namespace tsv::feature {
class Feature;
}  // namespace tsv::feature

// The quest book's game side (quests.txt; the rules in QuestBook.h, the research and the design in
// docs/QUEST-ACTS-RESEARCH.md). Shipped with `on` (alert and journal):
//   - the quest book, fed by the territory book's moves and levels (TerritoryGame.h), found again
//     on every load; each quest's opening, change and end logged ("quests: ...");
//   - our Act, the war phase (QuestBook.h PhaseOf), logged and kept in tsushimavr_quests.ini in the
//     mod's save folder (ModSaveGame.h PlayerFolder) with the journal's pick; never the game's save;
//   - `alert`: one voice for the headset banners of quests (raids' and fortress_react's go through
//     ShowAlert / ShowBanner here too);
//   - `journal`: the "Tales" view on the war table (WarTable.h TalesPage).
// The dev word `probe` (read only): a detour of the game's text lookup Find(dict, tbid) at
// +0x4F1C50 (its bytes checked first) logs each text id and its text once, and every 10 s the
// live message, waypoint and map-icon objects are counted through the class registry. `hud` and
// `map` are the second step, scaffolded and off. Nothing here writes the game's task graph.
namespace tsv::quests {

// quests.txt in `dir` (the game folder), live; the book, the phase, the ini and the probe's log
// lines. Control thread, twice a second.
void ReadSwitch(const std::wstring& dir);

// Every image of the main view, the game's thread: the load watch and the probe's object counts.
void NoteImage(bool gameplay, bool menu);

// The one voice for quest banners (raids.txt's alerts, fortress_react.txt's level banners, the
// book's own): shown in the headset (xr/DebugPanelLayer.h) as before; the same text again
// within 2 s is dropped. `source` names the part. Any thread; never blocks.
void ShowAlert(const char* source, const std::string& title, const std::string& body, uint64_t ms);
void ShowBanner(const char* source, const std::string& text, uint64_t ms, float yawDeg, float pitchDeg);

// The war table's "Tales" view (WarTable.h, QuestBook.h Journal). `known`, `x`, `y`: the player
// (world cm). Any thread.
Journal JournalNow(bool known, float x, float y);

// The journal's row picked: that quest tracked (picked again: the pick cleared), kept in the ini.
// False when it is not an open quest. Any thread.
bool Track(uint64_t id, std::string* status);

// The feature table's row (src/feature/Features.cpp).
feature::Feature& TableRow();

}  // namespace tsv::quests
