#pragma once

// The rules of the HUD split (render/HudSplit.h), with no D3D12 calls, so that they can be
// tested on their own (tests/hud_split_selftest.cpp).
//
// The game draws its 3D scene, its post-processing into a colour target of the backbuffer's
// size, then its UI over that, and only then copies that target into the backbuffer it
// presents (a fullscreen draw into another target, then a list of its own that draws into the
// swapchain's buffer). The draw trace of 2026-12-03 (docs/GAME-DEPTH-PLAN.md, section 1.1) saw
// the UI pass: a depth buffer of the backbuffer's size, D32_FLOAT_S8X24_UINT, cleared late
// with the depth flag only (the scene's own depth is cleared with depth and stencil), then
// about 138 draws, mostly instanced quads, into a 2560x1440 R8G8B8A8_UNORM target that is
// NOT the swapchain's buffer (bout 128: 0 binds of the backbuffer with that depth, so no copy,
// and the HUD fell back to the brightness key, which keeps bright clouds).
//
// So the pass starts where a target of the backbuffer's size is bound together with that
// depth; the target's image just before its first draw is the game's image without its UI
// ("before"), and the same target at the end of the pass (a barrier that moves it out of
// its state, or the list's Close) is the image with it ("after"). Both come from the same
// target in the same frame, so their difference is only what the UI drew.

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

// The binding that starts the UI pass: the depth is the one UiDepthClear found, and the first
// render target is a single-sample image of the backbuffer's size (the game's own target, not
// necessarily the swapchain's buffer).
inline bool UiPassBind(const Size& target, const Size& backbuffer, uintptr_t depth,
                       uintptr_t uiDepth) {
    return uiDepth != 0 && depth == uiDepth && backbuffer.width != 0 && target.samples == 1 &&
           target.width == backbuffer.width && target.height == backbuffer.height;
}

// The copies of the UI pass's target: which frame (probe::FrameIndex() when it was recorded),
// which target, and whether the "after" copy has been recorded too.
inline constexpr int kRing = 4;

struct Entry {
    uint64_t frame = 0;
    uintptr_t target = 0;
    uint64_t number = 0;  // 0: never written
    bool done = false;    // the copy from after the UI pass is recorded too
    uint64_t afterFrame = 0;  // probe::FrameIndex() when the "after" copy was recorded
};

// The pair for the image presented as presentFrame (probe::FrameIndex() at that present,
// counted up just before): the newest finished pair recorded before this present (the game
// records a frame while the one before it is presented, so 1 to kRing - 1 frames earlier).
// Any target: the presented backbuffer is not the one the UI drew into. -1 when there is
// none: the HUD then falls back to the key.
inline int Pick(const Entry* ring, int count, uint64_t presentFrame) {
    int best = -1;
    for (int i = 0; i < count; ++i) {
        const Entry& e = ring[i];
        if (!e.number || !e.done || e.frame >= presentFrame ||
            presentFrame - e.frame >= static_cast<uint64_t>(kRing)) {
            continue;
        }
        if (best < 0 || e.number > ring[best].number) best = i;
    }
    return best;
}

// One pair a frame and target: the UI pass may bind its targets more than once.
inline bool AlreadyCopied(const Entry* ring, int count, uintptr_t target, uint64_t frame) {
    for (int i = 0; i < count; ++i) {
        if (ring[i].number && ring[i].target == target && ring[i].frame == frame) {
            return true;
        }
    }
    return false;
}

// The "after" copy finishes ring[at] only if that entry is still the one its "before" copy
// wrote (number): a ring slot reused in between is left alone.
inline bool Finish(Entry* ring, int count, int at, uint64_t number, uint64_t afterFrame = 0) {
    if (at < 0 || at >= count || !number || ring[at].number != number) return false;
    ring[at].done = true;
    ring[at].afterFrame = afterFrame;
    return true;
}

// What the HUD's quads show for one image (bout 131: "We don't need any camera in the HUD").
// With the split on, only ever what the UI pass drew: the pair of that frame, or nothing at
// all when there is no pair (the UI pass drew nothing because the game hides its HUD, or a copy
// was missed). The brightness key, which keeps every bright pixel of the world (the sky), only
// when the split is off (no_hud_split.txt, or turned off by a fault).
enum class HudSource { Key, Split, Nothing };

inline HudSource Choose(bool splitOn, bool havePair) {
    if (!splitOn) return HudSource::Key;
    return havePair ? HudSource::Split : HudSource::Nothing;
}

// The world in the headset's eyes without the UI (bout 131: the subtitles and the cutscene's
// letterbox bars are drawn in the UI pass, and were in the eyes): the "before" image instead of
// the presented one, when the switch is on (no_clean_world.txt turns it off), the view is the
// head's (the floating screen keeps the whole image: menus, the map), there is a pair for this
// image, and it is alike to the presented one (size and format, for the copy).
inline bool CleanWorld(bool on, bool headView, bool havePair, bool alike) {
    return on && headView && havePair && alike;
}

// Whether a copy may be recorded at all: a list and a target, and the split not turned off by
// a fault. Anything missing skips that frame's copy (its pair stays unfinished, the HUD uses
// the key for it); nothing is assumed set up.
inline bool MayCopy(const void* list, const void* target, bool broken) {
    return list != nullptr && target != nullptr && !broken;
}

// The device the copies are made on must be the one the target is on, and for reading them at
// present the one presenting. The game makes two devices and drops the first (bout 130: the
// mod kept the first one's pointer from the device hook and crashed on its first copy), so the
// device is taken from the target each time, never kept from the device hook. 0 is no device.
inline bool SameDevice(uintptr_t have, uintptr_t want) { return have != 0 && have == want; }

// The lists whose UI pass has its "before" copy and waits for its "after" one. The list is
// recorded on one thread at a time but may move between threads (the trace: Reset and the
// clear on one, the UI's draws on another, Close on the first), so this is by list, not by
// thread. Small: one UI pass a frame, a list or two in flight.
inline constexpr int kPending = 8;

struct Pending {
    uintptr_t list = 0;  // 0: free
    uintptr_t target = 0;
    int at = -1;
    uint64_t number = 0;
};

// Adds (or replaces) the list's wait. False when the table is full (the pair stays unfinished,
// so Pick never gives it).
inline bool Wait(Pending* table, int count, const Pending& p) {
    int free = -1;
    for (int i = 0; i < count; ++i) {
        if (table[i].list == p.list) {
            table[i] = p;
            return true;
        }
        if (free < 0 && table[i].list == 0) free = i;
    }
    if (free < 0) return false;
    table[free] = p;
    return true;
}

// Takes the list's wait out of the table: with target != 0, only if it waits for that target
// (a barrier on another resource does not end the pass). False when there is none.
inline bool Take(Pending* table, int count, uintptr_t list, uintptr_t target, Pending* out) {
    for (int i = 0; i < count; ++i) {
        if (table[i].list == list && list != 0 && (target == 0 || table[i].target == target)) {
            if (out) *out = table[i];
            table[i] = Pending{};
            return true;
        }
    }
    return false;
}

}  // namespace tsv::hudsplit
