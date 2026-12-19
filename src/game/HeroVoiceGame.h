#pragma once

#include <cstdint>

#include "game/HeroGrunts.h"
#include "game/HeroVoice.h"

// The onryō's voice, the game's side (game/HeroVoice.h, docs/SAMURAI-CREATOR-RESEARCH.md 7): an
// inline hook on the game's line resolver +0xAC8290 (its first 44 bytes checked first, else
// nothing is hooked and one log line says so). Each line the game asks for in the hero's voice
// is asked again in the class voice the creator's Sounds row chose, or with a speaker no file has
// (silence); the resolver's own result says whether a file was found. Owned by the samurai
// creator (SamuraiCreatorGame.cpp), which sets the choice from creator.txt and the look.
namespace tsv::herovoice {

// The choice (any thread): the Sounds row's option (0 none, 1..4 a class) and creator.txt's
// `voice`. The hook goes in at the first call with a scope that is not Off (never in safe mode).
void Set(int option, Scope scope);

// Once a second or so, any thread (the creator's control thread): the minute's tally line.
void Tick(uint64_t nowMs);

// creator.txt `masako_probe` (game/HeroineVoice.h; any thread): each hero effort line the hook sees
// is asked once more with the speaker `masako` and the answer logged, once a line, then a summary.
// Log only: what plays never changes. Needs the hook in (the voice scope not Off).
void SetMasakoProbe(bool on);

}  // namespace tsv::herovoice

// The game hero's efforts and breaths (game/HeroGrunts.h, docs/SAMURAI-CREATOR-RESEARCH.md 9):
// dropped at Wwise's PostEvent (GameSound.cpp's hook, always in) by the creator.txt `grunts` word.
namespace tsv::herogrunts {

// The choice (any thread): `grunts` and the Sounds row's option (0 none, 1..4 a class; logged only:
// the class's own effort is in a bank story does not load).
void Set(Mode mode, int option);

// The PostEvent hook (any of the game's threads): whether the game's post of `event` on `object`
// is dropped. Counts and logs the watched events (each the first time, then the 60 s tally).
bool DropPosted(uint32_t event, uint64_t object);

// Once a second or so (the creator's control thread): the 60 s tally line.
void Tick(uint64_t nowMs);

// The class efforts (game/ClassSounds.h; creator.txt `classsounds on|pack`, development, shipped off): with
// `on` and a class (option 1..4), each dropped hero effort asks for the class effort 0x0F446139 on the
// same object, once legendsbridge::ClassSoundsHeld() says the Legends sound package is asked for. Any
// thread.
// `mode`: classsounds::Mode as an int (0 off, 1 our bank, 2 the pack request).
void SetClassSounds(int mode, int option);
// The game's thread, each image (gamesound::Tick): the asked class effort posted (the switches
// hero_player = local and hero_legends_archetype = the class set on the object first).
void PostPending(uint64_t nowMs);

}  // namespace tsv::herogrunts
