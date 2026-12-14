#pragma once

// fix/ui-window-handoff: what the capture (render/FrameCapture.cpp Submit) does when the recording
// of one of its slots fails. Pure logic, no game or Windows code (tests/capture_recovery_selftest).
//
// The bug (2026-12-14 14:57, ui_window.txt's first headset run): the third image's recording
// failed (the first image with the UI capture's copy for it), its slot was given up with no image
// (fenceValue 0), and the slot pick takes the slot with the lowest fence value first, so every
// later image picked that same slot again; its allocator could no longer be reset (the failed
// list was never closed), so every image after it failed too: "captured=0 skipped=86" each second
// for the whole session. No image from the head ever reached the headset, so the seamless boot
// never saw "the projection" (no settle, no fade in: the black stayed), and the VR menus, which
// wait for that view, never came.
//
// The rules:
// - a slot whose recording failed after its list was opened gets a new allocator and a new list
//   (they never ran on the GPU: safe to let go), so one failure is one lost image, never a wedge;
// - with the UI capture (ui_window.txt) on when the recording failed, the capture stands down for
//   the session: the window hides and the eyes and the floating screen get today's images;
// - the first few failures are logged one by one (the step and its HRESULT), then a count every
//   10 s while they go on.

#include <cstdint>

namespace tsv::capture::recovery {

// Where a slot's recording stopped.
enum class Step : int {
    None = 0,        // it did not fail
    Prepare,         // the slot's texture, allocator or list could not be made
    AllocatorReset,  // the allocator's Reset failed
    ListReset,       // the list's Reset failed
    Close,           // the list's Close failed (a call in the recording was refused)
};

inline const char* StepName(Step s) {
    switch (s) {
        case Step::None: return "none";
        case Step::Prepare: return "making the slot";
        case Step::AllocatorReset: return "the allocator's reset";
        case Step::ListReset: return "the list's reset";
        case Step::Close: return "the list's close";
    }
    return "?";
}

// The slot's allocator and list are made again after this failure. Prepare made nothing to keep;
// every other step leaves the list open or in error, and an allocator under an open list can never
// be reset again (the wedge).
inline bool RemakeList(Step s) { return s == Step::AllocatorReset || s == Step::ListReset || s == Step::Close; }

// The UI capture (ui_window.txt) stands down after a failure while it was working: when in doubt,
// today's path. A failure with the capture already off changes nothing there.
inline bool StandDownUiCapture(Step s, bool uiCaptureWorking) { return s != Step::None && uiCaptureWorking; }

// The first failures are logged one by one; the rest are counted for the 10 s line.
inline constexpr uint32_t kLoggedOneByOne = 5;
inline constexpr uint64_t kCountLogMs = 10000;

struct Failures {
    uint32_t total = 0;    // failures since the start
    uint32_t pending = 0;  // failures not in a line yet (after the first kLoggedOneByOne)
    uint64_t lastLineMs = 0;

    // A failure: true when this one gets its own line.
    bool Note() {
        ++total;
        if (total <= kLoggedOneByOne) return true;
        ++pending;
        return false;
    }
    // Each image: true when the 10 s count line is due (it then has `pending` failures in it,
    // which the caller reads before Taken()).
    bool CountDue(uint64_t nowMs) const { return pending > 0 && nowMs - lastLineMs >= kCountLogMs; }
    void Taken(uint64_t nowMs) {
        pending = 0;
        lastLineMs = nowMs;
    }
};

// The slot picked for an image (FrameCapture.cpp Submit): never one that is held by the headset,
// being recorded, or holds one of the three newest images; of the rest the oldest (an empty slot
// first). `ready` = its fence value is reached.
struct SlotView {
    bool held = false;
    bool recording = false;
    uint64_t fenceValue = 0;  // 0: no image
    bool ready = true;        // fenceValue <= the fence's completed value
};

inline int PickSlot(const SlotView* slots, int count, uint64_t lastValue) {
    int pick = -1;
    for (int i = 0; i < count; ++i) {
        const SlotView& s = slots[i];
        if (s.held || s.recording || !s.ready || (s.fenceValue && s.fenceValue + 3 > lastValue)) continue;
        if (pick < 0 || s.fenceValue < slots[pick].fenceValue) pick = i;
    }
    return pick;
}

}  // namespace tsv::capture::recovery
