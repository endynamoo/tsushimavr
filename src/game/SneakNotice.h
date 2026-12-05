#pragma once

#include <cstdint>

// The enemies' noticing while Jin is crouched (sneak.txt `notice`, docs/SNEAK.md). Two mid
// hooks where the game fills an onlooker's awareness meter (aware.cpp, +0x9541DA and
// +0x959461: meter + rate * dt): while the crouch keeper reads Jin crouched, the rate for Jin
// is scaled by `notice` in its register, before dt. No memory writes. The math is
// game/Sneak.h NoticeRate.
namespace tsv::sneak {

// base: the game's image. The hook is made only if the game's code there is as expected.
void InstallNotice(uintptr_t base);
void RemoveNotice();
// From the control thread: sneak.txt's `notice` (0.1 to 1).
void SetNotice(float notice);
// From the pose (CameraProbe.cpp KeepCrouch): the keeper's read of the game's crouch.
void PublishCrouch(bool crouched);

}  // namespace tsv::sneak
