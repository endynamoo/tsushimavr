#pragma once

#include <cstdint>
#include <string>

#include "game/Tsukumo.h"
#include "render/FlameMath.h"
#include "render/GadgetMeshData.h"

// Tsukumo in the game (game/Tsukumo.h has the rules): registered as the art `tsukumo` (JutsuArts.h).
// Its cast forms the ring of spirit kunai round the onryō, the camera update sends one every so
// often (ArtFlightGame.h), and the overlays draw them (Placed, SpiritScene). docs/JUTSU-TREE.md 2.3.
namespace tsv::tsukumo {

// tsukumo.txt read (the XR thread, when it changed).
void SetSettings(bool exists, const std::string& text);
// The skill tree's rank for it (0: the file's `rank`).
void SetRank(int rank);

// For the overlays (CameraProbe.cpp ProjectOverlays): the spirit kunai as meshes (in the ring and
// flying; at most `most`), and their spirit light (a wisp at each, a hit's flash).
int Placed(gadgetmesh::Placed* out, int most);
bool SpiritScene(uint64_t now, flame::Scene* out);

}  // namespace tsv::tsukumo
