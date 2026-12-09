#pragma once

// Which captured images the headset shows (render/FrameCapture.cpp Acquire), and why a loop
// showed nothing new. The newest image whose copy is done wins; with alternating eyes (a pair
// id on each image) only a whole pair is shown, so both eyes show the same moment. No D3D12
// here: tested on its own (xr_timing_selftest).

#include <cstdint>

namespace tsv::pairpick {

struct SlotInfo {
    uint64_t fence = 0;  // 0 = holds no image; larger = captured later
    bool ready = false;  // its copy finished on the GPU
    uint64_t pair = 0;   // 0 = a mono image (both eyes); else the alternating pair's id
    int eye = 0;         // 0 left, 1 right (pairs only)
};

enum class Why {
    New,          // a new image (or pair) is shown
    NoNewImage,   // nothing newer than the held image was captured
    WaitPartner,  // a newer eye's copy is done, but not its partner's (or it was never made)
    CopyLate,     // a newer image was captured but its copy has not finished on the GPU
    Nothing       // no image to show at all
};

struct Pick {
    int best[2] = {-1, -1};
    Why why = Why::Nothing;
    int newImages = 0;  // distinct images that were not held before (0, 1 or 2)
};

inline Pick Choose(const SlotInfo* slots, int count, const int held[2]) {
    Pick out;
    uint64_t bestValue = 0;
    uint64_t newestReady = 0;
    uint64_t newestAny = 0;
    for (int i = 0; i < count; ++i) {
        const SlotInfo& s = slots[i];
        if (s.fence > newestAny) newestAny = s.fence;
        if (!s.fence || !s.ready) continue;
        if (s.fence > newestReady) newestReady = s.fence;
        if (s.fence <= bestValue) continue;
        if (!s.pair) {
            out.best[0] = out.best[1] = i;
            bestValue = s.fence;
            continue;
        }
        if (s.eye < 0 || s.eye > 1) continue;
        for (int j = 0; j < count; ++j) {
            const SlotInfo& o = slots[j];
            if (o.fence && o.ready && o.pair == s.pair && o.eye != s.eye && o.eye >= 0 &&
                o.eye <= 1) {
                out.best[s.eye] = i;
                out.best[o.eye] = j;
                bestValue = s.fence;
                break;
            }
        }
    }
    if (out.best[0] < 0 || out.best[1] < 0) {
        out.best[0] = out.best[1] = -1;
        out.why = Why::Nothing;
        return out;
    }
    const uint64_t shownNewest = slots[out.best[0]].fence > slots[out.best[1]].fence
                                     ? slots[out.best[0]].fence
                                     : slots[out.best[1]].fence;
    if (out.best[0] == held[0] && out.best[1] == held[1]) {
        out.why = newestReady > shownNewest ? Why::WaitPartner
                  : newestAny > shownNewest ? Why::CopyLate
                                            : Why::NoNewImage;
        return out;
    }
    out.why = Why::New;
    if (out.best[0] == out.best[1]) {
        out.newImages = out.best[0] == held[0] || out.best[0] == held[1] ? 0 : 1;
    } else {
        for (int e = 0; e < 2; ++e) {
            if (out.best[e] != held[0] && out.best[e] != held[1]) ++out.newImages;
        }
    }
    return out;
}

}  // namespace tsv::pairpick
