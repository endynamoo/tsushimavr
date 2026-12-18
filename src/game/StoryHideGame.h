#pragma once

#include <string>

// The story stamped out after the beach, the game side (the rules in StoryHide.h, the findings in
// docs/STORY-STAMP.md "After the beach"). Driven by the story stamp (StoryStampGame.cpp), with
// story.txt's `stamp` (shipped), unless `keep_story`: in the mod's save folder, past the prologue,
// the story missions are kept off the journal, the objective line, the banners and the followed
// tale (so off the guiding wind), and the exile (with `keep_exile` kept) answered "not held".
namespace tsv::storyhide {

// Control thread (StoryStampGame.cpp ReadSwitch), twice a second: `on` story.txt's stamp and not
// keep_story (and not safe mode), `exile` not keep_exile, `gate` the mod's save folder in use;
// `stampBackedUp` the stamp backed the save folder up this launch (the hide's backup then is
// that one). Runs the hide's own backup when the game's thread asks, answers the exile through
// the ability getter (FastTravelUnlockGame.h), and writes the game thread's lines to the log.
void ReadSwitch(bool on, bool exile, bool gate, bool stampBackedUp);

// The game's thread, each image (StoryStampGame.cpp NoteImage): `stampHolds` the spirit start
// armed or running, or a stamp under way. A pass every 500 ms (never in the title's world).
void NoteImage(bool stampHolds);

// Any thread: SetFollowedMission (+0x6D68D0) was found as this build's and hooked here, so its first bytes
// are the hook's now (QuestsGame.cpp's tales bridge calls it through the hook; a camp passes).
bool FollowHookIn();

}  // namespace tsv::storyhide
