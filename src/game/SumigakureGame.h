#pragma once

#include <cstdint>
#include <string>

#include "game/Sumigakure.h"
#include "render/RealmMath.h"

// Sumigakure, the game's side (Sumigakure.h has the rules and sumigakure.txt's words). The cast (the
// jutsu's Ask, the XR thread) asks; the camera update (the art's game step) sets off the game's smoke
// bomb at the onryō's feet, pays, and keeps the cloak; the awareness hook (SneakNotice.h
// SuppressNoticeUntil) slows the enemies' noticing; the overlays' projection draws the ink with the
// realm's painter.
namespace tsv::sumigakure {

// The XR thread, when sumigakure.txt changes (or first): whether it is there, and its text.
void SetSettings(bool exists, const std::string& text);

// Any thread: the ink hides the onryō now (RealHit.cpp TantoLook: the tanto is armed in it).
bool Cloaked();

// The XR thread (JutsuGame.cpp Ask): an art was cast; any but this one ends the ink.
void NoteCast(bool own);

// The game's damage step (HitLog.cpp OnDamage, the game's thread): a hit of the onryō's on an enemy;
// one that does damage ends the ink.
void OnStrike(uintptr_t target, uintptr_t hit);

// The ink's look, once a stereo pair from the overlays' projection (CameraProbe.cpp ProjectOverlays,
// the render thread), while Kanashibari's realm is not drawn. False (and `out` empty) when there is
// nothing to draw.
bool InkScene(uint64_t now, realm::Scene* out);

}  // namespace tsv::sumigakure
