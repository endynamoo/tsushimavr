#pragma once

#include <cstdint>
#include <string>

#include "render/FrameCapture.h"

namespace tsv::camera {

struct Snapshot {
    float right[3];
    float up[3];
    float forward[3];
    float position[3];
    uint64_t tickMs;  // GetTickCount64 at the pose-path/builder write
    bool valid;
};

// Eye pose for the body anchor, taken at View::SetPose (module+0x806E50). The
// basis is level and follows the game camera's heading; the position includes the
// first-person offset and, in VR, the head offset. This is the pose path the body anchor uses,
// not the palette render camera. Translation is row 3 of a row-vector matrix in
// game centimetres; the basis is the three stored triples (rows). viewSign is
// dot(cross(up, right), view): +1 means the third triple is view-forward, -1
// means it is view-backward, so a caller can rebuild the proper frame without
// guessing. Safe to call from another thread.
struct EyePose {
    float right[3];
    float up[3];
    float view[3];
    float position[3];
    float viewSign;
    uint64_t tickMs;
    bool valid;
};

// Hooks the transform-batch builder that writes the camera palette
// (module+0xEDEEF0 entry, module+0xB2E1BC return on build v1053.9.0623.1807).
// Logs candidate palette bases and applies a live yaw offset to a chosen base.
void Start(const std::wstring& moduleDir);
void Stop();

// The camera used for the image presented as frame `presentFrame`
// (probe::FrameIndex() inside the Present callback). tanH/tanV are those of the
// game's 3D view; see cameramath::ImageTangents for the whole image.
capture::RenderedView RenderedViewFor(uint64_t presentFrame);

// After each image is shown (the Present callback): while the bow is drawn (vr_bow.txt),
// turns the main view's pose onto the arrow's line until the game's next View::SetPose, so
// that the game's update aims along it and the image is still drawn from the head.
void AimView();

// Latest camera palette basis/position written by the game. Safe to call from
// another thread; returns false until the first camera-like write.
bool GetSnapshot(Snapshot* out);

// Latest final eye pose from the pose path. Returns false until the first pose
// copy (or while the seqlock write is in progress).
bool GetEyePose(EyePose* out);

}  // namespace tsv::camera
