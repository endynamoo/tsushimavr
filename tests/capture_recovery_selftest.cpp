// Offline checks for fix/ui-window-handoff (src/render/CaptureRecovery.h, xr/UiWindow.h ChooseMode,
// game/SeamlessBoot.h): one failed recording of a capture slot must cost one image, never the
// session (2026-12-14 14:57: "captured=0" from the third image on, so no projection, no seamless
// hand-off, no VR menus), the UI capture stands down when it was on, and the window then hides.
//
//   build/bin/capture_recovery_selftest.exe

#include <cstdio>
#include <cstring>

#include "game/SeamlessBoot.h"
#include "render/CaptureRecovery.h"
#include "xr/UiWindow.h"

namespace rec = tsv::capture::recovery;
namespace uw = tsv::uiwindow;
namespace uitex = tsv::uitex;
namespace sb = tsv::seamless;

namespace {

int g_checks = 0;
int g_failures = 0;

void Check(const char* name, bool ok) {
    ++g_checks;
    if (!ok) {
        ++g_failures;
        std::printf("FAIL %s\n", name);
    }
}

// A model of FrameCapture.cpp Submit's slots: the GPU finishes each copy before the next image
// (every fence reached), a list left open by a failed Close makes its allocator's Reset fail, and
// `failAt` is the image whose recording fails at its Close (the 14:57 run: the third image, the
// first with the UI capture's copy for it).
struct ModelSlot {
    uint64_t fenceValue = 0;
    bool listOpen = false;  // a Close failed: the list is still open (or in error)
};

struct Run {
    int captured = 0;
    int failed = 0;
    int distinctFailedSlots = 0;
};

Run Simulate(int images, int failAt, bool remake, bool failEveryMenuImage = false) {
    constexpr int kSlots = 8;
    ModelSlot slots[kSlots];
    uint64_t lastValue = 0;
    Run run;
    bool slotFailed[kSlots] = {};
    for (int image = 1; image <= images; ++image) {
        rec::SlotView views[kSlots];
        for (int i = 0; i < kSlots; ++i) {
            views[i].fenceValue = slots[i].fenceValue;
            views[i].ready = true;  // the GPU kept up
        }
        const int pick = rec::PickSlot(views, kSlots, lastValue);
        if (pick < 0) continue;
        ModelSlot& slot = slots[pick];
        slot.fenceValue = 0;  // its old image is given up
        rec::Step step = rec::Step::None;
        if (slot.listOpen) {
            step = rec::Step::AllocatorReset;  // an allocator under an open list cannot be reset
        } else if (image == failAt || (failEveryMenuImage && image >= failAt)) {
            step = rec::Step::Close;
            slot.listOpen = true;
        }
        if (step != rec::Step::None) {
            ++run.failed;
            if (!slotFailed[pick]) {
                slotFailed[pick] = true;
                ++run.distinctFailedSlots;
            }
            if (remake && rec::RemakeList(step)) slot.listOpen = false;  // a new allocator and list
            continue;
        }
        slot.fenceValue = ++lastValue;
        ++run.captured;
    }
    return run;
}

void TestTheWedge() {
    // Before the fix: one failure at the third image, and nothing is captured after it.
    const Run before = Simulate(1000, 3, false);
    Check("wedge: without the remake only the first two images are captured", before.captured == 2);
    Check("wedge: without the remake every later image fails", before.failed == 998);
    Check("wedge: and always in the same slot (the lowest fence value first)", before.distinctFailedSlots == 1);

    // After: the failure costs that one image.
    const Run after = Simulate(1000, 3, true);
    Check("fix: one failure costs one image", after.captured == 999 && after.failed == 1);

    // Even a failure on every image from the third on never wedges a slot for the images after it
    // stop failing (here they never stop: each costs its own image, and the slot is reused).
    const Run every = Simulate(20, 3, true, true);
    Check("fix: repeated failures are each one image", every.captured == 2 && every.failed == 18);
}

void TestRules() {
    Check("rules: nothing to remake when nothing failed", !rec::RemakeList(rec::Step::None));
    Check("rules: nothing made to remake when making the slot failed", !rec::RemakeList(rec::Step::Prepare));
    Check("rules: the allocator's reset failing remakes", rec::RemakeList(rec::Step::AllocatorReset));
    Check("rules: the list's reset failing remakes", rec::RemakeList(rec::Step::ListReset));
    Check("rules: the list's close failing remakes", rec::RemakeList(rec::Step::Close));
    Check("rules: the UI capture stands down on a failure while on",
          rec::StandDownUiCapture(rec::Step::Close, true) && rec::StandDownUiCapture(rec::Step::Prepare, true));
    Check("rules: nothing to stand down with the capture off", !rec::StandDownUiCapture(rec::Step::Close, false));
    Check("rules: no stand-down without a failure", !rec::StandDownUiCapture(rec::Step::None, true));
    for (rec::Step s : {rec::Step::None, rec::Step::Prepare, rec::Step::AllocatorReset, rec::Step::ListReset,
                        rec::Step::Close}) {
        Check("rules: every step has a name", std::strcmp(rec::StepName(s), "?") != 0);
    }
}

void TestPick() {
    rec::SlotView v[4];
    Check("pick: an empty slot first", rec::PickSlot(v, 4, 0) == 0);
    v[0].fenceValue = 1;
    v[1].fenceValue = 2;
    v[2].fenceValue = 3;
    v[3].fenceValue = 4;
    Check("pick: the three newest images are kept", rec::PickSlot(v, 4, 4) == 0);
    v[0].held = true;
    Check("pick: a held slot is skipped (then the three newest are kept: none)", rec::PickSlot(v, 4, 4) == -1);
    v[0].held = false;
    v[0].ready = false;
    Check("pick: a slot the GPU has not finished is skipped", rec::PickSlot(v, 4, 4) == -1);
    v[0].ready = true;
    v[0].recording = true;
    Check("pick: a slot being recorded is skipped", rec::PickSlot(v, 4, 4) == -1);
}

void TestLog() {
    rec::Failures f;
    for (uint32_t i = 0; i < rec::kLoggedOneByOne; ++i) Check("log: the first failures get a line each", f.Note());
    Check("log: then they are counted", !f.Note() && f.pending == 1 && f.total == rec::kLoggedOneByOne + 1);
    Check("log: the count line is due at once the first time", f.CountDue(20000));
    f.Taken(20000);
    Check("log: then not before 10 s", !f.Note() && !f.CountDue(25000) && f.CountDue(30000));
    f.Taken(30000);
    Check("log: no line without failures", !f.CountDue(90000));
}

// The window after the capture stands down: no image from the capture, so it hides (and today's
// HUD quads and images run), in play and out of it; under the mod's black it hides anyway.
void TestWindowHides() {
    uw::Settings s;  // the defaults (menus=window, hud 1)
    const char* why = nullptr;
    uw::Inputs in;
    in.enabled = true;
    in.play = true;
    in.meta.valid = false;  // uiwindow::Acquire refuses once the capture stood down
    Check("window: in play with no capture: hidden", uw::ChooseMode(s, in, &why) == uw::Mode::Hidden);
    Check("window: the HUD quads come back", !uw::ReplacesHudQuads(uw::ChooseMode(s, in, &why)));
    in.play = false;
    Check("window: out of play with no capture: hidden", uw::ChooseMode(s, in, &why) == uw::Mode::Hidden);
    in.meta.valid = true;
    in.meta.kind = uitex::Kind::Menu;
    in.cover = true;
    Check("window: under the mod's black: hidden", uw::ChooseMode(s, in, &why) == uw::Mode::Hidden);
}

// The seamless boot hands off only with "the projection" (an image from the head in the headset):
// with no captured image it never settles and only its cap lifts the black. That is what the dead
// capture did at 14:57; with images again it settles at the first player image.
void TestSeamlessNeedsTheProjection() {
    int bad = 0;
    const sb::Settings settings = sb::Parse("", true, &bad);  // the defaults: start image
    for (int projectionFrom : {-1, 0}) {
        sb::Machine m;
        m.Start(settings, true, 0);
        uint64_t now = 100;
        m.NoteTitleRow(now, true);
        m.Tick(now, false, 1.0f, 0, false, true);  // Continue -> title
        m.NoteLoad(now, true);
        m.Tick(now, false, 1.0f, 0, false, true);  // -> loading
        Check("seamless: loading", m.stage() == sb::Stage::Loading);
        bool settled = false;
        for (int i = 0; i < 2000 && !settled; ++i) {
            now += 11;
            m.NoteWorld(now < 6000 ? 0 : 2);
            if (now >= 6100) m.NoteImage(now, true, false);
            const bool projection = projectionFrom >= 0 && now >= 6100;
            m.Tick(now, projection, now < 6700 ? 1.0f : 0.0f, 0, false, true);
            settled = m.stage() == sb::Stage::Settle || m.stage() == sb::Stage::FadeIn ||
                      m.stage() == sb::Stage::Done;
        }
        if (projectionFrom < 0) {
            Check("seamless: no projection (the dead capture): no settle in 22 s", !settled);
        } else {
            Check("seamless: with the projection: settles at the first player image", settled);
        }
    }
}

}  // namespace

int main() {
    TestTheWedge();
    TestRules();
    TestPick();
    TestLog();
    TestWindowHides();
    TestSeamlessNeedsTheProjection();
    std::printf("capture_recovery_selftest: %d checks, %d failures\n", g_checks, g_failures);
    return g_failures ? 1 : 0;
}
