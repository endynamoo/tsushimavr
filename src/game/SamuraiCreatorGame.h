#pragma once

#include <cstdint>

namespace tsv::feature {
class Feature;
}  // namespace tsv::feature

// "Make your samurai" (game/SamuraiCreator.h, docs/SAMURAI-CREATOR-RESEARCH.md): the game's side.
// creator.txt is read on the control thread (the page added to the in-game VR menu, the look's
// save tsushimavr_look.json read, kept per save slot as the game saves and loads); each image the
// game's thread puts the look's groups on the hero (AddGroup +0x587700 / RemoveGroup +0x58F150 by
// name hash, byte-checked) whenever the game's own refresh changed them, and forces the class
// sounds on the game's `hero_outfit` switch (gamesound::ForceSwitch). The camera hook asks
// PreviewView each image of play in VR: while the page is shown the view stands out of the body.
namespace tsv::creator {

// The camera hook (CameraProbe.cpp), each image of play through the VR view, last thing before
// the pose goes to the game: while the creator's page is shown in the in-game VR menu (and
// creator.txt's preview is on), moves `pose` (the view as it will be drawn, one eye or the
// middle) out of the body: `distance` in front of `jin`'s root, turned to look at him (Latch).
// `centre`: the composed middle view (the latch's), `root`: his root (cm), `front`: the way he
// faces (radians). True when it moved the pose. Every other case (the page closed, the menu
// closed, Jin not known) leaves the pose alone and ends the preview at once.
bool PreviewView(uintptr_t jin, const float root[3], float front, const float centre[16], float pose[16],
                 uint64_t now);

// The preview moved the view within the last 150 ms (Jin's pose hook: no first-person edits, no
// head hidden, while the player looks at the body from outside). Any thread.
bool PreviewActive();

// The feature table's row (src/feature/Features.cpp): creator.txt, the page, the look each image.
feature::Feature& TableRow();

}  // namespace tsv::creator
