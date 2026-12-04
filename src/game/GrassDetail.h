#pragma once

// Keeps the detailed grass blades further from the camera. No game or Windows code here,
// so the logic can be tested on its own.
//
// The game has two kinds of blade: 15 points (13 triangles) and 7 points (5). A tile of
// grass uses the second when its squared distance is over 1250^2 cm, times the square of
// a scale that the game works out. The shader also gets the range 1000 to 1250, which
// ends where the tiles change, so it is probably where near blades take the simple
// shape. Both have to move together. Points per blade are not given to the shader, so
// they are probably built into it, and are not changed.

#include <cstdint>

namespace tsv::grass {

// Each is after its function loads the values, and before its loop, so they are
// multiplied once for each call. Nothing else uses those registers for anything else.
inline constexpr uintptr_t kTileOffset = 0x798903;  // xmm13 = 1250^2
inline constexpr uint8_t kTileBytes[9] = {0x44, 0x0F, 0x29, 0xB4, 0x24, 0xE0, 0x00, 0x00, 0x00};
inline constexpr uintptr_t kDrawOffset = 0x79A162;  // xmm13 = 1250, xmm14 = 1000
inline constexpr uint8_t kDrawBytes[8] = {0x89, 0x7C, 0x24, 0x7C, 0x89, 0x5C, 0x24, 0x78};

inline constexpr float kFadeStart = 1000.0f;  // cm
inline constexpr float kFadeEnd = 1250.0f;
inline constexpr float kTileLimit = kFadeEnd * kFadeEnd;

inline constexpr float kDefaultScale = 4.0f;  // without grass_detail.txt

// 1 (the game's own) unless it is from 1 to 4. Written so that NAN is 1 too.
inline float ValidScale(float scale) { return scale > 1.0f && scale <= 4.0f ? scale : 1.0f; }

// Both leave values that are not the expected ones alone.
inline void ScaleTileLimit(float& limit, float scale) {
    if (limit == kTileLimit) {
        limit *= ValidScale(scale) * ValidScale(scale);
    }
}

inline void ScaleFade(float& start, float& end, float scale) {
    if (start == kFadeStart && end == kFadeEnd) {
        start *= ValidScale(scale);
        end *= ValidScale(scale);
    }
}

}  // namespace tsv::grass
