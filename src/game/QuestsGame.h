#pragma once

#include <cstdint>
#include <string>
#include <vector>

#include "game/QuestBook.h"

namespace tsv::feature {
class Feature;
}  // namespace tsv::feature

// The quest book's game side (quests.txt; the rules in QuestBook.h, the research and the design in
// docs/QUEST-ACTS-RESEARCH.md). Shipped with `on no_banner pin` (alert, journal, pin; the mod's ink banners, owner 12-16):
//   - the quest book, fed by the territory book's moves and levels (TerritoryGame.h), found again
//     on every load; each quest's opening, change and end logged ("quests: ...");
//   - our Act, the war phase (QuestBook.h PhaseOf), logged and kept in tsushimavr_quests.ini in the
//     mod's save folder (ModSaveGame.h PlayerFolder) with the journal's pick; never the game's save;
//   - `alert`: one voice for the headset banners of quests (raids' and fortress_react's go through
//     ShowAlert / ShowBanner here too);
//   - `journal`: the "Tales" view on the war table (WarTable.h TalesPage);
//   - `banner`: quest alerts as the game's own banner with our text (docs/QUESTS-GAME-UI-
//     RESEARCH.md 1): PostMessage +0x6EF210 on the game's thread, our own text ids answered by the
//     text lookup's detour (+0x4F1C50); the headset banner is the fallback;
//   - `pin`: the guiding wind at the quest picked on the war table (3a): the CHeroDestination's
//     own SetFollowed +0x9665A0 on its place's destination (which follows its waypoint too; the
//     waypoint's setter +0x96E760 on a destination broke its banner pointer: crash 2026-12-16,
//     QuestBook.h GuardPinTarget). Ours is let go when the quest ends,
//     another is picked or pin is off; the place is kept in the ini first (pinned=), so a load
//     lets go of a follow the game saved. A place the player already followed is left alone.
// The dev word `probe` (read only): a detour of the game's text lookup Find(dict, tbid) at
// +0x4F1C50 (its bytes checked first) logs each text id and its text once, and every 10 s the
// live message, waypoint and map-icon objects are counted through the class registry. `hud` and
// `map` are the second step, scaffolded and off. Nothing here writes the game's task graph; pin
// sets only the destination's follow (its own setter, as a mission's end and a load do).
// `tales` (with `on`; TalesBridge.h, docs/TALES-BRIDGE.md): the game's own tales read on the
// game's thread (the task graph's mission nodes, 1024 slots an image, a pass every 10 s): counted,
// their moves and the followed tale logged; the player's track of one of our camps in the game's
// journal or map adopted as our pick. `tales_follow` (dev): the picked camp's tale followed as the
// game's own through its SetFollowedMission +0x6D68D0 (after GuardFollow and its CanFollow), let
// go while still ours; never forced back.
namespace tsv::quests {

// quests.txt in `dir` (the game folder), live; the book, the phase, the ini and the probe's log
// lines. Control thread, twice a second.
void ReadSwitch(const std::wstring& dir);

// Every image of the main view, the game's thread: the load watch and the probe's object counts.
void NoteImage(bool gameplay, bool menu);

// The one voice for quest banners (raids.txt's alerts, fortress_react.txt's level banners, the
// book's own). quests.txt `banner` (shipped): the game's own banner (PostMessage +0x6EF210, kind
// 0x09 Alert, banner_tale 0x44 MissionStart) with `native` as its text (empty: worked out from
// the rest, QuestBook.h NativeLine), put up on the game's thread in play with no menu up; the
// headset banner (xr/DebugPanelLayer.h) when that call is not this build's, failed, or waited
// 15 s. The same text again within 2 s is dropped. `source` names the part. Any thread; never
// blocks for long.
void ShowAlert(const char* source, const std::string& title, const std::string& body, uint64_t ms,
               const std::string& native = std::string());
void ShowBanner(const char* source, const std::string& text, uint64_t ms, float yawDeg, float pitchDeg,
                const std::string& native = std::string());

// The war table's "Tales" view (WarTable.h, QuestBook.h Journal). `known`, `x`, `y`: the player
// (world cm). Any thread.
Journal JournalNow(bool known, float x, float y);

// The journal's row picked: that quest tracked (picked again: the pick cleared), kept in the ini.
// False when it is not an open quest. Any thread.
bool Track(uint64_t id, std::string* status);

// The game's own text for one of its text ids (at most 60 bytes), "" when it has none or the lookup
// is not this build's. Read only. The game's thread.
std::string GameText(uint64_t textId);

// The feature table's row (src/feature/Features.cpp).
feature::Feature& TableRow();

}  // namespace tsv::quests
