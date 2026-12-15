// Offline checks for the HUD split's rules (src/render/HudSplitRules.h): which clear and which
// binding start the game's UI pass (against one frame of the draw trace of 2026-12-03), which
// pair of copies (before and after the UI pass) belongs to an image, and the lists that wait
// for their "after" copy.
//
//   build\bin\hud_split_selftest.exe

#include <cstdio>

#include "render/HudSplitRules.h"

using namespace tsv::hudsplit;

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

void TestClear() {
    const Size backbuffer{2560, 1440, 28, 1};  // R8G8B8A8_UNORM
    // The trace of 2026-12-03: the late D32S8, cleared depth only.
    Check("clear: the UI pass's depth", UiDepthClear(1, Size{2560, 1440, kFormatD32S8, 1},
                                                     backbuffer));
    // The scene's own depth is cleared with depth and stencil.
    Check("clear: not the scene's (depth and stencil)",
          !UiDepthClear(3, Size{2560, 1440, kFormatD32S8, 1}, backbuffer));
    Check("clear: not the sun's shadows (3072, D32_FLOAT)",
          !UiDepthClear(1, Size{3072, 3072, 40, 1}, backbuffer));
    Check("clear: not the half-size pass", !UiDepthClear(1, Size{1280, 720, 40, 1}, backbuffer));
    Check("clear: not another size of D32S8",
          !UiDepthClear(1, Size{1920, 1080, kFormatD32S8, 1}, backbuffer));
    Check("clear: not multisampled", !UiDepthClear(1, Size{2560, 1440, kFormatD32S8, 4}, backbuffer));
    Check("clear: nothing before a backbuffer is known",
          !UiDepthClear(1, Size{2560, 1440, kFormatD32S8, 1}, Size{}));
    Check("clear: another window size follows the backbuffer",
          UiDepthClear(1, Size{3840, 2160, kFormatD32S8, 1}, Size{3840, 2160, 28, 1}));
}

void TestBind() {
    const Size backbuffer{2560, 1440, 28, 1};
    const Size image{2560, 1440, 28, 1};  // the game's own target, R8G8B8A8_UNORM
    const uintptr_t ui = 0x1000;
    Check("bind: a target of the backbuffer's size with the UI depth",
          UiPassBind(image, backbuffer, ui, ui));
    Check("bind: not without a depth (post-processing, the final blit)",
          !UiPassBind(image, backbuffer, 0, ui));
    Check("bind: not with another depth", !UiPassBind(image, backbuffer, 0x2000, ui));
    Check("bind: nothing before the clear was seen", !UiPassBind(image, backbuffer, 0, 0));
    Check("bind: nothing before a backbuffer is known", !UiPassBind(image, Size{}, ui, ui));
    Check("bind: not a target of another size",
          !UiPassBind(Size{1280, 720, 28, 1}, backbuffer, ui, ui));
    Check("bind: not multisampled", !UiPassBind(Size{2560, 1440, 28, 4}, backbuffer, ui, ui));
    Check("bind: another format of that size is still the UI's target (HDR)",
          UiPassBind(Size{2560, 1440, 10, 1}, backbuffer, ui, ui));
}

// The binds of one frame of the draw trace of 2026-12-03 (frame 1, its lines 1758 to 3456),
// in order: the target and the depth of each OMSetRenderTargets that matters. Bout 128's rule
// (a swapchain buffer with the UI depth) found none of them; the UI pass is the game's own
// 2560x1440 target (0x...A870) with the late D32S8 (0x...AB30), and a swapchain buffer
// (0x...B370) is bound only at the end, with no depth.
void TestTraceFrame() {
    const Size backbuffer{2560, 1440, 28, 1};
    const uintptr_t uiDepth = 0x15BBD97AB30, sceneDepth = 0x15B8E623E10,
                    lateDepth = 0x15A2ADE4080;
    struct Bind {
        const char* what;
        Size size;
        uintptr_t depth;
        bool ui;
    };
    const Size rgba{2560, 1440, 28, 1};
    const Size half{2560, 1440, 10, 1};
    const Bind binds[] = {
        {"post-processing into the image", rgba, lateDepth, false},
        {"the scene (R16G16B16A16)", half, sceneDepth, false},
        {"another R8G8B8A8 target with the scene's depth", rgba, sceneDepth, false},
        {"the image with the late depth", rgba, lateDepth, false},
        {"the UI pass: bound, its depth cleared", rgba, uiDepth, true},
        {"the UI pass bound again on another list", rgba, uiDepth, true},
        {"the UI pass on the thread that draws the UI", rgba, uiDepth, true},
        {"the image drawn into the output target", rgba, 0, false},
        {"the output drawn into the swapchain's buffer", rgba, 0, false},
    };
    int found = 0;
    for (const Bind& b : binds) {
        const bool ui = UiPassBind(b.size, backbuffer, b.depth, uiDepth);
        found += ui ? 1 : 0;
        Check(b.what, ui == b.ui);
    }
    Check("trace: the UI pass's three binds are found", found == 3);
}

