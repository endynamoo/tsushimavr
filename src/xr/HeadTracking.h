#pragma once

#include <cstdint>

namespace tsv::xr {

// Starts a headless OpenXR session on a background thread and exposes the HMD
// orientation. Requires the game's D3D12 device/queue (probe::Device/Queue).
void Start();
void Stop();

bool Active();
float HeadYawDegrees();
float HeadPitchDegrees();
bool HandPose(int hand, float position[3], float orientation[4]);
bool HeadPose(float position[3], float orientation[4]);
bool HeadPositionOffset(float offset[3]);

// GetTickCount64() of the last valid sample for staleness gating (50 ms is the
// proxy body's threshold). Zero means the pose has never been valid.
uint64_t HeadPoseTickMs();
uint64_t HandPoseTickMs(int hand);
bool CutsceneDetected();

// Monotonic counter: increments when the XR session gains focus. Consumers
// (proxy input/pose) reset transient state on a change — recentering or a
// desktop round-trip invalidates the tracking origin and any cached registration.
uint64_t SessionEpoch();

// AER stereoscopy: the game renders one eye per frame, alternating. The camera
// hook offsets the camera by CurrentEye(), and the Present callback copies the
// frame into that eye's texture.
bool StereoEnabled();
int CurrentEye();
float StereoToeDegrees();
float StereoHalfIpd();
void SetStereoToe(float degrees);
void SetStereoHalfIpd(float centimetres);

}  // namespace tsv::xr
