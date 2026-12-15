#pragma once

#include <cstdint>
#include <string>

#include "game/BodyView.h"
#include "game/MoveFollow.h"

// Other people's bodies against the view (BodyView.h has the rules): the game's side. The people
// near Jin come from the enemy roster (debugtools AllFoesNear, AlliesNear) ten times a second;
// each one's hips, neck and head joints are found by the names of Jin's own (joints 3, 12, 18)
// in his rig, and read from his world palette every image. The push moves the view only; the
// hide is handed to the head view's draw skips (HeadwearGame.cpp), main view only.
namespace tsv::bodyview {

// From headwear::Poll (the control thread): head_view.txt's text (`exists` false: the defaults).
// Logs a change.
void SetFile(bool exists, const std::string& text);
// head_view.txt's move_follow words (MoveFollow.h), as SetFile last read them. Any thread.
movefollow::Settings MoveFollow();
// Whether the hide may be asked (the draw skips must be hooked for it).
bool HideWanted();

// The camera update, after the anchor bubble: `centre` is the view composed from `eye` (rows
// forward, left, up, position, cm), `jin` Jin's character (0: not known), `onFoot` the body is
// his and on foot (not riding, not a foreign rig). May move eye[12..14] (the anchor) by the
// eased push; true when it did (compose the views again then). Every other case eases the push
// back to nothing. Also decides who is hidden.
bool PushView(uintptr_t jin, bool onFoot, const float centre[16], float eye[16], uint64_t now);

// The draw hooks (any render thread): whether a draw whose binding's owner is `owner` belongs to
// a person left out of the main view now. Cheap: false at once when nobody is hidden.
bool Hidden(uint64_t owner);
// A main-view draw of a hidden person was skipped (the hide's health line).
void NoteSkipped();

}  // namespace tsv::bodyview