void TestPick() {
    Entry ring[kRing];
    const uintptr_t a = 0xA0, b = 0xB0;
    Check("pick: none in an empty ring", Pick(ring, kRing, 10) == -1);
    // The game records frame 9 (FrameIndex 9) into its target, then presents it as present 10.
    ring[0] = Entry{9, a, 1, true};
    ring[1] = Entry{10, a, 2, true};
    ring[2] = Entry{11, a, 3, false};  // its "after" copy not recorded yet
    Check("pick: the pair of the frame presented", Pick(ring, kRing, 10) == 0);
    Check("pick: the newest finished pair before the present", Pick(ring, kRing, 11) == 1);
    Check("pick: not an unfinished pair", Pick(ring, kRing, 12) == 1);
    Check("pick: not one recorded after this present", Pick(ring, kRing, 9) == -1);
    Check("pick: too old is none (the HUD uses the key)", Pick(ring, kRing, 10 + kRing) == -1);
    // Any target: the presented backbuffer is not the one the UI drew into.
    ring[3] = Entry{12, b, 4, true};
    Check("pick: any target, the newest", Pick(ring, kRing, 13) == 3);

    Check("copied: once a frame and target", AlreadyCopied(ring, kRing, b, 12));
    Check("copied: another frame is not", !AlreadyCopied(ring, kRing, b, 13));
    Check("copied: another target is not", !AlreadyCopied(ring, kRing, a, 12));
    Entry empty[kRing];
    Check("copied: an empty ring has none", !AlreadyCopied(empty, kRing, 0, 0));

    // Finish: only the entry its "before" copy wrote.
    Check("finish: the entry written", Finish(ring, kRing, 2, 3) && ring[2].done);
    Check("finish: then it is picked", Pick(ring, kRing, 12) == 2);
    ring[1] = Entry{14, a, 5, false};  // slot 1 reused by a later frame
    Check("finish: not a slot reused since", !Finish(ring, kRing, 1, 2) && !ring[1].done);
    Check("finish: not outside the ring", !Finish(ring, kRing, kRing, 5));
    Check("finish: not a never-written number", !Finish(ring, kRing, 0, 0));
}

void TestPending() {
    Pending table[kPending];
    const uintptr_t list = 0x10, other = 0x20, target = 0xA0;
    Pending out;
    Check("pending: nothing to take at first", !Take(table, kPending, list, 0, &out));
    Check("pending: a list waits", Wait(table, kPending, Pending{list, target, 2, 7}));
    // A barrier on another resource of that list does not end the pass.
    Check("pending: not taken by another resource", !Take(table, kPending, list, 0xB0, &out));
    Check("pending: not taken by another list", !Take(table, kPending, other, target, &out));
    // The barrier on its target (or its Close, target 0) does, once.
    Check("pending: taken by its target",
          Take(table, kPending, list, target, &out) && out.at == 2 && out.number == 7);
    Check("pending: only once", !Take(table, kPending, list, 0, &out));
    Check("pending: taken at Close", Wait(table, kPending, Pending{list, target, 3, 8}) &&
                                         Take(table, kPending, list, 0, &out) && out.number == 8);
    // A list that waits again replaces its wait (one pass a list).
    Wait(table, kPending, Pending{list, target, 0, 9});
    Wait(table, kPending, Pending{list, target, 1, 10});
    Check("pending: the newer wait", Take(table, kPending, list, 0, &out) && out.number == 10 &&
                                         !Take(table, kPending, list, 0, &out));
    // Full: that pass stays unfinished, so Pick never gives it.
    for (int i = 0; i < kPending; ++i) {
        Wait(table, kPending, Pending{static_cast<uintptr_t>(0x100 + i), target, 0, 1});
    }
    Check("pending: full refuses", !Wait(table, kPending, Pending{0x999, target, 0, 1}));
    Check("pending: the null list is never taken", !Take(table, kPending, 0, 0, &out));
}

