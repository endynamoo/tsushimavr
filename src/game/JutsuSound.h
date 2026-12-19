#pragma once

#include <cstdint>

#include "game/IaiSynth.h"
#include "game/JutsuSynth.h"

// The jutsu's synthesized sounds (game/JutsuSynth.h makes them, the arts' own too), played through XAudio2 inside the
// game's process, so the game-only recording (process loopback) has them. hand_signs.txt:
//   jutsu_sounds on|off   the sounds (on when not named)
//   jutsu_volume <0..1>   their volume (0.6); the game's own volume is not read [no field known]
// The buffers are made and the engine started on a thread of its own at the first configure; the
// plays are a voice's buffer and start (never a wait), and nothing plays while the game is paused,
// in a menu or a cutscene. Every call is from the XR thread (the hand signs' update) but Shield (the
// game's), and Post, SetLoop and Cut (any).
namespace tsv::jutsusound {

// hand_signs.txt read (or changed): `on` (the hand signs on and jutsu_sounds on) and the volume.
void Configure(bool on, float volume);

// A sign of the chain made: `sign` its place in the chain (1, 2, 3 ...), `hand` 0 the left, 1 the
// right, 2 both.
void Sign(int sign, int hand);
// A jutsu cast (`hand` as Sign's): the generic release (Sound::Cast).
void Cast(int hand);
// Any of the sounds (an art's cast sound, JutsuArts.h SoundFor; or an art's own), panned toward
// `hand` (as Sign's). `what`: a few words to log the play with (nullptr: not logged; the 10 s
// summary counts it).
void Play(jutsusynth::Sound sound, int hand, const char* what = nullptr);
// A rank of the skill tree learned (SkillSynth.h). The only one heard while the game is paused: it is
// the VR menu's.
void Learned();
// A chain broken or wrong.
void Fizzle();
// The seal's clap: the palms meet as the seal stance forms.
void Clap();
// A bamboo stalk cut through at a stand (game/Walkup.h), in the right hand.
void Bamboo();

// A held shield's own sounds (ShieldSynth.h), for shield_sounds.txt (ShieldSoundGame.cpp): its own
// voices, whatever the hand signs' switch says. EnableShield starts the engine if it is not.
void EnableShield(bool on);
// The game's thread only. The thud, or the `deep` one of a bash, its `take` one of three, from the
// hand `side` (0 the left, 1 the right). False when the engine is not ready or the game is paused.
bool Shield(bool deep, uint32_t take, int side, float volume);

// The Iai Flash's own sounds (IaiSynth.h; iai.txt `sound`, IaiFxGame.cpp): their own switch,
// whatever the hand signs' says. EnableIai starts the engine if it is not.
void EnableIai(bool on);
// Any thread: the draw's ring or the cut's shing, played on the XR thread's next Tick at `level`
// (0 .. 1: iai.txt's `sound_volume`, not jutsu_volume) and `pan` (-1 the left .. +1 the right).
// False when it cannot be (the Iai's sounds off, the engine not ready, or the game paused).
bool PostIai(iaisynth::Sound sound, float level, float pan);

// Any thread: an art's one-shot (the game's thread: a throw, a hit, a burst), played on the XR
// thread's next Tick at `gain` (0 .. 1, of the volume) and `pan` (-1 the left .. +1 the right).
// Posted more than once before it: once, the loudest. One atomic a sound: no lock, no queue to fill.
void Post(jutsusynth::Sound sound, float gain = 1.0f, float pan = 0.0f);
// A loop's level (0 .. 1, eased in Tick; 0 lets it go quiet and stop) and its pan, from any thread:
// Sound::UramiHum and Sound::UramiWhine (the lit blade), Sound::OnibiCrackle (the fire in the hand),
// Sound::TsukumoHum (the ring).
void SetLoop(jutsusynth::Sound loop, float level, float pan);
// Any thread: a one-shot still playing (or posted and not played yet) goes quiet on the next Tick
// (Ikazuchi's build-up, when the bolt falls or the cast is called off). Post after it plays.
void Cut(jutsusynth::Sound sound);

// Each XR frame: Kanashibari's realm's weight now (0 .. 1: its drone), and whether the game is
// paused (a menu, a cutscene, not in play): the drone goes quiet and no new sound starts.
void Tick(uint64_t now, float realmWeight, bool paused);

}  // namespace tsv::jutsusound
