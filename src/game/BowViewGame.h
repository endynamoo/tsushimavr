#pragma once

#include <cstdint>

// The bow on the back, out of the player's own view only (BowView.h has the rules): the game's
// side. The pose decides once per pose which model is the stowed bow's and whether it is out of the
// view; the head view's draw skips (HeadwearGame.cpp) ask per draw, main view only.
namespace tsv::bowview {

// From headwear::Poll (the control thread): head_view.txt's head view and `bow` word. Logs a change.
void SetOn(bool on);

// Once a pose of the player's, after headwear::NoteFirstPerson and NoteEyeToHead. `item`: the
// player's own bow (0 none); `onBack` on the game's back joint; `inHand` a hand has it.
void Update(uintptr_t item, bool onBack, bool inHand, uint64_t now);

// The draw hooks (any render thread). `binding` is a draw record's model: whether it is the stowed
// bow's. One load and a compare, for every draw in the game.
bool IsStowedBow(uintptr_t binding);
// Whether the stowed bow is out of the view now.
bool Out();
// One of its draws (IsStowedBow), for the log: 0 the main view, 1 a shadow, 2 another camera.
// `twin`: at an instanced twin of the lists.
void NoteDraw(int pass, bool skipped, bool twin);

// Whether the instanced twins must be hooked (BowView.h NeedsTwins): headwear::Poll makes them.
bool TwinsWanted();

}  // namespace tsv::bowview
