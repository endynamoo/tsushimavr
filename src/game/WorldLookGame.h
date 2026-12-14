#pragma once

#include <cstdint>

namespace tsv::feature {
class Feature;
}  // namespace tsv::feature

// The world look's gate, the game's side (the rules in WorldLook.h): whether sunshine.txt and
// legends_world.txt may change the world's light now. Closed in the prologue (until the spirit
// start is done), on the title screen, in any cutscene and in a load; they give the game its own
// values back when it closes. Each change is logged with its reason.
namespace tsv::worldlook {

// A user of the gate is on (sunshine.txt or legends_world.txt): the task graph is read once a
// second only while one is. `which` 0 sunshine, 1 legends_world. Any thread.
void NoteUser(int which, bool on);

// Every image of the main view (CameraProbe.cpp, beside fortress::NoteImage): Jin's camera, a
// scripted camera (a cutscene), the menu camera. The game's thread.
void NoteImage(bool play, bool cutscene, bool menu);

// Each blend of the environment, first (CameraProbe.cpp OnSteadyBlend), with its cutscene flag:
// the gate worked out for this blend. The game's thread.
void Update(bool cutscene);

// The gate as Update left it (the game's thread). True: they may write.
bool Allowed();
// Why it is closed ("play" while open).
const char* WhyNow();
// Is it closed only for a load (no image of play for a while: a menu over the world, the VR
// menu's pause, a fast travel), not a cutscene, the title or the prologue (fix/ship-flicker)?
bool ClosedForLoad();

// The feature table's row (src/feature/Features.cpp, docs/FEATURE-BASE.md P2):
// the world look's gate, every image (OnBlend's Update stays in the hub until P4).
feature::Feature& TableRow();

}  // namespace tsv::worldlook
