#pragma once

// The role map's game side (RigMap.h): the hero's own rig names kept from his model, the worn
// model's rig read and mapped once per model, and the map the pose hook runs the VR body through.
#include <cstdint>
#include <string>

#include "game/RigMap.h"

namespace tsv::rigmap {

// The game's thread (the samurai creator's image): the hero's model data `def` worn now. `wanted`:
// creator.txt asks for another body (`body heroine`); a rig not the hero's is mapped only then.
void NoteWorn(uintptr_t def, bool wanted);

// The pose hook: the joint count of the mapped rig (0: none armed), and its map.
uint32_t ArmedCount();
const Map* Armed(uint32_t count);

// The first load of a run (before his model was ever worn): his 655 rig names read from `def`, his
// registered node (appearance::RegisteredModel): its own data [node+0x28] first (read as NoteWorn
// reads a pawn's model data), then the node itself (research 13.4). True when read (exactly his
// joint count, names that look like a rig's); once a run. Any thread (one writer of the names at a time). When
// his own model is worn later, NoteWorn compares and logs whether the names were the same.
bool NoteHisRigEarly(uintptr_t def);

// tsushimavr_rig.ini in `dir` (RigMap.h kRigFileName): his names from an earlier start, so the first
// hero of this one can already be hers. The control thread, twice a second:
//   - the first call that wants her (`wantHer`) before any model was read, reads it;
//   - once his names were read from his own model worn, writes it if it is not there or not the same;
//   - `worn`: a hero's model was read in this run (the first spawn went well).
// A start that ended before any model was read, with the file in use, leaves tsushimavr_rig.try: the
// next start does not use the file (the old way: the Man first, then the swap) and removes the mark.
void KeepHisRig(const std::wstring& dir, bool wantHer, bool worn);

// The hero's own rig names have been read in this run (the swap needs them first: SwapReady).
bool HisRigKnown();

// Whether the heroine's model may be returned at the next spawn (SamuraiCreatorGame.cpp's model
// pick): his rig known, and no refusal of hers in this run. `why` (if given): the reason when not.
bool SwapReady(const char** why);

// For the readers of the hero's palette OUTSIDE the pose hook (any thread): his joint number `jin`
// on the worn model's rig. While a rig is mapped (the heroine's, `body heroine`) the same name's
// joint there (RigMap.h WornOf; -1 none); otherwise `jin` itself (the hero's own rig: unchanged).
int WornJoint(int jin);

// For the readers that learn "the hero's names" from the player's pawn (ragdoll, hit reactions,
// decapitation, dismemberment: an enemy's rig is matched to his by name): when the pawn wears the
// heroine's 658-joint rig and his own 655 names were read earlier in this run, `*count` and
// `*hashes` become his (655, our copy of them) so those readers keep working on enemies. True when
// replaced. With any other rig nothing changes (the hero's: as before).
bool HisNamesFor(int32_t* count, uintptr_t* hashes);

}  // namespace tsv::rigmap
