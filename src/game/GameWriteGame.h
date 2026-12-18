#pragma once

// The memory gate's game side (core/GameWrite.h, docs/MEMORY-SAFETY.md): what bumps the world
// generation, seen once per image of the main view.
#include <cstdint>

namespace tsv::game {

// The game's thread, each image of the main view (CameraProbe.cpp OnSetPose, before the feature
// table's images): the view's hero (0 when not known), whether it is the title menu's camera, and
// the image's time. Reads Jin's life (JinState.h) itself; bumps the generation on a death, the
// respawn, a new hero object, the title menu and a pause in images (a load).
void NoteWorld(uintptr_t jin, bool menu, uint64_t nowMs);

}  // namespace tsv::game
