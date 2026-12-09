#pragma once

#include <cstdint>

// The practice yard's game side (PracticeYard.h has the plan and the pure part).
namespace tsv::practiceyard {

// The VR main menu's "Practice yard" (main_menu.txt `yard on`), when its load is queued: the
// next time Jin settles in the world, the yard starts. Any thread.
void Arm();

// The game's thread, each camera update (enemies::HordeTick, after the spawn system's tick): the
// head (world, cm), where it looks (radians, 0 is +X), and whether Jin is played.
void Tick(const float eye[3], float yaw, bool playing);

// Whether `person` is one of the yard's dummies now. Any thread.
bool IsDummy(uintptr_t person);

}  // namespace tsv::practiceyard
