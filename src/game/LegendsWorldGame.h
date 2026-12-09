#pragma once

#include <cstdint>
#include <string>

// Legends' world look, the game's side (legends_world.txt; the rules in LegendsWorld.h, the
// research in docs/LEGENDS-WORLD.md). A dev switch, off without its file. At present only
// `probe`: the look's environment parameters logged, read only.
namespace tsv::legendsworld {

// The control thread: legends_world.txt's text; logs what changed.
void SetSettings(bool exists, const std::string& text);

// The game's thread, each blend of the environment (CameraProbe.cpp OnSteadyBlend), with the
// blended set (owner+0x110) after the mod's own writes. Reads only.
void OnBlend(const uint8_t* set);

}  // namespace tsv::legendsworld
