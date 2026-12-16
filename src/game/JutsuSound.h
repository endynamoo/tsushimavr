#pragma once

#include <cstdint>

// The jutsu's synthesized sounds (game/JutsuSynth.h makes them), played through XAudio2 inside the
// game's process, so the game-only recording (process loopback) has them. hand_signs.txt:
//   jutsu_sounds on|off   the sounds (on when not named)
//   jutsu_volume <0..1>   their volume (0.6); the game's own volume is not read [no field known]
// The buffers are made and the engine started on a thread of its own at the first configure; the
// plays are a voice's buffer and start (never a wait), and nothing plays while the game is paused,
// in a menu or a cutscene. Every call is from the XR thread (the hand signs' update).
namespace tsv::jutsusound {

// hand_signs.txt read (or changed): `on` (the hand signs on and jutsu_sounds on) and the volume.
void Configure(bool on, float volume);

// A sign of the chain made: `sign` its place in the chain (1, 2, 3 ...), `hand` 0 the left, 1 the
// right, 2 both.
void Sign(int sign, int hand);
// A jutsu cast (`hand` as Sign's).
void Cast(int hand);
// A chain broken or wrong.
void Fizzle();

// Ikazuchi (game/IkazuchiGame.cpp; game/Ikazuchi.h): the crackle's build-up as a hand aims (`hand`
// as Sign's); the crack (panned toward the struck: `pan` -1 the left .. +1 the right) and the
// rolling thunder as the bolt strikes, the build-up cut; and the build-up cut alone (a cast that
// never fell).
void BoltBuild(int hand);
void BoltStrike(float pan);
void BoltQuiet();

// Each XR frame: Kanashibari's realm's weight now (0 .. 1: its drone), and whether the game is
// paused (a menu, a cutscene, not in play): the drone goes quiet and no new sound starts.
void Tick(uint64_t now, float realmWeight, bool paused);

}  // namespace tsv::jutsusound
