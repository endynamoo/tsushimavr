#pragma once

#include <cstdint>

#include "game/AutoTraverse.h"
#include "game/HandInteract.h"

namespace tsv::feature {
class Feature;
}  // namespace tsv::feature

// hand_interact.txt (HandInteract.h): the game's side. A log-only hook on the start of the
// game's interact notifier (CInteract's vtable slot 62, +0x6AE4A0, called by SetState +0x6B02F0
// after each change of +0x5E0) keeps the list of interacts that are on; each image the camera
// update measures how far Jin and each hand are from them. Research:
// build/housekeeping/captures/HAND-INTERACT-RESEARCH-2026-12-08.md.
namespace tsv::handinteract {

// base: the game's image. Checks the notifier's bytes (at its place, else by its pattern) and
// the state field's read in it, then hooks its start. Nothing is hooked if either differs.
void Install(uintptr_t base);
void Remove();
bool Hooked();

// From the input thread, after reading hand_interact.txt: the probe's lines here follow it.
void SetConfig(const Config& c);

// The camera update (the game's thread): Jin's root (row-vector: rows forward, left, up, then
// his place; game cm), each hand's grip in his model space and whether it is tracked. Builds
// the scene (LatestScene) and writes the probe's lines.
void Measure(const float root[16], const float grips[2][3], const bool valid[2]);

// The last scene, if Measure made one within maxAgeMs.
bool LatestScene(Scene* out, uint64_t maxAgeMs);

// auto_traverse.txt (AutoTraverse.h), from the input thread after reading it: the scene is built
// for it too (with no hand_interact.txt), and each new prompt's facts are logged.
void SetTraverse(const autotraverse::Config& c);
// From the input thread: take `interact` by the game's SetState(interact, 2) at the next camera
// update, if it is still the CURRENT one (auto_traverse.txt `setstate`). False when SetState's
// bytes were not as expected at Install (then nothing is ever called).
bool RequestSetState(uintptr_t interact);
// From the input thread: `interact` is being taken (a prompt hidden by `hide` is shown again
// first, so the game's own checks see it as it was).
void NoteTaken(uintptr_t interact);

// The feature table's row (src/feature/Features.cpp, docs/FEATURE-BASE.md P3): its install and removal.
feature::Feature& TableRow();

}  // namespace tsv::handinteract
