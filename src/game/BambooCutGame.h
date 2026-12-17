#pragma once

#include <cstdint>

#include "game/BambooCut.h"

// The bamboo stand's stalks cut the game's own way (BambooCut.h; docs/WALKUP-INTERACTIONS.md section
// 13), the game's side: it finds a stand's stalks, asks each for the game's own clean cut, puts that
// cut where the blade went, pushes the tops, takes them away later and makes the stalks whole again.
// All of it on the game's thread (each image) but Met and the hook on the piece's maker.
namespace tsv::bamboocut {

// The game's code found by its bytes; without it nothing is cut (the stalks stay whole, as before).
void Install(uintptr_t base);
void Remove();

inline constexpr int kStalksFound = 8;

// The whole stalks within 2 m of a stand at `pos` (level), found with rays across it at the height of
// the samurai's chest (`feet`), each once. `jin`: the one the rays leave out. -1: no ray may be cast
// here now.
int FindStalks(const float pos[3], float feet, uintptr_t jin, uintptr_t out[kStalksFound]);
// The swing path: its blade met this bamboo breakable (any thread). Fell takes it too, if the rays missed it.
void Met(uintptr_t prop);

// Cuts the stalks of `found` and those met in the last 2 s near `pos`. How many came apart.
int Fell(const float pos[3], const uintptr_t* found, int count, const Blade& blade, const Fall& fall, uint64_t now);
// Each image: the stumps kept as they were cut, their collision back, the tops watched and taken away,
// a restore that is due.
void Step(uint64_t now);
// The stand at `pos` (null: the last one cut) is offered again: its stalks whole again (`wait` ms from
// now), and their tops gone.
void Restore(const char* why, uint64_t now, uint64_t wait = 0, const float* pos = nullptr);
// A load: what was cut is the old world's; nothing of it is touched again.
void Forget();

}  // namespace tsv::bamboocut
