// Offline checks for resolution.txt (render/HeadsetResolution.h, docs/HEADSET-RESOLUTION.md):
// the words, the eyes' frustum, the coverage of the game's image, the sizes each word draws
// at, the record the mod keeps for the launcher, and the headset table.

#include <cmath>
#include <cstdio>
#include <cstring>
#include <string>

#include "render/HeadsetResolution.h"

using namespace tsv::headsetres;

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

bool Near(float a, float b, float within) { return std::fabs(a - b) <= within; }

// The owner's Quest 3 on 2026-12-09's log: 2688 x 2880 an eye; view0 fov (left, right, down,
// up) = (-0.942, 0.698, -0.960, 0.768), view1 its mirror.
Eye QuestEye(bool right) {
    Eye e;
    e.width = 2688;
    e.height = 2880;
    e.tanLeft = std::tan(right ? -0.698f : -0.942f);
    e.tanRight = std::tan(right ? 0.942f : 0.698f);
    e.tanUp = std::tan(0.768f);
    e.tanDown = std::tan(-0.960f);
    return e;
}

void TestParse() {
    Check("parse: no file is off", Parse("").mode == Mode::Off && Parse("").understood);
    Check("parse: off", Parse("off\n").mode == Mode::Off && Parse("OFF").understood);
    Check("parse: match", Parse("match\n").mode == Mode::Match);
    Check("parse: eye", Parse("Eye\n").mode == Mode::Eye && Near(Parse("eye").percent, 100.0f, 1e-4f));
    Check("parse: eye with the launcher's Scale", Parse("eye 120\n").mode == Mode::Eye &&
                                                      Near(Parse("eye 120").percent, 120.0f, 1e-4f));
    Check("parse: eye's share clamps", Near(Parse("eye 5").percent, kMinPercent, 1e-4f) &&
                                          Near(Parse("eye 900").percent, kMaxEyePercent, 1e-4f));
    Check("parse: eye with words is not understood", !Parse("eye big").understood && !Parse("eye 100 2").understood);
    const Settings scale = Parse("scale 70 # note\n");
    Check("parse: scale and a comment", scale.mode == Mode::Scale && Near(scale.percent, 70.0f, 1e-4f));
    Check("parse: scale clamps", Near(Parse("scale 5").percent, kMinPercent, 1e-4f) &&
                                     Near(Parse("scale 900").percent, kMaxPercent, 1e-4f));
    const Settings size = Parse("size 1880 1960");
    Check("parse: size", size.mode == Mode::Size && size.width == 1880 && size.height == 1960);
    Check("parse: bad words are off and not understood",
          !Parse("fast").understood && Parse("fast").mode == Mode::Off && !Parse("scale").understood &&
              !Parse("scale x").understood && !Parse("size 100 100").understood &&
              !Parse("size 1880").understood && !Parse("match 2").understood && !Parse("size 9000 100").understood);
}

void TestCover() {
    const Eye l = QuestEye(false), r = QuestEye(true);
    const Cover need = CoverOf(l, r);
    Check("cover: the widest of both eyes", Near(need.tanH, 1.3750f, 2e-3f) && Near(need.tanV, 1.4284f, 2e-3f));
    Check("cover: an eye without a field adds nothing", Near(CoverOf(l, Eye{}).tanH, need.tanH, 1e-6f));
    Check("cover: the eye's density", Near(l.DensityX(), 1217.0f, 3.0f) && Near(l.DensityY(), 1203.0f, 3.0f));
    // At 16:9 the game must widen the frustum to tan 2.54 to keep its shape.
    const Cover drawn = DrawnFrustum(need, 2560.0f / 1440.0f);
    Check("cover: 16:9 is widened", Near(drawn.tanV, need.tanV, 1e-5f) && Near(drawn.tanH, 2.539f, 5e-3f));
    const Coverage now = CoverageOf(2560, 1440, l, need);
    Check("coverage: 2560 x 1440 gives each eye about 41% x 42%", Near(now.x, 0.414f, 0.005f) && Near(now.y, 0.419f, 0.005f));
    std::printf("  2560x1440: %.1f%% x %.1f%%\n", now.x * 100.0f, now.y * 100.0f);
    Check("coverage: nothing without a field", CoverageOf(2560, 1440, Eye{}, need).x == 0.0f);
}

