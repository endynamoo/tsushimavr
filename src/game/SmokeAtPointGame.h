#pragma once

#include <cstdint>

// The game's own quick-fire ammo made at a point with no throw (SmokeAtPoint.h, the rules and
// the addresses): Kage-Kubi's smoke bomb. Found at the start (the log says found or not);
// not found, Spawn makes nothing and Kage-Kubi throws the smoke bomb the old way.
namespace tsv::smokeatpoint {

// At the start (CameraProbe.cpp): finds the spawn and the fuse, and logs what it found.
void Install(uintptr_t base);

// Whether the spawn was found; `fused`: and the bomb's fuse with it.
bool Ready(bool* fused = nullptr);

// The game's thread only (RealHit's camera update, where Kage-Kubi's run is): makes quick-fire
// ammo `ammo` (0 to 30; the smoke bomb 19) at `place` (cm, the world) raised by `lift`, and a
// bomb is fused to go off `fuse` seconds from now. `why` for the log. Returns the object, or 0
// (not found, a place not sane, the game made nothing, or its code faulted: then never again).
uintptr_t Spawn(int ammo, const float place[3], float lift, float fuse, const char* why);

// Any thread, each image (Kage-Kubi's Drive): logs what the made ammo did (started, set off,
// or not) at about 0.25 s and at the end (at most 2 s).
void Watch();

}  // namespace tsv::smokeatpoint
