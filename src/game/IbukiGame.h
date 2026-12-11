#pragma once

#include <cstdint>
#include <string>

#include "game/Ibuki.h"

namespace tsv::feature {
class Feature;
}  // namespace tsv::feature

// Ibuki, the game's side (docs/IBUKI.md). The rules are in Ibuki.h.
//
// The threads: the control thread reads ibuki.txt (the feature row's ReadSwitch); the XR thread
// watches the pose (UpdatePose, HeadTracking.cpp beside Raiken's stance), fills Ki and pulses the
// hands; the game's thread (the blend) makes the wind pulse: the grass pushed outward in a ring
// from Jin (grass touch's displacement psys, moved out each frame) and the world's wind gusting
// once round him.
namespace tsv::ibuki {

// The control thread: ibuki.txt (on while there).
void SetSettings(bool exists, const std::string& text);
// Any thread: a copy of ibuki.txt's settings.
Settings Current();

// The XR thread, each input frame: Raiken's pose input (Raiken.h PoseInput, `scale` filled
// here), its `free` already both hand-to-hand's free fist and camera::HandFree. Fires the breath
// (Ki full, both hands' pulse, the banner, the wind pulse asked of the game's thread) or the
// refusal (Ki already full: a light buzz and the banner).
void UpdatePose(raiken::PoseInput in);

// The feature table's row (src/feature/Features.cpp): the particle code's check, ibuki.txt's
// read and the wind pulse (the blend, the game's thread).
feature::Feature& TableRow();

}  // namespace tsv::ibuki
