#pragma once

#include <cstdint>
#include <string>

#include "game/Onibi.h"
#include "render/FlameMath.h"

// Onibi in the game (game/Onibi.h has the rules): registered as the art `onibi` (JutsuArts.h). Its
// cast lights the fire in a hand; the camera update follows the hand for its throw, sends it
// (ArtFlightGame.h) and bursts it; the overlays draw it (FireScene). docs/JUTSU-TREE.md 2.3.
namespace tsv::onibi {

// onibi.txt read (the XR thread, when it changed).
void SetSettings(bool exists, const std::string& text);
// The skill tree's rank for it (0: the file's `rank`).
void SetRank(int rank);

// Any thread: the fire burns in hand `side` now, so that hand's grip is the fire's: it takes no
// weapon, gadget or rein (HeadTracking.cpp, with the fist gate's own suppression).
bool InHand(int side);

// Its fire in the world for the overlays (CameraProbe.cpp ProjectOverlays): the ball over the palm
// or in flight, its trail, its burst. False: nothing to draw.
bool FireScene(uint64_t now, flame::Scene* out);

}  // namespace tsv::onibi
