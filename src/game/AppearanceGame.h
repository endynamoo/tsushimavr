#pragma once

#include <cstdint>

namespace tsv::feature {
class Feature;
}  // namespace tsv::feature

// Jin's appearance, the game's side (appearance.txt, game/Appearance.h, docs/JIN-APPEARANCE.md).
// Only the read-only `probe` is built: his rig's joints by name (what the VR body would need on
// another body), the Legends byte and gender, his model's head, hair and body groups, and the
// pawn's three group sets by state (+0x68C400's lists, logged whenever they change).
namespace tsv::appearance {

// The feature table's row (src/feature/Features.cpp): the switch and the probe on each image.
feature::Feature& TableRow();

// Whether the hero model of `package` (Appearance.h kHeroPackage, kHeroinePackage) is registered
// (loaded) in this session: +0x79C280's list, read the same way, nothing called. False when the
// list's code is not as expected.
bool ModelRegistered(uint64_t package);

// The registered hero model of `package` itself (the node +0x79C280 returns, read the same way,
// nothing called): 0 when not registered or the list's code is not as expected.
uintptr_t RegisteredModel(uint64_t package);

}  // namespace tsv::appearance
