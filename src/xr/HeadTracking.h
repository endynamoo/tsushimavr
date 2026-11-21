#pragma once

namespace tsv::xr {

// Starts a headless OpenXR session on a background thread and exposes the HMD
// orientation. Requires the game's D3D12 device/queue (probe::Device/Queue).
void Start();
void Stop();

bool Active();
float HeadYawDegrees();
float HeadPitchDegrees();

}  // namespace tsv::xr
