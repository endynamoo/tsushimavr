#pragma once

// Jin's moves on his own clock in Mushin's focus, in the game (MoveSolve.h, docs/MUSHIN.md "The
// move solve"), and the read-only probe of the move solve (movement_probe.txt).

#include <cstdint>
#include <string>

namespace tsv::feature {
class Feature;
}  // namespace tsv::feature

namespace tsv::movesolve {

// Once at start (CameraProbe, beside mushin::InstallLayers): every site's bytes and the callers'
// calls are checked, each found or not found is logged, and the hooks go in. They do nothing
// outside Mushin's focus (and without the probe).
void Install(uintptr_t base);

// The control thread: mushin_layers.txt's "solve" (on unless "solve off"). Logged when it changes,
// with the reason when it cannot be on.
void SetSolve(bool wanted);

// The control thread: movement_probe.txt is there (`dir` the game's folder). One CSV line per
// solve for Jin into movement_probe_<date>.csv in that folder.
void SetProbe(bool on, const std::wstring& dir);

// The game's thread, each image (mushin::JinTime): the focus slot's `focusScale` for Mushin (1:
// none), `real` his real time's factor (1/scale with his share), `clock` the dilation the mod
// holds on him now (real x the momentum; 1 when none). The log as the focus begins, each second
// in it, and as it ends.
void SetClock(float focusScale, float real, float clock);

// The move's commit hook (RoomMove.cpp, +0x93FBE5), each of Jin's updates: true when every
// solve of his since the last update ran on his clock and is one the old stretch is no longer
// made for (the walk/run skill's, the default's).
bool TakeCovered();

// The move's commit hook, each of Jin's updates (Mushin's speed, MushinSpeed.h): true when every
// solve of his since the last call was the walk/run skill's and none ran the gravity branch (his
// ground run: no jump, vault, fall, landing, dodge or roll, pair or other skill).
bool TakeWalkGround();

// The move's commit hook, each of Jin's updates (the attack lunge, Lunge.h): true when every solve
// of his since the last call was the walk/run skill's or the default's (standing: no skill moved
// him) and none ran the gravity branch: on the ground, and no jump, vault, fall, landing, dodge,
// roll, pair or other skill. True when there was no solve. Its own marks, apart from
// TakeWalkGround's.
bool TakeSteady();

// Any thread: the solve path is on and in (the "solve" word and every check).
bool Ready();

// Any thread: Jin's jump flies on his own clock in Mushin's focus (JumpClock.h: the solve layer
// on and the jump's flight hooked), so the jump in the focus is the jump outside it (BigJump).
bool AirOnClock();

// Any thread, for the "Mushin: move" log: the walk/run's acceleration limit as the game asked it
// and as mushin.txt's "grip" made it (cm/s^2, the last seen), how many of his walk/run solves
// were given the grip, and how many turns `turn` (both counts since the start).
void GripSeen(float* accelGame, float* accelMade, uint32_t* gripped, uint32_t* turned);

// The feature table's row (src/feature/Features.cpp, docs/FEATURE-BASE.md P3): its install.
feature::Feature& TableRow();

}  // namespace tsv::movesolve
