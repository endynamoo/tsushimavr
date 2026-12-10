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
// The threads: the control thread reads the file (SetSettings); the game's thread (GameTick, from
// the steady blend hook, after Chi-Homura's) spawns the displacement effects on Jin's joints,
// keeps the one-shots going, and stops them all when it is turned off or Jin changes.
namespace tsv::grasstouch {

// At start: the game's particle code checked by its bytes (logged found / not found).
void Install(uintptr_t base);
// At unload: every effect let go.
void Remove();

// The control thread: whether grass_touch.txt is there, and its text.
void SetSettings(bool exists, const std::string& text);

// The game's thread, each tick.
void GameTick();

// The feature table's row (src/feature/Features.cpp, docs/FEATURE-BASE.md P4,
// P3): its install and removal, and the blend's GameTick.
feature::Feature& TableRow();

}  // namespace tsv::grasstouch
