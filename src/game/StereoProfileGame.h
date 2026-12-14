#pragma once

// The native stereo profile in the game (StereoProfile.h, docs/NATIVE-STEREO.md B13-profile):
// the sun's near cascades' hook, and the profile's state for the control thread
// (CameraProbe.cpp applies it with foliage.txt and shadow_distance.txt).

#include <cstdint>

#include "game/StereoProfile.h"

namespace tsv::feature {
class Feature;
}  // namespace tsv::feature

namespace tsv::stereoprofile {

// The feature table's row (src/feature/Features.cpp): its install (the cascade fit's split code
// checked by its bytes and hooked; logged either way) and its switch read (stereo_profile.txt).
feature::Feature& TableRow();

// The settings as last read (any thread).
Settings Current();

// Whether the profile is in force (native stereo's pairs run and the file does not say off),
// as of the row's last read (any thread).
bool InForce();

}  // namespace tsv::stereoprofile
