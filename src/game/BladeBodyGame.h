#pragma once

#include <cstdint>
#include <string>

#include "game/BladeBody.h"

// blade_body.txt (BladeBody.h, docs/BLADE-IN-BODY.md), the game's side: the bones of the enemies near the
// samurai, and the stop of each weapon of the player's in them. Slots as ShieldStopGame.h's.
namespace tsv::bladebody {

// The control thread: the file's state and text (a change is logged).
void SetFile(bool exists, const std::string& text);

// The camera update, once an image: who is near and may be met (ten times a second), his bones' give
// (HitReactBodyGame.h Press), the log. `pass`: why no blade stops in anybody now (a dash, Mushin), or null.
void Step(uintptr_t jin, const char* pass);

// The pose, once an image for each weapon: `slot`, `world` the samurai's root, `frame` the weapon in his
// model space as the player holds it (a shield's stop in it already), `why` null when it may stop. True:
// `fix`, round `pivot`, moves the hand that holds it; `buzz` is how strongly its controller buzzes.
inline constexpr int kSlots = 4;
bool Stop(int slot, const float world[16], const float frame[16], const weaponcollide::Shape& shape, float hands,
          const char* why, float turnLength, const char* name, bladetouch::Correction* fix, float pivot[3],
          float* buzz);
// A point of the drawn weapon in `slot` (his model space) to where the player has it: before
// shieldstop::Unstop. Untouched when nobody stopped it this image.
void Unstop(int slot, float point[3]);
// Whether somebody stops the weapon in `slot` now.
bool Holding(int slot);

// RealHit.cpp: the weapon of the followed track. `second`: the second hand's.
int SlotOf(bool tanto, bool foreign, bool second);
// A blow of the weapon in `slot` landed on `person` (its power, what it took), or his guard took it.
void NoteHit(int slot, uintptr_t person, float power, float amount, bool killed);
void NoteGuarded(int slot, uintptr_t person);

}  // namespace tsv::bladebody
