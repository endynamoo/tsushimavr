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
    // A pass that bound the UI target but drew nothing (EmptyPassPair): before and after are
    // the same image, the world without the UI.
    bool empty = false;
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

// One pair a frame and target: the UI pass may bind its targets more than once. An empty pair
// (EmptyPassPair) does not count: a pass that draws later in the same frame gets its own pair,
// which is newer, so Pick takes it.
inline bool AlreadyCopied(const Entry* ring, int count, uintptr_t target, uint64_t frame) {
    for (int i = 0; i < count; ++i) {
        if (ring[i].number && !ring[i].empty && ring[i].target == target &&
            ring[i].frame == frame) {
            return true;
        }
    }
    return false;
}

// The owner, 2026-12-04 (bouts 152 and 153): "it almost ping-pongs in your vision and brightens
// everything up". The eyes get the world without the UI only from an image with a pair; a UI
// pass that bound its target and drew nothing (the HUD faded out, between the area banner's
// draws) made no copy, so that image had no pair and the eyes got the presented image, with
// the UI and after the game's last full-screen pass. As the HUD fades in and out, images with
// and without a pair alternate, and with alternate-eye rendering each eye's image flips between
// the two: a flicker in the eyes. Bout 153's log: "61 of 115 images had the pair" in the
// seconds the owner marked. So a UI pass that ends (its list's Close, or a barrier on its
// target) without a draw gives a pair too, its before and after both the target at that end:
// the eyes get the world without the UI every image, and the HUD's quads nothing. Only when no
// pair of that frame and target was made at all.
inline bool EmptyPassPair(const Entry* ring, int count, uintptr_t target, uint64_t frame) {
    if (!target) return false;
    for (int i = 0; i < count; ++i) {
        if (ring[i].number && ring[i].target == target && ring[i].frame == frame) return false;
    }
    return true;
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

// The once-a-second line (HudSplit.cpp LogSecond). The UI audit (2026-12-10, docs/UI-AUDIT.md):
// two lines a second for the whole session ("hud split: in the last second ..." and "hud split:
// pairing: ..."), mostly saying all is well, drowned the log. Now a second whose images all had
// the pair is written at most every kQuietLogMs (with its pairing line); a second with an image
// short of the pair, or the split off, is written at once, as before.
inline constexpr uint64_t kQuietLogMs = 10000;

inline bool LogSecondNow(uint64_t sinceLoggedMs, bool allPaired) {
    return !allPaired || sinceLoggedMs >= kQuietLogMs;
}

// ---------------------------------------------------------------- hud_trace.txt
//
// The owner, 2026-12-04: "When we cross areas, there's a HUD layer that makes this opaque." The
// once-a-second line cannot say what the game drew for the area banner, so hud_trace.txt (read
// at start) keeps the passes of the last seconds, and L3 writes them to hud_trace_<n>.log: from
// kTraceBeforeMs before the press to kTraceAfterMs after it (the owner presses when he sees it).
inline constexpr uint64_t kTraceBeforeMs = 3000;
inline constexpr uint64_t kTraceAfterMs = 5000;
inline constexpr uint64_t kTraceGapMs = 6000;  // one trace at a time

// A press starts a trace unless one is still being taken.
inline bool MayTrigger(uint64_t nowMs, uint64_t lastMs) {
    return lastMs == 0 || nowMs - lastMs >= kTraceGapMs;
}

// The UI audit (2026-12-10): hud_trace.txt stayed in the game folder through normal play, and L3
// (a game button too) wrote 211 traces of about 20 MB each: 4.5 GB on a nearly full drive. A
// session writes at most kMostTraces; later presses are only logged once.
inline constexpr int kMostTraces = 5;

inline bool UnderTraceCap(int written) { return written < kMostTraces; }

// Whether an event at `atMs` goes in the trace of a press at `pressMs`.
inline bool InTraceWindow(uint64_t atMs, uint64_t pressMs) {
    return atMs + kTraceBeforeMs >= pressMs && atMs <= pressMs + kTraceAfterMs;
}

// A bind whose draws the trace keeps: the UI pass's (its depth, or its target with any depth),
// or a target of the backbuffer's size with no depth (a full-screen pass: the post-processing,
// or a layer drawn outside the UI pass). The scene's own passes (their depth) only as binds:
// their thousands of draws would fill the trace.
inline bool TraceDraws(bool uiDepth, bool uiTarget, bool backbufferSized, bool hasDepth) {
    return uiDepth || uiTarget || (backbufferSized && !hasDepth);
}

// A viewport over the whole target (to a pixel).
inline bool ViewportCovers(float x, float y, float w, float h, uint64_t width, uint32_t height) {
    return width != 0 && height != 0 && x <= 0.5f && y <= 0.5f &&
           x + w >= static_cast<float>(width) - 0.5f && y + h >= static_cast<float>(height) - 0.5f;
}

// The full-screen triangle (three vertices, one instance, not indexed) over the whole target.
inline bool FullscreenDraw(bool indexed, uint32_t count, uint32_t instances, bool covers) {
    return covers && !indexed && count == 3 && instances == 1;
}

// ---------------------------------------------------------------- screen effects in the UI pass
//
// The owner, 2026-12-15 (headset): "VR HUD still draws corner blood and twigs from trees." The
// game draws full-screen layers in its UI pass with the UI depth: one full-screen triangle (three
// vertices, one instance, not indexed), straight-alpha over (SRC_ALPHA, INV_SRC_ALPHA), the
// low-health vignette among them. The traces of 2026-12-10 (212 files,
// D:/TsushimaVR-recordings/hud_traces-2026-12-10) show two places for it:
// - on a list of its own, a frame's second list that binds the UI target with the UI depth and
//   draws only that triangle (hud_trace_14307500.log frames 23430 to 23441: the clearing list
//   binds and clears, the second list draws the triangle, then the clearing list draws the HUD);
// - last on the HUD's own list, after its quads and text (hud_trace_14307500.log 23666 to 23671,
//   hud_trace_10752671.log 2190 to 2193).
// The pair was started by the first draw after a UI bind on any list. In the first case that was
// the triangle on its own list: before and after held only it, so the HUD's quads showed the full-
// screen layer (the corner blood, and whatever picture it carries) and none of the HUD; in the
// second, the "after" copy at the list's Close had the layer over the HUD.
// Now such a draw never starts the pair (it waits for the HUD's first draw), and on a list whose
// pair is open it ends the pair (the "after" copy is made just before it). Nothing the game draws
// is changed: the layer stays in the game's image (and the eyes); it is only kept out of the HUD.
// No UI widget is drawn so (the text runs are lists of 6 vertices a glyph, the quads indexed).
// The viewport is known only with the trace's hooks (hud_trace.txt): unknown counts as covering.
inline bool ScreenEffectDraw(bool indexed, bool indirect, uint32_t count, uint32_t instances,
                             int viewportCovers /* -1 unknown, 0 no, 1 yes */) {
    return !indexed && !indirect && count == 3 && instances == 1 && viewportCovers != 0;
}

// What a draw on a list in the UI pass does to the pair.
enum class UiDrawStep {
    Draw,        // as before: the "before" copy first if the list waits for one, then the draw
    SkipBefore,  // a screen effect before the HUD's first draw: no copy yet, the wait goes on
    EndPair,     // a screen effect after the pair's "before" copy: the "after" copy, then the draw
};
// beforeWaiting: the list bound the UI target with the UI depth and has not copied "before" yet;
// pairOpen: the list's pair has its "before" copy and waits for its "after" one.
inline UiDrawStep AtUiDraw(bool effect, bool beforeWaiting, bool pairOpen) {
    if (!effect) return UiDrawStep::Draw;
    if (beforeWaiting) return UiDrawStep::SkipBefore;
    if (pairOpen) return UiDrawStep::EndPair;
    return UiDrawStep::Draw;
}

// The first render target's blend, packed for the trace: D3D12_RENDER_TARGET_BLEND_DESC's
// numbers (blend on, source, destination, operation, alpha's three, write mask).
struct Blend {
    bool on = false;
    uint32_t src = 0, dst = 0, op = 0, srcAlpha = 0, dstAlpha = 0, opAlpha = 0, mask = 0;
};

inline uint32_t PackBlend(const Blend& b) {
    return (b.on ? 1u : 0u) | (b.src & 31u) << 1 | (b.dst & 31u) << 6 | (b.op & 7u) << 11 |
           (b.srcAlpha & 31u) << 14 | (b.dstAlpha & 31u) << 19 | (b.opAlpha & 7u) << 24 |
           (b.mask & 15u) << 27 | 1u << 31;  // the top bit: known
}

inline bool UnpackBlend(uint32_t v, Blend* out) {
    if (!(v >> 31) || !out) return false;
    out->on = (v & 1u) != 0;
    out->src = v >> 1 & 31u;
    out->dst = v >> 6 & 31u;
    out->op = v >> 11 & 7u;
    out->srcAlpha = v >> 14 & 31u;
    out->dstAlpha = v >> 19 & 31u;
    out->opAlpha = v >> 24 & 7u;
    out->mask = v >> 27 & 15u;
    return true;
}

}  // namespace tsv::hudsplit
