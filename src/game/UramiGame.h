#pragma once

#include <cstdint>
#include <string>

#include "game/HitsToKill.h"
#include "game/Urami.h"
#include "render/FlameMath.h"

// Urami, the game's side (Urami.h has the rules and urami.txt's words; docs/JUTSU-TREE.md 2.3). The
// fire, the toggle, the sword's trigger hold, the sign's lighting and its cost are Chi-Homura's code
// (ChiHomuraGame.h); this adds the marks, the bursts, the strike fewer, the hum and the marks' fires.
//
// The way of a cut: RealHit, about to make a blade's hit on an enemy, asks StrikeTimes (the cut is
// noted, and one more strike is given when it will burst him, so that its kill, its finisher and its
// cut limbs are judged with it); the game's damage step, when the hit lands with damage, calls
// OnDamage: the mark is put on him, or the grudge bursts; the camera update (the art's game step)
// then pays the burst's Ki and stuns him. A cut his guard stops does no damage: it marks nothing.
namespace tsv::urami {

// The XR thread, when urami.txt changes (or first): whether it is there, and its text.
void SetSettings(bool exists, const std::string& text);
Settings Current();
// Any thread: urami.txt is there with no `off`: the fire is Urami's.
bool On();

// --- Chi-Homura's calls (ChiHomuraGame.cpp) ----------------------------------------------------

// The pose job, as it lights. True when its sound is Urami's (`fromSign`: the cast played it already).
bool OnLit(bool fromSign);
// The pose job, each image: whether a sword is in a hand, and the right hand's speed (cm/s): the hum.
void Blade(bool swordInHand, float handCmS);
// Any thread: the fire's flare now (1 at rest, or with Urami off).
float Flare(uint64_t now);
// The render thread: the fires on the marked enemies' chests, each enemy in a slot of his own (a
// slot with none is empty), from the last camera update's places. How many burn.
inline constexpr int kMarkFires = 6;
int MarkTongues(uint64_t now, flame::Tongue* out, int most);

// --- The strikes (RealHit.cpp, the camera update) ------------------------------------------------

// The strikes to fall while it is lit (Urami.h HitsWhileLit); `n` as it is while it is not.
int Hits(int n, hitskill::Kind kind);
// A blade's cut on `target` is about to be made: noted for OnDamage. What its damage is to be times:
// 1, or 1 + burst_strikes when it bursts him.
float StrikeTimes(uintptr_t target);
// III "Onryō-giri": a special cut now would kill him (rank 3, lit, one mark from bursting).
bool SpecialReady(uintptr_t target);
// The special cut made with its own damage (Urami.h OnryogiriAmount): noted, not raised again.
void NoteSpecial(uintptr_t target);

// --- The damage step (HitLog.cpp OnDamage, the game's thread) -------------------------------------

// A hit at the start of the game's damage function: a noted cut that does damage marks or bursts.
void OnDamage(uintptr_t target, uintptr_t hit);

}  // namespace tsv::urami
