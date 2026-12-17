#pragma once

#include <cstdint>
#include <string>

#include "game/Ikazuchi.h"
#include "render/BoltMath.h"

// 雷 Ikazuchi, the game's side (Ikazuchi.h has the rules and the design; docs/JUTSU-TREE.md 2.3). It
// registers itself (JutsuArts.h Register, "ikazuchi"), in place of Hachiman's Fury's stand-in.
// The cast (the XR thread) starts the aim; each XR frame the pointing hands choose an enemy, the
// aim's line is shown, and a trigger, the sign again or the aim's time lets the bolt fall; the
// camera update (the art's gameStep, the game's thread) strikes: the spell's hit through RealHit
// (SpellHit), the game's Stun (EnemyReactionGame.h), Ki paid; and hands the bolts to the overlays
// (BoltScene). The sounds are posted to JutsuSound.h.
namespace tsv::ikazuchi {

// The XR thread, when ikazuchi.txt changes (or first): whether it is there, and its text.
void SetSettings(bool exists, const std::string& text);

// The skill tree's rank (1 to 3; 0: ikazuchi.txt's). Any thread.
void SetRank(int rank);

// Each XR frame (the hand signs' update, after the jutsu sounds' tick): the aim and its line, the
// release, the strike's answer, the sounds and the feel; the 10 s line. `paused`: a menu, a
// cutscene, not in play.
void XrTick(uint64_t now, bool paused);

// The XR thread, each input frame: hand `side`'s trigger is the bolt's and stays off the game's pad
// (while a hand aims, and after it until let go). `pulled`: the player's own trigger now.
bool KeepsTrigger(int side, bool pulled);

// The overlays' projection (CameraProbe.cpp, once a stereo pair): the aim's line and the bolts now,
// in the world. False (and `out` empty) when nothing shows.
bool BoltScene(uint64_t now, bolt::Scene* out);

}  // namespace tsv::ikazuchi
