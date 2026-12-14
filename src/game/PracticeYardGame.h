#pragma once

#include <cstdint>

// The training yard's game side (PracticeYard.h has the plan and the pure part; the lessons and
// the coach are TrainingYardGame.h).
namespace tsv::practiceyard {

// The VR main menu's "Training yard" (main_menu.txt `yard`), when its load is queued: the next
// time Jin settles in the world, the yard starts. Any thread.
void Arm();

// The in-game VR menu's Training yard page. Any thread; done on the game's next tick.
void StartHere();       // Start: the yard where you stand (no load)
void Leave();           // Leave the yard: ended, the dummies let go
void ResetDummies();    // every dummy let go and made again
void SetSparring(bool on);  // the sparring partner (the middle post's dummy fights back)
bool Sparring();        // the page's toggle (the lessons may also ask for it)

// The game's thread, each camera update (enemies::HordeTick, after the spawn system's tick): the
// head (world, cm), where it looks (radians, 0 is +X), and whether Jin is played.
void Tick(const float eye[3], float yaw, bool playing);

// Whether `person` is one of the yard's dummies now. Any thread.
bool IsDummy(uintptr_t person);

// Whether the yard runs now (its safety rules hold: no final death, the calm, no challenge, ammo
// not used up). Any thread.
bool Running();

// Whether it is armed or running (the page's Start / Leave row). Any thread.
bool Active();

// The dummies up now (near and far), for the page. Any thread.
int DummiesUp();

}  // namespace tsv::practiceyard
