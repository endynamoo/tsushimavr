#pragma once

#include <cstdint>

namespace tsv::feature {
class Feature;
}  // namespace tsv::feature

// corpse_probe.txt (CorpseProbe.h, docs/CORPSE-LIFETIME.md): the game's side. Reads only.
namespace tsv::corpseprobe {

// Whether `person` is a dead body the probe follows. Called for every character the game takes
// out of its world (DebugTools' hook at +0x698720), on the game's thread: one load while the probe
// is off or follows nobody.
bool Follows(uintptr_t person);
// He is being taken out now, still whole: `fn` and `ret` are the functions on the game's stack and
// their return addresses, innermost first. Reads his fields a last time; the line is written later.
void Taken(uintptr_t person, const uint32_t* fn, const uint32_t* ret, int frames);

// The feature table's row (src/feature/Features.cpp).
feature::Feature& TableRow();

}  // namespace tsv::corpseprobe
