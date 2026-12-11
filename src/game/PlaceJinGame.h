#pragma once

#include <cstdint>
#include <string>

namespace tsv::feature {
class Feature;
}  // namespace tsv::feature

// Placing Jin, the game side (docs/PLACE-JIN.md; the pure part is PlaceJin.h). The game's own
// warp places the hero in its SetTransforms state with SetWorldMatrix (+0x93F2E0), his velocity
// and spin set to zero, and CHero's reset after a warp; the mod makes the same calls on the
// game's thread (the camera hook), holds him at the spot until the game's ground ray finds the
// ground there (the world streams in around him), then puts him on it.
//
// Dev switch place.txt (off with no file): "x y z" or "x y z yaw" (cm, degrees about +Z) moves
// Jin once each time the file's text changes while the game runs. VR only (the camera hook),
// never in safe mode or at the title.
namespace tsv::placejin {

// Any thread: move Jin to (x, y, z), facing `yaw` degrees if `hasYaw` (else as he faces). A new
// request replaces one under way. `who` names the asker in the log ("place.txt", "story stamp").
// `withMount`: the horse he rides ([Jin + 0xAE8]) is moved to the spot with him (the spirit start
// sets it false: Jin taken off the horse first, the horse stays where it is; bout 260).
void Request(float x, float y, float z, float yaw, bool hasYaw, const char* who,
             bool withMount = true);

// Any thread: a request is waiting or holding him.
bool Busy();

// The game's thread only (the camera update): `person` (Jin, or anyone the warp's calls fit)
// placed at once at `at` (cm) facing `yaw` degrees about +Z, no hold and no wait: on the ground
// the game's ray finds within 2 m above or below the spot when it can be cast now, else at the
// spot's height. Jin gets CHero's reset after a warp too. Genjutsu's swap (GenjutsuGame.cpp).
// `said` (if given) says what was done or why not. False: not placed.
bool PlaceNow(uintptr_t person, const float at[3], float yaw, char* said, size_t saidSize);

// Any thread: how the last finished request ended (the spirit start waits for it). `serial`
// counts the finished ones (0: none yet); `done`: he was placed (else it failed or was refused);
// `ground`: on the ground the ray found; `at`: where he was put (cm).
struct Outcome {
    uint32_t serial = 0;
    bool done = false;
    bool ground = false;
    float at[3] = {};
};
Outcome LastOutcome();

// Every image of the main view (the camera hook, the game's thread). `inPlay`: the gameplay
// camera (not a cutscene or a menu).
void NoteImage(bool inPlay);

// Control thread, twice a second: place.txt in `dir` (the game folder), and the lines the
// game's thread handed over.
void ReadSwitch(const std::wstring& dir);

// The feature table's row (src/feature/Features.cpp, docs/FEATURE-BASE.md P2):
// place.txt's read, and every image.
feature::Feature& TableRow();

}  // namespace tsv::placejin
