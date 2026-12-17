#pragma once

// The game's own light for the gadget meshes (game_depth.txt `light=game`, the default;
// docs/GADGET-RENDER-PLAN.md section 6). No game or Windows code here (game_depth_selftest).
//
// [static, build v1053.9.1110.1020; build/housekeeping/captures/MUSHIN-NIGHT-2026-12-06.md, read
// again 2026-12-14] The time of day is one static state at +0x14AD970 (the sun's update is given
// it: +0x4C4E49 `lea rcx, [rip+0xFE8B20]` then `call +0x65A800`). Its +0x10 is the sun's
// direction, +0x70 the moon's, and +0x65A830 blends the two by their brightness (the luminance
// weights 0.2126, 0.7152, 0.0722 on the sun's colour +0x20 and the moon's +0x80) with the
// vector lerp +0x7DE0F0 (sun +0x10, moon +0x70) and stores the result at +0x90
// (+0x65AA50 `movups [rsi+0x90], xmm1`): the directional light the renderer is handed. It is a
// lerp of two unit vectors, so not always unit length itself.
//
// Which way it points (toward the light or along its rays) was not proven statically. Either
// way the light is above the ground while it lights anything, so the direction toward it is the
// one of the two signs that points up (game world: Z up, as the mod's camera rows). A light
// below the horizon (the sun set and no moon) is taken as from above, mirrored: the image's own
// darkness, which the shader also reads, dominates then.
#include <cmath>
#include <cstddef>
#include <cstdint>

namespace tsv::scenelight {

inline constexpr uintptr_t kState = 0x14AD970;     // the time-of-day state (static)
inline constexpr size_t kDirectionalAt = 0x90;      // float[3]: the directional light
// The sun's and the moon's colours the blend weighs (+0x65A830, above): float[3] each, their
// scale the renderer's own (only their hue and which is brighter are used: GadgetShade.h).
inline constexpr size_t kSunColourAt = 0x20;
inline constexpr size_t kMoonColourAt = 0x80;
inline constexpr uintptr_t kStore = 0x65AA50;       // movups [rsi+0x90], xmm1
inline constexpr uint8_t kStoreBytes[7] = {0x0F, 0x11, 0x8E, 0x90, 0x00, 0x00, 0x00};
inline constexpr uintptr_t kStateLoad = 0x4C4E49;   // lea rcx, [rip+0xFE8B20] ; call +0x65A800
inline constexpr uint8_t kStateLoadBytes[12] = {0x48, 0x8D, 0x0D, 0x20, 0x8B, 0xFE,
                                                0x00, 0xE8, 0xAB, 0x59, 0x19, 0x00};

// The direction toward the light (unit, z >= 0) from the game's raw vector; false when the
// vector is not a direction (not finite, or too short: the lerp of opposite vectors).
inline bool Toward(const float raw[3], float out[3]) {
    const float x = raw[0], y = raw[1], z = raw[2];
    if (!std::isfinite(x) || !std::isfinite(y) || !std::isfinite(z)) return false;
    const float length = std::sqrt(x * x + y * y + z * z);
    if (!(length > 0.1f) || length > 10.0f) return false;
    const float sign = z < 0.0f ? -1.0f : 1.0f;
    out[0] = sign * x / length;
    out[1] = sign * y / length;
    out[2] = sign * z / length;
    return true;
}

}  // namespace tsv::scenelight
