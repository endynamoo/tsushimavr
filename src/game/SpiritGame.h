#pragma once

#include <cstdint>
#include <string>

#include "game/JinDown.h"
#include "game/Spirit.h"

namespace tsv::feature {
class Feature;
struct ImageCtx;
}  // namespace tsv::feature

// The vengeful spirit, the game's side (spirit.txt; the rules in Spirit.h, the research in
// docs/SPIRIT-RESPAWN.md). After the spirit start: the Legends spawn smoke on Jin at every spawn,
// death made final (an inline hook on the revive's cost, +0x8E6E60, byte-checked with both of its
// callers), and in hard mode the weapons dropped at a death left where they fell.
namespace tsv::spirit {

// At the mod's start (the row's install): the revive's cost and its two callers checked and the
// cost hooked (it changes nothing until final death is on and the gate is open).
void Install(uintptr_t base);
void Remove();

// spirit.txt, twice a second (control thread).
void ReadSwitch(const std::wstring& dir);

// Every image of the main view (the game's thread): the gate, Jin's life, the spawns.
void NoteImage(const feature::ImageCtx& image);

// Each blend (the game's thread): the Legends psys started, waited for, let go.
void GameTick();

// The body block (the game's thread): the game's smoke bomb at Jin's feet when asked.
void Step(uintptr_t jin);

// Any thread: the settings as last read.
Settings Current();

// Any thread: hard mode keeps the weapons Jin dropped at his death where they fell: the
// give-backs of the reload and of "alive again" (CameraProbe.cpp) are skipped. `site` is logged.
bool KeepWeaponsAtDeath(const char* site);

// Any thread: death is final now (the revive is refused).
bool DeathIsFinal();

// The down is the dying (JinDown.h, 2026-12-18). The return address of the downed update's own
// submit of the samurai's killing hit (+0xB8685B), once its call was checked at the install; 0 if
// not (then OnDownHit drops nothing).
uintptr_t DownKillReturn();
// The game's thread, the hits' submit (BlockHit.cpp OnSubmit): a hit on the samurai by `striker`'s
// weapon (0: not an enemy's), attack `id`; `fromDownEnd` it is the downed update's own killing hit;
// `pairState` the samurai's comp +0x10B0. With final death and the samurai downed: Drop (the caller
// drops it: no damage, no reaction) counts it as a blow and cuts the down's end by spirit.txt
// `down_blow` (the hook on +0x8FB990); Game and Pair go to the game; Pass as before.
jindown::DownHit OnDownHit(uintptr_t striker, uint32_t id, bool fromDownEnd, int32_t pairState);

// "Jin died" and its kin, on the game's thread as Jin's life changes (Spirit.h DeathEvent): for
// other features (weapon release at death...). At most 8 listeners; the same one is added once.
using DeathListener = void (*)(DeathEvent event, uintptr_t jin);
void OnDeath(DeathListener listener);

// The feature table's row (src/feature/Features.cpp, docs/FEATURE-BASE.md).
feature::Feature& TableRow();

}  // namespace tsv::spirit
