#pragma once

#include <cstdint>
#include <string>

#include "game/Raiken.h"

namespace tsv::feature {
class Feature;
}  // namespace tsv::feature

// Raiken, the game's side (docs/RAIKEN.md). The rules are in Raiken.h.
//
// The threads: the control thread reads raiken.txt and calibration.ini (the feature row's
// ReadSwitch); the XR thread watches the stance (UpdateStance, HeadTracking.cpp after the fist
// gate); the pose job's Mushin::Drive takes the stance's toggle (TakeStance) and runs the focus
// (Mushin.h Focus, its Raiken mode); the camera update makes the flurry's dashes (RealHit.cpp
// PunchDashAsk, the punch dash in Raiken's mode); the game's thread (the blend) starts and stops the electricity on Jin's joints.
namespace tsv::raiken {

// The control thread: raiken.txt (on while there) and calibration.ini's text (empty: none).
void SetSettings(bool exists, const std::string& text);
void SetCalibration(const std::string& ini);
// calibration.ini's height (eye_height_cm, else height_from_span_cm), cm; 0 when not there. Any
// thread (the crouch's standing height, Crouch.h).
float CalibratedHeightCm();
// Any thread: a copy of raiken.txt's settings.
Settings Current();
// Any thread: raiken.txt has it on.
bool On();
// Any thread: its Ki (Ki.h Ability::Raiken; ki.txt `cost raiken`).
float Cost();
// Any thread: the ranges' scale for the player's height (Raiken.h ScaleFor).
float Scale();

// The XR thread, each input frame: the player's hands (Raiken.h PoseInput; `scale` and `active`
// are filled here). Logs the stance's taking, its letting go and its toggle.
void UpdateStance(PoseInput in);

// The pose job (Mushin.cpp Drive): the stance was held its time since the last call (once; a
// toggle older than 0.5 s is dropped).
bool TakeStance();

// Mushin.cpp, as Raiken's focus begins and ends (the log, and the XR thread's exit hold).
void NoteBegin();
void NoteEnd();

// The feature table's row (src/feature/Features.cpp): the particle code's check, raiken.txt's
// read and the electricity on Jin (the blend, the game's thread).
feature::Feature& TableRow();

}  // namespace tsv::raiken
