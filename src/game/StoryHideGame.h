#pragma once

#include <cstdint>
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
// `act` not keep_act: the game's act texts shown as ours (ActCardText below) while `on` and `gate`.
void ReadSwitch(bool on, bool exile, bool gate, bool stampBackedUp, bool act);

// The game's thread, each image (StoryStampGame.cpp NoteImage): `stampHolds` the spirit start
// armed or running, or a stamp under way. A pass every 500 ms (never in the title's world).
void NoteImage(bool stampHolds);

// Any thread: SetFollowedMission (+0x6D68D0) was found as this build's and hooked here, so its first bytes
// are the hook's now (QuestsGame.cpp's tales bridge calls it through the hook; a camp passes).
bool FollowHookIn();

// The act on the map card (StoryHide.h ActTextFor; docs/STORY-STAMP.md "The act on the map card").
// ActCardOn: story.txt's stamp, not keep_story / keep_act, the mod's save folder (any thread).
// ActCardText: the text box layout's hook (MainMenuGame.cpp OnLayout) asks for a label being laid out,
// its text id and its UTF-8 text; true and `out` our text when it is one of the act's texts. Each
// change is logged once. Display only: the hook changes its own register, no game memory.
bool ActCardOn();
bool ActCardText(uint64_t tbid, const std::string& label, std::string* out);

}  // namespace tsv::storyhide
