#pragma once

#include <cstdint>
#include <string>

#include "game/Ki.h"
#include "game/Tsukumo.h"
#include "render/FlameMath.h"
#include "render/GadgetMeshData.h"

// Tsukumo in the game (game/Tsukumo.h has the rules): the cast forms the ring of spirit kunai round
// the onryō, the camera update sends one at the nearest aware enemy every so often on the game's own
// kunai and steers it, and the overlays draw the ring (Placed, SpiritScene). docs/JUTSU-TREE.md 2.3.
namespace tsv::tsukumo {

// A cast, from the jutsu's gate (the XR thread). `payKi`: what the game step spends as `payAs` when
// the ring forms (0: free).
struct CastAsk {
    float power = 1.0f;
    bool empowered = false;
    float payKi = 0.0f;
    ki::Ability payAs = ki::Ability::Count;
};
// Asks the ring (the camera update forms it and pays; a ring already up is renewed). False:
// tsukumo.txt says off (said in `why`; nothing is spent).
bool Cast(const CastAsk& ask, const char** why = nullptr);
// The ring is up now. Any thread.
bool Up();

// tsukumo.txt read (the XR thread, when it changed; JutsuArtsGame.cpp).
void SetSettings(bool exists, const std::string& text);
Config Settings();
// The tree's rank for it (wave B; the file's `rank` until then).
void SetRank(int rank);

// The camera update (jutsu::GameStep): the ring, its strikes, their flights.
void GameStep(uintptr_t jin, bool dead, uint64_t now);

// For the overlays (CameraProbe.cpp ProjectOverlays; the game's thread): the spirit kunai as meshes
// (in the ring and flying; at most `most`), and their spirit light (a wisp at each, a hit's flash).
int Placed(uint64_t now, gadgetmesh::Placed* out, int most);
bool SpiritScene(uint64_t now, flame::Scene* out);

}  // namespace tsv::tsukumo