void TestTargets() {
    const Eye l = QuestEye(false), r = QuestEye(true);
    const Cover need = CoverOf(l, r);
    const Target match = TargetSize(Parse("match"), l, need, 2560, 1440);
    Check("match: from the fields", match.source == Source::Fov);
    Check("match: 1880 x 1960 for the Quest 3", match.size.width == 1880 && match.size.height == 1960);
    const double cost = static_cast<double>(match.size.width) * match.size.height / (2560.0 * 1440.0);
    Check("match: the same cost (within 1%)", std::fabs(cost - 1.0) < 0.01);
    const Coverage m = CoverageOf(match.size.width, match.size.height, l, need);
    std::printf("  match %ux%u: %.1f%% x %.1f%%\n", match.size.width, match.size.height, m.x * 100.0f, m.y * 100.0f);
    Check("match: about 56% x 57% of each eye", Near(m.x, 0.564f, 0.01f) && Near(m.y, 0.570f, 0.01f));

    const Target eye = TargetSize(Parse("eye"), l, need, 2560, 1440);
    Check("eye: the eye's own 2688 x 2880 (the owner's 2880p)", eye.size.width == 2688 && eye.size.height == 2880);
    const double eyeCost = 2688.0 * 2880.0 / (2560.0 * 1440.0);
    Check("eye: 2.1x the pixels of 1440p", Near(static_cast<float>(eyeCost), 2.1f, 0.01f));
    const Coverage e = CoverageOf(2688, 2880, l, need);
    std::printf("  eye 2688x2880: %.1f%% x %.1f%%\n", e.x * 100.0f, e.y * 100.0f);
    Check("eye: about 81% of each eye's pixels a side", Near(e.x, 0.81f, 0.02f) && Near(e.y, 0.81f, 0.02f));

    const Target eye120 = TargetSize(Parse("eye 120"), l, need, 2560, 1440);
    Check("eye 120: the eye's size times 1.2 a side", eye120.size.width == 3224 && eye120.size.height == 3456);

    // The one line at start (2026-12-12): Window, the setting, the size, the eye's share.
    const std::string line = StartLine(GameDisplay::Window, Parse("eye"), l, need, 2560, 1440);
    std::printf("  %s\n", line.c_str());
    Check("start line: Window, eye, the size and the share",
          line.find("resolution: Window, eye 2688x2880 x 100% -> 2688x2880 per eye, each eye 8") == 0 &&
              line.find("WARNING") == std::string::npos);
    const std::string offLine = StartLine(GameDisplay::Window, Parse("off"), l, need, 2560, 1440);
    std::printf("  %s\n", offLine.c_str());
    Check("start line: off is the game's own size",
          offLine.find("off -> 2560x1440 per eye (the game's own size), each eye 4") != std::string::npos);
    Check("start line: Borderless warns", StartLine(GameDisplay::Borderless, Parse("eye"), l, need, 2560, 1440)
                                                  .find("WARNING: not Window") != std::string::npos);
    Check("start line: Exclusive is the game's own", StartLine(GameDisplay::Exclusive, Parse("eye"), l, need, 2560,
                                                               1440).find("2560x1440 per eye (the game's own") !=
                                                         std::string::npos);
    Check("display: from the registry", DisplayOf(0, 0) == GameDisplay::Window && DisplayOf(0, 1) == GameDisplay::Window &&
                                            DisplayOf(1, 0) == GameDisplay::Borderless &&
                                            DisplayOf(1, 1) == GameDisplay::Exclusive &&
                                            DisplayOf(-1, -1) == GameDisplay::Unknown);

    const Target full = TargetSize(Parse("scale 100"), l, need, 2560, 1440);
    const Coverage f = CoverageOf(full.size.width, full.size.height, l, need);
    std::printf("  scale 100 %ux%u: %.1f%% x %.1f%%\n", full.size.width, full.size.height, f.x * 100.0f, f.y * 100.0f);
    Check("scale 100: one game pixel per eye pixel", Near(f.x, 1.0f, 0.01f) && Near(f.y, 1.0f, 0.01f));
    const Target half = TargetSize(Parse("scale 50"), l, need, 2560, 1440);
    const Coverage h = CoverageOf(half.size.width, half.size.height, l, need);
    Check("scale 50: half a side", Near(h.x, 0.5f, 0.01f) && Near(h.y, 0.5f, 0.01f));
    Check("scale 50: fewer pixels than 1440p, more of the eye",
          static_cast<double>(half.size.width) * half.size.height < 2560.0 * 1440.0 && h.x > 0.414f);
    Check("sizes: multiples of 8", match.size.width % 8 == 0 && match.size.height % 8 == 0 &&
                                       full.size.width % 8 == 0 && half.size.height % 8 == 0);

    // A first start: the eye's size only.
    Eye sized;
    sized.width = 2688;
    sized.height = 2880;
    const Target first = TargetSize(Parse("match"), sized, Cover{}, 2560, 1440);
    Check("match: the eye size's shape before the fields are known",
          first.source == Source::EyeSize && first.size.Valid() &&
              Near(static_cast<float>(first.size.width) / first.size.height, 2688.0f / 2880.0f, 0.01f));
    const Target firstScale = TargetSize(Parse("scale 50"), sized, Cover{}, 2560, 1440);
    Check("scale: the eye size times the share", firstScale.size.width == 1344 && firstScale.size.height == 1440);
    Check("nothing known: the game's own size", !TargetSize(Parse("match"), Eye{}, Cover{}, 2560, 1440).size.Valid() &&
                                                   !TargetSize(Parse("eye"), Eye{}, Cover{}, 2560, 1440).size.Valid());
    Check("off: the game's own size", !TargetSize(Parse("off"), l, need, 2560, 1440).size.Valid());
    const Target given = TargetSize(Parse("size 1000 1001"), Eye{}, Cover{}, 0, 0);
    Check("size: as given, rounded to 8", given.size.width == 1000 && given.size.height == 1000 &&
                                              given.source == Source::Given);
    const Size big = Fit(20000.0, 10000.0);
    Check("fit: at most 8192 a side, the shape kept", big.width == 8192 && big.height == 4096);
    const Size tiny = Fit(100.0, 200.0);
    Check("fit: at least 360 a side", tiny.width == 360 && tiny.height == 720);
    Check("fit: nothing from nothing", !Fit(0.0, 10.0).Valid() && !Fit(NAN, 10.0).Valid());
}