// Bout 130: the first copy crashed on the game's first, dropped device. Nothing may be
// assumed set up: a missing list or target, a fault earlier, or another device skips it.
void TestNothingAssumed() {
    int list = 0, target = 0;
    Check("may copy: a list and a target", MayCopy(&list, &target, false));
    Check("may copy: not without a list", !MayCopy(nullptr, &target, false));
    Check("may copy: not without a target", !MayCopy(&list, nullptr, false));
    Check("may copy: not after a fault turned the split off", !MayCopy(&list, &target, true));
    const uintptr_t first = 0x21C7CD06560, second = 0x21C7CC37360;  // bout 130's two devices
    Check("device: the target's own", SameDevice(second, second));
    Check("device: not the first, dropped one", !SameDevice(first, second));
    Check("device: none known yet is not the same", !SameDevice(0, second));
    Check("device: no device is never the same", !SameDevice(0, 0));
    // With nothing copied yet, no pair: the HUD uses the key, nothing is read.
    Entry ring[kRing];
    Check("nothing yet: no pair", Pick(ring, kRing, 2) == -1);
    Check("nothing yet: nothing to finish", !Finish(ring, kRing, 0, 1));
    Pending table[kPending];
    Pending out;
    Check("nothing yet: no wait to take at Close", !Take(table, kPending, 0x10, 0, &out));
}

// Bout 131: while the game drew no HUD (its UI pass bound, no draw, so no copy) the HUD fell
// back to the brightness key and showed the bright world (the sky) in its quads. With the
// split on, no pair now means nothing; the key only with the split off.
void TestNoWorld() {
    Check("source: the pair when there is one", Choose(true, true) == HudSource::Split);
    Check("source: nothing without a pair (never the world)",
          Choose(true, false) == HudSource::Nothing);
    Check("source: the key only with the split off", Choose(false, false) == HudSource::Key);
    Check("source: the key with the split off, whatever is left", Choose(false, true) ==
                                                                      HudSource::Key);
    // Bout 131's log: one bind of the UI target a frame and no draw, so no copy: no pair.
    Entry ring[kRing];
    Check("no UI drawn: no pair, so nothing", Choose(true, Pick(ring, kRing, 5) >= 0) ==
                                                  HudSource::Nothing);
    // The pairing: both copies of one entry; the after copy's frame is kept for the log.
    ring[0] = Entry{9, 0xA0, 1, false};
    Check("pairing: finish keeps the after copy's frame",
          Finish(ring, kRing, 0, 1, 9) && ring[0].afterFrame == 9 && ring[0].frame == 9);
    Check("pairing: then the pair is given", Choose(true, Pick(ring, kRing, 10) >= 0) ==
                                                 HudSource::Split);
}

// Bout 131 (subtitles on): the subtitles and the cutscene's letterbox bars are drawn in the UI
// pass, and were in the eyes. The eyes get the image from before the UI pass when they can.
void TestCleanWorld() {
    Check("world: without the UI in the head's view with a pair", CleanWorld(true, true, true,
                                                                             true));
    Check("world: not with world_with_ui.txt", !CleanWorld(false, true, true, true));
    Check("world: not on the floating screen (menus, the map need the UI)",
          !CleanWorld(true, false, true, true));
    Check("world: not without a pair (then the UI drew nothing anyway)",
          !CleanWorld(true, true, false, true));
    Check("world: not when the images differ in size or format", !CleanWorld(true, true, true,
                                                                             false));
}

// A UI pass that bound its target and drew nothing (bout 153: the eyes flipped between the
// world without the UI and the presented image as the HUD faded): it gets a pair too, unless
// its frame has one; and a pass that draws later in the same frame still gets its own.
void TestEmptyPass() {
    Entry ring[kRing] = {};
    const uintptr_t ui = 0xA0;
    Check("empty: a pass with no pair gets one", EmptyPassPair(ring, kRing, ui, 20));
    Check("empty: no target, none", !EmptyPassPair(ring, kRing, 0, 20));
    ring[0] = Entry{20, ui, 1, true, 20};  // a real pair of frame 20
    Check("empty: not when the frame has a pair", !EmptyPassPair(ring, kRing, ui, 20));
    Check("empty: the next frame still", EmptyPassPair(ring, kRing, ui, 21));
    Entry empty{21, ui, 2, true, 21};
    empty.empty = true;
    ring[1] = empty;
    Check("empty: one empty pair a frame", !EmptyPassPair(ring, kRing, ui, 21));
    Check("empty: a later draw of that frame is copied anyway", !AlreadyCopied(ring, kRing, ui, 21));
    Check("empty: a real pair still blocks a second copy", AlreadyCopied(ring, kRing, ui, 20));
    Check("empty: the empty pair is shown when it is the newest", Pick(ring, kRing, 22) == 1);
    ring[2] = Entry{21, ui, 3, true, 21};  // the real pair of the same frame, made after it
    Check("empty: the real pair of the frame wins over the empty one", Pick(ring, kRing, 22) == 2);
    // The pair's choice for the HUD and the eyes: an empty pair is a pair.
    Check("empty: the HUD shows the split (nothing changed: clear)",
          Choose(true, true) == HudSource::Split);
    Check("empty: the eyes get the world", CleanWorld(true, true, true, true));
}

