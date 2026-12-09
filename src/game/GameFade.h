#pragma once

// The game's own full-screen fade (docs/STORY-STAMP.md "Bout 256: the black that stayed"): the
// pure part, tested by spirit_start_selftest; the game side is GameFadeGame.cpp.
//
// What the game does [static, build v1053.9.1110.1020, read from the player's own exe]:
// - The fade is one global object (`+0x14AFF80`, the warp hands it to `+0x7285E0` at
//   `+0x91BC97`). It holds the colour shown now (RGBA floats at +0x0, alpha at +0xC), a byte at
//   +0x10 "the screen is black", and three layers from +0x20, 0x30 bytes each: +0x0 the state
//   (0 idle, 1 fading to its colour, 2 holding it, 3 fading back), +0x4 the rate, +0x8 the
//   step (0..1), +0xC a delay in frames, +0x10 the colour it fades from and +0x20 the colour it
//   fades to.
// - Each frame the game's tick (`+0x4C4DF7` -> `+0x5A0DB0` -> `+0x7286A0`) steps the layers,
//   puts their colours together at +0x0, and sets +0x10 when a layer holds (state 2) and the
//   alpha is over 0.996. Then **the world-mode byte (game +0x80F09) is 0, "no world", while +0x10
//   is set** (`+0x5A0E26`): the game draws no 3D world at all, only its UI, until a layer lets
//   go.
// - A layer lets go when the script that asked for it fades back (state 3), or when a warp
//   starts: the warp's start calls `+0x7285E0`, which puts layers 1 and 2 back to idle (state
//   0, rate 0, step 1, both colours clear). Layer 0 it leaves alone.
//
// Bout 256: the dismount's own black (`t_player_knocked_out_black_fill`, m_gp_invasion) held a
// layer black; the scenes and the warp that let it go in a played game were stamped complete,
// so nothing let it go: fade alpha 1.000 and world mode 0 from the dismount to the end of the
// log (2.8 minutes), the player's view black after the mod's own fade had lifted. The mod now
// does what the warp's start does: the held layers back to idle, under the mod's own black.
#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <string>

#include "game/GamePieces.h"

