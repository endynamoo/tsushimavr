#pragma once

namespace tsv::camera {

// Hooks the return site of the transform-batch builder that writes the camera
// palette (module+0xB2E1BC on build v1053.9.0623.1807). Logs the destination
// base and, when configured, applies a yaw offset to the camera matrix at
// base+0x240.
void Start();
void Stop();

}  // namespace tsv::camera
