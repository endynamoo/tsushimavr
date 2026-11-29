#pragma once

#include <cstdint>

// Opt-in recorder that measures how many frames pass between a camera update and
// the Present that shows it. Create pose_trace.txt next to the exe while in
// gameplay: the file is consumed, 20 seconds are recorded to pose_trace.bin, and
// tools/analyze_pose_trace.py compares image motion with camera motion.
namespace tsv::trace {

inline constexpr uint32_t kStripWidth = 512;
inline constexpr uint32_t kStripHeight = 16;

// Cheap. Polls the trigger file at most twice a second.
bool Enabled();

// Gameplay camera update: `count` is its running number, `presented` the frames
// presented so far, `pose` the row-vector matrix handed to the game.
void Camera(uint64_t count, uint64_t presented, const float pose[16]);

// A captured Present, the image it belongs to, and the pose matched to it.
void Present(uint64_t sequence, uint64_t frame, float tanH, uint32_t width,
             const float headOrientation[4]);

// Brightness of each column in the strip at the centre of image `sequence`.
void Strip(uint64_t sequence, const uint16_t columns[kStripWidth]);

}  // namespace tsv::trace
