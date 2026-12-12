#pragma once

#include <string>

// Auto calibration's runtime (docs/AUTO-CALIBRATION.md): a small thread that shows the prompt
// on the first start (until one calibration succeeded: calibration.ini), and watches for the
// T-pose when the prompt is up, when the VR main menu's Recalibrate or calibrate_now.txt asks
// for one (the launcher's "Calibrate my body") or,
// with auto_calibrate.txt, at any time; buzzes the controllers while it is held; and then
// writes reach.txt and the head anchor's three files, each copied aside first
// (<file>.before_calibration) unless the last calibration wrote it, with a record in
// calibration.ini. The math is in AutoCalibrate.h.
namespace tsv::autocal {

void Start(const std::wstring& moduleDir);
void Stop();

// Shows the prompt again (the VR main menu's Recalibrate): it comes up once the game is in
// play, as on the first start. `why` is for the log (a string literal).
void RequestNow(const char* why);

}  // namespace tsv::autocal
