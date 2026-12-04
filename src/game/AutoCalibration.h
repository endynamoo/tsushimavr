#pragma once

#include <string>

// Auto calibration's runtime (docs/AUTO-CALIBRATION.md): a small thread that watches for
// the T-pose when calibrate_now.txt asks for one (the launcher's "Calibrate my body") or,
// with auto_calibrate.txt, at any time; buzzes the controllers while it is held; and then
// writes reach.txt and the head anchor's three files, each copied aside first
// (<file>.before_calibration) unless the last calibration wrote it, with a record in
// calibration.ini. The math is in AutoCalibrate.h.
namespace tsv::autocal {

void Start(const std::wstring& moduleDir);
void Stop();

}  // namespace tsv::autocal
