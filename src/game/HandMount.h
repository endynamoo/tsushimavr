#pragma once

// Measured grip -> hand-bone mount for the proxy VRIK (docs/PROXY-INPUT.md
// "Mount calibration"). The OpenXR grip pose is not a hand-bone frame: its
// origin sits inside the controller and its axes do not match the hand bone.
// This module measures both offsets once, persists them to hand_mount.txt next
// to the game exe, and hands the result to the renderer.
//
// Conventions: proxy body space, centimetres, +X forward, +Y left, +Z up;
// quaternions (x, y, z, w), active, right-handed, q1 * q2 applies q2 first.
//
// Capture protocol: creating hand_mount_capture.txt starts a ~1 s collection
// (60 fresh frames per hand). The module then writes hand_mount.txt, deletes
// the trigger and logs the measured values. hand_mount.txt is polled once a
// second and reloaded when its write time changes.

namespace tsv::proxymount {

struct HandMount {
    // Grip origin -> hand-bone head, expressed in the grip frame, cm.
    float translation[3] = {0.0f, 0.0f, 0.0f};
    // Grip frame -> hand-bone world frame rotation.
    float rotation[4] = {0.0f, 0.0f, 0.0f, 1.0f};
    // False when no measured mount is loaded: consumers keep the raw grip
    // position and pass nullptr for the hand orientation.
    bool valid = false;
};

// Polls hand_mount.txt (at most once a second) and drives the capture trigger.
// Call once per fresh input frame.
void Update();

// Mount for hand 0 = left, 1 = right. Update() must have run at least once.
const HandMount& Current(int hand);

// True while a triggered capture is still collecting samples.
bool CaptureActive();

// Feeds one fresh frame for one hand: the live grip pose in body space and the
// rest hand-bone head/world rotation from the same ResetToRest pose. Only call
// while the hand's grip is valid and the pose is still at rest. Returns true on
// the call that completes the capture and writes hand_mount.txt.
bool CaptureFeed(int hand, const float gripPosition[3], const float gripRotation[4],
                 const float handPosition[3], const float handRotation[4]);

}  // namespace tsv::proxymount
