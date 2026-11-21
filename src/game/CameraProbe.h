#pragma once

#include <string>

namespace tsv::camera {

struct Snapshot {
    float right[3];
    float up[3];
    float forward[3];
    float position[3];
    bool valid;
};

// Hooks the transform-batch builder that writes the camera palette
// (module+0xEDEEF0 entry, module+0xB2E1BC return on build v1053.9.0623.1807).
// Logs candidate palette bases and applies a live yaw offset to a chosen base.
void Start(const std::wstring& moduleDir);
void Stop();

// Latest camera palette basis/position written by the game. Safe to call from
// another thread; returns false until the first camera-like write.
bool GetSnapshot(Snapshot* out);

}  // namespace tsv::camera