// hud_trace.txt: the window around L3, one trace at a time, which binds' draws it keeps, and
// what is called full-screen.
void TestTrace() {
    Check("trace: the first press", MayTrigger(100000, 0));
    Check("trace: not while one is taken", !MayTrigger(100000 + kTraceGapMs - 1, 100000));
    Check("trace: again after the gap", MayTrigger(100000 + kTraceGapMs, 100000));
    const uint64_t press = 50000;
    Check("trace: 3 s before", InTraceWindow(press - kTraceBeforeMs, press));
    Check("trace: not earlier", !InTraceWindow(press - kTraceBeforeMs - 1, press));
    Check("trace: 5 s after", InTraceWindow(press + kTraceAfterMs, press));
    Check("trace: not later", !InTraceWindow(press + kTraceAfterMs + 1, press));
    Check("trace: early in the session", InTraceWindow(10, 1000));
    Check("trace: the UI pass's draws", TraceDraws(true, false, true, true));
    Check("trace: the UI target with another depth", TraceDraws(false, true, true, true));
    Check("trace: a full-size pass with no depth", TraceDraws(false, false, true, false));
    Check("trace: not the scene's (its own depth)", !TraceDraws(false, false, true, true));
    Check("trace: not a small target", !TraceDraws(false, false, false, false));
    Check("trace: the whole target", ViewportCovers(0, 0, 2560, 1440, 2560, 1440));
    Check("trace: not a part of it", !ViewportCovers(0, 0, 1280, 720, 2560, 1440));
    Check("trace: not offset", !ViewportCovers(10, 0, 2560, 1440, 2560, 1440));
    Check("trace: no size, nothing covers", !ViewportCovers(0, 0, 2560, 1440, 0, 0));
    Check("trace: the full-screen triangle", FullscreenDraw(false, 3, 1, true));
    Check("trace: not indexed", !FullscreenDraw(true, 3, 1, true));
    Check("trace: not instanced quads", !FullscreenDraw(false, 6, 40, true));
    Check("trace: not a small viewport", !FullscreenDraw(false, 3, 1, false));
    Blend b;
    b.on = true;
    b.src = 5;   // SRC_ALPHA
    b.dst = 6;   // INV_SRC_ALPHA
    b.op = 1;    // ADD
    b.srcAlpha = 2;
    b.dstAlpha = 6;
    b.opAlpha = 1;
    b.mask = 15;
    Blend back;
    Check("trace: the blend packs", UnpackBlend(PackBlend(b), &back));
    Check("trace: and unpacks the same",
          back.on && back.src == 5 && back.dst == 6 && back.op == 1 && back.srcAlpha == 2 &&
              back.dstAlpha == 6 && back.opAlpha == 1 && back.mask == 15);
    Check("trace: an unknown pipeline has no blend", !UnpackBlend(0, &back));
    Blend off;
    Check("trace: blend off is known too", UnpackBlend(PackBlend(off), &back) && !back.on);
}


