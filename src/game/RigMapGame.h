#pragma once

// The role map's game side (RigMap.h): the hero's own rig names kept from his model, the worn
// model's rig read and mapped once per model, and the map the pose hook runs the VR body through.
#include <cstdint>

#include "game/RigMap.h"

namespace tsv::rigmap {

// The game's thread (the samurai creator's image): the hero's model data `def` worn now. `wanted`:
// creator.txt asks for another body (`body heroine`); a rig not the hero's is mapped only then.
void NoteWorn(uintptr_t def, bool wanted);

// The pose hook: the joint count of the mapped rig (0: none armed), and its map.
uint32_t ArmedCount();
const Map* Armed(uint32_t count);

// The hero's own rig names have been read in this run (the swap needs them first: SwapReady).
bool HisRigKnown();

// Whether the heroine's model may be returned at the next spawn (SamuraiCreatorGame.cpp's model
// pick): his rig known, and no refusal of hers in this run. `why` (if given): the reason when not.
bool SwapReady(const char** why);

}  // namespace tsv::rigmap
