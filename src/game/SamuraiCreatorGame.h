#pragma once

#include <cstdint>

namespace tsv::feature {
class Feature;
}  // namespace tsv::feature

// "Samurai" (game/SamuraiCreator.h, docs/SAMURAI-CREATOR-RESEARCH.md): the game's side.
// creator.txt is read on the control thread (the page added to the in-game VR menu, the look's
// save tsushimavr_look.json read, kept per save slot as the game saves and loads); each image the
// game's thread puts the look's groups on the hero (AddGroup +0x587700 / RemoveGroup +0x58F150 by
// name hash, byte-checked) whenever the game's own refresh changed them; the Sounds row is the
// onryō's voice (HeroVoiceGame.h: the game's hero lines to the class voice or silence; `sounds
// test` also forces the old `hero_outfit` try through gamesound::ForceSwitch). The camera hook asks
// PreviewView each image of play in VR: while the page is shown the view stands out of the body.
// The VR menu's pause would stop the game's camera (and with it the preview and the look's
// groups, both on the camera hook's images), so the page asks the menu for a near stop instead
// (ingamemenu::KeepPlayView, creator.txt preview_time; stepped up to 0.1 once if the camera still
// does not pose).
namespace tsv::creator {

// The camera hook (CameraProbe.cpp), each image of play through the VR view, last thing before
// the pose goes to the game: while the creator's page is shown in the in-game VR menu (and
// creator.txt's preview is on), moves `pose` (the view as it will be drawn, one eye or the
// middle) out of the body: `distance` from `jin`'s root, creator.txt's `orbit` round from the
// way the body faces (a 3/4 view), turned to look at it (Latch); a sideways push of a stick
// (ingamemenu::Stick) walks it round by 45 degrees. Each step out, round and back has the quick
// fade (xr::NoteViewSnap), and his head is drawn at once (headwear::LeaveFirstPerson).
// `centre`: the composed middle view (the latch's), `root`: the root (cm), `front`: the way the
// body faces (radians). True when it moved the pose. Every other case (the page closed, the menu
// closed, Jin not known) leaves the pose alone and ends the preview at once.
bool PreviewView(uintptr_t jin, const float root[3], float front, const float centre[16], float pose[16],
                 uint64_t now);

// The preview moved the view within the last 150 ms (Jin's pose hook: no first-person edits, no
// head hidden, while the player looks at the body from outside). Any thread.
bool PreviewActive();

// A Man / Woman choice was just made, or its load is under way (BodyBridge.h Busy): the page closes for
// it and opens again after it. "Create your samurai" waits for it (SpiritCreatorGame.cpp). Any thread.
bool BodyChanging();

// The feature table's row (src/feature/Features.cpp): creator.txt, the page, the look each image.
feature::Feature& TableRow();

}  // namespace tsv::creator
