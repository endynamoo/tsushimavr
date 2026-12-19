#pragma once

// Ki in the game (Ki.h, the design: build/housekeeping/captures/KI-SYSTEM-DESIGN.md stage 1).
// The mod's abilities ask these instead of mushin::ReadJinResolve / SpendJinResolve. With ki.txt
// `off` every call here goes back to the game's Resolve (the old path), so A/B needs no rebuild.

#include <cstdint>
#include <string>

#include "game/Ki.h"

namespace tsv::ki {

// The one pool.
Pool& The();

// Ki is in charge of the mod's abilities (no `off` in ki.txt).
bool On();
// The mod's abilities cost nothing: ki.txt `free` while Ki is on; infinite_resolve.txt while
// it is off (the old meaning).
bool Free();
// Ki pays for the gadgets: on, and no `gadgets ammo` in ki.txt (GadgetKiGame.h Active asks this).
bool GadgetsPay();
// "Ki" or "Resolve", for the abilities' log lines.
const char* Unit();
// What `a` costs: the Ki table's while on, else `resolveCost` (the ability's own file's).
float Cost(Ability a, float resolveCost);
// Mushin's drain while on (ki.txt mushin_drain, mushin_swing): `drain` and `swing` replaced.
void MushinCosts(float* cost, float* drain, float* swing);

// What there is to spend: Ki while on (always known), else the game's Resolve (base: the game's
// image; false when it is not known).
bool Read(uintptr_t base, float* have);
// A one-off cost of `amount` (the caller checked first): Ki's Pay while on (its cooldown
// starts), else the old Resolve spend. False: not spent.
bool Pay(uintptr_t base, Ability a, float amount);
// A running cost: as much as there is, at most `amount`. False: nothing could be taken.
bool Spend(uintptr_t base, Ability a, float amount);
// The last Pay of `a` back (the effect did not go). Ki only (Resolve was never refunded).
void Refund(Ability a, const char* why);

// Every refusal of a cost or a cooldown: never silent. Two short pulses for not enough, one long
// soft one for a cooldown, the banner ("Chi-Homura: 1 key, you have 0") and one `ki:` line.
// Any thread. `leftMs`: the cooldown's time left.
void Refuse(const char* name, Refusal why, float have, float need, uint64_t leftMs = 0);
inline void Refuse(Ability a, Refusal why, float have, float need, uint64_t leftMs = 0) {
    Refuse(AbilityName(a), why, have, need, leftMs);
}

// A gain (any thread): the table's amount for `s`, logged with `what`.
void Earn(Source s, const char* what);

// Ibuki (IbukiGame.h): the pool filled to `most` at once, logged as `s` (Source::Ibuki).
// Returns what was added (0: full, or ki.txt off: nothing is filled then).
float Fill(Source s, const char* what);

// One slot more than `most` for a while, filled (the challenge's grant for the Iai chain,
// 2026-12-18): logged with the numbers. Ki off: nothing (false).
bool GrantSlot(float slots, const char* why);
// The grant taken back: `most` as it was, Ki over it trimmed; logged. Nothing given: nothing.
void EndGrant(const char* why);
// Whether a grant is out.
bool Granted();

// ki levels (ki_levels.txt, docs/KI-LEVELS.md 6): the Ki slots the worn gear adds over `most`
// (0 to 2), set when they change (KiLevelGame.cpp, about once a second): logged with the numbers.
// Ki off: kept for when it is on, and said so.
void SetGearSlots(int slots, const char* why);

// A short line over the Ki readout (the refusal's place, kRefuseMs), no pulse: "Ibuki: Ki full".
// Any thread.
void Announce(const char* text);

// ki.txt read (the XR thread, when it changed).
void SetSettings(bool exists, const std::string& text);

// Ki's readout has the banner strip now (Tick's last): the Resolve readout waits while it does
// (ResolveHud.h, InfiniteResolveGame.cpp SyncHud). Any thread.
bool ReadoutUp();

// Once an input frame (the XR thread): the defense bus's parries and dodges, the regen out of
// combat, the floor after a load or a respawn, the second pulse of a refusal and the readout.
// base: the game's image (0 before it is known).
void Tick(uintptr_t base, uint64_t now);

}  // namespace tsv::ki
