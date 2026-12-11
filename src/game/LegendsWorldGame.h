#pragma once

#include <cstdint>
#include <string>

namespace tsv::feature {
class Feature;
}  // namespace tsv::feature

// Legends' world look, the game's side (legends_world.txt; the rules in LegendsWorld.h, the
// research in docs/LEGENDS-WORLD.md). A dev switch, off without its file. `probe` logs the look's
// environment parameters (read only); `red` writes the Legends red into the blended environment,
// eased in near Oni-held (occupied) camps.
namespace tsv::legendsworld {

// The control thread: legends_world.txt's text; logs what changed.
void SetSettings(bool exists, const std::string& text);

// Every image of the main view (as fortress::NoteImage has them), the game's thread: whether
// Jin is in play (not a menu), and, with `red`, the nearest occupied camp read once a second.
void NoteImage(bool gameplay, bool menu);

// The game's thread, each camera update (enemies::HordeTick): the player's eye (world, cm) and
// where the head looks (radians, 0 is +X), for the red's "an Oni ahead".
void NoteView(const float eye[3], float yaw);

// The game's thread, each blend of the environment (CameraProbe.cpp OnSteadyBlend), with the
// blended set (owner+0x110) after Mushin's storm's writes. The probe reads first (the game's own
// values); then the red is written at its weight (none in a cutscene, a menu, or while Mushin's
// storm writes).
void OnBlend(uint8_t* set, bool cutscene);

// The feature table's row (src/feature/Features.cpp, docs/FEATURE-BASE.md P2):
// every image (OnBlend stays in the hub until P4).
feature::Feature& TableRow();

}  // namespace tsv::legendsworld
