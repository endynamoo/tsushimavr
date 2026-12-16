#pragma once

#include <cstdint>
#include <string>

#include "game/Ikazuchi.h"
#include "game/Jutsu.h"
#include "game/Ki.h"
#include "render/BoltMath.h"

// 雷 Ikazuchi, the game's side (Ikazuchi.h has the rules and the design; docs/JUTSU-TREE.md 2.3).
// The cast (the jutsu's Start, the XR thread) starts the aim; each XR frame the pointing hands
// choose an enemy, the aim's line is shown, and a trigger, the sign again or the aim's time lets
// the bolt fall; the camera update (realhit::Update, the game's thread) strikes: the spell's hit
// through RealHit (SpellHit), the game's Stun (EnemyReactionGame.h), Ki paid; and hands the bolts
// to the overlays (BoltScene). The sounds are the XR thread's (JutsuSound.h).
namespace tsv::ikazuchi {

// The XR thread, when ikazuchi.txt changes (or first): whether it is there, and its text.
void SetSettings(bool exists, const std::string& text);

// The jutsu's start (JutsuGame.cpp Start, the XR thread): the one call that registers the spell.
struct CastAsk {
    bool spend = false;    // `resolve` Ki (or Resolve) is paid when the bolt strikes
    float resolve = 0.0f;
    bool empowered = false;                    // two hands (Ikazuchi.h PowerOf: the damage x two_hands)
    ki::Ability ability = ki::Ability::Count;  // its Ki row, for the pay
    jutsu::Spell spell = jutsu::Spell::Count;  // its jutsu row, for a refund
};
// True when it goes (aiming now, or the sign again while aiming: it falls now); false when it is
// refused (logged with the reason: a bolt on its way, a cooldown, ikazuchi.txt `off` or not there).
bool Cast(const CastAsk& ask);

// Each XR frame (the hand signs' update, after the jutsu sounds' tick): the aim and its line, the
// release, the strike's answer, the sounds and the feel; the 10 s line. `paused`: a menu, a
// cutscene, not in play.
void XrTick(uint64_t now, bool paused);

// The camera update (realhit::Update, the game's thread): a released bolt strikes. `ignore` leaves
// the onryo out of rays (the roof's).
void GameStep(uintptr_t jin, uintptr_t ignore, bool dead, uint64_t now);

// The overlays' projection (CameraProbe.cpp, once a stereo pair): the aim's line and the bolts now,
// in the world. False (and `out` empty) when nothing shows.
bool BoltScene(uint64_t now, bolt::Scene* out);

}  // namespace tsv::ikazuchi
