#pragma once

#include <cstdint>
#include <string>

// The game side of skipping a cutscene by holding A (game/CutsceneSkip.h has the logic,
// docs/CUTSCENE-SKIP.md the design). Three threads use it:
//
// - the camera hook (the game's thread): NoteImage once per image of the main view. It also
//   sets the game's clock slot there, so the game's own function runs on the game's thread;
// - the XR thread: OnInput once an input frame, with the player's A; Ring when it draws;
// - the control thread: ReadSettings twice a second (cutscene_skip.txt).
namespace tsv::cutsceneskip {

// The main view's image: a scripted camera other than the menu's, the gameplay camera, or the
// menu camera (title screen, pause menu). Game thread.
void NoteImage(bool scripted, bool gameplay, bool menu);

// The player's A this input frame. Returns whether A is kept from the game; `tapA` asks for
// one short A to be sent to the game (a quick press in a cutscene). XR thread.
bool OnInput(bool a, bool* tapA);

// Whether a skip runs now (POV cutscenes then leave Jin's eyes for the screen).
bool Skipping();

// The ring as it is to be drawn now: false if nothing is to be shown. `fill` 0 to 1, `alpha`
// 0 to 1, `skipping` once the skip runs (the ring full, the screen dimmed).
bool Ring(float* fill, float* alpha, bool* skipping);

// cutscene_skip.txt in `dir` (the game folder), live. Control thread.
void ReadSettings(const std::wstring& dir);

}  // namespace tsv::cutsceneskip

// The game's clock slots, shared (CutsceneSkipGame.cpp): the skip's fast-forward has one, the
// standoff's slow motion (Standoff.cpp, StandoffKick.h) another. Each is picked once from the
// slots the game never writes (5, 3, 1: exactly 1, with no callback), never the other's, and
// set through the game's byte-checked SetTimeScaleSlot on the game's thread (NoteImage).
namespace tsv::clockslot {

// The scale the standoff wants in its slot now (1: none). Any thread, each image; the game's
// thread puts it there. If the game's thread is quiet for a second, a 1 is put back from here.
void WantStandoff(float scale);

}  // namespace tsv::clockslot
