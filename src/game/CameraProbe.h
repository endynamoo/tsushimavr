#pragma once

#include <string>

namespace tsv::camera {

// Hooks the transform-batch builder that writes the camera palette
// (module+0xEDEEF0 entry, module+0xB2E1BC return on build v1053.9.0623.1807).
// Logs candidate palette bases and applies a live yaw offset to a chosen base.
void Start(const std::wstring& moduleDir);
void Stop();

}  // namespace tsv::camera
