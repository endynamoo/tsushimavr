#pragma once

#include <cstdint>
#include <string>

#include "game/GrassTouch.h"

namespace tsv::feature {
class Feature;
}  // namespace tsv::feature

// Grass touch, the game's side (docs/GRASS-TOUCH.md). The rules are in GrassTouch.h.
// grass_touch.txt is a development switch: on with no file, "off" in it turns it off.
//
// The threads: the control thread reads the file (SetSettings); the game's thread (NoteBlade from
// the hits' update, GameTick from the steady blend hook) works out which of the map's cells the
// body, the arms and the blades push; the render's thread, in the game's own pass that clears the
// displacement map, writes those cells into it (once a render, the same cells for both eyes).
namespace tsv::grasstouch {

// At start: the map's code checked by its bytes (logged found / not found), its pass hooked.
void Install(uintptr_t base);
// At unload: the hook taken out.
void Remove();

// The control thread: whether grass_touch.txt is there, and its text.
void SetSettings(bool exists, const std::string& text);

// The game's thread: a blade in the hand, in the world (cm). `which`: 0 the main one, 1 the one
// in the other hand. Each image while it is held; forgotten 250 ms after the last call.
void NoteBlade(int which, const float hilt[3], const float tip[3]);

// The game's thread, each tick.
void GameTick();

// The feature table's row (src/feature/Features.cpp, docs/FEATURE-BASE.md P4,
// P3): its install and removal, and the blend's GameTick.
feature::Feature& TableRow();

}  // namespace tsv::grasstouch
