#pragma once

#include <cstdint>
#include <string>

#include "game/ShieldStop.h"

// shield_stop.txt (ShieldStop.h), the game's side: the shields enemies carry near the samurai, and the
// stop of each weapon of the player's at them.
namespace tsv::shieldstop {

// The control thread: the file's state and text (a change is logged).
void SetFile(bool exists, const std::string& text);
// Whether a swing that crosses a shield held low is stopped by it.
bool LowStops();

// The camera update: which shields are near and stand now (ten times a second; whether each stands, every
// image), and the log.
void Step(uintptr_t jin);

// The pose, once an image for each weapon: `slot` which (below kSlots), `frame` the weapon as the
// player holds it and `world` the samurai's root (so `frame` is in his model space), `shape` its points.
// `active`: it may be stopped now. True: `fix`, round `pivot` (his model space), moves the hand that
// holds it; `push` how far (cm).
inline constexpr int kSlots = 4;
bool Stop(int slot, const float world[16], const float frame[16], const weaponcollide::Shape& shape, float hands,
          bool active, float turnLength, bladetouch::Correction* fix, float pivot[3], float* push);
// A point of the drawn weapon in `slot` (his model space) to where the player has it, for the swing.
// Untouched when no shield moved it this image.
void Unstop(int slot, float point[3]);

}  // namespace tsv::shieldstop
