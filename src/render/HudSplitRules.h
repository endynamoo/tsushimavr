#pragma once

// The rules of the HUD split (render/HudSplit.h), with no D3D12 calls, so that they can be
// tested on their own (tests/hud_split_selftest.cpp).
//
// The game draws its 3D scene, its post-processing into the backbuffer, and then its UI over
// that. The draw trace of 2026-12-03 (docs/GAME-DEPTH-PLAN.md, section 1.1) saw the UI pass:
// a depth buffer of the backbuffer's size, D32_FLOAT_S8X24_UINT, cleared late with the depth
// flag only (the scene's own depth is cleared with depth and stencil), then about 138 draws,
// mostly instanced quads, into a 2560x1440 R8G8B8A8_UNORM target. So the pass starts where
// the backbuffer is bound together with that depth, and the image just before its first draw
// is the game's image without its UI.

#include <cstdint>

namespace tsv::hudsplit {

// DXGI_FORMAT_D32_FLOAT_S8X24_UINT and D3D12_CLEAR_FLAG_DEPTH, without the headers.
inline constexpr uint32_t kFormatD32S8 = 20;
inline constexpr uint32_t kClearDepth = 1;

struct Size {
    uint64_t width = 0;
    uint32_t height = 0;
    uint32_t format = 0;
    uint32_t samples = 1;
};

// A clear that starts the UI pass: the depth only, on a single-sample D32S8 of the
// backbuffer's size.
inline bool UiDepthClear(uint32_t flags, const Size& depth, const Size& backbuffer) {
    return flags == kClearDepth && depth.format == kFormatD32S8 && depth.samples == 1 &&
           backbuffer.width != 0 && depth.width == backbuffer.width &&
           depth.height == backbuffer.height;
}

// The binding that starts the UI pass: the first render target is a backbuffer, and the depth
// is the one UiDepthClear found.
inline bool UiPassBind(bool firstTargetIsBackbuffer, uintptr_t depth, uintptr_t uiDepth) {
    return firstTargetIsBackbuffer && uiDepth != 0 && depth == uiDepth;
}

// The copies made before the UI pass: which frame (probe::FrameIndex() when it was recorded)
// and which backbuffer each is of.
inline constexpr int kRing = 4;

struct Entry {
    uint64_t frame = 0;
    uintptr_t backbuffer = 0;
    uint64_t number = 0;  // 0: never written
};

// The copy for the image presented as presentFrame (probe::FrameIndex() at that present) from
// `backbuffer`: the newest copy of that backbuffer recorded before this present (the game
// records a frame while the one before it is presented, so 1 to kRing - 1 frames earlier).
// -1 when there is none: the HUD then falls back to the key.
inline int Pick(const Entry* ring, int count, uintptr_t backbuffer, uint64_t presentFrame) {
    int best = -1;
    for (int i = 0; i < count; ++i) {
        const Entry& e = ring[i];
        if (!e.number || e.backbuffer != backbuffer || e.frame >= presentFrame ||
            presentFrame - e.frame >= static_cast<uint64_t>(kRing)) {
            continue;
        }
        if (best < 0 || e.number > ring[best].number) best = i;
    }
    return best;
}

// One copy a frame and backbuffer: the UI pass may bind its targets more than once.
inline bool AlreadyCopied(const Entry* ring, int count, uintptr_t backbuffer, uint64_t frame) {
    for (int i = 0; i < count; ++i) {
        if (ring[i].number && ring[i].backbuffer == backbuffer && ring[i].frame == frame) {
            return true;
        }
    }
    return false;
}

}  // namespace tsv::hudsplit
