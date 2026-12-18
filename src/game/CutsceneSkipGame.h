#pragma once

#include <cstdint>
#include <string>

#include "game/CutsceneSkip.h"

namespace tsv::feature {
class Feature;
}  // namespace tsv::feature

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
bool OnInput(bool a, bool* tapA, bool cancel = false);

// Whether a skip runs now (POV cutscenes then leave Jin's eyes for the screen).
bool Skipping();

// The story stamp (StoryStampGame.cpp): while on, every cutscene is fast-forwarded as if A had
// been held (the same run, ring and mute). Any thread.
void ForceSkip(bool on);

// The ring as it is to be drawn now: false if nothing is to be shown. `fill` 0 to 1, `alpha`
// 0 to 1, `skipping` once the skip runs (the ring full, the screen dimmed).
bool Ring(float* fill, float* alpha, bool* skipping);

// cutscene_skip.txt in `dir` (the game folder), live. Control thread.
void ReadSettings(const std::wstring& dir);

// --- Flat mode (flat_ff.txt, game/FlatFastForwardGame.cpp) ---------------------------------
// The fast-forward without the rest of the mod: the flat thread drives the run, these do the
// slot and the sound as in VR.

// From now on NoteImage sets the skip's slot only: no tutorial unfreeze, no focus slot, no
// Jin's time, no skip probe. `dir`: the game folder (the mute mark). Before the first image.
void SetFlat(const std::wstring& dir);
// What NoteImage saw (no movie: the movie player is not hooked in flat).
Seen SeenNow();
// The slot wanted now (1: none); put back from the calling thread if the game's thread has been
// quiet for a second. Whether the game's SetTimeScaleSlot is this build's.
void WantScale(float scale);
bool Available();
// The game's time scale now (-1 if not available).
float GameScale();
// The game's sound off while skipping (the mark as in VR); and once, 20 s after `start`, the
// unmute of a start that ended in a skip.
void MuteForSkip(bool mute);
void RecoverMuteOnce(uint64_t now, uint64_t start, bool skipping);

// The feature table's row (src/feature/Features.cpp, docs/FEATURE-BASE.md P2):
// the held A's settings (ReadSettings) and every image (NoteImage).
feature::Feature& TableRow();

}  // namespace tsv::cutsceneskip

// The game's clock slots, shared (CutsceneSkipGame.cpp): the skip's fast-forward has one, the
// focus another: the standoff's kick (Standoff.cpp, StandoffKick.h) and Mushin (Mushin.cpp),
// one ability with one slot and one owner at a time (Mushin.h Arbitrate: the standoff first).
// Each slot is picked once from the slots the game never writes (5, 3, 1: exactly 1, with no
// callback), never the other's, and set through the game's byte-checked SetTimeScaleSlot on the
// game's thread (NoteImage).
namespace tsv::mushin {
enum class Owner : uint8_t;
}

namespace tsv::clockslot {

// The scale `who` wants in the focus slot now (1: none). Any thread, each image; the game's
// thread puts it there. If the game's thread is quiet for a second, a 1 is put back from here.
void WantFocus(mushin::Owner who, float scale);
// WantFocus(Owner::Standoff, scale).
void WantStandoff(float scale);
// Kage-Kubi's slowdown (KageKubi.h SlowScale), on Mushin's side of the focus slot (the least of
// the two), Jin at his real speed in it as in Mushin's. Any thread, each image (1: none).
void WantKage(float scale);
// The air dash's slow motion (AirDash.h), the same way and beside it (the least wins). The camera
// update, each image; not said for 250 ms (a load, a menu), it is none.
void WantAirDash(float scale);
// The slow motion after a perfect parry or dodge (PerfectSlow.h, BlockHit.cpp), the same way and
// beside it: the least of them, never multiplied. The camera update, each image it is on, and 1
// once as it ends; not said for 400 ms (a menu, a load), it is none.
void WantPerfect(float scale);
// The Iai Flash's slow motion after a paid kill (Iai.h SlowScale, 2026-12-18), the same way and
// beside them: the least wins. The camera update, each image it is on, and 1 once as it ends; not
// said for 400 ms, it is none.
void WantIai(float scale);
// The game's own slow motion of a perfect parry or dodge over now: for half a second the game's
// clock slots between a near stop and kDeep (never the pause's, the skip's or the focus's) are put
// to 1 on the game's thread. Asked once, as the counter's finisher starts.
void EndGameSlow();
// The least of the game's OWN clock slots under 1 (the skip's and the focus's left out): its slow
// motion even while the mod's is as deep. 1: none; NAN if the clock is not this build's.
float GameLeast();
// The in-game VR menu's pause (InGameMenuGame.cpp, menu_button.txt `pause`): while on, the focus
// slot holds 0 (the game's time stopped, as its own pause does with slot 9), over the standoff's
// and Mushin's wants; off, theirs again. If the game's thread is quiet for a second, the 1 is
// put back from here. Any thread.
void WantMenuPause(bool on);
// While the VR menu's pause is on: the scale the focus slot holds instead of 0, for a page that
// keeps the play view (the samurai creator's preview, InGameMenuGame.h KeepPlayView). At 0 the
// game stops posing its gameplay camera (its camera runs on the clock's +0x18 channel, slots up
// to 9; the floating screen comes up after 30 images), so a page that looks at the world asks for
// a near stop (0.01: a second of the game's time in 100 s) and the camera keeps posing. 0: the
// full stop. The XR thread, each frame: while the game's thread has not looked at the slot for
// kMenuQuietMs (its camera already stopped), the scale is put there from here; else the game's
// thread puts it at its next image.
void WantMenuPauseScale(float scale);
// What the focus slot holds now (1: no focus). The game's time scale (+0x149EE00) is the least
// of its slots under 1, so the game's own slow motion is a scale under this (Mushin.h
// GameOwnScale, BlockHit).
float FocusScale();
// From the main view's images (NoteImage): a scripted camera, or the menu's, in the last 300 ms.
bool CutsceneNow(uint64_t now);
bool MenuNow(uint64_t now);

}  // namespace tsv::clockslot