void TestKnown() {
    Known k;
    k.eyes[0] = QuestEye(false);
    k.eyes[1] = QuestEye(true);
    k.system = "Meta Quest 3";
    k.runtime = "VirtualDesktopXR";
    const Known back = ParseKnown(KnownText(k));
    Check("known: the size back", back.Valid() && back.eyes[1].width == 2688 && back.eyes[0].height == 2880);
    Check("known: the fields back", back.eyes[0].HasFov() && back.eyes[1].HasFov() &&
                                        Near(back.eyes[0].tanLeft, k.eyes[0].tanLeft, 1e-3f) &&
                                        Near(back.eyes[1].tanRight, k.eyes[1].tanRight, 1e-3f));
    Check("known: the names back", back.system == "Meta Quest 3" && back.runtime == "VirtualDesktopXR");
    Check("known: nothing from nothing", !ParseKnown("").Valid() && !ParseKnown("eye x y\n").Valid());
    Known sizeOnly;
    sizeOnly.eyes[0].width = sizeOnly.eyes[1].width = 1680;
    sizeOnly.eyes[0].height = sizeOnly.eyes[1].height = 1760;
    const Known noFov = ParseKnown(KnownText(sizeOnly));
    Check("known: a size without fields", noFov.Valid() && !noFov.eyes[0].HasFov());
}

