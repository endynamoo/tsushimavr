#pragma once

#include <cstdint>
#include <string>

namespace tsv::feature {
class Feature;
}  // namespace tsv::feature

// The Eternal Sunshine switch, the game's side (the rules in Sunshine.h; the research in
// build/housekeeping/captures/ETERNAL-SUNSHINE-RESEARCH-2026-12-08.md). sunshine.txt in the
// game folder: on while it is there, the world's clock held at 12:00 and the weather Clear.
namespace tsv::sunshine {

// Once at start (CameraProbe, beside mushin::InstallStorm): the clock's step, SetTime, the
// sun's override and the weather maker checked by their bytes; one log line says what was found.
void Install(uintptr_t base);
// The control thread: sunshine.txt's text (Sunshine.h Parse); logs what changed.
void SetSettings(bool exists, const std::string& text);
// The game's thread, each blend of the environment (CameraProbe.cpp OnSteadyBlend, before
// Mushin's storm and night): the clock held, the weather asked for, the sun, the probe.
void Tick();
// For Mushin's night (MushinStormGame.cpp ApplyNight): true and the sun's hour while "sun <h>"
// holds the game's sun override, so the night takes it from there and gives it back so.
bool HoldsSun(float* hour);

// The feature table's row (src/feature/Features.cpp, docs/FEATURE-BASE.md P4,
// P3): its install, and the blend's Tick.
feature::Feature& TableRow();

}  // namespace tsv::sunshine
