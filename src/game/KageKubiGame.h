#pragma once

#include <cstdint>
#include <string>

#include "game/KageKubi.h"
#include "game/R3Tap.h"

// Kage-Kubi, the game's side (docs/KAGE-KUBI.md). The rules are in KageKubi.h. kage_kubi.txt is a
// development switch: on with no file, "off" in it turns it off, its words tune it.
//
// The threads: the pad's (HeadTracking.cpp) takes the right stick click while the tanto is in
// the hand (TakeClick), and drops the smoke bomb (TakeSmokeAsk ... SmokeDropEvent); the pose job
// (CameraProbe.cpp, after Mushin) checks the click and picks the enemy (Drive); RealHit's camera
// update blinks Jin to him and hands Jin to the game's move (TakeTarget ... Finished); the
// headset's vignette pass draws the black-out (FadeNow).
namespace tsv::kagekubi {

// The control thread: whether kage_kubi.txt is there, and its text.
void SetSettings(bool exists, const std::string& text);
Settings Current();

// The pad's thread, as the right stick click's tap (R3) begins, after Chi-Homura's (R3Tap.h
// AtPad): Ask (the switch on, the tanto in the right hand or at the hip with `autodraw`: the pose
// job checks it and picks the target on its next image) or Crouch (`why` says why).
r3tap::Owner TakeClick(r3tap::Why* why);
// The pad's thread, each update: the pose job gave an asked tap back to the crouch (no target,
// or a state where Kage-Kubi never goes; R3Tap.h AtJob), once.
bool TakeCrouchBack();
// The tanto's draw (CameraProbe.cpp): a Kage-Kubi from the hip wants the tanto snatched into the
// right hand now (until kAutoDrawMs after its start). AutoDrawn: done (or given up), for the log.
bool AutoDrawWanted();
void AutoDrawn(const char* how);
// RealHit's hit path: a smoke assassination landed; the n-th of this smoke's chain.
int NoteSmokeKill();

// The pose job, each image: a click waiting is checked (KageKubi.h Gate) and, if nothing refuses
// it, the nearest enemy in front is the target, the cost is spent, the black-out starts.
void Drive(uintptr_t base, bool riding);

// RealHit's camera update: the target of a Kage-Kubi that began, once, or 0.
uintptr_t TakeTarget();
// RealHit's camera update (the game's thread), as the blink begins: with `smoke at start` or
// `both` (SmokeAtPoint.h Plan), the game's smoke bomb is made where Jin leaves.
void BlinkBegan(uintptr_t jin);
// RealHit, when its run is over (`why` for the log): the next may come after the cooldown.
// `killed`: the pair killed him; `place` (or null) where he lies: the smoke goes there (the
// game's thread: made there at once, SmokeAtPoint.h; else thrown the old way by the pad).
void Finished(uintptr_t target, bool killed, const float* place, const char* why);
// Any thread: a Kage-Kubi runs (from the click to its end).
bool Running();
// Any thread: Kage-Kubi's slowdown has the world now (KageKubi.h SlowScale): no game moves then,
// as in Mushin's focus (their times would run short in the slowed time).
bool Slowed();
// RealHit's camera update: the slowdown ends now (the world back to 1 at once, no ease), for one
// of the game's paired moves whose other half would play in the slowed time (StabAnim.h).
void EndSlow(const char* why);
// Any thread: Kage-Kubi's slowdown started now for another ability (`who` for the log), with
// kage_kubi.txt's slow and its length; false when it slows nothing (`slow 1`). Genjutsu's swap.
bool StartSlow(const char* who);

// The headset's vignette pass: how dark the view is now (0 to 1), and whether the pass is
// needed (the switch on with a fade: made at the start, not at the first blink).
float FadeNow();
bool FadeWanted();

// --- The smoke ----------------------------------------------------------------------------
// The pad's thread: a smoke drop was asked for (the place where it goes), once.
bool TakeSmokeAsk(float place[3]);
// The pad's thread: the drop's steps, for the log and the chain (KageKubi.h SmokeDrop).
// Pressed: RB went to the game with the smoke bomb as its tool: the smoke chain starts.
void SmokeDropEvent(DropEvent event, uint64_t now, int tool);
// The game's thread (the ammo's launch): the smoke bomb of Kage-Kubi's drop is being launched
// now: where it should land, if one is expected (within 1.5 s of RB). Once per drop.
bool TakeSmokeLaunch(uint64_t now, float to[3]);
// The game's thread, after TakeSmokeLaunch: its launch was turned onto him, or not.
void NoteSmokeLaunched(uint64_t now, bool turned);
// The pad's thread: the drop's launch was seen since `since`.
bool SmokeLaunchedSince(uint64_t since);
// The inventory's setter (CameraProbe.cpp): the smoke bomb's count the game sets while the drop
// runs; with `smoke cost 0` the throw does not lower it. Returns the count to write.
int KeepSmokeCount(int was, int wanted);
// The pad's thread: with `smoke cost 0` and none left, the mod gave one (that one is spent).
void NoteToppedUp(bool toppedUp);
// Any thread: whether `at` (cm, the world) is in the live smoke of a Kage-Kubi (the tanto may
// assassinate an aware enemy there: TantoLook).
bool InSmoke(const float at[3]);

}  // namespace tsv::kagekubi