void TestTable() {
    for (const Headset& h : kHeadsets) {
        Check("table: a name, a panel and a source", h.name[0] && h.panelW >= 1000 && h.panelH >= 1000 && h.source[0]);
        const Eye e = TableEye(h);
        Check("table: an eye size", e.HasSize() && e.width >= h.panelW / 2);
    }
    Check("table: the twelve asked for, and the Crystal Light (2026-12-12)", kHeadsetCount == 13);
    Check("table: Pimax Crystal Light's panel", kHeadsets[12].panelW == 2880 && kHeadsets[12].panelH == 2880 &&
                                                   FindHeadset("Pimax Crystal Light") == 12);
    Check("table: Quest 3's panel", kHeadsets[1].panelW == 2064 && kHeadsets[1].panelH == 2208);
    Check("find: by the system's name", FindHeadset("Meta Quest 3") == 1 && FindHeadset("Oculus Quest2") == 0 &&
                                            FindHeadset("Quest 3S") == 2 && FindHeadset("Valve Index") == 6 &&
                                            FindHeadset("PICO 4 Ultra") == 5 && FindHeadset("Pico 4") == 4 &&
                                            FindHeadset("HP Reverb G2") == 8);
    Check("find: a streaming runtime's own name is none", FindHeadset("Virtual Desktop") == -1 && FindHeadset("") == -1);
}

}  // namespace

// Bout 246: `eye` gave the swapchain 2688 x 2880 while the game kept drawing 2560 x 1440 into
// its top left.
void TestDrawn() {
    const Drawn bout246 = DrawnPart({2688, 2880}, {2560, 1440});
    Check("drawn: bout 246 cuts to the game's 2560 x 1440", bout246.cut && bout246.mismatch &&
                                                              bout246.size.width == 2560 &&
                                                              bout246.size.height == 1440);
    const Drawn same = DrawnPart({2688, 2880}, {2688, 2880});
    Check("drawn: the game at the swapchain's size is whole", !same.cut && !same.mismatch &&
                                                                same.size.width == 2688 &&
                                                                same.size.height == 2880);
    const Drawn unknown = DrawnPart({2688, 2880}, {});
    Check("drawn: the game's size not known yet is whole", !unknown.cut && !unknown.mismatch &&
                                                             unknown.size.width == 2688);
    const Drawn bigger = DrawnPart({1888, 1952}, {2560, 1440});
    Check("drawn: wider than the swapchain, shorter: only the height cut",
          bigger.cut && bigger.mismatch && bigger.size.width == 1888 && bigger.size.height == 1440);
    const Drawn over = DrawnPart({1888, 1952}, {2688, 2880});
    Check("drawn: larger both ways is the whole swapchain, with a warning",
          !over.cut && over.mismatch && over.size.width == 1888 && over.size.height == 1952);
    Check("drawn: no swapchain, nothing", !DrawnPart({}, {2560, 1440}).size.Valid());
    // The cut part is 16:9 like the game's frustum: shown with the image's own tangents, the
    // field is right (no squeeze), only centred.
    Check("drawn: the cut keeps the game's shape",
          Near(static_cast<float>(bout246.size.width) / bout246.size.height, 16.0f / 9.0f, 1e-3f));

    // The game's output shape after the mod gives it the swapchain's size.
    Check("shape: 16:9 at 2560 x 1440 to 2688 x 2880", Near(ShapeFor(16.0f / 9.0f, {2560, 1440}, {2688, 2880}),
                                                           2688.0f / 2880.0f, 1e-4f));
    Check("shape: the pixels' own shape stays",
          Near(ShapeFor(2.0f * 16.0f / 9.0f, {2560, 1440}, {2688, 2880}), 2.0f * 2688.0f / 2880.0f, 1e-4f));
    Check("shape: nothing known keeps the game's", ShapeFor(1.5f, {}, {2688, 2880}) == 1.5f &&
                                                       ShapeFor(1.5f, {2560, 1440}, {}) == 1.5f &&
                                                       ShapeFor(0.0f, {2560, 1440}, {2688, 2880}) == 0.0f);
    // `match` from the game's own size gives the same size a second time (the swapchain asked
    // at the display's new size is given the same).
    const Eye l = QuestEye(false), r = QuestEye(true);
    const Cover need = CoverOf(l, r);
    const Target eye = TargetSize(Parse("eye"), l, need, 2560, 1440);
    Check("eye: the display and the swapchain the same", eye.size.width == 2688 && eye.size.height == 2880 &&
                                                             TargetSize(Parse("eye"), l, need, 2688, 2880).size.width == 2688);
}

int main() {
    TestParse();
    TestCover();
    TestTargets();
    TestDrawn();
    TestKnown();
    TestTable();
    std::printf("headset resolution: %d checks, %d failures\n", g_checks, g_failures);
    return g_failures == 0 ? 0 : 1;
}
