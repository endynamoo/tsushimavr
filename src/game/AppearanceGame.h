#pragma once

namespace tsv::feature {
class Feature;
}  // namespace tsv::feature

// Jin's appearance, the game's side (appearance.txt, game/Appearance.h, docs/JIN-APPEARANCE.md).
// Only the read-only `probe` is built: his rig's joints by name (what the VR body would need on
// another body), the Legends byte and gender, and his model's head, hair and body groups.
namespace tsv::appearance {

// The feature table's row (src/feature/Features.cpp): the switch and the probe on each image.
feature::Feature& TableRow();

}  // namespace tsv::appearance
