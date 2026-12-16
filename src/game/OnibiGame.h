#pragma once

#include <cstdint>
#include <string>

#include "game/Ki.h"
#include "game/Onibi.h"
#include "render/FlameMath.h"

// Onibi in the game (game/Onibi.h has the rules): the cast lights the fire in a hand, the camera
// update follows the hand for its throw, makes the game's fire ammo at the hand and steers it into
// its enemy, and bursts it; the overlays draw the ball (FireScene). docs/JUTSU-TREE.md 2.3.
namespace tsv::onibi {

// A cast, from the jutsu's gate (the XR thread). `hand` as HeadTracking's: 0 the left, 1 the right,
// 2 both. `payKi`: what the game step spends as `payAs` when the fire lights (0: free).
struct CastAsk {
    float power = 1.0f;
    bool empowered = false;
    int hand = 2;
    float payKi = 0.0f;
    ki::Ability payAs = ki::Ability::Count;
};
// Asks the fire (the camera update lights it and pays). False: onibi.txt says off, or it already
// burns or flies (said in the log; nothing is spent).
bool Cast(const CastAsk& ask, const char** why = nullptr);
// The fire burns in a hand or flies now. Any thread.
bool Busy();

// onibi.txt read (the XR thread, when it changed; JutsuArtsGame.cpp).
void SetSettings(bool exists, const std::string& text);
Config Settings();
// The tree's rank for it (wave B; the file's `rank` until then).
void SetRank(int rank);

// The camera update (jutsu::GameStep): the cast, the hand, the throw, the flight, the burst.
void GameStep(uintptr_t jin, bool dead, uint64_t now);

// Its fire in the world for the overlays (CameraProbe.cpp ProjectOverlays; the game's thread):
// the ball in the hand or in flight, its trail, its burst. False: nothing to draw.
bool FireScene(uint64_t now, flame::Scene* out);

}  // namespace tsv::onibi
