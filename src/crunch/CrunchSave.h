#pragma once

// crunch::save: the API the 0.2 systems (zones, raids, the war table, loadouts) use for
// the state the game will not keep (docs/CRUNCH-SAVE.md). Every call is thread safe: the
// state is behind one lock, and file writes behind another, so a game thread, the mod's
// threads and a hook on the game's save thread may all call in.
//
// The state in memory is the game's current save. When the game saves a slot, the mod
// writes it to tsushimavr_saves/slot_<slot>.json (OnGameSaved); when the game loads a slot,
// it is read back (OnGameLoaded). Until the game's slot is known (or if the hooks are
// missing), the slot is kFallbackSlot, one "current" save.
//
// Nothing here runs in the game unless crunch.txt is in the game folder
// (game/CrunchSaveGame.h); without it, Init is never called and every call is a no-op on an
// empty state.

#include <cstdint>
#include <functional>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include "crunch/SaveFormat.h"
#include "crunch/SaveFile.h"

namespace tsv::crunch::save {

inline constexpr const char* kFallbackSlot = "current";
inline constexpr const wchar_t* kSaveFolder = L"tsushimavr_saves\\";

// dir: the folder for the files (with a trailing slash). Empties the state; the slot is
// kFallbackSlot until a load names one. Does not read a file.
void Init(const std::wstring& dir);
bool Ready();  // Init was called

// Zones. An unknown zone is Occupied, changed at 0, with no raid.
Zone Get(std::string_view zone);
bool Has(std::string_view zone);
// A new state: its change clock is the play clock now. The raid timer is kept.
void Set(std::string_view zone, ZoneState state);
void Set(std::string_view zone, const Zone& value);  // as it is
// The raid in `seconds` of play from now; kNoRaid (or less than 0) for none.
void SetRaidIn(std::string_view zone, double seconds);
std::vector<std::pair<std::string, Zone>> Zones();

// Free-form flags: unlocks ("true"/"false") and values such as a loadout's name.
bool Flag(std::string_view name);  // "true" or "1"
void SetFlag(std::string_view name, bool on);
std::string Value(std::string_view name, std::string_view fallback = {});
void SetValue(std::string_view name, std::string_view value);
void ClearFlag(std::string_view name);

// The play clock (seconds): advanced by the game's own clock while it runs.
double PlayClock();
void AdvancePlayClock(double seconds);

// The game saved / loaded a slot ("auto", "manual_0003", or kFallbackSlot). OnGameSaved
// writes the state to the slot's file; OnGameLoaded replaces the state with it (the
// defaults if there is none). An invalid slot id is taken as kFallbackSlot.
bool OnGameSaved(std::string_view slot);
LoadResult OnGameLoaded(std::string_view slot);
std::string CurrentSlot();
bool Dirty();  // changed since the last save or load

// Called after a save or load, outside the lock, on the thread that saved or loaded.
using Listener = std::function<void(std::string_view slot)>;
int OnSavedListener(Listener listener);
int OnLoadedListener(Listener listener);
void RemoveListener(int id);

State Snapshot();
void ResetForTests();

}  // namespace tsv::crunch::save