namespace tsv::gamefade {

enum PieceId : int { kPieceFade, kPieceReset, kPieceLayers, kPieceWorldMode, kPieceCount };

inline constexpr pieces::Piece kPieces[kPieceCount] = {
    // The warp's start hands the fade object to the reset: `lea rcx, fade; call +0x7285E0`.
    {"the full-screen fade (+0x14AFF80)", 0x91BC90,
     "83 A3 28 02 00 00 BF 48 8D 0D ?? ?? ?? ?? E8 ?? ?? ?? ?? 48 8D 0D", 7, 3, 7, 0x14AFF80},
    // Layers 1 and 2 back to idle (layer 0 is skipped): the warp's own reset.
    {"the fade's reset (+0x7285E0)", 0x7285E0,
     "45 33 C9 41 8B C1 85 C0 74 33 0F 57 C0 48 63 D0 4C 8D 04 52 4D 03 C0 42 C7 44 C1 28 00 00 80 "
     "3F 46 89 4C C1 24 42 0F 11 44 C1 40 42 0F 11 44 C1 30 46 39 4C C1 20 74 05 46 89 4C C1 20 FF "
     "C0 83 F8 03 75 C2 C3"},
    // The layers' step: the state at layer +0x20 (2: holding), its colour at +0x40, 0x30 each.
    {"the fade's layers (+0x7286A0)", 0x728707,
     "41 8B 4C D0 20 83 F9 02 0F 85 ?? ?? ?? ?? 41 B2 01 41 0F 10 54 D0 40"},
    // The world mode is 0 while the fade's +0x10 is set (the global it reads: fade + 0x10).
    {"the world mode from the fade's black (+0x5A0E14)", 0x5A0E14,
     "8B 05 ?? ?? ?? ?? 83 C0 FE 83 F8 02 76 ?? 84 C9 75 ?? 38 0D ?? ?? ?? ?? 74 ?? 88 8B 09 0F 08 00",
     18, 2, 6, 0x14AFF90},
};

inline constexpr size_t kLayerCount = 3;
inline constexpr size_t kLayersAt = 0x20;
inline constexpr size_t kLayerSize = 0x30;
inline constexpr size_t kBlackAt = 0x10;
inline constexpr size_t kAlphaAt = 0xC;
inline constexpr size_t kFadeBytes = kLayersAt + kLayerCount * kLayerSize;  // 0xB0
inline constexpr float kOpaque = 0.996f;  // the game's own "black" (254/255, +0x1147A34)

enum LayerState : int32_t { kIdle = 0, kFading = 1, kHolding = 2, kFadingBack = 3 };

struct Layer {
    int32_t state = kIdle;
    float rate = 0.0f;
    float step = 0.0f;
    int32_t delay = 0;
    float from[4] = {};
    float to[4] = {};
};

struct Fade {
    float color[4] = {};  // what the game shows now (alpha [3])
    bool black = false;   // +0x10: the world is not drawn
    Layer layers[kLayerCount];
};

// The object's first kFadeBytes bytes.
inline Fade Parse(const uint8_t* bytes) {
    Fade f;
    std::memcpy(f.color, bytes, sizeof(f.color));
    f.black = bytes[kBlackAt] != 0;
    for (size_t i = 0; i < kLayerCount; ++i) {
        const uint8_t* l = bytes + kLayersAt + i * kLayerSize;
        Layer& o = f.layers[i];
        std::memcpy(&o.state, l + 0x0, 4);
        std::memcpy(&o.rate, l + 0x4, 4);
        std::memcpy(&o.step, l + 0x8, 4);
        std::memcpy(&o.delay, l + 0xC, 4);
        std::memcpy(o.from, l + 0x10, 16);
        std::memcpy(o.to, l + 0x20, 16);
    }
    return f;
}

// A layer that covers the view: holding an opaque colour, or on its way to one.
inline bool Covers(const Layer& l) {
    return (l.state == kHolding || l.state == kFading) && l.to[3] >= 0.5f;
}

// The game's own fade keeps the view black: its black byte (the world not drawn), or the colour
// shown now opaque with a layer covering.
inline bool HoldsBlack(const Fade& f) {
    if (f.black) return true;
    if (f.color[3] < kOpaque) return false;
    for (const Layer& l : f.layers) {
        if (Covers(l)) return true;
    }
    return false;
}

// Which layers to let go (bit i: layer i): the covering ones.
inline unsigned ClearMask(const Fade& f) {
    unsigned m = 0;
    for (size_t i = 0; i < kLayerCount; ++i) {
        if (Covers(f.layers[i])) m |= 1u << i;
    }
    return m;
}

// The warp's reset (+0x7285E0) clears layers 1 and 2 only.
inline constexpr unsigned kResetMask = 0x6;

// A layer as the reset leaves it: idle, rate 0, step 1, both colours clear (written as the
// layer's 0x30 bytes at `out`).
inline void IdleLayerBytes(uint8_t* out) {
    std::memset(out, 0, kLayerSize);
    const float one = 1.0f;
    std::memcpy(out + 0x8, &one, 4);
}

inline const char* StateName(int32_t s) {
    switch (s) {
        case kIdle: return "idle";
        case kFading: return "fading in";
        case kHolding: return "holding";
        case kFadingBack: return "fading back";
        default: return "?";
    }
}

// "alpha 1.00, black (no world); layer 0 idle, layer 1 holding (0.0 0.0 0.0 1.00), layer 2 idle".
inline std::string Describe(const Fade& f) {
    char b[320];
    int n = std::snprintf(b, sizeof(b), "alpha %.2f, %s", f.color[3],
                          f.black ? "black (the world not drawn)" : "the world drawn");
    for (size_t i = 0; i < kLayerCount && n > 0 && n < static_cast<int>(sizeof(b)); ++i) {
        const Layer& l = f.layers[i];
        if (l.state == kIdle) {
            n += std::snprintf(b + n, sizeof(b) - n, "%s layer %zu idle", i ? "," : ";", i);
        } else {
            n += std::snprintf(b + n, sizeof(b) - n, "%s layer %zu %s to (%.1f %.1f %.1f %.2f) at %.2f",
                               i ? "," : ";", i, StateName(l.state), l.to[0], l.to[1], l.to[2],
                               l.to[3], l.step);
        }
    }
    return b;
}

}  // namespace tsv::gamefade
