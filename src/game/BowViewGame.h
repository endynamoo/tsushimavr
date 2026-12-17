#pragma once

#include <cstdint>

// The bow on the back, out of the player's own view only (BowView.h has the rules): the game's
// side. The pose decides once per pose which model is the stowed bow's and whether it is out of the
// view; the head view's draw skips (HeadwearGame.cpp) ask per draw, main view only.
namespace tsv::bowview {

enum class Thing : int { Bow = 0, Shield = 1 };  // the shield stowed on the back (BackSlot.h)
inline constexpr int kThings = 2;

// From headwear::Poll (the control thread): head_view.txt's head view and `bow` word. Logs a change.
void SetOn(bool on);

// Once a pose of the player's, after headwear::NoteFirstPerson and NoteEyeToHead. `item`: the
// player's own bow, or the stowed shield (0 none); `onBack` on the back; `inHand` a hand has it;
// `nearEye` by the eye (the bow: always true).
void Update(Thing which, uintptr_t item, bool onBack, bool inHand, bool nearEye, uint64_t now);

// The draw hooks (any render thread). `binding` is a draw record's model: which stowed thing's it
// is, or -1. Two loads and compares, for every draw in the game.
int StowedThing(uintptr_t binding);
// Whether that one is out of the view now.
bool Out(int thing);
// One of its draws (StowedThing), for the log: 0 the main view, 1 a shadow, 2 another camera.
// `twin`: at an instanced twin of the lists.
void NoteDraw(int thing, int pass, bool skipped, bool twin);

// Whether the instanced twins must be hooked (BowView.h NeedsTwins): headwear::Poll makes them.
bool TwinsWanted();

}  // namespace tsv::bowview
