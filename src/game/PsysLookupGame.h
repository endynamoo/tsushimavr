#pragma once

#include <cstddef>
#include <cstdint>

#include "game/EffectCatalogue.h"
#include "game/PsysIndex.h"

// Finding the game's particle systems (psys, resource kind 0x3C8) by the hash of their names, for
// Chi-Homura and grass touch (docs/CHI-HOMURA.md "Where the fire is"). Read only: nothing here
// calls the game. The order and the row's holder are EffectCatalogue.h's (tested there).
namespace tsv::psyslookup {

// An object's prefab table ([[[object+0x28]+0x30]]), or 0.
uintptr_t PrefabTable(uintptr_t object);

// A table's rows and count (read checked), false when it is not a table.
bool TableRows(uintptr_t table, uintptr_t* rows, int32_t* count);

// Row `i` of `rows`: its hash and its resource (the holder's first word), false when unreadable.
bool Row(uintptr_t rows, int32_t i, uint64_t* hash, uintptr_t* res);

// Whether `res` is a particle system (its kind at +0x10 is 0x3C8).
bool IsPsys(uintptr_t res);

// The psys named `hash` in `table` (the game's binary search, signed), or 0.
uintptr_t PsysIn(uintptr_t table, uint64_t hash);

// The tables to look in, in order (fxcat::SearchOrder): the katana and its parents, Jin and his
// parents (Jin's chain first unless `bladeFirst`), then Jin's things. Either object may be 0.
int Owners(uintptr_t jin, uintptr_t katana, bool bladeFirst, fxcat::Owner* out, int room);
inline constexpr int kMostOwners = 48;

// Where a psys was found.
struct Found {
    uintptr_t res = 0;
    fxcat::Source source = fxcat::Source::Jin;
    uintptr_t owner = 0;  // the object whose table (or, for Live, the instance)
    uintptr_t table = 0;
    int searched = 0;     // how many tables were read
    psysindex::Entry global;  // Source::Global: how the scan found it
    bool scanning = false;    // not found while the global scan still runs (or was just asked)
};

// The psys `hash`: the tables in order, then a live psys under Jin or the katana whose own name
// hash (+0x18) it is, then the global scan's index (PsysIndexGame.h; a miss asks the scan). `skip(object)` leaves out a live instance (a caller's own). 0 if none.
uintptr_t Find(uintptr_t jin, uintptr_t katana, bool bladeFirst, uint64_t hash, Found* found,
               bool (*skip)(uintptr_t object) = nullptr);

// "Jin's table (owner X, table Y)" or "NOT in any of N table(s) ..." for the log.
void Describe(const Found& f, char* out, size_t size);

}  // namespace tsv::psyslookup
