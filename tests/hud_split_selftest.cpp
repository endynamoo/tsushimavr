// Offline checks for the HUD split's rules (src/render/HudSplitRules.h): which clear and which
// binding start the game's UI pass, and which copy from before it belongs to an image.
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
    const uintptr_t ui = 0x1000;
    Check("bind: the backbuffer with the UI depth", UiPassBind(true, ui, ui));
    Check("bind: not the backbuffer without a depth (post-processing)", !UiPassBind(true, 0, ui));
    Check("bind: not with another depth", !UiPassBind(true, 0x2000, ui));
    Check("bind: not another target with the UI depth", !UiPassBind(false, ui, ui));
    Check("bind: nothing before the clear was seen", !UiPassBind(true, 0, 0));
}

void TestPick() {
    Entry ring[kRing];
    const uintptr_t a = 0xA0, b = 0xB0, c = 0xC0;
    Check("pick: none in an empty ring", Pick(ring, kRing, a, 10) == -1);
    // The game records frame 9 (FrameIndex 9) into a, then presents it as present 10.
    ring[0] = Entry{9, a, 1};
    ring[1] = Entry{10, b, 2};
    ring[2] = Entry{11, c, 3};
    Check("pick: the copy of the backbuffer presented", Pick(ring, kRing, a, 10) == 0);
    Check("pick: not one recorded after this present", Pick(ring, kRing, c, 11) == -1);
    Check("pick: a later present of b", Pick(ring, kRing, b, 11) == 1);
    Check("pick: too old is none (the HUD uses the key)", Pick(ring, kRing, a, 9 + kRing) == -1);
    // b recorded again later: the newer one.
    ring[3] = Entry{12, b, 4};
    Check("pick: the newest of that backbuffer", Pick(ring, kRing, b, 13) == 3);
    Check("pick: an unknown backbuffer is none", Pick(ring, kRing, 0xD0, 13) == -1);

    Check("copied: once a frame and backbuffer", AlreadyCopied(ring, kRing, b, 12));
    Check("copied: another frame is not", !AlreadyCopied(ring, kRing, b, 13));
    Check("copied: another backbuffer is not", !AlreadyCopied(ring, kRing, a, 12));
    Entry empty[kRing];
    Check("copied: an empty ring has none", !AlreadyCopied(empty, kRing, 0, 0));
}

}  // namespace

int main() {
    TestClear();
    TestBind();
    TestPick();
    std::printf("hud_split_selftest: %d/%d passed\n", g_checks - g_failures, g_checks);
    return g_failures ? 1 : 0;
}