// The owner, 2026-12-15: "VR HUD still draws corner blood and twigs from trees." A full-screen
// layer in the UI pass (one 3-vertex triangle) never starts the pair and ends an open one.
void TestScreenEffects() {
    Check("effect: the full-screen triangle", ScreenEffectDraw(false, false, 3, 1, 1));
    Check("effect: viewport unknown counts", ScreenEffectDraw(false, false, 3, 1, -1));
    Check("effect: not over the whole target", !ScreenEffectDraw(false, false, 3, 1, 0));
    Check("effect: the HUD's quads (indexed 6)", !ScreenEffectDraw(true, false, 6, 1, 1));
    Check("effect: an indexed triangle", !ScreenEffectDraw(true, false, 3, 1, 1));
    Check("effect: text runs (66 to 258 vertices)", !ScreenEffectDraw(false, false, 66, 1, 1) &&
                                                       !ScreenEffectDraw(false, false, 258, 1, 1));
    Check("effect: instanced", !ScreenEffectDraw(false, false, 3, 2, 1));
    Check("effect: indirect", !ScreenEffectDraw(false, true, 3, 1, 1));

    Check("step: a widget draws", AtUiDraw(false, true, false) == UiDrawStep::Draw);
    Check("step: a widget in an open pair", AtUiDraw(false, false, true) == UiDrawStep::Draw);
    Check("step: an effect first waits", AtUiDraw(true, true, false) == UiDrawStep::SkipBefore);
    Check("step: an effect after the HUD ends it", AtUiDraw(true, false, true) == UiDrawStep::EndPair);
    Check("step: an effect outside a pair", AtUiDraw(true, false, false) == UiDrawStep::Draw);

    // Frames of the traces of 2026-12-10, as the hooks see them in recording order. Each list:
    // waiting for "before" (bound the UI target with the UI depth), pair open; the pair's list
    // and what lies between its copies.
    struct L {
        bool waiting = false, open = false, ended = false;
    };
    struct Sim {
        L list[2];
        int pairList = -1;
        int widgetsIn = 0, effectsIn = 0;
        void Bind(int l) { list[l].waiting = true; }
        void Draw(int l, bool effect) {
            L& x = list[l];
            switch (AtUiDraw(effect, x.waiting, x.open)) {
                case UiDrawStep::SkipBefore: return;
                case UiDrawStep::EndPair: x.open = false; x.ended = true; return;
                case UiDrawStep::Draw: break;
            }
            if (x.waiting && pairList < 0) {
                pairList = l;
                x.open = true;
            }
            x.waiting = false;
            if (x.open) (effect ? effectsIn : widgetsIn) += 1;
        }
    };
    // hud_trace_14307500.log frame 23430: list 0 binds and clears, list 1 binds and draws only
    // the triangle, then list 0 draws 14 quads, 2 text runs, 2 quads, 3 text runs.
    {
        Sim s;
        s.Bind(0);
        s.Bind(1);
        s.Draw(1, true);
        s.Bind(0);
        for (int i = 0; i < 21; ++i) s.Draw(0, false);
        Check("trace 23430: the pair is the HUD's list", s.pairList == 0);
        Check("trace 23430: the whole HUD in it", s.widgetsIn == 21);
        Check("trace 23430: the layer kept out", s.effectsIn == 0);
    }
    // hud_trace_14307500.log frame 23666: one list, 15 HUD draws, then the triangle last.
    {
        Sim s;
        s.Bind(0);
        s.Bind(0);
        for (int i = 0; i < 15; ++i) s.Draw(0, false);
        s.Draw(0, true);
        Check("trace 23666: the pair is the HUD's list", s.pairList == 0);
        Check("trace 23666: the whole HUD in it", s.widgetsIn == 15);
        Check("trace 23666: the layer after the pair's end", s.effectsIn == 0 && s.list[0].ended);
    }
    // The usual frame (hud_trace_1177781.log 132299): the second list binds and draws nothing.
    {
        Sim s;
        s.Bind(0);
        s.Bind(1);
        s.Bind(0);
        for (int i = 0; i < 26; ++i) s.Draw(0, false);
        Check("trace 132299: unchanged", s.pairList == 0 && s.widgetsIn == 26 && s.effectsIn == 0);
    }
}
}  // namespace

// The once-a-second line: quiet seconds every kQuietLogMs, a short second at once (UI audit).
void TestLogRate() {
    Check("log: a short second is written at once", LogSecondNow(1000, false));
    Check("log: an all-paired second waits", !LogSecondNow(1000, true));
    Check("log: an all-paired line every 10 s", LogSecondNow(kQuietLogMs, true));
    Check("log: the first line (long since) is written", LogSecondNow(~0ull >> 1, true));
    Check("trace: the first traces are written", UnderTraceCap(0) && UnderTraceCap(kMostTraces - 1));
    Check("trace: no more than kMostTraces a session", !UnderTraceCap(kMostTraces));
}

int main() {
    TestLogRate();
    TestClear();
    TestBind();
    TestTraceFrame();
    TestPick();
    TestPending();
    TestNothingAssumed();
    TestNoWorld();
    TestCleanWorld();
    TestEmptyPass();
    TestTrace();
    TestScreenEffects();
    std::printf("hud_split_selftest: %d/%d passed\n", g_checks - g_failures, g_checks);
    return g_failures ? 1 : 0;
}
